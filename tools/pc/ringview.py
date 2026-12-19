#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Bug frame ring viewer: recordings/glitch_* PNG folders with frames.json
(src/pc/glitch_ring.c), and old recordings/ring_*.bin files (ring_decode.py).

usage: ringview.py [--port N] [--bugs DIR] [--local DIR] [--no-browser]
A local web page: type the console IP (FTP, port 5000) or pick a local folder,
open a ring file, scrub/play/step its frames, and save one frame as PNG + TXT
into <bugs>/<ring name>/ for the hub. Python stdlib only.
"""
import argparse
import collections
import ftplib
import http.server
import json
import os
import re
import struct
import sys
import threading
import urllib.parse
import webbrowser

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ring_decode  # noqa: E402

FTP_PORT, FTP_DIR = 5000, "/switch/sotn-native/recordings"
ARGS = None
STATE = {"state": "idle", "unit": "bytes", "done": 0, "total": 0, "error": "", "name": "", "path": "",
         "source": "", "h": None, "frames": []}
LOCK = threading.Lock()


GLITCH_SECS = 0.5  # old glitch folders without frames.json: one PNG per 0.5 s
JSON_NAME = "frames.json"
PNG_RE = re.compile(r"^\d+\.png$")


def is_glitch(n):
    return n.startswith("glitch_") and "." not in n


def png_names(names):
    names = {os.path.basename(n.replace("\\", "/")) for n in names}
    return sorted((n for n in names if PNG_RE.match(n)), key=lambda n: int(n[:-4]))


def ring_names(names):
    """ring_*.bin files and glitch_* folders, newest first (YYYYMMDD_HHMMSS sorts as text)."""
    names = {os.path.basename(n.replace("\\", "/")) for n in names}
    ok = (n for n in names if (n.startswith("ring_") and n.endswith(".bin")) or is_glitch(n))
    return sorted(ok, key=lambda n: n.split("_", 1)[1], reverse=True)


def label(n, count):
    return "%s (PNG, %d)" % (n, count) if is_glitch(n) else n


def ftp_connect(ip):
    ftp = ftplib.FTP()
    ftp.connect(ip, FTP_PORT, timeout=15)
    ftp.login()
    return ftp


def ftp_list(ip):
    ftp = ftp_connect(ip)
    try:
        names = ring_names(ftp.nlst(FTP_DIR))  # sys-ftpd: NLST only, no LIST/MLSD
        labels = {}
        for n in names:
            if is_glitch(n):
                try:
                    labels[n] = label(n, len(png_names(ftp.nlst(FTP_DIR + "/" + n))))
                except ftplib.all_errors:
                    labels[n] = label(n, 0)
        return names, labels
    finally:
        ftp.close()


def ftp_fetch(ip, name, dest):
    ftp = ftp_connect(ip)
    try:
        ftp.voidcmd("TYPE I")
        try:
            STATE["total"] = ftp.size(FTP_DIR + "/" + name) or 0
        except ftplib.all_errors:
            STATE["total"] = 0
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        with open(dest + ".part", "wb") as f:
            def got(b):
                f.write(b)
                STATE["done"] += len(b)
            ftp.retrbinary("RETR " + FTP_DIR + "/" + name, got, blocksize=1 << 16)
        os.replace(dest + ".part", dest)
    finally:
        ftp.close()


def ftp_fetch_dir(ip, name, dest):
    ftp = ftp_connect(ip)
    try:
        ftp.voidcmd("TYPE I")
        listed = ftp.nlst(FTP_DIR + "/" + name)
        files = png_names(listed)
        if any(os.path.basename(n.replace("\\", "/")) == JSON_NAME for n in listed):
            files.append(JSON_NAME)
        STATE.update(total=len(files), unit="files")
        os.makedirs(dest, exist_ok=True)
        for fn in files:
            with open(os.path.join(dest, fn), "wb") as f:
                ftp.retrbinary("RETR " + FTP_DIR + "/" + name + "/" + fn, f.write, blocksize=1 << 16)
            STATE["done"] += 1
    finally:
        ftp.close()


def read_pngs(folder):
    """A glitch folder: (header, [(record, png bytes)]), oldest first. frames.json
    (glitch_ring.c) gives the header and the debug values of every frame; an old
    folder without it has frames 0.5 s apart."""
    path = os.path.join(folder, JSON_NAME)
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            h = json.load(f)
        records = h.pop("frames")
        names = ["%04d.png" % i for i in range(len(records))]
    else:
        names = png_names(os.listdir(folder))
        h = {"fps": 1 / GLITCH_SECS, "game_version": "", "platform": "PNG"}
        records = [{"ms": int(i * GLITCH_SECS * 1000), "frame": i} for i in range(len(names))]
    h["kind"] = "png"
    frames = []
    for r, fn in zip(records, names):
        with open(os.path.join(folder, fn), "rb") as f:
            b = f.read()
        r["w"], r["h"] = struct.unpack(">II", b[16:24])
        frames.append((r, b))
    return h, frames


# Session cache of decoded FTP items: (ip, name) -> (remote size, header, frames).
# A hit needs the same remote size, so a changed file is fetched again.
# Memory cap: the 6 most recently used items stay, the oldest is dropped.
CACHE_MAX = 6
CACHE = collections.OrderedDict()


def cache_get(key, size):
    hit = CACHE.get(key)
    if hit and hit[0] == size:
        CACHE.move_to_end(key)
        return hit[1], hit[2]
    return None


def cache_put(key, size, h, frames):
    CACHE[key] = (size, h, frames)
    CACHE.move_to_end(key)
    while len(CACHE) > CACHE_MAX:
        CACHE.popitem(last=False)


def remote_size(ip, name):
    """Ring: file size. PNG folder: PNG count (folders are never rewritten once saved)."""
    ftp = ftp_connect(ip)
    try:
        if is_glitch(name):
            return len(png_names(ftp.nlst(FTP_DIR + "/" + name)))
        ftp.voidcmd("TYPE I")
        return ftp.size(FTP_DIR + "/" + name) or 0
    finally:
        ftp.close()


def open_ring(q):
    """Runs in a thread: download (FTP) or take (local), then parse with ring_decode."""
    name = os.path.basename(q.get("name", ""))
    try:
        if q.get("src") == "ftp":
            ip = clean_ip(q.get("ip", ""))
            path = os.path.join(ARGS.bugs, "_cache", ip.replace(":", "_") + "_" + name)
            source = "ftp://%s:%d%s/%s" % (ip, FTP_PORT, FTP_DIR, name)
            STATE.update(state="download", unit="bytes")
            size = remote_size(ip, name)
            hit = cache_get((ip, name), size)
            if hit:
                return STATE.update(state="ready", h=hit[0], frames=hit[1], path=path, source=source)
            (ftp_fetch_dir if is_glitch(name) else ftp_fetch)(ip, name, path)
        else:
            size = None
            path = source = os.path.join(q.get("dir") or ARGS.local, name)
        STATE.update(state="parse")
        if is_glitch(name):
            h, frames = read_pngs(path)
        else:
            h, frames = ring_decode.read(path)
        if size is not None:
            cache_put((ip, name), size, h, frames)
        STATE.update(state="ready", h=h, frames=frames, path=path, source=source)
    except Exception as e:  # noqa: BLE001 - shown to the user as is
        msg = str(e) or type(e).__name__
        if isinstance(e, ftplib.error_perm):
            msg += " (файл може ще записуватися - спробуйте пізніше)"
        STATE.update(state="error", error=msg)


def clean_ip(s):
    return s.strip().rstrip(".").strip()  # strip trailing dot from pasted IP, e.g. "192.0.2.10."


def info_text(i):
    r = STATE["frames"][i][0]
    h = STATE["h"]
    if h.get("kind") == "png" and "stage_name" not in r:
        return "\n".join(["source: " + STATE["source"], "folder: " + STATE["name"],
                          "index: %d / %d" % (i + 1, len(STATE["frames"])),
                          "time: %.1f s from start" % (r["ms"] / 1000)]) + "\n"
    lines = ["source: " + STATE["source"], "ring: " + STATE["name"],
             "index: %d / %d" % (i + 1, len(STATE["frames"])),
             "game: %s %s, %d fps" % (h["game_version"], h["platform"], h["fps"])]
    lines += ["%s: %s" % (k, r[k]) for k in ring_decode.FIELDS]
    return "\n".join(lines) + "\n"


def export(i):
    r, px = STATE["frames"][i]
    out = os.path.join(ARGS.bugs, os.path.splitext(STATE["name"])[0])
    os.makedirs(out, exist_ok=True)
    if STATE["h"].get("kind") == "png":
        base = os.path.join(out, "%04d" % i)
        with open(base + ".png", "wb") as f:
            f.write(px)
        with open(base + ".txt", "w", encoding="utf-8") as f:
            f.write(info_text(i))
        return {"png": base + ".png", "txt": base + ".txt", "dir": out}
    base = os.path.join(out, "%04d_%s_r%d_f%d" % (i + 1, r["stage_name"], r["room"], r["frame"]))
    ring_decode.write_png(base + ".png", r["w"], r["h"], ring_decode.rgb565_to_rgb(px))
    with open(base + ".txt", "w", encoding="utf-8") as f:
        f.write(info_text(i))
    return {"png": base + ".png", "txt": base + ".txt", "dir": out}


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def send(self, body, ctype="application/json", code=200):
        if not isinstance(body, bytes):
            body = json.dumps(body, ensure_ascii=False).encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        u = urllib.parse.urlparse(self.path)
        q = {k: v[-1] for k, v in urllib.parse.parse_qs(u.query).items()}
        try:
            if u.path == "/":
                page = PAGE.replace("__LOCAL__", json.dumps(ARGS.local))
                return self.send(page.encode(), "text/html; charset=utf-8")
            if u.path == "/api/list":
                if q.get("src") == "ftp":
                    ip = clean_ip(q.get("ip", ""))
                    names, labels = ftp_list(ip)
                    cached = [n for n in names if (ip, n) in CACHE]
                else:
                    d = q.get("dir") or ARGS.local
                    names = ring_names(os.listdir(d))
                    cached = []
                    labels = {n: label(n, len(png_names(os.listdir(os.path.join(d, n)))))
                              for n in names if is_glitch(n)}
                return self.send({"files": names, "labels": labels, "cached": cached})
            if u.path == "/api/open":
                with LOCK:
                    if STATE["state"] in ("download", "parse"):
                        return self.send({"error": "зачекайте: файл ще відкривається"}, code=409)
                    STATE.update(state="start", done=0, total=0, error="", h=None, frames=[],
                                 unit="bytes", name=os.path.basename(q.get("name", "")))
                threading.Thread(target=open_ring, args=(q,), daemon=True).start()
                return self.send({"ok": True})
            if u.path == "/api/status":
                return self.send({k: STATE[k] for k in ("state", "unit", "done", "total", "error", "name")})
            if u.path == "/api/info":
                return self.send({"header": STATE["h"], "name": STATE["name"], "source": STATE["source"],
                                  "frames": [r for r, _ in STATE["frames"]]})
            if u.path == "/api/frame":
                return self.send(STATE["frames"][int(q["i"])][1], "image/png" if STATE["h"].get("kind") == "png" else "application/octet-stream")
            if u.path == "/api/export":
                return self.send(export(int(q["i"])))
            return self.send({"error": "not found"}, code=404)
        except Exception as e:  # noqa: BLE001
            return self.send({"error": str(e) or type(e).__name__}, code=500)


def serve(port):
    try:
        return http.server.ThreadingHTTPServer(("127.0.0.1", port), Handler)
    except OSError:
        return http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)


def main(argv=None):
    global ARGS
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--port", type=int, default=8765)
    p.add_argument("--bugs", default=os.environ.get("SOTN_BUGS_DIR", "bugs"))
    p.add_argument("--local", default=os.environ.get("SOTN_RECORDINGS_DIR", "recordings"))
    p.add_argument("--no-browser", action="store_true")
    ARGS = p.parse_args(argv)
    srv = serve(ARGS.port)
    url = "http://127.0.0.1:%d/" % srv.server_address[1]
    print("ringview:", url, "(Ctrl+C - вихід)", flush=True)
    if not ARGS.no_browser:
        webbrowser.open(url)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


def selftest():
    import tempfile
    names = ["ring_20261202_100000.bin", "glitch_20261202_200138", "ring_20261201_235959.bin",
             "glitch_20261202_195647", "notes.txt", "glitch_x.bin", "/rec/ring_20261202_150000.bin"]
    assert ring_names(names) == ["glitch_20261202_200138", "glitch_20261202_195647",
                                 "ring_20261202_150000.bin", "ring_20261202_100000.bin",
                                 "ring_20261201_235959.bin"], ring_names(names)
    assert png_names(["10.png", "2.png", "x.png", "info.txt", "00.png"]) == ["00.png", "2.png", "10.png"]
    assert label("glitch_a", 60) == "glitch_a (PNG, 60)" and label("ring_a.bin", 0) == "ring_a.bin"
    assert clean_ip(" 192.0.2.10. ") == "192.0.2.10"
    with tempfile.TemporaryDirectory() as d:
        png = b"\x89PNG\r\n\x1a\n" + struct.pack(">I", 13) + b"IHDR" + struct.pack(">II", 426, 240)
        for n in ("00.png", "01.png"):
            open(os.path.join(d, n), "wb").write(png)
        h, fr = read_pngs(d)
        assert [f[0]["ms"] for f in fr] == [0, 500] and fr[0][0]["w"] == 426 and fr[0][0]["h"] == 240
        assert h["kind"] == "png" and h["fps"] == 2
        for n in ("0000.png", "0001.png"):
            open(os.path.join(d, n), "wb").write(png)
        json.dump({"version": 1, "fps": 30, "count": 2, "game_version": "t", "platform": "linux",
                   "frames": [{"ms": 100, "frame": 7, "stage_name": "NO0"},
                              {"ms": 133, "frame": 9, "stage_name": "NO0"}]},
                  open(os.path.join(d, JSON_NAME), "w"))
        h, fr = read_pngs(d)
        assert h["fps"] == 30 and "frames" not in h and [f[0]["frame"] for f in fr] == [7, 9]
        assert fr[1][0]["ms"] == 133 and fr[1][0]["w"] == 426
    CACHE.clear()
    cache_put(("ip", "a"), 10, {}, [1])
    assert cache_get(("ip", "a"), 10) == ({}, [1]) and cache_get(("ip", "a"), 11) is None
    assert cache_get(("ip", "b"), 10) is None
    for i in range(CACHE_MAX):
        cache_put(("ip", "n%d" % i), 1, {}, [])
    assert ("ip", "a") not in CACHE and len(CACHE) == CACHE_MAX  # oldest dropped
    cache_get(("ip", "n0"), 1)  # touch: n0 survives the next eviction
    cache_put(("ip", "x"), 1, {}, [])
    assert ("ip", "n0") in CACHE and ("ip", "n1") not in CACHE
    CACHE.clear()
    print("ringview selftest ok")


PAGE = r"""<!doctype html>
<html lang="uk"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Кільце кадрів</title>
<style>
:root { color-scheme: light dark; --bg:#fafafa; --fg:#111; --mut:#666; --bd:#ccc; --acc:#2563eb; --pan:#fff; }
@media (prefers-color-scheme: dark) { :root { --bg:#16181c; --fg:#e8e8e8; --mut:#999; --bd:#3a3d44; --acc:#60a5fa; --pan:#1f2228; } }
body { margin:0; padding:12px 16px; background:var(--bg); color:var(--fg); font:14px system-ui, sans-serif; }
fieldset { border:1px solid var(--bd); border-radius:6px; margin:0 0 10px; }
input[type=text] { width:22em; } button { cursor:pointer; }
#files button { display:block; margin:2px 0; font-family:monospace; }
#files button.cur { outline:2px solid var(--acc); }
#main { display:flex; gap:16px; flex-wrap:wrap; align-items:flex-start; }
#view { overflow:auto; max-width:100%; background:#000; }
canvas { display:block; image-rendering:pixelated; image-rendering:crisp-edges; }
#info { background:var(--pan); border:1px solid var(--bd); border-radius:6px; padding:8px; font-family:monospace; white-space:pre; min-width:18em; }
#bar { display:flex; gap:8px; align-items:center; margin:8px 0; flex-wrap:wrap; }
#seek { flex:1; min-width:200px; }
.mut { color:var(--mut); } .err { color:#e11d48; }
#out code { user-select:all; }
</style></head><body>
<fieldset><legend>Джерело</legend>
<label><input type="radio" name="src" value="ftp" checked> Консоль (FTP), IP:</label>
<input type="text" id="ip" placeholder="192.0.2.10" style="width:10em">
<label style="margin-left:1em"><input type="radio" name="src" value="local"> Локальна тека:</label>
<input type="text" id="dir">
<button id="find">Знайти файли</button> <span id="msg" class="mut"></span>
<div id="files"></div>
</fieldset>
<div id="player" hidden>
<div id="bar">
<button id="play" title="Пробіл">▶</button>
<button id="prev" title="←">◀ 1</button><button id="next" title="→">1 ▶</button>
<input type="range" id="seek" min="0" value="0">
<span id="pos" class="mut"></span>
<label>Масштаб <select id="zoom"><option>1</option><option selected>2</option><option>3</option><option>4</option><option>5</option><option>6</option></select>×</label>
<button id="send">Передати хабу</button>
</div>
<div id="out"></div>
<div id="main"><div id="view"><canvas id="cv"></canvas></div><div id="info"></div></div>
</div>
<script>
const $ = id => document.getElementById(id);
const LS = { get(k) { try { return localStorage.getItem(k) } catch (e) { return null } },
             set(k, v) { try { localStorage.setItem(k, v) } catch (e) {} } };
$("ip").value = LS.get("ip") || "";
$("dir").value = LS.get("dir") || __LOCAL__;
if (LS.get("src") === "local") document.querySelector("input[value=local]").checked = true;
const src = () => document.querySelector("input[name=src]:checked").value;
const qs = o => new URLSearchParams(o).toString();
async function api(path, o) {
  const r = await fetch(path + "?" + qs(o || {}));
  const j = await r.json();
  if (j.error) throw new Error(j.error);
  return j;
}
const cleanIp = () => $("ip").value.trim().replace(/\.+$/, "").trim();
function where() { return { src: src(), ip: cleanIp(), dir: $("dir").value.trim() }; }

$("find").onclick = async () => {
  $("ip").value = cleanIp(); LS.set("ip", $("ip").value); LS.set("dir", $("dir").value.trim()); LS.set("src", src());
  $("msg").className = "mut"; $("msg").textContent = "шукаю…"; $("files").innerHTML = "";
  try {
    const j = await api("/api/list", where());
    $("msg").textContent = j.files.length ? "записів: " + j.files.length : "записів ring_*.bin / glitch_* немає";
    for (const n of j.files) {
      const b = document.createElement("button"); b.dataset.t = j.labels[n] || n;
      b.textContent = b.dataset.t + (j.cached.includes(n) ? "  [cached]" : "");
      b.onclick = () => openRing(n, b); $("files").append(b);
    }
  } catch (e) { $("msg").className = "err"; $("msg").textContent = "помилка: " + e.message; }
};

let H = null, F = [], cache = new Map(), cur = 0, playing = false, opening = false;
async function openRing(name, btn) {
  if (opening) return; opening = true; stop();
  document.querySelectorAll("#files button").forEach(b => b.classList.toggle("cur", b === btn));
  $("msg").className = "mut"; $("msg").textContent = "відкриваю " + name + "…";
  try {
    await api("/api/open", Object.assign(where(), { name }));
    for (;;) {
      const s = await api("/api/status");
      if (s.state === "error") throw new Error(s.error);
      if (s.state === "ready") break;
      $("msg").textContent = s.state === "download"
        ? s.unit === "files" ? "завантажую " + name + ": " + s.done + " / " + s.total + " PNG"
        : "завантажую " + name + ": " + (s.done / 1048576).toFixed(1) + (s.total ? " / " + (s.total / 1048576).toFixed(1) : "") + " МБ"
          + (s.total ? " (" + Math.floor(100 * s.done / s.total) + "%)" : "")
        : "читаю " + name + "…";
      await new Promise(r => setTimeout(r, 200));
    }
    const j = await api("/api/info");
    H = j.header; F = j.frames; cache = new Map();
    if (src() === "ftp" && btn && !btn.textContent.includes("[cached]")) btn.textContent += "  [cached]";
    $("msg").textContent = H.kind === "png" ? name + ": " + F.length + " PNG, " + (!F.length || F[0].stage_name === undefined
        ? "кадр на 0.5 с" : H.fps + " fps, " + H.game_version + " " + H.platform)
      : name + ": " + F.length + " кадрів, " + H.fps + " fps, " + H.game_version + " " + H.platform;
    $("seek").max = Math.max(0, F.length - 1); $("out").innerHTML = "";
    $("player").hidden = F.length === 0;
    if (F.length) await show(0);
  } catch (e) { $("msg").className = "err"; $("msg").textContent = "помилка: " + e.message; }
  opening = false;
}

async function frameBytes(i) {
  if (!cache.has(i)) cache.set(i, fetch("/api/frame?i=" + i).then(r => r.arrayBuffer()));
  return cache.get(i);
}
const hex = v => "0x" + v.toString(16).toUpperCase().padStart(2, "0");
// include/game.h GameState and GameEngineStep; version 1 files have none ("")
const GAME_STATES = {0: "Init", 1: "Title", 2: "Play", 3: "GameOver", 4: "NowLoading",
  5: "VideoPlayback", 6: "Unk6", 7: "PrologueEnd", 8: "MainMenu", 9: "Ending", 10: "Boot", 99: "99"};
const ENGINE_STEPS = {0: "Init", 1: "Normal", 2: "Menu", 3: "3", 5: "5", 10: "10", 20: "Map", 0x70: "0x70"};
const named = (v, names) => v === "" || v === undefined ? "—" : v + (v in names ? " (" + names[v] + ")" : "");
async function show(i) {
  i = Math.max(0, Math.min(F.length - 1, i)); cur = i;
  const r = F[i], buf = await frameBytes(i);
  if (cur !== i) return;
  const cv = $("cv"), z = +$("zoom").value;
  const png = H.kind === "png", bmp = png ? await createImageBitmap(new Blob([buf], { type: "image/png" })) : null;
  if (cur !== i) return;
  cv.width = r.w; cv.height = r.h; cv.style.width = r.w * z + "px"; cv.style.height = r.h * z + "px";
  const ctx = cv.getContext("2d");
  if (png) ctx.drawImage(bmp, 0, 0);
  else {
    const img = ctx.createImageData(r.w, r.h), px = new Uint16Array(buf), d = img.data;
    for (let k = 0, o = 0; k < px.length; k++, o += 4) {
      const v = px[k], R = v >> 11, G = (v >> 5) & 63, B = v & 31;
      d[o] = (R << 3) | (R >> 2); d[o + 1] = (G << 2) | (G >> 4); d[o + 2] = (B << 3) | (B >> 2); d[o + 3] = 255;
    }
    ctx.putImageData(img, 0, 0);
  }
  $("seek").value = i;
  $("pos").textContent = (i + 1) + " / " + F.length;
  if (png && r.stage_name === undefined) return void ($("info").textContent = "кадр №      " + (i + 1) + " / " + F.length
    + "\nчас         " + (r.ms / 1000).toFixed(1) + " с від початку\nрозмір      " + r.w + "×" + r.h);
  $("info").textContent = [
    "кадр №      " + (i + 1) + " / " + F.length,
    "frame       " + r.frame,
    "ms          " + r.ms + "  (" + ((r.ms - F[0].ms) / 1000).toFixed(2) + " с від початку)",
    "стадія      " + r.stage_name + " (" + hex(r.stage) + ")",
    "кімната     " + r.room,
    "клітинка    " + r.cell_x + ", " + r.cell_y,
    "гравець x,y " + r.player_x + ", " + r.player_y,
    "камера x,y  " + r.camera_x + ", " + r.camera_y,
    "режим       " + r.aspect + (r.inverted ? ", перевернутий замок" : ""),
    "стан гри    " + named(r.game_state, GAME_STATES),
    "крок рушія  " + named(r.engine_step, ENGINE_STEPS),
    "персонаж    " + r.character,
    "мова        " + r.lang,
    "розмір      " + r.w + "×" + r.h,
  ].join("\n");
}
function stop() { playing = false; $("play").textContent = "▶"; }
async function play() {
  if (playing) return stop();
  if (cur >= F.length - 1) await show(0);
  playing = true; $("play").textContent = "❚❚";
  const dt = 1000 / (H.fps || 30);
  while (playing && cur < F.length - 1) {
    const t = performance.now();
    await show(cur + 1);
    await new Promise(r => setTimeout(r, Math.max(0, dt - (performance.now() - t))));
  }
  stop();
}
$("play").onclick = play;
$("prev").onclick = () => { stop(); show(cur - 1); };
$("next").onclick = () => { stop(); show(cur + 1); };
$("seek").oninput = () => { stop(); show(+$("seek").value); };
$("zoom").onchange = () => { LS.set("zoom", $("zoom").value); show(cur); };
if (LS.get("zoom")) $("zoom").value = LS.get("zoom");
document.addEventListener("keydown", e => {
  if (!F.length || e.target.tagName === "INPUT" && e.target.type === "text") return;
  if (e.key === "ArrowLeft") { stop(); show(cur - 1); e.preventDefault(); }
  else if (e.key === "ArrowRight") { stop(); show(cur + 1); e.preventDefault(); }
  else if (e.key === " ") { play(); e.preventDefault(); }
});
$("send").onclick = async () => {
  stop();
  try {
    const j = await api("/api/export", { i: cur });
    $("out").innerHTML = "";
    const line = (label, path) => {
      const p = document.createElement("div"), c = document.createElement("code"), b = document.createElement("button");
      c.textContent = path; b.textContent = "Копіювати";
      b.onclick = () => navigator.clipboard.writeText(path).then(() => b.textContent = "Скопійовано");
      p.append(label + " ", c, " ", b); $("out").append(p);
    };
    line("Збережено PNG:", j.png); line("Інфо TXT:", j.txt);
  } catch (e) { $("out").innerHTML = ""; $("out").append("помилка: " + e.message); }
};
</script></body></html>
"""

if __name__ == "__main__":
    selftest() if sys.argv[1:] == ["selftest"] else main()
