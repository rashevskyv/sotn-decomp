// SPDX-License-Identifier: AGPL-3.0-or-later
// Side fog of rooms one map cell wide: textures and smoke puffs of the
// approved mock-up (research/web/castle_canvas/fog_gl.js, fog.html), and the
// fog out of the doors of wider rooms (fog_doors.html). No GL and no game
// headers, so room_fog_test.c can check the maths.
#ifndef ROOM_FOG_H
#define ROOM_FOG_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define FOG_STRIP 56
#define FOG_PUFFS 72
#define FOG_REACH 19.0f // uReach of room_fog_glsl.h

// seed = random(seed) of the mock-up; its value is seed / FOG_RAND
#define FOG_RAND 2147483647
static inline double RoomFog_Random(uint32_t* seed) {
    *seed = (uint32_t)((uint64_t)*seed * 48271 % FOG_RAND);
    return *seed / (double)FOG_RAND;
}

// uNoise, RGBA8
static inline void RoomFog_Noise(unsigned char out[256 * 256 * 4]) {
    uint32_t seed = 97;

    for (int i = 0; i < 256 * 256 * 4; i++) {
        out[i] = (unsigned char)(RoomFog_Random(&seed) * 256);
    }
}

// value noise that repeats, `cells` across 64 px; g: cells * cells values
static inline double RoomFog_Tile(const double* g, int cells, int x, int y) {
    double u = (x & 63) / 64.0 * cells, v = (y & 63) / 64.0 * cells;
    int i = (int)u, j = (int)v, k = (i + 1) % cells, l = (j + 1) % cells;
    double a = u - i, b = v - j;

    a = a * a * (3 - 2 * a);
    b = b * b * (3 - 2 * b);
    j %= cells;
    return (g[j * cells + i] * (1 - a) + g[j * cells + k] * a) * (1 - b) +
           (g[l * cells + i] * (1 - a) + g[l * cells + k] * a) * b;
}

// uBalls: four round smoke balls of 64 px side by side, 16 levels. One byte a
// texel (the red channel of the mock-up).
static inline void RoomFog_Balls(unsigned char out[256 * 64]) {
    static const int cells[3] = {5, 10, 20};
    uint32_t seed = 41;

    for (int ball = 0; ball < 4; ball++) {
        double g[3][20 * 20];

        for (int o = 0; o < 3; o++) {
            for (int i = 0; i < cells[o] * cells[o]; i++) {
                g[o][i] = RoomFog_Random(&seed);
            }
        }
#define FOG_N(x, y)                                                            \
    ((RoomFog_Tile(g[0], 5, x, y) + RoomFog_Tile(g[1], 10, x, y) * .55 +       \
      RoomFog_Tile(g[2], 20, x, y) * .3025) /                                  \
     1.8525)
        for (int y = 0; y < 64; y++) {
            for (int x = 0; x < 64; x++) {
                double dist = hypot(x - 31.5, y - 31.5), v = 0;

                if (dist < 31) {
                    double edge =
                        (1 - dist / 31 - (FOG_N(x, y) - .5) * .95) * 1.7;

                    edge = edge < 0 ? 0 : edge > 1 ? 1 : edge;
                    v = edge * (.55 + FOG_N(x + 7, y + 13) * .7);
                    v = floor((v > 1 ? 1 : v) * 15 + .5) * 17;
                }
                out[y * 256 + ball * 64 + x] = (unsigned char)v;
            }
        }
#undef FOG_N
    }
}

// uGround, groundOf() of fog.html. solid: w * h bytes, not 0 is a wall. out: a
// free tile says how far the ground is below it (128 + tiles between, 255:
// none), a solid one how deep it is in its block (128 - depth).
static inline void RoomFog_Ground(
    const unsigned char* solid, int w, int h, unsigned char* out) {
    for (int x = 0; x < w; x++) {
        for (int y = 0, depth = 0; y < h; y++) {
            depth = solid[y * w + x] ? depth + 1 : 0;
            if (depth) {
                out[y * w + x] = depth < 127 ? 128 - depth : 1;
            }
        }
        for (int y = h - 1, below = -1; y >= 0; y--) { // tiles to the ground
            if (solid[y * w + x]) {
                below = 0;
                continue;
            }
            out[y * w + x] =
                below < 0 ? 255 : 128 + (below < 126 ? below : 126);
            if (below >= 0) {
                below++;
            }
        }
    }
}

