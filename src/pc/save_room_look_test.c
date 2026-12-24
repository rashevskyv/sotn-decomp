// SPDX-License-Identifier: AGPL-3.0-or-later
// save_room_look.h and the view rule of the look (tools/test/run.py)
#include <stdio.h>
#include "save_room_look.h"
#include "wide.h"

static int failed;
#define CHECK(x)                                                               \
    do {                                                                       \
        if (!(x)) {                                                            \
            printf("line %d: %s\n", __LINE__, #x);                             \
            failed = 1;                                                        \
        }                                                                      \
    } while (0)
#define NEAR(a, b) (fabsf((a) - (b)) < 0.01f)

int main(void) {
    int px0, py0, dx, dy;
    float map[4], cx, cy;
    short rect[4];

    SaveLook_Pivot(0, 4, 0, 0, &px0, &py0);
    CHECK(px0 == 128 && py0 == 156);

    // the hero at the pivot stays; a third of the distance, rounded
    SaveLook_HeroShift(128, 131, 0, 4, &dx, &dy);
    CHECK(dx == 0 && dy == 0);
    SaveLook_HeroShift(0, 132, 0, 4, &dx, &dy);
    CHECK(dx == -43 && dy == 0); // -128/3 = -42.7, 1/3 = 0.3
    SaveLook_HeroShift(256, 133, 0, 4, &dx, &dy);
    CHECK(dx == 43 && dy == 1);

    SaveLook_PictureMap(128, 156, map);
    CHECK(NEAR(map[0], -469.33f) && NEAR(map[1], -57.33f));
    CHECK(NEAR(map[0] + map[2], 725.33f) && NEAR(map[1] + map[3], 284.0f));
    // room point (128, 160) = picture pixel (448, 160) is the pivot
    CHECK(NEAR(map[0] + 448 * map[2] / SAVE_PIC_W, 128));
    CHECK(NEAR(map[1] + 160 * map[3] / SAVE_PIC_H, 156));
    SaveLook_PictureQuad(128, 156, 85, rect, map);
    CHECK(rect[0] == -86 && rect[1] == 0 && rect[2] == 342 && rect[3] == 240);
    CHECK(NEAR(map[0], -383.33f) && NEAR(map[1], -57.33f));

    // Wide_BandClip with the look on: both sides open, no PS1 bars
    WideViewIn in = {.wide = 1, .lo = 4, .hi = 4, .scroll = 4, .y0 = -4,
                     .y1 = 252, .open0 = 1, .open1 = 1, .room_h = 256};
    WideView v = Wide_ViewRule(&in);
    CHECK(v.dy == 0 && v.clip0 == 0 && v.clip1 == 240);

    CHECK(SaveLook_HaloDark(-SaveLook_HaloRadius(0, 0) / SAVE_HALO_SOFT) == 0);
    CHECK(NEAR(SaveLook_HaloDark(5), 0.94f));
    CHECK(SaveLook_HaloDark(0.5f) > 0.3f && SaveLook_HaloDark(0.5f) < 0.5f);
    for (int i = 0; i < 32; i++) {
        float a = i * SAVE_TAU / 32, r = SaveLook_HaloRadius(a, 3.0f);
        CHECK(r > 80 && r < 155); // the ellipse 142.7 x 96, lobes and breath
    }
    SaveLook_HaloCentre(128, 156, 0, &cx, &cy);
    CHECK(NEAR(cx, 128) && fabsf(cy - 113.3f) < 1.6f);

    CHECK(SaveLook_SideDark(1, 128, 0) == 0); // hero in the middle
    CHECK(fabsf(SaveLook_SideDark(1, 22, 0) - 0.87f) < 0.01f); // in the passage
    CHECK(SaveLook_SideDark(1, 22, -30) == SaveLook_SideDark(1, 22, 0));
    CHECK(SaveLook_SideDark(1, 0, 120) == 0 &&
          SaveLook_SideDark(1, 0, 20) == 1);
    CHECK(SaveLook_SideDark(0, 0, 0) == 0); // a shut side
    return failed;
}
