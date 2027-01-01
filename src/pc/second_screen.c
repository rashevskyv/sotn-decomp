// SPDX-License-Identifier: AGPL-3.0-or-later
// The second display: the castle map and the status, the relics, the items.
// View only: a tap picks a tab or turns a list, the game does not change.
// SOTN_SECOND_DUMP=<file.ppm> draws a 310x270 panel with no window and writes
// each page to a file on a change (the map, <file>.relics.ppm,
// <file>.items.ppm).
#include <game.h>
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../dra/dra.h"
#include "corridor.h"
#include "ini_keys.h"
#include "map_hints.h"
#include "minimap.h"
#include "rewind.h"
#include "second_screen.h"

extern bool g_canRevealMap;  // src/dra/dra_bss.h
extern u8 D_800A2BC0[];      // 5087C.c: the secret passages of the game map
const u8* PortMenu_MapColors(void);
const char* PortMenu_Glyph(char c);

enum {
    MIN_W = 288,
    MIN_H = 240,
    MAX_W = 800,
    MAX_H = 480,
    TAB_H = 24,   // 48 dp at scale 4: a finger
    SIDE_W = 54,  // the status column of the map page
    ROW_H = 12,
    TEXT_MAX = 40,
    ITEMS_MAX = 320,
    PAGE_MAP_ = 0,
    PAGE_RELICS,
    PAGE_ITEMS,
    // words of the port (tools/lang/uk/ua_port.json)
    W_HP = 77,
    W_POCKET = 380,
    W_ATT = 470, // 471 DEF, 472..475 STR CON INT LCK
    W_MAP = 660,
    W_LEVEL = 663,
    W_GOLD = 664,
    W_TIME = 659,
    W_MP = 960,
    W_HEARTS,
    W_ROOMS,
    W_RELICS,
    W_ITEMS,
    W_SPELLS,
    W_BAG,
    W_NEXT,
};

#define WHITE 0xF0F0F0
#define DIM 0x707078
#define GOLD 0xC8A860

// shared with the UI thread, under lock
static SDL_Mutex* lock;
static u8 shared[MAX_W * MAX_H * 4];
static int shared_serial, shared_ready, open_w, open_h, reopened;
static struct {
    short x, y;
} taps[4];
static int n_taps;
static SDL_AtomicInt is_open, is_enabled;

// the game thread only
static u8 pic[MAX_W * MAX_H * 4];
static int W, H, page, turn, n_turns = 1;
static u8 map_tex[256][256];
static int map_ok, map_inv, hero_ok, hero_x, hero_y;

int SecondScreen_Enabled(void) { return SDL_GetAtomicInt(&is_enabled); }

void SecondScreen_Open(int w, int h) {
    if (w < MIN_W || h < MIN_H || w > MAX_W || h > MAX_H) {
        fprintf(stderr, "[second] no panel of %dx%d\n", w, h);
        return;
    }
    if (!lock && !(lock = SDL_CreateMutex())) {
        return;
    }
    SDL_LockMutex(lock);
    open_w = w;
    open_h = h;
    reopened = 1;
    shared_ready = n_taps = 0;
    SDL_UnlockMutex(lock);
    SDL_SetAtomicInt(&is_open, 1);
}

void SecondScreen_Close(void) { SDL_SetAtomicInt(&is_open, 0); }

int SecondScreen_Copy(void* rgba, int serial) {
    if (!SDL_GetAtomicInt(&is_open)) {
        return serial;
    }
    SDL_LockMutex(lock);
    if (shared_ready && serial != shared_serial) {
        memcpy(rgba, shared, (size_t)open_w * open_h * 4);
        serial = shared_serial;
    }
    SDL_UnlockMutex(lock);
    return serial;
}

void SecondScreen_Tap(int x, int y) {
    if (!SDL_GetAtomicInt(&is_open)) {
        return;
    }
    SDL_LockMutex(lock);
    if (n_taps < (int)(sizeof(taps) / sizeof(*taps))) {
        taps[n_taps].x = x;
        taps[n_taps++].y = y;
    }
    SDL_UnlockMutex(lock);
}

