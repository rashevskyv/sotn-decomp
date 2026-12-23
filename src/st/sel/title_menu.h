// SPDX-License-Identifier: AGPL-3.0-or-later
// PC: the Saturn-style title menu. START opens it: one entry at a time in the
// gold frame (GAME START, SOUND TEST, OPTIONS). OPTIONS shows the rows of the
// menu.json page "title_options" and its submenus (other title_* pages).
// Included by title.c.
//
// Art: tools/title_menu_gfx.py makes title_menu_gfx.h in the build dir from
// disks/titlemenu/ (game-derived, never in git). Without it TITLE_MENU_ART is
// 0 and START works as before; so does title_menu = 0 in sotn.ini.
//
// Drawing: one HD atlas (psyz Psyz_HdTexAddMem) stands for a key rect in
// VRAM, so the quads show the atlas at the output resolution, with HD
// textures on or off. The layout is in the units of a 960 rows high screen,
// x from the middle.
#include "title_menu_gfx.h"

#if TITLE_MENU_ART
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <psyz/video.h>
#include "../../pc/title_options.h"

#define TM_VRAM_X 896
#define TM_VRAM_Y 256
#define TM_VRAM_W 64 // 256 texels of 4 bpp
#define TM_OT 0x1F0  // over every title primitive
#define TM_LINES 11  // option rows on screen
#define TM_WHITE 0x808080
#define TM_GOLD 0x386A80 // 0xBBGGRR, 0x80 is the picture's own colour

enum { TM_CLOSED, TM_MAIN, TM_OPTIONS, TM_HALL, TM_RESTART };
enum { TM_GAME_START, TM_SOUND_TEST, TM_OPTION_SCREEN, TM_ENTRIES };

static s32 s_TmState, s_TmEntry, s_TmRow, s_TmTop, s_TmNote;
static bool s_TmSent, s_TmFail; // the restart was asked for / did not start
static float s_TmCx, s_TmY0, s_TmKx, s_TmKy; // layout units to the canvas
static float s_TmOut = 0.75f; // screen pixels per layout unit

static u16 s_TmUnder[TM_VRAM_W * TM_ROWS]; // what the key rect covers

static void TmClose(void) {
    RECT rect = {TM_VRAM_X, TM_VRAM_Y, TM_VRAM_W, TM_ROWS};

    s_TmState = TM_CLOSED;
    LoadImage(&rect, (u_long*)s_TmUnder);
    DrawSync(0);
}

// the key rect into VRAM; the first time also the atlas that replaces it
static bool TmUpload(void) {
    static u16 key[TM_VRAM_W * TM_ROWS];
    static bool added;
    RECT rect = {TM_VRAM_X, TM_VRAM_Y, TM_VRAM_W, TM_ROWS};
    int w, h, i;

    StoreImage(&rect, (u_long*)s_TmUnder);
    DrawSync(0);

    for (i = 0; i < LEN(key); i++) {
        key[i] = (u16)(i * 31 + 0x544D);
    }
    LoadImage(&rect, (u_long*)key);
    DrawSync(0);
    if (Psyz_HdTexSize(
            TM_VRAM_X, TM_VRAM_Y, TM_VRAM_W, TM_ROWS, 4, &w, &h)) {
        return true; // loaded before, maybe by the other copy of this file
    }
    if (!added) {
        char name[64];
        const u8* p = (const u8*)key;
        u32 hash = 0x811C9DC5; // FNV-1a, as psyz hashes a rect
        u8* png = malloc(sizeof(g_TmPng)); // psyz keeps it for the run
        PsyzHdMemFile file;

        if (!png) {
            LoadImage(&rect, (u_long*)s_TmUnder);
            DrawSync(0);
            return false;
        }
        memcpy(png, g_TmPng, sizeof(g_TmPng));
        for (i = 0; i < (int)sizeof(key); i++) {
            hash = (hash ^ p[i]) * 0x01000193;
        }
        snprintf(name, sizeof(name), "titlemenu__%d_%d_%dx%d_4_%08x.png",
                 TM_VRAM_X, TM_VRAM_Y, TM_VRAM_W, TM_ROWS, hash);
        file.name = name;
        file.data = png;
        file.size = sizeof(g_TmPng);
        Psyz_HdTexAddMem("titlemenu", &file, 1);
        added = true;
        if (Psyz_HdTexSize(
                TM_VRAM_X, TM_VRAM_Y, TM_VRAM_W, TM_ROWS, 4, &w, &h)) {
            return true;
        }
    }
    LoadImage(&rect, (u_long*)s_TmUnder); // no HD here: the old title
    DrawSync(0);
    return false;
}

