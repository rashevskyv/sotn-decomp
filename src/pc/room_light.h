// SPDX-License-Identifier: AGPL-3.0-or-later
// Candle light: the maths of the approved mock-up
// (research/web/lighting/index.html) and the table of light sources. No GL and
// no game headers, so room_light_test.c can check it.
#ifndef ROOM_LIGHT_H
#define ROOM_LIGHT_H

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

enum { LIGHT_MAX = 16, LIGHT_CELLS = 80, LIGHT_CELL = 4, LIGHT_REACH = 160 };
// fires that move: attacks and magic; the shader arrays hold LIGHT_ALL
enum {
    FIRE_MAX = 6,
    FIRE_JOIN = 40,
    FIRE_FLICKER = 20,
    LIGHT_ALL = LIGHT_MAX + FIRE_MAX
};

enum {
    LIGHT_CANDLE,
    LIGHT_TORCH,
    LIGHT_LAMP,
    LIGHT_BRAZIER,
    LIGHT_TALL,
    LIGHT_STICK,
    LIGHT_TRIPLE,
    LIGHT_CANDELABRA,
    LIGHT_LANTERN,
    LIGHT_KINDS
};

// stage = g_StageId, type = params >> 12, dx/dy = flame from the entity
// position
typedef struct {
    unsigned char stage, type, kind;
    signed char dx, dy;
    float col[3];
} LightSource;

// a room with a light: map cell of g_Tilemap.left/top & 63
typedef struct {
    unsigned char stage, left, top;
} LightRoom;

#include "room_light_table.h"

// the sliders of the mock-up, 0..150; radius in px
typedef struct {
    float strength, radius, warm, sway, flicker;
} LightKind;

#ifndef PLATFORM_PSYZ
// for room_light_test.c; the game has them in data/light/light.txt
static const LightKind s_LightKinds[LIGHT_KINDS] = {
    {80, 73, 18, 8, 40},  {85, 73, 18, 8, 43},    {80, 85, 30, 3, 15},
    {95, 85, 30, 10, 50}, {105, 100, 30, 10, 50}, {70, 60, 18, 8, 45},
    {75, 70, 20, 7, 40},  {85, 80, 20, 7, 40},    {85, 80, 18, 3, 15},
};
#endif

// one light of one frame, room px
typedef struct {
    float x, y, k, radius, col[3], sway[3];
    int layer;
} LightNow;

static inline const LightSource* Light_Find(int stage, int type) {
    for (size_t i = 0; i < sizeof(s_LightSources) / sizeof(*s_LightSources);
         i++) {
        if (s_LightSources[i].stage == stage &&
            s_LightSources[i].type == type) {
            return &s_LightSources[i];
        }
    }
    return NULL;
}

static inline bool Light_RoomLit(int stage, int left, int top) {
    for (size_t i = 0; i < sizeof(s_LightRooms) / sizeof(*s_LightRooms); i++) {
        if (s_LightRooms[i].stage == stage && s_LightRooms[i].left == left &&
            s_LightRooms[i].top == top) {
            return true;
        }
    }
    return false;
}

static inline double Light_Hash(double n) {
    const double v = sin(n * 127.1) * 43758.5453;
    return v - floor(v);
}

static inline double Light_Noise(double x) { // value noise, -1..1
    const double i = floor(x), t = x - i, a = Light_Hash(i);
    return (a + (Light_Hash(i + 1) - a) * t * t * (3 - 2 * t)) * 2 - 1;
}

static inline double Light_Waver(double t, double rate, double seed) {
    return .7 * Light_Noise(t * rate + seed) +
           .3 * Light_Noise(t * rate * 2.7 + seed * 3.1);
}

