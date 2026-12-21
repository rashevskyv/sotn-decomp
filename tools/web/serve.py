#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Dev server of the browser build (docs/WEBDEV.md). Localhost only.

  /              web/ of the repository (the dev page)
  /build/...     build/web (index.js, index.wasm)
  /editor/...    tools/editor (the old editor pages)
  /menu/...      data/menu (menu_default.json: the rows of the port menu)
  /data/...      the game data of a finished PC build (the owner's disc files;
                 never copied, never in git). SOTN_WEB_DATA moves it.
  POST /inbox    one annotation {"json": {...}, "png": "data:image/png;base64,..."}
                 -> <inbox>/<timestamp>.json and .png (the server makes the name)
                 A note whose "file" names a saved note replaces its .json.
  GET  /inbox    the list of saved annotation files; /inbox/<file> reads one
  POST /patch    a JSON room patch (format version 2, checked as
                 tools/gen_room_patch.py checks it; 400 when bad)
                 -> <inbox>/../patches/<timestamp>.json, or with a stage "name"
                 <timestamp>-<name>.json: the form of data/patches/. The server
                 never writes into the repository (docs/WEBDEV_TRANSFER.md).

Safety (the page runs on a developer's machine, other pages must not reach it):
  - a request whose Host is not 127.0.0.1:<port> or localhost:<port> gets 403
    (DNS rebinding); a POST with a foreign Origin gets 403
  - a POST needs Content-Type: application/json (a cross-site form cannot send it)
  - a PNG is at most 4 MB; the inbox and the patches folder each hold at most
    SOTN_WEB_MAX_FILES files and SOTN_WEB_MAX_MB megabytes (507 when full)

Environment (the defaults are made for the owner's PC; set them elsewhere):
  SOTN_WEB_DATA      the game data of a PC build
                     (default ~/sotn/sotn-decomp/build/linux-static/data)
  SOTN_WEB_OUT       where inbox/ and patches/ go
                     (default /mnt/d/git/dev/sotn-native/research/web)
  SOTN_WEB_MAX_MB    size cap of each of those two folders, default 50
  SOTN_WEB_MAX_FILES file cap of each of those two folders, default 500
"""
import base64
import binascii
import http.server
import json
import os
import re
import sys
import threading
import time
import urllib.parse

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from gen_room_patch import validate  # noqa: E402  the room patch format check
MAIN = os.path.expanduser("~/sotn/sotn-decomp")
DATA = os.environ.get("SOTN_WEB_DATA", os.path.join(MAIN, "build/linux-static/data"))
OUT = os.environ.get("SOTN_WEB_OUT", "/mnt/d/git/dev/sotn-native/research/web")
MAX_BYTES = int(float(os.environ.get("SOTN_WEB_MAX_MB", "50")) * (1 << 20))
MAX_FILES = int(os.environ.get("SOTN_WEB_MAX_FILES", "500"))
MAX_PNG = 4 << 20
MOUNTS = {
    "build": os.path.join(ROOT, "build/web"),
    "editor": os.path.join(ROOT, "tools/editor"),
    "menu": os.path.join(ROOT, "data/menu"),
    "inbox": os.path.join(OUT, "inbox"),
}
DATA_ROOTS = [
    os.path.join(ROOT, "build/web/saturn_stitches/disks/us"),
    os.path.join(ROOT, "build/web/data"),
    DATA,
    os.path.join(ROOT, "disks/us"),
]


def data_files():
    found = {}
    for root in DATA_ROOTS:
        for d, _, names in os.walk(root, followlinks=True):
            for n in names:
                full = os.path.join(d, n)
                rel = os.path.relpath(full, root).replace(os.sep, "/")
                if rel not in found:
                    found[rel] = full
    return found
MAX_POST = 8 << 20  # a 4 MB PNG is 5.4 MB in base64
_stamp_lock = threading.Lock()
_stamp_last = 0


def stamp():
    """YYYYMMDD-HHMMSS-mmm, never the same twice (a counter in the ms field)."""
    global _stamp_last
    with _stamp_lock:
        _stamp_last = max(int(time.time() * 1000), _stamp_last + 1)
        sec, ms = divmod(_stamp_last, 1000)
        return time.strftime("%Y%m%d-%H%M%S", time.localtime(sec)) + "-%03d" % ms


def has_room(d, add):
    """False when `add` more bytes or one more file would pass the caps of d."""
    names = os.listdir(d) if os.path.isdir(d) else []
    size = sum(os.path.getsize(os.path.join(d, n)) for n in names)
    return len(names) < MAX_FILES and size + add <= MAX_BYTES


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = dict(http.server.SimpleHTTPRequestHandler.extensions_map,
                          **{".wasm": "application/wasm", ".js": "text/javascript"})

    def translate_path(self, path):
        path = urllib.parse.unquote(path.split("?", 1)[0].split("#", 1)[0])
        parts = [p for p in path.split("/") if p not in ("", ".", "..")]
        base = os.path.join(ROOT, "web")
        if parts and parts[0] == "data":
            for root in DATA_ROOTS:
                full = os.path.join(root, *parts[1:])
                if os.path.isfile(full):
                    return full
            return os.path.join(DATA, *parts[1:])
        if parts and parts[0] in MOUNTS:
            base = MOUNTS[parts[0]]
            parts = parts[1:]
        return os.path.join(base, *parts)

    def end_headers(self):
        # cross-origin isolation (threads) and no stale wasm after a rebuild
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def reply(self, code, obj):
        body = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def allowed(self, post=False):
        """Host (and for a POST: Origin, Content-Type) check; replies 403/415."""
        port = self.server.server_address[1]
        host = self.headers.get("Host", "")
        if host not in ("127.0.0.1:%d" % port, "localhost:%d" % port):
            self.reply(403, {"ok": False, "error": "bad Host"})
            return False
        origin = self.headers.get("Origin")
        if post and origin is not None and origin != "http://" + host:
            self.reply(403, {"ok": False, "error": "bad Origin"})
            return False
        if post and self.headers.get_content_type() != "application/json":
            self.reply(415, {"ok": False, "error": "Content-Type must be application/json"})
            return False
        return True

    def do_HEAD(self):
        if self.allowed():
            super().do_HEAD()

    def do_GET(self):
        if not self.allowed():
            return
        if self.path.split("?")[0] == "/inbox":
            d = os.path.join(OUT, "inbox")
            return self.reply(200, sorted(os.listdir(d)) if os.path.isdir(d) else [])
        if self.path.split("?")[0] == "/data.json":
            return self.reply(200, sorted(
                [rel, os.path.getsize(full)] for rel, full in data_files().items()))
        super().do_GET()

    def do_POST(self):
        if not self.allowed(post=True):
            return
        route = self.path.split("?")[0]
        try:
            n = int(self.headers.get("Content-Length") or 0)
        except ValueError:
            n = 0
        if route not in ("/inbox", "/patch") or n <= 0:
            return self.reply(400, {"ok": False, "error": "bad request"})
        if n > MAX_POST:
            return self.reply(413, {"ok": False, "error": "too large"})
        try:
            body = json.loads(self.rfile.read(n))
        except ValueError:
            return self.reply(400, {"ok": False, "error": "not JSON"})
        if not isinstance(body, dict):
            return self.reply(400, {"ok": False, "error": "not a JSON object"})
        unknown = set(body) - ({"format", "version", "base", "name", "tiles", "entities"}
                               if route == "/patch" else {"json", "png"})
        if unknown:
            return self.reply(400, {"ok": False, "error": "unknown key: " + ", ".join(sorted(unknown))})
        note = body.get("json", {})
        png, data = body.get("png", ""), b""
        if not isinstance(note, dict) or not isinstance(png, str):
            return self.reply(400, {"ok": False, "error": "bad json or png field"})
        if route == "/inbox" and png.startswith("data:image/png;base64,"):
            if len(png) > MAX_PNG * 4 // 3 + 64:  # before the decode
                return self.reply(413, {"ok": False, "error": "PNG over 4 MB"})
            try:
                data = base64.b64decode(png.split(",", 1)[1], validate=True)
            except (binascii.Error, ValueError):
                return self.reply(400, {"ok": False, "error": "bad base64"})
            if len(data) > MAX_PNG:
                return self.reply(413, {"ok": False, "error": "PNG over 4 MB"})
        name = stamp()
        if route == "/patch":
            faults = validate(body)
            if faults:
                return self.reply(400, {"ok": False, "error": "; ".join(faults)})
            if "name" in body:  # one stage: <time>-no1.json, ready for --add
                name += "-" + body["name"].lower()
        # a note that names its own saved file is written again (resolve)
        old = note.get("file", "") if route == "/inbox" else ""
        if re.fullmatch(r"\d{8}-\d{6}-\d{3}", old if isinstance(old, str) else "") and os.path.isfile(
                os.path.join(OUT, "inbox", old + ".json")):
            name = old
        d = os.path.join(OUT, "patches" if route == "/patch" else "inbox")
        os.makedirs(d, exist_ok=True)
        text = json.dumps(body if route == "/patch" else dict(note, file=name),
                          indent=1, ensure_ascii=False)
        if not has_room(d, len(data) + len(text.encode())):
            return self.reply(507, {"ok": False, "error": "folder full (SOTN_WEB_MAX_MB, "
                                    "SOTN_WEB_MAX_FILES): delete old files in " + d})
        if data:
            with open(os.path.join(d, name + ".png"), "wb") as f:
                f.write(data)
        with open(os.path.join(d, name + ".json"), "w", encoding="utf-8") as f:
            f.write(text)
        self.reply(200, {"ok": True, "file": ("patches/" + name + ".json")
                         if route == "/patch" else name})

    def log_message(self, fmt, *args):
        if "/data/" not in str(args[0] if args else ""):  # 404 passes an int/enum
            super().log_message(fmt, *args)


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8137
    print("sotn-web: http://localhost:%d/  data %s  out %s" % (port, DATA, OUT), flush=True)
    http.server.ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()
