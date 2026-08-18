/*
 * subsonic_json.c - cJSON 解析 → 数据模型 + 内存释放 + subsonic-response 状态解析
 * 字段命名遵循 Subsonic JSON（camelCase），容错缺失字段（默认值/空）。
 */
#include "subsonic_priv.h"

#include <stdio.h>
#include <string.h>
#include "esp_log.h"

static const char *TAG = "subsonic";

/* ---------------- 基础字段提取 ---------------- */

static char *dup_str(cJSON *obj, const char *field)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, field);
    if (cJSON_IsString(item) && item->valuestring != NULL) {
        return subsonic_strdup(item->valuestring);
    }
    return NULL;
}

/* id 字段：字符串或数字（Navidrome 的 musicFolder.id 为数字）都转成字符串 */
static char *dup_id(cJSON *obj, const char *field)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, field);
    if (cJSON_IsString(item) && item->valuestring != NULL) {
        return subsonic_strdup(item->valuestring);
    }
    if (cJSON_IsNumber(item)) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%d", (int)item->valuedouble);
        return subsonic_strdup(buf);
    }
    return NULL;
}

static int get_int(cJSON *obj, const char *field)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, field);
    if (cJSON_IsNumber(item)) {
        return (int)item->valuedouble;
    }
    return 0;
}

static bool get_bool(cJSON *obj, const char *field)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, field);
    return cJSON_IsBool(item) && cJSON_IsTrue(item);
}

/* ---------------- 单对象解析 ---------------- */

esp_err_t subsonic_parse_song(cJSON *obj, subsonic_song_t *out)
{
    if (obj == NULL || out == NULL || !cJSON_IsObject(obj)) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(out, 0, sizeof(*out));
    out->id = dup_str(obj, "id");
    out->parent = dup_str(obj, "parent");
    out->title = dup_str(obj, "title");
    out->album = dup_str(obj, "album");
    out->artist = dup_str(obj, "artist");
    out->track = get_int(obj, "track");
    out->year = get_int(obj, "year");
    out->genre = dup_str(obj, "genre");
    out->duration = get_int(obj, "duration");
    out->cover_art = dup_str(obj, "coverArt");
    out->size = get_int(obj, "size");
    out->suffix = dup_str(obj, "suffix");
    out->content_type = dup_str(obj, "contentType");
    out->bit_rate = get_int(obj, "bitRate");
    out->play_count = get_int(obj, "playCount");
    out->rating = get_int(obj, "rating");
    out->starred = get_bool(obj, "starred");
    return ESP_OK;
}

esp_err_t subsonic_parse_album(cJSON *obj, subsonic_album_t *out)
{
    if (obj == NULL || out == NULL || !cJSON_IsObject(obj)) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(out, 0, sizeof(*out));
    out->id = dup_str(obj, "id");
    out->name = dup_str(obj, "name");
    out->artist = dup_str(obj, "artist");
    out->artist_id = dup_str(obj, "artistId");
    out->song_count = get_int(obj, "songCount");
    out->duration = get_int(obj, "duration");
    out->year = get_int(obj, "year");
    out->cover_art = dup_str(obj, "coverArt");
    out->starred = get_bool(obj, "starred");
    return ESP_OK;
}

esp_err_t subsonic_parse_artist(cJSON *obj, subsonic_artist_t *out)
{
    if (obj == NULL || out == NULL || !cJSON_IsObject(obj)) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(out, 0, sizeof(*out));
    out->id = dup_str(obj, "id");
    out->name = dup_str(obj, "name");
    out->cover_art = dup_str(obj, "coverArt");
    out->album_count = get_int(obj, "albumCount");
    return ESP_OK;
}

esp_err_t subsonic_parse_playlist(cJSON *obj, subsonic_playlist_t *out)
{
    if (obj == NULL || out == NULL || !cJSON_IsObject(obj)) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(out, 0, sizeof(*out));
    out->id = dup_str(obj, "id");
    out->name = dup_str(obj, "name");
    out->comment = dup_str(obj, "comment");
    out->owner = dup_str(obj, "owner");
    out->song_count = get_int(obj, "songCount");
    out->duration = get_int(obj, "duration");
    out->cover_art = dup_str(obj, "coverArt");
    return ESP_OK;
}