// uPuff: the smoke sprites of this frame, so no pixel works them out. Puff
// i < 36 is sprite i of the left side, the rest are the right side.
// out: floor(cx), floor(cy), what a weak puff loses, its gain. noise: the
// texture of RoomFog_Noise. left, right: uLR. cam_y: uCam.y, the world y of
// canvas row 0. cx, cy are canvas px.
// rows: the height of the picture
static inline void RoomFog_Puffs(
    const unsigned char* noise, float time, float left, float right,
    float cam_y, int rows, float out[FOG_PUFFS][4]) {
    // a sprite of 128 px leaves the picture whole before it comes back at the
    // other end; 368: the game's 240 rows, a few more do not show it
    const float span = rows > 256 ? rows + 128 : 368;

    for (int n = 0; n < FOG_PUFFS; n++) {
        int i = n % 36, side = n / 36, guest = i < 15;
        int big = guest ? i < 7 : i >= 29; // twice the size
        const unsigned char* h = noise + (31 * 256 + i * 2 + side) * 4;
        float hr = h[0] / 255.0f, hg = h[1] / 255.0f, hb = h[2] / 255.0f,
              ha = h[3] / 255.0f;
        float t = time / (guest ? 17 + 9 * ha : 9 + 6 * ha) + hb;
        float life = t - floorf(t);
        // a new place for every life
        const unsigned char* again =
            noise + ((40 + (int)floorf(t) % 200) * 256 + i * 2 + side) * 4;
        float third = i * .618034f;
        float out1 =
            guest ? 26 - life *
                             (FOG_REACH * (.45f + .6f * again[0] / 255.0f) + 26)
            : big ? 58 + 34 * hr
                  : -4 + 84 * (third - floorf(third));
        float cx = (side ? right + out1 : left - out1) +
                   sinf(time * .35f + hg * 6.28f) * 6;
        float cy = (guest ? again[1] / 255.0f * span - life * 14
                          : i * 47 + hg * 30 - time * (3 + 4 * hr)) -
                   cam_y;
        float env = sinf(life * 3.14159f);
        float s = env / .5f;

        s = s < 0 ? 0 : s > 1 ? 1 : s;
        out[n][0] = floorf(cx);
        out[n][1] = floorf(cy - span * floorf(cy / span) - 64);
        out[n][2] = .5f * (1 - env);
        out[n][3] = s * s * (3 - 2 * s) * (big ? .7f : 1) * (guest ? .85f : 1);
    }
}

#define FOG_BANDS 24 // uMask of room_fog_glsl.h

// uMask: the puffs that smoke() tests in each band of rows: left i < 15, left
// i - 15, then the right side the same way. A puff that gains nothing is in no
// band. Returns uShift: row >> shift is the band. h: rows of the picture
static inline int RoomFog_Masks(
    const float puff[FOG_PUFFS][4], int h, uint32_t mask[FOG_BANDS][4]) {
    int shift = 4;

    while ((h - 1) >> shift >= FOG_BANDS) {
        shift++;
    }
    for (int b = 0; b < FOG_BANDS; b++) {
        mask[b][0] = mask[b][1] = mask[b][2] = mask[b][3] = 0;
    }
    for (int n = 0; n < FOG_PUFFS; n++) {
        const int i = n % 36, guest = i < 15;
        // the rows where c.y of the shader is in the sprite
        const int half = (guest ? i < 7 : i >= 29) ? 64 : 32;
        const int y = (int)puff[n][1];
        const int y0 = y - half > 0 ? y - half : 0;
        const int y1 = y + half < h ? y + half - 1 : h - 1;

        if (puff[n][3] == 0 || y0 > y1) {
            continue;
        }
        for (int b = y0 >> shift; b <= y1 >> shift; b++) {
            mask[b][n / 36 * 2 + !guest] |= 1u << (guest ? i : i - 15);
        }
    }
    return shift;
}