// ---- drawing ----------------------------------------------------------------

static void Fill(int x, int y, int w, int h, u32 rgb) {
    int i;
    if (x < 0) {
        w += x, x = 0;
    }
    if (y < 0) {
        h += y, y = 0;
    }
    w = w > W - x ? W - x : w;
    h = h > H - y ? H - y : h;
    for (; h > 0; h--, y++) {
        u8* p = pic + (y * W + x) * 4;
        for (i = 0; i < w; i++, p += 4) {
            p[0] = rgb >> 16, p[1] = rgb >> 8, p[2] = rgb, p[3] = 255;
        }
    }
}

// one serif cell of the pause menu (8x11, 4 bits a pixel), else the 5x7 letter
static void Cell(int x, int y, int cell, u32 rgb) {
    const u8* rows = cell ? Lang_MenuCellAny(cell) : NULL;
    const char* g = !rows && cell ? PortMenu_Glyph(cell + 0x20) : NULL;
    int i, j;
    for (j = 0; rows && j < 11; j++) {
        for (i = 0; i < 8; i++) {
            if (rows[j * 4 + i / 2] >> (i & 1) * 4 & 15) {
                Fill(x + i, y + j, 1, 1, rgb);
            }
        }
    }
    for (j = 0; g && j < 7; j++) {
        for (i = 0; i < 5; i++) {
            if (g[j * 5 + i] == '#') {
                Fill(x + i + 1, y + j + 2, 1, 1, rgb);
            }
        }
    }
}

// Strings are menu cells with an 0xFF end.
static int Len(const u8* s) {
    int n = 0;
    while (s[n] != 0xFF && n < TEXT_MAX - 1) {
        n++;
    }
    return n;
}

static void Add(u8* out, const char* ascii) {
    int n = Len(out);
    while (*ascii && n < TEXT_MAX - 1) {
        out[n++] = (u8)*ascii++ - 0x20;
    }
    out[n] = 0xFF;
}

// the port word under uk and es, else the English text
static const u8* Word(u8* out, int word, const char* en) {
    const char* t = Lang_Port(word);
    int n = 0;
    out[0] = 0xFF;
    if (!t) {
        Add(out, en);
        return out;
    }
    while ((u8)t[n] != 0xFF && n < TEXT_MAX - 1) {
        out[n] = t[n];
        n++;
    }
    out[n] = 0xFF;
    return out;
}

// a relic or spell name: Shift-JIS, letters and space in one byte (as
// MenuDrawSjisName, src/dra/menu.c)
static const u8* Sjis(u8* out, const char* s) {
    int n = 0, ch, c;
    while (s && (u8)*s >= 8 && n < TEXT_MAX - 1) {
        ch = (u8)*s++;
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
              ch == ' ')) {
            if (!*s) {
                break;
            }
            ch = ch << 8 | (u8)*s++;
            if (ch == 0x8168 && s[0] && s[1]) {
                s += 2;
            }
        }
        c = Lang_SjisCell(ch);
        c = c > 0 && c < 0xFF ? c : 0;
        if (c || n) { // every other relic name starts with a space
            out[n++] = c;
        }
    }
    out[n] = 0xFF;
    return out;
}

// s in a field of w pixels: 8 px a letter, 7 when it does not fit, then cut
static void Text(int x, int y, const u8* s, int w, u32 rgb) {
    const int n = Len(s), step = n * 8 <= w ? 8 : 7;
    for (int i = 0; i < n && i * step + 7 <= w; i++) {
        Cell(x + i * step, y, s[i], rgb);
    }
}

static void Centred(int x, int w, int y, const u8* s, u32 rgb) {
    const int n = Len(s) * 8;
    Text(n < w ? x + (w - n) / 2 : x, y, s, w, rgb);
}

