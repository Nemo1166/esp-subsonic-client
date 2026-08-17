#!/usr/bin/env python3
"""
协议验证脚本（与固件 subsonic_client 采用相同算法/参数拼接）。

覆盖：
  1. 官方认证向量（password="sesame", salt="c19b2d" -> token=26719a1196d2a940705a59634eb18eab）
  2. 对真实 Subsonic 服务器执行 ping：
     - token 认证（u + t + s）          -> 期望 status=ok
     - 明文密码认证（p）                -> 期望 status=ok
     - 错误密码                          -> 期望 code=40
     - 缺少必填参数                      -> 期望 code=10

用法：
  python tests/protocol_test.py
  python tests/protocol_test.py http://192.168.1.10:4533 user pass
默认从 tmp/server_info.cfg（SERVER_HOST/SERVER_USERNAME/SERVER_PASSWORD）读取连接信息。
"""
import hashlib
import json
import os
import secrets
import sys
import urllib.parse
import urllib.request

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

AUTH_VECTOR = "26719a1196d2a940705a59634eb18eab"


def md5hex(s: str) -> str:
    return hashlib.md5(s.encode("utf-8")).hexdigest()


def test_auth_vector() -> None:
    token = md5hex("sesame" + "c19b2d")
    assert token == AUTH_VECTOR, f"auth vector mismatch: {token} != {AUTH_VECTOR}"
    print(f"[OK] 官方认证向量: md5('sesame'+'c19b2d') = {token}")


def read_cfg(path: str) -> dict:
    cfg = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if "=" in line and not line.startswith("#"):
                k, v = line.split("=", 1)
                cfg[k.strip()] = v.strip()
    return cfg


def request(server: str, params: dict) -> dict:
    server = server.rstrip("/")
    url = f"{server}/rest/ping.view?{urllib.parse.urlencode(params)}"
    with urllib.request.urlopen(url, timeout=8) as r:
        return json.loads(r.read().decode())


def check(desc: str, resp: dict, expect_ok: bool, expect_code: int = None) -> None:
    root = resp["subsonic-response"]
    status = root["status"]
    if expect_ok:
        assert status == "ok", f"{desc}: expected ok, got {status}"
        print(f"[OK] {desc}: status=ok")
    else:
        assert status == "failed", f"{desc}: expected failed, got {status}"
        code = root["error"]["code"]
        msg = root["error"]["message"]
        if expect_code is not None:
            assert code == expect_code, f"{desc}: expected code {expect_code}, got {code} ({msg})"
        print(f"[OK] {desc}: code={code} ({msg})")


def main() -> None:
    test_auth_vector()

    if len(sys.argv) >= 4:
        server, username, password = sys.argv[1], sys.argv[2], sys.argv[3]
    else:
        cfg = read_cfg(os.path.join(REPO_ROOT, "tmp", "server_info.cfg"))
        server, username, password = cfg["SERVER_HOST"], cfg["SERVER_USERNAME"], cfg["SERVER_PASSWORD"]

    client = "esp_protocol_test"
    version = "1.16.1"
    salt = secrets.token_hex(4)  # 8 字符，>=6 满足协议要求（固件用 esp_random 生成）

    common = {"v": version, "c": client, "f": "json"}

    check("token 认证",
          request(server, {"u": username, "t": md5hex(password + salt), "s": salt, **common}),
          expect_ok=True)

    check("明文密码认证",
          request(server, {"u": username, "p": password, **common}),
          expect_ok=True)

    check("错误密码",
          request(server, {"u": username, "t": md5hex("wrong" + salt), "s": salt, **common}),
          expect_ok=False, expect_code=40)

    # 缺少认证参数：各服务器返回码有差异（Navidrome 返回 40），仅断言失败且带错误信息
    check("缺少认证参数",
          request(server, {"u": username, **common}),
          expect_ok=False)

    print("\n全部通过")


if __name__ == "__main__":
    main()