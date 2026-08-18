#pragma once

#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "subsonic_client.h"

#ifdef __cplusplus
extern "C" {
#endif

#if CONFIG_SUBSONIC_USE_PSRAM
#include "esp_heap_caps.h"
#endif

#define SUBSONIC_SALT_LEN 8      /* >= 6，满足 Subsonic 协议要求 */
#define SUBSONIC_SALT_SIZE (SUBSONIC_SALT_LEN + 1)
#define SUBSONIC_TOKEN_SIZE 33   /* md5 hex(32) + NUL */

/* 会话内部状态（不透明句柄的实际定义） */
struct subsonic_client {
    char *server;
    char *username;
    char *password;
    char *api_key;
    char *client_name;
    char *api_version;
    char *cert_pem;       /* TLS 服务器证书/CA（PEM，NUL 结尾），NULL 表示不校验 */
    int   timeout_ms;
    subsonic_error_t last_error;
    bool  has_last_error;
};

/* 内存助手：PSRAM 优先（Kconfig 启用时），free() 兼容 */
static inline void *subsonic_malloc(size_t size)
{
#if CONFIG_SUBSONIC_USE_PSRAM
    void *p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p != NULL) {
        return p;
    }
#endif
    return malloc(size);
}

static inline void subsonic_free(void *p)
{
    free(p);
}

static inline char *subsonic_strdup(const char *s)
{
    if (s == NULL) {
        return NULL;
    }
    size_t n = strlen(s) + 1;
    char *p = subsonic_malloc(n);
    if (p != NULL) {
        memcpy(p, s, n);
    }
    return p;
}

/* ---- 认证（subsonic_auth.c）---- */
void subsonic_auth_generate_salt(char *out, size_t out_size);
esp_err_t subsonic_auth_generate_token(const char *password, const char *salt,
                                       char *out, size_t out_size);

/* ---- URL 构建（subsonic_url.c）----
 * 返回字符串均由组件分配（PSRAM 优先），调用方用 subsonic_free 释放。 */
char *subsonic_url_encode(const char *s);
char *subsonic_build_extra_query(const char *const *names, const char *const *values, size_t n);
esp_err_t subsonic_build_get_url(struct subsonic_client *c, const char *endpoint,
                                 const char *extra_query, char **url_out);

/* ---- JSON 解析（subsonic_json.c）----
 * 返回的列表/字符串由组件分配（PSRAM 优先），使用方调用 subsonic_*_free 释放。
 * 传入 NULL 的 cJSON 数组按空列表处理（ESP_OK）。 */
esp_err_t subsonic_parse_song(cJSON *obj, subsonic_song_t *out);
esp_err_t subsonic_parse_album(cJSON *obj, subsonic_album_t *out);
esp_err_t subsonic_parse_artist(cJSON *obj, subsonic_artist_t *out);
esp_err_t subsonic_parse_playlist(cJSON *obj, subsonic_playlist_t *out);
esp_err_t subsonic_parse_music_folder(cJSON *obj, subsonic_music_folder_t *out);

esp_err_t subsonic_parse_song_list(cJSON *arr, subsonic_song_list_t *out);
esp_err_t subsonic_parse_album_list(cJSON *arr, subsonic_album_list_t *out);
esp_err_t subsonic_parse_artist_list(cJSON *arr, subsonic_artist_list_t *out);
esp_err_t subsonic_parse_playlist_list(cJSON *arr, subsonic_playlist_list_t *out);
esp_err_t subsonic_parse_music_folder_list(cJSON *arr, subsonic_music_folder_list_t *out);

/* getArtists 返回 index[] -> artist[] 嵌套，扁平化为 artist_list */
esp_err_t subsonic_parse_artist_index(cJSON *index_arr, subsonic_artist_list_t *out);

/* 解析 subsonic-response 状态与错误；成功时 *out_root 为整棵 JSON（调用方 cJSON_Delete） */
esp_err_t subsonic_parse_response(struct subsonic_client *c, const char *body, cJSON **out_root);
cJSON *subsonic_resp_obj(const cJSON *root);
cJSON *subsonic_container_arr(cJSON *root, const char *container, const char *list);

#ifdef __cplusplus
}
#endif