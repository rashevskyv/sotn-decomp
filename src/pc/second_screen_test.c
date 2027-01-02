// SPDX-License-Identifier: AGPL-3.0-or-later
// Host test of second_screen.c on a made-up game state:
// python3 tools/test/run.py offline -k second_screen
#define SOTN_DATA_DIR "data"
#include "second_screen.c"
#include <assert.h>

GameState g_GameState;
u32 g_GameStep, g_GameEngineStep, g_GameTimer, g_RoomCount, g_QuickItem;
Stages g_StageId;
DemoMode g_DemoMode;
s32 g_CutsceneHasControl, g_IsMoviePlaying, g_PlayableCharacter, g_PlayerY;
bool g_canRevealMap, g_PauseAllowed;
Tilemap g_Tilemap;
PlayerStatus g_Status;
struct Cheats g_Cheat;
u8 g_CastleMap[0x800], g_CastleFlags[0x300], g_BmpCastleMap[0x20000];
u8 D_800A2BC0[16];
Accessory g_AccessoryDefs[90];
Equipment g_EquipDefs[ITEM_WOODLAND_SPELL + 1];
int g_JpCards, g_QuickEnabled, g_MinimapHints, g_CorridorArm;
int g_SecondScreen = 1, g_SecondItems, g_EasySpells = 1, g_ButtonSet;
u32 g_Timer;
Entity g_Entities[TOTAL_ENTITY_COUNT];
GameSettings g_Settings;
SpellDef g_SpellDefs[28];
SimpleSpells g_Simple;
u8 g_GfxEquipIcon[320 * 128];
u16 g_PalEquipIcon[320 * 16];
const u8 g_ButtonRgb[BUTTON_INKS][3];
s32 g_ExpNext[101];
const char* g_MenuStr[110];
bool IsAlucart(void) { return false; }
// no disc: the panel draws without its art
int FileReadToBuf(const char* name, void* dst, int offset, size_t maxlen) {
    return (void)name, (void)dst, (void)offset, (void)maxlen, -1;
}

static u8 colors[16 * 3];
const u8* PortMenu_MapColors(void) { return colors; }
const char* PortMenu_Glyph(char c) {
    return c > ' ' ? "###################################" : NULL;
}
const char* Lang_Port(int index) { return (void)index, NULL; }
const u8* Lang_MenuCellAny(int cell) { return (void)cell, NULL; }
int Lang_SjisCell(int ch) { return (ch & 0x7F) - 0x20; }
int Corridor_MapX(void) { return 0x80; }
int Rewind_Busy(void) { return 0; }
static MapHintSet hints;
const MapHintSet* MapHints_All(void) { return &hints; }

int Buttons_Rows(int set, int b, u8 px[11][16]) {
    memset(px, 0, 11 * 16);
    return (void)set, (void)b, 9;
}
static int s_ask, s_kind, s_id, s_why;
int SimpleSpells_Ask(int kind, int id) {
    s_ask++, s_kind = kind, s_id = id;
    return s_why;
}
void SimpleSpells_HighJumpMarks(u8 marks[2]) { marks[0] = 7, marks[1] = 2; }
void SimpleSpells_Marks(SpellIds spell, u8 marks[2]) {
    (void)spell;
    marks[0] = marks[1] = 0;
}
bool QuickItem_Eligible(u32 id) { return id > 0 && id < 5; }
const char* Castle_ZoneName(int stage) { return (void)stage, "Zone"; }
const char* Lang_Zone(int stage) { return (void)stage, NULL; }
const char* PortMenu_Move(int i, int* word, const char** en) {
    *word = -1, *en = "Move";
    return i < 20 ? "Dd>\x01" : NULL;
}

