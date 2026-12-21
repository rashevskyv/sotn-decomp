// SPDX-License-Identifier: AGPL-3.0-or-later
// cc -std=c99 -Wall -Wextra -Werror src/pc/castle_map_test.c && ./a.out
#include "castle_map.h"
#include <assert.h>
#include <stdio.h>

// a room 512 x 256 px: a floor at y 200, a wall block x 240..271 down from
// y 100, a ledge x 300..363 at y 120
static int Solid(void* ctx, int x, int y) {
    (void)ctx;
    return y >= 200 || (x >= 240 && x < 272 && y >= 100) ||
           (x >= 300 && x < 364 && y >= 120 && y < 136);
}
// the body of cheats.c InWall: head, centre and legs, 6 px to each side
static int Free(void* ctx, int x, int y) {
    int dx;
    for (dx = -6; dx <= 6; dx += 6) {
        if (Solid(ctx, x + dx, y - 16) || Solid(ctx, x + dx, y) ||
            Solid(ctx, x + dx, y + 16)) {
            return 0;
        }
    }
    return 1;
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
    assert(CastleMap_NameEq("NO1", "no1") && !CastleMap_NameEq("NO1", "no10"));
    assert(!CastleMap_NameEq("no", "no1"));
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
    for (i = 0; i < CM_LEN(g_CmSeams); i++) {
        assert(g_CmSeams[i].x > 0 && g_CmSeams[i].x < 64);
        assert(g_CmSeams[i].y0 <= g_CmSeams[i].y1 && g_CmSeams[i].y1 < 64);
    }
    for (i = 0; i < CM_LEN(g_CmFills); i++) {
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
    CmStand st = {Free, Solid, Inside, NULL};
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
}

int main(void) {
    TestGoto();
    TestLabels();
    TestColors();
    TestStand();
    printf("castle_map: ok (%d kinds, %d pairs, %d fills)\n", CM_LEN(g_CmKinds),
           CM_LEN(g_CmSeams), CM_LEN(g_CmFills));
    return 0;
}