// The fog out of the doors of wide rooms (research/web/castle_canvas/
// fog_doors.html, its names and order). The page counts in double, so here too.
#define DOOR_PUFFS 20
#define DOOR_COLS 32
#define DOOR_WAY 1.0  // cells the fog goes into the room
#define DOOR_SINK 3.0 // how fast it sinks
#define DOOR_PTS 41   // 4 px apart: 32 px a cell of the way, 128 px of fall
// no puff is farther than this from the way of its door (Alucard moves them
// 28 px more)
#define DOOR_REACH 230

// a room in px: its tiles (collision values) and RoomFog_SolidAtlas
typedef struct {
    int w, h;
    const unsigned char* tiles; // w / 16 * h / 16
    const unsigned char* atlas;
} FogRoom;

typedef struct {
    double x, y, fall, lie;
} FogPoint;

// the way of the fog out of one door, made once
typedef struct {
    FogPoint pt[DOOR_PTS];
    int n;
    float floors[DOOR_COLS][2]; // ground per 16 px from the door: y, strength
    double edge, inw, len;
    double x0, y0, x1, y1; // around pt
} FogPath;

// the page's speed .5
static inline double RoomFog_DoorTime(uint32_t frames) {
    return 100 + .5 * frames / 60;
}

static inline double RoomFog_Clamp(double v, double a, double b) {
    return v < a ? a : v > b ? b : v;
}
static inline double RoomFog_Mix(double a, double b, double t) {
    return a + (b - a) * t;
}
static inline double RoomFog_Smooth(double t) {
    t = RoomFog_Clamp(t, 0, 1);
    return t * t * (3 - 2 * t);
}

// hash() of the page. Its last product is a double one: it rounds.
static inline double RoomFog_Hash(int32_t a, int32_t b, int32_t c) {
    const uint32_t sum = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u +
                         (uint32_t)c * 1274126177u;
    double m = fmod((int32_t)(sum ^ 0x5bd1e995u) * 1103515245.0, 4294967296.0);

    if (m < 0) {
        m += 4294967296.0;
    }
    return ((uint32_t)m >> 8) / 16777216.0;
}

// is px lx, ly of a tile solid? The shapes of CheckCollision
// (src/dra/collider.c). Water counts: the fog lies on it.
static inline int RoomFog_SolidPx(int c, int lx, int ly) {
    const int t = c - 128, u = 15 - lx, v = 15 - ly;

    if (!(c & 128)) {
        return (c & 3) > 0;
    }
    if (t == 0x00) {
        return u + v < 16;
    }
    if (t == 0x08 || t == 0x09) {
        return u + (t == 0x08 ? 16 : 0) + 2 * v < 32;
    }
    if (t >= 0x14 && t <= 0x17) {
        return u + (0x17 - t) * 16 + 4 * v < 64;
    }
    if (t == 0x03) {
        return u >= v;
    }
    if (t == 0x0C || t == 0x0D) {
        return u + (t == 0x0C ? 16 : 0) >= 2 * v;
    }
    if (t >= 0x1A && t <= 0x1D) {
        return u + (0x1D - t) * 16 >= 4 * v;
    }
    if (t == 0x04) {
        return u <= v;
    }
    if (t == 0x0E || t == 0x0F) {
        return u + (t == 0x0E ? 16 : 0) <= 2 * v;
    }
    if (t >= 0x1E && t <= 0x21) {
        return u + (0x21 - t) * 16 <= 4 * v;
    }
    if (t == 0x07) {
        return u + v > 14;
    }
    if (t == 0x12 || t == 0x13) {
        return u + (t == 0x12 ? 16 : 0) + 2 * v > 29;
    }
    if (t >= 0x24 && t <= 0x27) {
        return u + (0x27 - t) * 16 + 4 * v > 59;
    }
    if (t == 0x7F || t == 0x7D || t == 0x7A || t == 0x79 || t == 0x68 ||
        t == 0x66) {
        return ly >= 8; // lower half
    }
    if (t == 0x7E || t == 0x7C || t == 0x6A || t == 0x69 || t == 0x67 ||
        t == 0x65) {
        return ly < 8; // upper half
    }
    // spikes and empty kinds are open
    return !(t >= 0x74 && t <= 0x77) && t != 0x6B && t != 0x6C;
}

