# minimal_ping

最小示例：初始化 `subsonic_client` 并对服务器执行 `ping`。

## 构建

```bash
# 在本目录
idf.py set-target esp32s3        # 或 esp32 / esp32p4 等
idf.py menuconfig                # 配置服务器地址 / 用户名 / 密码
idf.py build
idf.py -p PORT flash monitor
```

## 配置（menuconfig → Example Configuration）

| 项 | 说明 |
| --- | --- |
| `EXAMPLE_SERVER` | Subsonic 服务器地址，如 `http://192.168.1.10:4533` |
| `EXAMPLE_USERNAME` | 用户名 |
| `EXAMPLE_PASSWORD` | 密码（token 认证，不明文传输） |
| `EXAMPLE_API_KEY` | 可选；填写后忽略用户名/密码（OpenSubsonic apiKey 认证） |

也可直接写入 `sdkconfig`：

```bash
echo 'CONFIG_EXAMPLE_SERVER="http://192.168.1.10:4533"' >> sdkconfig
echo 'CONFIG_EXAMPLE_USERNAME="nemo"' >> sdkconfig
echo 'CONFIG_EXAMPLE_PASSWORD="1166"' >> sdkconfig
```

## 预期输出

```
I (xxx) ping: subsonic_client minimal_ping example
I (xxx) ping: ping: OK
I (xxx) ping: done
```

认证失败时打印服务端错误码与消息（如 `code=40 Wrong username or password`）。