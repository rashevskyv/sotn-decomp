// SPDX-License-Identifier: AGPL-3.0-or-later
#include "minimap.h"
#include <assert.h>
#include <string.h>

static unsigned char bp[256 * 128];

static void Put(int u, int v, int c) {
    bp[v * 128 + u / 2] |= c << (u & 1 ? 4 : 0);
}

int main(void) {
    unsigned char map[0x800] = {0};
    int t, a, prev;

    // 720p: 4 px a texel (was 6), 1080p: 7 (was 10)
    assert(Minimap_TexelPx(3) == 4 && Minimap_TexelPx(5) == 7);
    assert(Minimap_TexelPx(1) == 1);
    assert(g_MinimapCells[0][0] == 5 && g_MinimapCells[0][1] == 3);
    assert(Minimap_FirstCell(32, 5) == 30);
    assert(Minimap_FirstCell(0, 3) == 0);
    assert(Minimap_FirstCell(63, 3) == 61);
    assert(Minimap_Place(100, 0, 40, -10, 200) == 100);
    assert(Minimap_Place(100, 500, 40, -10, 200) == 159);
    assert(Minimap_Place(100, -500, 40, -10, 200) == -9);

    // Exercise all two-bit values and independent castle banks.
    map[16 * 2 + 1] = 0x63;
    map[0x400 + 16 * 2 + 1] = 0x14;
    assert(Minimap_CellBits(map, 4, 2) == 1);
    assert(Minimap_CellBits(map, 5, 2) == 2);
    assert(Minimap_CellBits(map, 6, 2) == 0);
    assert(Minimap_CellBits(map, 7, 2) == 3);
    assert(Minimap_CellBits(map + 0x400, 5, 2) == 1);
    assert(Minimap_CellBits(map + 0x400, 6, 2) == 1);

    // cell (1, 1): room 2 inside, a save texel, the shared wall blank
    memset(map, 0, sizeof(map));
    Put(5, 5, 2);
    Put(6, 6, 4);
    map[16 * 1 + 0] = 1 << 4; // cell (1, 1) visited
    assert(Minimap_Texel(bp, map, false, 5, 5) == 1);  // room 2 as 1
    assert(Minimap_Texel(bp, map, false, 6, 6) == 4);  // save stays
    assert(Minimap_Texel(bp, map, false, 4, 4) == 14); // the wall line
    assert(Minimap_Texel(bp, map, false, 8, 8) == 14); // shared corner
    assert(Minimap_Texel(bp, map, false, 9, 9) == 0);  // cell (2, 2) blank
    assert(Minimap_Texel(bp, map, false, 256, 5) == 0);
    // bought only: 3, blank texels 13; a visit wins over a bought neighbour
    map[16 * 1 + 0] = 2 << 4;
    assert(Minimap_Texel(bp, map, false, 5, 5) == 3);
    assert(Minimap_Texel(bp, map, false, 4, 4) == 13);
    map[16 * 1 + 0] |= 1 << 2; // cell (2, 1) visited
    assert(Minimap_Texel(bp, map, false, 8, 5) == 14);
    assert(Minimap_Texel(bp, map, false, 5, 5) == 3);
    // inverted: picture cell (1, 1) is castle cell (62, 62)
    memset(map, 0, sizeof(map));
    map[16 * 62 + 15] = 1 << 2;
    assert(Minimap_Texel(bp, map, true, 5, 5) == 1);
    assert(Minimap_Texel(bp, map, false, 5, 5) == 0);

    // the breath: full white at 0, half at the middle, no step over 1/16
    assert(Minimap_Breath(0) == 256);
    assert(Minimap_Breath(52) == 128);
    assert(Minimap_Breath(104) == 256);
    for (prev = Minimap_Breath(0), t = 1; t < 300; t++, prev = a) {
        a = Minimap_Breath(t);
        assert(a >= 128 && a <= 256);
        assert(a - prev <= 16 && prev - a <= 16);
    }
    return 0;
}
