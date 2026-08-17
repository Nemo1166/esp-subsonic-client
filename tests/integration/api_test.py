#!/usr/bin/env python3
"""
媒体库 / 流式 / 封面 / 播放列表端点协议实测（与固件 subsonic_client 相同算法/参数拼接/JSON 解析）。

依赖 tmp/server_info.cfg 或命令行参数，需真实 Subsonic 服务器（Navidrome）。
用法：
  python tests/api_test.py
  python tests/api_test.py http://host:port user pass
"""
import hashlib
import json
import os
import secrets
import sys
import tempfile
import urllib.parse
import urllib.request

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

AUTH_VECTOR = "26719a1196d2a940705a59634eb18eab"


def md5hex(s: str) -> str:
    return hashlib.md5(s.encode("utf-8")).hexdigest()


def read_cfg(path: str) -> dict:
    cfg = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if "=" in line and not line.startswith("#"):
                k, v = line.split("=", 1)
                cfg[k.strip()] = v.strip()
    return cfg


class Client:
    def __init__(self, server, username, password, version="1.16.1", client="esp_api_test"):
        self.server = server.rstrip("/")
        self.username = username
        self.password = password
        self.version = version
        self.client = client

    def _common(self):
        salt = secrets.token_hex(4)
        return {
            "u": self.username,
            "t": md5hex(self.password + salt),
            "s": salt,
            "v": self.version,
            "c": self.client,
            "f": "json",
        }

    def get(self, endpoint, params=None):
        q = self._common()
        if params:
            q.update(params)
        url = f"{self.server}/rest/{endpoint}.view?{urllib.parse.urlencode(q)}"
        with urllib.request.urlopen(url, timeout=15) as r:
            return json.loads(r.read().decode())

    def raw_get(self, url, headers=None, max_bytes=None):
        req = urllib.request.Request(url, headers=headers or {})
        with urllib.request.urlopen(req, timeout=15) as r:
            data = r.read(max_bytes) if max_bytes else r.read()
            return r.status, r.headers.get("Content-Type", ""), data

    def endpoint_url(self, endpoint, params=None):
        q = self._common()
        if params:
            q.update(params)
        return f"{self.server}/rest/{endpoint}.view?{urllib.parse.urlencode(q)}"


def ok(desc, cond, extra=""):
    assert cond, f"{desc}: FAIL {extra}"
    print(f"[OK] {desc} {extra}")