// ---- the map page -------------------------------------------------------------

// The map of the current castle, one texel a pixel, as the Select map shows it
// (OldMap, castle_view.c; the secret passages as DrawMinimap, port_menu.c)
static void BuildMap(void) {
    static u8 seen[sizeof(g_CastleMap) / 2], blue[256 * 128];
    static int seen_key = -1;
    const int inv = (g_StageId & STAGE_INVERTEDCASTLE_FLAG) != 0;
    const u8* bank = g_CastleMap + (inv ? sizeof(seen) : 0);
    const u8* bp = (const u8*)CASTLE_MAP_PTR;
    const u8* p;
    int n, secrets = 0;

    for (n = 0, p = D_800A2BC0; *p; p += 5, n++) {
        if (p[3 + inv] != 0xFF && g_CastleFlags[p[3 + inv]]) {
            secrets |= 1 << n;
        }
    }
    const int key = secrets << 1 | inv;
    map_inv = inv;
    if (map_ok && key == seen_key && !memcmp(seen, bank, sizeof(seen)) &&
        !memcmp(blue, bp, sizeof(blue))) {
        return;
    }
    seen_key = key;
    memcpy(seen, bank, sizeof(seen));
    memcpy(blue, bp, sizeof(blue));
    for (int y = 0; y < 256; y++) {
        for (int x = 0; x < 256; x++) { // the inverted castle: turned
            map_tex[y][x] =
                inv ? Minimap_Texel(bp, bank, true, 256 - x, 256 - y)
                    : Minimap_Texel(bp, bank, false, x, y);
        }
    }
    // an open secret passage in a visited cell: its wall texel takes the room
    // texel inside it
    for (n = 0, p = D_800A2BC0; *p; p += 5, n++) {
        const int u = 4 * p[0] + 2, v = 4 * p[1] + 2;
        const int du = p[2] == WALL_LEFT ? -1 : p[2] == WALL_RIGHT ? 1 : 0;
        const int dv = p[2] == WALL_TOP ? -1 : p[2] == WALL_BOTTOM ? 1 : 0;
        const int x = inv ? 256 - (u + 2 * du) : u + 2 * du;
        const int y = inv ? 256 - (v + 2 * dv) : v + 2 * dv;
        if ((secrets >> n & 1) &&
            (Minimap_CellBits(bank, inv ? 63 - p[0] : p[0],
                              inv ? 63 - p[1] : p[1]) & 1) &&
            x >= 0 && y >= 0 && x < 256 && y < 256) {
            map_tex[y][x] = Minimap_Texel(bp, bank, inv, u + du, v + dv);
        }
    }
    map_ok = 1;
}

// where the map is valid it follows the game, elsewhere it stays as it was
static void Follow(void) {
    if (g_GameState != Game_Play || g_DemoMode != Demo_None ||
        g_StageId == STAGE_ST0) {
        map_ok = hero_ok = 0;
        return;
    }
    if (g_GameStep != Play_Default ||
        (g_GameEngineStep != Engine_Normal && !g_CorridorArm) ||
        g_CutsceneHasControl || g_IsMoviePlaying) {
        return;
    }
    if (!g_canRevealMap) {
        hero_ok = 0; // a place with no map: the last map without the hero
        return;
    }
    if (!g_PauseAllowed) {
        return;
    }
    PortMenu_MapColors(); // the first call reads the VRAM: in play only
    BuildMap();
    const int x = g_Tilemap.left + (Corridor_MapX() >> 8);
    const int y = g_Tilemap.top + (g_PlayerY >> 8);
    if ((unsigned)x < MINIMAP_MAP_SIZE && (unsigned)y < MINIMAP_MAP_SIZE) {
        hero_x = x, hero_y = y, hero_ok = 1;
    }
}

