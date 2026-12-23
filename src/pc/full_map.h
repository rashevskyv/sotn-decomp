// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SOTN_FULL_MAP_H
#define SOTN_FULL_MAP_H

enum {
    FULL_MAP_ONE = 1, FULL_MAP_MAX = 3,
    FULL_MAP_W = 256, FULL_MAP_H = 240, FULL_MAP_CLIP_INSET = 1,
    FULL_MAP_TEXELS = 256,
};

typedef struct FullMapBounds {
    int left, top, right, bottom;
} FullMapBounds;

typedef struct FullMapView {
    int scale, x, y, inverted; // offsets are in source texels
    int remainderX, remainderY;
    FullMapBounds bounds; // unscaled frame coordinates, exclusive right/bottom
} FullMapView;

static inline int FullMap_ClampInt(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

static inline int FullMap_Floor(int n, int d) {
    return (n < 0 ? n - (d - 1) : n) / d;
}

static inline void FullMap_Reset(FullMapView* v, int inverted) {
    *v = (FullMapView){
        .scale = FULL_MAP_ONE, .inverted = inverted,
        .bounds = {0, inverted ? -15 : 1, 256, inverted ? 241 : 257},
    };
}

// The map page is 4 bpp. An empty page keeps the default bounds.
static inline void FullMap_SetBounds(FullMapView* v, const unsigned char* page) {
    int left = FULL_MAP_TEXELS, top = FULL_MAP_TEXELS, right = 0, bottom = 0;
    for (int y = 0; y < FULL_MAP_TEXELS; y++) {
        for (int x = 0; x < FULL_MAP_TEXELS; x++) {
            int pair = page[(y * FULL_MAP_TEXELS + x) / 2];
            if ((pair >> (4 * (x & 1)) & 15) == 0) {
                continue;
            }
            if (x < left) {
                left = x;
            }
            if (x >= right) {
                right = x + 1;
            }
            if (y < top) {
                top = y;
            }
            bottom = y + 1;
        }
    }
    if (right > left) {
        v->bounds = v->inverted
                        ? (FullMapBounds){256 - right, 241 - bottom,
                                          256 - left, 241 - top}
                        : (FullMapBounds){left, top + 1, right, bottom + 1};
    }
}

// If the revealed span fits, keep it inside the view. Otherwise keep the
// view inside that span. Rounding the limits keeps pan on the texel grid.
static inline int FullMap_ClampAxis(int offset, int first, int last,
                                    int extent, int scale) {
    int start = FULL_MAP_CLIP_INSET, end = extent - FULL_MAP_CLIP_INSET;
    int a = start - first * scale, b = end - last * scale;
    int lo = a < b ? a : b, hi = a < b ? b : a;
    int minOffset = -FullMap_Floor(-lo, scale);
    int maxOffset = FullMap_Floor(hi, scale);
    if (maxOffset < minOffset) {
        return maxOffset;
    }
    return FullMap_ClampInt(offset, minOffset, maxOffset);
}

static inline void FullMap_Clamp(FullMapView* v) {
    v->x = FullMap_ClampAxis(v->x, v->bounds.left, v->bounds.right,
                            FULL_MAP_W, v->scale);
    v->y = FullMap_ClampAxis(v->y, v->bounds.top, v->bounds.bottom,
                            FULL_MAP_H, v->scale);
}

static inline void FullMap_Pan(FullMapView* v, int dx, int dy) {
    if (v->scale == FULL_MAP_ONE) {
        return;
    }
    dx += v->remainderX;
    dy += v->remainderY;
    v->x += dx / v->scale;
    v->y += dy / v->scale;
    v->remainderX = dx % v->scale;
    v->remainderY = dy % v->scale;
    FullMap_Clamp(v);
}

static inline int FullMap_Point(const FullMapView* v, int p, int vertical) {
    return (p + (vertical ? v->y : v->x)) * v->scale;
}

static inline int FullMap_Unpoint(const FullMapView* v, int p, int vertical) {
    return FullMap_Floor(p, v->scale) - (vertical ? v->y : v->x);
}

static inline int FullMap_ZoomAnchor(
    int first, int last, int offset, int scale, int extent) {
    first = FullMap_ClampInt((first + offset) * scale, 0, extent);
    last = FullMap_ClampInt((last + offset) * scale, 0, extent);
    return (first + last) / 2;
}

static inline void FullMap_Zoom(FullMapView* v, int direction) {
    int old = v->scale;
    int next = FullMap_ClampInt(old + direction, FULL_MAP_ONE, FULL_MAP_MAX);
    if (next == old) {
        return;
    }
    if (next == FULL_MAP_ONE) {
        v->x = v->y = 0;
    } else {
        int ax = FullMap_ZoomAnchor(
            v->bounds.left, v->bounds.right, v->x, old, FULL_MAP_W);
        int ay = FullMap_ZoomAnchor(
            v->bounds.top, v->bounds.bottom, v->y, old, FULL_MAP_H);
        v->x += (ax + next / 2) / next - (ax + old / 2) / old;
        v->y += (ay + next / 2) / next - (ay + old / 2) / old;
    }
    v->scale = next;
    v->remainderX = v->remainderY = 0;
    if (next != FULL_MAP_ONE) {
        FullMap_Clamp(v);
    }
}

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

// The D-pad jump between places on the map (warp portals, hints). cell: n
// cells x, y; (ux, uy): the arrow, one of them 0. The nearest cell in that
// direction, first among those whose main axis is the arrow's, else any on
// that side; -1: none. A cell at (cx, cy) is on no side.
static inline int FullMap_Jump(
    const short (*cell)[2], int n, int cx, int cy, int ux, int uy) {
    int best = -1, bestd = 0;
    for (int pass = 0; pass < 2 && best < 0; pass++) {
        for (int i = 0; i < n; i++) {
            int dx = cell[i][0] - cx, dy = cell[i][1] - cy;
            int d = dx * ux + dy * uy, p = ux ? dy : dx;
            int dist = dx * dx + dy * dy;
            if (d <= 0 || (pass == 0 && p * p > d * d)) {
                continue;
            }
            if (best < 0 || dist < bestd) {
                best = i, bestd = dist;
            }
        }
    }
    return best;
}

// The arrows of those jumps: a new press, then a repeat after 24 frames every
// 8. now: the arrow bits held. A zeroed state ignores arrows until all are
// released (the press that opened the map).
typedef struct FullMapArrows {
    unsigned prev;
    int held, armed;
} FullMapArrows;

static inline unsigned FullMap_Arrows(FullMapArrows* a, unsigned now) {
    if (!a->armed) {
        a->prev = now;
        a->held = 0;
        a->armed = now == 0;
        return 0;
    }
    unsigned hit = now & ~a->prev;
    a->held = now && now == a->prev ? a->held + 1 : 0;
    if (a->held >= 24 && (a->held - 24) % 8 == 0) {
        hit = now;
    }
    a->prev = now;
    return hit;
}

extern FullMapView g_FullMapView;
void FullMap_Input(void);

#ifdef PLATFORM_PSYZ
bool FullMap_FadeIdle(void);
int FullMap_Opacity(void); // of the map on the screen now, 0..0x40
enum { FULL_MAP_TEXTURE, FULL_MAP_PLAYER, FULL_MAP_WARP, FULL_MAP_QUADS };
void FullMap_AddQuad(OT_TYPE* ot, POLY_GT4* quad, int slot);
bool FullMap_IsTexture(const Primitive* prim);
#endif

#endif
