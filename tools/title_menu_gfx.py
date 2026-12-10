#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The art of the title menu (src/st/sel/title_menu.h) as a C header.

usage: title_menu_gfx.py <art dir> <out.h>

<art dir> (git-ignored, disks/titlemenu/ by default) holds
  gothic_font/atlas.png, gothic_font/metrics.json
  hd/frame_big.png (672x120), hd/arrow_up.png, hd/arrow_down.png (66x36)
The header has one PNG atlas, 2048 wide, and where each piece is, in texels of
the 256xTM_ROWS 4 bpp rect it replaces (8 atlas pixels each). A missing file:
TITLE_MENU_ART 0, and START works as before.

The atlas also gets the serif font of the game (the 8x11 cells of item
descriptions, tools/menu_editor/preview_font.json: uk, es and ASCII), each
pixel SERIF_PX atlas pixels with no smoothing, with a shadow 1 pixel right and
down.
"""
import io
import json
import os
import sys

SIZE = 2048  # psyz takes no larger HD picture
T = 8        # atlas pixels per texel
USE = 255 * T  # a texture coordinate is a byte: the last texel is not used
FONT_SCALE = 0.5
SERIF_PX = 4  # atlas pixels per pixel of a serif cell
SERIF = os.path.join(os.path.dirname(os.path.abspath(__file__)), "menu_editor", "preview_font.json")


def serif_cells():
    """{code point: 11 rows of 8 booleans}, the uk cell first."""
    with open(SERIF, encoding="utf-8") as f:
        packs = json.load(f)
    out = {}
    for lang in ("uk", "es"):
        cells = packs[lang]["cells"]
        # < and > have cells of their own (MENU_CELL_LT, MENU_CELL_GT)
        for cp, cell in [[ord("<"), 0x02], [ord(">"), 0x1B]] + packs[lang]["cmap"]:
            hex_ = cells.get("%02X" % cell)
            if hex_ and 0x20 < cp < 0x2200 and cp not in out:
                b = bytes.fromhex(hex_)
                out[cp] = [[bool(b[r * 4 + c // 2] >> (c % 2 * 4) & 15) for c in range(8)]
                           for r in range(11)]
    assert all(ord(c) in out for c in "AZaz09.,<>ЄяґÑó"), "preview_font.json: letters missing"
    return out


def write(path, text):
    os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
    with open(path, "w", newline="\n") as f:
        f.write(text)


def main(art, out):
    names = ["gothic_font/atlas.png", "gothic_font/metrics.json",
             "hd/frame_big.png", "hd/arrow_up.png", "hd/arrow_down.png"]
    missing = [n for n in names if not os.path.isfile(os.path.join(art, n))]
    if missing:
        print(f"title menu: no art in {art} ({missing[0]}): START works as before")
        write(out, "#define TITLE_MENU_ART 0\n")
        return
    from PIL import Image

    def load(n):
        return Image.open(os.path.join(art, n)).convert("RGBA")

    with open(os.path.join(art, names[1]), encoding="utf-8") as f:
        metrics = json.load(f)
    font = load(names[0])
    s = FONT_SCALE
    glyphs = [g for g in metrics["glyphs"] if g["rect"][2] and g["rect"][3]]
    up = lambda n: (int(n) + T - 1) // T * T
    # one cell height and one baseline for all glyphs: a line of text is then
    # quads with the same top and bottom, whatever the rounding of the screen
    base = up(max(g["baseline"] for g in glyphs) * s)
    cell_h = base + up(max(g["rect"][3] - g["baseline"] for g in glyphs) * s) + T
    atlas = Image.new("RGBA", (SIZE, SIZE))
    x, y, row_h = 0, 0, 0

    def place(w, h):
        nonlocal x, y, row_h
        if x + w > USE:
            x, y, row_h = 0, y + row_h, 0
        if y + h > USE:
            sys.exit("title menu: the atlas is full, lower FONT_SCALE")
        at = (x, y)
        x, row_h = x + w, max(row_h, h)
        return at

    table = []
    for g in glyphs:
        gx, gy, gw, gh = g["rect"]
        w, h = max(1, round(gw * s)), max(1, round(gh * s))
        cw = up(w) + T  # a free texel: no bleed from the next glyph
        px, py = place(cw, cell_h)
        atlas.paste(font.crop((gx, gy, gx + gw, gy + gh)).resize((w, h), Image.LANCZOS),
                    (px, py + base - round(g["baseline"] * s)))
        table.append((ord(g["char"]), px // T, py // T, up(w) // T,
                      round(g["advance"] * s)))
    table.sort()
    serif = []
    sw, sh = up(9 * SERIF_PX), up(12 * SERIF_PX)  # 8x11 and the shadow
    for cp, cell in sorted(serif_cells().items()):
        px, py = place(sw + T, sh + T)
        im = Image.new("RGBA", (9, 12))
        for dx, dy, rgba in ((1, 1, (16, 8, 32, 255)), (0, 0, (240, 240, 240, 255))):
            for r, row in enumerate(cell):
                for c, ink in enumerate(row):
                    if ink:
                        im.putpixel((c + dx, r + dy), rgba)
        atlas.paste(im.resize((9 * SERIF_PX, 12 * SERIF_PX), Image.NEAREST), (px, py))
        serif.append((cp, px // T, py // T))
    pieces = {}
    for key, n in (("FRAME", names[2]), ("UP", names[3]), ("DOWN", names[4])):
        im = load(n)
        px, py = place(up(im.width) + T, up(im.height) + T)
        atlas.paste(im, (px, py))
        pieces[key] = (px // T, py // T, im.width, im.height)

    rows = (y + row_h + 16 * T - 1) // (16 * T) * 16  # texel rows in use
    atlas = atlas.crop((0, 0, SIZE, rows * T))
    png = io.BytesIO()
    atlas.save(png, "PNG", optimize=True)
    data = png.getvalue()
    c = ["// generated by tools/title_menu_gfx.py: do not commit (game-derived art)",
         "#define TITLE_MENU_ART 1",
         f"#define TM_TEXEL {T}",
         f"#define TM_ROWS {rows}",
         f"#define TM_CAP {round(metrics['cap_height'] * s)}",
         f"#define TM_BASE {base}",
         f"#define TM_CELL_H {cell_h}",
         # a serif glyph: its box in texels and in pixels of the cell
         f"#define TM_SERIF_TW {sw // T}",
         f"#define TM_SERIF_TH {sh // T}",
         f"#define TM_SERIF_W {sw // SERIF_PX}",
         f"#define TM_SERIF_H {sh // SERIF_PX}"]
    for k, (u, v, w, h) in pieces.items():
        c += [f"#define TM_{k}_U {u}", f"#define TM_{k}_V {v}",
              f"#define TM_{k}_W {w}", f"#define TM_{k}_H {h}"]
    c.append("static const struct TmGlyph { unsigned short cp; unsigned char u, v, w;"
             " unsigned short adv; } g_TmGlyphs[] = {")
    c += [f"    {{0x{cp:04X}, {u}, {v}, {w}, {adv}}}," for cp, u, v, w, adv in table]
    c.append("};")
    c.append("static const struct TmSerif { unsigned short cp; unsigned char u, v; }"
             " g_TmSerif[] = {")
    c += [f"    {{0x{cp:04X}, {u}, {v}}}," for cp, u, v in serif]
    c.append("};")
    c.append("static const unsigned char g_TmPng[] = {")
    c += ["    " + ",".join(str(b) for b in data[i:i + 32]) + "," for i in range(0, len(data), 32)]
    c.append("};")
    write(out, "\n".join(c) + "\n")
    print(f"title menu: {len(table)} gothic and {len(serif)} serif glyphs, atlas {len(data) // 1024} KB")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
