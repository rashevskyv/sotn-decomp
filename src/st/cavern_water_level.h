// SPDX-License-Identifier: AGPL-3.0-or-later

// moves the water surface with the water level; BO3 and RNO4
static void func_us_801A071C(void) {
    s16* data;
    s16* tileRects;
    s16* surfaceLines;
    s16 value;

    data = D_us_80180C68;
    tileRects = water_tile_rects;
    surfaceLines = water_surface_lines;
    data += 2;
    tileRects += 0x6E;
    surfaceLines += 0x70;

    value = 0xD8 - D_us_80180C64;
    if (value < 0x18) {
        value = 0;
    }
    *data = value;
    *tileRects = value;
    *surfaceLines = value;
    data += 4;
    tileRects += 4;
    surfaceLines += 5;

    if (D_us_80180C64 < 0xC0) {
        value = 0xF0;
    } else {
        value = 0x1A8 - D_us_80180C64;
    }
    *data = value;
    data += 4;
    *data = value;
    if (value > 0xE8) {
        value = 0xE8;
    }
    *surfaceLines = value;
    surfaceLines += 5;
    *surfaceLines = value;
    value++;
    *tileRects = value;
    tileRects += 4;
    *tileRects = value;
}
