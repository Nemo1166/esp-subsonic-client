/*
 * subsonic_api.c - 会话生命周期 + 端点封装 + HTTP 请求
 * 覆盖：认证 + ping、媒体库、stream URL + 封面/下载、播放列表（只读）。
 * 写入类端点（create/update/deletePlaylist、scrobble/rating/star）当前为占位。
 */
#include "subsonic_priv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_log.h"
#include "esp_http_client.h"

static const char *TAG = "subsonic";

/* ---------------- HTTP：连接助手（含重定向跟随） ---------------- */

#define SUBSONIC_MAX_REDIRECTS 5

typedef struct {
    esp_http_client_handle_t http;
    bool  opened;
    int   status;
    char *content_type;   /* malloc 拷贝，http_conn_close 释放 */
} http_conn_t;

/* 前向声明：错误体解析辅助（定义见后文），供 http_get 与 http_get_to_file 共用 */
static void parse_xml_error(subsonic_client_handle_t c, const char *body);
static void http_consume_error_body(subsonic_client_handle_t c, http_conn_t *conn);

static void http_conn_close(http_conn_t *conn)
{
    if (conn->http != NULL) {
        if (conn->opened) {
            esp_http_client_close(conn->http);
        }
        esp_http_client_cleanup(conn->http);
    }
    conn->http = NULL;
    conn->opened = false;
    conn->status = -1;
    subsonic_free(conn->content_type);
    conn->content_type = NULL;
}

/* 打开连接并取响应头，自动跟随 3xx 重定向（最多 SUBSONIC_MAX_REDIRECTS 次）。
 * 返回时 conn->http 已 open 且头已 fetch；调用方读 body 后调用 http_conn_close。 */
static esp_err_t http_conn_open(subsonic_client_handle_t c, const char *url, http_conn_t *conn)
{
    memset(conn, 0, sizeof(*conn));
    char *current = subsonic_strdup(url);
    if (current == NULL) {
        return ESP_ERR_NO_MEM;
    }

    for (int hop = 0; hop <= SUBSONIC_MAX_REDIRECTS; hop++) {
        esp_http_client_config_t cfg = {
            .url = current,
            .method = HTTP_METHOD_GET,
            .timeout_ms = c->timeout_ms,
            .cert_pem = c->cert_pem,   /* NULL 时不校验 TLS 证书 */
        };
        esp_http_client_handle_t http = esp_http_client_init(&cfg);
        if (http == NULL) {
            subsonic_free(current);
            return ESP_FAIL;
        }
        esp_err_t err = esp_http_client_open(http, 0);
        int status = -1;
        bool opened = false;
        if (err == ESP_OK) {
            opened = true;
            status = esp_http_client_fetch_headers(http);
            if (status < 0) {
                err = ESP_FAIL;
            }
        }
        if (err != ESP_OK) {
            if (opened) {
                esp_http_client_close(http);
            }
            esp_http_client_cleanup(http);
            subsonic_free(current);
            return err;
        }

        bool redirect = (status >= 300 && status < 400 && status != 304);
        if (!redirect) {
            conn->http = http;
            conn->opened = opened;
            conn->status = status;
            char *ct = NULL;
            if (esp_http_client_get_header(http, "Content-Type", &ct) == ESP_OK && ct != NULL) {
                conn->content_type = subsonic_strdup(ct);
            }
            subsonic_free(current);
            return ESP_OK;
        }

        char *loc = NULL;
        esp_http_client_get_header(http, "Location", &loc);
        esp_http_client_close(http);
        esp_http_client_cleanup(http);
        if (loc == NULL || loc[0] == '\0') {
            subsonic_free(current);
            return ESP_FAIL;
        }
        char *next = NULL;
        if (strncmp(loc, "http://", 7) == 0 || strncmp(loc, "https://", 8) == 0) {
            next = subsonic_strdup(loc);
        } else if (strncmp(loc, "//", 2) == 0) {
            /* 协议相对 Location（//host/path）：复用当前 URL 的 scheme */
            const char *scheme = strstr(current, "://");
            if (scheme == NULL) {
                subsonic_free(current);
                return ESP_FAIL;
            }
            size_t base = (size_t)(scheme - current) + 1;   /* 含 ":"，如 "http:" */
            next = subsonic_malloc(base + strlen(loc) + 1);
            if (next != NULL) {
                snprintf(next, base + strlen(loc) + 1, "%.*s%s", (int)base, current, loc);
            }
        } else if (loc[0] == '/') {
            const char *scheme = strstr(current, "://");
            const char *host = scheme ? scheme + 3 : NULL;
            const char *path = host ? strchr(host, '/') : NULL;
            size_t base = path ? (size_t)(path - current) : (host ? strlen(current) : 0);
            if (host == NULL) {
                subsonic_free(current);
                return ESP_FAIL;
            }
            next = subsonic_malloc(base + strlen(loc) + 1);
            if (next != NULL) {
                snprintf(next, base + strlen(loc) + 1, "%.*s%s", (int)base, current, loc);
            }
        } else {
            subsonic_free(current);
            return ESP_FAIL;   /* 目录相对 Location 少见，不支持 */
        }
        subsonic_free(current);
        if (next == NULL) {
            return ESP_ERR_NO_MEM;
        }
        current = next;
    }

    subsonic_free(current);
    return ESP_FAIL;   /* 重定向次数超限 */
}

