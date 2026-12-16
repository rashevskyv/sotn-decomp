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
    puts("music_bar: ok");
    return 0;
}
