# Subsonic API 协议文档（api.md）

> 本仓库 `esp-subsonic-client` 实现的协议细节。基于 Subsonic REST API 与 OpenSubsonic 扩展。
> 参考：<https://opensubsonic.netlify.app/docs/>、<https://www.subsonic.org/pages/api.jsp>

---

## 一、协议概述

- **传输**：HTTP/HTTPS，REST 风格。
- **端点形式**：`http://<host>/rest/<endpoint>.view?<公共参数>&<业务参数>`
- **响应格式**：`f=xml`（默认）/ `f=json` / `f=jsonp`。本组件使用 **JSON**。
- **兼容服务器**：Navidrome、Airsonic/Airsonic-Advanced、gonic、Ampache、Supysonic、LMS、
  Nextcloud Music 等。

---

## 二、公共参数与认证

### 2.1 公共参数

所有端点（除二进制流）都携带以下参数：

| 参数 | 必填 | 说明 |
| --- | --- | --- |
| `u` | 是* | 用户名 |
| `p` | 是* | 密码：明文或 `enc:` 前缀 hex（1.13 前，仅测试用） |
| `t` | 是* | 认证 token：`md5(password + salt)`（1.13+，推荐） |
| `s` | 是* | 随机 salt 字符串（≥6 字符） |
| `apiKey` | 是** | OpenSubsonic 扩展：服务器生成的 API Key |
| `v` | 是 | 客户端协议版本（如 `1.16.1`） |
| `c` | 是 | 客户端标识字符串（如 `esp32p4_music`） |
| `f` | 否 | 响应格式：`xml` / `json` / `jsonp`，默认 `xml` |

> `*`：`p` 与 `t`+`s` 二选一；`**`：若用 `apiKey`，则 `u`/`p`/`t`/`s` 均不可出现。

### 2.2 认证方式选择

| 方式 | 参数 | 适用 |
| --- | --- | --- |
| **token 认证（推荐）** | `t` + `s` | 密码不明文传输；服务器需支持 1.13+ |
| 明文/hex 密码 | `p` | 仅测试/调试 |
| API Key | `apiKey` | OpenSubsonic 服务器（如 Navidrome 新版） |

**token 计算**：

```
salt = 随机字符串（≥6 字符，如 "c19b2d"）
token = md5(password + salt)   # 小写 hex，UTF-8 编码
```

示例：`password="sesame"`、`salt="c19b2d"` → `token=26719a1196d2a940705a59634eb18eab`

```
GET /rest/ping.view?u=joe&t=26719a1196d2a940705a59634eb18eab&s=c19b2d&v=1.13.0&c=AwesomeClientName&f=json
```

### 2.3 组件内实现要点

- `subsonic_auth.c`：生成随机 salt（`esp_random` 或 `mbedtls` 随机源），计算 md5。
- 每次请求生成**新 salt**（不缓存），保证 token 一次性。
- URL 参数需 **URL 编码**（用户名/密码/查询词可能含特殊字符）。

---

## 三、响应与错误处理

### 3.1 成功响应

```json
{
  "subsonic-response": {
    "status": "ok",
    "version": "1.16.1",
    "type": "AwesomeServerName",
    "serverVersion": "0.1.3",
    "openSubsonic": true
  }
}
```

### 3.2 失败响应

```json
{
  "subsonic-response": {
    "status": "failed",
    "version": "1.16.1",
    "error": { "code": 40, "message": "Wrong username or password" }
  }
}
```

### 3.3 错误码

| 码 | 含义 |
| --- | --- |
| 0 | 通用错误 |
| 10 | 缺少必填参数 |
| 20 | 协议版本不兼容（客户端需升级） |
| 30 | 协议版本不兼容（服务器需升级） |
| 40 | 用户名或密码错误 |
| 41 | 不支持 token 认证（如 LDAP 用户） |
| 42 | 提供的认证机制不受支持 |
| 43 | 提供了多个冲突的认证参数 |
| 44 | 无效 API Key |
| 50 | 用户无权执行该操作 |
| 60 | 试用期结束，需升级 |
| 70 | 请求的数据不存在 |

**本地错误（组件内部，非 Subsonic 定义）**：

| 返回 | 含义 |
| --- | --- |
| `ESP_OK` | 成功 |
| `ESP_FAIL` | 服务端 `status=failed`（`code` 存入 handle，用 `subsonic_client_get_last_error()` 取回）或响应解析失败 |
| `ESP_ERR_NO_MEM` | 内存不足 / JSON 响应超 `SUBSONIC_MAX_RESPONSE_SIZE` |
| `ESP_ERR_TIMEOUT` | HTTP 超时 |
| `ESP_ERR_INVALID_ARG` | 参数非法（如空 id / handle 为 NULL） |
| `ESP_ERR_INVALID_STATE` | 未初始化 / 已销毁 |

