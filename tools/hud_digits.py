#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""HD digits of the Alucard HUD (src/dra/5F60C.c Hud_Layout): one PNG file for
data/textures/common. They are the stock pixel-art digits of your own
F_GAME.BIN, made bigger with no smoothing: the HUD draws the digits at 5/4 of
a game pixel, and at the 1x canvas such pixels come out uneven; over HD every
stock pixel keeps one even size. The first row is the HP and MP digits, the
second row the hearts digits: Hud_PatchVram makes them from the damage numbers
in VRAM, and big_row does the same here, for the hash is of the patched rows.
The file name is the psyz HD key (hdtex.h): VRAM rect, FNV-1a of the rows,
FNV-1a of the palette.

usage: hud_digits.py <F_GAME.BIN> <out dir> [--scale N]
"""
import os
import struct
import sys

from PIL import Image

# One rect (VRAM halfwords) holds both digit rows: the small 8x8 row at v 0x18
# and the hearts 8x8 row at v 0x20. In play only allowed rects get HD
# (src/pc/main.c Psyz_HdTexAllow), so both rows share one rect.
RECT = (968, 280, 20, 16)
DAMAGE = (648, 320, 20, 9)  # the damage numbers: 1..9, 0 in 8x9 cells
REMAP = {2: 1, 4: 6, 5: 15}  # as Hud_PatchVram (src/dra/5F60C.c)
CLUT = 0x196


def fnv(data, h=0x811C9DC5):
    for b in data:
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def vram_rows(gfx, x, y, w, h):
    """the rect texels: F_GAME.BIN holds VRAM x 512..1023, y 256..511 in
    blocks of 32 halfwords by 256 rows"""
    out = bytearray()
    for r in range(y - 256, y - 256 + h):
        for hw in range(x - 512, x - 512 + w):
            out += gfx[((hw // 32 * 256 + r) * 32 + hw % 32) * 2:][:2]
    return [b >> s & 15 for b in out for s in (0, 4)]


def big_row(gfx):
    """the hearts digits 0..9, as Hud_PatchVram makes them: the stock 0 is a
    row shorter, so one row of it draws twice"""
    src = vram_rows(gfx, *DAMAGE)
    out = []
    for v in range(8):
        for u in range(80):
            row = v + 2 if u < 8 and v < 3 else v + 1
            out.append(REMAP.get(src[row * 80 + (u + 72) % 80], 0))
    return out


def rgba(c):
    if c == 0:
        return (0, 0, 0, 0)
    return tuple(((c >> s & 31) << 3) | ((c >> s & 31) >> 2)
                 for s in (0, 5, 10)) + (255,)


def main():
    args = sys.argv[1:]
    scale = 8
    if "--scale" in args:
        i = args.index("--scale")
        scale = int(args[i + 1])
        del args[i:i + 2]
    if len(args) != 2:
        sys.exit(__doc__)
    data = open(args[0], "rb").read()
    gfx, pals = data[:0x40000], data[0x40000:]
    x, y, w, h = RECT
    texels = vram_rows(gfx, x, y, w, 8) + big_row(gfx)
    rows = bytes(a | b << 4 for a, b in zip(texels[::2], texels[1::2]))
    words = pals[(CLUT - 0x100) * 32:][:32]
    pal = [rgba(c) for c in struct.unpack("<16H", words)]
    img = Image.new("RGBA", (w * 4, h))
    img.putdata([pal[t] for t in texels])
    img = img.resize((w * 4 * scale, h * scale), Image.NEAREST)
    os.makedirs(args[1], exist_ok=True)
    path = os.path.join(args[1], "hud_digits__%d_%d_%dx%d_4_%08x_c%08x.png"
                        % (RECT + (fnv(rows), fnv(words))))
    img.save(path)
    print(path)


if __name__ == "__main__":
    main()