def main() -> None:
    if len(sys.argv) >= 4:
        server, username, password = sys.argv[1], sys.argv[2], sys.argv[3]
    else:
        cfg = read_cfg(os.path.join(REPO_ROOT, "tmp", "server_info.cfg"))
        server, username, password = cfg["SERVER_HOST"], cfg["SERVER_USERNAME"], cfg["SERVER_PASSWORD"]

    c = Client(server, username, password)

    r = c.get("ping")
    ok("ping", r["subsonic-response"]["status"] == "ok")

    r = c.get("getMusicFolders")
    folders = r["subsonic-response"].get("musicFolders", {}).get("musicFolder", [])
    ok("getMusicFolders", isinstance(folders, list), f"count={len(folders)}")
    if folders:
        # Navidrome 的 musicFolder.id 为数字；固件按字符串处理
        ok("getMusicFolders[0].id", folders[0].get("id") is not None, f"id={folders[0].get('id')}")

    r = c.get("getArtists")
    indexes = r["subsonic-response"].get("artists", {}).get("index", [])
    artists = [a for idx in indexes for a in idx.get("artist", [])]
    ok("getArtists", len(artists) > 0, f"count={len(artists)}")
    first_artist = artists[0]
    ok("getArtists[0]", "id" in first_artist and "name" in first_artist,
       f"name={first_artist.get('name')}")

    r = c.get("getArtist", {"id": first_artist["id"]})
    artist = r["subsonic-response"].get("artist", {})
    ok("getArtist", artist.get("id") == first_artist["id"] and "album" in artist,
       f"albums={len(artist.get('album', []))}")

    r = c.get("getAlbumList2", {"type": "newest", "size": 5, "offset": 0})
    albums = r["subsonic-response"].get("albumList2", {}).get("album", [])
    ok("getAlbumList2", len(albums) > 0, f"count={len(albums)}")
    first_album = albums[0]
    album_id = first_album["id"]

    r = c.get("getAlbum", {"id": album_id})
    album = r["subsonic-response"].get("album", {})
    songs = album.get("song", [])
    ok("getAlbum", album.get("id") == album_id and len(songs) > 0, f"songs={len(songs)}")
    first_song = songs[0]
    song_id = first_song["id"]

    r = c.get("getSong", {"id": song_id})
    song = r["subsonic-response"].get("song", {})
    ok("getSong", song.get("id") == song_id and song.get("title"), f"title={song.get('title')}")

    r = c.get("getRandomSongs", {"size": 2})
    rsongs = r["subsonic-response"].get("randomSongs", {}).get("song", [])
    ok("getRandomSongs", 0 < len(rsongs) <= 2, f"count={len(rsongs)}")

    r = c.get("search3", {"query": first_song["title"][:8], "artistCount": 3, "albumCount": 3, "songCount": 3})
    sr = r["subsonic-response"].get("searchResult3", {})
    total = len(sr.get("artist", [])) + len(sr.get("album", [])) + len(sr.get("song", []))
    ok("search3", total > 0,
       f"a={len(sr.get('artist', []))} al={len(sr.get('album', []))} s={len(sr.get('song', []))}")

    r = c.get("getPlaylists")
    pls = r["subsonic-response"].get("playlists", {}).get("playlist", [])
    ok("getPlaylists", isinstance(pls, list), f"count={len(pls)}")
    if pls:
        r = c.get("getPlaylist", {"id": pls[0]["id"]})
        pl = r["subsonic-response"].get("playlist", {})
        ok("getPlaylist", pl.get("id") == pls[0]["id"] and "entry" in pl,
           f"entries={len(pl.get('entry', []))}")

    # 流式: stream URL —— 用 Range 请求验证可拉流且为音频
    url = c.endpoint_url("stream", {"id": song_id, "format": "mp3", "maxBitRate": 320})
    status, ctype, body = c.raw_get(url, headers={"Range": "bytes=0-255"}, max_bytes=256)
    ok("stream(range)", status == 206 or status == 200, f"status={status} ct={ctype} len={len(body)}")
    ok("stream-content-type", "xml" not in ctype.lower(), f"ct={ctype}")

    # 封面: getCoverArt —— 下载图片并校验文件头
    cover_id = first_album.get("coverArt") or first_song.get("coverArt")
    if cover_id:
        url = c.endpoint_url("getCoverArt", {"id": cover_id, "size": 256})
        status, ctype, body = c.raw_get(url, max_bytes=16)
        ok("getCoverArt", status == 200 and body[:2] in (b"\xff\xd8", b"\x89P"), f"ct={ctype} magic={body[:2]!r}")
        tmp = os.path.join(tempfile.gettempdir(), "subsonic_cover.bin")
        with open(tmp, "wb") as f:
            f.write(body)
        ok("getCoverArt-file", os.path.getsize(tmp) > 0, f"path={tmp}")
    else:
        print("[SKIP] getCoverArt: no coverArt id in album/song")

    # 封面: getCoverArt 错误 id —— Navidrome 返回 JSON 错误（非 XML），固件需识别为错误而非写入文件
    url = c.endpoint_url("getCoverArt", {"id": "bogus-not-exist"})
    status, ctype, body = c.raw_get(url, max_bytes=512)
    ok("getCoverArt-error", status == 200 and "json" in ctype.lower(), f"status={status} ct={ctype}")
    err = json.loads(body.decode()).get("subsonic-response", {}).get("error", {})
    ok("getCoverArt-error-code", err.get("code") in (70, 10), f"code={err.get('code')}")

    print("\n全部通过")


if __name__ == "__main__":
    main()