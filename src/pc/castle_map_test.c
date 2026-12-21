// SPDX-License-Identifier: AGPL-3.0-or-later
// cc -std=c99 -Wall -Wextra -Werror src/pc/castle_map_test.c && ./a.out
#include "castle_map.h"
#include <assert.h>
#include <stdio.h>

// a room 512 x 256 px: a floor at y 200 (spikes at x 400..431), a wall block
// x 240..271 down from y 100, a ledge x 300..363 at y 120, water at x 440..
// 511 above the floor (y 120..199)
static int Fx(void* ctx, int x, int y) {
    (void)ctx;
    if (y >= 200) {
        return x >= 400 && x < 432 ? CM_FX_SOLID | CM_FX_HURT : CM_FX_SOLID;
    }
    if ((x >= 240 && x < 272 && y >= 100) ||
        (x >= 300 && x < 364 && y >= 120 && y < 136)) {
        return CM_FX_SOLID;
    }
    return x >= 440 && y >= 120 ? CM_FX_WATER : 0;
}
static int Solid(void* ctx, int x, int y) { return Fx(ctx, x, y) & CM_FX_SOLID; }
static int Free(void* ctx, int x, int y) {
    return CastleMap_BodyFree(Fx, ctx, x, y);
}
static int Inside(void* ctx, int x, int y) {
    (void)ctx;
    return x >= 8 && x <= 504 && y >= 24 && y <= 224;
}
static int Never(void* ctx, int x, int y) {
    (void)ctx, (void)x, (void)y;
    return 0;
}

static void TestGoto(void) {
    char name[8];
    int room = -1;
    assert(CastleMap_ParseGoto("no1 10", name, &room));
    assert(!strcmp(name, "no1") && room == 10);
    assert(CastleMap_ParseGoto("  RNZ0   0 ", name, &room));
    assert(!strcmp(name, "RNZ0") && room == 0);
    assert(CastleMap_ParseGoto("st15 255", name, &room) && room == 255);
    assert(!CastleMap_ParseGoto("", name, &room));
    assert(!CastleMap_ParseGoto("no1", name, &room));
    assert(!CastleMap_ParseGoto("no1 ", name, &room));
    assert(!CastleMap_ParseGoto("no110", name, &room));
    assert(!CastleMap_ParseGoto("1no 3", name, &room));
    assert(!CastleMap_ParseGoto("no1 256", name, &room));
    assert(!CastleMap_ParseGoto("no1 1000", name, &room));
    assert(!CastleMap_ParseGoto("no1 3 4", name, &room));
    assert(!CastleMap_ParseGoto("toolongname 3", name, &room));
    assert(CastleMap_ParseGoto("abcdefg 9", name, &room) && !strcmp(name, "abcdefg"));
    assert(!CastleMap_ParseGoto("abcdefgh 9", name, &room)); // 8 letters: no room in name[8]
    assert(CastleMap_NameEq("NO1", "no1") && !CastleMap_NameEq("NO1", "no10"));
    assert(!CastleMap_NameEq("no", "no1"));
}

// the modules of tools/stitch_editor/candidates.json that the table can name
static int KnownStage(const char* name) {
    static const char* const known[] = {
        "are", "cat", "cen", "chi", "dai", "dre", "lib", "mad", "no0", "no1", "no2", "no3",
        "no4", "np3", "nz0", "nz1", "rare", "rcat", "rcen", "rchi", "rdai", "rlib", "rno0",
        "rno1", "rno2", "rno4", "rnz0", "rnz1", "rtop", "rwrp", "st0", "top", "wrp",
        "no0_sat", "no4_sat", "np3_sat", "rno0_sat", "rno4_sat"};
    size_t i;
    for (i = 0; i < sizeof(known) / sizeof(*known); i++) {
        if (!strcmp(known[i], name)) {
            return 1;
        }
    }
    return 0;
}

