// SPDX-License-Identifier: AGPL-3.0-or-later
// Offline test of src/pc/room_patch.c (the parser, Set/Clear, the hash, the
// entity rows, the built-in rows). tools/test/run.py t_room_patch builds it.
// room_patch.c is included, so the test sees its statics; room_patch_test_stub
// stands in for <game.h>.
#undef NDEBUG
#include "room_patch.c"
#include <assert.h>

s32 g_StageId = 1;
BgLayer g_BgLayers[1];
Tilemap g_Tilemap;

#define LEN5(a) ((int)(sizeof(a) / sizeof(u16)))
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

// a fresh room, no edits, no built-in rows (TestBuiltin turns them on)
static void Room(int layer) {
    s_count = s_entCount = 0;
    s_builtin = 0;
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

// --- entity rows -----------------------------------------------------------
// A room of 512 x 512 pixels with three entries: x, y, id word, slot word,
// params. A and C: id 10; B: id 11 with the "always" bits and a spawn flag.
#define HEAD 0xFFFE, 0xFFFE, 0, 0, 0
#define END 0xFFFF, 0xFFFF, 0, 0, 0
#define ENT_A 100, 300, 0x000A, 0x0000, 5
#define ENT_B 200, 100, 0xA00B, 0x0104, 0
#define ENT_C 400, 200, 0x000A, 0x0008, 5
static const u16 s_stockH[] = {HEAD, ENT_A, ENT_B, ENT_C, END};
static const u16 s_stockV[] = {HEAD, ENT_B, ENT_C, ENT_A, END};
static u16 s_h[LEN5(s_stockH)], s_v[LEN5(s_stockV)]; // the room's lists
static u16 *s_ph, *s_pv;                             // what the game reads

// InitRoomEntities of the room on screen
static void Lists(void) {
    memcpy(s_h, s_stockH, sizeof(s_h));
    memcpy(s_v, s_stockV, sizeof(s_v));
    s_ph = s_h, s_pv = s_v;
    RoomPatch_Layouts(&s_ph, &s_pv);
    // the stock lists are never written
    assert(!memcmp(s_h, s_stockH, sizeof(s_h)));
    assert(!memcmp(s_v, s_stockV, sizeof(s_v)));
}
static bool Stock(void) { return s_ph == s_h && s_pv == s_v; }
static bool Same(const u16* list, const u16* want, int words) {
    return !memcmp(list, want, words * sizeof(u16));
}
#define ENTS(rows) "{\"tiles\":[],\"entities\":[" rows "]}"

static void TestEntParser(void) {
    Room(0);
    assert(RoomPatch_Parse(ENTS("[1,0,0,10,5,100,300,450,50]")) == 0);
    assert(RoomPatch_EntCount() == 1 && s_ents[0].nx == 450 && s_ents[0].id == 10);
    // out of range or the wrong length: dropped
    assert(RoomPatch_Parse(ENTS("[1,0,3,10,5,1,1,1,1],[1,0,0,0,5,1,1,1,1],"
                                "[1,0,0,1024,5,1,1,1,1],[1,0,0,10,65536,1,1,1,1],"
                                "[1,0,0,10,5,32768,1,1,1],[1,0,0,10,5,1,1,-1,1],"
                                "[1,0,0,10,5,1,1,1,32768],[-1,0,0,10,5,1,1,1,1],"
                                "[1,0,0,10,5,1,1,1],[1,0,0,10,5,1,1,1,1,1]")) == 0);
    assert(RoomPatch_EntCount() == 0);
    assert(RoomPatch_Parse(ENTS("[32767,32767,2,1023,65535,32767,32767,32767,32767]")) == 0);
    assert(RoomPatch_EntCount() == 1);
    // version 1: objects, no build read them
    assert(RoomPatch_Parse("{\"version\":1,\"tiles\":[[1,0,0,1,1,5,101]],\"entities\":"
                           "[{\"stage\":1,\"layer\":0,\"id\":1,\"params\":2,"
                           "\"from\":[192,303],\"to\":[222,283]}]}") == 1);
    assert(RoomPatch_EntCount() == 0);
    // no "entities": the tile rows alone; a new text forgets the old rows
    RoomPatch_Parse(ENTS("[1,0,0,10,5,100,300,450,50]"));
    assert(RoomPatch_Parse("{\"tiles\":[]}") == 0 && RoomPatch_EntCount() == 0);
    // the Json text parses back to the same rows
    RoomPatch_Parse("{\"tiles\":[[1,0,0,1,1,5,101]],\"entities\":"
                    "[[1,0,0,10,5,100,300,450,50],[1,0,2,11,0,200,100,0,0]]}");
    {
        char copy[256];
        strcpy(copy, RoomPatch_Json());
        assert(strstr(copy, "\"version\":2") && strstr(copy, "[1,0,2,11,0,200,100,0,0]"));
        RoomPatch_Clear();
        assert(RoomPatch_Parse(copy) == 1 && RoomPatch_EntCount() == 2);
        assert(strcmp(RoomPatch_Json(), copy) == 0);
    }
}

static void TestEntApply(void) {
    // A moves, B goes, a copy of C comes: slots 0-3, 4-7 and 8-11 are taken
    // (an entry and its parts), so the copy gets slot 12 and no spawn flag
    static const u16 wantH[] = {HEAD, 10, 10, 0x000A, 12, 5, ENT_C,
                                450,  50, 0x000A, 0,  5, END};
    static const u16 wantV[] = {HEAD, 10,  10, 0x000A, 12, 5,
                                450,  50,  0x000A, 0,  5, ENT_C, END};
    static u16 big[(MAX_LIST + 1) * REC], table[] = {3, 0, 0, 0, 0};
    int i;

    Room(0);
    Lists(); // no rows: the room keeps its lists
    assert(Stock());
    RoomPatch_Parse(ENTS("[1,0,0,10,5,100,300,450,50],[1,0,2,11,0,200,100,0,0],"
                         "[1,0,1,10,5,400,200,10,10]"));
    Lists();
    assert(!Stock());
    assert(Same(s_ph, wantH, LEN5(wantH)) && Same(s_pv, wantV, LEN5(wantV)));
    Lists(); // the same again at the next load: no state is kept
    assert(Same(s_ph, wantH, LEN5(wantH)) && Same(s_pv, wantV, LEN5(wantV)));

    // another layer, another stage, a stitched room: the stock lists
    Reenter(3);
    Lists();
    assert(Stock());
    g_StageId = 2;
    Reenter(0);
    Lists();
    assert(Stock());
    g_StageId = 1;
    Reenter(-1);
    Lists();
    assert(Stock());
    // undo: no rows, the stock lists again
    Reenter(0);
    RoomPatch_Clear();
    Lists();
    assert(Stock() && RoomPatch_EntCount() == 0);

    // rows that do not fit are left out: no such entry (the place, the
    // params or the id differ), a place outside the room
    RoomPatch_Parse(ENTS("[1,0,0,10,5,101,300,7,7],[1,0,0,10,6,100,300,7,7],"
                         "[1,0,2,11,5,100,300,0,0],[1,0,0,10,5,100,300,512,7],"
                         "[1,0,1,10,5,100,300,7,512]"));
    Lists();
    assert(!Stock() && Same(s_ph, s_stockH, LEN5(s_stockH)));
    assert(Same(s_pv, s_stockV, LEN5(s_stockV)));
    // delete wins over a move of the same entry; the last move wins
    RoomPatch_Parse(ENTS("[1,0,2,11,0,200,100,0,0],[1,0,0,11,0,200,100,9,9],"
                         "[1,0,0,10,5,400,200,1,1],[1,0,0,10,5,400,200,300,2]"));
    Lists();
    {
        static const u16 want[] = {HEAD, ENT_A, 300, 2, 0x000A, 0x0008, 5, END};
        assert(Same(s_ph, want, LEN5(want)));
    }
    // a copy needs a slot with SLOT_TAIL free slots after it
    for (i = 0; i < LIST_SLOTS / 4; i++) { // every fourth slot is taken
        big[(i + 1) * REC + 2] = 0x000A, big[(i + 1) * REC + 3] = i * 4;
        big[(i + 1) * REC] = big[(i + 1) * REC + 1] = 100 + i;
    }
    big[0] = big[1] = 0xFFFE;
    big[(i + 1) * REC] = big[(i + 1) * REC + 1] = 0xFFFF;
    assert(FreeSlot(big, i) == -1 && FreeSlot(big, i - 1) == LIST_SLOTS - 4);

    // a table of random lists, or a list too long: the room keeps its lists
    RoomPatch_Parse(ENTS("[1,0,2,11,0,200,100,0,0]"));
    s_ph = table, s_pv = s_v;
    RoomPatch_Layouts(&s_ph, &s_pv);
    assert(s_ph == table && s_pv == s_v);
    for (i = 1; i < MAX_LIST; i++) {
        big[i * REC] = big[i * REC + 1] = 5;
    }
    big[MAX_LIST * REC] = big[MAX_LIST * REC + 1] = 0xFFFF;
    s_ph = s_pv = big;
    RoomPatch_Layouts(&s_ph, &s_pv);
    assert(s_ph == big && s_pv == big);
    big[(MAX_LIST - 1) * REC] = big[(MAX_LIST - 1) * REC + 1] = 0xFFFF;
    RoomPatch_Layouts(&s_ph, &s_pv); // the longest list that fits
    assert(s_ph != big && s_pv != big);
    RoomPatch_Clear();
}

// the page's edits of live entities become rows
static void TestEntEdit(void) {
    Room(0);
    Lists();
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 1, 1, 0) == 0); // no entry made it
    RoomPatch_OnLayoutEntity(70, &s_h[1 * REC]);               // A
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 99, 1, 1, 0) == 0); // another id now
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, -1, 1, 0) == 0);
    assert(RoomPatch_EntEdit(ENT_MOVE, 999, 10, 1, 1, 0) == 0);
    assert(RoomPatch_EntCount() == 0);
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 120, 310, 0) == 1);
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 130, 320, 0) == 1); // one row
    assert(strstr(RoomPatch_Json(), "\"entities\":[[1,0,0,10,5,100,300,130,320]]"));
    // a copy of the moved entity is a copy of its stock entry
    assert(RoomPatch_EntEdit(ENT_ADD, 70, 10, 50, 60, 80) == 1);
    assert(RoomPatch_EntEdit(ENT_MOVE, 80, 10, 55, 65, 0) == 1);
    assert(strstr(RoomPatch_Json(), ",[1,0,1,10,5,100,300,55,65]]"));
    assert(RoomPatch_EntEdit(ENT_ADD, 80, 10, 90, 91, 81) == 1); // a copy of the copy
    assert(strstr(RoomPatch_Json(), ",[1,0,1,10,5,100,300,90,91]]"));
    assert(RoomPatch_EntEdit(ENT_DELETE, 81, 10, 0, 0, 0) == 1); // its row goes
    assert(RoomPatch_EntEdit(ENT_DELETE, 81, 10, 0, 0, 0) == 0);
    assert(RoomPatch_EntCount() == 2);
    // back in its place: no row; the copy stays
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 100, 300, 0) == 1);
    assert(strstr(RoomPatch_Json(), "\"entities\":[[1,0,1,10,5,100,300,55,65]]"));
    // delete of a moved entity: one delete row with the stock key
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 7, 8, 0) == 1);
    assert(RoomPatch_EntEdit(ENT_DELETE, 70, 10, 0, 0, 0) == 1);
    assert(strstr(RoomPatch_Json(), ",[1,0,2,10,5,100,300,0,0]]"));
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 1, 1, 0) == 0); // it is gone

    // after a load of the room the entity comes from the changed entry: an
    // edit of the copy changes its row
    Lists();
    assert(s_ph[1 * REC] == 55 && s_ph[1 * REC + 3] == 12);
    RoomPatch_OnLayoutEntity(64 + 12, &s_ph[1 * REC]);
    assert(RoomPatch_EntEdit(ENT_MOVE, 64 + 12, 10, 56, 66, 0) == 1);
    assert(strstr(RoomPatch_Json(), "[1,0,1,10,5,100,300,56,66]"));
    assert(RoomPatch_EntCount() == 2);
    RoomPatch_OnLayoutEntity(64 + 12, NULL); // the page spawned into the slot
    assert(RoomPatch_EntEdit(ENT_MOVE, 64 + 12, 10, 1, 1, 0) == 0);
    // a stitched room keeps no rows
    RoomPatch_Clear();
    Reenter(-1);
    RoomPatch_OnLayoutEntity(70, &s_h[1 * REC]);
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 1, 1, 0) == 0);

    // move, copy, then delete of the first one: the delete row comes before
    // the copy row, and the copy is still made
    Room(0);
    Lists();
    RoomPatch_OnLayoutEntity(70, &s_h[1 * REC]);
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 120, 310, 0) == 1);
    assert(RoomPatch_EntEdit(ENT_ADD, 70, 10, 50, 60, 80) == 1);
    assert(RoomPatch_EntEdit(ENT_DELETE, 70, 10, 0, 0, 0) == 1);
    assert(strstr(RoomPatch_Json(),
                  "[[1,0,2,10,5,100,300,0,0],[1,0,1,10,5,100,300,50,60]]"));
    Lists();
    {
        static const u16 h[] = {HEAD, 50, 60, 0x000A, 12, 5, ENT_B, ENT_C, END};
        assert(Same(s_ph, h, LEN5(h)) && Same(s_pv, h, LEN5(h)));
    }
    // new rows under the room (the page's load or drop): the entries of
    // the live entities are not known until the room loads again
    RoomPatch_OnLayoutEntity(70, &s_ph[1 * REC]);
    RoomPatch_Clear();
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 1, 1, 0) == 0);
    RoomPatch_OnLayoutEntity(70, &s_h[1 * REC]);
    RoomPatch_Parse("{\"tiles\":[]}");
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 1, 1, 0) == 0);
}

