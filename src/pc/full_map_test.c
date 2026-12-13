// SPDX-License-Identifier: AGPL-3.0-or-later
#include "full_map.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

// revealed texels x 40..100, y 30..90 of the map page
static void Reveal(FullMapView* v, int inverted) {
    static unsigned char page[FULL_MAP_TEXELS * FULL_MAP_TEXELS / 2];
    memset(page, 0, sizeof(page));
    for (int y = 30; y < 90; y++) {
        for (int x = 40; x < 100; x++) {
            page[(y * FULL_MAP_TEXELS + x) / 2] |= 5 << (4 * (x & 1));
        }
    }
    FullMap_Reset(v, inverted);
    FullMap_SetBounds(v, page);
}

// every source texel is the same number of pixels wide: the walls are even
static void CheckWalls(const FullMapView* v) {
    for (int p = -20; p < 270; p++) {
        for (int axis = 0; axis < 2; axis++) {
            assert(FullMap_Point(v, p + 1, axis) -
                       FullMap_Point(v, p, axis) ==
                   v->scale);
        }
    }
}

static void CheckInView(const FullMapView* v) {
    const int extent[2] = {FULL_MAP_W, FULL_MAP_H};
    const int first[2] = {v->bounds.left, v->bounds.top};
    const int last[2] = {v->bounds.right, v->bounds.bottom};
    for (int axis = 0; axis < 2; axis++) {
        int a = FullMap_Point(v, first[axis], axis);
        int b = FullMap_Point(v, last[axis], axis);
        if (b - a <= extent[axis] - 2) { // fits: all of it shows
            assert(a >= 0 && b <= extent[axis]);
        } else { // wider: no hidden margin, within one texel
            assert(a < 1 + v->scale && b > extent[axis] - 1 - v->scale);
        }
    }
}

int main(void) {
    FullMapView v;
    Reveal(&v, 0);
    assert(v.bounds.left == 40 && v.bounds.right == 100);
    assert(v.bounds.top == 31 && v.bounds.bottom == 91);
    Reveal(&v, 1);
    assert(v.bounds.left == 156 && v.bounds.right == 216);
    assert(v.bounds.top == 151 && v.bounds.bottom == 211);

    for (int inv = 0; inv < 2; ++inv) {
        Reveal(&v, inv);
        FullMap_Pan(&v, 500, -500);
        assert(v.x == 0 && v.y == 0); // no pan at 1x
        CheckWalls(&v);
        // zoom keeps the centre of the revealed part
        int cx = (v.bounds.left + v.bounds.right) / 2;
        int cy = (v.bounds.top + v.bounds.bottom) / 2;
        for (int scale = 2; scale <= FULL_MAP_MAX; scale++) {
            int sx = FullMap_Point(&v, cx, 0), sy = FullMap_Point(&v, cy, 1);
            FullMap_Zoom(&v, 1);
            assert(v.scale == scale);
            int dx = FullMap_Point(&v, cx, 0) - sx;
            int dy = FullMap_Point(&v, cy, 1) - sy;
            // unless the limits push it: the revealed part about that point
            // must fit in the view
            int hw = (v.bounds.right - v.bounds.left) * scale / 2;
            int hh = (v.bounds.bottom - v.bounds.top) * scale / 2;
            if (sx - hw > 1 && sx + hw < FULL_MAP_W - 1) {
                assert(dx > -scale && dx < scale);
            }
            if (sy - hh > 1 && sy + hh < FULL_MAP_H - 1) {
                assert(dy > -scale && dy < scale);
            }
            CheckWalls(&v);
            CheckInView(&v);
            for (int i = 0; i < 4; i++) {
                FullMap_Pan(&v, i & 1 ? 9000 : -9000, i & 2 ? 9000 : -9000);
                CheckWalls(&v);
                CheckInView(&v);
            }
        }
        FullMap_Zoom(&v, 1);
        assert(v.scale == FULL_MAP_MAX);
        assert(FullMap_Unpoint(&v, FullMap_Point(&v, 70, 0), 0) == 70);
        assert(FullMap_Unpoint(&v, FullMap_Point(&v, 80, 1) + 2, 1) == 80);
        FullMap_Zoom(&v, -1);
        FullMap_Zoom(&v, -1);
        assert(v.scale == FULL_MAP_ONE && v.x == 0 && v.y == 0);

        // small stick steps add up to whole texels
        FullMap_Reset(&v, inv);
        FullMap_Zoom(&v, 1);
        int x = v.x;
        FullMap_Pan(&v, -1, 0);
        FullMap_Pan(&v, -1, 0);
        assert(v.x == x - 1);

        FullMap_Zoom(&v, 1);
        FullMap_Pan(&v, 10000, 10000);
        int rx = FullMap_RoomX(54, inv), ry = FullMap_RoomY(56, inv);
        assert(FullMap_Point(&v, rx, 0) >= FULL_MAP_W);
        FullMap_FollowRoom(&v, 54, 56);
        assert(FullMap_Point(&v, rx, 0) >= 0);
        assert(FullMap_Point(&v, rx, 0) < FULL_MAP_W);
        assert(FullMap_Point(&v, ry, 1) >= 0);
        assert(FullMap_Point(&v, ry, 1) < FULL_MAP_H);
    }
    puts("full map zoom, walls and limits: OK");
    return 0;
}