static void TestLabels(void) {
    int i;
    // candidates.json has no0 and no0_sat, and only a plain no1
    assert(CastleMap_LabelIs("no0", "NO0", 0));
    assert(!CastleMap_LabelIs("no0_sat", "NO0", 0));
    assert(!CastleMap_LabelIs("no0", "NO0", 1));
    assert(CastleMap_LabelIs("no0_sat", "NO0", 1));
    assert(CastleMap_LabelIs("no1", "NO1", 1) && CastleMap_LabelIs("no1", "NO1", 0));
    assert(!CastleMap_LabelIs("rno0", "NO0", 0) && !CastleMap_LabelIs("no0", "RNO0", 0));
    assert(!CastleMap_LabelIs("no", "NO0", 0) && !CastleMap_LabelIs("no0x", "NO0", 0));
    // the tables: rows inside the 64 x 64 map, in order
    assert(CM_LEN(g_CmKinds) > 100 && CM_LEN(g_CmSeams) > 50 && CM_LEN(g_CmFills) > 100);
    for (i = 0; i < CM_LEN(g_CmKinds); i++) {
        const CmKindRow* k = &g_CmKinds[i];
        assert(k->l <= k->r && k->t <= k->b && k->r < 64 && k->b < 64);
        assert(k->kind >= CM_SAVE && k->kind <= CM_REDIRECT);
    }
    for (i = 0; i < CM_LEN(g_CmKinds); i++) {
        assert(KnownStage(g_CmKinds[i].stage));
    }
    for (i = 0; i < CM_LEN(g_CmSeams); i++) {
        assert(KnownStage(g_CmSeams[i].stage));
        assert(g_CmSeams[i].cls <= CM_PAIR_LISTED); // 0..3: the colour of PairColor
        assert(g_CmSeams[i].x > 0 && g_CmSeams[i].x < 64);
        assert(g_CmSeams[i].y0 <= g_CmSeams[i].y1 && g_CmSeams[i].y1 < 64);
    }
    for (i = 0; i < CM_LEN(g_CmFills); i++) {
        assert(KnownStage(g_CmFills[i].stage));
        assert(g_CmFills[i].cls == CM_FILL_NEAR || g_CmFills[i].cls == CM_FILL_SEAMLESS);
        assert(g_CmFills[i].x < 64 && g_CmFills[i].row < 64 && g_CmFills[i].side < 2);
    }
    // the first kind row answers for each of its cells, and for no other stage
    {
        const CmKindRow* k = &g_CmKinds[0];
        char up[16];
        size_t n;
        for (n = 0; k->stage[n] && k->stage[n] != '_'; n++) {
            up[n] = k->stage[n] - (k->stage[n] >= 'a' ? 32 : 0);
        }
        up[n] = 0;
        assert(CastleMap_Kind(up, k->stage[n] == '_', k->l, k->t) == k->kind);
        assert(CastleMap_Kind(up, k->stage[n] == '_', k->r, k->b) == k->kind);
        assert(CastleMap_Kind("NONE", 0, k->l, k->t) == CM_NONE);
    }
}

static void TestColors(void) {
    int seen[CM_COLORS] = {0}, s;
    for (s = 0; s <= 0x0E; s++) { // a stage and its inverted twin
        assert(CastleMap_ColorIndex(s) == CastleMap_ColorIndex(s | 0x20));
        assert(!seen[CastleMap_ColorIndex(s)]++);
    }
    assert(!seen[CastleMap_ColorIndex(0x41)]++); // NO3 is not NO1
    assert(!seen[CastleMap_ColorIndex(0x4C)]++); // the Saturn stages
    assert(!seen[CastleMap_ColorIndex(0x4D)]++);
    assert(!seen[CastleMap_ColorIndex(0x4E)]++);
    assert(CastleMap_ColorIndex(0x6C) == CastleMap_ColorIndex(0x4C));
    assert(CastleMap_ColorIndex(0x1A) == 19 && CastleMap_ColorIndex(0x40) == 19);
    for (s = 0; s < 256; s++) {
        assert(CastleMap_ColorIndex(s) >= 0 && CastleMap_ColorIndex(s) < CM_COLORS);
    }
}