static void TmLayout(void) {
    PsyzRect a = Psyz_VideoGetDrawArea();
    PsyzRect shown = Psyz_VideoGetPresentArea();
    float w, h, pw, ph;

    if (g_Aspect == ASPECT_4_3) { // as TitleFillCanvas
        extern int Wide_Canvas(int*, int*, int*, int*);
        PsyzRect c;
        if (Wide_Canvas(&c.sx, &c.sy, &c.ex, &c.ey) && c.ex - c.sx == 320 &&
            c.ey - c.sy == DISP_TITLE_H) {
            a = c;
        }
    }
    w = a.ex - a.sx;
    h = a.ey - a.sy;
    pw = shown.ex - shown.sx;
    ph = shown.ey - shown.sy;
    s_TmCx = (a.sx + a.ex) / 2.0f;
    s_TmY0 = a.sy;
    s_TmKy = h / 960.0f;
    s_TmKx = pw > 0 && ph > 0 ? w * ph / (pw * 960.0f) : s_TmKy;
    s_TmOut = ph > 0 ? ph / 960.0f : 0.75f;
}

static s32 TmX(float x) { return (s32)floorf(s_TmCx + x * s_TmKx + 0.5f); }
static s32 TmY(float y) { return (s32)floorf(s_TmY0 + y * s_TmKy + 0.5f); }

// the texels u, v, tw, th of the atlas into the box x, y, w, h
static void TmQuad(float x, float y, float w, float h, s32 u, s32 v, s32 tw,
                   s32 th, u32 rgb) {
    POLY_GT4* poly = &g_CurrentBuffer->polyGT4[g_GpuUsage.gt4];
    s32 x0 = TmX(x), y0 = TmY(y), x1 = TmX(x + w), y1 = TmY(y + h);
    u8 r = rgb, g = rgb >> 8, b = rgb >> 16;

    if (g_GpuUsage.gt4 >= MAX_POLY_GT4_COUNT) {
        return;
    }
    v += TM_VRAM_Y & 0xFF;
    setPolyGT4(poly);
    setSemiTrans(poly, 0);
    setShadeTex(poly, 0);
    setXY4(poly, x0, y0, x1, y0, x0, y1, x1, y1);
    setUV4(poly, u, v, u + tw, v, u, v + th, u + tw, v + th);
    setRGB0(poly, r, g, b);
    setRGB1(poly, r, g, b);
    setRGB2(poly, r, g, b);
    setRGB3(poly, r, g, b);
    poly->tpage = getTPage(0, 0, TM_VRAM_X, TM_VRAM_Y);
    // no palette is read, but psyz looks where it is: a CLUT in a
    // framebuffer copies the screen to VRAM before every quad
    poly->clut = getClut(TM_VRAM_X, TM_VRAM_Y);
    AddPrim(&g_CurrentBuffer->ot[TM_OT], poly);
    g_GpuUsage.gt4++;
}

static void TmRect(float x, float y, float w, float h, u8 r, u8 g, u8 b) {
    POLY_G4* poly = &g_CurrentBuffer->polyG4[g_GpuUsage.g4];
    s32 x0 = TmX(x), y0 = TmY(y), x1 = TmX(x + w), y1 = TmY(y + h);

    if (g_GpuUsage.g4 >= MAX_POLY_G4_COUNT) {
        return;
    }
    x1 = MAX(x1, x0 + 1);
    y1 = MAX(y1, y0 + 1);
    setPolyG4(poly);
    setSemiTrans(poly, 0);
    setXY4(poly, x0, y0, x1, y0, x0, y1, x1, y1);
    setRGB0(poly, r, g, b);
    setRGB1(poly, r, g, b);
    setRGB2(poly, r, g, b);
    setRGB3(poly, r, g, b);
    AddPrim(&g_CurrentBuffer->ot[TM_OT - 1], poly); // under the text
    g_GpuUsage.g4++;
}