static int s_owned, s_known, s_last;
int Bestiary_Count(void) { return KILL_ENTRIES; }
bool Bestiary_Owned(void) { return s_owned; }
int Bestiary_Known(int* o) {
    for (int i = 0; i < s_known; i++) {
        o[i] = i * 2;
    }
    return s_known;
}
int Bestiary_First(void) { return s_known ? s_last : -1; }
static int s_shown = -1; // the entry the page asked for last
bool Bestiary_Info(int entry, BestiaryInfo* o) {
    memset(o, 0, sizeof(*o));
    o->entry = s_shown = entry;
    o->level = o->hp = -1;
    o->weak = ELEMENT_HOLY, o->strong = ELEMENT_FIRE;
    o->immune = ELEMENT_DARK, o->absorb = ELEMENT_ICE;
    o->drop[0] = (BestiaryDrop){0x81, 1, -1, false};
    o->drop[1] = (BestiaryDrop){0x82, 2, -1, true};
    return true;
}
const char* Bestiary_ElementName(int i) { return (void)i, "\xff"; }
const char* Bestiary_DropName(const BestiaryDrop* d) { return (void)d, "\xff"; }
u32 Bestiary_TotalKills(void) { return 3; }

static u8 out[MAX_W * MAX_H * 4];
static int serial;

// enough frames for one picture; 1 if it changed
static int Step(void) {
    const int was = serial;
    for (int i = 0; i < 6; i++) {
        SecondScreen_Frame();
    }
    serial = SecondScreen_Copy(out, serial);
    return serial != was;
}

static void Visit(int castle, int x, int y, int bits) {
    g_CastleMap[castle * 0x400 + y * 16 + x / 4] |= bits << (2 * (3 - x % 4));
}

static void Blue(int u, int v, int c) {
    g_BmpCastleMap[v * 128 + u / 2] |= c << (u & 1 ? 4 : 0);
}

