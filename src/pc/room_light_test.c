// SPDX-License-Identifier: AGPL-3.0-or-later
// Candle light maths of room_light.h. The expected numbers were made in node
// from research/web/lighting/index.html (2026-12-25 14:16): KINDS, flame() and
// visibility() as they are; steps8, cut15 and lightUp are GLSL there, so their
// numbers come from a copy typed in JavaScript. argv[1] = times of Light_Vis.
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "hero_relief.h"
#include "room_light.h"

#define CHECK(x)                                                               \
    do {                                                                       \
        if (!(x)) {                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #x);                        \
            return 1;                                                          \
        }                                                                      \
    } while (0)

#define NEAR(a, b) (fabs((a) - (b)) < 2e-6)

static int Table(void) {
    for (size_t i = 0; i < sizeof(s_LightSources) / sizeof(*s_LightSources);
         i++) {
        const LightSource* s = &s_LightSources[i];
        CHECK(Light_Find(s->stage, s->type) == s); // found, and once
        CHECK(s->kind < LIGHT_KINDS);
    }
    for (size_t i = 0; i < sizeof(s_LightRooms) / sizeof(*s_LightRooms); i++) {
        const LightRoom* r = &s_LightRooms[i];
        CHECK(Light_RoomLit(r->stage, r->left, r->top));
        CHECK(r->left < 64 && r->top < 64);
    }
    CHECK(!Light_Find(255, 0) && !Light_Find(s_LightSources[0].stage, 16));
    CHECK(!Light_RoomLit(255, 0, 0));
    return 0;
}

static int Flame(void) {
    static const float kinds[LIGHT_KINDS][5] = {
        {80, 73, 18, 8, 40},  {85, 73, 18, 8, 43},    {80, 85, 30, 3, 15},
        {95, 85, 30, 10, 50}, {105, 100, 30, 10, 50}, {70, 60, 18, 8, 45},
        {75, 70, 20, 7, 40},  {85, 80, 20, 7, 40},    {85, 80, 18, 3, 15}};
    static const struct {
        int kind, fx, fy, i, tick;
        double want[6]; // k, x, y, sway
    } f[] = {
        {LIGHT_CANDLE,
         40,
         57,
         0,
         0,
         {.92, 40.00219127, 56.75985822, .00073042, -.08004726, .97525574}},
        {LIGHT_TORCH,
         128,
         100,
         1,
         7,
         {.99311443, 127.70946049, 99.94611115, -.0968465, -.01796295,
          1.0164988}},
        {LIGHT_BRAZIER,
         700,
         90,
         3,
         1000,
         {.88670951, 700.12065655, 89.95815233, .04021885, -.01394922,
          1.04261862}},
        {LIGHT_STICK,
         1500,
         33,
         15,
         123457,
         {1.12292801, 1499.96683807, 32.93843598, -.01105398, -.02052134,
          .98312021}},
        {LIGHT_LANTERN,
         3,
         200,
         2,
         45,
         {.98032881, 2.94358483, 200.12082697, -.01880506, .04027566,
          .98486777}},
    };

    for (int i = 0; i < LIGHT_KINDS; i++) {
        const LightKind* k = &s_LightKinds[i];
        CHECK(k->strength == kinds[i][0] && k->radius == kinds[i][1] &&
              k->warm == kinds[i][2] && k->sway == kinds[i][3] &&
              k->flicker == kinds[i][4]);
        // the brightest one light gets under the 31 steps of the shader
        CHECK(
            k->strength / 100 * (1 + .58 * k->flicker / 100) * 2.2 < 31 / 8.0);
    }
    CHECK(Fire_Power(48) * (1 + .58 * FIRE_FLICKER / 100) * 2.2 < 31 / 8.0);
    for (size_t i = 0; i < sizeof(f) / sizeof(*f); i++) {
        LightNow n;
        Light_Flame(f[i].fx, f[i].fy, f[i].i, &s_LightKinds[f[i].kind],
                    (f[i].tick / 4) / 15.0, &n);
        const float got[6] = {n.k, n.x, n.y, n.sway[0], n.sway[1], n.sway[2]};
        for (int j = 0; j < 6; j++) {
            CHECK(fabs(got[j] - f[i].want[j]) < 1e-6 * fmax(1, f[i].want[j]));
        }
        CHECK(n.radius == s_LightKinds[f[i].kind].radius);
    }
    return 0;
}

