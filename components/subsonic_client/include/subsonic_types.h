#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 会话配置（见 docs/api.md §5.1） */
typedef struct {
    const char *server;        /* 如 "http://192.168.1.10:4533" */
    const char *username;
    const char *password;      /* 或 api_key（二选一） */
    const char *api_key;       /* OpenSubsonic API Key（可选） */
    const char *client_name;   /* 如 "esp32p4_music" */
    const char *api_version;   /* 如 "1.16.1" */
    const char *cert_pem;      /* TLS 服务器证书/CA（PEM，NUL 结尾），NULL 表示不校验（默认） */
    int         timeout_ms;    /* HTTP 超时 */
} subsonic_client_config_t;

/* 不透明句柄：内部深拷贝 config 字符串，使用方释放 config 后句柄仍有效。
 * 线程安全：同一句柄不保证并发安全，请勿在多任务间并发使用；
 * 需要并发时请为每个任务创建独立句柄，或在外部自行加锁。 */
typedef struct subsonic_client *subsonic_client_handle_t;

/* 曲目（song） */
typedef struct {
    char *id;
    char *parent;          /* 所属目录/专辑 id */
    char *title;
    char *album;
    char *artist;
    int   track;           /* 曲目号 */
    int   year;
    char *genre;
    int   duration;        /* 秒 */
    char *cover_art;       /* 封面 id（用于 getCoverArt） */
    int   size;            /* 字节 */
    char *suffix;          /* 文件扩展名 */
    char *content_type;    /* MIME */
    int   bit_rate;        /* kbps */
    int   play_count;
    int   rating;          /* 0-5 */
    bool  starred;
} subsonic_song_t;

/* 专辑（album） */
typedef struct {
    char *id;
    char *name;
    char *artist;
    char *artist_id;
    int   song_count;
    int   duration;
    int   year;
    char *cover_art;
    bool  starred;
} subsonic_album_t;

/* 艺术家（artist） */
typedef struct {
    char *id;
    char *name;
    char *cover_art;
    int   album_count;
} subsonic_artist_t;

/* 列表容器 */
typedef struct {
    subsonic_song_t *items;
    size_t           count;
} subsonic_song_list_t;

typedef struct {
    subsonic_album_t *items;
    size_t            count;
} subsonic_album_list_t;

typedef struct {
    subsonic_artist_t *items;
    size_t             count;
} subsonic_artist_list_t;

/* 播放列表（playlist） */
typedef struct {
    char *id;
    char *name;
    char *comment;
    char *owner;
    int   song_count;
    int   duration;          /* 秒 */
    char *cover_art;
} subsonic_playlist_t;

typedef struct {
    subsonic_playlist_t *items;
    size_t               count;
} subsonic_playlist_list_t;

/* 音乐目录（musicFolder） */
typedef struct {
    char *id;
    char *name;
} subsonic_music_folder_t;

typedef struct {
    subsonic_music_folder_t *items;
    size_t                   count;
} subsonic_music_folder_list_t;

/* 错误：仅当服务端 status=failed 时产生 */
typedef struct {
    int  code;             /* Subsonic 错误码（40/50/70...） */
    char message[128];
} subsonic_error_t;

#ifdef __cplusplus
}
#endif