esp_err_t subsonic_parse_music_folder(cJSON *obj, subsonic_music_folder_t *out)
{
    if (obj == NULL || out == NULL || !cJSON_IsObject(obj)) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(out, 0, sizeof(*out));
    out->id = dup_id(obj, "id");
    out->name = dup_str(obj, "name");
    return ESP_OK;
}

/* ---------------- 列表解析 ---------------- */

/* parse_list 回调：void 返回 + void* 输出的显式类型包装，避免函数指针类型强转 */
typedef void (*list_item_fn)(cJSON *obj, void *out);

static void parse_song_item(cJSON *obj, void *out)
{
    subsonic_parse_song(obj, (subsonic_song_t *)out);
}
static void parse_album_item(cJSON *obj, void *out)
{
    subsonic_parse_album(obj, (subsonic_album_t *)out);
}
static void parse_artist_item(cJSON *obj, void *out)
{
    subsonic_parse_artist(obj, (subsonic_artist_t *)out);
}
static void parse_playlist_item(cJSON *obj, void *out)
{
    subsonic_parse_playlist(obj, (subsonic_playlist_t *)out);
}
static void parse_music_folder_item(cJSON *obj, void *out)
{
    subsonic_parse_music_folder(obj, (subsonic_music_folder_t *)out);
}

static esp_err_t parse_list(cJSON *arr, void *items, size_t item_size, size_t n,
                            list_item_fn parse_one)
{
    if (n == 0) {
        return ESP_OK;
    }
    if (items == NULL) {
        return ESP_ERR_NO_MEM;
    }
    memset(items, 0, item_size * n);
    size_t i = 0;
    cJSON *it = NULL;
    cJSON_ArrayForEach(it, arr) {
        if (i >= n) {
            break;
        }
        parse_one(it, (char *)items + i * item_size);
        i++;
    }
    return ESP_OK;
}

esp_err_t subsonic_parse_song_list(cJSON *arr, subsonic_song_list_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    out->items = NULL;
    out->count = 0;
    if (arr == NULL || !cJSON_IsArray(arr)) {
        return ESP_OK;
    }
    size_t n = (size_t)cJSON_GetArraySize(arr);
    if (n == 0) {
        return ESP_OK;
    }
    out->items = subsonic_malloc(sizeof(subsonic_song_t) * n);
    esp_err_t err = parse_list(arr, out->items, sizeof(subsonic_song_t), n,
                               parse_song_item);
    if (err != ESP_OK) {
        subsonic_free(out->items);
        out->items = NULL;
        return err;
    }
    out->count = n;
    return ESP_OK;
}

esp_err_t subsonic_parse_album_list(cJSON *arr, subsonic_album_list_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    out->items = NULL;
    out->count = 0;
    if (arr == NULL || !cJSON_IsArray(arr)) {
        return ESP_OK;
    }
    size_t n = (size_t)cJSON_GetArraySize(arr);
    if (n == 0) {
        return ESP_OK;
    }
    out->items = subsonic_malloc(sizeof(subsonic_album_t) * n);
    esp_err_t err = parse_list(arr, out->items, sizeof(subsonic_album_t), n,
                               parse_album_item);
    if (err != ESP_OK) {
        subsonic_free(out->items);
        out->items = NULL;
        return err;
    }
    out->count = n;
    return ESP_OK;
}

esp_err_t subsonic_parse_artist_list(cJSON *arr, subsonic_artist_list_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    out->items = NULL;
    out->count = 0;
    if (arr == NULL || !cJSON_IsArray(arr)) {
        return ESP_OK;
    }
    size_t n = (size_t)cJSON_GetArraySize(arr);
    if (n == 0) {
        return ESP_OK;
    }
    out->items = subsonic_malloc(sizeof(subsonic_artist_t) * n);
    esp_err_t err = parse_list(arr, out->items, sizeof(subsonic_artist_t), n,
                               parse_artist_item);
    if (err != ESP_OK) {
        subsonic_free(out->items);
        out->items = NULL;
        return err;
    }
    out->count = n;
    return ESP_OK;
}