static void TestStand(void) {
    CmStand st = {Fx, Inside, NULL};
    int x = -1, y = -1;
    // the cell centre in the air over the floor: straight down, on the floor
    assert(CastleMap_FindSpot(CastleMap_StandOk, &st, 128, 128, 8, 256, &x, &y));
    assert(x == 128 && y >= 200 - 33 && y <= 200 - 26);
    assert(Free(NULL, x, y) && !Solid(NULL, x, y + 25) && Solid(NULL, x, y + 33));
    // inside the wall block: a spot out of it, on the floor or on the block
    assert(CastleMap_FindSpot(CastleMap_StandOk, &st, 256, 160, 8, 256, &x, &y));
    assert(Free(NULL, x, y) && Solid(NULL, x, y + 33) && Inside(NULL, x, y));
    // over the ledge: on the ledge, not on the floor under it
    assert(CastleMap_FindSpot(CastleMap_StandOk, &st, 332, 80, 8, 256, &x, &y));
    assert(x == 332 && y < 120 - 25);
    // nothing takes: no spot, the outputs stay
    x = y = -5;
    assert(!CastleMap_FindSpot(Never, NULL, 128, 128, 8, 64, &x, &y));
    assert(x == -5 && y == -5);
    // the start spot itself is the first one tried
    st.inside = Never;
    assert(!CastleMap_FindSpot(CastleMap_StandOk, &st, 128, 170, 8, 64, &x, &y));
    st.inside = Inside;
    assert(CastleMap_FindSpot(CastleMap_StandOk, &st, 128, 170, 8, 64, &x, &y));
    assert(x == 128 && y == 170);
    // a spike floor is no standing spot, plain floor 40 px beside it is
    assert(!CastleMap_StandOk(&st, 416, 170));
    assert(CastleMap_StandOk(&st, 380, 170));
    assert(CastleMap_FindSpot(CastleMap_StandOk, &st, 416, 170, 8, 256, &x, &y));
    assert((x < 400 || x >= 432) && !(Fx(NULL, x, y + 33) & CM_FX_HURT));
    // water at the body is no free spot (and no standing one), dry air beside it is
    assert(!Free(NULL, 470, 170) && !CastleMap_StandOk(&st, 470, 170));
    assert(Free(NULL, 420, 170));
    assert(CastleMap_FindSpot(CastleMap_StandOk, &st, 470, 170, 8, 256, &x, &y));
    assert(x < 440 && Free(NULL, x, y)); // the centre column is dry
}

