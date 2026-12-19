#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Unpack an old bug frame ring file (recordings/ring_*.bin). The game no longer
writes them: src/pc/glitch_ring.c saves PNG folders with frames.json.

usage: ring_decode.py <ring.bin> [<outdir>]   PNGs + info.csv (default: <ring>_frames/)
       ring_decode.py selftest                 encode, decode, compare
Frames are written oldest first: 0001_NO3_r11_c20-39.png. A cut file (the game
ended during the write) gives the frames that are complete.
"""
import csv
import os
import struct
import sys
import tempfile
import zlib

HEADER = struct.Struct("<8sIIIHHHHII32s16s")  # RingHeader, 84 bytes
PAD_TAG = b"PAD1"  # optional v2 header extension: the reserved u16 is pad 1
TEXT = ["stage_name", "aspect", "character", "lang"]
# v2 adds game_state and engine_step.
FIELDS = ["frame", "ms", "player_x", "player_y", "camera_x", "camera_y", "w", "h",
          "room", "cell_x", "cell_y", "stage", "inverted", "game_state", "engine_step", "pad"] + TEXT
LAYOUT = {  # file version: RingRecord struct, its fields
    1: (struct.Struct("<IIiiiiHHhhhBB8s8s8s8s"),
        [k for k in FIELDS if k not in ("game_state", "engine_step", "pad")]),
    2: (struct.Struct("<IIiiiiHHhhhBBBBH8s8s8s8s"), FIELDS[:15] + ["reserved"] + TEXT),
}
VERSION = 2
assert HEADER.size == 84 and [layout.size for layout, _ in LAYOUT.values()] == [68, 72]


def text(b):
    return b.split(b"\0", 1)[0].decode("ascii", "replace")


def rgb565_to_rgb(data):
    out = bytearray(len(data) // 2 * 3)
    for i, (v,) in enumerate(struct.iter_unpack("<H", data)):
        r, g, b = v >> 11, (v >> 5) & 63, v & 31
        out[i * 3:i * 3 + 3] = bytes(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)))
    return bytes(out)


def write_png(path, w, h, rgb):
    try:
        from PIL import Image
        Image.frombytes("RGB", (w, h), rgb).save(path)
        return
    except ImportError:
        pass
    raw = b"".join(b"\0" + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def read(path):
    """(header dict, [(record dict, rgb565 bytes)])"""
    with open(path, "rb") as f:
        data = f.read()
    h = dict(zip(["magic", "version", "header_bytes", "record_bytes", "fps", "count", "max_w",
                  "max_h", "format", "capture_us", "game_version", "platform"],
                 HEADER.unpack_from(data)))
    assert h["magic"] == b"SOTNRING", "not a ring file"
    record, names = LAYOUT.get(h["version"], (None, None))
    assert record and h["format"] == 1 and h["record_bytes"] == record.size, h
    for k in ("magic", "game_version", "platform"):
        h[k] = text(h[k])
    frames, at = [], h["header_bytes"]
    pad_end = HEADER.size + len(PAD_TAG)
    has_pad = h["version"] == 2 and at >= pad_end and data[HEADER.size:pad_end] == PAD_TAG
    while at + record.size <= len(data) and len(frames) < h["count"]:
        r = dict.fromkeys(FIELDS, "")  # missing fields in older versions stay blank
        r.update(zip(names, record.unpack_from(data, at)))
        pad = r.pop("reserved", None)
        if has_pad:
            r["pad"] = pad
        for k in TEXT:
            r[k] = text(r[k])
        n = r["w"] * r["h"] * 2
        at += record.size
        if at + n > len(data):
            break  # cut file
        frames.append((r, data[at:at + n]))
        at += n
    return h, frames


def decode(path, out):
    h, frames = read(path)
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "info.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["# version", h["game_version"], "platform", h["platform"], "fps", h["fps"],
                    "frames", h["count"], "capture_us", h["capture_us"]])
        w.writerow(["file"] + FIELDS)
        for i, (r, px) in enumerate(frames, 1):
            name = "%04d_%s_r%d_c%d-%d.png" % (i, r["stage_name"], r["room"], r["cell_x"], r["cell_y"])
            write_png(os.path.join(out, name), r["w"], r["h"], rgb565_to_rgb(px))
            w.writerow([name] + [r[k] for k in FIELDS])
    print(f"{len(frames)}/{h['count']} frames, {h['fps']} fps, {h['game_version']} {h['platform']} -> {out}")
    return h, frames


def encode(path, frames, fps=30, version="test", platform="linux", file_version=VERSION):
    """frames: [(record dict, rgb565 bytes)], as glitch_ring.c SaveRing writes."""
    record, names = LAYOUT[file_version]
    tag = PAD_TAG if file_version == 2 and any("pad" in r for r, _ in frames) else b""
    with open(path, "wb") as f:
        f.write(HEADER.pack(b"SOTNRING", file_version, HEADER.size + len(tag), record.size,
                            fps, len(frames), 432, 240, 1, 0, version.encode(), platform.encode()))
        f.write(tag)
        for r, px in frames:
            v = [r.get("pad" if tag and k == "reserved" else k, 0) for k in names]
            f.write(record.pack(*[x.encode() if isinstance(x, str) else x for x in v]))
            f.write(px)


def selftest():
    def rec(i):
        return dict(frame=100 + i, ms=1000 + 33 * i, player_x=-5, player_y=300, camera_x=256,
                    camera_y=0, w=4, h=2, room=11, cell_x=20, cell_y=39 + i, stage=0x0B, inverted=0,
                    game_state=2, engine_step=1, pad=i * 0x2140, stage_name="NO3", aspect="16:9", character="ALUCARD", lang="uk")
    # pure red, green, blue, white and a ramp: RGB565 values and their RGB888
    px = struct.pack("<8H", 0xF800, 0x07E0, 0x001F, 0xFFFF, 0x0000, 0x8410, 0x0841, 0x7BEF)
    frames = [(rec(i), px) for i in range(3)]
    with tempfile.TemporaryDirectory() as tmp:
        ring = os.path.join(tmp, "ring.bin")
        encode(ring, frames)
        h, back = decode(ring, os.path.join(tmp, "out"))
        assert h["count"] == 3 and h["game_version"] == "test" and back == frames, back
        rgb = rgb565_to_rgb(px)
        assert rgb[:12] == bytes([255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255]), rgb
        names = sorted(os.listdir(os.path.join(tmp, "out")))
        assert names == ["0001_NO3_r11_c20-39.png", "0002_NO3_r11_c20-40.png",
                         "0003_NO3_r11_c20-41.png", "info.csv"], names
        png = open(os.path.join(tmp, "out", names[0]), "rb").read()
        assert png[:8] == b"\x89PNG\r\n\x1a\n" and struct.unpack(">II", png[16:24]) == (4, 2)
        rows = list(csv.reader(open(os.path.join(tmp, "out", "info.csv"))))
        assert rows[2][0] == names[0] and rows[2][FIELDS.index("character") + 1] == "ALUCARD", rows
        with open(ring, "r+b") as f:  # a cut file keeps its whole frames
            f.truncate(os.path.getsize(ring) - 5)
        assert len(read(ring)[1]) == 2
        encode(ring, frames, file_version=1)  # a version 1 file still reads
        v1 = read(ring)[1]
        assert len(v1) == 3 and v1[0][0]["game_state"] == "" and v1[0][0]["cell_y"] == 39, v1
    print("ring_decode selftest ok")


if __name__ == "__main__":
    if sys.argv[1:] == ["selftest"]:
        selftest()
    elif len(sys.argv) in (2, 3):
        decode(sys.argv[1], sys.argv[2] if len(sys.argv) == 3 else
               os.path.splitext(sys.argv[1])[0] + "_frames")
    else:
        sys.exit(__doc__)
