// SPDX-License-Identifier: AGPL-3.0-or-later
// The look of the panel (status strip, NEAR/WHOLE map, gilded frame, colours)
// is adapted from Symphony of the Night Dual (SotN-Dual) 0.41,
// commit 283f71a, https://github.com/Nihilspire/SotN-Dual
// Copyright (C) 2026 Nihilspire, AGPL-3.0. Changed for this port in 2027.
//
// The second display: tabs, a status strip and the page: the castle map, the
// hero, the moves, the monsters (once the bestiary is owned), the Pocket. A tap on a spell or an item asks the game
// (SimpleSpells_Ask); everything else stays in the panel.
// SOTN_SECOND_DUMP=<file.ppm> draws a 310x270 panel with no window and writes
// to files on a change: the near map, <file>.whole.ppm, <file>.hero.ppm,
// <file>.spells.ppm, <file>.strikes.ppm, <file>.monsters.ppm,
// <file>.pocket.ppm.
#include <game.h>
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../dra/dra.h"
#include "bestiary.h"
#include "elements.h"
#include "saturn_bestiary.h"
#include "corridor.h"
#include "ini_keys.h"
#include "map_hints.h"
#include "minimap.h"
#include "pc.h"
#include "rewind.h"
#include "second_screen.h"
#include "simple_spells.h"

extern bool g_canRevealMap;  // src/dra/dra_bss.h
extern u8 D_800A2BC0[];      // 5087C.c: the secret passages of the game map
const u8* PortMenu_MapColors(void);
const char* PortMenu_Glyph(char c);
const char* Castle_ZoneName(int stage); // cheats.c
extern int g_EasySpells;

enum {
    MIN_W = 288,
    MIN_H = 240,
    MAX_W = 800,
    MAX_H = 480,
    TAB_H = 24,   // 48 dp at scale 4: a finger
    PAGE_Y = 43,  // under the tabs and the status strip
    // the map window; the page box of the hero is the same
    VIEW_X = 2,
    VIEW_Y = PAGE_Y + 2,
    ROW_H = 12,
    TEXT_MAX = 64,
    PAGE_MAP_ = 0,
    PAGE_HERO,
    PAGE_MOVES,
    PAGE_MONSTERS,
    PAGE_POCKET,
    NUM_PAGES,
    // F_GAME.BIN: the portrait of the Start menu (8 bpp, 64x96) and its
    // colours, the gilded frame (block 29, 4 bpp) and its colours
    PORTRAIT_W = 64,
    PORTRAIT_H = 96,
    PORTRAIT_AT = 0x24000,
    PORTRAIT_PAL_AT = 0x40A00,
    FRAME_AT = 0x3A000,
    FRAME_PAL_AT = 0x40E60,
    // words of the port (tools/lang/uk/ua_port.json); 105.. and 470.. are
    // made by sotn_lang.py from the pack
    W_HP = 77,
    W_EXP = 105,
    W_NEXT_LEVEL = 106,
    W_KILLS = 111,
    W_POCKET = 380,
    W_LV = 76,       // 79 Exp: the words of the Start menu's bestiary
    W_EXP_LONG = 79,
    W_STRONG = 83,
    W_IMMUNE,
    W_WEAK,
    W_ABSORB,
    W_RICHTER = 45, // 46 Maria
    W_MOVES = 518,
    W_ATT = 470, // 471 DEF, 472..475 STR CON INT LCK
    W_TIME = 659,
    W_MAP = 660,
    W_LEVEL = 663,
    W_GOLD = 664,
    W_MP = 960,
    W_HEARTS,
    W_ROOMS,
    W_NEAR = 980,
    W_WHOLE,
    W_HERO = 990,
    W_SPELLS = 965,
    W_ITEMS = 992,
    W_STRIKES,
    W_NOT_LEARNED,
    W_NOT_NOW,
    W_BAT_ONLY,
    W_WOLF_ONLY,
    W_OWN_FORM,
    W_NO_MP,
    W_CAST,
    W_USED,
    W_THROWN,
    W_POCKET_EMPTY,
    W_PUT,
    W_TAP_USES,
    W_POCKET_OFF,
    W_WOLF,
    W_BAT,
    W_OR,
    W_UP,
    W_DOWN,
    W_LIST = 1038, // 1012.. are the Pocket's words
    W_LAST,
    W_FOUND,
};

// the colours of SotN-Dual
#define WHITE 0xFFFFFF
#define YELLOW 0xFFD866
#define CYAN 0x9FC8FF
#define RED 0xFF6A5A
#define GREY 0x8A8AA8
#define BLUE 0x6890FF
#define GREEN 0x9CF58A
#define ORANGE 0xE0A878
#define EDGE 0xC8884A
#define EDGE_DARK 0x3A1C08

// shared with the UI thread, under lock
static SDL_Mutex* lock;
// pic, shared, bg: one block, made when a panel first opens and kept. A
// build with no panel pays nothing for them.
static u8* shared;
static int shared_serial, shared_ready, open_w, open_h, reopened;
static struct {
    short x, y;
} taps[4];
static int n_taps;
static SDL_AtomicInt is_open, is_enabled;

// the game thread only
static u8 *pic, *bg;
static int W, H, page, map_near = 1;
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
    if (!pic) {
        const size_t size = MAX_W * MAX_H * 4;
        u8* block = calloc(3, size);
        if (!block) {
            fprintf(stderr, "[second] no memory for the panel\n");
            return;
        }
        pic = block;
        shared = block + size;
        bg = block + size * 2;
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

static int Mix(int a, int b, int k, int n) {
    const int r = (a >> 16 & 0xFF) + ((b >> 16 & 0xFF) - (a >> 16 & 0xFF)) * k / n;
    const int g = (a >> 8 & 0xFF) + ((b >> 8 & 0xFF) - (a >> 8 & 0xFF)) * k / n;
    const int l = (a & 0xFF) + ((b & 0xFF) - (a & 0xFF)) * k / n;
    return r << 16 | g << 8 | l;
}

// from `top` at the first line to `bottom` at the last
static void Gradient(int x, int y, int w, int h, u32 top, u32 bottom) {
    for (int i = 0; i < h; i++) {
        Fill(x, y + i, w, 1, Mix(top, bottom, i, h > 1 ? h - 1 : 1));
    }
}

// a 1 px frame round the rectangle, outside it
static void Line(int x, int y, int w, int h, u32 rgb) {
    Fill(x - 1, y - 1, w + 2, 1, rgb);
    Fill(x - 1, y + h, w + 2, 1, rgb);
    Fill(x - 1, y, 1, h, rgb);
    Fill(x + w, y, 1, h, rgb);
}

static void Box(int x, int y, int w, int h, u32 top, u32 bottom) {
    Line(x - 1, y - 1, w + 2, h + 2, EDGE_DARK);
    Line(x, y, w, h, EDGE);
    Gradient(x, y, w, h, top, bottom);
}

// the page background: round from the middle, a little high
static void Background(void) {
    static int bw, bh;
    if (bw != W || bh != H) {
        const int cx = W / 2, cy = H * 2 / 5;
        const float rx = (W - cx) * (W - cx) * 2.0f;
        const float ry = (H - cy) * (H - cy) * 2.0f;
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) {
                // on the squared distance: the stop at 70% is 0.49
                int t = 1000 * ((x - cx) * (x - cx) / rx +
                                (y - cy) * (y - cy) / ry);
                t = t > 1000 ? 1000 : t;
                Fill(x, y, 1, 1,
                     t < 490 ? Mix(0x0C0C2A, 0x04040E, t, 490)
                             : Mix(0x04040E, 0, t - 490, 510));
            }
        }
        memcpy(bg, pic, (size_t)W * H * 4);
        bw = W, bh = H;
    }
    memcpy(pic, bg, (size_t)W * H * 4);
}

// ---- the art of the player's disc ---------------------------------------------

static u8 portrait[PORTRAIT_W * PORTRAIT_H], frame[0x2000];
static u16 portrait_pal[256], frame_pal[16];
static int art; // 0 not read yet, 1 read, -1 not there

static int Art(void) {
    static const struct {
        void* dst;
        int at, size;
    } part[] = {
        {portrait, PORTRAIT_AT, sizeof(portrait)},
        {portrait_pal, PORTRAIT_PAL_AT, sizeof(portrait_pal)},
        {frame, FRAME_AT, sizeof(frame)},
        {frame_pal, FRAME_PAL_AT, sizeof(frame_pal)},
    };
    if (!art) {
        art = 1;
        for (int i = 0; i < (int)(sizeof(part) / sizeof(*part)); i++) {
            if (FileReadToBuf(SOTN_DATA_DIR "/BIN/F_GAME.BIN", part[i].dst,
                              part[i].at, part[i].size) < 0) {
                fprintf(stderr, "[second] no F_GAME.BIN art\n");
                art = -1;
                break;
            }
        }
    }
    return art > 0;
}

