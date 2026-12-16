// SPDX-License-Identifier: AGPL-3.0-or-later
// The progress bar of the music overlay. Pure C: no SDL or game headers.
#ifndef SOTN_MUSIC_BAR_H
#define SOTN_MUSIC_BAR_H

#include <stdbool.h>
#include <stdio.h>

// Seconds from the start point of the playing track. loop_b 0: no loop.
typedef struct {
    double pos, loop_a, loop_b, len;
} MusicProgress;

// The pixel of time t on a bar of w pixels
static inline int MusicBar_X(double t, double len, int w) {
    int x = len > 0 ? (int)(t / len * w + 0.5) : 0;
    return x < 0 ? 0 : x > w ? w : x;
}

// Intro is 0..*a, the loop *a..*b, the tail (never played) *b..w. Without a
// loop the intro is the whole bar. *head: the column of the playhead.
static inline void MusicBar_Layout(
    const MusicProgress* p, int w, int* a, int* b, int* head) {
    const bool loop = p->loop_b > p->loop_a;
    *a = loop ? MusicBar_X(p->loop_a, p->len, w) : w;
    *b = loop ? MusicBar_X(p->loop_b, p->len, w) : w;
    *head = MusicBar_X(p->pos, p->len, w - 1);
}

// "1:23/3:45"
static inline void MusicBar_Times(
    const MusicProgress* p, char* out, size_t size) {
    const int pos = (int)p->pos, len = (int)p->len;
    snprintf(out, size, "%d:%02d/%d:%02d", pos / 60, pos % 60, len / 60,
             len % 60);
}

#endif