// the nearest spot by the rule of CastleMap_FindSpot, tried one by one: the
// least distance, then the nearer column, the right before the left, the lower
// before the upper
static int Hash(void* ctx, int x, int y) {
    unsigned h = (unsigned)x * 73856093u ^ (unsigned)y * 19349663u ^ *(unsigned*)ctx * 83492791u;
    h ^= h >> 13, h *= 0x5bd1e995u, h ^= h >> 15;
    return h % 1000 < *((unsigned*)ctx + 1);
}
static int Brute(CmSpot ok, void* ctx, int sx, int sy, int step, int maxr, int* ox,
                 int* oy) {
    int dx, dy, found = 0, bd = 0, bax = 0, bsx = 0, bsy = 0;
    for (dx = -maxr / step * step; dx <= maxr; dx += step) {
        for (dy = -maxr / step * step; dy <= maxr; dy += step) {
            int d = dx * dx + dy * dy, ax = abs(dx), sxk = dx < 0, syk = dy < 0;
            int better = !found || d < bd || (d == bd && (ax < bax ||
                (ax == bax && (sxk < bsx || (sxk == bsx && syk < bsy)))));
            if (better && ok(ctx, sx + dx, sy + dy)) {
                found = 1, bd = d, bax = ax, bsx = sxk, bsy = syk;
                *ox = sx + dx, *oy = sy + dy;
            }
        }
    }
    return found;
}
// takes only the spot at offset ((int*)ctx)[0], [1] from (100, 100)
static int OnlyAt(void* ctx, int x, int y) {
    return x == 100 + ((int*)ctx)[0] && y == 100 + ((int*)ctx)[1];
}
// takes the four spots (+-16, 0), (0, +-16): all at one distance
static int Ring(void* ctx, int x, int y) {
    (void)ctx;
    return (abs(x) == 16 && y == 0) || (x == 0 && abs(y) == 16);
}
static void TestFindSpot(void) {
    static const int steps[] = {1, 3, 8};
    unsigned seed[2], n;
    for (n = 0; n < 300; n++) {
        int step = steps[n % 3], maxr = (int)(n * 7 % 61), sx = (int)(n * 13 % 50) - 25,
            sy = (int)(n * 29 % 50) - 25, ax = -1, ay = -1, bx = -2, by = -2;
        int fa, fb;
        seed[0] = n, seed[1] = n % 4 == 0 ? 5 : n % 4 == 1 ? 30 : n % 4 == 2 ? 120 : 400;
        fa = CastleMap_FindSpot(Hash, seed, sx, sy, step, maxr, &ax, &ay);
        fb = Brute(Hash, seed, sx, sy, step, maxr, &bx, &by);
        assert(fa == fb);
        assert(!fa || (ax == bx && ay == by));
    }
    // the edge of maxr: a lone spot on it is found, one step past is not
    {
        int x = 0, y = 0;
        assert(CastleMap_FindSpot(OnlyAt, &(int[]){24, -16}, 100, 100, 8, 24, &x, &y));
        assert(x == 124 && y == 84); // dx 24 = maxr, dy -16
        assert(!CastleMap_FindSpot(OnlyAt, &(int[]){32, 0}, 100, 100, 8, 24, &x, &y));
        assert(!CastleMap_FindSpot(OnlyAt, &(int[]){24, 0}, 100, 100, 8, 23, &x, &y));
        // maxr not a multiple of step: the last ring is the multiple under it
        assert(CastleMap_FindSpot(OnlyAt, &(int[]){16, 0}, 100, 100, 8, 20, &x, &y));
        assert(!CastleMap_FindSpot(OnlyAt, &(int[]){20, 0}, 100, 100, 8, 20, &x, &y));
    }
    // ties: the same distance, the nearer column first, then the right, then the lower
    {
        int x = 0, y = 0;
        assert(CastleMap_FindSpot(Ring, NULL, 0, 0, 8, 16, &x, &y)); // |dx| 0 first
        assert(x == 0 && y == 16);                                   // the lower of (0,+-16)
    }
}

static void TestScanChar(void) {
    assert(CastleMap_ScanChar(4) == 'a' && CastleMap_ScanChar(29) == 'z');
    assert(CastleMap_ScanChar(30) == '1' && CastleMap_ScanChar(38) == '9');
    assert(CastleMap_ScanChar(39) == '0' && CastleMap_ScanChar(44) == ' ');
    assert(!CastleMap_ScanChar(3) && !CastleMap_ScanChar(40) && !CastleMap_ScanChar(43) &&
           !CastleMap_ScanChar(45) && !CastleMap_ScanChar(-1) && !CastleMap_ScanChar(1000));
}

int main(void) {
    TestGoto();
    TestLabels();
    TestColors();
    TestStand();
    TestFindSpot();
    TestScanChar();
    printf("castle_map: ok (%d kinds, %d pairs, %d fills)\n", CM_LEN(g_CmKinds),
           CM_LEN(g_CmSeams), CM_LEN(g_CmFills));
    return 0;
}
