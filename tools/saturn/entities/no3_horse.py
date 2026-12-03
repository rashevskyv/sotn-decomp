#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# Saturn port mod: Saturn Maria's horse ride (NO3 approach room) graphics.
#
# STAGE_0X.PRG (Saturn NO3, loaded at 0x060DC000) entity 0x060DC300 is the
# horse ride of Richter and Maria: a sprite object on sprite bank 0x060F3DD4
# with frame table 0x060F3CCC. Maria's frames are 9-24: 9-13 the gallop on
# the white horse, 14-22 the leap off it, 23-24 her run. Their parts use
# palettes 2 (horse), 3 (Maria) and 4 (cape): 31 colours, more than one PSX
# CLUT holds. This writes each frame as up to 3 layers, one per run of parts
# with the same palette, in the Saturn draw order, at full Saturn width
# (Saturn Maria is not narrowed). src/pc/saturn_horse.c reads the file.
# At the leap the ride spawns entity 17 (0x060DEFBC) with params 22: its
# record 0x060F69AC shows frames 6-7 (the riderless horse rearing up) of
# the same bank with palette 0 + 2, the white horse. Those two frames
# follow frames 9-24 in the table.
#
# HORSE.BIN, little endian:
#   "HRS2"
#   u16 clut[3][16]          palettes 2, 3, 4 as PSX colours, index 0 = 0
#   frame[18] { layer[3] { u8 clut, u8 used, s16 x, s16 y, u16 w, u16 h,
#                          u16 pad, u32 offset } }   frames 9-24, 6, 7
#   4bpp pixels (low nibble = left pixel), w a multiple of 4
# x/y: the layer's top-left corner from the object position.
import struct
import sys

from saturn_sprites import SaturnStage

BANK = 0x060F3DD4
FRAMES = 0x060F3CCC
# frame -> palette added to its parts' (entity 17 params 22 adds 2)
FRAME_LIST = [(f, 0) for f in range(9, 25)] + [(6, 2), (7, 2)]
PALETTES = (2, 3, 4)
# the VRAM region of each palette's layer (src/pc/saturn_horse.c): w, h
LIMITS = {2: (124, 126), 3: (120, 126), 4: (120, 126)}


def layers(stage, frame, pal_add=0):
    """Runs of parts with the same palette: [(palette, [(attr, x, y, img)])]."""
    runs = []
    for part in stage.frame(FRAMES, frame):
        pal = (part[0] >> 8) + pal_add
        if runs and runs[-1][0] == pal:
            runs[-1][1].append(part)
        else:
            runs.append((pal, [part]))
    return runs


def composite(stage, parts):
    """(x, y, w, h, rows) of the parts drawn in order; later parts on top."""
    boxes = []
    for attr, x, y, img in parts:
        w, h, rows = stage.image(BANK, img)
        boxes.append((x - w // 2, y - h // 2, w, h, rows, attr))
    x0 = min(b[0] for b in boxes)
    y0 = min(b[1] for b in boxes)
    w = (max(b[0] + b[2] for b in boxes) - x0 + 3) & ~3
    h = max(b[1] + b[3] for b in boxes) - y0
    out = [[0] * w for _ in range(h)]
    for bx, by, bw, bh, rows, attr in boxes:
        for yy in range(bh):
            for xx in range(bw):
                v = rows[yy][xx]
                if v:
                    sx = bw - 1 - xx if attr & 0x10 else xx
                    sy = bh - 1 - yy if attr & 0x20 else yy
                    out[by - y0 + sy][bx - x0 + sx] = v
    return x0, y0, w, h, out


def main():
    if len(sys.argv) != 5:
        sys.exit("usage: no3_horse.py STAGE_0X.PRG STAGE_0X.CHR 0.BIN HORSE.BIN")
    stage = SaturnStage(*sys.argv[1:4])
    pals = stage.palettes(BANK)
    head = b"HRS2"
    for p in PALETTES:
        head += struct.pack("<16H", *[0 if j == 0 or not c else
                                      (c & 0x7FFF) or 0x8000
                                      for j, c in enumerate(pals[p])])
    table_size = len(FRAME_LIST) * 3 * 16
    table, data = b"", b""
    for f, pal_add in FRAME_LIST:
        runs = layers(stage, f, pal_add)
        assert len(runs) <= 3, f"frame {f}: {len(runs)} layers"
        assert len({p for p, _ in runs}) == len(runs), f"frame {f}: palette twice"
        for pal, parts in runs:
            x, y, w, h, rows = composite(stage, parts)
            assert w <= LIMITS[pal][0] and h <= LIMITS[pal][1], (f, pal, w, h)
            table += struct.pack("<BBhhHHHI", PALETTES.index(pal), 1, x, y, w,
                                 h, 0, len(head) + table_size + len(data))
            for r in rows:
                data += bytes(r[i] | r[i + 1] << 4 for i in range(0, w, 2))
        table += b"\0" * 16 * (3 - len(runs))
    with open(sys.argv[4], "wb") as f:
        f.write(head + table + data)


if __name__ == "__main__":
    main()