// the next code point of UTF-8 text
static u32 TmDecode(const char** s) {
    const u8* p = (const u8*)*s;
    u32 c = *p++;

    if (c >= 0xC0) {
        int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
        c &= 0x3F >> n;
        while (n-- && (*p & 0xC0) == 0x80) {
            c = c << 6 | (*p++ & 0x3F);
        }
    }
    *s = (const char*)p;
    return c;
}

// the same in capitals (the gothic font has no others)
static u32 TmNext(const char** s) {
    u32 c = TmDecode(s);

    if ((c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7) ||
        (c >= 0x430 && c <= 0x44F)) {
        c -= 0x20;
    } else if (c >= 0x450 && c <= 0x45F) {
        c -= 0x50;
    } else if (c == 0x491) {
        c = 0x490;
    }
    return c;
}

static const struct TmGlyph* TmFind(u32 cp) {
    int i;

    for (i = 0; i < LEN(g_TmGlyphs); i++) {
        if (g_TmGlyphs[i].cp == cp) {
            return &g_TmGlyphs[i];
        }
    }
    return NULL;
}

// TmRun in the serif font of the game: cells 8 pixels apart, a capital is
// rows 1..9 of the 11
static float TmSerifRun(const char* str, float x, float cy, float cap,
                        float squeeze, u32 rgb, bool draw) {
    // a pixel of a cell in layout units: a whole number of screen pixels,
    // so every stem has the same width
    const float s = MAX(1, (int)(cap / 9 * s_TmOut + 0.5f)) / s_TmOut;
    float pen = 0;

    while (*str) {
        const u32 cp = TmDecode(&str);
        int i;

        for (i = 0; draw && i < LEN(g_TmSerif); i++) {
            if (g_TmSerif[i].cp == cp) {
                TmQuad(x + pen * squeeze, cy - 5.5f * s,
                       TM_SERIF_W * s * squeeze, TM_SERIF_H * s, g_TmSerif[i].u,
                       g_TmSerif[i].v, TM_SERIF_TW, TM_SERIF_TH, rgb);
                break;
            }
        }
        pen += 8 * s;
    }
    return pen;
}

// One pass over a line: its width, and with draw the quads from x. s is the
// size of an atlas pixel in layout units. An x between two digits is the
// sign of a size (4x4), 30% smaller (owner).
static float TmRun(const char* str, float x, float cy, float cap, float squeeze,
                   u32 rgb, bool draw, bool serif) {
    const float s = cap / TM_CAP;
    float pen = 0;
    u32 prev = 0, cp;

    if (serif) {
        return TmSerifRun(str, x, cy, cap, squeeze, rgb, draw);
    }
    while (*str) {
        const struct TmGlyph* g;
        float k = s;

        cp = TmNext(&str);
        // the uk cells give the Cyrillic look-alike of X
        if ((cp == 'X' || cp == 0x425) && prev >= '0' && prev <= '9' &&
            *str >= '0' && *str <= '9') {
            cp = 0xD7;
            k = s * 0.7f;
        }
        prev = cp;
        g = TmFind(cp);
        if (!g) {
            pen += cap * 0.41f;
            continue;
        }
        if (draw) {
            // the baseline of the line, half a capital under its middle;
            // the smaller sign keeps its middle at cy
            float base = cy + cap / 2 * (k / s);
            TmQuad(x + pen * squeeze, base - TM_BASE * k,
                   g->w * TM_TEXEL * k * squeeze, TM_CELL_H * k, g->u, g->v,
                   g->w, TM_CELL_H / TM_TEXEL, rgb);
        }
        pen += g->adv * k;
    }
    return pen;
}