static int Mix(void) {
    const float a[3] = {.3f, 1.7f, 2.98f}, b[3] = {.06f, .5f, .999f};
    const float zero[3] = {0}, one[3] = {1, 1, 1};
    float o[3];

    Light_Steps8(a, 5, 6, o);
    CHECK(o[0] == .375f && o[1] == 1.75f && o[2] == 3);
    Light_Steps8(b, 0, 3, o);
    CHECK(o[0] == .125f && o[1] == .5f && o[2] == 1);
    for (int i = 0; i < 16; i++) {
        Light_Steps8(zero, i & 3, i >> 2, o);
        CHECK(o[0] == 0 && o[1] == 0 && o[2] == 0);
    }

    const float v[3] = {.5f, .02f, 1.2f}, w[3] = {.4f, .02f, .9f};
    Light_Cut15(v, w, o);
    CHECK(NEAR(o[0], 132 / 255.0) && NEAR(o[1], 8 / 255.0) && NEAR(o[2], 1));
    const float same[3] = {.501f, .02f, 1.2f};
    Light_Cut15(same, v, o);
    CHECK(!memcmp(o, same, sizeof(o)));

    const float c[3] = {.4f, .25f, .1f}, amb[3] = {.6f, .65f, .75f};
    const float dif[3] = {1.5f, .875f, .25f}, spc[3] = {.125f, .125f, 0};
    const float ex[3] = {.125f, 0, 0};
    Light_Up(c, amb, dif, spc, ex, o);
    CHECK(NEAR(o[0], .8316906) && NEAR(o[1], .40103047) && NEAR(o[2], .098125));
    const float c2[3] = {.9f, .8f, .7f}, dif2[3] = {3, 2, 1};
    const float ex2[3] = {.5f, .25f, .125f};
    Light_Up(c2, one, dif2, one, ex2, o);
    CHECK(
        NEAR(o[0], .9999998) && NEAR(o[1], .9999632) && NEAR(o[2], .99831829));
    // no light, no darkness: the pixel stays bit for bit
    for (int i = 0; i < 256; i++) {
        const float p[3] = {i / 255.0f, (255 - i) / 255.0f, i / 511.0f};
        Light_Up(p, one, zero, zero, zero, o);
        CHECK(!memcmp(o, p, sizeof(o)));
    }
    return 0;
}

static int Depth(void) {
    CHECK(!Light_Stone(0) && Light_Stone(1) && !Light_Stone(4));
    CHECK(Light_Stone(0x80) && !Light_Stone(0xE9) && !Light_Stone(0xFB));
    CHECK(Light_Stone(0xF8));

    // two layers: stone, hidden stone, front tile, back wall, sky
    static const unsigned char solid[5] = {1, 1, 0, 0, 0};
    static const unsigned char fg[5] = {1, 0, 1, 0, 0};
    static const unsigned char bg[5] = {0, 1, 1, 1, 0};
    unsigned char o[5];
    Light_Depth(solid, fg, bg, 1, 5, 1, o);
    CHECK(!memcmp(o, "\xff\x40\xa0\x40\x00", 5));
    Light_Depth(solid, fg, bg, 0, 5, 1, o); // a far picture behind
    CHECK(!memcmp(o, "\xff\x00\xa0\x00\x00", 5));
    // one layer: front tiles on 2 of 3 open ones
    static const unsigned char all[5] = {1, 0, 1, 1, 0};
    Light_Depth(solid, all, bg, 1, 5, 1, o);
    CHECK(!memcmp(o, "\xff\xff\x40\x40\x00", 5));
    // no open tile
    static const unsigned char full[5] = {1, 1, 1, 1, 1};
    Light_Depth(full, fg, bg, 1, 5, 1, o);
    CHECK(!memcmp(o, "\xff\x40\xff\x40\x00", 5));

    // a Saturn plane: tile 1 is Saturn px 20..40, the cells 2, 3 and 4; a
    // game px plane has cells 2 and 3 there
    static const unsigned char visible[2] = {0, 1};
    static const unsigned short map[2 * 8] = {0, 0, 0, 0, 1, 0, 0, 0,
                                              0, 0, 0, 0, 0, 0, 0, 0};
    CHECK(Light_Cells(map, 8, 2, visible, 2, 0, 0, 0) == 0);
    CHECK(Light_Cells(map, 8, 2, visible, 2, 0, 1, 0) == 1);
    CHECK(Light_Cells(map, 8, 2, visible, 2, 1, 1, 0) == 0);
    CHECK(Light_Cells(map, 8, 2, visible, 2, 1, 2, 0) == 1);
    CHECK(Light_Cells(map, 8, 2, visible, 2, 0, 9, 0) == 0); // past the plane
    CHECK(Light_Cells(map, 8, 2, visible, 1, 0, 1, 0) == 0); // no such char
    return 0;
}