esp_err_t subsonic_parse_playlist_list(cJSON *arr, subsonic_playlist_list_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    out->items = NULL;
    out->count = 0;
    if (arr == NULL || !cJSON_IsArray(arr)) {
        return ESP_OK;
    }
    size_t n = (size_t)cJSON_GetArraySize(arr);
    if (n == 0) {
        return ESP_OK;
    }
    out->items = subsonic_malloc(sizeof(subsonic_playlist_t) * n);
    esp_err_t err = parse_list(arr, out->items, sizeof(subsonic_playlist_t), n,
                               parse_playlist_item);
    if (err != ESP_OK) {
        subsonic_free(out->items);
        out->items = NULL;
        return err;
    }
    out->count = n;
    return ESP_OK;
}

esp_err_t subsonic_parse_music_folder_list(cJSON *arr, subsonic_music_folder_list_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    out->items = NULL;
    out->count = 0;
    if (arr == NULL || !cJSON_IsArray(arr)) {
        return ESP_OK;
    }
    size_t n = (size_t)cJSON_GetArraySize(arr);
    if (n == 0) {
        return ESP_OK;
    }
    out->items = subsonic_malloc(sizeof(subsonic_music_folder_t) * n);
    esp_err_t err = parse_list(arr, out->items, sizeof(subsonic_music_folder_t), n,
                               parse_music_folder_item);
    if (err != ESP_OK) {
        subsonic_free(out->items);
        out->items = NULL;
        return err;
    }
    out->count = n;
    return ESP_OK;
}

/* getArtists：index[] 内嵌套 artist[]，扁平化为一个 artist_list */
esp_err_t subsonic_parse_artist_index(cJSON *index_arr, subsonic_artist_list_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    out->items = NULL;
    out->count = 0;
    if (index_arr == NULL || !cJSON_IsArray(index_arr)) {
        return ESP_OK;
    }

    size_t n = 0;
    cJSON *idx = NULL;
    cJSON_ArrayForEach(idx, index_arr) {
        cJSON *arr = cJSON_GetObjectItemCaseSensitive(idx, "artist");
        if (cJSON_IsArray(arr)) {
            n += (size_t)cJSON_GetArraySize(arr);
        }
    }
    if (n == 0) {
        return ESP_OK;
    }

    subsonic_artist_t *items = subsonic_malloc(sizeof(subsonic_artist_t) * n);
    if (items == NULL) {
        return ESP_ERR_NO_MEM;
    }
    memset(items, 0, sizeof(subsonic_artist_t) * n);

    size_t i = 0;
    cJSON_ArrayForEach(idx, index_arr) {
        cJSON *arr = cJSON_GetObjectItemCaseSensitive(idx, "artist");
        if (!cJSON_IsArray(arr)) {
            continue;
        }
        cJSON *it = NULL;
        cJSON_ArrayForEach(it, arr) {
            if (i >= n) {
                break;
            }
            subsonic_parse_artist(it, &items[i]);
            i++;
        }
    }
    out->items = items;
    out->count = i;
    return ESP_OK;
}

/* ---------------- subsonic-response 状态/错误解析 ---------------- */

cJSON *subsonic_resp_obj(const cJSON *root)
{
    return cJSON_GetObjectItemCaseSensitive(root, "subsonic-response");
}

esp_err_t subsonic_parse_response(struct subsonic_client *c, const char *body, cJSON **out_root)
{
    cJSON *root = cJSON_Parse(body);
    if (root == NULL) {
        ESP_LOGE(TAG, "JSON parse failed: %.100s", body);
        return ESP_FAIL;
    }
    cJSON *resp = subsonic_resp_obj(root);
    cJSON *status = resp ? cJSON_GetObjectItemCaseSensitive(resp, "status") : NULL;
    if (!cJSON_IsString(status) || status->valuestring == NULL) {
        cJSON_Delete(root);
        return ESP_FAIL;
    }
    if (strcmp(status->valuestring, "ok") == 0) {
        *out_root = root;
        return ESP_OK;
    }
    if (strcmp(status->valuestring, "failed") == 0) {
        cJSON *err = cJSON_GetObjectItemCaseSensitive(resp, "error");
        c->last_error.code = 0;
        c->last_error.message[0] = '\0';
        if (cJSON_IsObject(err)) {
            cJSON *code = cJSON_GetObjectItemCaseSensitive(err, "code");
            cJSON *msg = cJSON_GetObjectItemCaseSensitive(err, "message");
            if (cJSON_IsNumber(code)) {
                c->last_error.code = (int)code->valuedouble;
            }
            if (cJSON_IsString(msg) && msg->valuestring != NULL) {
                snprintf(c->last_error.message, sizeof(c->last_error.message), "%s",
                         msg->valuestring);
            }
        }
        c->has_last_error = true;
        cJSON_Delete(root);
        return ESP_FAIL;
    }
    cJSON_Delete(root);
    return ESP_FAIL;
}

