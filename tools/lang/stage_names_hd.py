#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Draws the HD stage-name banners and the ST0 title card, uk and en.

usage: stage_names_hd.py <MTCORSVA.TTF> <out dir>
  writes <out>/uk/*.png and <out>/en/*.png (copy them to data/textures/uk|en)
       stage_names_hd.py <MTCORSVA.TTF> --saturn <out dir>
  the Saturn stages (SATURN): their PNGs and src/st/<stage>/banner_page.h
       stage_names_hd.py <MTCORSVA.TTF> --relics <out dir>
  the name and description atlases (and Garden notice) for en and uk
       stage_names_hd.py <MTCORSVA.TTF> --check
  the uk labels and the banner_page.h files against a new render

All the pictures live on VRAM 64,256 (4 bpp, 128x128 texels). A banner is a
240x40 strip cut in two: strip texels 0..119 on rows 0..39 at u 0, texels
120..239 on rows 64..103 at u 8 (src/st/e_stage_name_us.h). The ST0 card
has two lines on rows 1..30 (src/st/st0/title_card.c).
This script draws the same layout at 8x (1024x1024, transparent), in the
chancery italic of the stock art (Monotype Corsiva: not in git, neither
are the pictures).

uk: the recipe of the 1x labels in tools/lang/uk/labels (26 pt, baseline
row 27, a 0.3 texel stroke, the widest tracking that fits 224 texels; the
card 14 pt + 17 pt), so the HD ink sits on the 1x ink.
en: size, tracking and place fitted to the stock en art (EN_FIT).

The stock picture is a 16-level coverage ramp and each pass colours it with
its own CLUT: fill 0x19F (dark to white), outline 0x19D (inverted: light at
the glyph edge, dark inside), card 0x210 (gold). An HD pixel takes the CLUT
colour of the 1x-equivalent coverage (an 8x8 box of the 8x ink) and the
alpha of the 8x ink grown by the 1x footprint, so both passes keep the
stock look (the light edge of the outline pass, the dark ring of the card)
with smooth curves.
One file per CLUT. A page hash is the FNV-1a of the picture in VRAM (uk:
art.bin applied); a new label gives a new hash, read it from the
"[hd] 64 256 32x128 4: hash ... no file" log line.
"""
import os
import struct
import sys
import unicodedata

import numpy as np
from PIL import Image, ImageDraw, ImageFont

Z = 8  # HD pixels per texel
PAGE = 128
STRIP_W, STRIP_ROWS, STRIP_CUT, STRIP_U, STRIP_V = 240, 40, 120, 8, 64
KEY = "__64_256_32x128_4_"

# CLUT hash -> the 15 RGB colours of indices 1..15 (index 0 is transparent)
FILL, OUTLINE, CARD = "3c70fb2d", "44264fd7", "7e2742b6"
CLUTS = {
    FILL: [(v, v, v) for v in (16, 32, 49, 65, 82, 98, 115, 131, 148, 164,
                               180, 197, 213, 230, 246)],
    OUTLINE: [(v, v, v) for v in (222, 189, 164, 139, 115, 98, 82, 65, 57,
                                  49, 41, 32, 24, 16, 8)],
    CARD: [(0, 0, 0), (24, 24, 8), (49, 49, 24), (82, 74, 49), (74, 74, 24),
           (98, 98, 32), (106, 106, 65), (131, 123, 41), (156, 139, 41),
           (148, 139, 82), (164, 156, 106), (197, 189, 65), (222, 205, 123),
           (197, 189, 123), (222, 222, 148)],
}

# stage -> (en page hash, en name, uk page hash, uk name)
ZONES = {
    "are": ("7b4ca22e", "Colosseum", "817c84d1", "Колізей"),
    "cat": ("3a4cc0ec", "Catacombs", "d2a1eb99", "Катакомби"),
    "chi": ("e4062d4f", "Abandoned Mine", "1b6c7766", "Покинута копальня"),
    "dai": ("bebf4767", "Royal Chapel", "42e54620", "Королівська каплиця"),
    "dre": ("7ee874b4", "Nightmare", "aec7b4a3", "Жахіття"),
    "lib": ("eb4b08e2", "Long Library", "ee4ba2af", "Довга бібліотека"),
    "no0": ("5e3fbf3b", "Marble Gallery", "29211397", "Мармурова галерея"),
    "no1": ("16c9f4b8", "Outer Wall", "968e7de7", "Зовнішній мур"),
    "no2": ("5ade5379", "Olrox's Quarters", "34131c43", "Покої Олрокса"),
    "no4": ("c989bb3f", "Underground Caverns", "df558e0c", "Підземні печери"),
    "nz0": ("13bdab64", "Alchemy Laboratory", "98998db8",
            "Алхімічна лабораторія"),
    "nz1": ("bae6cddf", "Clock Tower", "169488ef", "Годинникова вежа"),
    "top": ("a26aef59", "Castle Keep", "8fedea36", "Головна вежа"),
}
# The Saturn stages have no stock banner art: their banner (stage15|16
# e_mod_banner.c, the PS1 entity) uploads a 1x page this script draws too,
# src/st/<stage>/banner_page.h, en and uk. en: size, tracking and baseline
# (HD px) of the stock fits of the same size, the ink centred on texel 120.
SATURN = {
    "stage15": ("Underground Garden", (29.0, 0.0, 204), "Підземний сад"),
    "stage16": ("Cursed Prison", (29.5, 1.5, 206), "Проклята в'язниця"),
}
CARD_EN = ("9372167d", (("Final Stage :", "st0a"), ('"Bloodlines"', "st0b")))
CARD_UK = ("fa122c59", (("Останній етап :", 14), ('"Кровні узи"', 17)))

# en: point size, tracking (texels), ink top-left in the strip (HD px),
# fitted to the stock art by correlation of the 1x box. No stroke: the
# stock strokes are thin, a fitted 1..2 px stroke made the HD text bold
EN_FIT = {
    "are": (28.5, 1.5, 496, 44),
    "cat": (29.5, 1.5, 476, 44),
    "chi": (28.5, 1.5, 168, 44),
    "dai": (30.5, 1.5, 316, 44),
    "dre": (31.0, 1.0, 456, 36),
    "lib": (29.5, 1.5, 360, 44),
    "no0": (29.5, 1.5, 248, 44),
    "no1": (29.0, 1.5, 424, 44),
    "no2": (28.5, 2.0, 192, 44),
    "no4": (29.0, 0.0, 68, 44),
    "nz0": (29.5, 0.0, 96, 44),
    "nz1": (29.0, 1.5, 384, 36),
    "top": (29.5, 1.5, 416, 44),
    "st0a": (14.5, 1.0, 236, 12),
    "st0b": (21.0, 0.5, 148, 116),
}


def draw(font_path, text, size, track, stroke, base=40 * Z):
    """One line at 8x on a wide canvas: (canvas, ink bbox)."""
    font = ImageFont.truetype(font_path, round(size * Z))
    big = Image.new("L", (320 * Z, 60 * Z))
    d, x = ImageDraw.Draw(big), 10.0 * Z
    if track is None:  # the whole line in one call (kerning), as banner()
        d.text((x, base), text, font=font, fill=255, anchor="ls",
               stroke_width=stroke, stroke_fill=255)
        return big, big.getbbox()
    for ch in text:
        d.text((x, base), ch, font=font, fill=255, anchor="ls",
               stroke_width=stroke, stroke_fill=255)
        x += font.getlength(ch) + track * Z
    return big, big.getbbox()


def uk_zone(font_path, text):
    """tools/lang/uk recipe (Picoripi ps1_vram._line) without the 1x box."""
    for track, shrink in ((2, 0), (1.5, 0), (1, 0), (0.5, 0), (0, 0), (0, 1),
                          (0, 2)):
        big, (left, _, right, _) = draw(font_path, text, 26 - shrink, track,
                                        Z * 3 // 10, 27 * Z)
        lw = -(-(right - left) // Z)
        if lw <= 224:
            strip = Image.new("L", (STRIP_W * Z, STRIP_ROWS * Z))
            strip.paste(big.crop((left, 0, right, STRIP_ROWS * Z)),
                        (((STRIP_W - lw) // 2) * Z, 0))
            return strip
    raise ValueError(f"{text!r} does not fit")


def en_zone(font_path, text, fit):
    size, track, x, y = fit
    big, box = draw(font_path, text, size, track, 0)
    strip = Image.new("L", (STRIP_W * Z, STRIP_ROWS * Z))
    strip.paste(big.crop(box), (x, y))
    return strip


def en_saturn(font_path, text, fit):
    size, track, base = fit
    big, (left, top, right, bottom) = draw(font_path, text, size, track, 0)
    strip = Image.new("L", (STRIP_W * Z, STRIP_ROWS * Z))
    strip.paste(big.crop((left, top, right, bottom)),
                (STRIP_CUT * Z - (right - left) // 2, base - (40 * Z - top)))
    return strip


def strip_page(strip):
    page = Image.new("L", (PAGE * Z, PAGE * Z))
    page.paste(strip.crop((0, 0, STRIP_CUT * Z, STRIP_ROWS * Z)), (0, 0))
    page.paste(strip.crop((STRIP_CUT * Z, 0, STRIP_W * Z, STRIP_ROWS * Z)),
               (STRIP_U * Z, STRIP_V * Z))
    return page


def uk_card(font_path):
    """Picoripi ps1_vram.banner without the 1x box: 96x30 at page 16,1."""
    page = Image.new("L", (PAGE * Z, PAGE * Z))
    for k, (text, size) in enumerate(CARD_UK[1]):
        big, box = draw(font_path, text, size, None, Z * 3 // 10)
        ink = big.crop(box)
        lw, lh = -(-ink.width // Z), -(-ink.height // Z)
        page.paste(ink, ((16 + (96 - lw) // 2) * Z,
                         (1 + (30 - lh if k else 1)) * Z))
    return page


def en_card(font_path):
    page = Image.new("L", (PAGE * Z, PAGE * Z))
    for text, key in CARD_EN[1]:
        size, track, x, y = EN_FIT[key]
        big, box = draw(font_path, text, size, track, 0)
        page.paste(big.crop(box), (x, y))
    return page


def box8(a):
    """Mean over the 8x8 box around each pixel (1x-equivalent coverage)."""
    p = np.pad(a, ((Z // 2, Z // 2), (Z // 2, Z // 2)))
    c = np.pad(p.cumsum(0).cumsum(1), ((1, 0), (1, 0)))
    h, w = a.shape
    return (c[Z:Z + h, Z:Z + w] - c[:h, Z:Z + w] - c[Z:Z + h, :w]
            + c[:h, :w]) / (Z * Z)


def colour(page, clut, *, split=False):
    """The 8x ink as RGBA through one CLUT."""
    if split:
        # Keep the neighbouring ink in each gutter for the CLUT filter and
        # GPU mipmaps. The PS1 VRAM page and its hash still use strip_page().
        page = page.copy()
        seam = STRIP_CUT * Z
        gutter = STRIP_U * Z
        y0, y1 = STRIP_V * Z, (STRIP_V + STRIP_ROWS) * Z
        page.paste(page.crop((gutter, y0, 2 * gutter, y1)), (seam, 0))
        page.paste(
            page.crop((seam - gutter, 0, seam, STRIP_ROWS * Z)), (0, y0))
    a = np.asarray(page, np.float64) / 255
    index = box8(a) * 15  # the 1x index, sampled at every HD pixel
    # alpha: the 8x ink, grown by the 1x footprint (index 1 and up), so the
    # low indices keep their colour: the light edge of the outline pass, the
    # dark ring of the fill and of the card
    a = np.maximum(a, np.clip((index - 0.25) * 2, 0, 1))
    level = np.clip(index, 1, 15) - 1  # 0..14 into CLUTS[clut]
    ramp = np.array(CLUTS[clut], np.float64)
    lo = np.floor(level).astype(int)
    hi = np.minimum(lo + 1, 14)
    t = (level - lo)[..., None]
    rgb = ramp[lo] * (1 - t) + ramp[hi] * t
    out = np.dstack([rgb, a * 255]).round().astype(np.uint8)
    out[a == 0] = 0
    return Image.fromarray(out, "RGBA")


def saturn_pages(font_path, st):
    """(en, uk) HD pages of a Saturn stage."""
    en, fit, uk = SATURN[st]
    return (strip_page(en_saturn(font_path, en, fit)),
            strip_page(uk_zone(font_path, uk)))


def page_1x(page):
    """The 4 bpp VRAM words of an HD page (128x128 texels: 32x128 words),
    boxed to 1x and cut to the 16-level ramp as the uk labels."""
    one = np.asarray(page.resize((PAGE, PAGE), Image.BOX), np.int64)
    one = (one * 15 + 127) // 255
    return (one[:, 0::4] | one[:, 1::4] << 4 | one[:, 2::4] << 8
            | one[:, 3::4] << 12).astype("<u2")


def page_hash(words):
    """hdtex.h Hd_Fnv of the whole 32x128 rect."""
    h = 0x811C9DC5
    for b in words.tobytes():
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return "%08x" % h


# the rows of the page the strip uses (banner_page.h keeps only these)
ROWS = list(range(STRIP_ROWS)) + list(range(STRIP_V, STRIP_V + STRIP_ROWS))


def header_text(st, en_words, uk_words):
    out = ["// SPDX-License-Identifier: AGPL-3.0-or-later",
           "// generated by tools/lang/stage_names_hd.py --saturn: the 1x %s"
           % SATURN[st][0],
           "// banner, VRAM 64,256 page rows 0..39 and 64..103 (32 words each,",
           "// 4 bpp); the other rows are 0. Drawn from Monotype Corsiva.",
           "#define BANNER_PAGE_ROWS %d" % STRIP_ROWS]
    for name, words in (("En", en_words), ("Uk", uk_words)):
        out.append("static const u16 s_BannerPage%s[] = {" % name)
        flat = words[ROWS].reshape(-1)
        for i in range(0, len(flat), 12):
            out.append("    " + " ".join("0x%04X," % v for v in flat[i:i + 12]))
        out.append("};")
    return "\n".join(out) + "\n"


def saturn(font_path, out, check=False):
    """HD PNGs to <out>/en|uk and the 1x pages to src/st/<stage>/banner_page.h;
    check: the headers must equal a new render."""
    src = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..",
                       "src", "st")
    for st in SATURN:
        en_page, uk_page = saturn_pages(font_path, st)
        en_words, uk_words = page_1x(en_page), page_1x(uk_page)
        for w in (en_words, uk_words):
            assert not w[[r for r in range(PAGE) if r not in ROWS]].any()
        text = header_text(st, en_words, uk_words)
        path = os.path.join(src, st, "banner_page.h")
        if check:
            same = open(path, encoding="utf-8").read() == text
            print("check", path, "same as a new render:", same)
            continue
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        for lang, page, words in (("en", en_page, en_words),
                                  ("uk", uk_page, uk_words)):
            os.makedirs(os.path.join(out, lang), exist_ok=True)
            for clut in (FILL, OUTLINE):
                name = (f"stagename_{st}{KEY}{page_hash(words)}_c{clut}.png")
                colour(page, clut, split=True).save(
                    os.path.join(out, lang, name), optimize=True)
                print(lang, name)


def check_uk(font_path):
    """The uk HD ink, boxed to 1x, must give the 1x labels (same recipe)."""
    labels = os.path.join(os.path.dirname(os.path.abspath(__file__)), "uk",
                          "labels")
    pages = [(f"zone_{st.upper()}", strip_page(uk_zone(font_path, z[3])))
             for st, z in ZONES.items()] + [("bloodlines", uk_card(font_path))]
    for name, page in pages:
        one = page.resize((PAGE, PAGE), Image.BOX).point(
            lambda v: (v * 15 + 127) // 255)
        lab = Image.open(os.path.join(labels, name + ".png"))
        if lab.size != (PAGE, PAGE):  # the card label is its 96x30 rect
            one = one.crop((16, 1, 16 + lab.width, 1 + lab.height))
        bad = sum(a != b for a, b in zip(one.tobytes(), lab.tobytes()))
        print("check", name, "texels off by any level:", bad)


def relic_ink(font_path, text, max_size, max_height):
    for size in range(max_size, 7, -1):
        big, box = draw(font_path, text, size, None, 0)
        ink = big.crop(box)
        if ink.width <= 176 * Z and ink.height <= max_height:
            return ink, size
    raise ValueError(f"relic banner text does not fit: {text!r}")


def relic_cap(font_path, texts, max_size, max_height):
    """One size for all lines of a kind: the largest whose ink fits the
    height in every line. Only a too wide line gets a smaller size."""
    for size in range(max_size, 7, -1):
        boxes = [draw(font_path, t, size, None, 0)[1] for t in texts]
        if all(b[3] - b[1] <= max_height for b in boxes):
            return size
    raise ValueError("relic banner lines do not fit")


def relics(font_path, out):
    from sotn_lang import UK, fnv, load_json, native_strings

    ua = load_json(os.path.join(UK, "ua.json"))
    port = load_json(os.path.join(UK, "ua_port.json"))
    names, descriptions = {}, {}
    for table, _, text, where in native_strings():
        if table == "RELIC_NAME" or table == "RELIC_DESC":
            i = int(where.split("#")[1].split(".")[0])
            (names if table == "RELIC_NAME" else descriptions)[i] = text.strip()
    assert set(names) == set(descriptions) == set(range(30))
    for lang in ("en", "uk"):
        folder = os.path.join(out, lang)
        os.makedirs(folder, exist_ok=True)
        jobs = [(0xFFFF, "Underground Garden open" if lang == "en" else port["513"], "")]
        for i, name in names.items():
            if lang == "en":
                desc = descriptions[i].replace("””", '"').replace("−", "-")
                jobs.append((i, "Obtained " + name, desc))
            else:
                jobs.append((i, f"Отримано «{ua[f'relics:{2 * i}']}»",
                             ua[f"relics:{2 * i + 1}"]))
        name_cap = relic_cap(font_path, [j[1] for j in jobs], 18, 15 * Z)
        desc_cap = relic_cap(font_path, [unicodedata.normalize("NFKC", j[2])
                                         for j in jobs if j[2]],
                             min(12, name_cap - 3), 11 * Z)
        for i, name, desc in jobs:
            name_ink, name_size = relic_ink(font_path, name, name_cap, 15 * Z)
            desc_size = 0
            bands = [Image.new("L", (248 * Z, 16 * Z)) for _ in range(2)]
            bands[0].paste(name_ink, ((bands[0].width - name_ink.width) // 2,
                                     (bands[0].height - name_ink.height) // 2))
            if desc:
                desc = unicodedata.normalize("NFKC", desc)
                desc_ink, desc_size = relic_ink(font_path, desc,
                                               min(desc_cap, name_size - 3), 11 * Z)
                bands[1].paste(desc_ink, ((bands[1].width - desc_ink.width) // 2,
                                         (16 * Z - desc_ink.height) // 2))
            # Four bands in four virtual VRAM rows (relic_title_hd.h).
            # No CLUT key: the fill and outline colours are already baked in.
            atlas = Image.new("RGBA", (248 * Z, 64 * Z))
            for band, y in zip(bands, (0, 32)):
                for j, clut in enumerate((FILL, OUTLINE)):
                    atlas.paste(colour(band, clut), (0, y * Z + j * band.height))
            key = fnv(struct.pack("<HH", 0xC174, i) + bytes(4))
            atlas.save(os.path.join(folder, f"relic_{i:04x}__62_304_1x4_4_{key:08x}.png"),
                       optimize=True)
            print(lang, f"{i:04x}", name_size, desc_size, name, "|", desc)


def main():
    font_path, out = sys.argv[1], sys.argv[2]
    if out == "--check":
        saturn(font_path, None, check=True)
        return check_uk(font_path)
    if out == "--saturn":
        return saturn(font_path, sys.argv[3])
    if out == "--relics":
        return relics(font_path, sys.argv[3])
    for lang in ("uk", "en"):
        os.makedirs(os.path.join(out, lang), exist_ok=True)
    jobs = []
    for st, (en_hash, en, uk_hash, uk) in ZONES.items():
        jobs.append(("uk", st, uk_hash, strip_page(uk_zone(font_path, uk)),
                     (FILL, OUTLINE)))
        jobs.append(("en", st, en_hash,
                     strip_page(en_zone(font_path, en, EN_FIT[st])),
                     (FILL, OUTLINE)))
    jobs.append(("uk", "st0", CARD_UK[0], uk_card(font_path), (CARD,)))
    jobs.append(("en", "st0", CARD_EN[0], en_card(font_path), (CARD,)))
    for lang, st, page_hash, page, cluts in jobs:
        for clut in cluts:
            name = f"stagename_{st}{KEY}{page_hash}_c{clut}.png"
            colour(page, clut, split=clut != CARD).save(
                os.path.join(out, lang, name), optimize=True)
            print(lang, name)


if __name__ == "__main__":
    main()