enum { TW = 24, TH = 16, N = LIGHT_CELLS };

// visibility() of the mock-up, cell by cell
static void Exact(
    const unsigned char* stone, int fx, int fy, unsigned char out[N * N]) {
    const int ftx = fx / 16, fty = fy / 16;
    const bool inWall = stone[fty * TW + ftx];

    memset(out, 0, N * N);
    for (int i = 0; i < N * N; i++) {
        const double dx = (i % N + .5) * 4 - 160, dy = (i / N + .5) * 4 - 160;
        const double dist = hypot(dx, dy);
        const int steps = (int)ceil(dist / 2);
        double len = 0;
        if (dist > 164) {
            continue;
        }
        for (int k = 0; k < steps && len < 12; k++) {
            const double f = (k + .5) / steps;
            const int tx = (int)floor((fx + dx * f) / 16);
            const int ty = (int)floor((fy + dy * f) / 16);
            if (tx < 0 || ty < 0 || tx >= TW || ty >= TH ||
                !stone[ty * TW + tx]) {
                continue;
            }
            if (inWall && abs(tx - ftx) <= 1 && abs(ty - fty) <= 1) {
                continue;
            }
            len += dist / steps;
        }
        out[i] =
            (unsigned char)floor(255 * fmin(fmax((12 - len) / 8, 0), 1) + .5);
    }
}

static int Vis(int times) {
    static const struct {
        int fx, fy;
        long sum, weighted; // of node
    } l[] = {{100, 120, 633915, 2537030},
             {250, 100, 652561, 2612030},
             {152, 150, 928545, 3714232},
             {8, 70, 1010458, 4041730}};
    static unsigned char stone[TW * TH], a[N * N], b[N * N];

    for (int y = 0; y < TH; y++) {
        for (int x = 0; x < TW; x++) {
            stone[y * TW + x] =
                x == 0 || y == 0 || y == TH - 1 || (x == 9 && y >= 6) ||
                (y == 8 && x >= 13 && x <= 18);
        }
    }
    for (int n = 0; n < 4; n++) {
        long sum = 0, weighted = 0;
        int cells = 0, close = 0, worst = 0;
        Exact(stone, l[n].fx, l[n].fy, a);
        Light_Smoke(stone, TW, TH, l[n].fx, l[n].fy, LIGHT_REACH, a);
        Light_Vis(stone, TW, TH, l[n].fx, l[n].fy, LIGHT_REACH, true, b);
        for (int i = 0; i < N * N; i++) {
            const double dx = (i % N + .5) * 4 - 160;
            const double dy = (i / N + .5) * 4 - 160;
            sum += a[i];
            weighted += (long)a[i] * (1 + i % 7);
            if (hypot(dx, dy) > 164) {
                CHECK(!b[i]);
                continue;
            }
            const int d = abs(a[i] - b[i]);
            cells++;
            close += d <= 40;
            worst = d > worst ? d : worst;
        }
        printf("vis %d,%d: %.1f %% of %d cells within 40, worst %d\n", l[n].fx,
               l[n].fy, 100.0 * close / cells, cells, worst);
        CHECK(labs(sum - l[n].sum) < l[n].sum / 1000);
        CHECK(labs(weighted - l[n].weighted) < l[n].weighted / 1000);
        CHECK(close * 100 >= cells * 94); // a hard shadow edge lands a cell off
    }

    // with no stone each cell in the circle gets a walk: no holes
    static const unsigned char open[TW * TH];
    for (int reach = 64; reach <= LIGHT_REACH; reach += LIGHT_REACH - 64) {
        Light_Vis(open, TW, TH, 100, 100, reach, true, b);
        for (int i = 0; i < N * N; i++) {
            const double dx = (i % N + .5) * 4 - 160;
            const double dy = (i / N + .5) * 4 - 160;
            CHECK(b[i] == (hypot(dx, dy) > reach + 4 ? 0 : 255));
        }
    }

    if (times) {
        const clock_t t = clock();
        unsigned use = 0;
        for (int i = 0; i < times; i++) {
            Light_Vis(
                stone, TW, TH, l[i & 3].fx, l[i & 3].fy, LIGHT_REACH, true, b);
            use += b[i % (N * N)];
        }
        printf("Light_Vis: %.3f ms a light (%u)\n",
               (clock() - t) * 1000.0 / CLOCKS_PER_SEC / times, use);
    }
    return 0;
}