// a 15-bit colour of the disc, darker by k / 32
static u32 Rgb15(u16 c, int k) {
    const int r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
    return (r << 3 | r >> 2) * k / 32 << 16 | (g << 3 | g >> 2) * k / 32 << 8 |
           (b << 3 | b >> 2) * k / 32;
}

// the portrait as the Start menu draws it: the lower third fades out
static void Portrait(int x, int y) {
    if (!Art()) {
        return;
    }
    for (int j = 0; j < PORTRAIT_H; j++) {
        const int k = j < PORTRAIT_H - 32 ? 32 : PORTRAIT_H - j;
        for (int i = 0; i < PORTRAIT_W; i++) {
            const u16 c = portrait_pal[portrait[j * PORTRAIT_W + i]];
            if (c) {
                Fill(x + i, y + j, 1, 1, Rgb15(c, k));
            }
        }
    }
}

// one w x h part of the frame block at (u, v), mirrored as asked
static void Piece(int x, int y, int u, int v, int w, int h, int fx, int fy) {
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            const int at = (v + (fy ? h - 1 - j : j)) * 128 + u +
                           (fx ? w - 1 - i : i);
            const u16 c = frame_pal[frame[at / 2] >> (at & 1) * 4 & 15];
            if (c) {
                Fill(x + i, y + j, 1, 1, Rgb15(c, 32));
            }
        }
    }
}