/* ---------------- HTTP：JSON 请求 ---------------- */

static esp_err_t http_get(subsonic_client_handle_t c, const char *url, char **body_out)
{
    char *body = subsonic_malloc(CONFIG_SUBSONIC_MAX_RESPONSE_SIZE + 1);
    if (body == NULL) {
        return ESP_ERR_NO_MEM;
    }

    http_conn_t conn;
    esp_err_t err = http_conn_open(c, url, &conn);
    if (err != ESP_OK) {
        subsonic_free(body);
        return err;
    }

    if (conn.status >= 200 && conn.status < 300) {
        int64_t content_len = esp_http_client_get_content_length(conn.http);
        int total = 0;
        while (total < CONFIG_SUBSONIC_MAX_RESPONSE_SIZE) {
            int r = esp_http_client_read(conn.http, body + total,
                                         CONFIG_SUBSONIC_MAX_RESPONSE_SIZE - total);
            if (r < 0) {
                err = ESP_FAIL;
                break;
            }
            if (r == 0) {
                break;
            }
            total += r;
            if (content_len >= 0 && total >= content_len) {
                break;
            }
        }
        if (err == ESP_OK && total >= CONFIG_SUBSONIC_MAX_RESPONSE_SIZE) {
            /* 已读满缓冲：再探测一字节，仅当仍有数据时才判定响应超限
             * （恰好等于上限的完整响应不应被误判）。 */
            char probe;
            if (esp_http_client_read(conn.http, &probe, 1) > 0) {
                err = ESP_ERR_NO_MEM;
            }
        }
        if (err == ESP_OK) {
            body[total] = '\0';
        }
    } else {
        /* 非 2xx：尝试读取并解析错误文档（json/xml），填充 last_error */
        http_consume_error_body(c, &conn);
        err = ESP_FAIL;
    }

    http_conn_close(&conn);
    if (err != ESP_OK) {
        subsonic_free(body);
        return err;
    }
    *body_out = body;
    return ESP_OK;
}

/* ---------------- 响应解析 ---------------- */

static esp_err_t subsonic_request(subsonic_client_handle_t c, const char *endpoint,
                                  const char *extra_query, cJSON **out_root)
{
    c->has_last_error = false;
    char *url = NULL;
    esp_err_t err = subsonic_build_get_url(c, endpoint, extra_query, &url);
    if (err != ESP_OK) {
        return err;
    }
    char *body = NULL;
    err = http_get(c, url, &body);
    subsonic_free(url);
    if (err != ESP_OK) {
        return err;
    }
    err = subsonic_parse_response(c, body, out_root);
    subsonic_free(body);
    return err;
}

/* 解析根对象中“响应容器的子数组”，空/缺失按空列表处理 */