// Alucard by parts: small pictures of palette numbers
static int Relief(void) {
    enum { W = 20, H = 12 };
    static unsigned char number[W * H], src[W * H / 2], out[W * H * 4];
    const unsigned char* p;
#define AT(x, y) (out + ((y) * W + (x)) * 4)
#define DRAW()                                                                 \
    do {                                                                       \
        for (int i = 0; i < W * H; i += 2) {                                   \
            src[i / 2] = number[i] | number[i + 1] << 4;                       \
        }                                                                      \
        Relief_Hero(src, W, H, out);                                           \
    } while (0)

    // a coat of one shade: flat inside, round at its border, nothing outside
    for (int i = 0; i < W * H; i++) {
        const int x = i % W, y = i / W;
        number[i] = x >= 4 && x < 16 && y >= 2 && y < 10 ? 11 : 0;
    }
    DRAW();
    CHECK(AT(3, 5)[3] == RELIEF_NONE && AT(4, 5)[3] == RELIEF_COAT);
    CHECK(AT(9, 5)[0] == 128 && AT(9, 5)[1] == 128 && AT(9, 5)[2] == 255);
    CHECK(AT(4, 5)[0] < 80 && AT(4, 5)[1] == 128);
    CHECK(AT(15, 5)[0] > 176 && AT(4, 5)[0] + AT(15, 5)[0] == 256);
    CHECK(AT(9, 2)[1] < 80 && AT(9, 9)[1] > 176);

    // the outline stays flat; hair over the coat shades it, not the hair
    for (int y = 2; y < 10; y++) {
        number[y * W + 4] = 10;
        number[y * W + 10] = 15;
    }
    DRAW();
    p = AT(4, 5);
    CHECK(p[0] == 128 && p[1] == 128 && p[3] == RELIEF_OUTLINE);
    CHECK(AT(10, 5)[3] == RELIEF_PALE && AT(10, 5)[2] == 255);
    CHECK(AT(9, 5)[2] < 200 && AT(13, 5)[2] == 255);

    // gold alone is gold; next to enough hair it is skin
    memset(number, 0, sizeof(number));
    for (int y = 2; y < 10; y++) {
        for (int x = 2; x < 6; x++) {
            number[y * W + x] = 3;
            number[y * W + x + 10] = x < 4 ? 3 : 14;
        }
    }
    DRAW();
    CHECK(AT(3, 5)[3] == RELIEF_GOLD && AT(13, 5)[3] == 255);
    // the cloak looks 7 px far: its middle is not flat
    for (int i = 0; i < W * H; i++) {
        number[i] = i % W < 8 ? 9 : 8;
    }
    DRAW();
    CHECK(AT(12, 6)[3] == RELIEF_CLOAK && AT(12, 6)[0] > 132);
    return 0;
}

