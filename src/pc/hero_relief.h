// SPDX-License-Identifier: AGPL-3.0-or-later
// The relief of Alucard by parts, for the candle light (room_light.h): the
// approved mock-up, HERO_FS of research/web/lighting/index.html. Each of his
// poses is one whole picture, but its palette numbers tell the parts: 10 the
// outline, 6-7 and 8-9 the two sides of the cloak, 13-15 hair and metal, the
// rest is the body. Never by colour: the cloaks change theirs.
#ifndef HERO_RELIEF_H
#define HERO_RELIEF_H

#include <math.h>
#include <stdbool.h>
#include <string.h>

enum { RELIEF_SIZE = 128 }; // his largest picture is 108 x 99

// the material of a pixel; ROOM_LIGHT_P4 has the same numbers.
// RELIEF_GOLD..255: gold, and the more of it the more it is skin
enum {
    RELIEF_NONE,
    RELIEF_OUTLINE,
    RELIEF_COAT,
    RELIEF_CLOAK,
    RELIEF_PALE,
    RELIEF_GOLD,
};

static inline float Relief_Step(float a, float b, float x) { // smoothstep
    x = fminf(fmaxf((x - a) / (b - a), 0), 1);
    return x * x * (3 - 2 * x);
}

// src: w * h palette numbers, two a byte, the low half first; w is even.
// out, 4 bytes a pixel: x and y of the normal (128 = 0), the light that the
// parts above leave (255 = all), the material. It runs once a pose on the main
// thread, so it must be quick on Switch 1.
static inline void Relief_Hero(
    const unsigned char* src, int w, int h, unsigned char* out) {
    static const unsigned char group[16] = {
        0, 3, 3, 3, 3, 3, 1, 1, 2, 2, 0, 3, 3, 3, 3, 3};
    // the height, by the order of the shades
    static const float rank[16] = {
        0, 0, .3f, .45f, .6f, .75f, 0, 1, 0, 1, 0, .3f, .5f, .7f, .85f, 1};
    // which part lies on top: lining 0, coat 1, cloak 2, pale 3
    static const unsigned char over[16] = {
        0, 1, 1, 1, 1, 1, 0, 0, 2, 2, 0, 1, 1, 3, 3, 3};
    enum { EDGE = 7, LINE = RELIEF_SIZE + 2 * EDGE };
    unsigned char pic[LINE * LINE]; // one number a byte, 0 round the picture
    struct {
        int at;
        float dx, dy, k, edgeX, edgeY; // k: the weight
        bool touch;
    } near[24], far[16];

    for (int i = 0, n = 0; i < 25; i++) {
        const int dx = i % 5 - 2, dy = i / 5 - 2;
        const float d2 = (float)(dx * dx + dy * dy), k = expf(-d2 / 2.4f);

        if (d2) {
            near[n].at = dy * LINE + dx;
            near[n].dx = dx;
            near[n].dy = dy;
            near[n].k = k;
            near[n].edgeX = dx / sqrtf(d2) * k;
            near[n].edgeY = dy / sqrtf(d2) * k;
            near[n++].touch = d2 < 3;
        }
    }
    for (int n = 0; n < 16; n++) { // 8 ways, 4 and 7 px
        static const signed char way[8] = {0, 1, 1, 1, 0, -1, -1, -1};
        const int dx = way[(n + 2) & 7], dy = way[n & 7];
        const int step = dx && dy ? (n < 8 ? 3 : 5) : n < 8 ? 4 : 7;
        const float k = (n < 8 ? .22f : .14f) * (dx && dy ? .70710678f : 1);

        far[n].at = (dy * LINE + dx) * step;
        far[n].dx = dx * k;
        far[n].dy = dy * k;
    }
    memset(pic, 0, sizeof(pic));
    for (int i = 0; i < w * h; i++) {
        pic[(i / w + EDGE) * LINE + i % w + EDGE] =
            i & 1 ? src[i >> 1] >> 4 : src[i >> 1] & 15;
    }
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++, out += 4) {
            const unsigned char* at = pic + (y + EDGE) * LINE + x + EDGE;
            const int i = *at;
            float foldX = 0, foldY = 0, edgeX = 0, edgeY = 0, under = 0;
            float pale = 0, warm = 0, xx = 0, yy = 0, xy = 0;

            out[0] = out[1] = 128;
            out[2] = 255;
            out[3] = RELIEF_NONE;
            if (!i) {
                continue;
            }
            for (int n = 0; n < 24; n++) {
                const int q = at[near[n].at];

                if (group[q] == group[i]) { // down from the lighter shade
                    const float up = near[n].k * (rank[q] - rank[i]);
                    foldX -= near[n].dx * up;
                    foldY -= near[n].dy * up;
                } else { // and out over the edge of its own part
                    edgeX += near[n].edgeX;
                    edgeY += near[n].edgeY;
                }
                if (over[q] > over[i]) {
                    under += near[n].k;
                }
                if (q >= 13) {
                    const float up = near[n].k * (rank[q] - rank[i]);
                    const float gx = near[n].dx * up, gy = near[n].dy * up;
                    pale++;
                    xx += gx * gx;
                    yy += gy * gy;
                    xy += gx * gy;
                }
                warm += near[n].touch && q >= 2 && q <= 5;
            }
            // the cloak is wide: its folds need a longer look
            for (int n = 0; n < 16 && i >= 6 && i <= 9; n++) {
                const int q = at[far[n].at];
                const bool same = group[q] == group[i];
                const float up = rank[i] - rank[q];

                foldX += same ? far[n].dx * up : 0;
                foldY += same ? far[n].dy * up : 0;
                edgeX += same ? 0 : far[n].dx;
                edgeY += same ? 0 : far[n].dy;
            }

            float fold = 0, edge = 0;
            int part = RELIEF_OUTLINE; // flat
            if (i >= 13) {
                part = RELIEF_PALE;
                fold = 1.6f;
                edge = .6f;
                // a strand of hair: the slope goes across it only
                const float c = xx - yy, s = 2 * xy;
                const float len = sqrtf(c * c + s * s), sum = xx + yy + 1e-4f;
                const float line = len * len / (sum * sum);
                if (line > 1e-4f) { // c / len, s / len: twice its angle
                    const float px = foldX, py = foldY, k = .8f / len;
                    foldX += (k * ((len + c) * px + s * py) - px) * line;
                    foldY += (k * (s * px + (len - c) * py) - py) * line;
                }
            } else if (i == 1 || i >= 11) {
                part = RELIEF_COAT;
                fold = 1;
                edge = .9f;
            } else if (i >= 6 && i <= 9) {
                part = RELIEF_CLOAK;
                fold = 1.1f;
                edge = .7f;
            } else if (i <= 5) { // the gold and the skin share their numbers:
                // warm shades next to the hair are skin
                const float skin = i == 5 ? 0
                                          : Relief_Step(2, 5, pale) *
                                                Relief_Step(1.5f, 3.5f, warm);
                part = RELIEF_GOLD + (int)lroundf(250 * skin);
                fold = 1.4f - .6f * skin;
                edge = .6f - .1f * skin;
            }
            const float sx = foldX * fold + edgeX * edge;
            const float sy = foldY * fold + edgeY * edge;
            const float len = sqrtf(sx * sx + sy * sy + 1);
            out[0] = (unsigned char)lroundf(128 + 127 * sx / len);
            out[1] = (unsigned char)lroundf(128 + 127 * sy / len);
            out[2] = (unsigned char)lroundf(
                255 * (1 - .45f * fminf(under / 1.5f, 1)));
            out[3] = (unsigned char)part;
        }
    }
}

#endif
