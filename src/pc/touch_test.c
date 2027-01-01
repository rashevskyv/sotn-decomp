// SPDX-License-Identifier: AGPL-3.0-or-later
// cc src/pc/touch_test.c src/pc/touch.c -lm && ./a.out
#include "touch.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(x)                                                              \
    do {                                                                      \
        if (!(x)) {                                                           \
            fprintf(stderr, "touch_test: line %d: %s\n", __LINE__, #x);       \
            exit(1);                                                          \
        }                                                                     \
    } while (0)

static const TouchButton* Button(unsigned bits, int kind) {
    const TouchButton* b;
    int n = Touch_Buttons(&b);
    for (int i = 0; i < n; i++) {
        if (b[i].kind == kind && b[i].bits == bits) {
            return &b[i];
        }
    }
    CHECK(!"button");
    return NULL;
}

int main(void) {
    // phones and a tablet: every button inside, none over another
    static const float screens[][2] = {
        {2400, 1080}, {1280, 720}, {1920, 1200}, {2048, 1536}};
    static const int sizes[] = {60, 100, 130};
    for (int s = 0; s < 4; s++) {
        for (int k = 0; k < 3; k++) {
            const float w = screens[s][0], h = screens[s][1];
            const TouchButton* b;
            Touch_Layout(0, 0, w, h, sizes[k]);
            const int n = Touch_Buttons(&b);
            CHECK(n == TOUCH_BUTTONS);
            for (int i = 0; i < n; i++) {
                CHECK(b[i].cx - b[i].hw >= 0 && b[i].cx + b[i].hw <= w);
                CHECK(b[i].cy - b[i].hh >= 0 && b[i].cy + b[i].hh <= h);
                for (int j = i + 1; j < n; j++) {
                    if (b[i].kind == TOUCH_FACE && b[j].kind == TOUCH_FACE) {
                        continue; // a diamond: their squares meet
                    }
                    CHECK(b[i].cx + b[i].hw <= b[j].cx - b[j].hw ||
                          b[j].cx + b[j].hw <= b[i].cx - b[i].hw ||
                          b[i].cy + b[i].hh <= b[j].cy - b[j].hh ||
                          b[j].cy + b[j].hh <= b[i].cy - b[i].hh);
                }
            }
        }
    }

    Touch_Layout(0, 0, 2400, 1080, 100);
    const TouchButton* d = Button(0, TOUCH_DPAD);
    const TouchButton* south = Button(TOUCH_SOUTH, TOUCH_FACE);
    const TouchButton* east = Button(TOUCH_EAST, TOUCH_FACE);
    const TouchButton* start = Button(TOUCH_START, TOUCH_KEY);

    // D-pad: dead centre, four ways, a diagonal, a slide past its edge
    Touch_Down(1, d->cx, d->cy);
    CHECK(Touch_Pad() == 0);
    Touch_Move(1, d->cx - d->hw / 2, d->cy);
    CHECK(Touch_Pad() == TOUCH_LEFT);
    Touch_Move(1, d->cx + d->hw / 2, d->cy - d->hw / 2);
    CHECK(Touch_Held() == (TOUCH_RIGHT | TOUCH_UP));
    Touch_Move(1, d->cx, d->cy + 3 * d->hw);
    CHECK(Touch_Held() == TOUCH_DOWN);
    Touch_Pad(); // the latched ways
    // a second finger jumps while the first walks
    Touch_Down(2, south->cx, south->cy);
    CHECK(Touch_Pad() == (TOUCH_DOWN | TOUCH_SOUTH));
    // between two face buttons: both
    Touch_Move(2, (south->cx + east->cx) / 2, (south->cy + east->cy) / 2);
    Touch_Pad();
    CHECK(Touch_Held() == (TOUCH_DOWN | TOUCH_SOUTH | TOUCH_EAST));
    Touch_Lift(1);
    Touch_Lift(2);
    CHECK(Touch_Pad() == 0);

    // a tap inside one frame still presses, once
    Touch_Down(3, start->cx, start->cy);
    Touch_Lift(3);
    CHECK(Touch_Pad() == TOUCH_START);
    CHECK(Touch_Pad() == 0);
    Touch_Press(TOUCH_MENU);
    CHECK(Touch_Pad() == TOUCH_MENU);

    // a free finger belongs to the menu, a quick tap too
    int x[2], y[2];
    Touch_Down(4, 1200, 540);
    Touch_Lift(4);
    CHECK(Touch_Pad() == 0);
    CHECK(Touch_Free(x, y, 2) == 1 && x[0] == 1200 && y[0] == 540);
    CHECK(Touch_Free(x, y, 2) == 0);

    // a cancelled fingeris no tap: SDL gives down, cancel, down again
    Touch_Down(4, 1200, 540);
    Touch_Cancel(4);
    Touch_Down(4, 1200, 540);
    CHECK(Touch_Free(x, y, 2) == 1);
    Touch_Lift(4);

    // a gamepad: no buttons, every finger is free
    Touch_Reset();
    Touch_Layout(0, 0, 2400, 1080, 0);
    Touch_Down(5, 100, 900);
    CHECK(Touch_Pad() == 0);
    CHECK(Touch_Free(x, y, 2) == 1);
    printf("touch_test ok\n");
    return 0;
}
