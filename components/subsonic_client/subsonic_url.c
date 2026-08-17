/*
 * subsonic_url.c - URL 编码 / 业务参数 / 公共参数 / GET URL 构建
 * 与 esp_http_client 解耦，便于宿主单元测试。
 */
#include "subsonic_priv.h"

#include <stdio.h>

/* 标准 URL 百分号编码：保留 unreserved（A-Z a-z 0-9 - _ . ~），其余 %XX */
char *subsonic_url_encode(const char *s)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t len = strlen(s);
    char *out = subsonic_malloc(len * 3 + 1);
    if (out == NULL) {
        return NULL;
    }
    size_t j = 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out[j++] = (char)c;
        } else {
            out[j++] = '%';
            out[j++] = hex[c >> 4];
            out[j++] = hex[c & 0x0f];
        }
    }
    out[j] = '\0';
    return out;
}

/* 构建业务参数串：name1=v1&name2=v2...（值 URL 编码） */
char *subsonic_build_extra_query(const char *const *names, const char *const *values, size_t n)
{
    size_t total = 1;
    for (size_t i = 0; i < n; i++) {
        total += strlen(names[i]) + 1 + strlen(values[i]) * 3 + 1;
    }
    char *out = subsonic_malloc(total);
    if (out == NULL) {
        return NULL;
    }
    size_t pos = 0;
    for (size_t i = 0; i < n; i++) {
        char *enc = subsonic_url_encode(values[i]);
        if (enc == NULL) {
            subsonic_free(out);
            return NULL;
        }
        int w = snprintf(out + pos, total - pos, "%s%s=%s", i ? "&" : "",
                         names[i], enc);
        subsonic_free(enc);
        if (w < 0 || (size_t)w >= total - pos) {
            subsonic_free(out);
            return NULL;
        }
        pos += (size_t)w;
    }
    return out;
}

/* 公共参数（token 认证或 apiKey 认证） */
static char *assemble_query(const struct subsonic_client *c, const char *salt,
                            const char *token)
{
    char *enc_u = NULL;
    char *enc_v = subsonic_url_encode(c->api_version);
    char *enc_c = subsonic_url_encode(c->client_name);
    char *query = NULL;

    if (enc_v == NULL || enc_c == NULL) {
        goto out;
    }

    if (c->api_key != NULL && c->api_key[0] != '\0') {
        char *enc_k = subsonic_url_encode(c->api_key);
        if (enc_k == NULL) {
            goto out;
        }
        size_t n = strlen(enc_k) + strlen(enc_v) + strlen(enc_c) + 32;
        query = subsonic_malloc(n);
        if (query != NULL) {
            snprintf(query, n, "apiKey=%s&v=%s&c=%s&f=json", enc_k, enc_v, enc_c);
        }
        subsonic_free(enc_k);
    } else {
        enc_u = subsonic_url_encode(c->username);
        if (enc_u == NULL) {
            goto out;
        }
        size_t n = strlen(enc_u) + strlen(enc_v) + strlen(enc_c) +
                   strlen(token) + strlen(salt) + 32;
        query = subsonic_malloc(n);
        if (query != NULL) {
            snprintf(query, n, "u=%s&t=%s&s=%s&v=%s&c=%s&f=json",
                     enc_u, token, salt, enc_v, enc_c);
        }
    }

out:
    subsonic_free(enc_u);
    subsonic_free(enc_v);
    subsonic_free(enc_c);
    return query;
}

/* 构建完整 GET URL（含认证公共参数），*url_out 需 subsonic_free */
esp_err_t subsonic_build_get_url(struct subsonic_client *c, const char *endpoint,
                                 const char *extra_query, char **url_out)
{
    char salt[SUBSONIC_SALT_SIZE];
    char token[SUBSONIC_TOKEN_SIZE];

    if (c->api_key == NULL || c->api_key[0] == '\0') {
        subsonic_auth_generate_salt(salt, sizeof(salt));
        esp_err_t err = subsonic_auth_generate_token(c->password, salt, token, sizeof(token));
        if (err != ESP_OK) {
            return err;
        }
    } else {
        salt[0] = '\0';
        token[0] = '\0';
    }

    char *query = assemble_query(c, salt, token);
    if (query == NULL) {
        return ESP_ERR_NO_MEM;
    }

    size_t n = strlen(c->server) + strlen("/rest/") + strlen(endpoint) +
               strlen(".view?") + strlen(query) + 1;
    if (extra_query != NULL && extra_query[0] != '\0') {
        n += 1 + strlen(extra_query);
    }
    char *url = subsonic_malloc(n);
    if (url == NULL) {
        subsonic_free(query);
        return ESP_ERR_NO_MEM;
    }
    if (extra_query != NULL && extra_query[0] != '\0') {
        snprintf(url, n, "%s/rest/%s.view?%s&%s", c->server, endpoint, query, extra_query);
    } else {
        snprintf(url, n, "%s/rest/%s.view?%s", c->server, endpoint, query);
    }
    subsonic_free(query);
    *url_out = url;
    return ESP_OK;
}