// flame() of the mock-up: light i of the room at time t. Sets x, y, k (the
// flicker alone: the caller applies fade and strength), radius and sway.
static inline void Light_Flame(
    float fx, float fy, int i, const LightKind* kind, double t, LightNow* out) {
    const double a = kind->flicker / 100.0, b = kind->sway / 100.0;
    const double p = i * 2.399;
    // LEAN 2, HEIGHT 1, DRIFT 6, GUST 200
    const double x = b * (.6 * Light_Waver(t - fx / 200.0, 1.8, 10) +
                          .6 * Light_Waver(t, 2.8, p + 20));
    const double y = b * Light_Waver(t, 3.1, p + 50);
    const double z = b * Light_Waver(t, 2.4, p + 90);
    const double slow = .5 * sin(t * 1.7 + p) + .3 * sin(t * 4.3 + p * 2.1) +
                        .2 * sin(t * 7.9 + p * 3.7);
    const double dip = fmax(0, Light_Noise(t * 8 + p * 13) - .4) / .6;

    out->k = (float)(1 + a * (.38 * slow + .2 * Light_Noise(t * 11 + p * 5) -
                              .15 * dip));
    out->x = (float)(fx + 6 * x);
    out->y = (float)(fy + 6 * y);
    out->radius = kind->radius;
    out->sway[0] = (float)(2 * x);
    out->sway[1] = (float)(2 * y);
    out->sway[2] = (float)fmax(.3, 1 + z);
}

// something that burns in this frame; room px, size = half its width
typedef struct {
    float x, y, size;
    int hue;
    float faded; // 0: full light, 1: none (sparks that go out)
    float reach; // px more of light: sparks fly apart
    bool burst;  // of an explosion: it rises, also into stone
} FireSource;

// a fire that the picture shows; k 0..1 comes and goes, 0: free
typedef struct {
    float x, y, size, k;
    int hue;
    float faded; // of the brightest of its sources
    float reach; // the widest of its sources
    bool burst;  // all of its sources are
} Fire;

// One light for sparks that fly out of x, y and now are `out` px from there.
// It reaches past them; its size stays small, so no flame shows where none is.
static inline FireSource Spark_Source(
    float x, float y, int hue, float out, float bright) {
    return (FireSource){x, y, 12, hue, 1 - bright * fmaxf(1 - out / 240, 0),
                        1.5f * out};
}

// a big fire is as strong as the brightest candle and a half
static inline float Fire_Power(float size) {
    return fminf(.7f + size / 32, 1.5f);
}

// Near sources are one fire: a breath of ten sparks is one light. A fire runs
// after its sources, so a spark that dies does not make it jump.
static inline void Fire_Step(
    Fire fire[FIRE_MAX], const FireSource* src, int n) {
    enum { GROUPS = 16 }; // ponytail: more groups than this give no light
    struct {
        float x, y, area, faded, reach;
        int hue;
        bool used, burst;
    } g[GROUPS];
    int groups = 0;

    for (int i = 0; i < n; i++) {
        const float area = src[i].size * src[i].size;
        int k = 0;

        while (k < groups &&
               (g[k].hue != src[i].hue ||
                hypotf(g[k].x - src[i].x, g[k].y - src[i].y) > FIRE_JOIN)) {
            k++;
        }
        if (k == GROUPS) {
            continue;
        }
        if (k == groups) {
            groups++;
            g[k].x = g[k].y = g[k].area = g[k].reach = 0;
            g[k].faded = 1;
            g[k].hue = src[i].hue;
            g[k].used = false;
            g[k].burst = true;
        }
        g[k].burst &= src[i].burst;
        g[k].area += area;
        g[k].faded = fminf(g[k].faded, src[i].faded);
        g[k].reach = fmaxf(g[k].reach, src[i].reach);
        g[k].x += (src[i].x - g[k].x) * area / g[k].area;
        g[k].y += (src[i].y - g[k].y) * area / g[k].area;
    }
    for (int i = 0; i < FIRE_MAX; i++) {
        Fire* f = &fire[i];
        float best = 48;
        int at = -1;

        for (int k = 0; k < groups && f->k > 0; k++) {
            const float d = hypotf(g[k].x - f->x, g[k].y - f->y);

            if (!g[k].used && g[k].hue == f->hue && d < best) {
                best = d;
                at = k;
            }
        }
        if (at < 0) {
            f->k = fmaxf(f->k - .125f, 0);
            continue;
        }
        g[at].used = true;
        f->x += (g[at].x - f->x) * .5f;
        f->y += (g[at].y - f->y) * .5f;
        f->size += (fminf(sqrtf(g[at].area), 48) - f->size) * .25f;
        f->k = fminf(f->k + .25f, 1);
        f->faded = g[at].faded;
        f->reach = g[at].reach;
        f->burst = g[at].burst;
    }
    // the biggest new ones take the free places
    for (int i = 0; i < FIRE_MAX; i++) {
        int at = -1;

        for (int k = 0; k < groups && fire[i].k <= 0; k++) {
            if (!g[k].used && (at < 0 || g[k].area > g[at].area)) {
                at = k;
            }
        }
        if (at >= 0) {
            g[at].used = true;
            fire[i] = (Fire){g[at].x, g[at].y, fminf(sqrtf(g[at].area), 48),
                             .25f, g[at].hue, g[at].faded,
                             g[at].reach, g[at].burst};
        }
    }
}

