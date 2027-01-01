// SPDX-License-Identifier: AGPL-3.0-or-later
// The look of the panel (status strip, NEAR/WHOLE map, gilded frame, colours)
// is adapted from Symphony of the Night Dual (SotN-Dual) 0.41,
// commit 283f71a, https://github.com/Nihilspire/SotN-Dual
// Copyright (C) 2026 Nihilspire, AGPL-3.0. Changed for this port in 2027.
//
// The second display: tabs, a status strip and the page: the castle map, the
// hero. Moves, Monsters and Pocket are empty pages yet. View only: a tap picks
// a tab or the map view, the game does not change.
// SOTN_SECOND_DUMP=<file.ppm> draws a 310x270 panel with no window and writes
// to files on a change: the near map, <file>.whole.ppm, <file>.hero.ppm.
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
#include "pc.h"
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
    PAGE_Y = 43,  // under the tabs and the status strip
    // the map window; the page box of the hero is the same
    VIEW_X = 2,
    VIEW_Y = PAGE_Y + 2,
    ROW_H = 12,
    TEXT_MAX = 40,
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
    W_MONSTERS,
};

// the colours of SotN-Dual
#define WHITE 0xFFFFFF
#define YELLOW 0xFFD866
#define CYAN 0x9FC8FF
#define RED 0xFF6A5A
#define GREY 0x8A8AA8
#define GREEN 0x9CF58A
#define ORANGE 0xE0A878
#define EDGE 0xC8884A
#define EDGE_DARK 0x3A1C08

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
    static u8 bg[MAX_W * MAX_H * 4];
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
    Word(s, near_ ? W_NEAR : W_WHOLE, near_ ? "Near" : "Whole");
    const int w = Len(s) * 8;
    // clear of the 32 px corner
    Fill(W - 34 - w - 2, H - 21, w + 4, 13, 0x000010);
    Text(W - 34 - w, H - 20, s, w, GREY);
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

// ---- the hero page -------------------------------------------------------------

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

// a label at x and its value, which ends at x + w
static void Row(int x, int y, int w, int word, const char* en, const u8* value) {
    u8 s[TEXT_MAX];
    const int n = Len(value);
    const int step = (Len(Word(s, word, en)) + 1 + n) * 8 <= w ? 8 : 7;
    Text(x, y, s, w - (n + 1) * step, ORANGE);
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
    static const char* const stats[] = {"STR", "CON", "INT", "LCK"};
    const int alucard = g_PlayableCharacter == PLAYER_ALUCARD;
    const int y0 = VIEW_Y + 4;
    const int x = alucard ? PORTRAIT_W + 14 : 8, w = W - x - 8;
    const int half = (w - 8) / 2, x2 = x + half + 8;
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
        Value(x, y += ROW_H, w, W_MP, "MP", "%d/%d", g_Status.mp,
              g_Status.mpMax);
    }
    Value(x, y += ROW_H, w, W_HEARTS, "Heart", "%d/%d", g_Status.hearts,
          g_Status.heartsMax);
    if (!alucard) {
        Value(x, y += ROW_H, w, W_ROOMS, "Rooms", "%d", g_RoomCount, 0);
        Value(x, y += ROW_H, w, W_TIME, "Time", "%d:%02d",
              g_Status.timerHours, g_Status.timerMinutes);
        return;
    }
    y += ROW_H;
    Value(x, y, half, W_ATT, "ATT", "%d/%d", g_Status.attackHands[0],
          g_Status.attackHands[1]);
    Value(x2, y, half, W_ATT + 1, "DEF", "%d", g_Status.defenseEquip, 0);
    for (i = 0; i < 4; i++) {
        if (!(i & 1)) {
            y += ROW_H;
        }
        Value(i & 1 ? x2 : x, y, half, W_ATT + 2 + i, stats[i], "%d",
              HeroStat(i), 0);
    }
    Value(x, y += ROW_H, w, W_EXP, "Exp", "%d", g_Status.exp, 0);
    Value(x, y += ROW_H, w, W_NEXT_LEVEL, "Next", "%d",
          g_Status.level != 99
              ? g_ExpNext[g_Status.level + 1] - g_Status.exp
              : 0,
          0);
    y += ROW_H + 4;
    Value(x, y, half, W_GOLD, "Gold", "%d", g_Status.gold, 0);
    Value(x2, y, half, W_KILLS, "Kills", "%d", g_Status.killCount, 0);
    y += ROW_H;
    Value(x, y, half, W_ROOMS, "Rooms", "%d", g_RoomCount, 0);
    Value(x2, y, half, W_TIME, "Time", "%d:%02d", g_Status.timerHours,
          g_Status.timerMinutes);

    Portrait(8, y0);
    Line(8, y0, PORTRAIT_W, PORTRAIT_H, EDGE);
    Name(s, g_MenuStr[IsAlucart() ? 42 : 0]);
    Text(8, y0 + PORTRAIT_H + 4, s, PORTRAIT_W, YELLOW);
    Value(8, y0 + PORTRAIT_H + 4 + ROW_H, PORTRAIT_W, W_LEVEL, "Level", "%d",
          g_Status.level, 0);

    // worn: two hands, head, body, cloak, two rings
    y += ROW_H + 3;
    Fill(6, y, W - 12, 1, EDGE_DARK);
    y += 3;
    for (i = 0; i < 7; i++) {
        const int empty = i < 2 && !g_Status.equipment[i];
        Name(s, i < 2 ? g_EquipDefs[g_Status.equipment[i]].name
                      : g_AccessoryDefs[g_Status.wornEquipment[i - 2]].name);
        Text(8 + (i & 1) * (W / 2 - 6), y + i / 2 * ROW_H, s, W / 2 - 12,
             empty ? GREY : WHITE);
    }
}

