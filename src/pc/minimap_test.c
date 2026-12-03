// SPDX-License-Identifier: AGPL-3.0-or-later
#include "minimap.h"
#include <assert.h>

int main(void) {
    unsigned char map[0x800] = {0};

    assert(Minimap_FirstCell(32, MINIMAP_COLS) == 22);
    assert(Minimap_FirstCell(0, MINIMAP_ROWS) == 0);
    assert(Minimap_FirstCell(63, MINIMAP_ROWS) == 53);

    // Exercise all two-bit values and independent castle banks.
    map[16 * 2 + 1] = 0x63;
    map[0x400 + 16 * 2 + 1] = 0x14;
    assert(Minimap_Visited(map, false, 4, 2));
    assert(!Minimap_Visited(map, false, 5, 2));
    assert(!Minimap_Visited(map, false, 6, 2));
    assert(Minimap_Visited(map, false, 7, 2));
    assert(!Minimap_Visited(map, true, 4, 2));
    assert(Minimap_Visited(map, true, 5, 2));
    assert(Minimap_Visited(map, true, 6, 2));
    assert(!Minimap_Visited(map, true, 7, 2));
    return 0;
}