// the first shown map pixel: centred when all fits, else around the hero
static int First(int view, int at) {
    const int max = 256 - view;
    return max <= 0     ? max / 2
           : at < view / 2 ? 0
           : at - view / 2 > max ? max : at - view / 2;
}

static void Map(void) {
    const int vw = W - SIDE_W, vh = H - TAB_H;
    if (!map_ok) {
        return;
    }
    const u8* rgb = PortMenu_MapColors();
    const int ox = First(vw, hero_ok ? 4 * hero_x + 2 : 128);
    const int oy = First(vh, hero_ok ? 4 * hero_y + 2 : 128);
    // the hero's cell breathes, in 4 steps
    const int a = 128 + (Minimap_Breath(g_GameTimer) - 128) / 33 * 42;
    for (int y = 0; y < vh; y++) {
        for (int x = 0; x < vw; x++) {
            const int u = ox + x, v = oy + y;
            if (u < 0 || v < 0 || u > 255 || v > 255) {
                continue;
            }
            const int k = map_tex[v][u] & 15;
            const int me = hero_ok && u >= 4 * hero_x && u <= 4 * hero_x + 4 &&
                           v >= 4 * hero_y && v <= 4 * hero_y + 4;
            if (!k) {
                continue;
            }
            int r = rgb[k * 3], g = rgb[k * 3 + 1], b = rgb[k * 3 + 2];
            if (me && k != 13 && k != 14) { // not the walls
                r += (255 - r) * a / 256;
                g += (255 - g) * a / 256;
                b += (255 - b) * a / 256;
            }
            Fill(x, TAB_H + y, 1, 1, r << 16 | g << 8 | b);
        }
    }
    if (!g_MinimapHints) {
        return;
    }
    const MapHintSet* hs = MapHints_All();
    for (int i = 0; i < hs->count; i++) {
        const MapHint* h = &hs->hint[i];
        const int x = 4 * h->cx - ox, y = 4 * h->cy - oy;
        if (x < 0 || y < 0 || x + 5 > vw || y + 5 > vh ||
            (hero_ok && h->cx == hero_x && h->cy == hero_y) ||
            !MapHints_Shown(h, map_inv, g_CastleMap)) {
            continue;
        }
        Fill(x + 2, TAB_H + y + 1, 1, 3, 0xFFD020);
        Fill(x + 1, TAB_H + y + 2, 3, 1, 0xFFD020);
    }
}

// one label and its value lines in the status column
static int Stat(int y, int word, const char* en, int value, int max) {
    u8 s[TEXT_MAX];
    char t[24];
    const int x = W - SIDE_W + 3, w = SIDE_W - 4;
    Text(x, y, Word(s, word, en), w, GOLD);
    snprintf(t, sizeof(t), "%d", value);
    s[0] = 0xFF;
    Add(s, t);
    Text(x, y += 11, s, w, WHITE);
    if (max >= 0) {
        snprintf(t, sizeof(t), "/%d", max);
        s[0] = 0xFF;
        Add(s, t);
        Text(x, y += 11, s, w, DIM);
    }
    return y + 14;
}

static void Status(void) {
    const int x = W - SIDE_W + 3, w = SIDE_W - 4;
    u8 s[TEXT_MAX];
    char t[24];
    int y = TAB_H + 4;
    Fill(W - SIDE_W, TAB_H, 1, H - TAB_H, 0x303040);
    y = Stat(y, W_HP, "HP", g_Status.hp, g_Status.hpMax);
    y = Stat(y, W_MP, "MP", g_Status.mp, g_Status.mpMax);
    y = Stat(y, W_HEARTS, "Heart", g_Status.hearts, g_Status.heartsMax);
    y = Stat(y, W_LEVEL, "Level", g_Status.level, -1);
    y = Stat(y, W_GOLD, "Gold", g_Status.gold, -1);
    y = Stat(y, W_ROOMS, "Rooms", g_RoomCount, -1);
    Text(x, y, Word(s, W_TIME, "Time"), w, GOLD);
    snprintf(t, sizeof(t), "%d:%02d", (int)g_Status.timerHours,
             (int)g_Status.timerMinutes);
    s[0] = 0xFF;
    Add(s, t);
    Text(x, y + 11, s, w, WHITE);
}