// the gilded frame of the map window, else a plain border of 2 px
static void Gilded(int x, int y, int w, int h) {
    if (!Art()) {
        Line(x + 1, y + 1, w - 2, h - 2, EDGE);
        Line(x + 2, y + 2, w - 4, h - 4, EDGE);
        return;
    }
    for (int i = x + 32; i < x + w - 32; i += 16) {
        const int n = x + w - 32 - i < 16 ? x + w - 32 - i : 16;
        Piece(i, y, 81, 100, n, 8, 0, 0);
        Piece(i, y + h - 8, 81, 100, n, 8, 0, 1);
    }
    for (int i = y + 32; i < y + h - 32; i += 8) {
        const int n = y + h - 32 - i < 8 ? y + h - 32 - i : 8;
        Piece(x, i, 65, 98, 8, n, 0, 0);
        Piece(x + w - 8, i, 65, 98, 8, n, 1, 0);
    }
    for (int i = 0; i < 4; i++) { // the corners last
        Piece(i & 1 ? x + w - 32 : x, i & 2 ? y + h - 32 : y, 65, 65, 32, 32,
              i & 1, i >> 1);
    }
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

// the first shown of 256 map texels, view of them on the screen: inside the
// bounds lo..hi, else centred on them
static int First(int view, int lo, int hi, int at) {
    if (hi - lo <= view) {
        return (lo + hi - view) / 2;
    }
    const int first = at - view / 2;
    return first < lo ? lo : first > hi - view ? hi - view : first;
}

static int Blink(void) { return (g_GameTimer & 16) != 0; }

// what a tap on the last picture does
enum {
    A_TAB,
    A_MAP,
    A_SUB,
    A_SPELL,
    A_ITEM,
    A_SCROLL,
    A_SHOW,
    A_MON,  // arg: the entry, -1: follow the last killed
    A_LIST,
};
static struct {
    short x, y, w, h, act, arg;
} hit[48];
static int n_hit;

static void Hit(int x, int y, int w, int h, int act, int arg) {
    if (n_hit < (int)(sizeof(hit) / sizeof(*hit))) {
        hit[n_hit].x = x, hit[n_hit].y = y, hit[n_hit].w = w;
        hit[n_hit].h = h, hit[n_hit].act = act, hit[n_hit++].arg = arg;
    }
}

static void Cells(u8* out, const char* cells);
static const u8* Ascii(u8* out, const char* text);
static void Button(int x, int y, int w, const u8* s, int on, int act, int arg);

static void Map(void) {
    const int vw = W - 2 * VIEW_X, vh = H - VIEW_Y - 2;
    Box(VIEW_X, VIEW_Y, vw, vh, 0x000014, 0x000014);
    if (!map_ok) {
        Gilded(VIEW_X, VIEW_Y, vw, vh);
        return;
    }
    // NEAR needs the hero; WHOLE shows all that is drawn
    const int near_ = map_near && hero_ok;
    int x0 = 255, y0 = 255, x1 = 0, y1 = 0;
    for (int v = 0; v < 256; v++) {
        for (int u = 0; u < 256; u++) {
            if (map_tex[v][u] & 15) {
                x0 = u < x0 ? u : x0, x1 = u > x1 ? u : x1;
                y0 = v < y0 ? v : y0, y1 = v > y1 ? v : y1;
            }
        }
    }
    if (x1 < x0) {
        x0 = y0 = 0, x1 = y1 = 255;
    }
    const int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    int z = vw / (near_ ? 124 : bw + 8);
    const int limit[] = {vh / (near_ ? 70 : bh + 8), (vw - 16) / (bw + 2),
                         (vh - 16) / (bh + 2)};
    for (int i = 0; i < (near_ ? 1 : 3); i++) {
        z = limit[i] < z ? limit[i] : z;
    }
    z = z < 1 ? 1 : z;
    // the screen place of texel (0, 0)
    int ox, oy;
    if (near_) {
        ox = vw / 2 - (4 * hero_x + 2) * z - z / 2;
        oy = vh / 2 - (4 * hero_y + 2) * z - z / 2;
    } else {
        ox = -First(vw / z, x0, x1 + 1, hero_ok ? 4 * hero_x + 2 : 128) * z;
        oy = -First(vh / z, y0, y1 + 1, hero_ok ? 4 * hero_y + 2 : 128) * z;
    }

    const u8* rgb = PortMenu_MapColors();
    for (int y = 0; y < vh; y++) {
        for (int x = 0; x < vw; x++) {
            if (x < ox || y < oy) {
                continue;
            }
            const int u = (x - ox) / z, v = (y - oy) / z;
            if (u > 255 || v > 255) {
                continue;
            }
            const int k = map_tex[v][u] & 15;
            const int me = hero_ok && Blink() == 0 && u > 4 * hero_x &&
                           u < 4 * hero_x + 4 && v > 4 * hero_y &&
                           v < 4 * hero_y + 4;
            if (!k && !me) {
                continue;
            }
            // the DS colours of SotN-Dual; the rest is the game's
            const u32 c = me        ? 0xF8F8F8
                          : k == 1  ? 0xA04080
                          : k == 3  ? 0x400040
                          : k == 4  ? 0xF80000
                          : k == 5  ? 0x0000F8
                          : k >= 13 && k <= 14
                              ? 0xF8F8F8
                              : (u32)(rgb[k * 3] << 16 | rgb[k * 3 + 1] << 8 |
                                      rgb[k * 3 + 2]);
            Fill(VIEW_X + x, VIEW_Y + y, 1, 1, c);
        }
    }
    const MapHintSet* hs = MapHints_All();
    for (int i = 0; g_MinimapHints && i < hs->count; i++) {
        const MapHint* h = &hs->hint[i];
        // the middle of the cell
        const int x = ox + (4 * h->cx + 2) * z + z / 2;
        const int y = oy + (4 * h->cy + 2) * z + z / 2;
        const int arm = z + z / 2;
        if (x - arm < 0 || y - arm < 0 || x + arm >= vw || y + arm >= vh ||
            (hero_ok && h->cx == hero_x && h->cy == hero_y) ||
            !MapHints_Shown(h, map_inv, g_CastleMap)) {
            continue;
        }
        Fill(VIEW_X + x - z / 2, VIEW_Y + y - arm, z, 3 * z, 0xFFD020);
        Fill(VIEW_X + x - arm, VIEW_Y + y - z / 2, 3 * z, z, 0xFFD020);
    }
    Gilded(VIEW_X, VIEW_Y, vw, vh);
    u8 s[TEXT_MAX];
    const char* zone = Lang_Zone(g_StageId);
    if (zone) {
        Cells(s, zone);
    } else {
        Ascii(s, Castle_ZoneName(g_StageId));
    }
    // a name that does not fit beside the button goes above it
    const int above = Len(s) * 7 > W - 130;
    const int room = above ? W - 40 : W - 130, zy = H - (above ? 44 : 25);
    const int zw = Len(s) * 8 < room ? Len(s) * 8 : room;
    if (zw) {
        Fill(14, zy, zw + 8, 15, 0x000008);
        Text(18, zy + 2, s, zw, YELLOW);
    }
    // the button names the other view
    Word(s, near_ ? W_WHOLE : W_NEAR, near_ ? "Whole" : "Near");
    Button(W - 112, H - 26, 100, s, 0, A_MAP, 0);
}

// ---- the status strip ----------------------------------------------------------

static void Number(u8* out, const char* format, int a, int b) {
    char t[32];
    snprintf(t, sizeof(t), format, a, b);
    out[0] = 0xFF;
    Add(out, t);
}

// rooms of 942, in tenths of a percent (as the Start menu)
static int Percent(void) { return (int)g_RoomCount * 1000 / 942; }

static void Strip(void) {
    static const struct {
        int word;
        const char* en;
        u32 rgb, bar;
    } stat[] = {{W_HP, "HP", YELLOW, 0xE8C040},
                {W_MP, "MP", CYAN, 0x58A8F0},
                {W_HEARTS, "Heart", RED, 0}};
    const int value[] = {g_Status.hp, g_Status.mp, g_Status.hearts};
    const int max[] = {g_Status.hpMax, g_Status.mpMax, g_Status.heartsMax};
    u8 name[3][TEXT_MAX], num[3][TEXT_MAX], pct[TEXT_MAX];
    int i, letters = 0, groups = 0, x = 8;

    Box(2, 26, W - 4, 14, 0x1C1008, 0x000000);
    if (g_Status.hpMax < 1 || g_Status.hpMax > 9999 ||
        g_Status.hp > g_Status.hpMax) {
        return;
    }
    Number(pct, "%d.%d%%", Percent() / 10, Percent() % 10);
    for (i = 0; i < 3; i++) {
        Word(name[i], stat[i].word, stat[i].en);
        Number(num[i], "%d", value[i], 0);
        if (i != 1 || g_PlayableCharacter == PLAYER_ALUCARD) {
            letters += Len(name[i]) + 1 + Len(num[i]);
            groups++;
        }
    }
    const int step = (letters + Len(pct)) * 8 + groups * 6 <= W - 12 ? 8 : 7;
    for (i = 0; i < 3; i++) {
        if (i == 1 && g_PlayableCharacter != PLAYER_ALUCARD) {
            continue;
        }
        const int a = Len(name[i]) * step, b = Len(num[i]) * step;
        const int w = a + step + b;
        Text(x, 27, name[i], a, stat[i].rgb);
        Text(x + a + step, 27, num[i], b, WHITE);
        if (stat[i].bar && max[i] > 0) {
            const int full = value[i] < 0        ? 0
                             : value[i] > max[i] ? w
                                                 : w * value[i] / max[i];
            Fill(x, 38, w, 2, EDGE_DARK);
            Fill(x, 38, full, 2, stat[i].bar);
        }
        x += w + 6;
    }
    Text(W - 6 - Len(pct) * step, 27, pct, Len(pct) * step, GREEN);
}

// ---- small parts of the pages -------------------------------------------------

// the short line over the page: what a tap did, or why not
static u8 msg[3][TEXT_MAX];
static u32 frames, msg_until;

static const u8* Ascii(u8* out, const char* text) {
    out[0] = 0xFF;
    Add(out, text);
    return out;
}

static void Join(u8* out, const u8* s) {
    int n = Len(out);
    for (int i = 0; i < Len(s) && n < TEXT_MAX - 1; i++) {
        out[n++] = s[i];
    }
    out[n] = 0xFF;
}

// a description in two lines, cut at a space near the middle
static void Say(const u8* title, const u8* text) {
    const int n = text ? Len(text) : 0;
    int cut = n;
    for (int i = 0; n > 34 && i < n; i++) {
        if (!text[i] && i <= 34) {
            cut = i;
        }
    }
    msg[0][0] = msg[1][0] = msg[2][0] = 0xFF;
    Join(msg[0], title);
    if (n) {
        memcpy(msg[1], text, cut);
        msg[1][cut] = 0xFF;
    }
    if (cut < n) {
        memcpy(msg[2], text + cut + 1, n - cut - 1);
        msg[2][n - cut - 1] = 0xFF;
    }
    msg_until = frames + 120;
}

static void Popup(void) {
    if (frames >= msg_until) {
        return;
    }
    const int lines = 1 + (Len(msg[1]) > 0) + (Len(msg[2]) > 0);
    const int h = 12 + lines * 13, y = H / 2;
    Fill(12, y, W - 24, h, YELLOW);
    Fill(13, y + 1, W - 26, h - 2, 0);
    for (int i = 0; i < lines; i++) {
        Centred(16, W - 32, y + 7 + i * 13, msg[i], i ? WHITE : YELLOW);
    }
}

// a 1 px frame inside the rectangle
static void Edge(int x, int y, int w, int h, u32 rgb) {
    Fill(x, y, w, 1, rgb);
    Fill(x, y + h - 1, w, 1, rgb);
    Fill(x, y, 1, h, rgb);
    Fill(x + w - 1, y, 1, h, rgb);
}

static void Button(int x, int y, int w, const u8* s, int on, int act,
                   int arg) {
    Gradient(x, y, w, 16, on ? 0x4A2410 : 0x1C1008, on ? 0x1C1008 : 0);
    Edge(x, y, w, 16, on ? YELLOW : EDGE);
    Centred(x, w, y + 3, s, on ? YELLOW : ORANGE);
    Hit(x, y, w, 16, act, arg);
}

// the button mark of the menus (buttons.c); returns the place after it
static int Mark(int x, int y, int b, int dim) {
    u8 px[11][16];
    const int w = Buttons_Rows(g_ButtonSet, b, px);
    for (int j = 0; j < 11; j++) {
        for (int i = 0; i < w; i++) {
            if (px[j][i]) {
                const u8* c = g_ButtonRgb[px[j][i]];
                const int k = dim ? 2 : 1;
                Fill(x + i, y + j, 1, 1,
                     (u32)(c[0] / k) << 16 | (c[1] / k) << 8 | c[2] / k);
            }
        }
    }
    return x + w + 1;
}

// an arrow of a command: 0 up, then clockwise
static void Arrow(int x, int y, int d, u32 rgb) {
    static const s8 dir[8][2] = {{0, -1}, {1, -1}, {1, 0},  {1, 1},
                                 {0, 1},  {-1, 1}, {-1, 0}, {-1, -1}};
    const int a = dir[d][0], b = dir[d][1];
#define DOT(i, j) Fill(x + 3 + (i), y + 5 + (j), 1, 1, rgb)
    for (int i = -3; i < 4; i++) {
        DOT(a * i, b * i);
    }
    for (int i = 1; i < 4; i++) {
        if (a && b) {
            DOT(3 * a - a * i, 3 * b);
            DOT(3 * a, 3 * b - b * i);
        } else {
            DOT(a * (3 - i) + b * i, b * (3 - i) + a * i);
            DOT(a * (3 - i) - b * i, b * (3 - i) - a * i);
        }
    }
#undef DOT
}

static int Write(int x, int y, const u8* s, u32 rgb) {
    Text(x, y, s, W - x - 4, rgb);
    return x + Len(s) * 8;
}

// A command in the codes of move_list.h: arrows Uu>dDz<q, bytes 1..9 button
// marks, ! hold, ~ release, # no direction, a and b the Saturn times; also
// '.' for a held direction of a spell ("…").
static void Command(int x, int y, const char* s, u32 rgb) {
    static const char arrows[] = "Uu>dDz<q";
    static const struct {
        char c;
        short word;
        const char* en;
    } words[] = {{'!', 519, "Hold"},
                 {'~', 520, "Release"},
                 {'#', 521, "No direction"},
                 {'a', 564, "1 s"},
                 {'b', 565, "0.7 s"}};
    const int start = x;
    u8 w[TEXT_MAX];
    for (; *s; s++) {
        const char* d = strchr(arrows, *s);
        if (d) {
            Arrow(x, y, d - arrows, rgb);
            x += 9;
        } else if (*s == '\n') {
            x = start;
            y += 11;
        } else if ((u8)*s <= BUTTON_MARKS) {
            x = Mark(x, y, *s - 1, rgb == GREY);
        } else if (*s == ' ') {
            x += 4;
        } else if (*s == '.') {
            Fill(x + 1, y + 8, 1, 1, rgb);
            Fill(x + 4, y + 8, 1, 1, rgb);
            Fill(x + 7, y + 8, 1, 1, rgb);
            x += 10;
        } else {
            int i = 0;
            while (i < 5 && words[i].c != *s) {
                i++;
            }
            if (i < 5) {
                x = Write(x, y, Word(w, words[i].word, words[i].en), rgb) + 4;
            } else {
                const char t[2] = {*s, 0};
                x = Write(x, y, Ascii(w, t), rgb);
            }
        }
    }
}

// ---- the items of the disc and of the tables ----------------------------------

extern u8 g_GfxEquipIcon[]; // 16x16, 4 bpp
extern u16 g_PalEquipIcon[320 * 16];

static void Icon(int x, int y, int icon, int pal, int z) {
    if ((unsigned)pal >= 320) {
        return;
    }
    const u8* g = g_GfxEquipIcon + icon * 128;
    for (int j = 0; j < 16; j++) {
        for (int i = 0; i < 16; i++) {
            const u16 c =
                g_PalEquipIcon[pal * 16 + (g[j * 8 + i / 2] >> (i & 1) * 4 & 15)];
            if (c) {
                Fill(x + i * z, y + j * z, z, z, Rgb15(c, 32));
            }
        }
    }
}

static void Number(u8* out, const char* format, int a, int b);

// A name of a spell or a description: ASCII and Shift-JIS, not menu cells.
// `hint`: stop before the "[use]" that ends some descriptions.
static void Sjis(u8* out, const char* sjis, int hint) {
    int n = 0;
    while (sjis && (u8)*sjis >= 8 && n < TEXT_MAX - 1) {
        int ch = (u8)*sjis++;
        if (ch >= 0x80) {
            if (!*sjis) {
                break;
            }
            ch = ch << 8 | (u8)*sjis++;
        }
        if (ch == 0x8168 && sjis[0] && sjis[1]) {
            sjis += 2; // as MenuDrawSjisName
        }
        if (hint && ch == 0x816D) {
            break;
        }
        const int c = Lang_SjisCell(ch);
        out[n++] = (c > 0 && c < 0xFF) ? c : 0;
    }
    while (n && !out[n - 1]) {
        n--;
    }
    out[n] = 0xFF;
}

static void Bonus(u8* out, int word, const char* en, int v) {
    u8 s[TEXT_MAX];
    if (!v) {
        return;
    }
    if (Len(out)) {
        Add(out, " ");
    }
    Join(out, Word(s, word, en));
    Join(out, (Number(s, "%+d", v, 0), s));
}

static void Cells(u8* out, const char* cells) {
    int n = 0;
    while (cells && (u8)cells[n] != 0xFF && n < TEXT_MAX - 1) {
        out[n] = cells[n];
        n++;
    }
    out[n] = 0xFF;
}

static const char* const stat_names[] = {"STR", "CON", "INT", "LCK"};

// items and rings whose description loses its sense when cut to one line
static const struct {
    u8 acc, id;
    short word;
    const char* en;
} brief[] = {
    {0, 148, 1015, "STR for a time"},
    {0, 149, 1016, "LCK for a time"},
    {0, 150, 1017, "INT for a time"},
    {0, 151, 1018, "ATT for a time"},
    {0, 152, 1019, "DEF for a time"},
    {0, 153, 1020, "vs fire"},
    {0, 154, 1021, "vs lightning"},
    {0, 155, 1022, "vs ice"},
    {0, 156, 1023, "vs stone"},
    {0, 157, 1024, "vs holy"},
    {0, 158, 1025, "vs dark"},
    {0, 160, 1026, "About half HP"},
    {0, 166, 1027, "To the library"},
    {1, 58, 1028, "Night power"},
    {1, 59, 1029, "Day power"},
    {1, 60, 1030, "Better blood"},
    {1, 61, 1031, "Better cross"},
    {1, 72, 1032, "Clock mark"},
    {1, 73, 1033, "Tower mark"},
    {1, 75, 1034, "Rare drops"},
    {1, 76, 1035, "Faster MP"},
    {1, 77, 1036, "Saves hearts"},
    {1, 80, 1037, "Better healing"},
};

// what a hand item gives: a food its HP, gear its numbers, else its words
static void Effect(u8* out, int id, int accessory) {
    u8 s[TEXT_MAX];
    out[0] = 0xFF;
    for (int i = 0; i < (int)(sizeof(brief) / sizeof(*brief)); i++) {
        if (brief[i].acc == !!accessory && brief[i].id == id) {
            Join(out, Word(s, brief[i].word, brief[i].en));
            return;
        }
    }
    if (accessory) {
        const Accessory* a = &g_AccessoryDefs[id];
        Bonus(out, W_ATT, "ATT", a->attBonus);
        Bonus(out, W_ATT + 1, "DEF", a->defBonus);
        for (int i = 0; i < 4; i++) {
            Bonus(out, W_ATT + 2 + i, stat_names[i], (s8)a->statsBonus[i]);
        }
        if (!Len(out)) {
            Sjis(out, a->description, 1);
        }
        return;
    }
    const Equipment* e = &g_EquipDefs[id];
    if (QuickItem_Eligible(id)) {
        if (e->unk13 == 50 && e->attack) { // a food; not the Toadstool
            Number(out, "+%d ", e->attack, 0);
            Join(out, Word(s, W_HP, "HP"));
            return;
        }
    } else {
        Bonus(out, W_ATT, "ATT", e->attack);
        Bonus(out, W_ATT + 1, "DEF", e->defense);
    }
    if (!Len(out)) {
        Sjis(out, e->description, 1);
    }
}

static void ItemName(u8* out, int id) { Cells(out, g_EquipDefs[id].name); }

// the start of a long line, cut at a space: no half words
static void Lead(int x, int y, u8* s, int w, u32 rgb) {
    const int fit = w / 7;
    if (Len(s) > fit) {
        int cut = fit;
        while (cut && s[cut]) {
            cut--;
        }
        s[cut ? cut : fit] = 0xFF;
    }
    Text(x, y, s, w, rgb);
}

// ---- the moves page -------------------------------------------------------------

const char* PortMenu_Move(int i, int* word, const char** en); // port_menu.c

static int moves_sub, scroll; // scroll: the first row of a long list

// ponytail: the arrows of the eight spells by hand, as mock/tpl.html
static const char* const spell_arrows[8] = {
    "<qUu>", "<>UD", "UDd>", "U.u>dD", "Dd>", "<>dDz<>", "Uq<zDd>",
    "Dd>uU.D",
};

static void Spells(void) {
    const int top = 66;
    // High Jump takes a line under the eight spells, where they keep 21 px
    const bool jump = g_EasySpells && (g_Status.relics[RELIC_GRAVITY_BOOTS] & 2) &&
                      H - top - 2 - 12 >= 8 * 21;
    const int room = (H - top - 2 - (jump ? 12 : 0)) / 8;
    const int pitch = room < 25 ? room : 25;
    u8 s[TEXT_MAX], mp[TEXT_MAX];
    for (int i = 0; i < 8; i++) {
        const int spell = i, y = top + i * pitch;
        const int known = g_Status.spellsLearnt >> spell & 1;
        const u32 rgb = known ? WHITE : GREY;
        char full[32];
        if (i) {
            Fill(6, y - 1, W - 12, 1, EDGE_DARK);
        }
        Sjis(s, g_SpellDefs[spell].name, 0);
        Text(8, y, s, W - 80, known ? YELLOW : GREY);
        Number(s, "%d ", g_SpellDefs[spell].mpUsage, 0);
        Join(s, Word(mp, W_MP, "MP"));
        Text(W - 8 - Len(s) * 8, y, s, Len(s) * 8, known ? CYAN : GREY);
        // [jump]+arrows+[jump] for Wing Smash, else arrows+[a]/[b]
        const s32* cfg = g_Settings.buttonConfig;
        if (spell == SPELL_WING_SMASH) {
            snprintf(full, sizeof(full), "%c+%s+%c", cfg[2] + 1,
                     spell_arrows[spell], cfg[2] + 1);
        } else {
            snprintf(full, sizeof(full), "%s+%c/%c", spell_arrows[spell],
                     cfg[0] + 1, cfg[1] + 1);
        }
        Command(8, y + 11, full, rgb);
        if (g_EasySpells) {
            u8 mark[2];
            const u32 dim =
                known || g_EasySpells == EASY_SPELLS_ALL ? WHITE : GREY;
            SimpleSpells_Marks(spell, mark);
            int x = Write(140, y + 11, Word(s, W_OR, "or"), GREY) + 6;
            x = Mark(x, y + 11, mark[0], dim == GREY);
            x = Write(x, y + 11, Ascii(s, "+"), dim);
            x = Mark(x, y + 11, mark[1], dim == GREY);
            if (spell == SPELL_WOLF_CHARGE || spell == SPELL_WING_SMASH) {
                Text(x + 3, y + 11,
                     spell == SPELL_WOLF_CHARGE ? Word(s, W_WOLF, "wolf")
                                                : Word(s, W_BAT, "bat"),
                     W - x - 6, GREY);
            }
        }
        Hit(6, y - 1, W - 12, pitch, A_SPELL, spell);
    }
    if (jump) {
        const int y = top + 8 * pitch;
        u8 mark[2];
        SimpleSpells_HighJumpMarks(mark);
        Fill(6, y - 1, W - 12, 1, EDGE_DARK);
        Text(8, y, Word(s, 529, "High jump"), 124, YELLOW);
        int x = Mark(140, y, mark[0], 0);
        x = Write(x, y, Ascii(s, "+"), WHITE);
        Mark(x, y, mark[1], 0);
    }
}

// Up and Down under a list longer than its page
static void Arrows(int page_rows, int total) {
    u8 s[TEXT_MAX];
    if (total <= page_rows) {
        return;
    }
    Button(6, H - 20, 100, Word(s, W_UP, "Up"), 0, A_SCROLL, -page_rows);
    Button(W - 106, H - 20, 100, Word(s, W_DOWN, "Down"), 0, A_SCROLL,
           page_rows);
}

static void Clamp(int total, int step) {
    if (total <= step) {
        scroll = 0; // it fits again: no Up or Down to leave the last page
    }
    while (scroll >= total && scroll > 0) {
        scroll -= step;
    }
    scroll = scroll < 0 ? 0 : scroll;
}

static void Moves(void) {
    u8 s[TEXT_MAX];
    Box(VIEW_X, VIEW_Y, W - 2 * VIEW_X, H - VIEW_Y - 2, 0x0C0A1C, 0x000010);
    if (g_PlayableCharacter != PLAYER_ALUCARD) {
        int word, total = 0, two = 0;
        const char* en;
        const char* command;
        while ((command = PortMenu_Move(total, &word, &en))) {
            two += strchr(command, '\n') != NULL; // 11 px more
            total++;
        }
        const int rows = (H - VIEW_Y - 24 - 11 * two) / 26;
        Clamp(total, rows);
        for (int i = 0, y = VIEW_Y + 4; i < rows && scroll + i < total; i++) {
            const char* input = PortMenu_Move(scroll + i, &word, &en);
            if (i) {
                Fill(6, y - 3, W - 12, 1, EDGE_DARK);
            }
            Text(8, y, Word(s, word, en), W - 16, YELLOW);
            Command(12, y + 12, input, WHITE);
            y += strchr(input, '\n') ? 37 : 26;
        }
        Arrows(rows, total);
        return;
    }
    const int half = (W - 16) / 2;
    Button(6, PAGE_Y + 4, half, Word(s, W_SPELLS, "Spells"), !moves_sub, A_SUB,
           0);
    Button(W - 6 - half, PAGE_Y + 4, half,
           Word(s, W_STRIKES, "Weapon strikes"), moves_sub, A_SUB, 1);
    if (!moves_sub) {
        Spells();
        return;
    }
    // as DrawSpellMoves of the Magic menu: paired weapons take both hands
    const s32* cfg = g_Settings.buttonConfig;
    static const char* const arrows[] = {"", "Dd>+", "<>+"};
    static const struct {
        short word;
        const char* en;
    } name[] = {{733, "Paired weapons"},
                {734, "Arc strike"},
                {735, "Charge strike"}};
    for (int i = 0; i < 3; i++) {
        const int y = 70 + i * 34;
        char input[16];
        if (i) {
            Fill(6, y - 4, W - 12, 1, EDGE_DARK);
        }
        Text(8, y, Word(s, name[i].word, name[i].en), W - 16, YELLOW);
        snprintf(input, sizeof(input), "%s%c%c%c", arrows[i], cfg[0] + 1,
                 i ? '/' : '+', cfg[1] + 1);
        Command(12, y + 14, input, WHITE);
    }
}

// ---- the Pocket page ------------------------------------------------------------

// Use mode: second_screen_items. Then there is no Pocket.
static int UseMode(void) { return g_SecondItems == 1; }

// the items that have had a place in this game: a used up one keeps it
static u8 had[NUM_HAND_ITEMS];

static void Pocket(void) {
    static u8 list[NUM_HAND_ORDER];
    u8 s[TEXT_MAX];
    int n = 0, y0 = 103;

    Box(VIEW_X, VIEW_Y, W - 2 * VIEW_X, H - VIEW_Y - 2, 0x0C0A1C, 0x000010);
    if (UseMode()) {
        Text(8, PAGE_Y + 7,
             Word(s, W_TAP_USES, "A tap uses the item at once"), W - 16, CYAN);
        y0 = 66;
    } else if (!g_QuickEnabled) {
        Text(8, PAGE_Y + 14,
             Word(s, W_POCKET_OFF, "The Pocket is off in the settings"), W - 16,
             GREY);
        return;
    } else {
        const int id = g_QuickItem;
        Gradient(6, 48, W - 12, 38, 0x4A2410, 0x1C1008);
        Edge(6, 48, W - 12, 38, YELLOW);
        if (id > 0 && id < NUM_HAND_ITEMS) {
            Icon(10, 51, g_EquipDefs[id].icon, g_EquipDefs[id].iconPalette, 2);
            ItemName(s, id);
            Text(48, 54, s, W - 108, YELLOW);
            Number(s, "x%d", g_Status.equipHandCount[id] + 1, 0);
            Text(W - 12 - Len(s) * 8, 54, s, 40, WHITE);
            Effect(s, id, 0);
            Lead(48, 69, s, W - 60, GREEN);
            Hit(6, 48, W - 12, 38, A_ITEM, id);
        } else {
            Text(14, 61, Word(s, W_POCKET_EMPTY, "Pocket is empty"), W - 28,
                 GREY);
        }
        Text(8, 90, Word(s, W_PUT, "Put in the Pocket"), W - 16, CYAN);
    }
    // by id, not equipHandOrder: a place never moves, and a put swaps entries
    // of that order (AddToInventory)
    for (int id = 1; id < NUM_HAND_ITEMS; id++) {
        if (QuickItem_Eligible(id)) {
            had[id] |= g_Status.equipHandCount[id] ||
                       (!UseMode() && id == (int)g_QuickItem);
            if (had[id]) {
                list[n++] = id;
            }
        }
    }
    int rows = (H - y0 - 2) / 27;
    if (n > 2 * rows) {
        rows = (H - y0 - 22) / 27;
    }
    Clamp(n, 2 * rows);
    const int w = (W - 16) / 2;
    for (int i = 0; i < 2 * rows && scroll + i < n; i++) {
        const int id = list[scroll + i];
        const int x = 6 + (i & 1) * (w + 4), y = y0 + i / 2 * 27;
        const int on = !UseMode() && id == (int)g_QuickItem;
        const int count = g_Status.equipHandCount[id] + on;
        Gradient(x, y, w, 25, on ? 0x5A0808 : 0x14121F, 0x08060F);
        Edge(x, y, w, 25, on ? YELLOW : EDGE_DARK);
        Icon(x + 3, y + 5, g_EquipDefs[id].icon, g_EquipDefs[id].iconPalette,
             1);
        Number(s, "%d", count, 0);
        const int cw = Len(s) * 8;
        Text(x + w - 3 - cw, y + 2, s, cw, CYAN);
        ItemName(s, id);
        Text(x + 22, y + 2, s, w - 27 - cw, on ? YELLOW : count ? WHITE : GREY);
        Effect(s, id, 0);
        Lead(x + 22, y + 13, s, w - 25, count ? GREEN : GREY);
        if (count) {
            Hit(x, y, w, 25, A_ITEM, id);
        }
    }
    Arrows(2 * rows, n);
}

// ---- the hero page -------------------------------------------------------------

// STR CON INT LCK as the pause menu shows them (statsTotal is for damage)
static int HeroStat(int i) {
    return CHEAT_STAT(i) ? 999
                         : (int)(g_Status.statsBase[i] + g_Status.statsEquip[i]);
}

// a label at x and its value, which ends at x + w
static void Row(int x, int y, int w, int word, const char* en, const u8* value) {
    u8 s[TEXT_MAX];
    const int n = Len(value);
    const int step = (Len(Word(s, word, en)) + 1 + n) * 8 <= w ? 8 : 7;
    Text(x, y, s, w - (n + 1) * step, // ATT and DEF plain, as Alucard's in the pause menu
         word == W_HP                          ? RED
         : word == W_ATT || word == W_ATT + 1 ? WHITE
                                              : CYAN);
    Text(x + w - n * step, y, value, n * step, WHITE);
}

static void Value(int x, int y, int w, int word, const char* en,
                  const char* format, int a, int b) {
    u8 s[TEXT_MAX];
    Number(s, format, a, b);
    Row(x, y, w, word, en, s);
}

// what the Start menu shows, and the worn items. Read only: no make_all(),
// the numbers are the ones the game holds. Richter and Maria have no Start
// page: their name and the numbers of their play.
static void Hero(void) {
    const int alucard = g_PlayableCharacter == PLAYER_ALUCARD;
    const int y0 = VIEW_Y + 4;
    const int x = alucard ? PORTRAIT_W + 14 : 8, w = W - x - 8;
    const int half = (w - 8) / 2, x2 = x + half + 8;
    // a low panel: rows closer, the name over the portrait, so that the worn
    // items keep their effect line
    const int tight = H < 257, row = tight ? ROW_H - 1 : ROW_H;
    u8 s[TEXT_MAX];
    int i, y = y0;

    Box(VIEW_X, VIEW_Y, W - 2 * VIEW_X, H - VIEW_Y - 2, 0x0C0A1C, 0x000010);
    if (!alucard) {
        Text(x, y, Word(s, W_RICHTER + (g_PlayableCharacter != PLAYER_RICHTER),
                        g_PlayableCharacter == PLAYER_RICHTER ? "Richter"
                                                              : "Maria"),
             w, YELLOW);
        y += 2 * ROW_H;
    }
    Value(x, y, w, W_HP, "HP", "%d/%d", g_Status.hp, g_Status.hpMax);
    if (alucard) {
        Value(x, y += row, half, W_MP, "MP", "%d/%d", g_Status.mp,
              g_Status.mpMax);
        Value(x2, y, half, W_TIME, "Time", "%d:%02d", g_Status.timerHours,
              g_Status.timerMinutes);
    }
    Value(x, y += row, w, W_HEARTS, "Heart", "%d/%d", g_Status.hearts,
          g_Status.heartsMax);
    if (!alucard) {
        Value(x, y += row, w, W_ROOMS, "Rooms", "%d", g_RoomCount, 0);
        Value(x, y += row, w, W_TIME, "Time", "%d:%02d",
              g_Status.timerHours, g_Status.timerMinutes);
        return;
    }
    y += row;
    Value(x, y, half, W_ATT, "ATT", "%d/%d", g_Status.attackHands[0],
          g_Status.attackHands[1]);
    Value(x2, y, half, W_ATT + 1, "DEF", "%d", g_Status.defenseEquip, 0);
    for (i = 0; i < 4; i++) {
        if (!(i & 1)) {
            y += row;
        }
        Value(i & 1 ? x2 : x, y, half, W_ATT + 2 + i, stat_names[i], "%d",
              HeroStat(i), 0);
    }
    y += row;
    Value(x, y, half, W_EXP, "Exp", "%d", g_Status.exp, 0);
    Value(x2, y, half, W_NEXT_LEVEL, "Next", "%d",
          g_Status.level != 99
              ? g_ExpNext[g_Status.level + 1] - g_Status.exp
              : 0,
          0);
    y += row;
    Value(x, y, half, W_GOLD, "Gold", "%d", g_Status.gold, 0);
    Value(x2, y, half, W_KILLS, "Kills", "%d", g_Status.killCount, 0);
    y += row;
    Value(x, y, half, W_LEVEL, "Level", "%d", g_Status.level, 0);
    Value(x2, y, half, W_ROOMS, "Rooms", "%d", g_RoomCount, 0);

    Portrait(8, y0);
    Line(8, y0, PORTRAIT_W, PORTRAIT_H, EDGE);
    Cells(s, g_MenuStr[IsAlucart() ? 42 : 0]);
    Text(8, y0 + PORTRAIT_H + (tight ? -11 : 2), s, PORTRAIT_W, YELLOW);

    // worn: two hands, head, body, cloak, two rings, and the Pocket
    y += row + (tight ? 1 : 3);
    Fill(6, y, W - 12, 1, EDGE_DARK);
    y += tight ? 2 : 3;
    const int pitch = (H - 2 - y) / 4 < 25 ? (H - 2 - y) / 4 : 25;
    const int cw = (W - 16) / 2;
    const int count = UseMode() || !g_QuickEnabled ? 7 : 8;
    for (i = 0; i < count; i++) {
        const int acc = i >= 2 && i < 7;
        const int id = i < 2   ? (int)g_Status.equipment[i]
                       : i < 7 ? (int)g_Status.wornEquipment[i - 2]
                               : (int)g_QuickItem;
        const int X = 6 + (i & 1) * (cw + 4), Y = y + i / 2 * pitch;
        static const u8 none[] = {ITEM_EMPTY_HEAD, ITEM_NO_ARMOR,
                                  ITEM_NO_CAPE, ITEM_NO_ACCESSORY,
                                  ITEM_NO_ACCESSORY};
        const int empty = i == 7 ? !id : id == (acc ? none[i - 2] : 0);
        const int iy = Y + (pitch - 17) / 2; // the icon in the middle
        if (i == 7) {
            Fill(X, Y, cw, pitch - 1, 0x1C1008);
            Edge(X, Y, cw, pitch - 1, EDGE_DARK);
        }
        if (i == 7 && empty) {
            Word(s, W_POCKET, "Pocket");
            Add(s, ": -");
            Text(X + 22, Y + 6, s, cw - 24, GREY);
            continue;
        }
        if (acc) {
            if (!empty) {
                Icon(X + 3, iy, g_AccessoryDefs[id].icon,
                     g_AccessoryDefs[id].iconPalette, 1);
            }
            Cells(s, g_AccessoryDefs[id].name);
        } else {
            if (!empty) {
                Icon(X + 3, iy, g_EquipDefs[id].icon,
                     g_EquipDefs[id].iconPalette, 1);
            }
            ItemName(s, id);
        }
        Text(X + 22, Y + !tight, s, cw - 24,
             i == 7 ? YELLOW : empty ? GREY : WHITE);
        if (empty) {
            continue;
        }
        if (pitch >= 21) {
            if (i == 7) {
                Word(s, W_POCKET, "Pocket");
                u8 num[TEXT_MAX];
                Number(num, " x%d", g_Status.equipHandCount[id] + 1, 0);
                Join(s, num);
            } else {
                Effect(s, id, acc);
            }
            Lead(X + 22, Y + (tight ? 10 : 12), s, cw - 24,
                 i == 7 ? ORANGE : GREEN);
        }
        Hit(X, Y, cw, pitch - 1, A_SHOW, acc << 12 | id);
    }
}

// ---- the monsters page -------------------------------------------------------

// mon -1: the page follows the last monster killed
static int mon = -1, mon_list;

// the librarian's picture (BIN/MONSTER.BIN, as LoadPicture of port_menu.c):
// 96x112 15-bit pixels a record, a raw 0 is clear
static void MonsterPicture(int x, int y, int entry) {
    static u16 px[96 * 112];
    static int of = -1, ok;
    if (entry != of) {
        const u16* sat = NULL;
        of = entry;
#ifdef ENABLE_SATURN_STAGES
        sat = SaturnBestiary_Picture(entry);
#endif
        if (sat) {
            memcpy(px, sat, sizeof(px));
            ok = 1;
        } else
            ok = FileReadToBuf(SOTN_DATA_DIR "/BIN/MONSTER.BIN", px,
                           entry * 0x5800, sizeof(px)) >= (int)sizeof(px);
    }
    Fill(x, y, 96, 112, 0);
    Line(x, y, 96, 112, EDGE);
    for (int i = 0; ok && i < 96 * 112; i++) {
        if (px[i]) {
            Fill(x + i % 96, y + i / 96, 1, 1, Rgb15(px[i], 32));
        }
    }
}

static void MonsterList(const int* known, int n) {
    const int rows = (H - 64 - 22) / 13;
    u8 s[TEXT_MAX], num[TEXT_MAX];
    BestiaryInfo info;

    Clamp(n, rows);
    Number(num, "%d", Bestiary_TotalKills(), 0);
    Row(8, PAGE_Y + 6, W / 2 - 20, P_BESTIARY_KILLED, "Killed", num);
    Number(num, "%d/%d", n, Bestiary_Count());
    Row(W / 2, PAGE_Y + 6, W / 2 - 8, W_FOUND, "Found", num);
    Fill(6, 62, W - 12, 1, EDGE_DARK);
    for (int i = 0; i < rows && scroll + i < n; i++) {
        const int y = 66 + i * 13;
        if (!Bestiary_Info(known[scroll + i], &info)) {
            continue;
        }
        Number(num, "%d", info.kills, 0);
        Cells(s, info.name);
        Text(10, y, s, W - 28 - Len(num) * 8, WHITE);
        Text(W - 10 - Len(num) * 8, y, num, Len(num) * 8, CYAN);
        Hit(6, y - 1, W - 12, 13, A_MON, info.entry);
    }
    Arrows(rows, n);
    Button(110, H - 20, W - 220, Word(s, W_LAST, "Last"), 0, A_MON, -1);
}

// The elements of mask from (x, y): the icon and the name of each in its
// colour, the next rows from x 8; without names the icons alone. Returns the y
// of the last row; draw false: only measured.
static int ElemRow(int x, int y, u16 mask, int names, int draw) {
    u8 s[TEXT_MAX];
    if (!(mask & ELEMENT_ALL) && draw) {
        Cells(s, Bestiary_ElementName(-1));
        Text(x, y, s, W - x - 4, GREY);
    }
    for (int i = 0; i < ELEM_COUNT; i++) {
        if (!(mask & g_ElemBit[i])) {
            continue;
        }
        Cells(s, Bestiary_ElementName(i));
        const int w = names ? 10 + Len(s) * 8 : 8;
        if (x > 8 && x + w > W - 8) {
            x = 8, y += 11;
        }
        if (draw) {
            for (int j = 0; j < 64; j++) {
                if (g_ElemIcon[i][j / 8] & 0x80 >> j % 8) {
                    Fill(x + j % 8, y + 2 + j / 8, 1, 1, g_ElemRgb[i]);
                }
            }
            if (names) {
                Text(x + 10, y, s, w - 10, g_ElemRgb[i]);
            }
        }
        x += w + 6;
    }
    return y;
}

static void Monsters(void) {
    static int known[KILL_ENTRIES];
    const int n = Bestiary_Known(known);
    const int x = 112, w = W - x - 8;
    u8 s[TEXT_MAX];
    BestiaryInfo info;
    int i, at = 0, entry;

    Box(VIEW_X, VIEW_Y, W - 2 * VIEW_X, H - VIEW_Y - 2, 0x0C0A1C, 0x000010);
    if (!n) {
        Centred(0, W, H / 2,
                Word(s, P_BESTIARY_NONE, "No monsters yet."), GREY);
        return;
    }
    if (mon_list) {
        MonsterList(known, n);
        return;
    }
    entry = mon < 0 ? Bestiary_First() : mon;
    while (at < n && known[at] != entry) {
        at++;
    }
    if (at == n) { // another save, or a rewind: back to following
        mon = -1;
        entry = Bestiary_First();
        for (at = 0; at < n - 1 && known[at] != entry; at++) {
        }
    }
    if (!Bestiary_Info(known[at], &info)) {
        return;
    }
    MonsterPicture(8, PAGE_Y + 6, info.entry);
    Cells(s, info.name);
    Text(x, PAGE_Y + 7, s, w, YELLOW);
    const struct {
        int word, value;
        const char *en, *unknown;
    } stat[] = {
        {P_BESTIARY_KILLED, (int)info.kills, "Killed", ""},
        {W_LV, info.level, "LV", "??"},
        {W_HP, info.hp, "HP", "????"},
        {W_ATT, info.attack, "ATT", ""},
        {W_ATT + 1, info.defense, "DEF", ""},
        {W_EXP_LONG, info.exp, "Exp", ""},
    };
    for (i = 0; i < 6; i++) {
        if (stat[i].value < 0) {
            Ascii(s, stat[i].unknown);
        } else {
            Number(s, "%d", stat[i].value, 0);
        }
        Row(x, 64 + i * 12, w, stat[i].word, stat[i].en, s);
    }
    // weak and strong always, immune and absorb (it heals) when any. A low
    // panel: these two in the strong row, then the icons with no names.
    struct {
        int word;
        const char* en;
        u16 mask;
    } el[] = {{W_WEAK, "Weak VS.", info.weak},
              {W_STRONG, "Strong VS.", info.strong},
              {W_IMMUNE, "Immune", info.immune},
              {W_ABSORB, "Absorb", info.absorb}};
    int names, ey, drops;
    for (int fit = 0;; fit++) {
        if (fit == 1) {
            el[1].mask |= info.immune | info.absorb;
            el[2].mask = el[3].mask = 0;
        }
        names = fit < 2;
        for (i = 0, ey = 163; i < 4; i++) {
            if (i < 2 || el[i].mask) {
                Word(s, el[i].word, el[i].en);
                ey = 11 + ElemRow(8 + Len(s) * 8 + 6, ey, el[i].mask, names, 0);
            }
        }
        drops = ey + 1; // the drops follow the element rows
        if (drops + 32 <= H - 20 || fit == 2) {
            break;
        }
    }
    for (i = 0, ey = 163; i < 4; i++) { // a weakness red, the rest blue
        if (i < 2 || el[i].mask) {
            Word(s, el[i].word, el[i].en);
            const int vx = Write(8, ey, s, i ? BLUE : RED) + 6;
            ey = 11 + ElemRow(vx, ey, el[i].mask, names, 1);
        }
    }
    for (i = 0; i < 2; i++) { // the common drop and the rare one
        const BestiaryDrop* d = &info.drop[i];
        const int y = drops + i * 16;
        if (!d->code) {
            continue;
        }
        Write(8, y + 3,
              Word(s, P_BESTIARY_COMMON + i, i ? "Rare" : "Common"), CYAN);
        if (d->hidden) {
            Write(96, y + 3, Ascii(s, "???"), WHITE);
            continue;
        }
        if (d->hand >= 0) {
            Icon(76, y, g_EquipDefs[d->hand].icon,
                 g_EquipDefs[d->hand].iconPalette, 1);
        } else if (d->accessory >= 0) {
            Icon(76, y, g_AccessoryDefs[d->accessory].icon,
                 g_AccessoryDefs[d->accessory].iconPalette, 1);
        }
        Cells(s, Bestiary_DropName(d));
        Write(96, y + 3, s, WHITE);
    }
    // previous, the list, follow again, next
    const int side = 40, mid = (W - 12 - 2 * side - 12) / 2, y = H - 20;
    Button(6, y, side, Ascii(s, ""), 0, A_MON, known[(at + n - 1) % n]);
    Arrow(6 + side / 2 - 3, y + 3, 6, ORANGE);
    Button(10 + side, y, mid, Word(s, W_LIST, "List"), 0, A_LIST, 0);
    Button(14 + side + mid, y, mid, Word(s, W_LAST, "Last"), mon < 0, A_MON,
           -1);
    Button(W - 6 - side, y, side, Ascii(s, ""), 0, A_MON,
           known[(at + 1) % n]);
    Arrow(W - 6 - side / 2 - 3, y + 3, 2, ORANGE);
}

// ---- the frame ---------------------------------------------------------------

// the prologue has the strip alone, the Pocket is Alucard's, the monsters
// come with the bestiary
static int Shown(int p) {
    return g_StageId != STAGE_ST0 &&
           (p != PAGE_MONSTERS || Bestiary_Owned()) &&
           (p != PAGE_POCKET || g_PlayableCharacter == PLAYER_ALUCARD);
}

static int Tabs(void) {
    int n = 0;
    for (int p = 0; p < NUM_PAGES; p++) {
        n += Shown(p);
    }
    return n;
}

// the page of the i-th tab
static int TabPage(int i) {
    int p = 0;
    while (p < NUM_PAGES - 1 && (!Shown(p) || i--)) {
        p++;
    }
    return p;
}

// a tab is as wide as its word needs, the spare width shared
static const u8* TabWord(int p, u8* out) {
    static const char* const en[] = {"Map", "Hero", "Moves", "Monsters",
                                     "Pocket"};
    static const int word[] = {W_MAP, W_HERO, W_MOVES, W_HERO + 1, W_POCKET};
    const int items = p == PAGE_POCKET && UseMode();
    return Word(out, items ? W_ITEMS : word[p], items ? "Items" : en[p]);
}

static const u8* Tab(int tab, u8* out, int* x, int* w) {
    const int n = Tabs();
    int i, all = 0, before = 0, len;
    for (i = 0; i < n; i++) {
        TabWord(TabPage(i), out);
        all += Len(out);
        before += i < tab ? Len(out) : 0;
    }
    len = Len(TabWord(TabPage(tab), out));
    const int step = all * 8 + n * 4 <= W ? 8 : 7;
    const int spare = W - all * step;
    *x = before * step + tab * spare / n;
    *w = len * step + (tab + 1) * spare / n - tab * spare / n;
    return out;
}

static void Draw(int which) {
    u8 s[TEXT_MAX];

    n_hit = 0;
    if (g_GameState != Game_Play || g_DemoMode != Demo_None) {
        Background();
        msg_until = 0;
        memset(had, 0, sizeof(had)); // another game may be loaded next
        Centred(0, W, H / 2 - 16, Ascii(s, "Castlevania"), YELLOW);
        Centred(0, W, H / 2 + 2, Ascii(s, "Symphony of the Night"), GREY);
        return;
    }
    const int tabs = Tabs();
    which = Shown(which) ? which : PAGE_MAP_;
    Background();
    for (int i = 0; i < tabs; i++) {
        int x, w;
        const int p = TabPage(i);
        Tab(i, s, &x, &w);
        Gradient(x + 1, 1, w - 2, TAB_H - 2, 0x140C06, 0x000000);
        Line(x + 1, 1, w - 2, TAB_H - 2, p == which ? EDGE : EDGE_DARK);
        Text(x + (w - Len(s) * (Len(s) * 8 <= w - 2 ? 8 : 7)) / 2, 7, s, w - 2,
             p == which ? YELLOW : GREY);
        Hit(x, 0, w, TAB_H, A_TAB, p);
    }
    Strip();
    if (!tabs) {
        return; // no map in the prologue
    }
    if (which == PAGE_MAP_) {
        Map();
    } else if (which == PAGE_HERO) {
        Hero();
    } else if (which == PAGE_MOVES) {
        Moves();
    } else if (which == PAGE_MONSTERS) {
        Monsters();
    } else {
        Pocket();
    }
    Popup();
}

// why a tap did nothing
static void Refuse(int why) {
    static const struct {
        short word;
        const char* en;
    } say[] = {{W_NOT_NOW, "Not now"},
               {W_NOT_LEARNED, "Not learned yet"},
               {W_BAT_ONLY, "Bat form only"},
               {W_WOLF_ONLY, "Wolf form only"},
               {W_OWN_FORM, "Not in this form"},
               {W_NO_MP, "Not enough MP"}};
    u8 s[TEXT_MAX];
    Say(Word(s, say[why - CAST_NOT_NOW].word, say[why - CAST_NOT_NOW].en),
        NULL);
}

// a request that the next frame of the game answers
static struct {
    u32 frame;
    short kind, id;
} asked;

static void Ask(int kind, int id) {
    const int why = SimpleSpells_Ask(kind, id);
    if (why != CAST_OK) {
        Refuse(why);
        return;
    }
    asked.frame = g_Timer;
    asked.kind = kind;
    asked.id = id;
    msg_until = 0;
}

// 1: the frame of the request has run
static int Answer(void) {
    u8 s[TEXT_MAX], name[TEXT_MAX];
    if (!asked.kind || g_Timer == asked.frame) {
        return 0;
    }
    if (g_Simple.done != asked.frame + 1) {
        Refuse(CAST_NOT_NOW);
    } else if (asked.kind == ASK_CAST) {
        Word(s, W_CAST, "Cast:");
        Add(s, " ");
        Sjis(name, g_SpellDefs[asked.id].name, 0);
        Say(s, name);
    } else if (asked.kind == ASK_USE) {
        const int food = g_EquipDefs[asked.id].unk13 == 50;
        Word(s, food ? W_THROWN : W_USED, food ? "Thrown:" : "Used:");
        Add(s, " ");
        ItemName(name, asked.id);
        Say(s, name);
    }
    asked.kind = 0;
    return 1;
}

static void Tapped(int x, int y) {
    u8 s[TEXT_MAX], text[TEXT_MAX];
    int i = n_hit - 1;
    while (i >= 0 && !(x >= hit[i].x && x < hit[i].x + hit[i].w &&
                       y >= hit[i].y && y < hit[i].y + hit[i].h)) {
        i--;
    }
    if (i < 0) {
        // anywhere in the map window changes the view, as its button
        if (page == PAGE_MAP_ && Tabs() && y >= VIEW_Y && y < H - 2 &&
            x >= VIEW_X && x < W - VIEW_X) {
            map_near = !map_near;
        }
        return;
    }
    const int arg = hit[i].arg;
    switch (hit[i].act) {
    case A_TAB:
        page = arg;
        scroll = 0;
        mon = -1; // opens on the last monster killed
        mon_list = 0;
        msg_until = 0;
        break;
    case A_MAP:
        map_near = !map_near;
        break;
    case A_SUB:
        moves_sub = arg;
        break;
    case A_SPELL:
        Ask(ASK_CAST, arg);
        break;
    case A_ITEM:
        if (UseMode()) {
            Ask(ASK_USE, arg);
        } else { // a tap on the present one empties the Pocket
            Ask(ASK_PUT, arg == (int)g_QuickItem ? 0 : arg);
        }
        break;
    case A_SCROLL:
        scroll += arg;
        break;
    case A_MON:
        mon = arg;
        mon_list = 0;
        break;
    case A_LIST:
        mon_list = 1;
        scroll = 0;
        break;
    case A_SHOW: {
        const int id = arg & 0xFFF;
        if (arg >> 12) {
            Cells(s, g_AccessoryDefs[id].name);
            Sjis(text, g_AccessoryDefs[id].description, 0);
        } else {
            ItemName(s, id);
            Sjis(text, g_EquipDefs[id].description, 0);
        }
        Say(s, text);
        break;
    }
    }
}

static void Dump(const char* path) {
    static const struct {
        const char* end;
        int page, near_, sub;
    } shot[] = {{"", PAGE_MAP_, 1, 0},
                {".whole.ppm", PAGE_MAP_, 0, 0},
                {".hero.ppm", PAGE_HERO, 0, 0},
                {".spells.ppm", PAGE_MOVES, 0, 0},
                {".strikes.ppm", PAGE_MOVES, 0, 1},
                {".monsters.ppm", PAGE_MONSTERS, 0, 0},
                {".pocket.ppm", PAGE_POCKET, 0, 0}};
    const int keep = map_near, sub = moves_sub;
    for (int p = 0; p < (int)(sizeof(shot) / sizeof(*shot)); p++) {
        char name[1024];
        snprintf(name, sizeof(name), "%s%s", path, shot[p].end);
        FILE* f = fopen(name, "wb");
        if (!f) {
            continue;
        }
        map_near = shot[p].near_;
        moves_sub = shot[p].sub;
        Draw(shot[p].page);
        fprintf(f, "P6\n%d %d\n255\n", W, H);
        for (int i = 0; i < W * H; i++) {
            fwrite(pic + i * 4, 1, 3, f);
        }
        fclose(f);
    }
    map_near = keep, moves_sub = sub;
    Draw(page); // the hits of what is shown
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

    frames++;
    if (g_GameState == Game_Play && Tabs() && !Shown(page)) {
        page = PAGE_MAP_; // no such tab now: the map, and its taps
    }
    // use mode has no Pocket: what is in it goes back to the bag. A full bag
    // keeps it there until there is room.
    // (twice a second: each request costs a rewind key)
    static u32 pocket_next;
    if (UseMode() && g_QuickItem && g_QuickItem < NUM_HAND_ITEMS &&
        g_Status.equipHandCount[g_QuickItem] < 99 && frames >= pocket_next) {
        pocket_next = frames + 30;
        SimpleSpells_Ask(ASK_PUT, 0);
    }
    now |= Answer() | (msg_until && frames == msg_until);
    for (int i = 0; i < n; i++, now = 1) {
        Tapped(tap[i].x, tap[i].y);
    }
    // 10 times a second; a stage load or a rewind keeps the last picture
    static int blink;
    if ((++wait < 6 && !now && blink == Blink()) ||
        g_GameState == Game_NowLoading || Rewind_Busy()) {
        return;
    }
    wait = 0;
    blink = Blink();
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