/* ---------------- HTTP：二进制下载到文件 ---------------- */

static void parse_xml_error(subsonic_client_handle_t c, const char *body)
{
    c->last_error.code = 0;
    c->last_error.message[0] = '\0';
    const char *cp = strstr(body, "code=\"");
    if (cp != NULL) {
        c->last_error.code = atoi(cp + 6);
    }
    const char *mp = strstr(body, "message=\"");
    if (mp != NULL) {
        mp += 9;
        const char *end = strchr(mp, '"');
        size_t n = end != NULL ? (size_t)(end - mp) : strlen(mp);
        if (n >= sizeof(c->last_error.message)) {
            n = sizeof(c->last_error.message) - 1;
        }
        memcpy(c->last_error.message, mp, n);
        c->last_error.message[n] = '\0';
    }
    c->has_last_error = true;
}

/* 读取错误响应体（≤MAX_RESPONSE_SIZE）并按 Content-Type 尝试解析错误文档，
 * 填充 last_error；读失败/非 json/xml 时仅忽略。调用方负责随后关闭连接。 */
static void http_consume_error_body(subsonic_client_handle_t c, http_conn_t *conn)
{
    char *body = subsonic_malloc(CONFIG_SUBSONIC_MAX_RESPONSE_SIZE + 1);
    if (body == NULL) {
        return;
    }
    int total = 0;
    while (total < CONFIG_SUBSONIC_MAX_RESPONSE_SIZE) {
        int r = esp_http_client_read(conn->http, body + total,
                                     CONFIG_SUBSONIC_MAX_RESPONSE_SIZE - total);
        if (r <= 0) {
            break;
        }
        total += r;
    }
    body[total] = '\0';
    const char *ct = conn->content_type;
    if (ct != NULL && strstr(ct, "json") != NULL) {
        cJSON *root = NULL;
        subsonic_parse_response(c, body, &root);
        if (root != NULL) {
            cJSON_Delete(root);
        }
    } else if (ct != NULL && strstr(ct, "xml") != NULL) {
        parse_xml_error(c, body);
    }
    subsonic_free(body);
}

/* 下载二进制端点（getCoverArt/download）到文件；错误文档（json/xml）时返回 ESP_FAIL */
static esp_err_t http_get_to_file(subsonic_client_handle_t c, const char *url,
                                  const char *path)
{
    c->has_last_error = false;
    http_conn_t conn;
    esp_err_t err = http_conn_open(c, url, &conn);
    if (err != ESP_OK) {
        return err;
    }

    if (conn.status >= 200 && conn.status < 300) {
        /* 错误文档识别：先排除 image/audio/video 媒体 MIME（即使 image/svg+xml 这类带
         * +xml/+json 后缀的合法二进制封面），其余含 xml/json/html 或 text/ 前缀者视为
         * 错误文档。Navidrome 在 f=json 时对 getCoverArt/download 的错误响应为
         * application/json，部分服务器返回 text/xml，故两者都需解析。 */
        const char *ct = conn.content_type;
        bool looks_like_error = false;
        if (ct != NULL &&
            strncmp(ct, "image/", 6) != 0 &&
            strncmp(ct, "audio/", 6) != 0 &&
            strncmp(ct, "video/", 6) != 0) {
            looks_like_error = (strstr(ct, "xml") != NULL ||
                                strstr(ct, "json") != NULL ||
                                strstr(ct, "html") != NULL ||
                                strncmp(ct, "text/", 5) == 0);
        }

        if (looks_like_error) {
            http_consume_error_body(c, &conn);
            err = ESP_FAIL;
            goto cleanup;
        }

        int64_t content_len = esp_http_client_get_content_length(conn.http);
        if (content_len >= 0 && content_len > CONFIG_SUBSONIC_MAX_BINARY_SIZE) {
            err = ESP_ERR_NO_MEM;
            goto cleanup;
        }

        size_t path_len = strlen(path);
        char *tmp = subsonic_malloc(path_len + 5);
        if (tmp == NULL) {
            err = ESP_ERR_NO_MEM;
            goto cleanup;
        }
        snprintf(tmp, path_len + 5, "%s.tmp", path);

        FILE *f = fopen(tmp, "wb");
        if (f == NULL) {
            ESP_LOGE(TAG, "cannot open %s", tmp);
            subsonic_free(tmp);
            err = ESP_FAIL;
            goto cleanup;
        }
        char buf[512];
        int64_t written = 0;
        while (written < CONFIG_SUBSONIC_MAX_BINARY_SIZE) {
            int r = esp_http_client_read(conn.http, buf, sizeof(buf));
            if (r < 0) {
                err = ESP_FAIL;
                break;
            }
            if (r == 0) {
                break;
            }
            if (fwrite(buf, 1, (size_t)r, f) != (size_t)r) {
                err = ESP_FAIL;
                break;
            }
            written += r;
            if (content_len >= 0 && written >= content_len) {
                break;
            }
        }
        if (err == ESP_OK && written >= CONFIG_SUBSONIC_MAX_BINARY_SIZE) {
            char probe;
            if (esp_http_client_read(conn.http, &probe, 1) > 0) {
                err = ESP_ERR_NO_MEM;
            }
        }
        fclose(f);
        if (err != ESP_OK) {
            remove(tmp);
            subsonic_free(tmp);
            goto cleanup;
        }
        if (rename(tmp, path) != 0) {
            ESP_LOGE(TAG, "rename %s -> %s failed", tmp, path);
            remove(tmp);
            subsonic_free(tmp);
            err = ESP_FAIL;
            goto cleanup;
        }
        subsonic_free(tmp);
    } else {
        err = ESP_FAIL;
    }

cleanup:
    http_conn_close(&conn);
    return err;
}

