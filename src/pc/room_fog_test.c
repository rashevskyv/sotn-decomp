// SPDX-License-Identifier: AGPL-3.0-or-later
// Side fog maths of room_fog.h. The expected numbers were made in node from
// the mock-up: random() and balls() of fog_gl.js, groundOf() of fog.html and
// the puff formulas of its shader (research/web/castle_canvas).
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "room_fog.h"
#include "room_fog_glsl.h"

#define CHECK(x)                                                               \
    do {                                                                       \
        if (!(x)) {                                                            \
            printf("FAIL line %d: %s\n", __LINE__, #x);                        \
            return 1;                                                          \
        }                                                                      \
    } while (0)

static unsigned Fnv(const unsigned char* p, int n) { // FNV-1a
    unsigned h = 2166136261u;

    while (n--) {
        h = (h ^ *p++) * 16777619u;
    }
    return h;
}

// sum of v[i] * (1 + i % 7): a swap of two values shows too
static double Sum(const float* v, int n) {
    double s = 0;

    for (int i = 0; i < n; i++) {
        s += v[i] * (1.0 + i % 7);
    }
    return s;
}

// Alucard at the left door: in along the ledge, a jump with a landing, back.
// The numbers were made in node with step(), pushAt(), stirOf() and puffsOf()
// of fog_doors.html.
static int Hero(const FogPath* path) {
    static FogHero a = {.on = true, .ground = true, .x = 21.5, .y = 144};
    static float stir[DOOR_COLS][3], puff[DOOR_PUFFS][4], shape[DOOR_PUFFS][4];
    const int want[4] = {-23, 91, 104, 236};
    double x = 21.5, y = 144, vy = -4, trail = 0, ring = 0, push[3];
    int box[4];

    for (int i = 1; i < 40; i++) {
        RoomFog_HeroStep(&a, x += 1.5, y, true);
    }
    for (bool down = false; !down;) {
        x += 1;
        y += vy;
        vy += .15;
        down = y >= 144;
        y = down ? 144 : y;
        RoomFog_HeroStep(&a, x, y, down);
    }
    for (int i = 0; i < 10; i++) {
        RoomFog_HeroStep(&a, x -= 1.5, y, true);
    }
    CHECK(x == 120 && y == 144);
    CHECK(fabs(a.sx - -0.628097136080793) < 1e-9);
    CHECK(fabs(a.v - 1.034530458561034) < 1e-9);
    CHECK(a.n == 8 && a.rings == 1);
    for (int i = 0; i < a.n; i++) {
        const double p[5] = {a.trail[i].x, a.trail[i].y, a.trail[i].dir,
                             a.trail[i].v, a.trail[i].t};

        for (int k = 0; k < 5; k++) {
            trail += p[k] * (1.0 + (i * 5 + k) % 7);
        }
    }
    ring = a.ring[0].x + 2 * a.ring[0].y + 3 * a.ring[0].t + 4 * a.ring[0].a;
    CHECK(fabs(trail - 6628.397534350827) < 1e-6);
    CHECK(fabs(ring - 431.3461538461538) < 1e-6);
    RoomFog_Push(&a, a.x + 10, a.y - 30, push);
    CHECK(fabs(push[0] - 11.732379941014267) < 1e-9);
    CHECK(fabs(push[1] - 12.104951564047838) < 1e-9);
    CHECK(fabs(push[2] - 0.7864556335557296) < 1e-9);
    RoomFog_Push(&a, 60, 120, push);
    CHECK(fabs(push[0] - 0.7394645580317684) < 1e-9);
    CHECK(fabs(push[1] - -2.232569054598517) < 1e-9);
    CHECK(fabs(push[2] - 0.9889455880230559) < 1e-9);
    RoomFog_Stir(&a, path, stir);
    CHECK(fabs(Sum(stir[0], DOOR_COLS * 3) - -0.8127879288387373) < 1e-3);
    RoomFog_DoorPuffs(path, 1, 105, &a, puff, shape, box);
    CHECK(fabs(Sum(puff[0], DOOR_PUFFS * 4) - 13075.742675142363) < 1e-3);
    CHECK(fabs(Sum(shape[0], DOOR_PUFFS * 4) - 4284.438011169434) < 1e-3);
    CHECK(!memcmp(box, want, sizeof(box)));
    // a teleport in the air: calm, no ring, no streak
    a.vy = 300;
    a.ground = false;
    RoomFog_HeroStep(&a, a.x + HERO_JUMP + 1, a.y, true);
    CHECK(a.rings == 1 && a.sx == 0 && a.v == 0 && a.vy == 0);
    return 0;
}

// The fog of doors. The numbers were made in node with the functions of
// fog_doors.html (solidPx, trace, puffsOf) for the same room.
static int Doors(void) {
    static unsigned char atlas[256 * 256], tiles[32 * 16];
    static const struct {
        int dir, y0, y1, n;
        double len, pts, floors, puff, shape;
        int box[4];
    } want[2] = {
        {-1,
         80,
         144,
         33,
         128,
         30005.125911704064,
         24708.297308843583,
         13256.222948202863,
         4284.438011169434,
         {-22, 93, 104, 235}},
        {1,
         144,
         208,
         41,
         160,
         117110.32396480933,
         24580,
         52977.52943452867,
         5491.768363952637,
         {407, 122, 541, 244}},
    };

    // two cells: ceiling and floor, a ledge under the left door (the fog
    // falls), a slope; a step and a wall before the right one
    for (int x = 0; x < 32; x++) {
        tiles[x] = tiles[32 + x] = 1;
        tiles[13 * 32 + x] = tiles[14 * 32 + x] = tiles[15 * 32 + x] = 1;
    }
    for (int y = 9; y < 13; y++) {
        tiles[y * 32] = tiles[y * 32 + 1] = tiles[y * 32 + 28] = 1;
    }
    tiles[12 * 32 + 4] = 0x80;
    tiles[12 * 32 + 30] = 1;
    RoomFog_SolidAtlas(atlas);
    CHECK(Fnv(atlas, sizeof(atlas)) == 154420165u);
    CHECK(RoomFog_Hash(1, 0, 1) == 0.18996721506118774);
    CHECK(RoomFog_Hash(33, 7, 3) == 0.836562991142273);
    CHECK(RoomFog_Hash(1000, 19, 2) == 0.5291497707366943);
    CHECK(RoomFog_DoorTime(600) == 105);

    const FogRoom room = {512, 256, tiles, atlas};
    for (int d = 0; d < 2; d++) {
        static FogPath path;
        static float puff[DOOR_PUFFS][4], shape[DOOR_PUFFS][4];
        int box[4];
        double pts = 0;

        RoomFog_Trace(&room, want[d].dir, want[d].y0, want[d].y1, &path);
        CHECK(path.n == want[d].n && path.len == want[d].len);
        for (int i = 0; i < path.n; i++) {
            const double v[4] = {path.pt[i].x, path.pt[i].y, path.pt[i].fall,
                                 path.pt[i].lie};

            for (int k = 0; k < 4; k++) {
                pts += v[k] * (1.0 + (i * 4 + k) % 7);
            }
            CHECK(path.pt[i].x >= path.x0 && path.pt[i].x <= path.x1);
            CHECK(path.pt[i].y >= path.y0 && path.pt[i].y <= path.y1);
        }
        CHECK(fabs(pts - want[d].pts) < 1e-3);
        CHECK(fabs(Sum(path.floors[0], DOOR_COLS * 2) - want[d].floors) < 1e-3);

        static const FogHero away = {.x = -9999, .y = -9999};
        CHECK(d || !Hero(&path));
        RoomFog_DoorPuffs(&path, d + 1, 105, &away, puff, shape, box);
        CHECK(fabs(Sum(puff[0], DOOR_PUFFS * 4) - want[d].puff) < 1e-3);
        CHECK(fabs(Sum(shape[0], DOOR_PUFFS * 4) - want[d].shape) < 1e-3);
        CHECK(!memcmp(box, want[d].box, sizeof(box)));
        for (int i = 0; i < DOOR_PUFFS; i++) { // inside their box
            CHECK(puff[i][0] - shape[i][0] >= box[0]);
            CHECK(puff[i][0] + shape[i][0] <= box[2]);
            CHECK(puff[i][1] - shape[i][1] >= box[1]);
            CHECK(puff[i][1] + shape[i][1] <= box[3]);
            // and DOOR_REACH of the path
            CHECK(puff[i][0] - shape[i][0] >= path.x0 - DOOR_REACH);
            CHECK(puff[i][0] + shape[i][0] <= path.x1 + DOOR_REACH);
        }
        // no jump of a puff that shows, over its whole life
        for (int f = 1; f < 60 * 60; f++) {
            float was[DOOR_PUFFS][4];

            memcpy(was, puff, sizeof(was));
            RoomFog_DoorPuffs(
                &path, d + 1, RoomFog_DoorTime(f), &away, puff, shape, box);
            for (int i = 0; f > 1 && i < DOOR_PUFFS; i++) {
                CHECK(was[i][3] < .03f || puff[i][3] < .03f ||
                      (fabsf(puff[i][0] - was[i][0]) <= 3 &&
                       fabsf(puff[i][1] - was[i][1]) <= 3));
            }
        }
    }
    CHECK(strstr(FOG_DOOR_GLSL, "uDen = .25, uAsh = .02;"));
    CHECK(strstr(FOG_DOOR_GLSL, "uPuff[20]") && DOOR_PUFFS == 20);
    CHECK(strstr(FOG_DOOR_GLSL, "uFloor[32]") && DOOR_COLS == 32);
    CHECK(strstr(FOG_DOOR_GLSL, "uStir[32]"));
    CHECK(strstr(FOG_DOOR_GLSL, "uniform vec3 uHero;"));
    CHECK(strstr(FOG_DOOR_APPLY_GLSL, "void main()"));
    return 0;
}

int main(void) {
    static unsigned char noise[256 * 256 * 4], balls[256 * 64];
    // a pit, a pillar, a ceiling
    static const char room[8][9] = {
        "########", "##....##", "#......#", "#...#..#",
        "....#...", "....#...", "###.#..#", "###..###"};
    static const unsigned char ground[64] = {
        127, 127, 127, 127, 127, 127, 127, 127, 126, 126, 132, 255, 129,
        133, 126, 126, 125, 131, 131, 255, 128, 132, 132, 125, 124, 130,
        130, 255, 127, 131, 131, 124, 129, 129, 129, 255, 126, 130, 130,
        129, 128, 128, 128, 255, 125, 129, 129, 128, 127, 127, 127, 255,
        124, 128, 128, 127, 126, 126, 126, 255, 255, 127, 127, 126,
    };
    static const struct {
        float time, cam_y;
        float puff[FOG_PUFFS][4];
    } at[2] = {
        {100.0f,
         512,
         {
             {77, 123, 0.007, 0.595},  {67, 82, 0.408, 0.182},
             {83, -9, 0.026, 0.595},   {73, 104, 0.008, 0.595},
             {91, -40, 0.321, 0.479},  {69, 206, 0.274, 0.58},
             {79, 277, 0.02, 0.595},   {83, 22, 0.004, 0.85},
             {100, 226, 0.265, 0.841}, {95, 269, 0.119, 0.85},
             {72, 261, 0.119, 0.85},   {71, 269, 0.022, 0.85},
             {77, 239, 0.078, 0.85},   {74, 197, 0.001, 0.85},
             {54, 214, 0.449, 0.092},  {61, 0, 0.215, 1},
             {18, 133, 0.083, 1},      {48, 186, 0.078, 1},
             {79, 163, 0, 1},          {30, 240, 0.144, 1},
             {62, 112, 0.141, 1},      {12, 122, 0.316, 0.83},
             {44, 41, 0.205, 1},       {68, 33, 0.037, 1},
             {19, 261, 0.032, 1},      {53, 219, 0.044, 1},
             {77, 195, 0.03, 1},       {27, -24, 0.287, 0.941},
             {68, 46, 0.099, 1},       {13, -47, 0.218, 0.7},
             {24, 150, 0.36, 0.412},   {20, 106, 0.069, 0.7},
             {6, -21, 0.01, 0.7},      {28, 274, 0.008, 0.7},
             {-6, -3, 0.017, 0.7},     {-8, 67, 0.003, 0.7},
             {357, 185, 0.055, 0.595}, {329, 228, 0.138, 0.595},
             {341, 50, 0.075, 0.595},  {338, 171, 0.006, 0.595},
             {352, 104, 0.002, 0.595}, {348, 269, 0.05, 0.595},
             {338, 9, 0.322, 0.475},   {370, 158, 0.444, 0.108},
             {353, 84, 0.039, 0.85},   {355, -53, 0.022, 0.85},
             {337, 220, 0.008, 0.85},  {331, 223, 0.237, 0.85},
             {335, 289, 0.316, 0.704}, {363, 57, 0.177, 0.85},
             {349, 53, 0.004, 0.85},   {365, 27, 0.146, 1},
             {417, 203, 0.01, 1},      {379, -26, 0.276, 0.969},
             {353, 49, 0.236, 1},      {404, 18, 0.299, 0.899},
             {372, 195, 0.001, 1},     {420, 186, 0.408, 0.307},
             {387, -36, 0.247, 1},     {361, 24, 0.004, 1},
             {409, 299, 0.027, 1},     {371, 210, 0.102, 1},
             {337, -16, 0.388, 0.419}, {400, 105, 0.127, 1},
             {367, 234, 0.012, 1},     {403, 38, 0.194, 0.7},
             {407, 100, 0.076, 0.7},   {431, 223, 0.465, 0.037},
             {423, 278, 0.204, 0.7},   {409, 279, 0.007, 0.7},
             {394, -16, 0.001, 0.7},   {406, 26, 0.042, 0.7},
         }},
        {1033.7f,
         2865,
         {
             {56, 39, 0.382, 0.272},   {107, 266, 0.472, 0.021},
             {60, -48, 0.409, 0.18},   {76, 292, 0, 0.595},
             {81, 68, 0.144, 0.595},   {85, 276, 0.013, 0.595},
             {72, -15, 0.005, 0.595},  {91, 89, 0.126, 0.85},
             {106, 173, 0.383, 0.383}, {73, 43, 0.174, 0.85},
             {97, 251, 0.249, 0.85},   {66, 65, 0.076, 0.85},
             {90, -20, 0.125, 0.85},   {70, 100, 0.005, 0.85},
             {75, 221, 0.014, 0.85},   {60, -22, 0.059, 1},
             {18, 48, 0.416, 0.26},    {49, 175, 0.283, 0.952},
             {80, 244, 0.494, 0.002},  {29, 128, 0, 1},
             {63, 288, 0.036, 1},      {11, 18, 0.252, 1},
             {44, 236, 0.079, 1},      {68, 172, 0.364, 0.564},
             {19, -32, 0.142, 1},      {53, -28, 0.163, 1},
             {78, 185, 0.001, 1},      {27, 168, 0.084, 1},
             {68, 17, 0.236, 1},       {14, 106, 0.132, 0.7},
             {24, 120, 0.487, 0.006},  {20, -8, 0.197, 0.7},
             {6, 94, 0.045, 0.7},      {28, 141, 0.427, 0.144},
             {-6, 233, 0.264, 0.693},  {-8, 228, 0.441, 0.1},
             {347, 254, 0.034, 0.595}, {336, 86, 0.065, 0.595},
             {343, 16, 0.083, 0.595},  {334, 6, 0.118, 0.595},
             {342, 125, 0.052, 0.595}, {329, 18, 0.18, 0.595},
             {358, 254, 0.093, 0.595}, {327, 94, 0.485, 0.008},
             {339, 60, 0.18, 0.85},    {365, 258, 0.323, 0.673},
             {331, 51, 0.107, 0.85},   {348, -35, 0.09, 0.85},
             {355, 150, 0.081, 0.85},  {344, 143, 0.125, 0.85},
             {358, 52, 0.214, 0.85},   {365, 78, 0.012, 1},
             {417, -17, 0.493, 0.003}, {378, 61, 0.1, 1},
             {353, 106, 0.014, 1},     {405, 223, 0.376, 0.496},
             {372, 28, 0.407, 0.314},  {420, 272, 0.115, 1},
             {387, 104, 0.068, 1},     {361, -13, 0.213, 1},
             {409, 4, 0, 1},           {370, 109, 0.196, 1},
             {337, 220, 0.303, 0.883}, {400, 162, 0.191, 1},
             {366, 302, 0.107, 1},     {403, 290, 0.457, 0.055},
             {407, 87, 0.442, 0.095},  {431, 298, 0.006, 0.7},
             {423, 264, 0.045, 0.7},   {409, 191, 0.001, 0.7},
             {395, 262, 0.282, 0.668}, {406, 113, 0.267, 0.69},
         }},
    };
    unsigned char solid[64], out[64];
    float puff[FOG_PUFFS][4];

    RoomFog_Noise(noise);
    CHECK(Fnv(noise, sizeof(noise)) == 2783781524u);
    RoomFog_Balls(balls);
    CHECK(Fnv(balls, sizeof(balls)) == 3738520717u);

    for (int i = 0; i < 64; i++) {
        solid[i] = room[i / 8][i % 8] == '#';
    }
    RoomFog_Ground(solid, 8, 8, out);
    CHECK(!memcmp(out, ground, sizeof(ground)));

    for (int k = 0; k < 2; k++) {
        RoomFog_Puffs(noise, at[k].time, 85, 341, at[k].cam_y, 240, puff);
        for (int i = 0; i < FOG_PUFFS; i++) {
            // 1 px: floor() at a border
            CHECK(fabsf(puff[i][0] - at[k].puff[i][0]) <= 1);
            CHECK(fabsf(puff[i][1] - at[k].puff[i][1]) <= 1);
            CHECK(fabsf(puff[i][2] - at[k].puff[i][2]) <= .01f);
            CHECK(fabsf(puff[i][3] - at[k].puff[i][3]) <= .01f);
        }
    }

    // 288 rows: a puff (64 px each way) jumps only from edge to edge, unseen
    static float was[FOG_PUFFS][4];
    int jumps = 0;
    for (int f = 0; f < 6000; f++) {
        RoomFog_Puffs(noise, 100 + f / 60.0f, 85, 341, 0, 288, puff);
        for (int i = 0; i < FOG_PUFFS; i++) {
            const float *a = was[i], *b = puff[i];

            CHECK(b[1] >= -64 && b[1] <= 288 + 64);
            if (f && a[3] > .02f && b[3] > .02f && fabsf(b[1] - a[1]) > 2) {
                CHECK(fminf(a[1], b[1]) <= -63 && fmaxf(a[1], b[1]) >= 350);
                jumps++;
            }
        }
        memcpy(was, puff, sizeof(was));
    }
    CHECK(jumps > 0);

    // uMask: a puff is in a band when the shader's c.y is in the sprite on
    // one of its rows
    static const float times[] = {100, 357.3f, 1033.7f, 5000.25f};
    static const int heights[] = {224, 240, 270, 360, 480};
    static uint32_t mask[FOG_BANDS][4];
    int bits = 0, gainless = 0;
    for (int k = 0; k < 4 * 5; k++) {
        const int h = heights[k % 5];

        RoomFog_Puffs(noise, times[k / 5], 85, 341, 137.0f * k, h, puff);
        puff[k][3] = 0; // at least one that gains nothing
        const int shift = RoomFog_Masks(puff, h, mask);
        CHECK(shift >= 4 && (h - 1) >> shift < FOG_BANDS);
        for (int b = 0; b < FOG_BANDS; b++) {
            for (int n = 0; n < FOG_PUFFS; n++) {
                const int i = n % 36, guest = i < 15;
                const float big = (guest ? i < 7 : i >= 29) ? 2 : 1;
                int touches = 0;

                for (int row = b << shift; row < (b + 1) << shift && row < h;
                     row++) {
                    const float c = floorf((row + .5f - puff[n][1]) / big + 32);

                    touches |= c >= 0 && c < 64;
                }
                const int bit =
                    mask[b][n / 36 * 2 + !guest] >> (guest ? i : i - 15) & 1;

                CHECK(bit == (touches && puff[n][3] != 0));
                bits += bit;
                gainless += touches && puff[n][3] == 0;
            }
            CHECK(!(mask[b][0] >> 15) && !(mask[b][1] >> 21));
            CHECK(!(mask[b][2] >> 15) && !(mask[b][3] >> 21));
        }
    }
    CHECK(bits > 0 && gainless > 0);
    CHECK(strstr(FOG_CLOUD_GLSL, "uMask[24]") && FOG_BANDS == 24);

    // one reach for the puffs and the shaders
    CHECK(FOG_REACH == 19 && strstr(FOG_CLOUD_GLSL, "uReach = 19.,"));
    CHECK(strstr(FOG_APPLY_GLSL, "void main()"));
    if (Doors()) {
        return 1;
    }
    puts("room_fog_test: OK");
    return 0;
}
