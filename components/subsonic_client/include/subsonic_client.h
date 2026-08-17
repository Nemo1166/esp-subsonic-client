#pragma once

#include <stddef.h>
#include "esp_err.h"
#include "sdkconfig.h"
#include "subsonic_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 生命周期 */
esp_err_t subsonic_client_init(const subsonic_client_config_t *cfg,
                               subsonic_client_handle_t *out);
esp_err_t subsonic_client_deinit(subsonic_client_handle_t client);

/* 连通性 */
esp_err_t subsonic_ping(subsonic_client_handle_t client);

/* 错误取回：返回上一次服务端错误（仅当返回值为 ESP_FAIL 时有意义） */
esp_err_t subsonic_client_get_last_error(subsonic_client_handle_t client,
                                         subsonic_error_t *out);

/* 媒体库 */
esp_err_t subsonic_get_music_folders(subsonic_client_handle_t client,
                                     subsonic_music_folder_list_t *out);
esp_err_t subsonic_get_artists(subsonic_client_handle_t client, int folder_id,
                               subsonic_artist_list_t *out);
esp_err_t subsonic_get_artist(subsonic_client_handle_t client, const char *id,
                              subsonic_artist_t *out, subsonic_album_list_t *albums);
esp_err_t subsonic_get_album(subsonic_client_handle_t client, const char *id,
                             subsonic_album_t *out, subsonic_song_list_t *songs);
esp_err_t subsonic_get_song(subsonic_client_handle_t client, const char *id,
                            subsonic_song_t *out);
esp_err_t subsonic_get_album_list2(subsonic_client_handle_t client, const char *type,
                                   int size, int offset, subsonic_album_list_t *out);
esp_err_t subsonic_get_random_songs(subsonic_client_handle_t client, int size,
                                    subsonic_song_list_t *out);
esp_err_t subsonic_search3(subsonic_client_handle_t client, const char *query,
                           subsonic_artist_list_t *artists,
                           subsonic_album_list_t *albums,
                           subsonic_song_list_t *songs);

/* 流式播放：构建带认证的 stream URL（配合播放引擎，不发请求） */
esp_err_t subsonic_build_stream_url(subsonic_client_handle_t client,
                                    const char *id, const char *format,
                                    int max_bit_rate, char *url, size_t url_len);

/* 封面：下载到文件 */
esp_err_t subsonic_get_cover_art_to_file(subsonic_client_handle_t client,
                                         const char *id, int size,
                                         const char *path);

/* 整文件下载到本地 */
esp_err_t subsonic_download_to_file(subsonic_client_handle_t client,
                                    const char *id, const char *path);

#if CONFIG_SUBSONIC_ENABLE_PLAYLIST
/* 播放列表 */
esp_err_t subsonic_get_playlists(subsonic_client_handle_t client,
                                 subsonic_playlist_list_t *out);
esp_err_t subsonic_get_playlist(subsonic_client_handle_t client, const char *id,
                                subsonic_playlist_t *out, subsonic_song_list_t *entries);
esp_err_t subsonic_create_playlist(subsonic_client_handle_t client, const char *name,
                                   const char *const *song_ids, size_t song_count);
esp_err_t subsonic_update_playlist(subsonic_client_handle_t client, const char *playlist_id,
                                   const char *const *song_ids_to_add, size_t add_count,
                                   const int *song_index_to_remove, size_t remove_count);
esp_err_t subsonic_delete_playlist(subsonic_client_handle_t client, const char *id);
#endif /* CONFIG_SUBSONIC_ENABLE_PLAYLIST */

#if CONFIG_SUBSONIC_ENABLE_SCROBBLE
/* 回写 */
esp_err_t subsonic_scrobble(subsonic_client_handle_t client, const char *id,
                            int time_sec, bool submission);
esp_err_t subsonic_set_rating(subsonic_client_handle_t client, const char *id, int rating);
esp_err_t subsonic_star(subsonic_client_handle_t client,
                        const char *const *ids, size_t count);
esp_err_t subsonic_unstar(subsonic_client_handle_t client,
                          const char *const *ids, size_t count);
#endif /* CONFIG_SUBSONIC_ENABLE_SCROBBLE */

/* 释放（递归释放内嵌字符串字段） */
void subsonic_song_free(subsonic_song_t *song);
void subsonic_album_free(subsonic_album_t *album);
void subsonic_artist_free(subsonic_artist_t *artist);
void subsonic_playlist_free(subsonic_playlist_t *playlist);
void subsonic_song_list_free(subsonic_song_list_t *list);
void subsonic_album_list_free(subsonic_album_list_t *list);
void subsonic_artist_list_free(subsonic_artist_list_t *list);
void subsonic_playlist_list_free(subsonic_playlist_list_t *list);
void subsonic_music_folder_list_free(subsonic_music_folder_list_t *list);

#ifdef __cplusplus
}
#endif