### 3.4 二进制端点错误

`stream` / `getCoverArt` 出错时返回错误文档（HTTP 状态常为 200）。文档规定为 **XML 错误文档**
（Content-Type 以 `text/xml` 开头），但部分服务器（如 Navidrome，在 `f=json` 时）返回
**JSON 错误文档**（Content-Type `application/json`，结构与 §3.2 一致）。
组件按 Content-Type 区分：`xml/json/html/text` 开头视为错误文档并提取 `code/message`
（JSON 走 `subsonic-response` 解析，XML 走属性扫描），其余类型视为音频/图片二进制数据。

---

## 四、端点清单

> 标注：`[OS]` = OpenSubsonic 扩展；`[bin]` = 返回二进制。

### 4.1 连通性

| 端点 | 用途 | 关键参数 | 返回 |
| --- | --- | --- | --- |
| `ping` | 连通性/登录校验 | — | `subsonic-response` |

### 4.2 媒体库

| 端点 | 用途 | 关键参数 | 返回 |
| --- | --- | --- | --- |
| `getMusicFolders` | 音乐库根目录 | — | `musicFolders[]` |
| `getArtists` | 艺术家索引 | `musicFolderId` | `artists[]`（按首字母分组） |
| `getArtist` | 艺术家 → 专辑列表 | `id` | `artist` + `album[]` |
| `getAlbum` | 专辑详情 → 曲目列表 | `id` | `album` + `song[]` |
| `getSong` | 单曲元数据 | `id` | `song` |
| `getAlbumList2` | 专辑列表（newest/random/frequent/…） | `type`, `size`, `offset` | `album[]` |
| `getRandomSongs` | 随机曲目 | `size` | `song[]` |
| `search3` [OS] | 全文搜索 | `query`, `artistCount`, `albumCount`, `songCount` | `artist[]` + `album[]` + `song[]` |

### 4.3 流式播放与封面

| 端点 | 用途 | 关键参数 | 返回 |
| --- | --- | --- | --- |
| `stream` [bin] | **音频流播放** | `id`, `maxBitRate`, `format`, `timeOffset` | 音频二进制 |
| `download` [bin] | 整文件下载 | `id` | 文件二进制 |
| `getCoverArt` [bin] | 封面图片 | `id`, `size` | JPEG/PNG 二进制 |

**`stream` 参数细节**：

| 参数 | 说明 |
| --- | --- |
| `id` | 曲目 ID（来自 `getMusicDirectory` / `getAlbum` / `getSong`） |
| `maxBitRate` | 限制码率（kbps）；0 = 不限 |
| `format` | 目标格式：`mp3` / `aac` / `ogg` / `opus` / `flac` / `wav` / `raw`（1.9+） |
| `timeOffset` | 从指定秒数开始（Transcode Offset 扩展支持音乐） |

> **嵌入式建议**：默认 `format=mp3&maxBitRate=320`（服务端转码，省 CPU/流量）；
> FLAC 用户可选 16/44.1 直推。

### 4.4 播放列表

| 端点 | 用途 | 关键参数 |
| --- | --- | --- |
| `getPlaylists` | 播放列表列表 | `username` |
| `getPlaylist` | 播放列表详情 | `id` |
| `createPlaylist` | 创建 | `name`, `songId[]` |
| `updatePlaylist` | 增删曲目 | `playlistId`, `songIdToAdd[]`, `songIndexToRemove[]` |
| `deletePlaylist` | 删除 | `id` |

### 4.5 回写（进阶）

| 端点 | 用途 | 关键参数 |
| --- | --- | --- |
| `scrobble` | 记录播放历史 | `id`, `time`, `submission` |
| `setRating` | 评分 | `id`, `rating`(1-5) |
| `star` / `unstar` | 收藏/取消 | `id[]` |

---

## 五、数据模型（C 结构体）

> 实际定义见 `include/subsonic_types.h`；以下为字段说明，对应 JSON 响应。
> 字段缺失时给默认值（字符串为 NULL，数值为 0，布尔为 false）。

### 5.1 会话配置

```c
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
```

> `api_key` 非空时忽略 `username`/`password`（apiKey 认证不携带 `u`/`p`/`t`/`s`）。
> `cert_pem` 仅对 `https://` 服务器生效；为 NULL 时不校验证书（默认，测试便利），生产建议传入服务器证书/CA。

