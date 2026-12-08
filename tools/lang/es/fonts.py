#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Writes the glyph files of the Spanish pack: font8.png, font8_map.json, dfont.png, bios12.png,
glyphs.json (what tools/lang/sotn_lang.py reads with SOTN_LANG=es).

usage: python3 tools/lang/es/fonts.py [preview.png]

Only the letters and marks no stock font has need glyphs: á é í ó ú ü ñ Á É Í Ó Ú Ñ ¿ ¡. Each is a
base letter plus an accent drawn here, or ? ! turned half a turn.
  font8.png   the 8x8 sheet: the base letters come from the stock sheet on the disc (F_GAME.BIN), so
              this picture holds stock pixels and stays out of git (.gitignore).
  dfont.png   the 8x11 dialogue and menu font: tools/lang/serif_latin.py and, for the letters it
              takes from the Cyrillic set, uk/dfont.png. It holds A-Z and a-z too.
  bios12.png  the 12x16 font: tools/lang/latin12.png as built into src/pc/latin12.h.
The three pictures are build output (build.py runs this before the pack): not in git.
"""
import ast
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LANGDIR = os.path.dirname(HERE)
REPO = os.path.dirname(os.path.dirname(LANGDIR))
os.environ["SOTN_LANG"] = "es"
sys.path.insert(0, LANGDIR)
import sotn_lang as L  # noqa: E402
from PIL import Image  # noqa: E402

LETTERS = L.ES_LETTERS
# accented letter or turned mark -> (base, accent)
PARTS = {
    "á": ("a", "acute"), "é": ("e", "acute"), "í": ("i", "acute"), "ó": ("o", "acute"),
    "ú": ("u", "acute"), "ü": ("u", "dots"), "ñ": ("n", "tilde"),
    "Á": ("A", "acute"), "É": ("E", "acute"), "Í": ("I", "acute"), "Ó": ("O", "acute"),
    "Ú": ("U", "acute"), "Ñ": ("N", "tilde"), "¿": ("?", "turn"), "¡": ("!", "turn"),
}
assert set(PARTS) == set(LETTERS)

# One font size: cell width and height, the first row of the lowercase body, of the capitals, the
# row after the baseline, the first row an accented capital may use, and the accent pixels as
# (column from the letter's centre, row) for a lowercase letter; a capital moves them up by `up`.
SIZES = {
    8: dict(w=8, h=8, low=2, cap=0, end=7, newcap=2, up=0, accent={
        "acute": [(2, 0), (1, 1)],
        "dots": [(-1, 0), (2, 0)],
        "tilde": [(-1, 0), (0, 0), (3, 0), (-2, 1), (1, 1), (2, 1)]}),
    11: dict(w=8, h=11, low=3, cap=1, end=10, newcap=3, up=0, accent={
        "acute": [(2, 0), (1, 1), (0, 1)],
        "dots": [(-1, 1), (2, 1)],
        "tilde": [(-1, 0), (2, 0), (-2, 1), (0, 1), (1, 1)]}),
    15: dict(w=12, h=15, low=6, cap=2, end=14, newcap=4, up=2, accent={
        "acute": [(2, 2), (3, 2), (1, 3), (2, 3), (0, 4), (1, 4)],
        "dots": [(-2, 3), (-2, 4), (2, 3), (2, 4)],
        "tilde": [(-1, 3), (0, 3), (3, 3), (-2, 4), (1, 4), (2, 4)]}),
}


def bbox(cell):
    ys = [y for y, row in enumerate(cell) if any(row)]
    xs = [x for row in cell for x, on in enumerate(row) if on]
    return min(xs), max(xs), min(ys), max(ys)


def shorten(rows, n):
    """Drops rows until n are left: each time the inner row most like the row above it."""
    rows = list(rows)
    while len(rows) > n:
        mid = (len(rows) - 1) / 2
        k = min(range(1, len(rows) - 1),
                key=lambda i: (sum(a != b for a, b in zip(rows[i], rows[i - 1])), abs(i - mid)))
        del rows[k]
    return rows


def turned(base, size):
    """A mark turned half a turn inside its own box: ? -> the inverted one."""
    s = SIZES[size]
    x0, x1, y0, y1 = bbox(base)
    out = [[False] * s["w"] for _ in range(s["h"])]
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            out[y][x] = base[y0 + y1 - y][x0 + x1 - x]
    return out


def accented(base, base_char, kind, size):
    """The cell (rows of bools) of a letter or mark from its base cell."""
    s = SIZES[size]
    if kind == "turn":
        return turned(base, size)
    cell = [list(r) for r in base]
    blank = [False] * s["w"]
    if base_char.isupper():
        body = shorten(cell[s["cap"]:s["end"]], s["end"] - s["newcap"])
        cell = [list(blank) for _ in range(s["newcap"])] + body + cell[s["end"]:]
        dy = -s["up"]
    else:
        for y in range(s["low"]):  # the dot of the i
            cell[y] = list(blank)
        dy = 0
    x0, x1, _, _ = bbox(cell)
    centre = (x0 + x1) // 2
    if size == 8 and base_char == "i":  # the stem is the right half of the serifs
        centre -= 1
    pixels = s["accent"][kind]
    # keep the whole accent inside the cell (the 8x11 cells leave column 7 empty)
    right = s["w"] - (2 if size == 11 else 1)
    shift = min(0, right - centre - max(x for x, _ in pixels))
    shift = max(shift, -centre - min(x for x, _ in pixels))
    for x, y in pixels:
        cell[max(0, y + dy)][centre + x + shift] = True
    return cell


def build(base_cells, size):
    """{char: cell} of LETTERS from {base char: cell}."""
    return {ch: accented(base_cells[b], b, k, size) for ch, (b, k) in PARTS.items()}


# ---------------------------------------------------------------- sources

def stock8():
    L.TABLE, L.TABLE_INDEX = L.rust_table()
    sheet = L.fgame_sheet()
    inks = {v for r in sheet for v in r} - {0}
    assert inks, "empty stock sheet"
    return {b: [[v != 0 for v in row] for row in L.sheet_cell(sheet, L.TABLE_INDEX[b], 0)]
            for b, _ in PARTS.values()}


# the straight double quote of the dialogue text
QUOTE = ["........", ".#..#...", ".#..#...", ".#..#...", "........", "........", "........", "........",
         "........", "........", "........"]


def dialogue11():
    """{char: 11 rows of 8 bools} for A-Z a-z ! , - . : ?"""
    src = open(os.path.join(LANGDIR, "serif_latin.py"), encoding="utf-8").read()
    lat = {n.targets[0].id: ast.literal_eval(n.value) for n in ast.parse(src).body
           if isinstance(n, ast.Assign) and n.targets[0].id in ("SAME", "DESIGN")}
    uk = os.path.join(LANGDIR, "uk")
    g = json.load(open(os.path.join(uk, "glyphs.json"), encoding="utf-8"))["dfont"]
    chars = g["order"] + g["punct"]
    im = Image.open(os.path.join(uk, "dfont.png"))
    w, px = im.size[0], im.tobytes()

    def cell(k):
        return [[px[((k // 16) * 11 + y) * w + (k % 16) * 8 + x] != 0 for x in range(8)] for y in range(11)]

    out = {}
    for ch, d in lat["DESIGN"].items():
        out[ch] = [[p == "#" for p in r] for r in d]
    for ch, cyr in lat["SAME"].items():
        out[ch] = cell(chars.index(cyr))
    for ch in "!,-.:?":
        out[ch] = cell(len(g["order"]) + g["punct"].index(ch))
    return out


def latin12():
    """{base char: 15 rows of 12 bools} from src/pc/latin12.h (16 columns d0 d1 d1 d2)."""
    src = open(os.path.join(REPO, "src", "pc", "latin12.h"), encoding="utf-8").read()
    table = {int(m[1], 16): [int(v, 16) for v in m[2].split(",")]
             for m in re.finditer(r"\{0x([0-9A-F]{4}), \{([^}]*)\}\}", src)}
    out = {}
    for b, _ in PARTS.values():
        if b == "!":
            code = 0x8149
        elif b == "?":
            code = 0x8148
        else:
            code = 0x8281 + ord(b) - ord("a") if b.islower() else 0x8260 + ord(b) - ord("A")
        out[b] = [[bool(v >> (15 - 4 * gr - c) & 1) for gr in range(4) for c in (0, 1, 3)] for v in table[code]]
    return out


def widen(cell):
    """12 columns -> the 16 of bios.bin: d0 d1 d1 d2 for each three."""
    return [[row[3 * gr + c] for gr in range(4) for c in (0, 1, 1, 2)] for row in cell]


def save(name, cells, cw, ch, palette, ink, size=None):
    """cells: [(index, cell)] into a P picture of 16 cells a row."""
    size = size or (16 * cw, (max(k for k, _ in cells) // 16 + 1) * ch)
    im = Image.new("P", size)
    im.putpalette(palette)
    for k, cell in cells:
        for y, row in enumerate(cell):
            for x, on in enumerate(row):
                if on:
                    im.putpixel(((k % 16) * cw + x, (k // 16) * ch + y), ink)
    im.save(os.path.join(HERE, name))
    return im


def main():
    grey = [v for i in range(16) for v in (i * 17,) * 3]
    bw = [0, 0, 0, 255, 255, 255] + [0] * 762

    cells8 = build(stock8(), 8)
    img8 = save("font8.png", [(L.UK_CODE[c], cells8[c]) for c in LETTERS], 8, 8, grey, 6, (128, 128))
    with open(os.path.join(HERE, "font8_map.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump({"cells": {c: f"0x{L.UK_CODE[c]:02X}" for c in LETTERS},
                   "rule": "menu and _S strings: byte = cell code; dialogue scripts use dfont.png",
                   "sheet": "F_GAME.BIN block 24 = VRAM 896,256 (4bpp, tpage 0x1E)"},
                  f, ensure_ascii=False, indent=1)
        f.write("\n")

    base11 = dialogue11()
    cells11 = build(base11, 11)
    upper_lower = "".join(chr(c) for c in range(65, 91)) + "".join(chr(c) for c in range(97, 123))
    order = upper_lower + "".join(c for c in LETTERS if c not in "¿¡")
    punct = "!,-.:?¿¡\""
    chars = order + punct
    base11["\""] = [[p == "#" for p in r] for r in QUOTE]
    imgd = save("dfont.png", [(k, cells11.get(c) or base11[c]) for k, c in enumerate(chars)], 8, 11, bw, 1)

    cells15 = build(latin12(), 15)
    imgb = save("bios12.png", [(k, widen(cells15[c])) for k, c in enumerate(LETTERS)], 16, 15, bw, 1)

    with open(os.path.join(HERE, "glyphs.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump({"bios12": {"private": LETTERS, "serif": ""},
                   "dfont": {"order": order, "punct": punct}}, f, ensure_ascii=False, indent=1)
        f.write("\n")

    if len(sys.argv) > 1:
        sheet = Image.new("L", (256, 200), 0)
        for im, y in ((img8, 0), (imgd, 130), (imgb, 185)):
            sheet.paste(im.point(lambda v: 255 if v else 0, "L"), (0, y))
        sheet.resize((1024, 800), Image.NEAREST).save(sys.argv[1])
    print("font8.png, font8_map.json, dfont.png, bios12.png, glyphs.json written")


if __name__ == "__main__":
    main()