static void TestEntHash(void) {
    u32 tiles, a, b;
    Room(0);
    RoomPatch_Parse("{\"tiles\":[[1,0,0,1,1,5,101]]}");
    tiles = RoomPatch_Hash();
    RoomPatch_Parse("{\"tiles\":[[1,0,0,1,1,5,101]],\"entities\":"
                    "[[1,0,0,10,5,100,300,450,50],[1,0,1,10,5,400,200,10,10]]}");
    a = RoomPatch_Hash();
    assert(a != 0 && a != tiles && a == RoomPatch_Hash());
    RoomPatch_Parse(ENTS("[1,0,0,10,5,100,300,450,50],[1,0,1,10,5,400,200,10,10]"));
    b = RoomPatch_Hash();
    assert(b != 0 && b != a && RoomPatch_Count() == 0); // entity rows alone count
    RoomPatch_Parse(ENTS("[1,0,0,10,5,100,300,450,51],[1,0,1,10,5,400,200,10,10]"));
    assert(RoomPatch_Hash() != b);
    // the order of entity rows is hashed: it decides the slots of copies
    RoomPatch_Parse(ENTS("[1,0,1,10,5,400,200,10,10],[1,0,0,10,5,100,300,450,50]"));
    assert(RoomPatch_Hash() != b);
    RoomPatch_Clear();
    assert(RoomPatch_Hash() == 0);
}

