// SPDX-License-Identifier: AGPL-3.0-or-later
// The developer castle map (docs/CASTLEMAP.md): the logic with no game
// state, tested on the host by castle_map_test.c. The map itself is the
// teleport map of the port menu (port_menu.c, PAGE_MAP) in its dev mode.
#ifndef CASTLE_MAP_H
#define CASTLE_MAP_H
#include <stdlib.h>
#include <string.h>

enum { CM_NONE, CM_SAVE, CM_LOADING, CM_REDIRECT };
// a pair of the stitch scan: merges, merges once its boss is beaten, does
// not merge (a wall, the entity lists); LISTED: a built-in pair
enum { CM_PAIR_OK, CM_PAIR_BOSS, CM_PAIR_BLOCKED, CM_PAIR_LISTED };
enum { CM_FILL_NEAR = 1, CM_FILL_SEAMLESS };

// stage: the stage module, "no1", "rno4", "no0_sat"; the rest in map cells
typedef struct {
    const char* stage;
    unsigned char l, t, r, b, kind;
} CmKindRow;
typedef struct {
    const char* stage;
    unsigned char x, y0, y1, cls; // the seam is the left edge of column x
} CmSeamRow;
typedef struct {
    const char* stage;
    unsigned char x, side, row, cls; // side 0: the left edge of cell x
} CmFillRow;

#include "castle_map_table.h"

#define CM_LEN(a) ((int)(sizeof(a) / sizeof(*(a))))

