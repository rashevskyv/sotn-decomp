// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef MINIMAP_H
#define MINIMAP_H

#include <stdbool.h>

enum { MINIMAP_MAP_SIZE = 64, MINIMAP_SIZES = 4 };

// display pixels of a map texel (a cell is 4): 2/3 of two overlay units
// (owner: 1.5x smaller), rounded; ov_s is the overlay scale
static inline int Minimap_TexelPx(int ov_s) { return (4 * ov_s + 1) / 3; }

// sotn.ini minimap_size: columns, rows of cells (default 11x7, ini_keys.h)
static const unsigned char g_MinimapCells[MINIMAP_SIZES][2] = {
    {5, 3}, {4, 4}, {7, 5}, {11, 7}};

// the box (`size` units with its 1 unit frame) at the end of a display axis
// of units first..last, moved by `offset`, never off the display
static inline int Minimap_Place(int at, int offset, int size, int first,
                                int last) {
    at += offset;
    return at + size + 1 > last ? last - size - 1 : at < first + 1 ? first + 1 : at;
}

static inline int Minimap_FirstCell(int player, int count) {
    const int first = player - count / 2;
    const int last = MINIMAP_MAP_SIZE - count;
    return first < 0 ? 0 : first > last ? last : first;
}

// Cell (x, y) of a castle bank of g_CastleMap (64 rows of 16 bytes, four
// cells a byte): the low bit of its pair is a visit, the high bit the
// bought Castle Map.
static inline int Minimap_CellBits(const unsigned char* bank, int x, int y) {
    return bank[y * (MINIMAP_MAP_SIZE / 4) + x / 4] >> (2 * (3 - x % 4)) & 3;
}

// The colour (0..15) of texel (u, v) of the Select map picture (VRAM
// 0x340,0x100, 256x256 at 4 bpp) as the game paints it (func_800F1B08,
// 5087C.c). bp: the blueprint (CASTLE_MAP_PTR, 128 bytes a row), bank: the
// castle's half of g_CastleMap. A cell owns the 5x5 texels from 4x, 4y, so
// a wall texel is shared. Over any visited cell the texel is the
// blueprint's (2 as 1, blank as the wall line 14); else over a bought cell
// 3 (13 where the blueprint is blank); else blank. inverted: the picture
// cell x is the castle cell 63 - x (and y).
static inline int Minimap_Texel(const unsigned char* bp,
                                const unsigned char* bank, bool inverted,
                                int u, int v) {
    int bits = 0, c;
    if (u < 0 || v < 0 || u > 255 || v > 255) {
        return 0;
    }
    for (int y = v / 4 - (v % 4 == 0); y <= v / 4; y++) {
        for (int x = u / 4 - (u % 4 == 0); x <= u / 4; x++) {
            if (x >= 0 && y >= 0 && x < MINIMAP_MAP_SIZE &&
                y < MINIMAP_MAP_SIZE) {
                bits |= inverted ? Minimap_CellBits(bank, 63 - x, 63 - y)
                                 : Minimap_CellBits(bank, x, y);
            }
        }
    }
    c = bp[v * 128 + u / 2] >> (u & 1 ? 4 : 0) & 15;
    if (bits & 1) {
        return c == 2 ? 1 : c ? c : 14;
    }
    return bits ? (c ? 3 : 13) : 0;
}

// The white of the hero's cell, 128..256 (50%..100%): it breathes, a smooth
// step on a triangle of 104 frames (1.7 s at 60 fps), full at frame 0.
static inline int Minimap_Breath(unsigned timer) {
    const int d = (int)(timer % 104) - 52;
    const int s = (d < 0 ? -d : d) * 256 / 52;
    return 128 + (s * s * (768 - 2 * s) >> 17);
}

#endif
