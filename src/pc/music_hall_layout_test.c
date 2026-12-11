// SPDX-License-Identifier: AGPL-3.0-or-later
// The math of the Music Hall screen (src/st/sel/music_hall_layout.h).
#undef NDEBUG
#include "../st/sel/music_hall_layout.h"
#include <assert.h>
#include <stdio.h>

static int Near(float a, float b) { return a - b < 0.01f && b - a < 0.01f; }

int main(void) {
    float x, y, s, r;
    int i;

    // the five approved ratios come out exactly
    for (i = 0; i < MH_ANCHORS; i++) {
        const MhAnchor* a = &g_MhAnchors[i];

        assert(MhNearest(a->ratio) == a);
        MhBackground(a->ratio, &x, &y, &s);
        assert(Near(s, a->zoom * 0.6f));
        assert(Near((900 * a->ratio / 2 - x) / s, a->cx));
        assert(Near((450 - y) / s, a->cy));
    }
    // the frames of the player and of Exit end equally far above the bottom
    // (boxes as in music_hall_menu.h; the Exit art ends 1 of 192 rows early)
    for (i = 0; i < MH_ANCHORS; i++) {
        const MhAnchor* a = &g_MhAnchors[i];
        const float ph = 300 * a->player.s, eh = 192 * 0.55f * a->exit.s;
        const float player = (int)(a->player.y * 900 - ph / 2 + 0.5f) + ph;
        const float quit =
            (int)(a->exit.y * 900 - eh / 2 + 0.5f) + eh * 191 / 192;

        assert(player - quit < 1 && quit - player < 1);
    }
    // real screens
    assert(MhNearest(5.0f / 4) == &g_MhAnchors[0]);
    assert(MhNearest(1366.0f / 768) == &g_MhAnchors[2]);
    assert(MhNearest(2560.0f / 1080) == &g_MhAnchors[3]);
    assert(MhNearest(3440.0f / 1440) == &g_MhAnchors[3]);
    assert(MhNearest(4.0f) == &g_MhAnchors[4]);
    // no visible gap at any ratio from 4:3 up
    for (r = 4.0f / 3; r < 4; r += 0.01f) {
        const float w = 900 * r;

        MhBackground(r, &x, &y, &s);
        assert(x <= w * 0.0051f && x + 2000 * s >= w * 0.9949f);
        assert(y <= 4.6f && y + 1500 * s >= 895.4f);
    }
    assert(MhWrap(1, -1, 45) == 45);
    assert(MhWrap(45, 1, 45) == 1);
    assert(MhWrap(43, 1, 45) == 44);
    assert(MhWrap(5, -45, 45) == 5);
    puts("music hall layout: OK");
    return 0;
}
