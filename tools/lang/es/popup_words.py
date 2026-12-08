#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The Spanish status popup words (EntityGuardText, src/dra/7879C.c): GUARD, POISON, CURSE, STONE,
the potion texts and the protection texts.

tools/lang/uk/popup_words.py has the drawing and the record code; this file gives it the Spanish
words, the letters the stock sheet lacks, and the places. The pack (SOTN_LANG=es sotn_lang.py
pack) calls records() for art.bin and pack_bytes() for popup.bin, the 21-entry rect table that
src/pc/lang.c hands to the game in place of D_800ACFEC under Spanish: no C table to rewrite.

usage: popup_words.py preview <folder>   es_popups_4x.png: every popup as the game joins it
"""
import importlib.util
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("popup_uk", os.path.join(HERE, "..", "uk", "popup_words.py"))
uk = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(uk)

# param, word. 5 and 7 are the arrows; 6 comes first in the mode 3 popups ("ANTI" + the element).
# 20 is a copy of 17.
TEXTS = {
    0: "BLOQ.", 1: "VENENO", 2: "MALDICIÓN", 3: "PIEDRA", 4: "FALLO!!", 5: "↑", 6: "ANTI", 7: "↓",
    8: "DEFENSA", 9: "ATAQUE", 10: "SUERTE", 11: "INTELECTO", 12: "FUERZA", 13: "FUEGO", 14: "HIELO",
    15: "RAYO", 16: "MALDICIÓN", 17: "SAGRADO", 18: "PIEDRA", 19: "SOMBRA",
}

# Letters the stock sheet lacks, 5 rows each (# = ink), in the rules of the uk script.
DRAWN = {
    "B": ["##.", "#.#", "##.", "#.#", "##."],
    # the stock N is 3 wide and reads as an M in Spanish words: this one replaces it
    "N": ["#..#", "##.#", "#.##", "#..#", "#..#"],
    "Q": [".#.", "#.#", "#.#", "##.", ".##"],
    "V": ["#.#", "#.#", "#.#", "#.#", ".#."],
    "Z": ["###", "..#", ".#.", "#..", "###"],
    ".": [".", ".", ".", ".", "#"],
    "↑": uk.DRAWN["↑"],
    "↓": uk.DRAWN["↓"],
}


def glyphs(pg, en):
    """The Latin letters of the stock sheet, the drawn ones, and Ó: O with a dot in row 0."""
    out = uk.english_glyphs(pg, en)
    out.update({ch: [[uk.ROW_INK[y] if c == "#" else 0 for c in row] for y, row in enumerate(rows)]
                for ch, rows in DRAWN.items()})
    out["Ó"] = [[0, 0, 4], [0, 0, 0]] + out["O"]
    return out


def render(text, gl, width=None):
    """uk.render for glyphs of 5 rows (rows 2..6) or 7 rows (rows 0..6, an accented capital)."""
    w, pl = uk.place(text, gl, width)
    ink = [[0] * w for _ in range(8)]
    for x, g in pl:
        for y, row in enumerate(g):
            for k, c in enumerate(row):
                ink[7 - len(g) + y][x + k] = c
    out = [[0] * w for _ in range(8)]
    for y in range(8):
        for x in range(w):
            if ink[y][x]:
                out[y][x] = ink[y][x]
            elif any(ink[yy][xx] for yy in range(max(0, y - 1), min(8, y + 2))
                     for xx in range(max(0, x - 1), min(w, x + 2))):
                out[y][x] = 2
    return out


def assign(en, gl):
    """[(param, word, band)]: the widest words first into the row of the sheet with the least room that
    still takes them. Word 0 stays first in row 0x4A (EntityDamageDisplay draws the stock GUARD rect)."""
    room = {t: hi - lo for t, (lo, hi) in uk.groups(en).items()}
    room[uk.STRIP] = uk.STRIP_U1 - uk.STRIP_U0
    width = {p: max(len(render(t, gl)[0]), uk.STOCK_RECT.get(p, 0)) for p, t in TEXTS.items()}
    place = {0: en[0][1]}
    room[en[0][1]] -= width[0]
    for p in sorted(TEXTS, key=lambda p: (-width[p], p)):
        if p:
            fits = [b for b in room if room[b] >= width[p]]
            assert fits, f"popup word {TEXTS[p]} fits no row"
            place[p] = min(fits, key=lambda b: (room[b], str(b)))
            room[place[p]] -= width[p]
    return [(p, TEXTS[p], place[p]) for p in sorted(TEXTS)]


def build():
    """uk.build with the Spanish words: (records, new page, stock page, rects, English table, glyphs)."""
    d1, d2 = uk.disc("F_GAME.BIN"), uk.disc("F_GAME2.BIN")
    if not d1 or not d2:
        return None
    pg, en = uk.page(d1), uk.en_table()
    gl = glyphs(pg, en)
    uk.glyphs, uk.render = glyphs, render
    uk.WORDS = assign(en, gl)
    uk.FIXED = []  # CRITICAL!! stays English: no Spanish word fits its rect
    return uk.build(d1, d2)


def records():
    """the art.bin records for sotn_lang.py pack, or [] without the disc"""
    got = build()
    if not got:
        print("popup words: F_GAME.BIN / F_GAME2.BIN not found, the popups stay English")
        return []
    return got[0]


def pack_bytes():
    """popup.bin: "SOTNPOP1", u32 21, then 21 x u16 left, top, right, bottom, clut, mode (LE)."""
    got = build()
    if not got:
        return b"SOTNPOP1" + struct.pack("<I", 0)
    _recs, _new, _pg, rect, en, _gl = got
    tab = uk.uk_table(en, rect)
    assert len(tab) == 21
    return b"SOTNPOP1" + struct.pack("<I", len(tab)) + b"".join(struct.pack("<6H", *e) for e in tab)


def preview(out):
    from PIL import Image
    got = build()
    if not got:
        sys.exit("no disc")
    _recs, new, _pg, rect, en, _gl = got
    tab = uk.uk_table(en, rect)
    d1 = uk.disc("F_GAME.BIN")
    pal = {n: uk.clut(d1, n) for n in {e[4] for e in en}}
    ims = [uk.join(uk.cut1(new, pal), tab, i) for i in range(21) if i not in (5, 6, 7, 20)]
    S, pad = 4, 6
    sheet = Image.new("RGBA", (max(i.width for i in ims) * S + 2 * pad, (8 * S + pad) * len(ims) + pad),
                      (36, 36, 44, 255))
    for n, im in enumerate(ims):
        sheet.alpha_composite(im.resize((im.width * S, im.height * S), Image.NEAREST),
                              (pad, pad + n * (8 * S + pad)))
    os.makedirs(out, exist_ok=True)
    sheet.save(os.path.join(out, "es_popups_4x.png"))
    for p, t, b in uk.WORDS:
        print(f"  {p:2d} {t:10} row {b if b == uk.STRIP else hex(b)} u {rect[p][0]:#04x}..{rect[p][2]:#04x}")


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "preview":
        preview(sys.argv[2])
    else:
        sys.exit(__doc__)