// a line with its middle at cy, cap = the height of a capital; align -1: from
// x, 0: centred on x, 1: ends at x. A line wider than max is squeezed.
static float TmText(const char* str, float x, float cy, float cap, int align,
                    float max, u32 rgb, bool serif) {
    float w = TmRun(str, 0, cy, cap, 1, rgb, false, serif);
    float squeeze = w > max ? max / w : 1;

    w *= squeeze;
    x -= align == 0 ? w / 2 : align > 0 ? w : 0;
    TmRun(str, x, cy, cap, squeeze, rgb, true, serif);
    return w;
}

#define TM_HELP_W 1240 // the widest line of a description (4:3 is 1280)

// the description at the bottom: one line, or two broken at the space that
// makes the longer one shortest
static void TmHelp(char* str, bool serif) {
    const float cap = serif ? 32 : 28;
    char *p, *cut = NULL;
    float best = 0;

    if (TmRun(str, 0, 0, cap, 1, 0, false, serif) > TM_HELP_W) {
        for (p = str; *p; p++) {
            float a, b;

            if (*p != ' ') {
                continue;
            }
            *p = 0;
            a = TmRun(str, 0, 0, cap, 1, 0, false, serif);
            b = TmRun(p + 1, 0, 0, cap, 1, 0, false, serif);
            *p = ' ';
            if (!cut || MAX(a, b) < best) {
                cut = p;
                best = MAX(a, b);
            }
        }
    }
    if (!cut) {
        TmText(str, 0, 912, cap, 0, TM_HELP_W, TM_WHITE, serif);
        return;
    }
    *cut = 0;
    TmText(str, 0, 890, cap, 0, TM_HELP_W, TM_WHITE, serif);
    TmText(cut + 1, 0, 934, cap, 0, TM_HELP_W, TM_WHITE, serif);
}

// the gold frame: the ends keep their shape, the middle stretches
static void TmFrame(float cy, float w, float h) {
    const float s = h / TM_FRAME_H, end = 96 * s;
    const s32 e = 96 / TM_TEXEL, tw = TM_FRAME_W / TM_TEXEL;
    const s32 th = TM_FRAME_H / TM_TEXEL;

    TmQuad(-w / 2, cy - h / 2, end, h, TM_FRAME_U, TM_FRAME_V, e, th, TM_WHITE);
    TmQuad(-w / 2 + end, cy - h / 2, w - 2 * end, h, TM_FRAME_U + e,
           TM_FRAME_V, tw - 2 * e, th, TM_WHITE);
    TmQuad(w / 2 - end, cy - h / 2, end, h, TM_FRAME_U + tw - e, TM_FRAME_V, e,
           th, TM_WHITE);
}

// an arrow of the frame's scale, drawn 2/3 of its picture size
static void TmArrow(float y, s32 u, s32 v, s32 w, s32 h) {
    const s32 tw = (w + TM_TEXEL - 1) / TM_TEXEL;
    const s32 th = (h + TM_TEXEL - 1) / TM_TEXEL;

    TmQuad(-w / 3.0f, y, tw * TM_TEXEL * 2 / 3.0f, th * TM_TEXEL * 2 / 3.0f, u,
           v, tw, th, TM_WHITE);
}

static const char* TmWord(const char* en, const char* uk, const char* es) {
    return g_Lang == PCLANG_UK ? uk : g_Lang == PCLANG_ES ? es : en;
}

#ifndef TM_CORE_ONLY // the drawing above also makes src/pc/game_over_menu.c

// The sel overlay is compiled through sotn_str, which writes the source as
// Shift-JIS: text outside ASCII must be \u escapes.
// Pochaty hru, Muzychna zala, Nalashtuvannia
#define UK_START "\u041F\u043E\u0447\u0430\u0442\u0438 \u0433\u0440\u0443"
#define UK_SOUND                                                               \
    "\u041C\u0443\u0437\u0438\u0447\u043D\u0430 \u0437\u0430\u043B\u0430"
#define UK_OPTIONS                                                             \
    "\u041D\u0430\u043B\u0430\u0448\u0442\u0443\u0432\u0430\u043D\u043D\u044F"
#define ES_SOUND "Sala de m\u00FAsica"

