// SPDX-License-Identifier: AGPL-3.0-or-later
// Offline test of src/pc/room_patch.c (the parser, Set/Clear, the hash).
// room_patch.c is included, so the test sees its statics; room_patch_test_stub
// stands in for <game.h>.
#undef NDEBUG
#include "room_patch.c"
#include <assert.h>

s32 g_StageId = 1;
BgLayer g_BgLayers[1];
Tilemap g_Tilemap;

#define FGW 32 // 2 blocks of 16 tiles
static u16 s_fg[FGW * FGW];
static u16 s_bg[16 * 16];

// the room on screen again, stock tiles 100 + x; the edits stay
static void Reenter(int layer) {
    int i;
    for (i = 0; i < FGW * FGW; i++) {
        s_fg[i] = 100 + i % FGW;
    }
    memset(s_bg, 0, sizeof(s_bg));
    g_Tilemap.fg = s_fg, g_Tilemap.hSize = 2, g_Tilemap.vSize = 2;
    g_BgLayers[0].layout = s_bg, g_BgLayers[0].w = 1, g_BgLayers[0].h = 1;
    RoomPatch_OnRoomLayer(layer);
}

static void Room(int layer) { // a fresh room, no edits
    s_count = 0;
    g_StageId = 1;
    Reenter(layer);
}

static void TestParser(void) {
    char* big;
    int i, n;

    Room(0);
    // a bare '-' must not hang (the row has six numbers: dropped)
    assert(RoomPatch_Parse("{\"tiles\":[[1,0,0,-,2,3,4],[1,0,0,1,1,5,6]]}") == 1);
    assert(s_edits[0].tx == 1 && s_edits[0].tile == 5);
    assert(RoomPatch_Parse("{\"tiles\":[[-]]}") == 0);
    assert(RoomPatch_Parse("{\"tiles\":[[1,0,0,1,1,5,-") == 0); // cut text

    // strings hold '-' and '[' that are no data
    assert(RoomPatch_Parse("{\"tiles\":[[1,0,0,1,1,5,6],\"x-[\",[1,0,0,2,2,7,8]],"
                           "\"note\":\"a-[b\"}") == 2);
    assert(RoomPatch_Parse("{\"tiles\":[[1,0,0,1,1,5,6,\"7[\"]]}") == 1);
    assert(RoomPatch_Parse("{\"tiles\":[[1,\"-\",0,1,1,5,6]]}") == 0); // a string is no number
    assert(RoomPatch_Parse("{\"tiles\":[[1,0,0,1,1,5,6,\"\\\"[\"]]}") == 1); // escaped quote

    // more rows than the list holds
    big = malloc(5000 * 24 + 32);
    n = sprintf(big, "{\"tiles\":[");
    for (i = 0; i < 5000; i++) {
        n += sprintf(big + n, "%s[1,0,0,%d,%d,5,6]", i ? "," : "", i % 32, i / 32);
    }
    strcpy(big + n, "]}");
    assert(RoomPatch_Parse(big) == MAX_EDITS);
    free(big);

    // values out of range drop the row
    assert(RoomPatch_Parse("{\"tiles\":[[1,0,0,1,1,65536,6]]}") == 0);
    assert(RoomPatch_Parse("{\"tiles\":[[1,0,0,1,1,5,-1]]}") == 0);
    assert(RoomPatch_Parse("{\"tiles\":[[1,0,0,32768,1,5,6]]}") == 0);
    assert(RoomPatch_Parse("{\"tiles\":[[1,0,0,1,-1,5,6]]}") == 0);
    assert(RoomPatch_Parse("{\"tiles\":[[-1,0,0,1,1,5,6]]}") == 0);
    assert(RoomPatch_Parse("{\"tiles\":[[1,-1,0,1,1,5,6]]}") == 0); // layer -1
    assert(RoomPatch_Parse("{\"tiles\":[[1,0,0,1,1,5]]}") == 0);    // six numbers
    assert(RoomPatch_Parse("{\"tiles\":[[32767,32767,1,32767,32767,65535,65535]]}") == 1);

    // the "tiles" key
    assert(RoomPatch_Parse("{\"entities\":[[1,0,0,1,1,5,6]]}") == -1);
    assert(RoomPatch_Parse("{\"x\":\"tiles\",\"y\":[[1,0,0,1,1,5,6]]}") == -1);
    assert(RoomPatch_Parse("{\"tiles\" [[1,0,0,1,1,5,6]]}") == -1); // no colon
    assert(RoomPatch_Parse("{\"tiles\":5,\"y\":[1]}") == -1);        // no bracket
    assert(RoomPatch_Parse("{\"x\":\"tiles\",\"tiles\" :\n [[1,0,0,1,1,5,6]]}") == 1);
    assert(RoomPatch_Parse("") == -1);
}