static inline int CastleMap_Lower(int c) {
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

// a and b are the same name, upper or lower case
static inline int CastleMap_NameEq(const char* a, const char* b) {
    for (; *a && CastleMap_Lower(*a) == CastleMap_Lower(*b); a++, b++) {
    }
    return !*a && !*b;
}

// "no1 10": a stage name (1 to 7 letters and digits, a letter first), spaces,
// a room number 0..255. 1: name and room are set.
static inline int CastleMap_ParseGoto(const char* s, char name[8], int* room) {
    int n = 0, v = 0, digits = 0;
    for (; *s == ' '; s++) {
    }
    if (CastleMap_Lower(*s) < 'a' || CastleMap_Lower(*s) > 'z') {
        return 0;
    }
    for (; (CastleMap_Lower(*s) >= 'a' && CastleMap_Lower(*s) <= 'z') ||
           (*s >= '0' && *s <= '9');
         s++) {
        if (n == 7) {
            return 0;
        }
        name[n++] = *s;
    }
    name[n] = 0;
    if (*s != ' ') {
        return 0;
    }
    for (; *s == ' '; s++) {
    }
    for (; *s >= '0' && *s <= '9' && digits < 3; s++, digits++) {
        v = v * 10 + *s - '0';
    }
    for (; *s == ' '; s++) {
    }
    if (!digits || *s || v > 255) {
        return 0;
    }
    *room = v;
    return 1;
}

// The rows of module `label` describe stage `stage` (the game's name, "NO0")
// now: the "_sat" module when the Saturn files are installed (sat) and the
// stage has one, else the plain one.
static inline int CastleMap_LabelIs(const char* label, const char* stage,
                                    int sat) {
    size_t n = strlen(stage);
    int i, sat_label, has_sat = 0;
    char base[16];
    if (n >= sizeof(base) || strlen(label) < n) {
        return 0;
    }
    memcpy(base, label, n);
    base[n] = 0;
    if (!CastleMap_NameEq(base, stage)) {
        return 0;
    }
    if (!label[n]) {
        sat_label = 0;
    } else if (!strcmp(label + n, "_sat")) {
        sat_label = 1;
    } else {
        return 0;
    }
    for (i = 0; i < CM_LEN(g_CmSatStages); i++) {
        has_sat |= CastleMap_NameEq(g_CmSatStages[i], stage);
    }
    return sat_label == (sat && has_sat);
}

// CM_SAVE, CM_LOADING or CM_REDIRECT for map cell (cx, cy) of a stage
static inline int CastleMap_Kind(const char* stage, int sat, int cx, int cy) {
    int i;
    for (i = 0; i < CM_LEN(g_CmKinds); i++) {
        const CmKindRow* k = &g_CmKinds[i];
        if (cx >= k->l && cx <= k->r && cy >= k->t && cy <= k->b &&
            CastleMap_LabelIs(k->stage, stage, sat)) {
            return k->kind;
        }
    }
    return CM_NONE;
}

// The colour of a stage on the map: a stage and its inverted twin share one.
// Stage ids: include/game.h (0x41 NO3) and src/pc/pc.h (0x4C.. Saturn).
// The last entry (CM_COLORS) is the grey of a loading room of any stage.
#define CM_COLORS 20
static const unsigned char g_CmPalette[CM_COLORS + 1][3] = {
    {230, 110, 110}, {110, 170, 240}, {240, 200, 90},  {150, 110, 200},
    {240, 140, 60},  {150, 120, 90},  {120, 220, 220}, {110, 200, 120},
    {190, 60, 60},   {70, 130, 220},  {220, 90, 170},  {200, 200, 210},
    {120, 230, 90},  {210, 160, 240}, {255, 220, 0},   {60, 170, 110},
    {40, 200, 160},  {170, 90, 90},   {255, 180, 200}, {140, 140, 140},
    {80, 80, 80},
};
static inline int CastleMap_ColorIndex(int stage) {
    int low = stage & 0x1F;
    return stage == 0x41                     ? 15
           : (stage & 0x40) && low == 0x0C   ? 16
           : (stage & 0x40) && low == 0x0D   ? 17
           : (stage & 0x40) && low == 0x0E   ? 18
           : !(stage & 0x40) && low <= 0x0E ? low
                                             : 19;
}

// The spot nearest to (sx, sy) (straight line) that ok() takes, on a grid of
// `step` px out to maxr each way. Of two spots as near, the one in the nearer
// column wins, then the lower one. 1: (*ox, *oy) is set.
typedef int (*CmSpot)(void* ctx, int x, int y);
static inline int CastleMap_FindSpot(CmSpot ok, void* ctx, int sx, int sy,
                                     int step, int maxr, int* ox, int* oy) {
    int ax, ay, dx, dy, best = -1;
    // columns and rows from the middle out (0, +step, -step, ...): a nearer
    // spot is found early and the rest is skipped by its distance
    for (ax = 0; ax <= maxr; ax += step) {
        for (dx = ax; dx >= -ax; dx -= ax ? 2 * ax : 1) {
            for (ay = 0; ay <= maxr; ay += step) {
                for (dy = ay; dy >= -ay; dy -= ay ? 2 * ay : 1) {
                    int d = dx * dx + dy * dy;
                    if ((best < 0 || d < best) && ok(ctx, sx + dx, sy + dy)) {
                        best = d;
                        *ox = sx + dx;
                        *oy = sy + dy;
                    }
                }
            }
        }
    }
    return best >= 0;
}

// The effect bits of a pixel (the Collider effects of game.h, cheats.c asserts
// it): fx(ctx, x, y) of a room pixel.
enum { CM_FX_SOLID = 1, CM_FX_WATER = 1 << 3, CM_FX_HURT = 1 << 5 };

// The body at (x, y) is out of the walls and the water: head, centre and legs,
// 6 px to each side (the wall sensors of every hero are 7 px out), no solid
// pixel; the centre column has no water either.
static inline int CastleMap_BodyFree(CmSpot fx, void* ctx, int x, int y) {
    int dx, dy;
    for (dx = -6; dx <= 6; dx += 6) {
        for (dy = -16; dy <= 16; dy += 16) {
            int e = fx(ctx, x + dx, y + dy);
            if ((e & CM_FX_SOLID) || (!dx && (e & CM_FX_WATER))) {
                return 0;
            }
        }
    }
    return 1;
}

// A standing spot: the body free, the feet (y + 25, the floor sensors of
// g_SensorsFloorDefault) in the air and the floor at most 8 px under them, so
// the hero lands in a few frames, and the floor is not spikes. fx: the effect
// bits of a pixel; inside: the spot starts no room exit.
typedef struct {
    CmSpot fx, inside;
    void* ctx;
} CmStand;
static inline int CastleMap_StandOk(void* stand, int x, int y) {
    const CmStand* s = stand;
    return s->inside(s->ctx, x, y) && CastleMap_BodyFree(s->fx, s->ctx, x, y) &&
           !(s->fx(s->ctx, x, y + 25) & CM_FX_SOLID) &&
           (s->fx(s->ctx, x, y + 33) & CM_FX_SOLID) &&
           !(s->fx(s->ctx, x, y + 33) & CM_FX_HURT);
}

// The character a key types in the room prompt of the map: SDL scancodes
// (SDL_SCANCODE_A..Z 4..29, 1..9 30..38, 0 39, space 44), 0: not a character.
static inline int CastleMap_ScanChar(int scancode) {
    if (scancode >= 4 && scancode <= 29) {
        return 'a' + scancode - 4;
    }
    if (scancode >= 30 && scancode <= 38) {
        return '1' + scancode - 30;
    }
    return scancode == 39 ? '0' : scancode == 44 ? ' ' : 0;
}

#endif
