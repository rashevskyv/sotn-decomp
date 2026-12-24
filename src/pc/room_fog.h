// SPDX-License-Identifier: AGPL-3.0-or-later
// Side fog of rooms one map cell wide: textures and smoke puffs of the
// approved mock-up (research/web/castle_canvas/fog_gl.js, fog.html). No GL and
// no game headers, so room_fog_test.c can check the maths.
#ifndef ROOM_FOG_H
#define ROOM_FOG_H

#include <math.h>
#include <stdint.h>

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

#ifdef PLATFORM_PSYZ
#include <stdbool.h>

bool RoomFog_Wanted(void); // g_RoomFog && g_WideX > 0
bool RoomFog_On(void);     // this room has the fog
void RoomFog_AddStrips(
    void* ot); // the corridor pictures, under the tiles of the room
void RoomFog_Add(void* ot); // greying, vignette, fog, ash
void RoomFog_Warm(void);    // at the game's start: programs and textures
#endif

#endif