// uAtlas: the 16 x 16 shape of each collision value, 16 of them in a row
static inline void RoomFog_SolidAtlas(unsigned char out[256 * 256]) {
    for (int y = 0; y < 256; y++) {
        for (int x = 0; x < 256; x++) {
            out[y * 256 + x] =
                RoomFog_SolidPx(y / 16 * 16 + x / 16, x & 15, y & 15) ? 255 : 0;
        }
    }
}

// solidAt(): beside the room it is free, over and under it solid
static inline int RoomFog_Solid(const FogRoom* r, double x, double y) {
    if (!(x >= 0 && x < r->w)) {
        return 0;
    }
    if (y < 0 || y >= r->h) {
        return 1;
    }
    const int ix = (int)x, iy = (int)y;
    const int c = r->tiles[(iy >> 4) * (r->w >> 4) + (ix >> 4)];
    return r
        ->atlas[((c >> 4) * 16 + (iy & 15)) * 256 + (c & 15) * 16 + (ix & 15)];
}

// trace(): out of the doorway, sinking, down to the ground and along it.
// dir: -1 the left door, 1 the right one; y0, y1: its rows in room px
static inline void RoomFog_Trace(
    const FogRoom* r, int dir, int y0, int y1, FogPath* out) {
    const double inw = -dir, edge = dir < 0 ? 0 : r->w;
    double x = edge, y = y1 - fmin(28, (y1 - y0) * .45);
    double a = 0, len = DOOR_WAY * 32, fallen = 0, fall = 0, lie = 0;
    double ground[DOOR_PTS]; // y, or -1 in the air
    int n = 0;

    for (double s = 0; s <= len && n < DOOR_PTS; s += 4) {
        const double px = RoomFog_Clamp(floor(x), 0, r->w - 1);
        double g = -1; // the top of the ground within 12 px below

        for (int k = 0; k <= 12; k++) {
            if (RoomFog_Solid(r, px, y + k)) {
                g = floor(y + k);
                break;
            }
        }
        if (g >= 0) {
            while (g > 0 && RoomFog_Solid(r, px, g - 1) && y - g < 24) {
                g--; // a step or a slope up
            }
            y = g - 6;
            a = 0;
            fall = fmax(0, fall - 12);
        } else {
            g = -1;
            fall += 4;
            a = fmin(1.35, a + DOOR_SINK * .07);
        }
        // over 16 px, or a puff snaps to the ground
        lie = RoomFog_Clamp(lie + (g < 0 ? -.25 : .25), 0, 1);
        out->pt[n] = (FogPoint){x, y, fall, lie};
        ground[n++] = g;

        const double nx = x + inw * cos(a) * 4, ny = y + sin(a) * 4;
        if (g < 0 && fallen < 128) { // the fall does not count into the way
            fallen += 4;
            len += 4;
        }
        const double wx = RoomFog_Clamp(floor(nx + inw * 8), 0, r->w - 1);
        if (RoomFog_Solid(r, wx, ny - 12) && RoomFog_Solid(r, wx, ny)) {
            continue; // a wall: it piles up here
        }
        x = nx;
        y = ny;
    }

    // the ground under the way, one value per 16 px from the door
    for (int c = 0; c < DOOR_COLS; c++) {
        out->floors[c][0] = out->floors[c][1] = 0;
    }
    out->x0 = out->x1 = out->pt[0].x;
    out->y0 = out->y1 = out->pt[0].y;
    for (int i = 0; i < n; i++) {
        const FogPoint* p = &out->pt[i];
        const double c = floor((p->x - edge) * inw / 16);

        out->x0 = fmin(out->x0, p->x);
        out->x1 = fmax(out->x1, p->x);
        out->y0 = fmin(out->y0, p->y);
        out->y1 = fmax(out->y1, p->y);
        if (ground[i] < 0 || c < 0 || c >= DOOR_COLS) {
            continue;
        }
        float* f = out->floors[(int)c];
        f[0] = (float)ground[i];
        f[1] =
            (float)fmax(f[1], 1 - RoomFog_Smooth(((double)i / n - .35) / .65));
    }
    for (int c = 1; c < DOOR_COLS; c++) {
        if (!out->floors[c][1]) {
            out->floors[c][0] = out->floors[c - 1][0];
        }
    }
    for (int c = DOOR_COLS - 2; c >= 0; c--) {
        if (!out->floors[c][1] && !out->floors[c][0]) {
            out->floors[c][0] = out->floors[c + 1][0];
        }
    }
    out->n = n;
    out->edge = edge;
    out->inw = inw;
    out->len = (n - 1) * 4;
}