cJSON *subsonic_container_arr(cJSON *root, const char *container, const char *list)
{
    cJSON *resp = subsonic_resp_obj(root);
    cJSON *obj = resp ? cJSON_GetObjectItemCaseSensitive(resp, container) : NULL;
    return obj ? cJSON_GetObjectItemCaseSensitive(obj, list) : NULL;
}

/* ---------------- 释放 ---------------- */

void subsonic_song_free(subsonic_song_t *song)
{
    if (song == NULL) {
        return;
    }
    subsonic_free(song->id);
    subsonic_free(song->parent);
    subsonic_free(song->title);
    subsonic_free(song->album);
    subsonic_free(song->artist);
    subsonic_free(song->genre);
    subsonic_free(song->cover_art);
    subsonic_free(song->suffix);
    subsonic_free(song->content_type);
    memset(song, 0, sizeof(*song));
}

void subsonic_album_free(subsonic_album_t *album)
{
    if (album == NULL) {
        return;
    }
    subsonic_free(album->id);
    subsonic_free(album->name);
    subsonic_free(album->artist);
    subsonic_free(album->artist_id);
    subsonic_free(album->cover_art);
    memset(album, 0, sizeof(*album));
}

void subsonic_artist_free(subsonic_artist_t *artist)
{
    if (artist == NULL) {
        return;
    }
    subsonic_free(artist->id);
    subsonic_free(artist->name);
    subsonic_free(artist->cover_art);
    memset(artist, 0, sizeof(*artist));
}

void subsonic_playlist_free(subsonic_playlist_t *playlist)
{
    if (playlist == NULL) {
        return;
    }
    subsonic_free(playlist->id);
    subsonic_free(playlist->name);
    subsonic_free(playlist->comment);
    subsonic_free(playlist->owner);
    subsonic_free(playlist->cover_art);
    memset(playlist, 0, sizeof(*playlist));
}

void subsonic_song_list_free(subsonic_song_list_t *list)
{
    if (list == NULL) {
        return;
    }
    for (size_t i = 0; i < list->count; i++) {
        subsonic_song_free(&list->items[i]);
    }
    subsonic_free(list->items);
    list->items = NULL;
    list->count = 0;
}

void subsonic_album_list_free(subsonic_album_list_t *list)
{
    if (list == NULL) {
        return;
    }
    for (size_t i = 0; i < list->count; i++) {
        subsonic_album_free(&list->items[i]);
    }
    subsonic_free(list->items);
    list->items = NULL;
    list->count = 0;
}

void subsonic_artist_list_free(subsonic_artist_list_t *list)
{
    if (list == NULL) {
        return;
    }
    for (size_t i = 0; i < list->count; i++) {
        subsonic_artist_free(&list->items[i]);
    }
    subsonic_free(list->items);
    list->items = NULL;
    list->count = 0;
}

void subsonic_playlist_list_free(subsonic_playlist_list_t *list)
{
    if (list == NULL) {
        return;
    }
    for (size_t i = 0; i < list->count; i++) {
        subsonic_playlist_free(&list->items[i]);
    }
    subsonic_free(list->items);
    list->items = NULL;
    list->count = 0;
}

void subsonic_music_folder_list_free(subsonic_music_folder_list_t *list)
{
    if (list == NULL) {
        return;
    }
    for (size_t i = 0; i < list->count; i++) {
        subsonic_free(list->items[i].id);
        subsonic_free(list->items[i].name);
    }
    subsonic_free(list->items);
    list->items = NULL;
    list->count = 0;
}