// light stops in this collision type (stone_of of bake.py)
static inline bool Light_Stone(unsigned char collision) {
    static const unsigned char open[] = {
        0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x74, 0x75, 0x76, 0x77, 0x79, 0x7A, 0x7B};

    if (collision < 0x80) {
        return (collision & 3) != 0;
    }
    for (size_t i = 0; i < sizeof(open); i++) {
        if (collision == 0x80 + open[i]) {
            return false;
        }
    }
    return true;
}

// One depth texel a tile. All inputs are w * h, row by row, 0 = no:
// fgSolid = Light_Stone, fgTile / bgTile = a tile is drawn there; bgWall =
// the back layer is a wall that scrolls with the room, not a far picture.
// out: 255 front stone, 160 front tile, 64 back wall, 0 sky.
// With front tiles on over 60 % of the open tiles the room is drawn in one
// layer: then the collision alone says what is stone.
static inline void Light_Depth(
    const unsigned char* fgSolid, const unsigned char* fgTile,
    const unsigned char* bgTile, int bgWall, int w, int h, unsigned char* out) {
    int open = 0, drawn = 0;

    for (int i = 0; i < w * h; i++) {
        open += !fgSolid[i];
        drawn += !fgSolid[i] && fgTile[i];
    }
    const bool one = drawn * 5 > open * 3;
    for (int i = 0; i < w * h; i++) {
        const int back = bgWall && bgTile[i] ? 64 : 0;
        if (one) {
            out[i] = fgSolid[i] ? 255 : fgTile[i] ? 64 : back;
        } else {
            out[i] = !fgTile[i] ? back : fgSolid[i] ? 255 : 160;
        }
    }
}

// A plane of a Saturn stage (8 px cells) under the 16 px tile x, y of the
// room: 0 no picture there, 1 in a part of it, 2 in all of it. narrow: the
// plane is in game px, else 320 px of it show where 256 game px do. A cell
// belongs to the tile its centre is in. visible: one byte a character, chars
// of them; a map cell above that draws nothing.
static inline int Light_Cells(
    const unsigned short* map, int w, int h, const unsigned char* visible,
    int chars, int narrow, int x, int y) {
    const int px = narrow ? 16 : 20;
    const int from = (x * px + 3) / 8, to = (x * px + px + 3) / 8;
    int n = 0, all = 0;

    for (int cy = y * 2; cy < y * 2 + 2; cy++) {
        for (int cx = from; cx < to; cx++, all++) {
            const int c = cx < w && cy < h ? map[cy * w + cx] & 0xFFF : chars;

            n += c < chars && visible[c];
        }
    }
    return !n ? 0 : n < all ? 1 : 2;
}

// the light left after len px of stone on its way: all to 4 px in, none from 12
// px (a tile is 16), so a floor lets nothing through and its face is still lit
static inline unsigned char Light_Left(float len) {
    return (unsigned char)(255 * fminf(fmaxf((12 - len) / 8, 0), 1) + .5f);
}

// the first cell of a map that reaches reach px, a cell to spare
static inline int Light_First(int reach) {
    const int lo = (LIGHT_REACH - reach) / LIGHT_CELL - 1;
    return lo > 0 ? lo : 0;
}

