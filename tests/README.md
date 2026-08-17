# 测试说明

| 目录 | 类型 | 依赖 | 说明 |
| --- | --- | --- | --- |
| `unit/` | 宿主单元测试（C，MSVC） | VS2022 BuildTools | 认证向量 / JSON 解析 / URL 构建 / 错误映射；编译并运行真实组件源码 |
| `integration/` | 集成测试（Python） | 真实 Subsonic 服务器 | 认证流程 + 全部只读端点实测 |
| `run_all.ps1` | 一键运行 | 上述两者 | `-SkipIntegration` 跳过集成测试 |

## 单元测试

- 编译/运行：`pwsh -File tests/run_all.ps1 -SkipIntegration` 或
  `cmd /c tests\unit\build.bat && tests\unit\build\unit_tests.exe`
- 直接编译被测组件源码：`subsonic_auth.c` / `subsonic_json.c` / `subsonic_url.c`（不含
  `subsonic_api.c`，其依赖 esp_http_client，仅走固件编译）。
- `shims/` 提供 `esp_err.h` / `sdkconfig.h` / `esp_random.h` / `esp_log.h` 宿主替身；
  `mbedtls/md5.h` + `md5.c` 为独立参考实现（RFC 1321，公共领域），用于交叉验证
  token 拼接逻辑（固件侧用真正的 mbedtls MD5）。
- `cjson/` 直接复用 IDF 自带的 cJSON 源码。

## 集成测试

需要真实 Subsonic 兼容服务器（Navidrome 等）。连接信息默认读取仓库根 `tmp/server_info.cfg`
（`SERVER_HOST` / `SERVER_USERNAME` / `SERVER_PASSWORD`），也可命令行传入：

```bash
python tests/integration/protocol_test.py http://host:port user pass
python tests/integration/api_test.py        http://host:port user pass
```

覆盖：官方认证向量、token/明文/错误密码/缺参、getMusicFolders、getArtists/getArtist、
getAlbumList2、getAlbum、getSong、getRandomSongs、search3、getPlaylists/getPlaylist、
stream URL（Range 拉流）、getCoverArt（图片 + 错误 JSON 识别）。