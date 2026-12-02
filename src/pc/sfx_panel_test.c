// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sfx_panel.h"
#include <assert.h>
#include <stdio.h>

static int live(const SfxMarks* s) {
    int n = 0;
    for (int i = 0; i < SFX_MARKS; i++) {
        n += s->m[i].id != 0;
    }
    return n;
}

int main(void) {
    assert(SfxPanel_Decay(127) == 111);
    assert(SfxPanel_Decay(8) == 7);
    assert(SfxPanel_Decay(1) == 0);
    assert(SfxPanel_Decay(0) == 0);
    int v = 127;
    for (int i = 0; i < 30; i++) {
        v = SfxPanel_Decay(v);
    }
    assert(v == 0);

    assert(SfxPanel_Px(0, 64) == 0);
    assert(SfxPanel_Px(1, 64) == 1);
    assert(SfxPanel_Px(127, 64) == 64);
    assert(SfxPanel_Px(200, 64) == 64);
    assert(SfxPanel_Px(-5, 64) == 0);

    SfxOverlay o = SfxPanel_Overlay(127, 127, 64);
    assert(o.both == 64 && o.tip == 0);
    o = SfxPanel_Overlay(127, 0, 64);
    assert(o.both == 0 && o.tip == 64 && o.tip_left == 1);
    o = SfxPanel_Overlay(0, 127, 64);
    assert(o.both == 0 && o.tip == 64 && o.tip_left == 0);
    o = SfxPanel_Overlay(0, 0, 64);
    assert(o.both == 0 && o.tip == 0);
    for (int l = 0; l <= 127; l++) {
        for (int r = 0; r <= 127; r++) {
            o = SfxPanel_Overlay(l, r, 64);
            assert(o.both + o.tip <= 64);
        }
    }

    assert(SfxPanel_Balance(0, 0) == 0);
    assert(SfxPanel_Balance(100, 100) == 0);
    assert(SfxPanel_Balance(127, 0) == 100);
    assert(SfxPanel_Balance(0, 127) == -100);
    assert(SfxPanel_Balance(90, 30) == 50);

    assert(SfxPanel_PanX(0, 0) == 128);
    assert(SfxPanel_PanX(8, 0) == 256);
    assert(SfxPanel_PanX(-8, 0) == 0);
    assert(SfxPanel_PanX(8, 64) == 320);
    assert(SfxPanel_PanX(-8, 64) == -64);
    assert(SfxPanel_PanX(20, 0) == 256);

    int off;
    assert(SfxPanel_ClampX(300, 0, 256, &off) == 255 && off == 1);
    assert(SfxPanel_ClampX(-70, -64, 320, &off) == -64 && off == 1);
    assert(SfxPanel_ClampX(128, 0, 256, &off) == 128 && off == 0);

    SfxMarks s = {0};
    assert(live(&s) == 0);
    SfxMarks_Add(&s, 0x10, SFX_SRC_AUTO, 10);
    SfxMarks_Add(&s, 0x11, SFX_SRC_CALL, 20);
    SfxMarks_Add(&s, 0x12, SFX_SRC_NONE, 30);
    assert(live(&s) == 3);
    SfxMarks_Add(&s, 0x10, SFX_SRC_AUTO, 99);
    assert(live(&s) == 3 && s.m[0].x == 99);
    for (int i = 0; i < 23; i++) {
        SfxMarks_Age(&s);
    }
    assert(live(&s) == 3);
    SfxMarks_Age(&s);
    assert(live(&s) == 0);

    SfxMarks t = {0};
    for (int i = 0; i < 10; i++) {
        SfxMarks_Add(&t, 0x20 + i, SFX_SRC_AUTO, i);
        SfxMarks_Age(&t);
    }
    assert(live(&t) == SFX_MARKS);
    SfxMarks_Add(&t, 0, SFX_SRC_AUTO, 0);
    assert(live(&t) == SFX_MARKS);

    puts("sfx_panel ok");
    return 0;
}