// Alucard in the fog of the doors: his trail and the rings of his landings.
// The fog follows him in real time: 1/60 s a game frame.
#define HERO_FORCE 60.0 // the page's slider "he drives the fog"
#define HERO_TRAIL 8    // points, one every .2 s
#define HERO_RINGS 4    // a ring lives .5 s
#define HERO_JUMP 16    // px in one frame: a teleport, he did not move there

typedef struct {
    bool on;          // x, y are his
    bool ground;      // of the last frame
    double x, y;      // feet in room px
    double sx, v, vy; // speed: signed and whole in 90 px/s, down in px/s
    double clock, next;
    int n, rings;
    struct {
        double x, y, dir, v, t;
    } trail[HERO_TRAIL];
    struct {
        double x, y, t, a;
    } ring[HERO_RINGS];
} FogHero;

// step(): one game frame, from where his feet are now
static inline void RoomFog_HeroStep(
    FogHero* a, double x, double y, bool ground) {
    const double dt = 1. / 60;
    double dx = x - a->x, dy = y - a->y;
    const bool jumped = !a->on || fabs(dx) > HERO_JUMP || fabs(dy) > HERO_JUMP;

    a->x = x;
    a->y = y;
    if (jumped) {
        // calm: no speed, no ring, no streak across the room
        a->on = true;
        a->ground = ground;
        a->sx = a->v = a->vy = 0;
        dx = dy = 0;
    }
    a->clock += dt;
    if (ground && !a->ground && a->vy > 120) { // a landing
        if (a->rings == HERO_RINGS) {
            memmove(a->ring, a->ring + 1, --a->rings * sizeof(*a->ring));
        }
        a->ring[a->rings].x = x;
        a->ring[a->rings].y = y;
        a->ring[a->rings].t = a->clock;
        a->ring[a->rings++].a = fmin(1, a->vy / 260);
    }
    a->ground = ground;
    a->vy = dy / dt;

    const double vx = dx / dt, ease = 1 - exp(-dt * 9);
    a->sx += (vx / 90 - a->sx) * ease; // signed, for the wave before his feet
    a->v += (fmin(2, hypot(vx, ground ? 0 : dy / dt * .5) / 90) - a->v) * ease;
    if (a->clock >= a->next) {
        a->next = a->clock + .2;
        if (a->n == HERO_TRAIL) {
            memmove(a->trail, a->trail + 1, --a->n * sizeof(*a->trail));
        }
        a->trail[a->n].x = x;
        a->trail[a->n].y = y;
        a->trail[a->n].dir = a->sx;
        a->trail[a->n].v = a->v;
        a->trail[a->n++].t = a->clock;
    }
    if (a->rings && a->clock - a->ring[0].t > .5) {
        memmove(a->ring, a->ring + 1, --a->rings * sizeof(*a->ring));
    }
}