// A little smoke: the light creeps some px round an edge of stone, never
// through it: 5/8 a cell over the open cells of the circle, three cells far.
static inline void Light_Smoke(
    const unsigned char* stone, int tw, int th, int fx, int fy, int reach,
    unsigned char out[LIGHT_CELLS * LIGHT_CELLS]) {
    const int lo = Light_First(reach), hi = LIGHT_CELLS - 1 - lo;
    const float edge = reach + LIGHT_CELL;
    unsigned char open[LIGHT_CELLS * LIGHT_CELLS] = {0};
    unsigned char was[LIGHT_CELLS * LIGHT_CELLS];

    for (int cy = lo; cy <= hi; cy++) {
        for (int cx = lo; cx <= hi; cx++) {
            const float dx = (cx + .5f) * LIGHT_CELL - LIGHT_REACH;
            const float dy = (cy + .5f) * LIGHT_CELL - LIGHT_REACH;
            const int tx = (int)floorf((fx + dx) / 16);
            const int ty = (int)floorf((fy + dy) / 16);
            open[cy * LIGHT_CELLS + cx] =
                dx * dx + dy * dy <= edge * edge &&
                !(tx >= 0 && ty >= 0 && tx < tw && ty < th &&
                  stone[ty * tw + tx]);
        }
    }
    for (int n = 0; n < 3; n++) {
        for (int i = lo * LIGHT_CELLS; i < (hi + 1) * LIGHT_CELLS; i++) {
            was[i] = open[i] ? out[i] : 0; // stone gives nothing on
        }
        for (int cy = lo + 1; cy < hi; cy++) {
            for (int cx = lo + 1; cx < hi; cx++) {
                const int i = cy * LIGHT_CELLS + cx;
                int best = was[i - 1] > was[i + 1] ? was[i - 1] : was[i + 1];
                best = was[i - LIGHT_CELLS] > best ? was[i - LIGHT_CELLS] : best;
                best = was[i + LIGHT_CELLS] > best ? was[i + LIGHT_CELLS] : best;
                best = best * 5 / 8;
                if (open[i] && best > out[i]) {
                    out[i] = (unsigned char)best;
                }
            }
        }
    }
}

// stone on the way from x0, y0 to x1, y1 (room px; the end counts)
static inline bool Light_Crosses(
    const unsigned char* stone, int tw, int th, int x0, int y0, int x1, int y1) {
    const int dx = x1 - x0, dy = y1 - y0;
    const int w = dx < 0 ? -dx : dx, h = dy < 0 ? -dy : dy;
    const int n = (w > h ? w : h) / 4 + 1;

    for (int i = 1; i <= n; i++) {
        const int x = x0 + dx * i / n, y = y0 + dy * i / n;

        if (x >= 0 && y >= 0 && x < tw * 16 && y < th * 16 &&
            stone[y / 16 * tw + x / 16]) {
            return true;
        }
    }
    return false;
}

// visibility() of the mock-up for one flame at room px fx, fy: 80 x 80 cells of
// 4 px, out to reach px. Stone stops the light (Light_Left). stone: one byte a
// tile. wall: a flame whose centre is in stone is set in it, so the stone round
// it does not count (a candle, a door). Light_Smoke comes after.
// ponytail: one walk to each border cell instead of one to each cell; a cell
// takes the last sample in it, so shadow edges differ by a few px.
static inline void Light_Vis(
    const unsigned char* stone, int tw, int th, int fx, int fy, int reach,
    bool wall, unsigned char out[LIGHT_CELLS * LIGHT_CELLS]) {
    const int lo = Light_First(reach), hi = LIGHT_CELLS - 1 - lo;
    const int ftx = (int)floor(fx / 16.0), fty = (int)floor(fy / 16.0);
    const bool inWall =
        wall && ftx >= 0 && fty >= 0 && ftx < tw && fty < th && stone[fty * tw + ftx];

    memset(out, 0, LIGHT_CELLS * LIGHT_CELLS);
    for (int cy = lo; cy <= hi; cy++) {
        const bool row = cy == lo || cy == hi;
        for (int cx = lo; cx <= hi; cx += row ? 1 : hi - lo) {
            const float dx = (cx + .5f) * LIGHT_CELL - LIGHT_REACH;
            const float dy = (cy + .5f) * LIGHT_CELL - LIGHT_REACH;
            const float dist = sqrtf(dx * dx + dy * dy);
            const int steps = (int)ceilf(dist / 2);
            const float part = dist / steps;
            float len = 0;
            unsigned char value = 255;
            for (int k = 0; k < steps; k++) {
                const float f = (k + .5f) / steps;
                const float x = dx * f, y = dy * f;
                const int gx = (int)((x + LIGHT_REACH) / LIGHT_CELL);
                const int gy = (int)((y + LIGHT_REACH) / LIGHT_CELL);
                const int tx = (int)floorf((fx + x) / 16);
                const int ty = (int)floorf((fy + y) / 16);
                if (len < 12 && tx >= 0 && ty >= 0 && tx < tw && ty < th &&
                    stone[ty * tw + tx] &&
                    !(inWall && tx >= ftx - 1 && tx <= ftx + 1 &&
                      ty >= fty - 1 && ty <= fty + 1)) {
                    len += part;
                    value = Light_Left(len);
                }
                // as the mock-up: cells past the largest radius stay 0
                const float ex = (gx + .5f) * LIGHT_CELL - LIGHT_REACH;
                const float ey = (gy + .5f) * LIGHT_CELL - LIGHT_REACH;
                const float edge = reach + LIGHT_CELL;
                if (ex * ex + ey * ey <= edge * edge) {
                    out[gy * LIGHT_CELLS + gx] = value;
                }
            }
        }
    }
    Light_Smoke(stone, tw, th, fx, fy, reach, out);
}