static int Fires(void) {
    Fire f[FIRE_MAX] = {0};
    FireSource s[40];

    // a breath of sparks is one fire, and it comes in four frames
    for (int i = 0; i < 10; i++) {
        s[i] = (FireSource){100 + i * 4.f, 50, 5, 0};
    }
    Fire_Step(f, s, 10);
    CHECK(f[0].k == .25f && f[1].k == 0);
    CHECK(fabsf(f[0].x - 118) < .1f && f[0].y == 50);
    CHECK(fabsf(f[0].size - sqrtf(250)) < .01f);
    for (int i = 0; i < 3; i++) {
        Fire_Step(f, s, 10);
    }
    CHECK(f[0].k == 1 && f[1].k == 0);
    // half of the sparks die: it moves, it does not jump or start again
    const float x = f[0].x;
    Fire_Step(f, s + 5, 5);
    CHECK(f[0].k == 1 && f[0].x > x && f[0].x < x + 6 && f[1].k == 0);
    // a fireball of 8 px a frame stays the same fire
    for (int i = 0; i < 20; i++) {
        s[0] = (FireSource){200 + i * 8.f, 50, 8, 0};
        Fire_Step(f, s, 1);
    }
    CHECK(f[1].k == 1 && fabsf(f[1].x - s[0].x) <= 8 && f[2].k == 0);
    // the first one is out by now, and its place is free
    CHECK(f[0].k == 0);
    // another colour near it is another fire
    s[1] = (FireSource){s[0].x + 2, 50, 8, 1};
    Fire_Step(f, s, 2);
    CHECK(f[0].k == .25f && f[0].hue == 1 && f[1].hue == 0);
    // nothing burns: all go in 8 frames
    for (int i = 0; i < 8; i++) {
        CHECK(f[1].k > 0);
        Fire_Step(f, s, 0);
    }
    CHECK(f[0].k == 0 && f[1].k == 0);
    // sparks go out: the fire has the fade of its brightest source
    s[0] = (FireSource){50, 50, 12, 5, .75f};
    Fire_Step(f, s, 1);
    CHECK(f[0].hue == 5 && f[0].faded == .75f);
    s[1] = (FireSource){52, 50, 12, 5, .5f};
    Fire_Step(f, s, 2);
    CHECK(f[0].faded == .5f);
    for (int i = 0; i < 8; i++) {
        Fire_Step(f, s, 0);
    }
    // the sparks' light reaches past them and dims; no big flame in the middle
    for (int out = 0; out <= 180; out += 20) {
        const FireSource p = Spark_Source(0, 0, 5, out, 1);

        CHECK(p.size == 12 && 40 + p.size * 2 + p.reach > out);
        CHECK(p.faded >= 0 && p.faded < 1);
    }
    CHECK(Spark_Source(0, 0, 5, 150, 1).faded >
          Spark_Source(0, 0, 5, 20, 1).faded);
    CHECK(Spark_Source(0, 0, 5, 20, 0).faded == 1);
    s[0] = Spark_Source(50, 50, 5, 100, 1);
    Fire_Step(f, s, 1);
    CHECK(f[0].reach == 150);
    for (int i = 0; i < 8; i++) {
        Fire_Step(f, s, 0);
    }
    // forty far sources: the four biggest of the first 16, in one frame
    for (int i = 0; i < 40; i++) {
        s[i] = (FireSource){i * 100.f, 0, 4.f + i % 16, 0};
    }
    Fire_Step(f, s, 40);
    CHECK(f[0].size == 19 && f[1].size == 18 && f[3].size == 16);
    return 0;
}

int main(int argc, char** argv) {
    if (Table() || Flame() || Fires() || Mix() || Depth() || Relief() ||
        Vis(argc > 1 ? atoi(argv[1]) : 0)) {
        return 1;
    }
    puts("room_light OK");
    return 0;
}