// The built-in rows: run.py makes the header of this test with
// tools/gen_room_patch.py from room_patch_test_stub/patches/tst.json
// (layer 5: a tile row 101 -> 555 at 1,1 and a move of A to 450,50).
static u32 s_seenBase; // printed at the end: run.py compares it with gen_room_patch.py
static void TestBuiltin(void) {
    static const u16 moved[] = {HEAD, ENT_B, ENT_C, 450, 50, 0x000A, 0, 5, END};
    static const u16 again[] = {HEAD, 20, 30, 0x000A, 0, 5, ENT_B, ENT_C, END};
    u32 base;
    Room(5);
    assert(RoomPatch_Get(0, 1, 1) == 101); // built-in rows off: stock
    Lists();
    assert(Stock() && RoomPatch_Hash() == 0);
    assert(strstr(RoomPatch_Json(), "\"base\":0,")); // no built-in rows: base 0

    s_builtin = 1;
    Reenter(5);
    Lists();
    assert(RoomPatch_Get(0, 1, 1) == 555 && Same(s_ph, moved, LEN5(moved)));
    base = RoomPatch_Hash();
    assert(base != 0 && RoomPatch_Count() == 0 && RoomPatch_EntCount() == 0);
    assert(strstr(RoomPatch_Json(), "\"tiles\":[],\"entities\":[]")); // not exported
    // the page and the file name the built-in rows they were made on
    s_seenBase = BaseHash();
    assert(s_seenBase == base); // no other rows: the same number
    {
        char want[64];
        sprintf(want, "\"base\":%u,\"tiles\"", (unsigned)s_seenBase);
        assert(strstr(RoomPatch_Json(), want));
    }
    Reenter(0); // another room: nothing
    Lists();
    assert(RoomPatch_Get(0, 1, 1) == 101 && Stock());

    // rows of the file come on top: their keys mean the room after the
    // built-in rows (the tile 555, A at 450,50)
    Reenter(5);
    assert(RoomPatch_Parse("{\"tiles\":[[1,5,0,1,1,777,555]],\"entities\":"
                           "[[1,5,0,10,5,450,50,20,30]]}") == 1);
    Lists();
    assert(RoomPatch_Get(0, 1, 1) == 777 && Same(s_ph, again, LEN5(again)));
    assert(RoomPatch_Hash() != base && RoomPatch_Hash() != 0);
    RoomPatch_Clear(); // the page's Drop all edits: the built-in room again
    Lists();
    assert(RoomPatch_Get(0, 1, 1) == 555 && Same(s_ph, moved, LEN5(moved)));
    assert(RoomPatch_Hash() == base);
    // an edit of the entity that the built-in row moved: a row on that place
    RoomPatch_OnLayoutEntity(64, &s_ph[3 * REC]);
    assert(RoomPatch_EntEdit(ENT_MOVE, 64, 10, 20, 30, 0) == 1);
    assert(strstr(RoomPatch_Json(), "[[1,5,0,10,5,450,50,20,30]]"));
    RoomPatch_Clear();

    // sotn.ini room_patch_builtin 1 -> 0 at run time (the page's ini.set, the
    // port menu): the built-in tiles are in the layer for good, so the key
    // acts at the next start (RoomPatch_Load reads it), not before
    g_RoomPatchBuiltin = 0;
    Reenter(5);
    assert(RoomPatch_Get(0, 1, 1) == 555 && RoomPatch_Hash() == base);
    Lists();
    assert(Same(s_ph, moved, LEN5(moved)));
    RoomPatch_Load(); // the start: no room_patch.json next to the test
    Reenter(5);
    Lists();
    assert(RoomPatch_Get(0, 1, 1) == 101 && Stock() && RoomPatch_Hash() == 0);
    g_RoomPatchBuiltin = 1; // and back on: at the next start
    assert(RoomPatch_Hash() == 0);
    RoomPatch_Load();
    assert(RoomPatch_Hash() == base);
    s_builtin = 0;
    g_RoomPatchBuiltin = 0;
}

