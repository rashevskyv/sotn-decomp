// SPDX-License-Identifier: AGPL-3.0-or-later
// Where the Music Hall screen puts things (music_hall_menu.h). Plain math with
// no game headers, so src/pc/music_hall_layout_test.c can check it.
// Screen units: 900 rows high, 900 * ratio wide, x from the left. The
// background art is 2000x1500.
#ifndef MUSIC_HALL_LAYOUT_H
#define MUSIC_HALL_LAYOUT_H

// the centre as a fraction of the screen, and the size
typedef struct {
    float x, y, s;
} MhPlace;

typedef struct {
    float ratio;
    float zoom, cx, cy; // background: 1 = art as high as the screen; the
                        // point of the art at the screen centre
    MhPlace title, player, exit;
} MhAnchor;

// approved by the owner for 4:3, 16:10, 16:9, 21:9 and 32:9. The player's y
// leaves the same gap under its frame as under the frame of Exit.
static const MhAnchor g_MhAnchors[] = {
    {4.0f / 3, 1.0000f, 1000.0f, 750.0f, {0.2788f, 0.0656f, 0.80f},
     {0.6334f, 0.8322f, 0.86f}, {0.1266f, 0.9265f, 0.85f}},
    {16.0f / 10, 1.2000f, 1000.0f, 625.0f, {0.2803f, 0.0706f, 1.00f},
     {0.6400f, 0.8178f, 1.00f}, {0.1050f, 0.9350f, 0.85f}},
    {16.0f / 9, 1.3499f, 1006.0f, 559.7f, {0.2626f, 0.0730f, 1.00f},
     {0.6000f, 0.8178f, 1.00f}, {0.0950f, 0.9350f, 0.85f}},
    {21.0f / 9, 1.7472f, 999.1f, 548.9f, {0.1954f, 0.0698f, 1.00f},
     {0.2578f, 0.8056f, 1.00f}, {0.9163f, 0.9228f, 0.85f}},
    {32.0f / 9, 2.6650f, 1000.6f, 374.9f, {0.5000f, 0.0618f, 1.00f},
     {0.1644f, 0.8067f, 1.00f}, {0.9381f, 0.9244f, 0.85f}},
};
#define MH_ANCHORS ((int)(sizeof(g_MhAnchors) / sizeof(*g_MhAnchors)))

// The items of the nearest anchor: between 16:9 and 21:9 Exit changes sides,
// so a position in between would put it under the player.
static const MhAnchor* MhNearest(float ratio) {
    int i = 0;

    while (i + 1 < MH_ANCHORS &&
           ratio * ratio > g_MhAnchors[i].ratio * g_MhAnchors[i + 1].ratio) {
        i++;
    }
    return &g_MhAnchors[i];
}

// the point of the art at the screen centre: no gap if the art is larger than
// the screen, and the art stays inside the screen if it is smaller
static float MhLimit(float q, float vis, float full) {
    float a = vis / 2, b = full - vis / 2;
    float lo = a < b ? a : b, hi = a < b ? b : a;

    return q < lo ? lo : q > hi ? hi : q;
}

// The background for any ratio, between the two anchors around it: x, y of
// the art's top left corner in screen units and units per art pixel.
static void MhBackground(float ratio, float* x, float* y, float* scale) {
    const float width = 900 * ratio;
    const MhAnchor *a, *b;
    float t, zoom, cx, cy, s;
    int i;

    for (i = 1; i + 1 < MH_ANCHORS && ratio > g_MhAnchors[i].ratio; i++) {
    }
    a = &g_MhAnchors[i - 1];
    b = &g_MhAnchors[i];
    t = (ratio - a->ratio) / (b->ratio - a->ratio);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    zoom = a->zoom + (b->zoom - a->zoom) * t;
    cx = a->cx + (b->cx - a->cx) * t;
    cy = a->cy + (b->cy - a->cy) * t;
    s = zoom * 900 / 1500;
    // The approved 21:9 and 32:9 leave under 0.2% at the sides. A ratio that
    // would leave more gets the art over the whole screen.
    if (s * 2000 < width * 0.995f) {
        s = width / 2000;
    }
    if (s * 1500 < 900 * 0.995f) {
        s = 900.0f / 1500;
    }
    *x = width / 2 - MhLimit(cx, width / s, 2000) * s;
    *y = 450 - MhLimit(cy, 900 / s, 1500) * s;
    *scale = s;
}

// track numbers 1..count, round in both directions
static int MhWrap(int number, int step, int count) {
    return ((number - 1 + step) % count + count) % count + 1;
}

#endif