```c
/* 不透明句柄：内部深拷贝 config 字符串，使用方释放 config 后句柄仍有效。
 * 线程安全：同一句柄不保证并发安全，请勿在多任务间并发使用；
 * 需要并发时请为每个任务创建独立句柄，或在外部自行加锁。 */
typedef struct subsonic_client *subsonic_client_handle_t;
```

### 5.2 曲目（song）

```c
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
```

### 5.3 专辑（album）

```c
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
```

### 5.4 艺术家（artist）

```c
typedef struct {
    char *id;
    char *name;
    char *cover_art;
    int   album_count;
} subsonic_artist_t;
```

### 5.5 列表容器

```c
typedef struct {
    subsonic_song_t  *items;
    size_t            count;
} subsonic_song_list_t;
/* 同理：subsonic_album_list_t / subsonic_artist_list_t */
```

### 5.6 播放列表（playlist）

```c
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
```

> `getPlaylist` 返回的条目（entry）复用 `subsonic_song_t`（含 id/title/artist/album/duration）。

### 5.7 音乐目录（musicFolder）

```c
typedef struct {
    char *id;
    char *name;
} subsonic_music_folder_t;

typedef struct {
    subsonic_music_folder_t *items;
    size_t                   count;
} subsonic_music_folder_list_t;
```

### 5.8 错误

```c
typedef struct {
    int  code;             /* Subsonic 错误码（40/50/70...） */
    char message[128];
} subsonic_error_t;
```

> 本地错误不产生 `subsonic_error_t`：网络/内存/解析错误直接以 `ESP_ERR_*` 返回。
> 仅当服务端返回 `status=failed` 时，`code` 才为 Subsonic 错误码。

---

## 六、组件 API 参考

> 实际声明见 `include/subsonic_client.h`。所有 API 返回 `esp_err_t`；服务端
> `status=failed` 时返回 `ESP_FAIL`，用 `subsonic_client_get_last_error()` 取回错误码。

```c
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

/* 播放列表（可裁剪：SUBSONIC_ENABLE_PLAYLIST） */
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

/* 回写（可裁剪：SUBSONIC_ENABLE_SCROBBLE） */
esp_err_t subsonic_scrobble(subsonic_client_handle_t client, const char *id,
                            int time_sec, bool submission);
esp_err_t subsonic_set_rating(subsonic_client_handle_t client, const char *id, int rating);
esp_err_t subsonic_star(subsonic_client_handle_t client,
                        const char *const *ids, size_t count);
esp_err_t subsonic_unstar(subsonic_client_handle_t client,
                          const char *const *ids, size_t count);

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
```

---

## 七、实现注意事项

1. **URL 编码**：所有参数值需 URL 编码（`esp_http_client` 的 query 需自行编码）。
2. **Content-Type 判断**：`stream`/`getCoverArt` 需检查响应 Content-Type 区分数据与错误。
3. **内存**：列表/字符串用 `heap_caps_malloc(..., MALLOC_CAP_SPIRAM)`（PSRAM 优先，
   fallback 内部 RAM）分配，提供对应 free（递归释放内嵌字段）；字符串字段用深拷贝，
   不引用响应缓冲。
4. **超时**：元数据请求短超时（如 5s）；流式 URL 构建不发起请求，无超时问题。
5. **TLS**：HTTPS 用 IDF 证书 bundle；自签证书需 `CONFIG_MBEDTLS_CERTIFICATE_BUNDLE_CUSTOM`
   内嵌 CA。
6. **线程安全**：组件为同步 API，同一 handle 不建议多任务并发调用；使用方自行加锁。

---

## 八、架构与设计要点

- **板级无关**：组件只依赖 IDF 标准组件（`esp_http_client` / `cjson` / `mbedtls`），
  不 include 任何 BSP / 板级头文件；网络栈由使用方初始化。
- **流式播放不经过组件转发**：`subsonic_build_stream_url()` 只构建带认证参数的
  `stream` URL，由使用方的播放引擎（如 `esp_audio_simple_player` / `esp_player`）
  直接拉流；组件保持轻量，不持有大缓冲。
- **内存所有权**：返回的列表/字符串一律由组件分配（PSRAM 优先），使用方调用
  `subsonic_*_free()` 释放；free 函数递归释放内嵌字符串字段。
- **同步阻塞 + 超时**：协议层为同步 API（调用即等待结果），由使用方决定在哪个任务调用
  （建议独立任务，避免阻塞 UI）。
- **重定向**：自动跟随 3xx（最多 5 次），支持绝对与根相对 `Location`。
- **错误返回约定**：本地错误走 `ESP_ERR_*`（网络/内存/解析），服务端 `status=failed`
  时返回 `ESP_FAIL` 并把 `subsonic_error_t` 存入 handle，用
  `subsonic_client_get_last_error()` 取回。