#include "music_hall_menu.h"

#define UK_RESTARTING                                                          \
    "\u041F\u0435\u0440\u0435\u0437\u0430\u043F\u0443\u0441\u043A, "     \
    "\u0449\u043E\u0431 \u0437\u0430\u0441\u0442\u043E\u0441\u0443"       \
    "\u0432\u0430\u0442\u0438 "                                                \
    "\u043D\u0430\u043B\u0430\u0448\u0442\u0443\u0432\u0430\u043D"        \
    "\u043D\u044F"
#define UK_NORESTART                                                           \
    "\u041D\u0435 \u0432\u0434\u0430\u043B\u043E\u0441\u044F "           \
    "\u043F\u0435\u0440\u0435\u0437\u0430\u043F\u0443\u0441\u0442"       \
    "\u0438\u0442\u0438"

static void TmDrawMain(void) {
    const char* label =
        s_TmEntry == TM_GAME_START
            ? TmWord("Game start", UK_START, "Jugar")
        : s_TmEntry == TM_SOUND_TEST
            ? TmWord("Sound test", UK_SOUND, ES_SOUND)
            : TmWord("Options", UK_OPTIONS, "Opciones");
    const bool serif = PortMenu_TitleSerif(TITLE_ROW_LABEL);
    float w = TmRun(label, 0, 0, 46, 1, 0, false, serif);

    // in one OT slot the primitive added first is drawn last, on top
    TmText(label, 0, 688, 46, 0, 1100, TM_WHITE, serif);
    TmFrame(688, MAX(448.0f, w + 150), 80);
    TmArrow(616, TM_UP_U, TM_UP_V, TM_UP_W, TM_UP_H);
    TmArrow(736, TM_DOWN_U, TM_DOWN_V, TM_DOWN_W, TM_DOWN_H);
    if (s_TmNote) { // the Music Hall did not open, or the restart did not start
        s_TmNote--;
        TmText(s_TmFail ? TmWord("Could not restart", UK_NORESTART,
                                 "No se pudo reiniciar")
                        : TmWord("Unavailable", UK_NONE, "No disponible"),
               0, 790, 32, 0, 1100, TM_GOLD, serif);
    }
}

static void TmDrawRestart(void) {
    TmText(TmWord("Restarting to apply the settings", UK_RESTARTING,
                  "Reiniciando para aplicar los ajustes"),
           0, 500, 40, 0, 1100, TM_GOLD, PortMenu_TitleSerif(TITLE_ROW_LABEL));
}

static void TmDrawOptions(void) {
    const int n = PortMenu_TitleRows();
    const bool names = PortMenu_TitleSerif(TITLE_ROW_LABEL);
    const bool values = PortMenu_TitleSerif(TITLE_ROW_VALUE);
    const bool help = PortMenu_TitleSerif(TITLE_ROW_HELP);
    char label[200], value[200];
    int i;

    PortMenu_TitleHeading(label, sizeof(label));
    TmText(label[0] ? label : TmWord("Options", UK_OPTIONS, "Opciones"), 0, 62,
           66, 0, 1100, TM_GOLD, names);
    for (i = 0; i < TM_LINES && s_TmTop + i < n; i++) {
        const int row = s_TmTop + i;
        const float y = 150 + i * 65;
        float vw = 0;

        if (row == s_TmRow) { // the border, then the fill under it
            TmRect(-570, y - 31, 1140, 4, 0xD9, 0xA8, 0x3A);
            TmRect(-570, y + 27, 1140, 4, 0xD9, 0xA8, 0x3A);
            TmRect(-570, y - 31, 4, 62, 0xD9, 0xA8, 0x3A);
            TmRect(566, y - 31, 4, 62, 0xD9, 0xA8, 0x3A);
            TmRect(-570, y - 31, 1140, 62, 0x50, 0x08, 0x08);
        }
        PortMenu_TitleRowText(row, TITLE_ROW_LABEL, label, sizeof(label));
        PortMenu_TitleRowText(row, TITLE_ROW_VALUE, value, sizeof(value));
        if (value[0]) {
            vw = TmText(value, 530, values ? y : y + 4, values ? 42 : 38, 1,
                        600, TM_WHITE, values);
        }
        // Leave room for the gothic accents inside the selection frame.
        TmText(label, -530, names ? y : y + 4, names ? 42 : 38, -1, 1030 - vw,
               TM_WHITE, names);
    }
    // more rows above or under: the arrows of the title menu
    if (s_TmTop > 0) {
        TmArrow(96, TM_UP_U, TM_UP_V, TM_UP_W, TM_UP_H);
    }
    if (s_TmTop + TM_LINES < n) {
        TmArrow(836, TM_DOWN_U, TM_DOWN_V, TM_DOWN_W, TM_DOWN_H);
    }
    if (PortMenu_TitleWarning(s_TmRow, 0)) { // in place of the help line
        // the serif lines are wider: smaller, so they squeeze less
        for (i = 0; i < 2; i++) {
            TmText(PortMenu_TitleWarning(s_TmRow, i), 0, 890 + i * 44,
                   help ? 27 : 30, 0, TM_HELP_W, TM_GOLD, help);
        }
    } else if (s_TmRow < n) {
        PortMenu_TitleRowText(s_TmRow, TITLE_ROW_HELP, label, sizeof(label));
        TmHelp(label, help);
    }
}

