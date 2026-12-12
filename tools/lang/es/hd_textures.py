#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Writes the Spanish HD pictures to <out> (tools/lang/textures/es), named by their HD key.

usage: hd_textures.py <out>

The sources are the project owner's pictures in tools/lang/es/art/ (AI-generated, supplied by the
owner, with their own alpha; see docs/ASSET_SOURCES.md). Spanish has no 1x art: the 1x pictures stay
the stock ones, so each key is the stock key (the same hash as the en/ file of the same picture).

  file_select_labels.webp   five stacked labels -> label_select/change/copy/delete/entry (128x32 texels,
                            drawn here at 12x). Each is cropped to its content and fitted to the slot.
  press_start_pulsa_start   "PULSA START" -> the three strips of PRESS START (544,432, 32x48 halfwords
                            4 bpp; one line of 288 x 16 texels drawn with texels 5/8 as wide as they
                            are high, so the line is stretched 1.6x here, as the uk one is).
  title_logo_sinfonia       the subtitle of the logo. The "Castlevania" plate is the en HD logo (in git);
                            its "Symphony of the Night" is cleared and "Sinfonia de la noche" put there.
  gameover_fin_del_juego    "FIN DEL JUEGO", four brightness levels on black -> the game-over letters.
"""
import os
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.join(HERE, "art")
EN = os.path.join(HERE, "..", "textures", "en")
LOGO_EN = "title_logo__768_0_256x136_8_1ffdf272.png"
THR = 8  # alpha under this is the lossy-webp noise around the art: not content

# (source row top, bottom in file_select_labels.webp, HD file name): the cuts are the rows of least ink
LABELS = [
    (0, 280, "label_select__800_144_32x32_4_bfc1b3e4_cc8e6f234.png"),      # Elegir partida
    (280, 556, "label_change__768_224_32x32_4_5d1e9085_cc8e6f234.png"),    # Cambiar nombre
    (556, 837, "label_copy__768_128_32x32_4_e621edbf_cc8e6f234.png"),      # Copiar partida
    (837, 1121, "label_delete__768_160_32x32_4_c869a5a4_cc8e6f234.png"),   # Borrar partida
    (1121, 1402, "label_entry__768_192_32x32_4_b6444d50_cc8e6f234.png"),   # Escribir nombre
]
LABEL_SIZE = (1536, 384)  # 128 x 32 texels at 12x, as the uk and en label files

PRESS_KEY = "press_start__544_432_32x48_4_6775c752.png"
PRESS_LINE = (2304, 128)  # 288 x 16 texels at 8x
PRESS_FILL = 2200         # width of the text in the line

GAMEOVER_ART = "gameover_fin_del_juego.webp"
GAMEOVER_KEY = "gameover_letters__512_0_64x128_4_c460abc2.png"

# the en HD logo is 2048x870 (512 x 136 texels, undistorted); its subtitle sits in this box,
# the TM beside it stays
SUB_CLEAR = (575, 596, 1822, 790)
SUB_FIT = (590, 612, 1815, 784)


def load(name):
    im = Image.open(os.path.join(ART, name)).convert("RGBA")
    return im


def content(im):
    box = im.getchannel("A").point(lambda a: 255 if a >= THR else 0).getbbox()
    return im.crop(box)


def fit(im, w, h):
    """im scaled to fit in w x h, keeping its aspect (a premultiplied resize, so no fringe)."""
    k = min(w / im.width, h / im.height)
    size = (max(1, round(im.width * k)), max(1, round(im.height * k)))
    return premul_resize(im, size)


def premul_resize(im, size):
    import numpy as np
    a = np.asarray(im).astype(np.float32)
    a[..., :3] *= a[..., 3:4] / 255
    small = np.asarray(Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).resize(size, Image.LANCZOS)).astype(np.float32)
    al = small[..., 3:4]
    small[..., :3] = np.where(al > 0, small[..., :3] * 255 / np.maximum(al, 1), 0)
    return Image.fromarray(np.clip(small + 0.5, 0, 255).astype(np.uint8))


def paste_center(w, h, im, dx=0, dy=0):
    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    out.alpha_composite(im, ((w - im.width) // 2 + dx, (h - im.height) // 2 + dy))
    return out


def labels(out):
    sheet = load("file_select_labels.webp")
    for y0, y1, name in LABELS:
        row = content(sheet.crop((0, y0, sheet.width, y1)))
        paste_center(*LABEL_SIZE, fit(row, *LABEL_SIZE)).save(os.path.join(out, name), optimize=True)
        print(name)


def press(out):
    art = content(load("press_start_pulsa_start.webp"))
    # texel space: 1.6x wider than the display shape
    w = PRESS_FILL
    h = round(art.height * w / (art.width * 1.6))
    line = paste_center(*PRESS_LINE, premul_resize(art, (w, h)))
    key = Image.new("RGBA", (1024, 384), (0, 0, 0, 0))
    key.alpha_composite(line.crop((0, 0, 1024, 128)), (0, 0))
    key.alpha_composite(line.crop((1024, 0, 2048, 128)), (0, 128))
    key.alpha_composite(line.crop((2048, 0, 2304, 128)), (0, 256))
    key.save(os.path.join(out, PRESS_KEY), optimize=True)
    print(PRESS_KEY)


def logo(out):
    base = Image.open(os.path.join(EN, LOGO_EN)).convert("RGBA")
    x0, y0, x1, y1 = SUB_CLEAR
    base.paste((0, 0, 0, 0), (x0, y0, x1, y1))
    sub = fit(content(load("title_logo_sinfonia.webp")), SUB_FIT[2] - SUB_FIT[0], SUB_FIT[3] - SUB_FIT[1])
    base.alpha_composite(sub, (SUB_FIT[0] + (SUB_FIT[2] - SUB_FIT[0] - sub.width) // 2,
                               SUB_FIT[1] + (SUB_FIT[3] - SUB_FIT[1] - sub.height) // 2))
    base.save(os.path.join(out, LOGO_EN), optimize=True)
    print(LOGO_EN)


def gameover(out):
    """The game draws one 256x32 strip per brightness level, 4 levels: each row of
    the art goes, at one scale, to the middle of its strip (4x). The art is on
    black: alpha = the brightest channel, the colour un-premultiplied."""
    import numpy as np
    a = np.asarray(Image.open(os.path.join(ART, GAMEOVER_ART)).convert("RGB")).astype(np.float32)
    al = a.max(axis=2, keepdims=True)
    al[al < THR] = 0
    rgb = np.where(al > 0, a * 255 / np.maximum(al, 1), 0)
    art = Image.fromarray(np.clip(np.dstack([rgb, al]) + 0.5, 0, 255).astype(np.uint8), "RGBA")
    rows = [content(art.crop((0, art.height * i // 4, art.width, art.height * (i + 1) // 4))) for i in range(4)]
    k = min(1008 / max(r.width for r in rows), 128 / max(r.height for r in rows))
    sheet = Image.new("RGBA", (1024, 512), (0, 0, 0, 0))
    for i, row in enumerate(rows):
        row = premul_resize(row, (round(row.width * k), round(row.height * k)))
        sheet.alpha_composite(row, ((1024 - row.width) // 2, i * 128 + (128 - row.height) // 2))
    sheet.save(os.path.join(out, GAMEOVER_KEY), optimize=True)
    print(GAMEOVER_KEY)


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    labels(out)
    press(out)
    logo(out)
    gameover(out)


if __name__ == "__main__":
    main()
