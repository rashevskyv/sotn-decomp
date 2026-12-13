// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SOTN_FULL_MAP_H
#define SOTN_FULL_MAP_H

// Coordinates and pan use 1/1024 of a frame pixel.
typedef struct FullMapView {
    int scale, x, y, inverted;
} FullMapView;

enum { FULL_MAP_ONE = 1024, FULL_MAP_MAX = 3072 };

static inline int FullMap_ClampInt(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

static inline int FullMap_Base(int p, int center, int scale) {
    return center * FULL_MAP_ONE + (p - center) * scale;
}

static inline void FullMap_Clamp(FullMapView* v) {
    if (v->scale == FULL_MAP_ONE) {
        v->x = v->y = 0;
        return;
    }
    int top = v->inverted ? -15 : 1;
    int bottom = v->inverted ? 240 : 256;
    int ymin = 240 * FULL_MAP_ONE - FullMap_Base(bottom, 120, v->scale);
    int ymax = (v->inverted ? 0 : 1) * FULL_MAP_ONE -
               FullMap_Base(top, 120, v->scale);
    int xmin = 255 * FULL_MAP_ONE - FullMap_Base(255, 128, v->scale);
    int xmax = -FullMap_Base(0, 128, v->scale);
    v->x = FullMap_ClampInt(v->x, xmin, xmax);
    v->y = FullMap_ClampInt(v->y, ymin, ymax);
}

static inline void FullMap_Reset(FullMapView* v, int inverted) {
    v->scale = FULL_MAP_ONE;
    v->x = v->y = 0;
    v->inverted = inverted;
}

static inline void FullMap_Pan(FullMapView* v, int dx, int dy) {
    v->x += dx * FULL_MAP_ONE;
    v->y += dy * FULL_MAP_ONE;
    FullMap_Clamp(v);
}

static inline void FullMap_Zoom(FullMapView* v, int scale, int x, int y) {
    int old = v->scale;
    scale = FullMap_ClampInt(scale, FULL_MAP_ONE, FULL_MAP_MAX);
    v->x = (int)((long long)(v->x + (128 - x) * FULL_MAP_ONE) * scale / old) -
           (128 - x) * FULL_MAP_ONE;
    v->y = (int)((long long)(v->y + (120 - y) * FULL_MAP_ONE) * scale / old) -
           (120 - y) * FULL_MAP_ONE;
    v->scale = scale;
    FullMap_Clamp(v);
}

static inline int FullMap_Point(const FullMapView* v, int p, int vertical) {
    int center = vertical ? 120 : 128;
    int pos = FullMap_Base(p, center, v->scale) + (vertical ? v->y : v->x);
    // Floor on both sides of the frame so a one-pixel pan also moves
    // off-screen vertices by one pixel.
    return (pos < 0 ? pos - (FULL_MAP_ONE - 1) : pos) / FULL_MAP_ONE;
}

static inline int FullMap_Unpoint(const FullMapView* v, int p, int vertical) {
    int center = vertical ? 120 : 128;
    return center + ((p - center) * FULL_MAP_ONE -
                     (vertical ? v->y : v->x)) / v->scale;
}

enum { FULL_MAP_W = 256, FULL_MAP_H = 240, FULL_MAP_CLIP_INSET = 1 };

static inline int FullMap_RoomX(int cell, int inverted) {
    return cell * 4 + (inverted ? 1 : 2);
}

static inline int FullMap_RoomY(int cell, int inverted) {
    return cell * 4 + (inverted ? -14 : 3);
}

static inline void FullMap_FollowRoom(FullMapView* v, int cx, int cy) {
    int x = FullMap_Point(v, FullMap_RoomX(cx, v->inverted), 0);
    int y = FullMap_Point(v, FullMap_RoomY(cy, v->inverted), 1);
    int dx = (x < FULL_MAP_CLIP_INSET || x >= FULL_MAP_W - FULL_MAP_CLIP_INSET)
                 ? FULL_MAP_W / 2 - x
                 : 0;
    int dy = (y < FULL_MAP_CLIP_INSET || y >= FULL_MAP_H - FULL_MAP_CLIP_INSET)
                 ? FULL_MAP_H / 2 - y
                 : 0;
    FullMap_Pan(v, dx, dy);
}

extern FullMapView g_FullMapView;
void FullMap_Input(void);

#ifdef PLATFORM_PSYZ
enum { FULL_MAP_TEXTURE, FULL_MAP_PLAYER, FULL_MAP_WARP, FULL_MAP_QUADS };
void FullMap_AddQuad(OT_TYPE* ot, POLY_GT4* quad, int slot);
bool FullMap_IsTexture(const Primitive* prim);
#endif

#endif
