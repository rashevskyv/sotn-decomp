#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The Spanish area names and the "Bloodlines" title card, from the owner's PSP disc.

es_extract.py calls extract() and writes disks/text/es_banners.json (game art: never in git).
`sotn_lang.py pack` calls records(): art.bin pictures that replace the US VRAM pages at (64, 256).
Without arguments this file checks its layout code on made-up pixels.
"""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
FILE = "es_banners.json"

# the US picture of each zone under assets/st/
US = {"no0": "no0/stage_title_no0", "no1": "no1/D_8019519C", "lib": "lib/gfx_stage_name_en",
      "cat": "cat/gfx_stage_name_en", "no2": "no2/stage_title_no2", "chi": "chi/bn_gfx_stage_name_en",
      "dai": "dai/gfx_stage_name_en", "no4": "no4/D_80185400", "are": "are/gfx_stage_name_en",
      "top": "top/gfx_stage_name_en", "nz0": "nz0/stage_title_nz0_us", "nz1": "nz1/D_80186530",
      "dre": "dre/gfx_stage_name_en", "st0": "st0/stage_title_st0_us"}
# PSPBIN/st0.bin: D_pspeu_092545D8 (the Spanish card) and D_pspeu_09253FB0 (its palette)
CARD, CARD_CLUT, ST0_VRAM, ST0_START = 0x092545D8, 0x09253FB0, 0x09237700, 0x80


def inflate(src):
    """The game's picture packing: an 8-byte table, then 4-bit codes. Returns 4-bit texels."""
    d = src[:8]
    nibbles = (n for b in src[8:] for n in (b >> 4, b & 15))
    g = lambda: next(nibbles)
    out = []
    while True:
        op = g()
        if op == 0:
            out += [0] * ((g() << 4) + g() + 0x13)
        elif op == 1:
            out.append(g())
        elif op == 2:
            out += [g()] * 2
        elif op in (3, 4):
            out += [g() for _ in range(op - 1)]
        elif op == 5:
            c = g()
            out += [c] * (g() + 3)
        elif op == 6:
            out += [0] * (g() + 3)
        elif op == 15:
            return out
        else:
            k, a = d[op - 7] & 0xF0, d[op - 7] & 15
            out += [a] * {0x10: 1, 0x20: 2}.get(k, 0) if k != 0x60 else [0] * (a + 3)


