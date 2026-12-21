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
  POST /patch    a JSON room patch -> <inbox>/../patches/<timestamp>.json
"""
import base64
import http.server
import json
import os
import re
import sys
import time
import urllib.parse

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MAIN = os.path.expanduser("~/sotn/sotn-decomp")
DATA = os.environ.get("SOTN_WEB_DATA", os.path.join(MAIN, "build/linux-static/data"))
OUT = os.environ.get("SOTN_WEB_OUT", "/mnt/d/git/dev/sotn-native/research/web")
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
MAX_POST = 32 << 20


def stamp():
    return time.strftime("%Y%m%d-%H%M%S") + "-%03d" % (time.time() * 1000 % 1000)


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

    def do_GET(self):
        if self.path.split("?")[0] == "/inbox":
            d = os.path.join(OUT, "inbox")
            return self.reply(200, sorted(os.listdir(d)) if os.path.isdir(d) else [])
        if self.path.split("?")[0] == "/data.json":
            return self.reply(200, sorted(
                [rel, os.path.getsize(full)] for rel, full in data_files().items()))
        super().do_GET()

    def do_POST(self):
        route = self.path.split("?")[0]
        n = int(self.headers.get("Content-Length") or 0)
        if route not in ("/inbox", "/patch") or n <= 0 or n > MAX_POST:
            return self.reply(400, {"ok": False, "error": "bad request"})
        try:
            body = json.loads(self.rfile.read(n))
        except ValueError:
            return self.reply(400, {"ok": False, "error": "not JSON"})
        name = stamp()
        # a note that names its own saved file is written again (resolve)
        old = body.get("json", {}).get("file", "") if route == "/inbox" else ""
        if re.fullmatch(r"\d{8}-\d{6}-\d{3}", old or "") and os.path.isfile(
                os.path.join(OUT, "inbox", old + ".json")):
            name = old
        if route == "/patch":
            d = os.path.join(OUT, "patches")
            os.makedirs(d, exist_ok=True)
            with open(os.path.join(d, name + ".json"), "w") as f:
                json.dump(body, f, indent=1)
            return self.reply(200, {"ok": True, "file": "patches/" + name + ".json"})
        d = os.path.join(OUT, "inbox")
        os.makedirs(d, exist_ok=True)
        note = body.get("json", {})
        note["file"] = name
        png = body.get("png", "")
        if png.startswith("data:image/png;base64,"):
            with open(os.path.join(d, name + ".png"), "wb") as f:
                f.write(base64.b64decode(png.split(",", 1)[1]))
        with open(os.path.join(d, name + ".json"), "w") as f:
            json.dump(note, f, indent=1, ensure_ascii=False)
        self.reply(200, {"ok": True, "file": name})

    def log_message(self, fmt, *args):
        if "/data/" not in (args[0] if args else ""):
            super().log_message(fmt, *args)


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8137
    print("sotn-web: http://localhost:%d/  data %s  out %s" % (port, DATA, OUT), flush=True)
    http.server.ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()