static void TestApply(void) {
    // `was` must match the cell: a changed room keeps its tile
    Room(0);
    assert(RoomPatch_Parse("{\"tiles\":[[1,0,0,1,1,555,101],[1,0,0,2,1,556,999]]}") == 2);
    assert(RoomPatch_Get(0, 1, 1) == 555); // was 101: applied
    assert(RoomPatch_Get(0, 2, 1) == 102); // was 999, the cell holds 102: left
    // the same patch on the room again (a new load of it)
    Reenter(0);
    assert(RoomPatch_Get(0, 1, 1) == 555);

    // another layer or stage is not touched
    Reenter(3);
    assert(RoomPatch_Get(0, 1, 1) == 101);
    Reenter(0);
    RoomPatch_Clear(); // the edits of the room on screen are taken back
    assert(RoomPatch_Get(0, 1, 1) == 101);
    RoomPatch_Parse("{\"tiles\":[[1,0,0,1,1,555,101]]}");
    Reenter(0);
    assert(RoomPatch_Get(0, 1, 1) == 555);
    g_StageId = 2; // the same layer of another stage: not touched
    Reenter(0);
    assert(RoomPatch_Get(0, 1, 1) == 101);
    g_StageId = 1;
}

static void TestStitched(void) {
    // a stitched room (layer -1): nothing applies, nothing is set
    Room(-1);
    assert(RoomPatch_Parse("{\"tiles\":[[1,-1,0,1,1,555,101]]}") == 0);
    assert(RoomPatch_Parse("{\"tiles\":[[1,0,0,1,1,555,101]]}") == 1);
    RoomPatch_OnRoomLayer(-1);
    assert(RoomPatch_Get(0, 1, 1) == 101);
    assert(RoomPatch_Set(0, 1, 1, 7) == -1 && RoomPatch_Count() == 1);

    // a cell outside the layer
    Room(0);
    assert(RoomPatch_Get(0, 32, 0) == -1 && RoomPatch_Get(1, 16, 0) == -1);
    assert(RoomPatch_Set(0, -1, 0, 7) == -1 && RoomPatch_Count() == 0);
}

static void TestSetClear(void) {
    const char* json;
    Room(0);
    assert(RoomPatch_Count() == 0);
    assert(RoomPatch_Set(0, 4, 5, 700) == 104);
    assert(RoomPatch_Get(0, 4, 5) == 700 && RoomPatch_Count() == 1);
    assert(RoomPatch_Set(0, 4, 5, 701) == 700); // the same cell: one edit
    assert(RoomPatch_Count() == 1 && s_edits[0].was == 104);
    assert(RoomPatch_Set(1, 2, 2, 9) == 0);
    json = RoomPatch_Json();
    assert(strstr(json, "[1,0,0,4,5,701,104]") && strstr(json, "[1,0,1,2,2,9,0]"));
    // back to stock: the edit goes
    assert(RoomPatch_Set(0, 4, 5, 104) == 701);
    assert(RoomPatch_Count() == 1 && RoomPatch_Get(0, 4, 5) == 104);
    // Clear gives the stock tiles back
    assert(RoomPatch_Set(0, 7, 7, 800) == 107);
    RoomPatch_Clear();
    assert(RoomPatch_Count() == 0 && RoomPatch_Get(0, 7, 7) == 107);
    assert(RoomPatch_Get(1, 2, 2) == 0);
    // the Json text parses back to the same list
    RoomPatch_Set(0, 3, 3, 900);
    RoomPatch_Set(1, 5, 6, 12);
    json = RoomPatch_Json();
    {
        char copy[256];
        strcpy(copy, json);
        RoomPatch_Clear();
        assert(RoomPatch_Parse(copy) == 2);
        assert(RoomPatch_Get(0, 3, 3) == 900 && RoomPatch_Get(1, 5, 6) == 12);
        assert(strcmp(RoomPatch_Json(), copy) == 0);
    }
    // a full list refuses
    RoomPatch_Clear();
    {
        int x, y, ok = 0;
        for (y = 0; y < FGW && ok < MAX_EDITS; y++) {
            for (x = 0; x < FGW; x++) {
                ok += RoomPatch_Set(0, x, y, 5000) >= 0;
            }
        }
        assert(ok == FGW * FGW && RoomPatch_Count() == FGW * FGW);
        s_count = MAX_EDITS;
        assert(RoomPatch_Set(1, 1, 1, 3) == -1);
    }
}

static void TestHash(void) {
    u32 a, b;
    Room(0);
    assert(RoomPatch_Hash() == 0 && RoomPatch_Count() == 0); // empty: not mixed
    RoomPatch_Set(0, 4, 5, 700);
    a = RoomPatch_Hash();
    assert(a != 0 && a == RoomPatch_Hash());
    RoomPatch_Set(0, 4, 5, 701);
    assert(RoomPatch_Hash() != a); // another tile
    RoomPatch_Set(0, 4, 5, 700);
    RoomPatch_Set(0, 6, 5, 3);
    b = RoomPatch_Hash();
    assert(b != a);
    // the order of the rows does not matter
    RoomPatch_Clear();
    RoomPatch_Set(0, 6, 5, 3);
    RoomPatch_Set(0, 4, 5, 700);
    assert(RoomPatch_Hash() == b);
    // back to nothing: 0 again
    RoomPatch_Clear();
    assert(RoomPatch_Hash() == 0 && RoomPatch_Count() == 0);
}

int main(void) {
    TestParser();
    TestApply();
    TestStitched();
    TestSetClear();
    TestHash();
    puts("room_patch_test: ok");
    return 0;
}
