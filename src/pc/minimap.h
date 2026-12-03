// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef MINIMAP_H
#define MINIMAP_H

#include <stdbool.h>

enum { MINIMAP_MAP_SIZE = 64, MINIMAP_COLS = 21, MINIMAP_ROWS = 11 };

static inline int Minimap_FirstCell(int player, int count) {
    const int first = player - count / 2;
    const int last = MINIMAP_MAP_SIZE - count;
    return first < 0 ? 0 : first > last ? last : first;
}

// Each castle has 64 rows of 16 bytes, with four cells per byte.
// The low bit of each pair records a visit. The high bit is a bought map.
static inline bool Minimap_Visited(
    const unsigned char* map, bool inverted, int x, int y) {
    const int row_bytes = MINIMAP_MAP_SIZE / 4;
    const int index = (y + inverted * MINIMAP_MAP_SIZE) * row_bytes + x / 4;
    return (map[index] & (1 << (2 * (3 - x % 4)))) != 0;
}

#endif
