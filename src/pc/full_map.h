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
    return (FullMap_Base(p, center, v->scale) + (vertical ? v->y : v->x)) /
           FULL_MAP_ONE;
}

static inline int FullMap_Unpoint(const FullMapView* v, int p, int vertical) {
    int center = vertical ? 120 : 128;
    return center + ((p - center) * FULL_MAP_ONE -
                     (vertical ? v->y : v->x)) / v->scale;
}

// Clip a textured axis, including the inverted castle's reversed axes.
static inline int FullMap_ClipAxis(int* a, int* b, int* u, int* v, int limit) {
    int aa = *a, bb = *b, uu = *u, vv = *v;
    if ((aa < 0 && bb < 0) || (aa > limit && bb > limit) || aa == bb) {
        return 0;
    }
    *a = FullMap_ClampInt(aa, 0, limit);
    *b = FullMap_ClampInt(bb, 0, limit);
    *u = uu + (vv - uu) * (*a - aa) / (bb - aa);
    *v = uu + (vv - uu) * (*b - aa) / (bb - aa);
    return *a != *b;
}

extern FullMapView g_FullMapView;
void FullMap_Input(void);
void FullMap_ApplyPrimitive(void);

#endif