/* ---------------- 生命周期 ---------------- */

esp_err_t subsonic_client_init(const subsonic_client_config_t *cfg,
                               subsonic_client_handle_t *out)
{
    if (cfg == NULL || out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (cfg->server == NULL || cfg->server[0] == '\0' ||
        cfg->client_name == NULL || cfg->client_name[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }
    bool use_api_key = (cfg->api_key != NULL && cfg->api_key[0] != '\0');
    if (!use_api_key &&
        (cfg->username == NULL || cfg->username[0] == '\0' ||
         cfg->password == NULL || cfg->password[0] == '\0')) {
        return ESP_ERR_INVALID_ARG;
    }

    struct subsonic_client *c = subsonic_malloc(sizeof(*c));
    if (c == NULL) {
        return ESP_ERR_NO_MEM;
    }
    memset(c, 0, sizeof(*c));

    c->server = subsonic_strdup(cfg->server);
    c->client_name = subsonic_strdup(cfg->client_name);
    c->api_version = subsonic_strdup((cfg->api_version != NULL && cfg->api_version[0] != '\0')
                                     ? cfg->api_version
                                     : CONFIG_SUBSONIC_DEFAULT_API_VERSION);
    if (use_api_key) {
        c->api_key = subsonic_strdup(cfg->api_key);
    } else {
        c->username = subsonic_strdup(cfg->username);
        c->password = subsonic_strdup(cfg->password);
    }
    if (cfg->cert_pem != NULL && cfg->cert_pem[0] != '\0') {
        c->cert_pem = subsonic_strdup(cfg->cert_pem);
    }
    c->timeout_ms = cfg->timeout_ms > 0 ? cfg->timeout_ms : CONFIG_SUBSONIC_HTTP_TIMEOUT_MS;

    if (c->server == NULL || c->client_name == NULL || c->api_version == NULL ||
        (c->api_key == NULL && (c->username == NULL || c->password == NULL))) {
        subsonic_client_deinit(c);
        return ESP_ERR_NO_MEM;
    }

    size_t slen = strlen(c->server);
    while (slen > 0 && (c->server[slen - 1] == '/' || c->server[slen - 1] == '\\')) {
        c->server[--slen] = '\0';
    }

    *out = c;
    return ESP_OK;
}

esp_err_t subsonic_client_deinit(subsonic_client_handle_t client)
{
    if (client == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    /* 释放前清零敏感信息（密码 / apiKey） */
    if (client->password != NULL) {
        memset(client->password, 0, strlen(client->password));
    }
    if (client->api_key != NULL) {
        memset(client->api_key, 0, strlen(client->api_key));
    }
    subsonic_free(client->server);
    subsonic_free(client->username);
    subsonic_free(client->password);
    subsonic_free(client->api_key);
    subsonic_free(client->client_name);
    subsonic_free(client->api_version);
    subsonic_free(client->cert_pem);
    subsonic_free(client);
    return ESP_OK;
}

/* ---------------- 连通性 ---------------- */

esp_err_t subsonic_ping(subsonic_client_handle_t client)
{
    if (client == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    cJSON *root = NULL;
    esp_err_t err = subsonic_request(client, "ping", NULL, &root);
    if (root != NULL) {
        cJSON_Delete(root);
    }
    return err;
}

/* ---------------- 错误取回 ---------------- */

esp_err_t subsonic_client_get_last_error(subsonic_client_handle_t client,
                                         subsonic_error_t *out)
{
    if (client == NULL || out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!client->has_last_error) {
        return ESP_ERR_INVALID_STATE;
    }
    *out = client->last_error;
    return ESP_OK;
}

/* ---------------- 媒体库 ---------------- */

esp_err_t subsonic_get_music_folders(subsonic_client_handle_t client,
                                     subsonic_music_folder_list_t *out)
{
    if (client == NULL || out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    cJSON *root = NULL;
    esp_err_t err = subsonic_request(client, "getMusicFolders", NULL, &root);
    if (err != ESP_OK) {
        return err;
    }
    err = subsonic_parse_music_folder_list(subsonic_container_arr(root, "musicFolders", "musicFolder"), out);
    cJSON_Delete(root);
    return err;
}

esp_err_t subsonic_get_artists(subsonic_client_handle_t client, int folder_id,
                               subsonic_artist_list_t *out)
{
    if (client == NULL || out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    char *extra = NULL;
    char fid[16] = {0};
    if (folder_id >= 0) {
        snprintf(fid, sizeof(fid), "%d", folder_id);
        const char *names[] = { "musicFolderId" };
        const char *values[] = { fid };
        extra = subsonic_build_extra_query(names, values, 1);
        if (extra == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }
    cJSON *root = NULL;
    esp_err_t err = subsonic_request(client, "getArtists", extra, &root);
    subsonic_free(extra);
    if (err != ESP_OK) {
        return err;
    }
    cJSON *resp = subsonic_resp_obj(root);
    cJSON *artists = resp ? cJSON_GetObjectItemCaseSensitive(resp, "artists") : NULL;
    cJSON *index = artists ? cJSON_GetObjectItemCaseSensitive(artists, "index") : NULL;
    err = subsonic_parse_artist_index(index, out);
    cJSON_Delete(root);
    return err;
}

esp_err_t subsonic_get_artist(subsonic_client_handle_t client, const char *id,
                              subsonic_artist_t *out, subsonic_album_list_t *albums)
{
    if (client == NULL || id == NULL || out == NULL || albums == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    const char *names[] = { "id" };
    const char *values[] = { id };
    char *extra = subsonic_build_extra_query(names, values, 1);
    if (extra == NULL) {
        return ESP_ERR_NO_MEM;
    }
    cJSON *root = NULL;
    esp_err_t err = subsonic_request(client, "getArtist", extra, &root);
    subsonic_free(extra);
    if (err != ESP_OK) {
        return err;
    }
    cJSON *resp = subsonic_resp_obj(root);
    cJSON *artist = resp ? cJSON_GetObjectItemCaseSensitive(resp, "artist") : NULL;
    if (artist == NULL) {
        cJSON_Delete(root);
        return ESP_FAIL;
    }
    err = subsonic_parse_artist(artist, out);
    if (err == ESP_OK) {
        err = subsonic_parse_album_list(cJSON_GetObjectItemCaseSensitive(artist, "album"), albums);
    }
    cJSON_Delete(root);
    return err;
}

esp_err_t subsonic_get_album(subsonic_client_handle_t client, const char *id,
                             subsonic_album_t *out, subsonic_song_list_t *songs)
{
    if (client == NULL || id == NULL || out == NULL || songs == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    const char *names[] = { "id" };
    const char *values[] = { id };
    char *extra = subsonic_build_extra_query(names, values, 1);
    if (extra == NULL) {
        return ESP_ERR_NO_MEM;
    }
    cJSON *root = NULL;
    esp_err_t err = subsonic_request(client, "getAlbum", extra, &root);
    subsonic_free(extra);
    if (err != ESP_OK) {
        return err;
    }
    cJSON *resp = subsonic_resp_obj(root);
    cJSON *album = resp ? cJSON_GetObjectItemCaseSensitive(resp, "album") : NULL;
    if (album == NULL) {
        cJSON_Delete(root);
        return ESP_FAIL;
    }
    err = subsonic_parse_album(album, out);
    if (err == ESP_OK) {
        err = subsonic_parse_song_list(cJSON_GetObjectItemCaseSensitive(album, "song"), songs);
    }
    cJSON_Delete(root);
    return err;
}

esp_err_t subsonic_get_song(subsonic_client_handle_t client, const char *id,
                            subsonic_song_t *out)
{
    if (client == NULL || id == NULL || out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    const char *names[] = { "id" };
    const char *values[] = { id };
    char *extra = subsonic_build_extra_query(names, values, 1);
    if (extra == NULL) {
        return ESP_ERR_NO_MEM;
    }
    cJSON *root = NULL;
    esp_err_t err = subsonic_request(client, "getSong", extra, &root);
    subsonic_free(extra);
    if (err != ESP_OK) {
        return err;
    }
    cJSON *resp = subsonic_resp_obj(root);
    cJSON *song = resp ? cJSON_GetObjectItemCaseSensitive(resp, "song") : NULL;
    if (song == NULL) {
        cJSON_Delete(root);
        return ESP_FAIL;
    }
    err = subsonic_parse_song(song, out);
    cJSON_Delete(root);
    return err;
}

esp_err_t subsonic_get_album_list2(subsonic_client_handle_t client, const char *type,
                                   int size, int offset, subsonic_album_list_t *out)
{
    if (client == NULL || type == NULL || out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    char size_str[16] = {0};
    char off_str[16] = {0};
    snprintf(size_str, sizeof(size_str), "%d", size);
    snprintf(off_str, sizeof(off_str), "%d", offset);
    const char *names[] = { "type", "size", "offset" };
    const char *values[] = { type, size_str, off_str };
    char *extra = subsonic_build_extra_query(names, values, 3);
    if (extra == NULL) {
        return ESP_ERR_NO_MEM;
    }
    cJSON *root = NULL;
    esp_err_t err = subsonic_request(client, "getAlbumList2", extra, &root);
    subsonic_free(extra);
    if (err != ESP_OK) {
        return err;
    }
    err = subsonic_parse_album_list(subsonic_container_arr(root, "albumList2", "album"), out);
    cJSON_Delete(root);
    return err;
}

esp_err_t subsonic_get_random_songs(subsonic_client_handle_t client, int size,
                                    subsonic_song_list_t *out)
{
    if (client == NULL || out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    char *extra = NULL;
    if (size > 0) {
        char size_str[16] = {0};
        snprintf(size_str, sizeof(size_str), "%d", size);
        const char *names[] = { "size" };
        const char *values[] = { size_str };
        extra = subsonic_build_extra_query(names, values, 1);
        if (extra == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }
    cJSON *root = NULL;
    esp_err_t err = subsonic_request(client, "getRandomSongs", extra, &root);
    subsonic_free(extra);
    if (err != ESP_OK) {
        return err;
    }
    err = subsonic_parse_song_list(subsonic_container_arr(root, "randomSongs", "song"), out);
    cJSON_Delete(root);
    return err;
}

esp_err_t subsonic_search3(subsonic_client_handle_t client, const char *query,
                           subsonic_artist_list_t *artists,
                           subsonic_album_list_t *albums,
                           subsonic_song_list_t *songs)
{
    if (client == NULL || query == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    const char *names[] = { "query" };
    const char *values[] = { query };
    char *extra = subsonic_build_extra_query(names, values, 1);
    if (extra == NULL) {
        return ESP_ERR_NO_MEM;
    }
    cJSON *root = NULL;
    esp_err_t err = subsonic_request(client, "search3", extra, &root);
    subsonic_free(extra);
    if (err != ESP_OK) {
        return err;
    }
    cJSON *resp = subsonic_resp_obj(root);
    cJSON *result = resp ? cJSON_GetObjectItemCaseSensitive(resp, "searchResult3") : NULL;
    cJSON *a_arr = result ? cJSON_GetObjectItemCaseSensitive(result, "artist") : NULL;
    cJSON *al_arr = result ? cJSON_GetObjectItemCaseSensitive(result, "album") : NULL;
    cJSON *s_arr = result ? cJSON_GetObjectItemCaseSensitive(result, "song") : NULL;
    if (artists != NULL) {
        err = subsonic_parse_artist_list(a_arr, artists);
    }
    if (err == ESP_OK && albums != NULL) {
        err = subsonic_parse_album_list(al_arr, albums);
    }
    if (err == ESP_OK && songs != NULL) {
        err = subsonic_parse_song_list(s_arr, songs);
    }
    cJSON_Delete(root);
    return err;
}

/* ---------------- 流式 URL / 封面 / 下载 ---------------- */

esp_err_t subsonic_build_stream_url(subsonic_client_handle_t client,
                                    const char *id, const char *format,
                                    int max_bit_rate, char *url, size_t url_len)
{
    if (client == NULL || id == NULL || url == NULL || url_len == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    const char *names[3] = { "id", NULL, NULL };
    const char *values[3] = { id, NULL, NULL };
    size_t n = 1;
    char mb[16] = {0};
    if (max_bit_rate > 0) {
        snprintf(mb, sizeof(mb), "%d", max_bit_rate);
        names[n] = "maxBitRate";
        values[n] = mb;
        n++;
    }
    if (format != NULL && format[0] != '\0') {
        names[n] = "format";
        values[n] = format;
        n++;
    }
    char *extra = subsonic_build_extra_query(names, values, n);
    if (extra == NULL) {
        return ESP_ERR_NO_MEM;
    }
    char *u = NULL;
    esp_err_t err = subsonic_build_get_url(client, "stream", extra, &u);
    subsonic_free(extra);
    if (err != ESP_OK) {
        return err;
    }
    size_t len = strlen(u) + 1;
    if (len > url_len) {
        subsonic_free(u);
        return ESP_ERR_INVALID_ARG;
    }
    memcpy(url, u, len);
    subsonic_free(u);
    return ESP_OK;
}

esp_err_t subsonic_get_cover_art_to_file(subsonic_client_handle_t client,
                                         const char *id, int size,
                                         const char *path)
{
    if (client == NULL || id == NULL || path == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    char sz[16] = {0};
    const char *names[2] = { "id", NULL };
    const char *values[2] = { id, NULL };
    size_t n = 1;
    if (size > 0) {
        snprintf(sz, sizeof(sz), "%d", size);
        names[n] = "size";
        values[n] = sz;
        n++;
    }
    char *extra = subsonic_build_extra_query(names, values, n);
    if (extra == NULL) {
        return ESP_ERR_NO_MEM;
    }
    char *u = NULL;
    esp_err_t err = subsonic_build_get_url(client, "getCoverArt", extra, &u);
    subsonic_free(extra);
    if (err != ESP_OK) {
        return err;
    }
    err = http_get_to_file(client, u, path);
    subsonic_free(u);
    return err;
}

esp_err_t subsonic_download_to_file(subsonic_client_handle_t client,
                                    const char *id, const char *path)
{
    if (client == NULL || id == NULL || path == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    const char *names[] = { "id" };
    const char *values[] = { id };
    char *extra = subsonic_build_extra_query(names, values, 1);
    if (extra == NULL) {
        return ESP_ERR_NO_MEM;
    }
    char *u = NULL;
    esp_err_t err = subsonic_build_get_url(client, "download", extra, &u);
    subsonic_free(extra);
    if (err != ESP_OK) {
        return err;
    }
    err = http_get_to_file(client, u, path);
    subsonic_free(u);
    return err;
}

/* ---------------- 播放列表（只读） ---------------- */

esp_err_t subsonic_get_playlists(subsonic_client_handle_t client,
                                 subsonic_playlist_list_t *out)
{
    if (client == NULL || out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    cJSON *root = NULL;
    esp_err_t err = subsonic_request(client, "getPlaylists", NULL, &root);
    if (err != ESP_OK) {
        return err;
    }
    err = subsonic_parse_playlist_list(subsonic_container_arr(root, "playlists", "playlist"), out);
    cJSON_Delete(root);
    return err;
}

esp_err_t subsonic_get_playlist(subsonic_client_handle_t client, const char *id,
                                subsonic_playlist_t *out, subsonic_song_list_t *entries)
{
    if (client == NULL || id == NULL || out == NULL || entries == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    const char *names[] = { "id" };
    const char *values[] = { id };
    char *extra = subsonic_build_extra_query(names, values, 1);
    if (extra == NULL) {
        return ESP_ERR_NO_MEM;
    }
    cJSON *root = NULL;
    esp_err_t err = subsonic_request(client, "getPlaylist", extra, &root);
    subsonic_free(extra);
    if (err != ESP_OK) {
        return err;
    }
    cJSON *resp = subsonic_resp_obj(root);
    cJSON *pl = resp ? cJSON_GetObjectItemCaseSensitive(resp, "playlist") : NULL;
    if (pl == NULL) {
        cJSON_Delete(root);
        return ESP_FAIL;
    }
    err = subsonic_parse_playlist(pl, out);
    if (err == ESP_OK) {
        err = subsonic_parse_song_list(cJSON_GetObjectItemCaseSensitive(pl, "entry"), entries);
    }
    cJSON_Delete(root);
    return err;
}

#if CONFIG_SUBSONIC_ENABLE_PLAYLIST
/* 写入类播放列表端点：当前占位 */
esp_err_t subsonic_create_playlist(subsonic_client_handle_t client, const char *name,
                                   const char *const *song_ids, size_t song_count)
{
    (void)client;
    (void)name;
    (void)song_ids;
    (void)song_count;
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t subsonic_update_playlist(subsonic_client_handle_t client, const char *playlist_id,
                                   const char *const *song_ids_to_add, size_t add_count,
                                   const int *song_index_to_remove, size_t remove_count)
{
    (void)client;
    (void)playlist_id;
    (void)song_ids_to_add;
    (void)add_count;
    (void)song_index_to_remove;
    (void)remove_count;
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t subsonic_delete_playlist(subsonic_client_handle_t client, const char *id)
{
    (void)client;
    (void)id;
    return ESP_ERR_NOT_SUPPORTED;
}
#endif /* CONFIG_SUBSONIC_ENABLE_PLAYLIST */

#if CONFIG_SUBSONIC_ENABLE_SCROBBLE
/* 回写类端点：当前占位 */
esp_err_t subsonic_scrobble(subsonic_client_handle_t client, const char *id,
                            int time_sec, bool submission)
{
    (void)client;
    (void)id;
    (void)time_sec;
    (void)submission;
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t subsonic_set_rating(subsonic_client_handle_t client, const char *id, int rating)
{
    (void)client;
    (void)id;
    (void)rating;
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t subsonic_star(subsonic_client_handle_t client,
                        const char *const *ids, size_t count)
{
    (void)client;
    (void)ids;
    (void)count;
    return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t subsonic_unstar(subsonic_client_handle_t client,
                          const char *const *ids, size_t count)
{
    (void)client;
    (void)ids;
    (void)count;
    return ESP_ERR_NOT_SUPPORTED;
}
#endif /* CONFIG_SUBSONIC_ENABLE_SCROBBLE */