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

// The block in overlay units inside the view x0..x1, y0..y1: the text line,
// and under it the bar with the times (times_w 0: no bar). head_w: the state
// word and the separator; chars: of the title, cut to fit. lift: rows at the
// bottom left free; min_x: keep right of this column while it fits. The
// backdrop is x - 2, y - 2, w + 4, h - 1 and never leaves the view.
typedef struct {
    int x, y, w, h, chars, bar_w;
} MusicBox;

static inline MusicBox MusicBar_Box(
    int x0, int y0, int x1, int y1, int lift, int min_x, int head_w,
    int chars, int cell, int times_w) {
    enum { MARGIN = 4, LINE = 12, TWO_LINES = 19, BAR_MIN = 100 };
    const int avail = x1 - x0 - 2 * MARGIN;
    const int fit = avail > head_w ? (avail - head_w) / cell : 0;
    MusicBox box;
    box.chars = chars < fit ? chars : fit;
    box.w = head_w + box.chars * cell;
    if (times_w && box.w < BAR_MIN + 4 + times_w) {
        box.w = BAR_MIN + 4 + times_w;
    }
    box.w = box.w < avail ? box.w : avail;
    box.bar_w = times_w ? box.w - 4 - times_w : 0;
    box.h = times_w ? TWO_LINES : LINE;
    box.y = y1 - lift - box.h + 2;
    box.y = box.y > y0 + 2 ? box.y : y0 + 2;
    box.x = (x0 + x1 - box.w) / 2;
    if (box.x < min_x) {
        const int max_x = x1 - MARGIN - box.w;
        const int to = min_x < max_x ? min_x : max_x;
        box.x = to > box.x ? to : box.x;
    }
    return box;
}

// "1:23/3:45"
static inline void MusicBar_Times(
    const MusicProgress* p, char* out, size_t size) {
    const int pos = (int)p->pos, len = (int)p->len;
    snprintf(out, size, "%d:%02d/%d:%02d", pos / 60, pos % 60, len / 60,
             len % 60);
}

#endif