// ---- the lists ----------------------------------------------------------------

typedef struct {
    u8 name[TEXT_MAX];
    u32 rgb;
    short count; // 0: none
    char head;   // a line of its own
} Item;

static Item items[ITEMS_MAX];
static int n_items;

static Item* NewItem(u32 rgb, int count, int head) {
    Item* it = &items[n_items < ITEMS_MAX ? n_items++ : ITEMS_MAX - 1];
    it->rgb = rgb;
    it->count = count;
    it->head = head;
    it->name[0] = 0xFF;
    return it;
}

// the items in two columns from y down; a long list gets a "next" button
static void List(int y0) {
    int row = 0, col = 0, rows, i;
    static short at[ITEMS_MAX][2];
    for (i = 0; i < n_items; i++) {
        // a name too long for a column takes the whole line
        items[i].head |=
            Len(items[i].name) * 7 > W / 2 - (items[i].count ? 25 : 6);
        if (items[i].head && col) {
            row++, col = 0;
        }
        at[i][0] = row, at[i][1] = col;
        if (items[i].head || col) {
            row++, col = 0;
        } else {
            col = 1;
        }
    }
    row += col;
    rows = (H - y0) / ROW_H;
    if (row > rows) {
        rows = (H - y0 - TAB_H) / ROW_H;
    }
    rows = rows < 1 ? 1 : rows;
    n_turns = row > rows ? (row + rows - 1) / rows : 1;
    turn %= n_turns;
    for (i = 0; i < n_items; i++) {
        const Item* it = &items[i];
        const int r = at[i][0] - turn * rows;
        const int x = 4 + at[i][1] * (W / 2);
        const int y = y0 + r * ROW_H;
        int w = (it->head ? W : W / 2) - 6;
        if (r < 0 || r >= rows) {
            continue;
        }
        if (it->count) {
            u8 s[TEXT_MAX] = {0xFF};
            char t[8];
            snprintf(t, sizeof(t), "%d", it->count);
            Add(s, t);
            Text(x + w - Len(s) * 8, y, s, Len(s) * 8, DIM);
            w -= Len(s) * 8 + 3;
        }
        Text(x, y, it->name, w, it->rgb);
    }
    if (n_turns > 1) {
        u8 s[TEXT_MAX];
        char t[16];
        Word(s, W_NEXT, "Next");
        snprintf(t, sizeof(t), " %d/%d", turn + 1, n_turns);
        Add(s, t);
        Fill(2, H - TAB_H + 2, W - 4, TAB_H - 4, 0x202030);
        Centred(0, W, H - TAB_H + 7, s, WHITE);
    }
}

static void Relics(void) {
    n_items = 0;
    for (int i = 0; i < NUM_AVAIL_RELICS; i++) {
        if (g_Status.relics[i] & RELIC_FLAG_FOUND) {
            Item* it = NewItem(
                g_Status.relics[i] & RELIC_FLAG_ACTIVE ? WHITE : DIM, 0, 0);
            if (Lang_Port(400 + i)) { // the translated names, by relic
                Word(it->name, 400 + i, "");
            } else {
                Sjis(it->name, g_RelicDefs[i].name);
            }
        }
    }
    for (int i = 0, first = 1; i < NUM_SPELLS; i++) {
        const int spell = g_Status.spells[i] & 0x7F;
        if (!(g_Status.spells[i] & 0x80) || spell >= 28) {
            continue;
        }
        if (first) {
            Word(NewItem(GOLD, 0, 1)->name, W_SPELLS, "Spells");
            first = 0;
        }
        Sjis(NewItem(WHITE, 0, 0)->name, g_SpellDefs[spell].name);
    }
    List(TAB_H + 4);
}

