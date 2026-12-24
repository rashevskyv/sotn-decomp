// SPDX-License-Identifier: AGPL-3.0-or-later
// The save room look of the 16:9 view (sotn.ini save_room_look): the room
// picture enlarged 4/3, corridors left and right, a halo of light and dark
// sides. Drawing only: collision and save logic are the PS1 ones. No game
// headers, so save_room_look_test.c can check the maths.
#ifndef SAVE_ROOM_LOOK_H
#define SAVE_ROOM_LOOK_H

#include <math.h>
#include <stdbool.h>
#include "corridor.h"

#define SAVE_PIC_W 896
#define SAVE_PIC_H 256
#define SAVE_ZOOM (4.0f / 3.0f)
// half the width of the enlarged room, on screen px
#define SAVE_HALF_ROOM 213
#define SAVE_HALO_SOFT 133.0f
#define SAVE_TAU 6.2831853f

// The pivot of the zoom, room point (128, 160), in frame px (128, 156 at rest)
static inline void SaveLook_Pivot(int scroll_x, int scroll_y, int cam_x,
                                  int cam_y, int* px0, int* py0) {
    *px0 = 128 - scroll_x + cam_x;
    *py0 = 160 - scroll_y + cam_y;
}

// The hero group is drawn 1x and moved by a third of its distance from the
// pivot. v is never half way between two integers.
static inline int SaveLook_Third(int v) { return (v + (v < 0 ? -1 : 1)) / 3; }
// posX, posY: PLAYER.pos (no camera offset); the feet are posY + 25
static inline void SaveLook_HeroShift(int pos_x, int pos_y, int scroll_x,
                                      int scroll_y, int* dx, int* dy) {
    *dx = SaveLook_Third(pos_x - (128 - scroll_x));
    *dy = SaveLook_Third(pos_y + 25 - (160 - scroll_y));
}

// Picture pixel (320 + 128, 160) lands on the pivot. map: x, y, w, h
static inline void SaveLook_PictureMap(int px0, int py0, float map[4]) {
    map[0] = px0 - (320 + 128) * SAVE_ZOOM;
    map[1] = py0 - 160 * SAVE_ZOOM;
    map[2] = SAVE_PIC_W * SAVE_ZOOM;
    map[3] = SAVE_PIC_H * SAVE_ZOOM;
}

// The part of the picture on the frame: rect x0, y0, x1, y1 and the picture
// (origin and size) relative to the rect, as Psyz_VideoDrawPicture takes it
static inline void SaveLook_PictureQuad(int px0, int py0, int wide_x,
                                        short rect[4], float map[4]) {
    float m[4];
    int x0, y0, x1, y1;

    SaveLook_PictureMap(px0, py0, m);
    x0 = (int)floorf(m[0]);
    y0 = (int)floorf(m[1]);
    x1 = (int)ceilf(m[0] + m[2]);
    y1 = (int)ceilf(m[1] + m[3]);
    rect[0] = x0 > -wide_x - 1 ? x0 : -wide_x - 1;
    rect[1] = y0 > 0 ? y0 : 0;
    rect[2] = x1 < 257 + wide_x ? x1 : 257 + wide_x;
    rect[3] = y1 < 240 ? y1 : 240;
    map[0] = m[0] - rect[0];
    map[1] = m[1] - rect[1];
    map[2] = m[2];
    map[3] = m[3];
}

// The halo of the mock-up (castle_canvas halo(), zoom 4/3), t in seconds:
// centre, and the radius where the light starts to fall at screen angle a
static inline void SaveLook_HaloCentre(int px0, int py0, float t, float* cx,
                                       float* cy) {
    *cx = px0 + 2.0f * sinf(SAVE_TAU * t / 8.4f);
    *cy = py0 - 32 * SAVE_ZOOM + 1.5f * sinf(SAVE_TAU * t / 8.4f + 1.6f);
}

static inline float SaveLook_HaloRadius(float a, float t) {
    const float rx = 107 * SAVE_ZOOM, ry = 72 * SAVE_ZOOM;
    float c = cosf(a) / rx, s = sinf(a) / ry;
    // the lobe table of the mock-up is indexed by atan2 + pi
    float l = a + SAVE_TAU / 2;

    return 1 / sqrtf(c * c + s * s) + 2.5f * sinf(SAVE_TAU * t / 5.6f) +
           4 * sinf(5 * l + 1.122f * t + 0.5f) +
           2 * sinf(8 * l - 0.61f * t + 1.7f);
}

// darkness 0..0.94 at e of the soft edge past that radius
static inline float SaveLook_HaloDark(float e) {
    return e <= 0 ? 0 : 0.94f * (e >= 1 ? 1 : powf(e, 1.22f));
}

// The dark side: none on a shut side. d: px of the hero to that room edge;
// n: px inside the room from the edge of the enlarged room
static inline float SaveLook_SideDark(int open, int d, int n) {
    float k = open ? Corridor_Sm(1 - d / 96.0f) : 0;

    n = n < 0 ? 0 : n;
    return k * (n <= 20 ? 1 : Corridor_Sm(1 - (n - 20) / 100.0f));
}

// save_room_look.c
bool SaveLook_On(void);                  // this frame has the look
void SaveLook_Shift(int* dx, int* dy);   // the hero group; 0, 0 when off
int SaveLook_CrystalY(void);             // 0 when off
int SaveLook_SideOpen(int side);         // 0 left, 1 right (after On)
// the back (0) or front (1) picture into this ordering table slot
void SaveLook_AddPicture(void* ot_entry, int part);

#endif