// Twins: entries with the same id, params and place. The list by x and the
// list by y may hold them in another order: a row changes the one with the
// lowest slot word in both.
static void TestTwins(void) {
    static const u16 srcH[] = {HEAD, 100, 300, 0x000A, 0x0008, 5,
                               100, 300, 0x000A, 0x0000, 5, ENT_B, END};
    static const u16 srcV[] = {HEAD, ENT_B, 100, 300, 0x000A, 0x0000, 5,
                               100, 300, 0x000A, 0x0008, 5, END};
    static const u16 moveH[] = {HEAD, 100, 300, 0x000A, 0x0008, 5, ENT_B,
                                450, 50, 0x000A, 0x0000, 5, END};
    static const u16 moveV[] = {HEAD, 450, 50, 0x000A, 0x0000, 5, ENT_B,
                                100, 300, 0x000A, 0x0008, 5, END};
    static const u16 goneH[] = {HEAD, 100, 300, 0x000A, 0x0008, 5, ENT_B, END};
    static const u16 goneV[] = {HEAD, ENT_B, 100, 300, 0x000A, 0x0008, 5, END};
    static u16 h[LEN5(srcH)], v[LEN5(srcV)];
    u16 *ph, *pv;

    Room(0);
    RoomPatch_Parse(ENTS("[1,0,0,10,5,100,300,450,50]"));
    memcpy(h, srcH, sizeof(h)), memcpy(v, srcV, sizeof(v));
    ph = h, pv = v;
    RoomPatch_Layouts(&ph, &pv);
    assert(Same(ph, moveH, LEN5(moveH)) && Same(pv, moveV, LEN5(moveV)));
    // one delete row takes the lower slot in both lists, two take both
    RoomPatch_Parse(ENTS("[1,0,2,10,5,100,300,0,0]"));
    memcpy(h, srcH, sizeof(h)), memcpy(v, srcV, sizeof(v));
    ph = h, pv = v;
    RoomPatch_Layouts(&ph, &pv);
    assert(Same(ph, goneH, LEN5(goneH)) && Same(pv, goneV, LEN5(goneV)));
    RoomPatch_Parse(ENTS("[1,0,2,10,5,100,300,0,0],[1,0,2,10,5,100,300,0,0]"));
    memcpy(h, srcH, sizeof(h)), memcpy(v, srcV, sizeof(v));
    ph = h, pv = v;
    RoomPatch_Layouts(&ph, &pv);
    assert(ph[0 * REC] == 0xFFFE && ph[1 * REC + 1] == 100 && ph[2 * REC] == 0xFFFF);
    assert(pv[1 * REC + 1] == 100 && pv[2 * REC] == 0xFFFF);
    // a copy: both originals stay, the copy has a slot of its own
    RoomPatch_Parse(ENTS("[1,0,1,10,5,100,300,450,50]"));
    memcpy(h, srcH, sizeof(h)), memcpy(v, srcV, sizeof(v));
    ph = h, pv = v;
    RoomPatch_Layouts(&ph, &pv);
    assert(ph[1 * REC] == 100 && ph[2 * REC] == 100 && ph[3 * REC] == 200);
    assert(ph[4 * REC] == 450 && ph[4 * REC + 3] == 12 && ph[5 * REC] == 0xFFFF);
    assert(pv[1 * REC + 1] == 50 && pv[1 * REC + 3] == 12);
    RoomPatch_Clear();
}