static void Name(u8* out, const char* cells) {
    int n = 0;
    while (cells && (u8)cells[n] != 0xFF && n < TEXT_MAX - 1) {
        out[n] = cells[n];
        n++;
    }
    out[n] = 0xFF;
}

// STR CON INT LCK as the pause menu shows them (statsTotal is for damage)
static int HeroStat(int i) {
    return CHEAT_STAT(i) ? 999
                         : (int)(g_Status.statsBase[i] + g_Status.statsEquip[i]);
}

static void Items(void) {
    static const char* const stats[] = {
        "ATT", "DEF", "STR", "CON", "INT", "LCK"};
    u8 s[TEXT_MAX];
    char t[24];
    int y = TAB_H + 4, i;

    // worn: two hands, head, body, cloak, two rings; beside them the numbers
    for (i = 0; i < 7; i++) {
        const int empty = i < 2 ? !g_Status.equipment[i] : 0;
        const char* name =
            i < 2 ? g_EquipDefs[g_Status.equipment[i]].name
                  : g_AccessoryDefs[g_Status.wornEquipment[i - 2]].name;
        Name(s, name);
        Text(4, y + i * ROW_H, s, W - 76, empty ? DIM : WHITE);

        const int v = i < 2    ? (int)g_Status.attackHands[i]
                      : i == 2 ? (int)g_Status.defenseEquip
                               : HeroStat(i - 3);
        const int st = i < 2 ? 0 : i - 1; // ATT, ATT, DEF, STR CON INT LCK
        Word(s, st == 1 ? W_ATT + 1 : st ? W_ATT + st : W_ATT, stats[st]);
        snprintf(t, sizeof(t), " %d", v);
        Add(s, t);
        Text(W - 68, y + i * ROW_H, s, 66, GOLD);
    }
    // the numbers are the hero's, not the item's on the same line
    Fill(W - 71, TAB_H, 1, y + 7 * ROW_H - TAB_H, 0x303040);
    y += 7 * ROW_H;
    if (g_QuickEnabled && g_QuickItem) {
        const Equipment* e = &g_EquipDefs[g_QuickItem];
        Word(s, W_POCKET, "Pocket");
        Add(s, ": ");
        Text(4, y, s, W - 8, GOLD);
        const int x = 4 + Len(s) * 8;
        Name(s, e->name);
        if (e->isConsumable) {
            snprintf(t, sizeof(t), " %d",
                     g_Status.equipHandCount[g_QuickItem] + 1);
            Add(s, t);
        }
        Text(x, y, s, W - x - 2, WHITE);
    }
    y += ROW_H + 2;
    Fill(0, y, W, 1, 0x303040);
    Text(4, y + 3, Word(s, W_BAG, "Bag"), W - 8, GOLD);

    n_items = 0;
    for (i = 1; i < NUM_HAND_ITEMS; i++) {
        if (g_Status.equipHandCount[i]) {
            Name(NewItem(WHITE, g_Status.equipHandCount[i], 0)->name,
                 g_EquipDefs[i].name);
        }
    }
    for (i = 0; i < NUM_BODY_ITEMS; i++) {
        if (g_Status.equipBodyCount[i] && i != ITEM_EMPTY_HEAD &&
            i != ITEM_NO_ARMOR && i != ITEM_NO_CAPE &&
            i != ITEM_NO_ACCESSORY) {
            Name(NewItem(WHITE, g_Status.equipBodyCount[i], 0)->name,
                 g_AccessoryDefs[i].name);
        }
    }
    List(y + 3 + ROW_H + 2);
}

// ---- the frame ---------------------------------------------------------------

// only Alucard has relics and a bag; the prologue shows the status alone
static int HasTabs(void) {
    return g_PlayableCharacter == PLAYER_ALUCARD && g_StageId != STAGE_ST0;
}

