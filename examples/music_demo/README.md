# music_demo

`subsonic_client` 的最小使用示例，演示完整**只读**流程：

初始化 → `ping` → 音乐库根目录 → 最新专辑 → 专辑曲目 → 构建 `stream` URL →
封面下载（可选）→ 播放列表。

## 构建

```bash
idf.py set-target esp32s3        # 或 esp32 / esp32p4 等
idf.py menuconfig                # Example Configuration
idf.py build
idf.py -p PORT flash monitor
```

## 配置（menuconfig → Example Configuration）

| 项 | 说明 |
| --- | --- |
| `EXAMPLE_SERVER` | Subsonic 服务器地址，如 `http://192.168.1.10:4533` |
| `EXAMPLE_USERNAME` / `EXAMPLE_PASSWORD` | 账号（token 认证，不明文传输） |
| `EXAMPLE_API_KEY` | 可选；填写后忽略用户名/密码（OpenSubsonic apiKey 认证） |
| `EXAMPLE_CLIENT_NAME` / `EXAMPLE_API_VERSION` | 公共参数 `c` / `v` |
| `EXAMPLE_TIMEOUT_MS` | HTTP 超时 |
| `EXAMPLE_COVER_PATH` | 封面保存路径，如 `/sdcard/cover.jpg`；留空则跳过封面下载 |

也可直接写入 `sdkconfig`：

```bash
echo 'CONFIG_EXAMPLE_SERVER="http://192.168.1.10:4533"' >> sdkconfig
echo 'CONFIG_EXAMPLE_USERNAME="nemo"' >> sdkconfig
echo 'CONFIG_EXAMPLE_PASSWORD="1166"' >> sdkconfig
```

## 预期输出（片段）

```
I (xxx) music_demo: ping OK
I (xxx) music_demo: music folders: 1
I (xxx) music_demo:   [1] Music Library
I (xxx) music_demo: newest albums: 5
I (xxx) music_demo:   [0] Zeroth Directive Vol. 1 - 塞壬唱片-MSR (2026)
I (xxx) music_demo: album 'Zeroth Directive Vol. 1' (37 songs)
I (xxx) music_demo:   01. Protocol Flow 协议流 (214s)
I (xxx) music_demo: stream URL: http://192.168.1.10:4533/rest/stream.view?u=...&t=...&s=...&f=json&id=...&maxBitRate=320&format=mp3
I (xxx) music_demo: playlists: 3
I (xxx) music_demo: demo done
```

> `EXAMPLE_COVER_PATH` 需指向**已挂载且可写**的文件系统（如 SD 卡），否则封面步骤报错。