// the game makes an entity again from its list entry (the view comes back):
// the edit of it is the same row, and the rows keep one key per entry
static bool KeysUnique(void) {
    int i, j;
    for (i = 0; i < s_entCount; i++) {
        for (j = i + 1; j < s_entCount; j++) {
            const Ent *a = &s_ents[i], *b = &s_ents[j];
            if (a->op != ENT_ADD && b->op != ENT_ADD && a->stage == b->stage &&
                a->layer == b->layer && a->id == b->id &&
                a->params == b->params && a->x == b->x && a->y == b->y) {
                return false;
            }
        }
    }
    return true;
}

static void TestEntRespawn(void) {
    int loads;
    Room(0);
    loads = RoomPatch_RoomLoads();
    Lists();
    assert(RoomPatch_RoomLoads() == loads + 1);
    RoomPatch_OnLayoutEntity(70, &s_h[1 * REC]); // A at its stock place
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 120, 310, 0) == 1);
    // away and back: made again from the stock list (it has no row yet)
    RoomPatch_OnLayoutEntity(70, &s_h[1 * REC]);
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 130, 320, 0) == 1);
    assert(RoomPatch_EntCount() == 1 && KeysUnique());
    assert(strstr(RoomPatch_Json(), "\"entities\":[[1,0,0,10,5,100,300,130,320]]"));
    // the page deletes it, the game makes it again, the page moves it
    assert(RoomPatch_EntEdit(ENT_DELETE, 70, 10, 0, 0, 0) == 1);
    RoomPatch_OnLayoutEntity(70, &s_h[1 * REC]);
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 140, 330, 0) == 1);
    assert(RoomPatch_EntCount() == 1 && KeysUnique());
    assert(strstr(RoomPatch_Json(), "\"entities\":[[1,0,0,10,5,100,300,140,330]]"));
    // the room loads again: the list holds the row's place; a new edit, then
    // the game makes the entity again from that place (not the row's now)
    Lists();
    assert(s_ph[1 * REC] == 140 && s_ph[1 * REC + 1] == 330);
    RoomPatch_OnLayoutEntity(70, &s_ph[1 * REC]);
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 150, 340, 0) == 1);
    RoomPatch_OnLayoutEntity(70, &s_ph[1 * REC]);
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 160, 350, 0) == 1);
    assert(RoomPatch_EntCount() == 1 && KeysUnique());
    assert(strstr(RoomPatch_Json(), "\"entities\":[[1,0,0,10,5,100,300,160,350]]"));
    // a place outside the room (512 x 512): no row
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 512, 0, 0) == 0);
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 0, 512, 0) == 0);

    // C (the same id and params as A) moved onto the stock place of A, which
    // went away: C's second move changes C's row, not A's
    Room(0);
    Lists();
    RoomPatch_OnLayoutEntity(70, &s_h[1 * REC]); // A
    RoomPatch_OnLayoutEntity(71, &s_h[3 * REC]); // C
    assert(RoomPatch_EntEdit(ENT_MOVE, 70, 10, 300, 300, 0) == 1);
    assert(RoomPatch_EntEdit(ENT_MOVE, 71, 10, 100, 300, 0) == 1);
    assert(RoomPatch_EntEdit(ENT_MOVE, 71, 10, 150, 150, 0) == 1);
    assert(RoomPatch_EntCount() == 2 && KeysUnique());
    assert(strstr(RoomPatch_Json(), "\"entities\":[[1,0,0,10,5,100,300,300,300],"
                                    "[1,0,0,10,5,400,200,150,150]]"));
    // the game makes C again from the list (its place there: 400,200)
    RoomPatch_OnLayoutEntity(71, &s_h[3 * REC]);
    assert(RoomPatch_EntEdit(ENT_MOVE, 71, 10, 160, 160, 0) == 1);
    assert(RoomPatch_EntCount() == 2 && KeysUnique());
    assert(strstr(RoomPatch_Json(), "[1,0,0,10,5,400,200,160,160]]"));

    // deleted, made again, copied: one copy row, the delete row is gone
    Room(0);
    Lists();
    RoomPatch_OnLayoutEntity(70, &s_h[1 * REC]);
    assert(RoomPatch_EntEdit(ENT_DELETE, 70, 10, 0, 0, 0) == 1);
    RoomPatch_OnLayoutEntity(70, &s_h[1 * REC]);
    assert(RoomPatch_EntEdit(ENT_ADD, 70, 10, 50, 60, 80) == 1);
    assert(strstr(RoomPatch_Json(), "\"entities\":[[1,0,1,10,5,100,300,50,60]]"));
    assert(RoomPatch_EntCount() == 1 && KeysUnique());
    RoomPatch_Clear();
}

int main(void) {
    TestParser();
    TestApply();
    TestStitched();
    TestSetClear();
    TestHash();
    TestEntParser();
    TestEntApply();
    TestEntEdit();
    TestEntHash();
    TestEntRespawn();
    TestTwins();
    TestBuiltin();
    printf("room_patch_test: ok base=%u\n", (unsigned)s_seenBase);
    return 0;
}
