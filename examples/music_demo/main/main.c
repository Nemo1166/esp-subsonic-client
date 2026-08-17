/*
 * music_demo - subsonic_client 最小使用示例
 * 演示完整只读流程：初始化 -> ping -> 音乐库浏览（专辑/曲目）-> stream URL ->
 * 封面下载 -> 播放列表。所有 API 均演示了正确的内存释放。
 */
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "subsonic_client.h"

static const char *TAG = "music_demo";

static void show_err(const char *what, esp_err_t err, subsonic_client_handle_t c)
{
    if (err == ESP_FAIL) {
        subsonic_error_t serr;
        if (subsonic_client_get_last_error(c, &serr) == ESP_OK) {
            ESP_LOGE(TAG, "%s: server error code=%d msg=%s", what, serr.code, serr.message);
            return;
        }
    }
    ESP_LOGE(TAG, "%s: %s", what, esp_err_to_name(err));
}

void app_main(void)
{
    ESP_LOGI(TAG, "subsonic_client music_demo example");

    subsonic_client_config_t cfg = {
        .server = CONFIG_EXAMPLE_SERVER,
        .username = CONFIG_EXAMPLE_USERNAME,
        .password = CONFIG_EXAMPLE_PASSWORD,
        .api_key = CONFIG_EXAMPLE_API_KEY,
        .client_name = CONFIG_EXAMPLE_CLIENT_NAME,
        .api_version = CONFIG_EXAMPLE_API_VERSION,
        .timeout_ms = CONFIG_EXAMPLE_TIMEOUT_MS,
    };

    subsonic_client_handle_t c = NULL;
    esp_err_t err = subsonic_client_init(&cfg, &c);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "init failed: %s", esp_err_to_name(err));
        return;
    }

    /* 1. 连通性 / 登录校验 */
    err = subsonic_ping(c);
    if (err != ESP_OK) {
        show_err("ping", err, c);
        goto done;
    }
    ESP_LOGI(TAG, "ping OK");

    /* 2. 音乐库根目录 */
    subsonic_music_folder_list_t folders;
    err = subsonic_get_music_folders(c, &folders);
    if (err != ESP_OK) {
        show_err("getMusicFolders", err, c);
        goto done;
    }
    ESP_LOGI(TAG, "music folders: %d", (int)folders.count);
    for (size_t i = 0; i < folders.count; i++) {
        ESP_LOGI(TAG, "  [%s] %s", folders.items[i].id ? folders.items[i].id : "?",
                 folders.items[i].name ? folders.items[i].name : "?");
    }
    subsonic_music_folder_list_free(&folders);

    /* 3. 最新专辑 */
    subsonic_album_list_t albums;
    err = subsonic_get_album_list2(c, "newest", 5, 0, &albums);
    if (err != ESP_OK) {
        show_err("getAlbumList2", err, c);
        goto done;
    }
    ESP_LOGI(TAG, "newest albums: %d", (int)albums.count);
    for (size_t i = 0; i < albums.count; i++) {
        ESP_LOGI(TAG, "  [%d] %s - %s (%d)", (int)i,
                 albums.items[i].name ? albums.items[i].name : "?",
                 albums.items[i].artist ? albums.items[i].artist : "?",
                 albums.items[i].year);
    }
    if (albums.count == 0) {
        subsonic_album_list_free(&albums);
        ESP_LOGW(TAG, "no albums");
        goto done;
    }

    /* 4. 取第一张专辑的曲目 */
    subsonic_album_t album;
    subsonic_song_list_t songs;
    const char *first_album_id = albums.items[0].id;
    err = subsonic_get_album(c, first_album_id, &album, &songs);
    subsonic_album_list_free(&albums);
    if (err != ESP_OK) {
        show_err("getAlbum", err, c);
        goto done;
    }
    ESP_LOGI(TAG, "album '%s' (%d songs)", album.name ? album.name : "?", (int)songs.count);
    for (size_t i = 0; i < songs.count && i < 5; i++) {
        ESP_LOGI(TAG, "  %02d. %s (%ds)", songs.items[i].track,
                 songs.items[i].title ? songs.items[i].title : "?",
                 songs.items[i].duration);
    }
    const char *album_cover = album.cover_art;   /* 指向 album 内部，album_free 前使用 */
    const char *first_song_id = songs.count > 0 ? songs.items[0].id : NULL;

    if (first_song_id != NULL) {
        /* 5. 构建 stream URL（供播放引擎拉流） */
        char url[512];
        err = subsonic_build_stream_url(c, first_song_id, "mp3", 320, url, sizeof(url));
        if (err != ESP_OK) {
            show_err("build_stream_url", err, c);
        } else {
            ESP_LOGI(TAG, "stream URL: %s", url);
        }

        /* 6. 封面下载到文件（需要已挂载的文件系统） */
        if (CONFIG_EXAMPLE_COVER_PATH[0] != '\0' && album_cover != NULL) {
            err = subsonic_get_cover_art_to_file(c, album_cover, 512, CONFIG_EXAMPLE_COVER_PATH);
            if (err != ESP_OK) {
                show_err("getCoverArt", err, c);
            } else {
                ESP_LOGI(TAG, "cover saved to %s", CONFIG_EXAMPLE_COVER_PATH);
            }
        } else if (CONFIG_EXAMPLE_COVER_PATH[0] != '\0') {
            ESP_LOGW(TAG, "no coverArt id, skip cover download");
        }
    }

    subsonic_song_list_free(&songs);
    subsonic_album_free(&album);

    /* 7. 播放列表（只读） */
    subsonic_playlist_list_t playlists;
    err = subsonic_get_playlists(c, &playlists);
    if (err != ESP_OK) {
        show_err("getPlaylists", err, c);
    } else {
        ESP_LOGI(TAG, "playlists: %d", (int)playlists.count);
        for (size_t i = 0; i < playlists.count && i < 3; i++) {
            ESP_LOGI(TAG, "  %s (%d songs)", playlists.items[i].name ? playlists.items[i].name : "?",
                     playlists.items[i].song_count);
        }
    }
    subsonic_playlist_list_free(&playlists);

done:
    subsonic_client_deinit(c);
    ESP_LOGI(TAG, "demo done");
}