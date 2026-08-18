# esp-subsonic-client

[![Component Registry](https://components.espressif.com/components/nemo1166/subsonic_client/badge.svg)](https://components.espressif.com/components/nemo1166/subsonic_client)

面向 **乐鑫 SoC（ESP32 系列）** 的 **板级无关** Subsonic / OpenSubsonic API 客户端组件。

> 本仓库只实现 **Subsonic 协议层**（REST 封装 + 认证 + JSON 解析 + 元数据模型），
> **不包含** 音频解码、播放引擎、UI 或任何具体开发板适配——这些由使用方（如
> `esp32p4_8.8_dsi` 工程）在应用层组合。

---

## 一、项目定位

| 项 | 说明 |
| --- | --- |
| 协议 | Subsonic REST API（兼容 OpenSubsonic 扩展） |
| 目标平台 | 乐鑫 ESP32 系列（ESP32 / S3 / P4 / C6 等），板级无关 |
| 依赖 | 仅 ESP-IDF 标准组件：`esp_http_client`、`cjson`、`mbedtls`（md5） |
| 许可 | MIT（本仓库自身代码）；依赖均为宽松许可，详见下文 §六 |
| 交付形态 | ESP-IDF 组件（`components/subsonic_client`），可独立发布到 Component Registry |

**为什么只做协议层**：ESP Component Registry 无现成的 Subsonic 客户端组件，而协议层是
"一次实现、处处复用"且许可最干净的部分。解码/播放/UI 与具体产品强耦合，留在使用方工程，
避免本仓库被乐鑫专有许可或板级代码污染。

---

## 二、功能范围

### 2.1 已实现

- **认证**：token 认证（`t=md5(password+salt)` + `s=salt`，每次请求新 salt）、
  OpenSubsonic `apiKey` 认证
- **连通性**：`ping`
- **媒体库**：`getMusicFolders` / `getArtists` / `getArtist` / `getAlbum` / `getSong` /
  `getAlbumList2` / `getRandomSongs` / `search3`
- **流式播放**：`subsonic_build_stream_url()` 构建带认证参数的 `stream` URL
  （含 `format` / `maxBitRate` 参数，供播放引擎直接拉流）
- **封面 / 下载**：`getCoverArt` / `download` 落盘（自动识别并解析 JSON/XML 错误文档）
- **播放列表（只读）**：`getPlaylists` / `getPlaylist`
- **数据模型**：JSON → C 结构体（艺术家 / 专辑 / 曲目 / 播放列表 / 错误码），列表内存
  PSRAM 优先分配，提供递归释放
- **健壮性**：自动跟随 HTTP 重定向、错误码映射（`subsonic_client_get_last_error`）

> 写入类端点（`createPlaylist` / `updatePlaylist` / `deletePlaylist`、`scrobble` /
> `setRating` / `star` / `unstar`）暂为占位，返回 `ESP_ERR_NOT_SUPPORTED`。

### 2.2 明确不做（留给使用方）

- 音频解码与播放（建议：乐鑫 `esp_audio_simple_player` / `esp_player`，或第三方开源播放器）
- 封面图片解码与显示（建议：`esp_lv_decoder`）
- 任何 LVGL / UI
- 任何具体开发板适配（BSP、I2S、codec）

---

## 三、目录结构

```
esp-subsonic-client/
├── components/
│   └── subsonic_client/        # 核心组件（协议层）
│       ├── include/
│       │   ├── subsonic_client.h   # 主 API（会话、请求、回调）
│       │   └── subsonic_types.h    # 数据模型（C 结构体）
│       ├── subsonic_auth.c         # 认证参数生成（salt/token）
│       ├── subsonic_api.c          # 端点封装 + HTTP 请求
│       ├── subsonic_json.c         # cJSON 解析 → 数据模型
│       ├── subsonic_url.c          # URL 编码 / 公共参数 / URL 构建
│       ├── CMakeLists.txt
│       ├── idf_component.yml
│       ├── Kconfig
│       └── README.md           # 组件级 README（发布用）
├── examples/                  # 参考用法
│   ├── minimal_ping/          # 最小连通性（ping）
│   └── music_demo/            # 完整只读流程（浏览/stream URL/封面/播放列表）
├── tests/                     # 单元测试（宿主） + 集成测试（连真实服务器）
├── docs/
│   └── api.md                 # Subsonic 协议 + 组件 API 参考（认证/端点/模型/错误码）
├── LICENSE
├── .gitignore
└── README.md
```

> 组件已实现全部**只读**协议能力（认证、ping、媒体库、stream URL、封面/下载、播放列表），
> 并经宿主单元测试（`tests/unit/`）与真实服务器集成测试（`tests/integration/`）验证。

---

## 四、快速开始（集成到使用方工程）

### 4.1 方式一：本地路径（开发期，推荐）

在使用方工程 `CMakeLists.txt` 顶部添加：

```cmake
set(EXTRA_COMPONENT_DIRS ${CMAKE_SOURCE_DIR}/../esp-subsonic-client/components)
```

或在 `main/idf_component.yml` 用 `path:` 依赖：

```yaml
dependencies:
  subsonic_client:
    path: ../../esp-subsonic-client/components/subsonic_client
```

### 4.2 方式二：Git 子模块

```bash
git submodule add https://github.com/<you>/esp-subsonic-client.git
# 然后按方式一用 EXTRA_COMPONENT_DIRS 指向子模块的 components/
```

### 4.3 方式三：Component Registry（发布后）

```bash
idf.py add-dependency "<namespace>/subsonic_client"
```

### 4.4 最小使用示意（真实 API）

```c
#include "subsonic_client.h"

subsonic_client_config_t cfg = {
    .server = "http://192.168.1.10:4533",
    .username = "demo",
    .password = "secret",
    .client_name = "esp32p4_music",
    .api_version = "1.16.1",
};
subsonic_client_handle_t client = NULL;
subsonic_client_init(&cfg, &client);

/* 校验登录 */
subsonic_ping(client);                       /* 返回 esp_err_t；失败时用 subsonic_client_get_last_error 取码 */

/* 拉取媒体库 */
subsonic_artist_list_t artists;
subsonic_get_artists(client, 0, &artists);   /* musicFolderId=0 */

/* 播放：构建 stream URL（配合播放引擎使用） */
char url[512];
subsonic_build_stream_url(client, song_id, "mp3", 320, url, sizeof(url));

/* 封面：下载到文件（配合 esp_lv_decoder 显示） */
subsonic_get_cover_art_to_file(client, cover_id, 512, "/sdcard/covers/x.jpg");
```

---

## 五、相关文档

| 文档 | 内容 |
| --- | --- |
| [docs/api.md](docs/api.md) | Subsonic 协议 + 组件 API 参考：认证、端点清单、数据模型、错误码、架构要点 |
| [components/subsonic_client/README.md](components/subsonic_client/README.md) | 组件级说明：配置（Kconfig）、最小使用、错误码 |
| [tests/README.md](tests/README.md) | 单元测试与集成测试运行说明 |
| [examples/music_demo/README.md](examples/music_demo/README.md) | 使用示例构建与配置 |

---

## 六、许可证

本仓库自身代码采用 **MIT License**（见 [LICENSE](LICENSE)）。

> ⚠️ 注意：若使用方在播放链路中引入乐鑫 `esp_player` / `esp_audio_codec` 等组件，这些
> 组件为 **LicenseRef-Espressif-Modified-MIT**（仅限乐鑫产品使用）。本仓库的协议层不受
> 此限制，但整体产品发布前请核对全部依赖许可。