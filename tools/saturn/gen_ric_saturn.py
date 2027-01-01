#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Writes src/pc/ric_saturn_table.h: where Saturn Richter's blue coat goes.

Saturn Richter is the Saturn's RICHTER2 costume: PS1 moves, other art. The
table holds numbers only (no graphics); src/pc/ric_saturn.c reads the art from
the player's own Saturn files with it.

The mapping is from sotn-ultimate v1.6, mods/sotn-ultimate/tools/build_ric2.py
(AGPL-3.0-or-later). The Saturn art is the PS1's with one column in five
repeated: each PS1 sprite is matched against its RICHTER image to find the
dropped column and the offset, then the same RICHTER2 image is cut the same way.

    python3 tools/saturn/gen_ric_saturn.py --disks disks
"""
import argparse
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(__file__))
import character_viewer as cv  # noqa: E402

RAM = 0x8013C000
SAT = 0x060A5000
SHEET_TABLE, SPRITEBANK0, SPRITEBANK1 = 0x20, 0x170AC, 0x17AA0
PAL_FILE = 0x40000  # F_GAME2: CLUT 0x100
# whip-brandish arms: (rect in F_GAME2's VRAM block 6 (u0, v0, u1, v1),
# RIC_W2 offset, stride, dropped column, x offset[, y offset, image height])
ARMS = [
    ((112, 16, 128, 32), 21350, 24, 3, -2),
    ((112, 0, 128, 16), 21508, 24, 1, -5),
    ((64, 48, 88, 64), 21660, 24, 0, 5),
    ((88, 48, 112, 64), 0x5540, 32, 3, 2, 4, 9),
    ((80, 32, 96, 48), 21970, 24, 3, -2),
    ((112, 32, 128, 56), 22136, 16, 3, 2),
    ((96, 32, 112, 48), 22286, 16, 3, -2),
    ((96, 16, 112, 32), 22414, 16, 1, -2),
    ((96, 0, 112, 16), 22504, 16, 3, 1),
]
# the PS1 aura palettes that the Saturn has itself, as its banks
SAT_BANKS = {0x12B: 2, 0x12C: 3, 0x12D: 4, 0x12E: 6}


def narrow(img, phase):
    """drop the columns c % 5 == phase; a lone pixel in one keeps its place"""
    w = img.shape[1]
    out = img[:, [c for c in range(w) if c % 5 != phase]].copy()
    for c in range(w):
        if c % 5 != phase:
            continue
        none = np.zeros(img.shape[0], np.uint8)
        left = img[:, c - 1] if c > 0 else none
        right = img[:, c + 1] if c + 1 < w else none
        lost = (img[:, c] != 0) & (left == 0) & (right == 0)
        if lost.any():
            dst = sum(1 for k in range(c) if k % 5 != phase)
            dst = min(max(dst - 1, 0), out.shape[1] - 1)
            out[lost, dst] = img[lost, c]
    return out


def dropped_between(a, b, phase):
    """kept columns from absolute x a to b (signed)"""
    if b >= a:
        return (b - a) - sum(1 for x in range(a, b) if x % 5 == phase)
    return -dropped_between(b, a, phase)


def place_score(ps, nr, ox, oy):
    H, W = ps.shape
    h, w = nr.shape
    x0, y0 = min(0, ox), min(0, oy)
    x1, y1 = max(W, ox + w), max(H, oy + h)
    a = np.zeros((y1 - y0, x1 - x0), np.uint8)
    b = np.zeros_like(a)
    a[-y0:-y0 + H, -x0:-x0 + W] = ps
    b[oy - y0:oy - y0 + h, ox - x0:ox - x0 + w] = nr
    return int(np.count_nonzero(a != b))


def align(ps, sat):
    """best (mismatch, dropped column of the image, ox, oy)"""
    best = None
    for ph in range(5):
        nr = sat[:, [c for c in range(sat.shape[1]) if c % 5 != ph]]
        for oy in range(-4, 5):
            for ox in range(-10, 11):
                s = place_score(ps, nr, ox, oy)
                if best is None or s < best[0]:
                    best = (s, ph, ox, oy)
    return best


def largest_component(img):
    h, w = img.shape
    seen = np.zeros_like(img, bool)
    best = []
    for y in range(h):
        for x in range(w):
            if img[y, x] and not seen[y, x]:
                comp, stack = [], [(y, x)]
                seen[y, x] = True
                while stack:
                    cy, cx = stack.pop()
                    comp.append((cy, cx))
                    for ny in range(max(cy - 1, 0), min(cy + 2, h)):
                        for nx in range(max(cx - 1, 0), min(cx + 2, w)):
                            if img[ny, nx] and not seen[ny, nx]:
                                seen[ny, nx] = True
                                stack.append((ny, nx))
                if len(comp) > len(best):
                    best = comp
    out = np.zeros_like(img)
    for y, x in best:
        out[y, x] = img[y, x]
    return out


def pack_psx(img):
    flat = img.reshape(-1)
    return bytes((flat[0::2] | (flat[1::2] << 4)).tolist())


def unpack(data, n, high_first):
    d = np.frombuffer(data, np.uint8)[: n // 2]
    px = np.empty(n, np.uint8)
    px[int(not high_first)::2] = d >> 4
    px[int(high_first)::2] = d & 15
    return px


class Saturn:
    def __init__(self, root, name, **tables):
        self.p = dict(cv.CHARACTER_PROFILES["richter"], **tables)
        self.prg = open(f"{root}/saturn/{name}.PRG", "rb").read()
        self.chr = open(f"{root}/saturn/{name}.CHR", "rb").read()
        self.recs = cv.read_image_records(self.prg, self.p)
        self.streams = cv.read_stream_records(self.prg, len(self.recs), self.p)
        self.cache = {}

    def image(self, j):
        if j not in self.cache:
            wf, hf, _ = self.recs[j]
            o, s = self.streams[j]
            w, h = wf * 2, hf * 2
            d = cv.decompress_lzss(self.chr[o:o + s])
            self.cache[j] = unpack(d, w * h, True).reshape(h, w)
        return self.cache[j]

    def frames(self):
        ft = self.p["frame_table"] - SAT
        out = []
        for i in range((self.p["image_table"] - SAT - ft) // 4):
            o = struct.unpack_from(">I", self.prg, ft + i * 4)[0] - SAT
            if (struct.unpack_from(">H", self.prg, o)[0] >> 8) & 0x3F != 1:
                out.append(None)
                continue
            out.append(struct.unpack_from(">HhhH", self.prg, o + 4)[1:])
        return out  # (centre x, centre y, image)

    def palette(self, bank):
        t = self.p["palette_table"] - SAT
        return list(struct.unpack_from(">16H", self.prg, t + 2 + bank * 32))


def ps1_sheet(ric):
    ptrs = []
    o = SHEET_TABLE
    while True:
        p = struct.unpack_from("<I", ric, o)[0]
        if not RAM <= p < RAM + SPRITEBANK0 or (ptrs and o >= min(ptrs) - RAM):
            break
        ptrs.append(p)
        o += 4
    sprites = []
    for p in ptrs:
        q = p - RAM
        w, h, px, py = ric[q:q + 4]
        art = unpack(ric[q + 4:], w * h, False).reshape(h, w)
        sprites.append((w, h, px, py, art, q))
    frames = []
    o, lim = SPRITEBANK0, SPRITEBANK1
    while o < lim:
        p = struct.unpack_from("<I", ric, o)[0]
        if p == 0:
            frames.append(None)
        else:
            lim = min(lim, p - RAM)
            f, x, y, _ = struct.unpack_from("<Hhhh", ric, p - RAM)
            frames.append(f & 0x7FFF)
        o += 4
    return sprites, frames


def fnv(h, data):
    for b in data:
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h


def main():
    root_default = os.path.join(os.path.dirname(__file__), "..", "..")
    ap = argparse.ArgumentParser()
    ap.add_argument("--disks", default=os.path.join(root_default, "disks"))
    ap.add_argument("--out", default=os.path.join(
        root_default, "src", "pc", "ric_saturn_table.h"))
    args = ap.parse_args()
    root = args.disks

    ric = open(f"{root}/us/BIN/RIC.BIN", "rb").read()
    sprites, frames = ps1_sheet(ric)
    s1 = Saturn(root, "RICHTER")
    s2 = Saturn(root, "RICHTER2", image_table=0x060C120C,
                frame_table=0x060C0EA0)
    f1, f2 = s1.frames(), s2.frames()
    assert len(frames) == len(f1) <= len(f2)
    # where RICHTER2 puts each image against RICHTER (left/top edges)
    delta, cand = {}, {}
    for f, sprite in enumerate(frames):
        if sprite is None:
            continue
        a, b = f1[f], f2[f]
        j = a[2]
        assert b[2] == j, f
        cand.setdefault(sprite, set()).add(j)
        h1, w1 = s1.image(j).shape
        h2, w2 = s2.image(j).shape
        e = (a[0] - w1 // 2, a[1] - h1 // 2, b[0] - w2 // 2, b[1] - h2 // 2)
        assert j not in delta or (e[2] - e[0], e[3] - e[1]) == (
            delta[j][2] - delta[j][0], delta[j][3] - delta[j][1]), j
        delta.setdefault(j, e)
    groups = {}  # sprites that share one data block on the PS1
    for i, s in enumerate(sprites):
        groups.setdefault(s[5], []).append(i)

    rows, sprite_row, fixes, art = [], [0] * len(sprites), {}, []
    for off, members in sorted(groups.items()):
        w, h, px, py, ps, _ = sprites[members[0]]
        js = set()
        for i in members:
            js |= cand.get(i, set())
        best = None
        for j in sorted(js):
            r = align(ps, s1.image(j))
            if best is None or r[0] < best[0][0]:
                best = (r, j)
        if best is None or best[0][0] > 0.15 * np.count_nonzero(ps):
            # placeholder art: the Saturn image it is a copy of
            for j in range(len(s1.recs)):
                if abs(s1.image(j).shape[0] - h) > 4 or j not in delta:
                    continue
                r = align(ps, s1.image(j))
                if best is None or r[0] < best[0][0]:
                    best = (r, j)
        (_, ph, ox, oy), j = best
        l1, t1, l2, t2 = delta[j]
        phase = (l1 + ph) % 5
        local = (phase - l2) % 5
        img = narrow(s2.image(j), local)
        ys, xs = np.nonzero(img)
        cx, cy = int(xs.min()), int(ys.min())
        c = img[cy:ys.max() + 1, cx:xs.max() + 1]
        c = np.pad(c, ((0, 0), (0, -c.shape[1] % 4)))
        ch, cw = c.shape
        x = px + ox + dropped_between(l1, l2, phase) + cx
        y = py + oy + (t2 - t1) + cy
        assert cw <= 64 and ch <= 64 and x <= 255 and y <= 255
        fx, fy = min(x, 0), min(y, 0)
        x, y = x - fx, y - fy
        if fx or fy:
            for f, sprite in enumerate(frames):
                if sprite in members:
                    fixes[f] = (fx, fy)
        for i in members:
            sprite_row[i] = len(rows)
        o, s = s2.streams[j]
        sh, sw = s2.image(j).shape
        rows.append((o, s, sw, sh, local, cx, cy, cw, ch, x, y))
        art.append(bytes([cw, ch, x, y]) + pack_psx(c))

    # palettes: every PS1 Richter body palette (a variant of 0x120)
    g2 = open(f"{root}/us/BIN/F_GAME2.BIN", "rb").read()

    def pspal(k):
        return list(struct.unpack_from("<16H", g2, PAL_FILE + (k - 0x100) * 32))

    base, r2 = pspal(0x120), s2.palette(0)
    assert all((base[i] ^ s1.palette(0)[i]) & 0x7FFF == 0 for i in range(1, 16))
    pals, palbytes = [], []
    for k in range(0x100, 0x200):
        p = pspal(k)
        same = [i for i in range(1, 16) if (p[i] ^ base[i]) & 0x7FFF == 0]
        if len(same) < 10:
            continue
        q = list(p)
        bank = SAT_BANKS.get(k, 0)
        if bank:
            q[1:] = s2.palette(bank)[1:]
        else:
            for i in same:
                q[i] = (r2[i] & 0x7FFF) | (p[i] & 0x8000)
            # 0x14E has its own colour 15: the cuffs are black without this
            if k == 0x14E:
                q[15] = r2[15]
        if q != p:
            pals.append((k, bank))
            palbytes.append(struct.pack("<16H", *q))

    arms, armbytes = [], []
    w2 = open(f"{root}/saturn/RIC_W2.CHR", "rb").read()
    for arm in ARMS:
        (u0, v0, u1, v1), o, stride, ph, ox = arm[:5]
        oy, ih = arm[5:] if len(arm) > 5 else (0, v1 - v0)
        px = unpack(w2[o:], stride * ih, True).reshape(ih, stride)
        nr = largest_component(narrow(px, ph))
        out = np.zeros((v1 - v0, u1 - u0), np.uint8)
        for y in range(ih):
            for x in range(nr.shape[1]):
                if nr[y, x] and 0 <= x + ox < u1 - u0 and y + oy < v1 - v0:
                    out[y + oy, x + ox] = nr[y, x]
        arms.append((u0, v0, u1 - u0, v1 - v0, o, stride, ih, ph, ox, oy))
        armbytes.append(pack_psx(out))

    digest = 2166136261
    for i in range(len(sprites)):
        digest = fnv(digest, art[sprite_row[i]])
    for b in armbytes + palbytes:
        digest = fnv(digest, b)
    size = sum((len(a) + 3) & ~3 for a in art)

    t = [
        "// SPDX-License-Identifier: AGPL-3.0-or-later",
        "// Made by tools/saturn/gen_ric_saturn.py, do not edit. Numbers only: "
        "the art",
        "// is read from the player's Saturn files. Mapping: sotn-ultimate "
        "build_ric2.py.",
        f"#define RIC_SAT_SPRITES {len(sprites)}",
        f"#define RIC_SAT_SHEET_SIZE {size}",
        f"#define RIC_SAT_DIGEST 0x{digest:08X}u",
        "",
        "// RICHTER2.CHR stream (offset, size), its image (w, h), the dropped",
        "// column, the cut (x, y, w, h), the PS1 pivot",
        "static const struct {",
        "    unsigned int off;",
        "    unsigned short size;",
        "    unsigned char sw, sh, drop, cx, cy, w, h, px, py;",
        "} ric_sat_rows[] = {",
        *["    {%s}," % ", ".join(map(str, r)) for r in rows],
        "};",
        "",
        "static const unsigned char ric_sat_sprite_row[RIC_SAT_SPRITES] = {",
        *["    " + " ".join(f"{v}," for v in sprite_row[i:i + 12])
          for i in range(0, len(sprite_row), 12)],
        "};",
        "",
        "// spritebank0 frames that need another offset: frame, dx, dy",
        "static const short ric_sat_frame_fix[][3] = {",
        *[f"    {{{f}, {x}, {y}}}," for f, (x, y) in sorted(fixes.items())],
        "};",
        "",
        "// RIC_W2.CHR arms: rect in F_GAME2 block 6, offset, stride, height,",
        "// dropped column, place in the rect",
        "static const struct {",
        "    unsigned char u, v, w, h;",
        "    unsigned short off;",
        "    unsigned char stride, ih, drop;",
        "    signed char ox, oy;",
        "} ric_sat_arms[] = {",
        *["    {%s}," % ", ".join(map(str, a)) for a in arms],
        "};",
        "",
        "// F_GAME2 palettes: CLUT, the RICHTER2.PRG bank it takes (0: bank 0",
        "// where the colour equals CLUT 0x120)",
        "static const unsigned short ric_sat_pals[][2] = {",
        *[f"    {{0x{k:03X}, {b}}}," for k, b in pals],
        "};",
        "",
    ]
    open(args.out, "w", newline="\n").write("\n".join(t))
    print(f"{len(sprites)} sprites, {len(rows)} images, {len(arms)} arms, "
          f"{len(pals)} palettes, {size} bytes, frame fixes {fixes}")


if __name__ == "__main__":
    main()
