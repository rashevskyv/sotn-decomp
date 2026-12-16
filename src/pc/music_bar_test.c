// SPDX-License-Identifier: AGPL-3.0-or-later
#include "music_bar.h"
#include <assert.h>
#include <string.h>

int main(void) {
    int a, b, head;
    // intro 0..10 s, loop 10..90 s, tail to 100 s on 200 px
    MusicProgress p = {0, 10, 90, 100};
    MusicBar_Layout(&p, 200, &a, &b, &head);
    assert(a == 20 && b == 180 && head == 0);
    p.pos = 89.9; // just before the jump
    MusicBar_Layout(&p, 200, &a, &b, &head);
    assert(head == 179);
    p.pos = 10; // back at loop_start
    MusicBar_Layout(&p, 200, &a, &b, &head);
    assert(head == 20);
    p.pos = 500; // past the end: the last column
    MusicBar_Layout(&p, 200, &a, &b, &head);
    assert(head == 199);
    p = (MusicProgress){50, 0, 0, 100}; // plays once
    MusicBar_Layout(&p, 200, &a, &b, &head);
    assert(a == 200 && b == 200 && head == 100);
    p = (MusicProgress){-1, 0, 0, 0}; // no length
    MusicBar_Layout(&p, 200, &a, &b, &head);
    assert(head == 0);
    char text[16];
    p = (MusicProgress){83.9, 0, 0, 225};
    MusicBar_Times(&p, text, sizeof(text));
    assert(strcmp(text, "1:23/3:45") == 0);
    // the block stays on screen: 4:3, 16:9 and 21:9, a long uk title, any
    // lift, with and without the bar and the file list's column
    static const int views[][2] = {{0, 256}, {-85, 341}, {-156, 412}};
    const int y0 = 20, y1 = 226;
    const int state = 9 * 8 + 3 * 6; // a serif uk state word and " - "
    for (int v = 0; v < 3; v++) {
        for (int lift = 0; lift <= 400; lift += 8) {
            for (int tw = 0; tw <= 66; tw += 66) {
                for (int min_x = -1000; min_x <= 92; min_x += 1092) {
                    const int x0 = views[v][0], x1 = views[v][1];
                    const MusicBox m = MusicBar_Box(
                        x0, y0, x1, y1, lift, min_x, state, 90, 6, tw);
                    assert(m.x - 2 >= x0 && m.x + m.w + 2 <= x1);
                    assert(m.y - 2 >= y0 && m.y - 2 + m.h - 1 <= y1);
                    assert(state + m.chars * 6 <= m.w && m.chars > 20);
                    assert(!tw || (m.h > 12 && m.bar_w >= 100 &&
                                   m.bar_w + 4 + tw == m.w));
                }
            }
        }
    }
    const MusicBox s = MusicBar_Box(0, y0, 256, y1, 0, -1000, state, 8, 6, 0);
    assert(s.x == (256 - s.w) / 2 && s.chars == 8 && s.y == y1 - 10);
    puts("music_bar: ok");
    return 0;
}