static void Draw(int which) {
    static const char* const en[] = {"Map", "Relics", "Items"};
    static const int word[] = {W_MAP, W_RELICS, W_ITEMS};
    u8 s[TEXT_MAX];

    Fill(0, 0, W, H, 0);
    n_turns = 1;
    if (g_GameState != Game_Play || g_DemoMode != Demo_None) {
        s[0] = 0xFF;
        Add(s, "Castlevania");
        Centred(0, W, H / 2 - 16, s, GOLD);
        s[0] = 0xFF;
        Add(s, "Symphony of the Night");
        Centred(0, W, H / 2 + 2, s, DIM);
        return;
    }
    const int tabs = HasTabs() ? 3 : 1;
    which = tabs > 1 ? which : PAGE_MAP_;
    if (g_StageId != STAGE_ST0) {
        for (int i = 0; i < tabs; i++) {
            Fill(i * (W / 3) + 1, 1, W / 3 - 2, TAB_H - 2,
                 i == which ? 0x383858 : 0x181820);
            Centred(i * (W / 3) + 2, W / 3 - 4, 7, Word(s, word[i], en[i]),
                    i == which ? WHITE : DIM);
        }
    }
    if (which == PAGE_RELICS) {
        Relics();
    } else if (which == PAGE_ITEMS) {
        Items();
    } else {
        Map();
        Status();
    }
}

static void Dump(const char* path) {
    static const char* const end[] = {"", ".relics.ppm", ".items.ppm"};
    const int keep = turn, keep_turns = n_turns;
    for (int p = 0; p < 3; p++) {
        char name[1024];
        snprintf(name, sizeof(name), "%s%s", path, end[p]);
        FILE* f = fopen(name, "wb");
        if (!f) {
            continue;
        }
        Draw(p);
        fprintf(f, "P6\n%d %d\n255\n", W, H);
        for (int i = 0; i < W * H; i++) {
            fwrite(pic + i * 4, 1, 3, f);
        }
        fclose(f);
    }
    turn = keep, n_turns = keep_turns;
}

void SecondScreen_Frame(void) {
    static const char* dump;
    static int started, wait;
    struct {
        short x, y;
    } tap[4];
    int n, now = 0;

    // also with no panel: Java reads it to make or remove the window
    SDL_SetAtomicInt(&is_enabled, g_SecondScreen);
    if (!started) {
        started = 1;
        if ((dump = getenv("SOTN_SECOND_DUMP")) && *dump) {
            SecondScreen_Open(310, 270);
        } else {
            dump = NULL;
        }
    }
    if (!SDL_GetAtomicInt(&is_open) || !g_SecondScreen) {
        return;
    }
    SDL_LockMutex(lock);
    W = open_w, H = open_h;
    n = n_taps;
    n_taps = 0;
    memcpy(tap, taps, sizeof(tap));
    if (reopened) {
        reopened = 0;
        now = 1;
    }
    SDL_UnlockMutex(lock);

    for (int i = 0; i < n; i++, now = 1) {
        if (tap[i].y < TAB_H && HasTabs()) {
            const int p = tap[i].x / (W / 3);
            page = p < 0 ? 0 : p > 2 ? 2 : p;
            turn = 0;
        } else if (tap[i].y >= H - TAB_H && n_turns > 1) {
            turn = (turn + 1) % n_turns;
        }
    }
    // 10 times a second; a stage load or a rewind keeps the last picture
    if ((++wait < 6 && !now) || g_GameState == Game_NowLoading ||
        Rewind_Busy()) {
        return;
    }
    wait = 0;
    Follow();
    Draw(page);
    const size_t size = (size_t)W * H * 4;
    if (!now && shared_ready && !memcmp(pic, shared, size)) {
        return;
    }
    SDL_LockMutex(lock);
    if (W == open_w && H == open_h) {
        memcpy(shared, pic, size);
        shared_serial++;
        shared_ready = 1;
    }
    SDL_UnlockMutex(lock);
    if (dump) {
        Dump(dump);
    }
}
