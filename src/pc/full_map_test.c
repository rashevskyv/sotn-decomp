// SPDX-License-Identifier: AGPL-3.0-or-later
#include "full_map.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    FullMapView v;
    for (int inv = 0; inv < 2; ++inv) {
        FullMap_Reset(&v, inv);
        FullMap_Pan(&v, 500, -500);
        assert(v.x == 0 && v.y == 0);
        FullMap_Zoom(&v, 9000, 128, 120);
        assert(v.scale == FULL_MAP_MAX);
        FullMap_Pan(&v, 10000, 10000);
        assert(FullMap_Point(&v, 0, 0) <= 0);
        assert(FullMap_Point(&v, inv ? -15 : 1, 1) <= (inv ? 0 : 1));
        FullMap_Pan(&v, -20000, -20000);
        assert(FullMap_Point(&v, 255, 0) >= 255);
        assert(FullMap_Point(&v, inv ? 240 : 256, 1) >= 240);
        FullMap_Zoom(&v, 1, 128, 120);
        assert(v.scale == FULL_MAP_ONE && v.x == 0 && v.y == 0);
        FullMap_Zoom(&v, 2048, 128, 120);
        assert(FullMap_Unpoint(&v, FullMap_Point(&v, 70, 0), 0) == 70);
        assert(FullMap_Unpoint(&v, FullMap_Point(&v, 80, 1), 1) == 80);
    }
    {
        int a = 400, b = -100, u = 0, w = 255;
        assert(FullMap_ClipAxis(&a, &b, &u, &w, 255));
        assert(a == 255 && b == 0 && u < w);
        a = 300; b = 400; u = 0; w = 255;
        assert(!FullMap_ClipAxis(&a, &b, &u, &w, 255));
    }
    puts("full map limits: OK");
    return 0;
}