// C copies of the GLSL of the mock-up, for the test.

// 8 steps a channel, ordered dither fixed to room px x, y. Zero stays zero.
// The shader also clamps at 31 steps to fit 8 bits; one light stays below.
static inline void Light_Steps8(const float v[3], int x, int y, float out[3]) {
    static const unsigned char bayer[16] = {
        0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    const float d = (bayer[(y & 3) * 4 + (x & 3)] + .5f) / 16;

    for (int i = 0; i < 3; i++) {
        out[i] = floorf(v[i] * 8 + d) / 8;
    }
}

// a pixel that the light changed is cut to 15 bit colour; else it stays
static inline void Light_Cut15(
    const float v[3], const float orig[3], float out[3]) {
    const float same = .5f / 255;
    const bool keep =
        fabsf(v[0] - orig[0]) < same && fabsf(v[1] - orig[1]) < same &&
        fabsf(v[2] - orig[2]) < same;

    for (int i = 0; i < 3; i++) {
        const float k =
            fminf(floorf(fminf(fmaxf(v[i], 0), 1) * 255 / 8 + .5f), 31);
        out[i] = keep ? v[i] : (k * 8 + floorf(k / 4)) / 255;
    }
}

// albedo c under the ambient light plus the candles; dif and spc after steps8
static inline void Light_Up(
    const float c[3], const float amb[3], const float dif[3],
    const float spc[3], const float extra[3], float out[3]) {
    const float knee = .7f; // above it the added light never reaches 1
    const float lum = c[0] * .3f + c[1] * .59f + c[2] * .11f;

    for (int i = 0; i < 3; i++) {
        const float base = c[i] * amb[i];
        float add = c[i] * dif[i] + spc[i] * (.25f + lum) + extra[i];
        if (add >= knee) {
            add = knee + (1 - knee) * (1 - expf(-(add - knee) / (1 - knee)));
        }
        out[i] = base + add - base * fminf(add, 1);
    }
}

#ifdef PLATFORM_PSYZ
extern int g_RoomLight;
bool RoomLight_Wanted(void); // g_RoomLight; the only test when off
void RoomLight_Warm(void);   // at the game's start: programs and textures
bool RoomLight_Front(int order, int flags); // draw the front tiles early
void RoomLight_Add(void* ot);               // once a frame, before the tiles
// the lights of this frame whose circle comes within reach of x, y (room px),
// for what draws after the light pass: x, y, strength, radius; colour. Returns
// how many, at most max
int RoomLight_Near(float x, float y, float reach, float (*light)[4],
                   float (*col)[3], int max);
bool RoomLight_On(void);                    // the last frame has the light
// Alucard's picture of this frame, for his relief by parts; after RoomLight_Add
void RoomLight_Hero(const unsigned char* sprite, int x, int y, bool left);
#endif

#endif