int main(void) {
    static const char name[] = {'A' - 0x20, 'x' - 0x20, (char)0xFF};
    for (int i = 0; i < 16 * 3; i++) {
        colors[i] = i * 5;
    }
    g_MenuStr[0] = name;
    for (int i = 0; i < 8; i++) {
        g_SpellDefs[i].name = "Spell";
    }
    g_Status.hp = 50;
    g_Status.hpMax = 70;
    for (int i = 0; i <= ITEM_WOODLAND_SPELL; i++) {
        g_EquipDefs[i].name = name;
    }
    for (int i = 0; i < 90; i++) {
        g_AccessoryDefs[i].name = name;
    }
    g_GameState = Game_Play;
    g_GameStep = Play_Default;
    g_GameEngineStep = Engine_Normal;
    g_canRevealMap = g_PauseAllowed = true;
    g_StageId = STAGE_NO3;
    g_Tilemap.left = 10;
    g_Tilemap.top = 10;

    // no panel, then a wrong one
    assert(!Step());
    assert(SecondScreen_Enabled());
    SecondScreen_Open(200, 200);
    assert(!Step());

    // a visited cell, a bought cell, a secret passage in the visited one
    Visit(0, 10, 10, 1);
    Visit(0, 20, 10, 2);
    Blue(42, 42, 4);
    Blue(82, 42, 4);
    Blue(40, 42, 5); // the left wall of (10, 10)
    Blue(41, 42, 4);
    const u8 passage[] = {10, 10, WALL_LEFT, 7, 0xFF};
    memcpy(D_800A2BC0, passage, sizeof(passage));

    SecondScreen_Open(310, 270);
    assert(Step());
    assert(map_tex[42][42] == 4);
    assert(map_tex[42][82] == 3);
    assert(map_tex[42][40] == 5);
    assert(!Step()); // nothing changed
    g_CastleFlags[7] = 1;
    Step();
    assert(map_tex[42][40] == 4);

    // a map pin in a visited cell
    Visit(0, 14, 10, 1);
    hints.count = 1;
    hints.hint[0].cx = 14;
    hints.hint[0].cy = 10;
    g_MinimapHints = 1;
    assert(Step());
    int pins = 0;
    for (const u8* p = out; p < out + 310 * 270 * 4; p += 4) {
        pins += p[0] == 0xFF && p[1] == 0xD0 && p[2] == 0x20;
    }
    assert(pins > 0);
    g_MinimapHints = 0;

    // the inverted castle: turned, its own bank, the same cells
    g_StageId = STAGE_RNO3;
    Visit(1, 10, 10, 1);
    Blue(256 - 42, 256 - 42, 6);
    Visit(1, 53, 53, 1); // the passage of cell (10, 10), seen from the turn
    const u8 turned[] = {10, 10, WALL_LEFT, 7, 8};
    memcpy(D_800A2BC0, turned, sizeof(turned));
    assert(Step());
    assert(map_tex[42][42] == 6);
    assert(map_tex[214][216] == 5);
    g_CastleFlags[8] = 1;
    Step();
    assert(map_tex[214][216] == 4);

    // the pause menu numbers: base and gear, not the damage formula
    g_Status.statsBase[1] = 10;
    g_Status.statsEquip[1] = 3;
    g_Status.statsTotal[1] = 85;
    assert(HeroStat(1) == 13);

    // the map view by a tap in the window, the tabs
    assert(map_near);
    SecondScreen_Tap(150, 150);
    assert(Step() && !map_near && page == PAGE_MAP_);
    assert(Tabs() == NUM_PAGES - 1); // no bestiary, no Monsters tab
    assert(!Shown(PAGE_MONSTERS) && TabPage(3) == PAGE_POCKET);
    s_owned = 1;
    assert(Tabs() == NUM_PAGES);
    for (int i = 1; i < NUM_PAGES; i++) {
        u8 s[TEXT_MAX];
        int x, w;
        Tab(i, s, &x, &w);
        assert(x >= 0 && w > 0 && x + w <= 310);
        SecondScreen_Tap(x + w / 2, 5);
        assert(Step() && page == i);
    }
    SecondScreen_Tap(150, 150); // not the map page
    Step();
    assert(!map_near);

    // the monsters: follows the last kill, the arrows and the list, Last
    page = PAGE_MONSTERS;
    Draw(page); // no kill yet
    s_known = 5, s_last = 4;
    Draw(page);
    assert(s_shown == 4 && mon == -1);
    SecondScreen_Tap(300, 255); // next
    Step();
    assert(mon == 6 && s_shown == 6);
    SecondScreen_Tap(80, 255); // the list
    Step();
    assert(mon_list);
    SecondScreen_Tap(100, 70); // its first row
    Step();
    assert(!mon_list && mon == 0 && s_shown == 0);
    SecondScreen_Tap(220, 255); // Last
    Step();
    assert(mon == -1 && s_shown == 4);
    mon = 99; // not known, as after a rewind
    Draw(page);
    assert(mon == -1 && s_shown == 4);
    s_owned = 0; // another save: the tab goes
    Step();
    assert(page == PAGE_MAP_);

    // a tap on a spell asks for it
    page = PAGE_MOVES;
    Draw(page);
    SecondScreen_Tap(150, 70);
    Step();
    assert(s_ask == 1 && s_kind == ASK_CAST && s_id == 0);

    // the Pocket page: a tap puts, a tap on the present one empties
    g_QuickEnabled = 1;
    for (int i = 0; i < NUM_HAND_ORDER; i++) {
        g_Status.equipHandOrder[i] = i;
    }
    for (int i = 1; i < 30; i++) {
        g_Status.equipHandCount[i] = 2;
    }
    page = PAGE_POCKET;
    s_ask = 0;
    Draw(page);
    SecondScreen_Tap(20, 110);
    Step();
    assert(s_ask == 1 && s_kind == ASK_PUT && s_id == 1);
    // a put swaps entries of equipHandOrder: the places stay
    g_Status.equipHandOrder[1] = 2;
    g_Status.equipHandOrder[2] = 1;
    s_ask = 0;
    Draw(page);
    SecondScreen_Tap(20, 110);
    Step();
    assert(s_ask == 1 && s_id == 1);
    g_QuickItem = 1;
    Draw(page);
    SecondScreen_Tap(20, 60);
    Step();
    assert(s_ask == 2 && s_kind == ASK_PUT && s_id == 0);

    // use mode: what is in the Pocket goes back, a tap uses
    g_SecondItems = 1;
    s_ask = 0;
    SecondScreen_Frame();
    assert(s_ask == 1 && s_kind == ASK_PUT && s_id == 0);
    g_QuickItem = 0;
    Draw(page);
    SecondScreen_Tap(20, 70);
    Step();
    assert(s_ask == 2 && s_kind == ASK_USE && s_id == 1);
    // the last piece used: its place stays, and no longer takes a tap
    g_Status.equipHandCount[1] = 0;
    g_Simple.done = g_Timer + 1;
    g_Timer++;
    Step();
    SecondScreen_Tap(20, 70);
    Step();
    assert(s_ask == 2);
    SecondScreen_Tap(200, 70);
    Step();
    assert(s_ask == 3 && s_id == 2);
    asked.kind = 0;
    g_Status.equipHandCount[1] = 2;
    g_SecondItems = 0;

    // the next game frame answers: done, or "Not now"
    for (int kind = ASK_CAST; kind <= ASK_PUT; kind++) {
        for (int ok = 0; ok < 2; ok++) {
            msg_until = 0;
            Ask(kind, kind == ASK_CAST ? 0 : 1);
            assert(!Answer()); // the game has not run yet
            g_Simple.done = ok ? g_Timer + 1 : 0;
            g_Timer++;
            assert(Answer() && !Answer());
            const char* want = !ok                ? "Not now"
                               : kind == ASK_CAST ? "Cast:"
                               : kind == ASK_USE  ? "Used:"
                                                  : NULL;
            u8 w[TEXT_MAX];
            assert(want ? msg_until && !memcmp(msg[0], Ascii(w, want),
                                               strlen(want))
                        : !msg_until);
        }
    }

    // a list that fits again starts at its top
    scroll = 12;
    Clamp(14, 14);
    assert(!scroll);

    // the Toadstool has no "+0 HP"; a potion says what it raises
    u8 fx[TEXT_MAX], want[TEXT_MAX];
    g_EquipDefs[3].unk13 = 50;
    g_EquipDefs[3].description = "Poison";
    Effect(fx, 3, 0);
    assert(Len(fx) == 6);
    Effect(fx, 148, 0);
    assert(!memcmp(fx, Ascii(want, "STR for a time"), 15));

    // a low panel still has the effect lines of the worn items
    const int low[][2] = {{310, 246}, {288, 240}, {310, 270}};
    g_Status.equipment[0] = 10;
    g_EquipDefs[10].attack = 7;
    for (int i = 0; i < 3; i++) {
        W = low[i][0], H = low[i][1];
        int green = 0;
        Draw(PAGE_HERO);
        for (const u8* p = pic + 150 * W * 4; p < pic + W * H * 4; p += 4) {
            green += p[0] == 0x9C && p[1] == 0xF5 && p[2] == 0x8A;
        }
        assert(green > 0);
    }

    // a smaller panel, and a character with no Pocket tab
    SecondScreen_Open(288, 240);
    assert(Step());
    g_PlayableCharacter = 1;
    assert(Tabs() == NUM_PAGES - 2);
    page = PAGE_POCKET;
    Step();
    assert(page == PAGE_MAP_);
    page = PAGE_MOVES;
    Draw(page);
    SecondScreen_Tap(280, 230); // Down, in a long move list
    Step();
    assert(scroll > 0);

    // the title, a closed panel
    g_GameState = Game_Title;
    assert(Step());
    SecondScreen_Close();
    g_GameState = Game_Play;
    assert(!Step());
    puts("second screen ok");
    return 0;
}