// The title primitives under the menu (D_801BB010, in the order of step 0):
// the menu hides PRESS START; the options screen keeps only the background,
// darkened.
static void TmTitlePrims(Primitive* prim, bool options) {
    int i;

    for (i = 0; prim != NULL && i < 17; prim = prim->next, i++) {
        if (i < 3) {
            prim->drawMode = DRAW_HIDE;
        } else if (i >= 7 && i < 11) { // the background, its own tint
            prim->r0 = options ? 0x24 : 0x60;
            prim->g0 = options ? 0x2A : 0x70;
            prim->b0 = options ? 0x24 : 0x60;
        } else if (options) {
            prim->drawMode = DRAW_HIDE;
        } else if (i >= 15) {
            prim->drawMode = DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;
        } else {
            prim->drawMode = DRAW_COLORS;
        }
    }
}

bool TitleMenuIsOpen(void) { return s_TmState != TM_CLOSED; }

static void TitleMenuReset(void) {
    MhClose();
    s_TmState = TM_CLOSED;
    // Unpack the atlas now, on the black screen before the title: it takes
    // 0.2 s on Switch 1, and at START the moving title would stop for it.
    if (PortMenu_TitleMenuOn() && TmUpload()) {
        TmClose();
    }
}

// Once a frame of the PRESS START step. false: the menu is closed and does
// not want this press, the title goes on as before.
static bool TitleMenuUpdate(Primitive* prims) {
    u16 tap = g_pads[0].tapped, step = g_pads[0].repeat;
    bool confirm, back;

    if (s_TmState == TM_CLOSED) {
        const bool reopen = g_SelTitleReturn != 0;

        g_SelTitleReturn = 0;
        if (!(reopen || (tap & PAD_START)) || !PortMenu_TitleMenuOn() ||
            !TmUpload()) {
            return false;
        }
        s_TmState = TM_MAIN;
        s_TmEntry = TM_GAME_START;
        s_TmNote = 0;
        // PRESS START sounds as Start game; the return from the file select
        // keeps the soft sound
        g_api.PlaySfx(reopen ? SFX_UI_MOVE : SFX_START_SLAM_B);
        tap = step = 0;
    }
    confirm = (tap & (PAD_MENU_CONFIRM | PAD_START)) != 0;
    back = (tap & (PAD_TRIANGLE | PAD_CIRCLE)) != 0;

    if (s_TmState == TM_MAIN) {
        if (back) {
            TmClose();
            g_api.PlaySfx(SFX_UI_MP_FULL);
            TmTitlePrims(prims, false);
            return true;
        }
        if (step & (PAD_UP | PAD_DOWN)) {
            s_TmEntry =
                (s_TmEntry + (step & PAD_UP ? TM_ENTRIES - 1 : 1)) % TM_ENTRIES;
            s_TmNote = 0;
            g_api.PlaySfx(SFX_UI_MOVE);
        } else if (confirm) {
            switch (s_TmEntry) {
            case TM_GAME_START: // what START did before the menu
                TmClose();
                TmTitlePrims(prims, false); // no PRESS START in the next frame
                g_api.PlaySfx(SFX_START_SLAM_B);
                g_GameEngineStep++;
                return true;
            case TM_SOUND_TEST: // the Music Hall
                if (MhOpen()) {
                    s_TmState = TM_HALL;
                    s_TmNote = 0;
                    s_TmFail = false;
                    g_api.PlaySfx(SFX_START_SLAM_B);
                    confirm = false;
                    step = 0;
                } else {
                    s_TmNote = 120;
                    s_TmFail = false;
                    g_api.PlaySfx(SFX_UI_MP_FULL);
                }
                break;
            case TM_OPTION_SCREEN:
                PortMenu_TitleOpen();
                s_TmState = TM_OPTIONS;
                s_TmRow = s_TmTop = 0;
                g_api.PlaySfx(SFX_START_SLAM_B);
                confirm = false;
                break;
            }
        }
    }
    if (s_TmState == TM_OPTIONS) {
        const int n = PortMenu_TitleRows();

        if (s_TmRow >= n) {
            s_TmRow = 0;
        }
        if (!back && n && confirm) {
            const int did = PortMenu_TitleConfirm(s_TmRow);

            back = did == TITLE_LEAVE;
            if (did == TITLE_ENTERED) {
                s_TmRow = s_TmTop = 0;
            }
            if (did != TITLE_NOTHING && !back) {
                g_api.PlaySfx(SFX_UI_MOVE);
            }
        } else if (!back && n && (step & (PAD_UP | PAD_DOWN))) {
            s_TmRow = (s_TmRow + (step & PAD_UP ? n - 1 : 1)) % n;
            g_api.PlaySfx(SFX_UI_MOVE);
        } else if (!back && n && (step & (PAD_LEFT | PAD_RIGHT))) {
            if (PortMenu_TitleRowChange(s_TmRow, step & PAD_LEFT ? -1 : 1)) {
                g_api.PlaySfx(SFX_UI_MOVE);
            }
        }
        if (back) { // one level up, the cursor on the row that was opened
            const int up = PortMenu_TitleBack();

            if (up < 0) {
                s_TmState = TM_MAIN;
                if (PortMenu_TitleRestartPending()) { // no Restart row here
                    s_TmState = TM_RESTART;
                    s_TmNote = 60; // the message, then the restart
                    s_TmSent = false;
                }
            } else {
                s_TmRow = up;
                s_TmTop = 0;
            }
            g_api.PlaySfx(SFX_UI_MP_FULL);
        }
        s_TmTop = MIN(s_TmTop, s_TmRow);
        s_TmTop = MAX(s_TmTop, s_TmRow - TM_LINES + 1);
    }
    if (s_TmState == TM_RESTART && s_TmNote > 0) {
        s_TmNote--;
    } else if (s_TmState == TM_RESTART && !s_TmSent) {
        s_TmSent = true; // on success the process ends at the next event poll
        if (!PortMenu_TitleRestart()) {
            s_TmState = TM_MAIN;
            s_TmFail = true;
            s_TmNote = 120;
        }
    }
    if (s_TmState == TM_HALL && !MhInput(step, confirm, back)) {
        s_TmState = TM_MAIN;
    }
    TmTitlePrims(prims, s_TmState != TM_MAIN);
    TmLayout();
    if (s_TmState == TM_RESTART) {
        TmDrawRestart();
    } else if (s_TmState == TM_OPTIONS) {
        TmDrawOptions();
    } else if (s_TmState == TM_HALL) {
        MhDraw();
    } else {
        TmDrawMain();
    }
    return true;
}
#endif // TM_CORE_ONLY
#elif !defined(TM_CORE_ONLY)
bool TitleMenuIsOpen(void) { return false; }
static void TitleMenuReset(void) {}
static bool TitleMenuUpdate(Primitive* prims) {
    (void)prims;
    return false;
}
#endif