static inline double RoomFog_Bell(double d) { return exp(-d * d); }
// a point of the trail: in, out, gone at 1.6 s
static inline double RoomFog_Age(double age) {
    return RoomFog_Smooth(age / .35) * (1 - RoomFog_Smooth((age - .5) / 1.1));
}

// pushAt(): how the trail moves the smoke at x, y: out: dx, dy, how much of
// it stays
static inline void RoomFog_Push(
    const FogHero* a, double x, double y, double out[3]) {
    const double k = HERO_FORCE / 60;
    double dx = 0, dy = 0;

    for (int i = 0; i < a->n; i++) {
        const double u = (x - a->trail[i].x) / 46;
        const double v = (y - a->trail[i].y + 22) / 40;
        const double w = RoomFog_Age(a->clock - a->trail[i].t) *
                         RoomFog_Bell(hypot(u, v)) * k;
        const double dir = RoomFog_Clamp(a->trail[i].dir, -1.5, 1.5);
        const double s = fmin(1.5, a->trail[i].v);

        dx += w * (dir * 14 + s * u * 13 - dir * v * 19); // carried, turned
        dy += w * (s * v * 10 + dir * u * 13);
    }
    out[0] = 28 * tanh(dx / 28);
    out[1] = 28 * tanh(dy / 28);
    out[2] = 1 - fmin(.45, .25 * k) *
                     RoomFog_Bell(hypot((x - a->x) / 34, (y - a->y + 22) / 30));
}

// stirOf(): the low bank over the ground, per column of one door: lift (px),
// shift of the noise (px), ash thrown up (0..1). This is uStir.
static inline void RoomFog_Stir(
    const FogHero* a, const FogPath* path, float out[DOOR_COLS][3]) {
    const double k = HERO_FORCE / 60;

    for (int c = 0; c < DOOR_COLS; c++) {
        const double x = path->edge + path->inw * (c + .5) * 16;
        const double g = path->floors[c][0];
        double lift = 0, shift = 0, kick = 0;

        for (int i = 0; i < a->n; i++) {
            const double w = RoomFog_Age(a->clock - a->trail[i].t) *
                             RoomFog_Bell((x - a->trail[i].x) / 17) *
                             RoomFog_Bell((g - a->trail[i].y) / 24);

            lift -= w * fmin(1.5, a->trail[i].v) * 12; // the trough behind him
            shift += w * RoomFog_Clamp(a->trail[i].dir, -1.5, 1.5) * 16;
            kick += w * a->trail[i].v * a->trail[i].v * .45;
        }
        // the wave before his feet
        lift += RoomFog_Bell((x - a->x - a->sx * 20) / 17) *
                RoomFog_Bell((g - a->y) / 24) * fmin(1.3, fabs(a->sx)) * 11;
        for (int i = 0; i < a->rings; i++) { // 50 px in half a second
            const double age = a->clock - a->ring[i].t;
            const double w =
                RoomFog_Smooth(age / .16) *
                (1 - RoomFog_Smooth((age - .2) / .3)) * a->ring[i].a *
                RoomFog_Bell((fabs(x - a->ring[i].x) - age * 100) / 18) *
                RoomFog_Bell((g - a->ring[i].y) / 24);

            lift += w * 18;
            kick += w * .5;
        }
        out[c][0] = (float)(14 * tanh(lift * k / 14));
        out[c][1] = (float)(24 * tanh(shift * k / 24));
        out[c][2] = (float)tanh(kick * k);
    }
}