// ---- the frame ---------------------------------------------------------------

// the prologue has the strip alone, the Pocket is Alucard's
static int Tabs(void) {
    return g_StageId == STAGE_ST0                  ? 0
           : g_PlayableCharacter == PLAYER_ALUCARD ? NUM_PAGES
                                                   : NUM_PAGES - 1;
}

// a tab is as wide as its word needs, the spare width shared
static const u8* Tab(int tab, u8* out, int* x, int* w) {
    static const char* const en[] = {
        "Map", "Hero", "Moves", "Monsters", "Pocket"};
    static const int word[] = {
        W_MAP, W_HERO, W_MOVES, W_MONSTERS, W_POCKET};
    const int n = Tabs();
    int i, all = 0, before = 0;
    for (i = 0; i < n; i++) {
        const int len = Len(Word(out, word[i], en[i]));
        all += len;
        before += i < tab ? len : 0;
    }
    const int step = all * 8 + n * 4 <= W ? 8 : 7;
    const int spare = W - all * step;
    const int len = Len(Word(out, word[tab], en[tab]));
    *x = before * step + tab * spare / n;
    *w = len * step + (tab + 1) * spare / n - tab * spare / n;
    return out;
}

static void Draw(int which) {
    u8 s[TEXT_MAX];

    if (g_GameState != Game_Play || g_DemoMode != Demo_None) {
        Background();
        s[0] = 0xFF;
        Add(s, "Castlevania");
        Centred(0, W, H / 2 - 16, s, YELLOW);
        s[0] = 0xFF;
        Add(s, "Symphony of the Night");
        Centred(0, W, H / 2 + 2, s, GREY);
        return;
    }
    const int tabs = Tabs();
    which = which < tabs ? which : PAGE_MAP_;
    Background();
    for (int i = 0; i < tabs; i++) {
        int x, w;
        Tab(i, s, &x, &w);
        Gradient(x + 1, 1, w - 2, TAB_H - 2, 0x140C06, 0x000000);
        Line(x + 1, 1, w - 2, TAB_H - 2, i == which ? EDGE : EDGE_DARK);
        Text(x + (w - Len(s) * (Len(s) * 8 <= w - 2 ? 8 : 7)) / 2, 7, s, w - 2,
             i == which ? YELLOW : GREY);
    }
    Strip();
    if (!tabs) {
        return; // no map in the prologue
    }
    if (which == PAGE_MAP_) {
        Map();
    } else if (which == PAGE_HERO) {
        Hero();
    }
}

static void Dump(const char* path) {
    static const struct {
        const char* end;
        int page, near_;
    } shot[] = {{"", PAGE_MAP_, 1},
                {".whole.ppm", PAGE_MAP_, 0},
                {".hero.ppm", PAGE_HERO, 0}};
    const int keep = map_near;
    for (int p = 0; p < 3; p++) {
        char name[1024];
        snprintf(name, sizeof(name), "%s%s", path, shot[p].end);
        FILE* f = fopen(name, "wb");
        if (!f) {
            continue;
        }
        map_near = shot[p].near_;
        Draw(shot[p].page);
        fprintf(f, "P6\n%d %d\n255\n", W, H);
        for (int i = 0; i < W * H; i++) {
            fwrite(pic + i * 4, 1, 3, f);
        }
        fclose(f);
    }
    map_near = keep;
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
        u8 s[TEXT_MAX];
        if (tap[i].y < TAB_H) {
            for (int t = 0; t < Tabs(); t++) {
                int x, w;
                Tab(t, s, &x, &w);
                if (tap[i].x >= x && tap[i].x < x + w) {
                    page = t;
                }
            }
        } else if (page == PAGE_MAP_ && Tabs() && tap[i].y >= VIEW_Y &&
                   tap[i].y < H - 2 && tap[i].x >= VIEW_X &&
                   tap[i].x < W - VIEW_X) {
            map_near = !map_near;
        }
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