def extract(read):
    """read(path under PSP_GAME/USRDIR/res/ps) -> bytes or None. {name: pixels as hex digits}."""
    import yaml
    with open(os.path.join(REPO, "config", "assets.pspeu.yaml"), encoding="utf-8") as f:
        cfg = yaml.safe_load(f)
    out = {}
    for f in cfg["files"]:
        zone = f["target"].rsplit("/", 1)[-1][:-4]
        for seg in f.get("segments") or []:
            for a in seg.get("assets") or []:
                if zone in US and a[1] == "cmpgfx" and a[2].endswith("stage_name_sp"):
                    raw = read(f"PSPBIN/{zone}.bin")
                    if raw:  # 128x64: the left half of the name over the right half
                        out[zone] = "".join("%x" % v for v in inflate(raw[a[0]:])[:128 * 64])
    raw = read("PSPBIN/st0.bin")
    if raw:
        at = lambda vram: vram - ST0_VRAM + ST0_START
        out["st0"] = "".join("%x" % v for v in inflate(raw[at(CARD):])[:128 * 43])
        clut = at(CARD_CLUT)
        out["st0_grey"] = [(raw[clut + 2 * i] & 31) * 255 // 31 for i in range(16)]
    return out


def squeeze(rows, limit=232):
    """Crops a strip to its ink and brings it to `limit` columns: first the gaps between words
    shrink (to 5 columns at least: at 3 two words read as one), then, if that is not enough,
    the picture is resampled."""
    ink = [any(r[x] for r in rows) for x in range(len(rows[0]))]
    keep = list(range(ink.index(True), len(ink) - ink[::-1].index(True)))
    while len(keep) > limit:
        best, run = [], []
        for x in keep:
            run = [] if ink[x] else run + [x]
            if len(run) > len(best):
                best = run
        if len(best) <= 5:
            break
        keep.remove(best[0])
    out = [[r[x] for x in keep] for r in rows]
    if len(keep) > limit:
        from PIL import Image
        im = Image.new("L", (len(keep), len(out)))
        im.putdata([v * 17 for r in out for v in r])
        px = list(im.resize((limit, len(out)), Image.Resampling.LANCZOS).getdata())
        out = [[(v + 8) // 17 for v in px[y * limit:(y + 1) * limit]] for y in range(len(out))]
    return out


def zone_page(px):
    """PSP 128x64 -> the US 128x128 page. The US name is a 240x40 strip: texels 0..119 at (0, 0),
    120..239 at (8, 64) (src/st/e_stage_name_us.h). The two quads show the texels 4..235."""
    strip = [px[y * 128:y * 128 + 128] + px[(y + 32) * 128:(y + 32) * 128 + 128] for y in range(32)]
    strip = squeeze(strip)
    width = len(strip[0])
    left = min(max(120 - width // 2, 4), 236 - width)  # texel 120 is the screen centre
    page = [[0] * 128 for _ in range(128)]
    for y, row in enumerate(strip):
        for x, v in enumerate(row, left):
            if x < 120:
                page[y + 8][x] = v  # 8 rows down: the baseline of the US names
            else:
                page[y + 8 + 64][x - 120 + 8] = v
    return page


def card_page(px, grey, us_grey):
    """The PSP card keeps its columns. Line 1 (rows 8..19) goes to rows 3..14 and line 2 (rows
    22..40) to rows 18..36: while the lines slide in, one US quad shows the rows 0..14 and the
    other the rows 16..41 (src/st/st0/title_card.c). Its colours become the nearest ones of the
    US palette."""
    near = [0] + [min(range(1, 16), key=lambda i: abs(us_grey[i] - g)) for g in grey[1:]]
    page = [[0] * 128 for _ in range(128)]
    for y in range(5, 43):
        page[y - 5 if y < 21 else y - 4] = [near[v] for v in px[y * 128:(y + 1) * 128]]
    return page


def records(data_root, vram_of, vram_rect, fnv):
    """art.bin records ({name, x, y, w, h, first, whole, le}); [] without es_banners.json.
    vram_of(png path) and vram_rect are sotn_lang's: they give the US page the record replaces."""
    path = os.path.join(data_root, "disks", "text", FILE)
    if not os.path.isfile(path):
        print("area names es: no " + FILE + " (run es_extract.py); they stay English")
        return []
    with open(path, encoding="utf-8") as f:
        src = json.load(f)
    out, missing = [], []
    for zone, pic in US.items():
        png = os.path.join(data_root, "assets", "st", pic + ".png")
        if zone not in src or not os.path.isfile(png):
            missing.append(zone)
            continue
        stock = vram_rect(vram_of(png), 64, 256, 32, 128)
        px = [int(c, 16) for c in src[zone]]
        if zone == "st0":
            from PIL import Image
            us_grey = Image.open(png).getpalette()[:48:3]
            page = card_page(px, src["st0_grey"], us_grey)
        else:
            page = zone_page(px)
        le = bytes(r[x] | r[x + 1] << 4 for r in page for x in range(0, 128, 2))
        out.append({"name": "es_zone_" + zone, "x": 64, "y": 256, "w": 32, "h": 128,
                    "first": fnv(stock[0]), "whole": fnv(b"".join(stock)), "le": le})
    print(f"area names es: {len(out)} pictures" + (f", stay English: {missing}" if missing else ""))
    return out


def demo():
    # a name of the full PSP width, with three gaps: it must fit the quads and stay in order
    px = [0] * (128 * 64)
    for y in range(8, 24):
        for x in range(4, 252):
            if x % 64 > 8:
                half, col = x // 128, x % 128
                px[(y + 32 * half) * 128 + col] = 15
    page = zone_page(px)
    strip = [page[y][:120] + page[y + 64][8:] for y in range(64)]
    ink = [x for x in range(240) if any(r[x] for r in strip)]
    assert ink[0] >= 4 and ink[-1] <= 235, (ink[0], ink[-1])
    assert [y for y in range(64) if any(strip[y])] == list(range(16, 32))
    assert not any(any(r) for r in page[40:64]) and not any(any(r) for r in page[104:])
    # too wide without gaps: resampled
    assert len(squeeze([[15] * 256] * 2)[0]) == 232
    card = [0] * (128 * 43)
    card[8 * 128], card[19 * 128 + 1], card[22 * 128], card[40 * 128] = 4, 4, 1, 1
    page = card_page(card, [0, 115, 164, 197, 255] + [0] * 11, [i * 17 for i in range(16)])
    assert [y for y in range(128) if any(page[y])] == [3, 14, 18, 36]
    assert page[3][0] == 15 and page[18][0] == 7
    print("stage_pics: ok")


if __name__ == "__main__":
    demo()