// puffsOf(): the smoke sprites of one door at one time. puff: uPuff (x, y,
// cut, gain), shape: uShape (half width, half height, picture, mirrored),
// box: x0, y0, x1, y1 of all of the door's fog in room px
static inline void RoomFog_DoorPuffs(
    const FogPath* path, int seed, double time, const FogHero* hero,
    float puff[DOOR_PUFFS][4], float shape[DOOR_PUFFS][4], int box[4]) {
    const double inw = path->inw, edge = path->edge;
    double x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;

    for (int i = 0; i < DOOR_PUFFS; i++) {
        const double t = time / (9 + 6 * RoomFog_Hash(seed, i, 1)) +
                         i * .618034 + .1 * RoomFog_Hash(seed, i, 2);
        const double n = floor(t), life = t - n;
        double rnd[7]; // a new shape for every life

        for (int k = 1; k < 7; k++) {
            rnd[k] = RoomFog_Hash(seed * 31 + i, (int32_t)n, k);
        }
        const double s = pow(life, .85) * path->len * (.8 + .25 * rnd[1]) - 14;
        const double at = RoomFog_Clamp(s / 4, 0, path->n - 1);
        const int k = (int)at;
        const double f = at - k;
        const FogPoint* p = &path->pt[k];
        const FogPoint* q = &path->pt[k + 1 < path->n ? k + 1 : k];
        const double py = RoomFog_Mix(p->y, q->y, f);
        const double lie = RoomFog_Smooth(RoomFog_Mix(p->lie, q->lie, f));
        // a long fall: wider and thinner, or it hangs like a trunk
        const double thin =
            RoomFog_Smooth(RoomFog_Mix(p->fall, q->fall, f) / 120);
        // a long way: bigger, so it has no gaps
        const double size =
            (1 + .5 * thin) * (.55 + .6 * life) * (.75 + .5 * rnd[2]) *
            RoomFog_Clamp(path->len / 160, 1, 1.4);
        const double sx = 34 * size * RoomFog_Mix(.85, 1.15, lie);
        const double sy = 34 * size * RoomFog_Mix(.9, .6, lie);
        // Math.round(v) is floor(v + .5)
        double x = floor(s < 0 ? edge + inw * s : RoomFog_Mix(p->x, q->x, f)) +
                   floor((rnd[3] - .5) * (14 + 50 * thin) +
                         sin(time * .35 + i) * 4 + .5);
        // py: 6 px over the ground
        double y = floor(py + RoomFog_Mix((rnd[4] - .5) * (6 + 22 * life),
                                          6 - sy * (.25 + .55 * rnd[4]), lie));
        double push[3];
        RoomFog_Push(hero, x, y, push);
        x += push[0];
        y += push[1];
        const double gain = RoomFog_Smooth(life * 14) * pow(1 - life, .55) *
                            (1 - .6 * thin) * push[2];

        puff[i][0] = (float)x;
        puff[i][1] = (float)y;
        puff[i][2] = (float)(.3 * life);
        puff[i][3] = (float)gain;
        shape[i][0] = (float)sx;
        shape[i][1] = (float)sy;
        shape[i][2] = (float)(int)(rnd[5] * 4);
        shape[i][3] = rnd[6] < .5 ? -1 : 1;
        x0 = fmin(x0, x - sx);
        x1 = fmax(x1, x + sx);
        y0 = fmin(y0, y - sy);
        y1 = fmax(y1, y + sy);
    }
    // the low bank over the ground has its own extent
    for (int c = 0; c < DOOR_COLS; c++) {
        if (path->floors[c][1]) {
            const double a = edge + inw * c * 16 - 24, b = a + 64;
            const double g = path->floors[c][0];

            x0 = fmin(x0, a);
            x1 = fmax(x1, b);
            y0 = fmin(y0, g - 40); // 24 px of bank and what he lifts
            y1 = fmax(y1, g + 8);
        }
    }
    box[0] = (int)floor(x0);
    box[1] = (int)floor(y0);
    box[2] = (int)ceil(x1);
    box[3] = (int)ceil(y1);
}

#ifdef PLATFORM_PSYZ

// the fog of the doors of this wide room, over what the slot holds; call it
// once a frame, when the room shows
void RoomFog_AddDoors(void* ot);
bool RoomFog_DoorsOn(void); // this room has doors with fog
bool RoomFog_Wanted(void);  // g_RoomFog && g_WideX > 0
bool RoomFog_On(void);      // this room has the fog
void RoomFog_AddStrips(
    void* ot); // the corridor pictures, under the tiles of the room
void RoomFog_Add(void* ot); // greying, vignette, fog, ash
void RoomFog_Warm(void);    // at the game's start: programs and textures
#endif

#endif
