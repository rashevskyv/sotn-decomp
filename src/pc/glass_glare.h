// SPDX-License-Identifier: AGPL-3.0-or-later
// Marble Gallery clock glass (NO0, PC port only). sotn.ini glass_fx = 0
// keeps the original glass sprites.
//
// The look the owner approved on 2026-12-17: the mockup
// research/clock_glare_page/page.tpl.html (sotn-native) with its default
// values. A glass pane (EntityBackgroundBlock params 5-15 and 18: frames
// 34-36 are the clock faces, 24x24; frames 37-40 are the doors, 16x48) is not
// drawn from its sprite parts. It is drawn from the owner's glass mask of its
// frame, on flat glass in the tones of its CLUT 81 ramp (1 lightest .. 14
// darkest), with three layers:
//  1. The far wall in the glass: a 96 x 83 tile of 3 arched windows (light
//     panes; dark frame, bars and wall). It moves with 0.1 of the camera
//     motion. The light tone breathes and one curtain sways.
//  2. Dirt fixed on each pane: a dark outline and corners, runs from the top,
//     smudges, dust, a rare crack and a cobweb in about 1 pane in 4 (seed 7).
//  3. The glare2 diagonal bands, as additive copies of the pane quad. They
//     move with 0.6 of the camera motion.
// The CPU writes each visible pane as a 4bpp picture (texel = ramp index,
// 15 = the breathing light tone) into VRAM that NO0 never samples: the texel
// column u 240..255 of the tile pages 9..14 (no tile uses it, F_NO0 holds 0
// there) and two own CLUTs at 976,96 (0 in F_NO0, no sprite part uses it).
// Not page 8: with the Saturn stitches (ENABLE_SATURN_STAGES) F_NO0 has tile
// pixels in its column, rows 0..47 (tiles 0x6FF, 0x708, 0x709 of room 0).
// One textured quad for a door, two for a face (a column is 16 texels wide),
// blended 50/50 like the sprite. Changed columns go to VRAM once a frame.
// RNO0 keeps its sprites: its frames were not checked against the masks.
#ifndef GLASS_GLARE_H
#define GLASS_GLARE_H

// Stage side: EntityBackgroundBlock stores GlassGlareMark(params) in unk78.
// DestroyEntity clears it.
#define GLARE_TAG 0x474C4100      // "GLA"
#define GLARE_PANE_PARAMS 0x4FFE0 // 5-15, 18: the glass panes

static inline s32 GlassGlareMark(u16 params) {
    if (params < 19 && ((GLARE_PANE_PARAMS >> params) & 1)) {
        return GLARE_TAG | params;
    }
    return 0;
}

#define GLASS_GLARE_IS(e) (((e)->unk78 & ~0xFF) == GLARE_TAG)

// ---- Nudges: the Server page /glass (src/pc/editor_net.c) -------------------
// The owner aligns each pane by hand. A pane moves by the nudge of its frame
// plus its own nudge, in game px; its picture, dirt and bands move with it.
// The live tables are in src/pc/apron.c, outside the rewind range. To bake
// the "c" text of the page's JSON, replace these three macros.
// frames 34..40: {dx, dy}
#define GLASS_NUDGE_FRAMES                                                     \
    {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, {0, 0}, { 0, 0 }
// panes: {room (PortMenu_Room() in NO0), world x, params, dx, dy}
#define GLASS_NUDGE_PANES                                                      \
    {10, 128, 13, -1, 0}, {10, 80, 11, 0, 1}, {10, 128, 15, -1, 1},            \
        {10, 176, 11, 0, 1}, {10, 224, 9, 0, 1}, {10, 272, 11, 0, 1},          \
        {10, 320, 15, -1, 1}, {10, 320, 13, -1, 0}, {10, 384, 8, 0, 1},        \
        {10, 448, 10, 0, 1}, {10, 496, 15, -1, 1}, {10, 496, 13, -1, 0},       \
        {10, 544, 12, -1, 0}, {10, 544, 14, -1, 0}, {10, 592, 13, -1, 0},      \
        {10, 592, 15, -1, 1}, {10, 688, 13, -1, 0}, {10, 688, 15, -1, 1},      \
    {                                                                          \
        10, 640, 11, 0, 1                                                      \
    }
#define GLASS_NUDGE_ON 1 // 1 when a macro above holds a nudge
#define GLASS_NUDGE_MAX 64

typedef struct {
    s16 room, x; // the room and the world x of the entity
    u8 params;   // EntityBackgroundBlock params; 0: a free slot, the end
    s8 dx, dy;   // game px, -32..32
    u8 orig;     // 1: the Server shows the original sprite of this pane
} GlassNudge;

extern s8 g_GlassFrameNudge[7][2];
extern GlassNudge g_GlassNudge[GLASS_NUDGE_MAX];
extern u8 g_GlassNudgeOn; // 0: no nudge and no orig anywhere, no lookup
extern int g_GlassFx;     // sotn.ini glass_fx
int PortMenu_Room(void);

// the mask rect that holds glass: x, y, w, h in the mask (faces, doors)
static inline const s8* GlassCrop(s32 door) {
    static const s8 crop[2][4] = {{3, 2, 18, 20}, {1, 4, 14, 39}};
    return crop[door];
}

// The screen rect r (x, y, w, h) of the glass of a pane at screen x, y in
// frame pose, moved by dx, dy. The masks: faces 24x24 at (-12, -12) from the
// entity, doors 16x48 at (-8, -24). A pane that faces left mirrors them, as
// RenderEntities mirrors the sprite parts.
static inline void GlassPaneRect(
    s32 x, s32 y, s32 pose, s32 mirror, s32 dx, s32 dy, s32* r) {
    s32 door = pose >= 37, w = door ? 16 : 24, ox = door ? -8 : -12;
    const s8* c = GlassCrop(door);
    r[0] = x + (mirror ? -ox - w + 1 : ox) + c[0] + dx;
    r[1] = y + (door ? -24 : -12) + c[1] + dy;
    r[2] = c[2];
    r[3] = c[3];
}

// GLASS_FALLBACK: the nudge of a pane that has no exact entry, derived from the
// owner's NO0 room 10 entries by params. REMOVE THIS to drop the fallback:
// faces 12-14 -> (-1, 0), doors 15 -> (-1, 1), doors 8-11 -> (0, 1), else 0.
static inline void GlassFallback(s32 params, s32* dx, s32* dy) {
    *dx = *dy = 0;
    if (params >= 12 && params <= 14) {
        *dx = -1;
    } else if (params == 15) {
        *dx = -1, *dy = 1;
    } else if (params >= 8 && params <= 11) {
        *dy = 1;
    }
}

// The nudge dx, dy of pane e at world x wx in frame pose (34..40).
// 1: the Server asks for the original sprite of this pane.
static inline s32 GlassNudgeOf(
    const Entity* e, s32 wx, s32 pose, s32* dx, s32* dy) {
    const GlassNudge* n;
    s32 room, fx, fy;
    if (!g_GlassNudgeOn) {
        GlassFallback(e->params, dx, dy);
        return 0;
    }
    *dx = g_GlassFrameNudge[pose - 34][0];
    *dy = g_GlassFrameNudge[pose - 34][1];
    room = PortMenu_Room();
    for (n = g_GlassNudge; n < g_GlassNudge + GLASS_NUDGE_MAX && n->params;
         n++) {
        if (n->room == room && n->x == wx && n->params == e->params) {
            *dx += n->dx;
            *dy += n->dy;
            return n->orig;
        }
    }
    GlassFallback(e->params, &fx, &fy); // no exact entry
    *dx += fx;
    *dy += fy;
    return 0;
}

#ifdef GLASS_GLARE_DRAW
// RenderEntities side.
#include <math.h>
#include <string.h>

// ---- Look: tune here (the mockup defaults) ---------------------------------
// Layer 3, the bands (glare2): the pattern repeats every GLARE_PERIOD px of
// screen x + y * GLARE_SLANT. Keep the slant 1, -1 or 0 and the numbers whole,
// so that every cut falls on a whole pixel.
#define GLARE_PERIOD 96.0f
#define GLARE_SLANT 1.0f
#define GLARE_R 255
#define GLARE_G 248
#define GLARE_B 232
// centre, half width, peak light added at the centre (0-255); the light
// falls to 0 at centre +- half width
#define GLARE_BANDS                                                            \
    {20.0f, 11.0f, 44.0f}, { 44.0f, 3.0f, 30.0f }
// mean brightness of the glass texels the peaks were tuned for (face, door)
#define GLARE_TEXEL_FACE 144
#define GLARE_TEXEL_DOOR 80
// Parallax: the share of the camera motion a pattern follows. 0 = fixed to
// the screen, 1 = fixed to the glass.
#define GLARE_PARALLAX_BANDS 0.6
#define GLARE_PARALLAX_WINDOWS 0.1
// Layer 1, the windows: tile period in px; per window x in the period, width,
// top, height, arched, curtain
#define GLARE_WIN_PERIOD 96
#define GLARE_WINS                                                             \
    {6, 22, 2, 80, 1, 1}, {38, 22, 2, 80, 1, 0}, { 70, 22, 2, 80, 1, 0 }
#define GLARE_WIN_MULLIONS 1 // vertical bars
#define GLARE_WIN_TRANSOMS 3 // cross bars
#define GLARE_WIN_BAR_PX 1
#define GLARE_WIN_FRAME_PX 1
#define GLARE_WIN_MID 0 // 1: a mid tone along the inside of the frame
// light tone = this CLUT 81 entry; dark = + DARK_STEPS, mid = + DARK_STEPS / 2
#define GLARE_PANE_INDEX_FACE 4
#define GLARE_PANE_INDEX_DOOR 8
#define GLARE_WIN_DARK_STEPS 2
// tile row = screen y + ROW: the part of the wall each kind of pane shows
#define GLARE_WIN_ROW_FACE (-91)
#define GLARE_WIN_ROW_DOOR (-96)
// breathing: the light tone gets up to STEPS ramp entries lighter, HZ times a
// second
#define GLARE_BREATH_STEPS 1.0
#define GLARE_BREATH_HZ 0.08
// curtain: wind 0-100 (3 px sway at the hem at 100), speed, folds, width in %
// of the window, side 0 left, 1 right, 2 both
#define GLARE_CURT_WIND 60.0
#define GLARE_CURT_SPEED 0.15
#define GLARE_CURT_FOLDS 2
#define GLARE_CURT_WIDTH 40.0
#define GLARE_CURT_SIDE 0
// Layer 2, the dirt: amount scales the counts; edge in px; specks per 100
// glass px; smudge radius in px; ramp entries darker per dirt level
#define GLARE_DIRT_SEED 7
#define GLARE_DIRT_AMOUNT 1.0
#define GLARE_DIRT_STREAKS 2
#define GLARE_DIRT_EDGE_PX 1
#define GLARE_DIRT_SPECKS 3.0
#define GLARE_DIRT_SMUDGE 3.0
#define GLARE_DIRT_COBWEB 1
#define GLARE_DIRT_STEPS 1
// ---------------------------------------------------------------------------

#define GLASS_PI 3.141592653589793

// The owner's glass masks (mask/masks_owner.json), frames 34-40: bit x of
// row y is 1 on glass. Placed by GlassPaneRect on the frame cell of the
// sprite parts (checked: 0, 0 is the best fit of every mask on its frame).
// They are larger than the sprite: they fill the mullion gaps and the open
// or broken leaves of frames 35, 36, 38, 39 and 40.
static const u32 c_GlassMask[7][48] = {
    {0x000000, 0x000000, 0x007E00, 0x01FF80, 0x03FFC0, 0x07FFE0, 0x0FFFF0,
     0x0FFFF0, 0x1FFFF8, 0x1FFFF8, 0x1FFFF8, 0x1FFFF8, 0x1FFFF8, 0x1FFFF8,
     0x1FFFF8, 0x0FFFF0, 0x0FFFF0, 0x0FFFF0, 0x07FFE0, 0x03FFC0, 0x01FF80,
     0x007E00, 0x000000, 0x000000},
    {0x000000, 0x000000, 0x007E00, 0x00FF00, 0x03FF00, 0x07FF00, 0x0FFFC0,
     0x0FFFC0, 0x1FFFC0, 0x1FFFE0, 0x1FFFF8, 0x03FFF8, 0x01FFF8, 0x01FFF8,
     0x10FFF8, 0x1067F0, 0x0807F0, 0x0C03F0, 0x0401E0, 0x0211C0, 0x01B180,
     0x007000, 0x000000, 0x000000},
    {0x000000, 0x000000, 0x007E00, 0x01FF80, 0x03FFC0, 0x07FFE0, 0x0FFFF0,
     0x0FFFF0, 0x1FFFF8, 0x1FFFF8, 0x1FFFF8, 0x1FFFF8, 0x1FFFF8, 0x1FFFF8,
     0x1FFFF8, 0x0FFFF0, 0x0FFFF0, 0x0FFFF0, 0x07FFE0, 0x03FFC0, 0x01FF80,
     0x007E00, 0x000000, 0x000000},
    {0x0000, 0x0000, 0x0000, 0x0000, 0x03C0, 0x07E0, 0x6FF6, 0x7FFE,
     0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE,
     0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE,
     0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE,
     0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x3FFC,
     0x07E0, 0x03C0, 0x0180, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000},
    {0x0000, 0x0000, 0x0000, 0x0000, 0x03C0, 0x0020, 0x6036, 0x701E,
     0x601E, 0x0006, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000,
     0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0780,
     0x07E0, 0x0FF0, 0x7FF0, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE,
     0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x3FFC,
     0x07E0, 0x03C0, 0x0180, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000},
    {0x0000, 0x0000, 0x0000, 0x0000, 0x03C0, 0x0400, 0x6C06, 0x780E,
     0x7806, 0x6000, 0x0000, 0x0000, 0x0000, 0x0000, 0x4000, 0x7C00,
     0x7C00, 0x7FC0, 0x7FC0, 0x7F80, 0x7F00, 0x7F00, 0x7F00, 0x3FE0,
     0x1FE0, 0x0FF0, 0x0FFE, 0x3FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE,
     0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x3FFC,
     0x07E0, 0x03C0, 0x0180, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000},
    {0x0000, 0x0000, 0x0000, 0x0000, 0x03C0, 0x07E0, 0x6FF6, 0x7FFE,
     0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE,
     0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE,
     0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE,
     0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x7FFE, 0x3FFC,
     0x07E0, 0x03C0, 0x0180, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000},
};

// CLUT 81 of NO0 (F_NO0, VRAM 0x210,0xF5), the glass ramp: every colour has
// the STP bit, so every glass texel blends 50/50.
static const u16 c_GlassClut81[16] = {
    0x0000, 0xDAF8, 0xD2B6, 0xCA74, 0xC232, 0xB9F0, 0xB1AE, 0xA96C,
    0xA12A, 0x98E8, 0x90A6, 0x8864, 0x8443, 0x8022, 0x8001, 0x8000};

// a mask of one frame, as the screen shows it
typedef struct {
    s32 f, w, h, mirror; // f: frame - 34
} GlassMaskRef;

static s32 GlassGlass(const GlassMaskRef* m, s32 x, s32 y) {
    if (x < 0 || y < 0 || x >= m->w || y >= m->h) {
        return 0;
    }
    return c_GlassMask[m->f][y] >> (m->mirror ? m->w - 1 - x : x) & 1;
}

// Math.round of the mockup
static s32 GlassRound(double v) { return (s32)floor(v + 0.5); }

// a glass ramp entry: 1 lightest .. 14 darkest
static s32 GlassIdx(s32 i) { return i < 1 ? 1 : i > 14 ? 14 : i; }

// ---- Layer 1: the window tile ----------------------------------------------
static const s16 c_GlassWins[][6] = {GLARE_WINS};
static u8 s_GlassLv[240][GLARE_WIN_PERIOD];  // 0 dark, 1 mid, 2 light
static u8 s_GlassWid[240][GLARE_WIN_PERIOD]; // window number + 1, 0 = wall
static s32 s_GlassTileH;
static s8 s_GlassSway[64]; // the curtain sine, s8

static s32 GlassWinInside(const s16* a, s32 x, s32 y) {
    double r = a[1] / 2.0, dx, dy;
    if (x < 0 || x >= a[1] || y < 0 || y >= a[3]) {
        return 0;
    }
    if (!a[4] || y >= r) {
        return 1;
    }
    dx = x + 0.5 - r;
    dy = r - (y + 0.5);
    return dx * dx + dy * dy <= r * r;
}

// whole-pixel distance to the outside of the window (1 = edge pixel)
static s32 GlassWinEdge(const s16* a, s32 x, s32 y) {
    s32 i, j, k;
    for (k = 1; k <= 4; k++) {
        for (j = -k; j <= k; j++) {
            for (i = -k; i <= k; i++) {
                if ((i == k || i == -k || j == k || j == -k) &&
                    !GlassWinInside(a, x + i, y + j)) {
                    return k;
                }
            }
        }
    }
    return 5;
}

// on one of n evenly spaced bars across len px
static s32 GlassWinBar(s32 p, s32 n, s32 len) {
    s32 b, c;
    for (b = 1; b <= n; b++) {
        c = GlassRound(GLARE_WIN_FRAME_PX + (double)(b * len) / (n + 1) -
                       GLARE_WIN_BAR_PX / 2.0);
        if (p >= c && p < c + GLARE_WIN_BAR_PX) {
            return 1;
        }
    }
    return 0;
}

static void GlassTileInit(void) {
    const s32 P = GLARE_WIN_PERIOD, ft = GLARE_WIN_FRAME_PX;
    const s16* a;
    s32 n, x, y, d, ty, o;
    s_GlassTileH = 1;
    for (n = 0; n < LEN(c_GlassWins); n++) {
        a = c_GlassWins[n];
        s_GlassTileH = MAX(s_GlassTileH, MIN(240, a[2] + a[3] + 1));
    }
    for (n = 0; n < LEN(c_GlassWins); n++) {
        a = c_GlassWins[n];
        if (a[1] < 1 || a[3] < 1) {
            continue;
        }
        for (y = 0; y < a[3]; y++) {
            for (x = 0; x < a[1]; x++) {
                if (!GlassWinInside(a, x, y)) {
                    continue;
                }
                d = GlassWinEdge(a, x, y);
                ty = a[2] + y;
                if (ty < 0 || ty >= s_GlassTileH) {
                    continue;
                }
                o = ((a[0] + x) % P + P) % P;
                s_GlassWid[ty][o] = n + 1;
                if (d <= ft ||
                    GlassWinBar(x, GLARE_WIN_MULLIONS, a[1] - 2 * ft) ||
                    GlassWinBar(y, GLARE_WIN_TRANSOMS, a[3] - 2 * ft)) {
                    continue; // frame, bars: dark
                }
                s_GlassLv[ty][o] = GLARE_WIN_MID && d == ft + 1 ? 1 : 2;
            }
        }
    }
    for (n = 0; n < 64; n++) {
        s_GlassSway[n] = GlassRound(127 * sin(2 * GLASS_PI * n / 64));
    }
}

// the curtain of window n at window pixel lx, ly at t s: 0 dark, 1 mid fold,
// -1 no curtain there
static s32 GlassCurtain(s32 n, s32 lx, s32 ly, double t) {
    const s32 ft = GLARE_WIN_FRAME_PX;
    const s16* a = c_GlassWins[n];
    s32 ww = a[1], wh = a[3], s, yy, hh, k, e, from, left;
    double sw;
    if (!a[5]) {
        return -1;
    }
    s = (a[4] ? ww / 2 : 0) + ft; // it hangs from the spring line
    if (ly < s || lx < ft || lx >= ww - ft || ly >= wh - ft) {
        return -1;
    }
    yy = ly - s;
    hh = MAX(1, wh - ft - s);
    k = (s32)floor(64 * GLARE_CURT_SPEED * t - yy + n * 16) & 63;
    // 0 at the top, most at the hem
    sw = GLARE_CURT_WIND / 100 * 3 * ((double)yy / hh) * s_GlassSway[k] / 127;
    e = MAX(1, GlassRound(GLARE_CURT_WIDTH / 100 * (ww - 2 * ft) + sw));
    for (k = 0; k < 2; k++) {
        left = GLARE_CURT_SIDE == 2 ? !k : GLARE_CURT_SIDE == 0;
        from = left ? lx - ft : ww - 1 - ft - lx;
        if (from < e) {
            return (s32)floor((double)from / e * GLARE_CURT_FOLDS * 2) % 2 ? 0
                                                                          : 1;
        }
        if (GLARE_CURT_SIDE != 2) {
            break;
        }
    }
    return -1;
}

// the tone at tile u, v: 0 dark, 1 mid, 2 light; the wall above and below
// the tile is dark
static s32 GlassWinTone(s32 u, s32 v, double t) {
    const s32 P = GLARE_WIN_PERIOD;
    s32 n, c;
    if (v < 0 || v >= s_GlassTileH) {
        return 0;
    }
    n = s_GlassWid[v][u] - 1;
    if (n >= 0) {
        c = GlassCurtain(n, ((u - c_GlassWins[n][0]) % P + P) % P,
                         v - c_GlassWins[n][2], t);
        if (c >= 0) {
            return c;
        }
    }
    return s_GlassLv[v][u];
}

// ---- Layer 2: the dirt of one pane -----------------------------------------
// mulberry32, as the mockup
static double GlassRand(u32* a) {
    u32 t;
    *a += 0x6D2B79F5;
    t = *a;
    t = (t ^ (t >> 15)) * (t | 1);
    t ^= t + (t ^ (t >> 7)) * (t | 61);
    return (double)(t ^ (t >> 14)) / 4294967296.0;
}

static void GlassDirtPut(const GlassMaskRef* m, s8* out, s32 x, s32 y, s32 v) {
    if (GlassGlass(m, x, y) && (v < 0 || v > out[y * m->w + x])) {
        out[y * m->w + x] = v;
    }
}

// a random glass pixel (0, 0 after 50 misses)
static void GlassDirtPick(const GlassMaskRef* m, u32* rng, s32* px, s32* py) {
    s32 k, x, y;
    for (k = 0; k < 50; k++) {
        x = (s32)floor(GlassRand(rng) * m->w);
        y = (s32)floor(GlassRand(rng) * m->h);
        if (GlassGlass(m, x, y)) {
            *px = x;
            *py = y;
            return;
        }
    }
    *px = *py = 0;
}

// The dirt map of pane id (clock * 2 + door) in mask coordinates: 1 grime,
// 2 dark grime, -1 cobweb (lighter). The mockup's dirtMap, draw for draw.
static void GlassDirt(const GlassMaskRef* m, s32 id, s8* out) {
    const double A = GLARE_DIRT_AMOUNT;
    const s32 w = m->w, h = m->h;
    u32 rng = GLARE_DIRT_SEED * 7919 + id * 104729 + 1;
    s32 x, y, i, j, k, s, e, n, len, area, right, sx, cx, cy, dx, dy, L;
    double r, ry, fx, fy, a;

#define R() GlassRand(&rng)
#define G(x, y) GlassGlass(m, x, y)
#define PUT(x, y, v) GlassDirtPut(m, out, x, y, v)
    memset(out, 0, w * h);
    area = 0;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            area += G(x, y);
        }
    }
    // edges: grime along the outline, corners darker
    for (y = 0; y < h && GLARE_DIRT_EDGE_PX > 0; y++) {
        for (x = 0; x < w; x++) {
            if (!G(x, y)) {
                continue;
            }
            e = 9;
            for (k = 1; k <= GLARE_DIRT_EDGE_PX && e == 9; k++) {
                if (!G(x - k, y) || !G(x + k, y) || !G(x, y - k) ||
                    !G(x, y + k)) {
                    e = k;
                }
            }
            if (e == 9) {
                continue;
            }
            n = 0; // a real corner has 5 of 8 neighbours outside
            for (j = -1; j <= 1; j++) {
                for (i = -1; i <= 1; i++) {
                    n += !G(x + i, y + j);
                }
            }
            PUT(x, y, n >= 5 ? 2 : 1);
        }
    }
    // streaks: runs down from the top edge of the glass
    n = GlassRound(GLARE_DIRT_STREAKS * A);
    for (s = 0; s < n; s++) {
        x = (s32)floor(R() * w);
        y = 0;
        while (y < h && !G(x, y)) {
            y++;
        }
        len = (s32)floor(h * (0.3 + 0.5 * R()));
        for (k = 0; k < len && y < h; k++, y++) {
            if (R() < 0.08) {
                x += R() < 0.5 ? -1 : 1; // a small jog sideways
            }
            PUT(x, y, 1);
        }
        PUT(x, y - 1, 2); // the drop at the end
    }
    // smudges: irregular blobs
    n = GlassRound(2 * A);
    for (s = 0; s < n && GLARE_DIRT_SMUDGE > 0; s++) {
        GlassDirtPick(m, &rng, &cx, &cy);
        r = GLARE_DIRT_SMUDGE * (0.6 + 0.6 * R());
        ry = r * (0.5 + 0.5 * R());
        for (y = (s32)floor(cy - ry); y <= cy + ry; y++) {
            for (x = (s32)floor(cx - r); x <= cx + r; x++) {
                fx = (x - cx) / r;
                fy = (y - cy) / ry;
                if (fx * fx + fy * fy < 0.55 + 0.45 * R()) {
                    PUT(x, y, 1);
                }
            }
        }
    }
    // specks: dust
    n = GlassRound(area * GLARE_DIRT_SPECKS / 100 * A);
    for (s = 0; s < n; s++) {
        GlassDirtPick(m, &rng, &x, &y);
        PUT(x, y, R() < 0.25 ? 2 : 1);
    }
    // a rare hairline crack: a short random walk from the outline
    if (R() < 0.3 * A) {
        GlassDirtPick(m, &rng, &x, &y);
        for (k = 0; k < 40 && G(x, y); k++) {
            x += R() < 0.5 ? -1 : 1;
        }
        dx = R() < 0.5 ? -1 : 1;
        dy = R() < 0.5 ? -1 : 1;
        for (k = 0; k < 6 + R() * 6; k++) {
            x -= dx * (R() < 0.7 ? 1 : 0);
            y += dy * (R() < 0.6 ? 1 : 0);
            PUT(x, y, 2);
        }
    }
    // a cobweb in a top corner: threads from the corner and two arcs
    if (GLARE_DIRT_COBWEB && R() < 0.25) {
        right = R() < 0.5;
        cx = cy = 0; // the top row of glass, its left or right end
        for (; cy < h - 1; cy++) {
            for (x = 0; x < w && !G(x, cy); x++) {
            }
            if (x < w) {
                break;
            }
        }
        for (x = 0; x < w; x++) {
            if (G(x, cy) && (right || !cx)) {
                cx = x;
                if (!right) {
                    break;
                }
            }
        }
        sx = right ? -1 : 1;
        L = 5 + (s32)floor(R() * 3);
        for (i = 0; i < 3; i++) {
            a = i * 0.5 * GLASS_PI / 2;
            for (k = 0; k < L; k++) {
                PUT(cx + GlassRound(sx * k * cos(a)),
                    cy + GlassRound(k * sin(a)), -1);
            }
        }
        for (i = 3; i <= 5; i += 2) {
            for (k = 0; k <= 8; k++) {
                a = k / 8.0 * GLASS_PI / 2;
                PUT(cx + GlassRound(sx * i * cos(a)),
                    cy + GlassRound(i * sin(a)), -1);
            }
        }
    }
#undef R
#undef G
#undef PUT
}

// ---- Layer 3: the bands (glare2) -------------------------------------------
typedef struct {
    float x, y;
} GlareV;

static const struct {
    float centre, half, peak;
} c_GlareBands[] = {GLARE_BANDS};

#define GLARE_T(v) ((v).x + (v).y * GLARE_SLANT)

// Point on edge a-b where GLARE_T == c. The pane edges are axis aligned and
// the band edges are parallel, so the cut is always on an x or y edge: work
// it out from that edge alone, so two pieces that share a cut get the very
// same point.
static GlareV GlareCut(GlareV a, GlareV b, float c) {
    GlareV p;
    if (a.y == b.y) {
        p.y = a.y;
        p.x = c - a.y * GLARE_SLANT;
    } else if (a.x == b.x && GLARE_SLANT != 0.0f) {
        p.x = a.x;
        p.y = (c - a.x) / GLARE_SLANT;
    } else {
        float k = (c - GLARE_T(a)) / (GLARE_T(b) - GLARE_T(a));
        p.x = a.x + (b.x - a.x) * k;
        p.y = a.y + (b.y - a.y) * k;
    }
    return p;
}

// Keeps the part of polygon in[n] with side * (T - c) >= 0.
static int GlareClip(const GlareV* in, int n, GlareV* out, float c, float side) {
    int i, m = 0;
    for (i = 0; i < n; i++) {
        GlareV a = in[i];
        GlareV b = in[(i + 1) % n];
        float da = side * (GLARE_T(a) - c);
        float db = side * (GLARE_T(b) - c);
        if (da >= 0.0f) {
            out[m++] = a;
        }
        if ((da < 0.0f) != (db < 0.0f)) {
            out[m++] = GlareCut(a, b, c);
        }
    }
    return m;
}

static void GlareVertex(POLY_GT4* p, s32 j, s32 x, s32 y, s32 u, s32 v, u8 r,
                        u8 g, u8 b) {
    switch (j) {
    case 0:
        p->x0 = x, p->y0 = y, p->u0 = u, p->v0 = v;
        p->r0 = r, p->g0 = g, p->b0 = b;
        break;
    case 1:
        p->x1 = x, p->y1 = y, p->u1 = u, p->v1 = v;
        p->r1 = r, p->g1 = g, p->b1 = b;
        break;
    case 2:
        p->x2 = x, p->y2 = y, p->u2 = u, p->v2 = v;
        p->r2 = r, p->g2 = g, p->b2 = b;
        break;
    default:
        p->x3 = x, p->y3 = y, p->u3 = u, p->v3 = v;
        p->r3 = r, p->g3 = g, p->b3 = b;
        break;
    }
}

// Draws the bands on the pane quad src (screen coordinates, not flipped):
// copies of it cut along the bands, additive, the vertex colours from the
// band profile. ph moves the pattern (parallax). texel: the mean brightness
// the peaks are for. Call it before src is added to ot: the slot draws the
// last added first, so the bands come after the glass.
static void GlassGlareDraw(
    const POLY_GT4* src, s32 texel, float ph, OT_TYPE* ot, POLY_GT4** out) {
    GlareV rect[4], tmp[8], pc[8];
    float x0 = src->x0, x1 = src->x1, y0 = src->y0, y1 = src->y2;
    float tMin, tMax, gain, light, lo, mid, hi, t, k;
    s32 n, b, h, i, j, m, c, v, u, vv, idx[4];
    POLY_GT4* p;
    s16 vx[8], vy[8];
    u8 vr[8], vg[8], vb[8];

    rect[0].x = x0, rect[0].y = y0;
    rect[1].x = x1, rect[1].y = y0;
    rect[2].x = x1, rect[2].y = y1;
    rect[3].x = x0, rect[3].y = y1;
    tMin = tMax = GLARE_T(rect[0]);
    for (i = 1; i < 4; i++) {
        t = GLARE_T(rect[i]);
        tMin = t < tMin ? t : tMin;
        tMax = t > tMax ? t : tMax;
    }
    // light added = texel * colour / 128: colour = light * 128 / texel
    gain = 128.0f / (float)texel / 255.0f;

    for (n = (s32)floorf((tMin + ph) / GLARE_PERIOD) - 1;
         n * GLARE_PERIOD - ph <= tMax; n++) {
        for (b = 0; b < LEN(c_GlareBands); b++) {
            mid = n * GLARE_PERIOD + c_GlareBands[b].centre - ph;
            for (h = 0; h < 2; h++) {
                // h 0: rising half [lo, mid], h 1: falling half [mid, hi]
                lo = h ? mid : mid - c_GlareBands[b].half;
                hi = h ? mid + c_GlareBands[b].half : mid;
                if (hi <= tMin || lo >= tMax) {
                    continue;
                }
                m = GlareClip(rect, 4, tmp, lo, 1.0f);
                m = GlareClip(tmp, m, pc, hi, -1.0f);
                if (m < 3) {
                    continue;
                }
                for (i = 0; i < m; i++) {
                    t = GLARE_T(pc[i]);
                    k = (t - lo) / (hi - lo);
                    k = k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k;
                    if (h) {
                        k = 1.0f - k;
                    }
                    light = k * c_GlareBands[b].peak * gain;
                    c = (s32)(GLARE_R * light + 0.5f);
                    vr[i] = c > 255 ? 255 : c;
                    c = (s32)(GLARE_G * light + 0.5f);
                    vg[i] = c > 255 ? 255 : c;
                    c = (s32)(GLARE_B * light + 0.5f);
                    vb[i] = c > 255 ? 255 : c;
                    vx[i] = (s16)floorf(pc[i].x + 0.5f);
                    vy[i] = (s16)floorf(pc[i].y + 0.5f);
                }
                // convex polygon -> quads (p0, pi, pi+1, pi+2), the last one
                // may be a triangle; GT4 order is v0 v1 v3 v2
                for (i = 1; i + 1 < m; i += 2) {
                    if (g_GpuUsage.gt4 + 1 >= MAX_POLY_GT4_COUNT) {
                        return;
                    }
                    idx[0] = 0;
                    idx[1] = i;
                    idx[2] = i + 2 < m ? i + 2 : i + 1;
                    idx[3] = i + 1;
                    p = *out;
                    *p = *src;
                    for (j = 0; j < 4; j++) {
                        v = idx[j];
                        // the same texel mapping as the whole quad
                        u = src->u0 + (src->u1 - src->u0) * (vx[v] - src->x0) /
                                          (src->x1 - src->x0);
                        vv = src->v0 + (src->v2 - src->v0) *
                                           (vy[v] - src->y0) /
                                           (src->y2 - src->y0);
                        GlareVertex(
                            p, j, vx[v], vy[v], u, vv, vr[v], vg[v], vb[v]);
                    }
                    // additive (abr 1), colours modulate the texture
                    p->tpage = (p->tpage & ~0x60) | 0x20;
                    setSemiTrans(p, true);
                    setShadeTex(p, false);
                    addPrim(ot, p);
                    *out = p + 1;
                    g_GpuUsage.gt4++;
                }
            }
        }
    }
}

// ---- The panes ---------------------------------------------------------------
// VRAM: the 4bpp column of texels u 240..255 (x 60..63 of the page) of tile
// pages 9 + c, rows 0..239. Columns 0-2: the doors (14 x 39 each, 6 a
// column); 3-5: the faces, two halves of 9 x 20 each (6 a column).
#define GLASS_COLS 6
#define GLASS_COL_X(c) (0x240 + (c) * 64 + 60)
#define GLASS_COL_U 240
// face CLUT at y 96, door CLUT at y 97: CLUT 81, entry 15 the breathing light
#define GLASS_CLUT_X 976
#define GLASS_CLUT_Y 96
// The clocks of NO0 rooms (layouts 3 and 4) by world x; the mockup's clock
// index (pane id = clock * 2 + door) picks the slot and seeds the dirt.
#define GLASS_CLOCKS 13
static const s16 c_GlassClockX[GLASS_CLOCKS] = {
    80, 128, 176, 224, 272, 320, 384, 448, 496, 544, 592, 640, 688};

static u16 s_GlassCol[GLASS_COLS][240 * 4], s_GlassSent[GLASS_COLS][240 * 4];
static u16 s_GlassClut[2][16], s_GlassClutSent[2][16];
static s8 s_GlassDirt[GLASS_CLOCKS * 2][48 * 16];
static s32 s_GlassDirtKey[GLASS_CLOCKS * 2]; // pose + 64 * mirror; 0 = none
static u8 s_GlassUsed;     // bit c: column c holds a pane of this frame
static u8 s_GlassIdle = 1; // the last frame drew no pane
static u8 s_GlassInit;

// the light tone L at t s, breathing up to GLARE_BREATH_STEPS entries lighter
static u16 GlassBreath(s32 L, double t) {
    double b = GLARE_BREATH_STEPS *
               (0.5 - 0.5 * cos(2 * GLASS_PI * GLARE_BREATH_HZ * t));
    double k;
    s32 n = (s32)floor(b), i0, i1, ch, a, c, out = 0x8000;
    k = b - n;
    i0 = GlassIdx(L - n);
    i1 = GlassIdx(L - n - 1);
    for (ch = 0; ch < 3; ch++) {
        a = (c_GlassClut81[i0] >> (ch * 5) & 31) * 255 / 31;
        c = (c_GlassClut81[i1] >> (ch * 5) & 31) * 255 / 31;
        out |= GlassRound((a + (c - a) * k) * 31 / 255) << (ch * 5);
    }
    return out;
}

// Draws the glass pane of a marked entity at screen x, y in its frame pose.
// 0: not drawn here, RenderEntities draws the sprite parts.
static s32 GlassPaneDraw(
    Entity* e, s32 x, s32 y, s32 pose, OT_TYPE* ot, POLY_GT4** out) {
    const s32 P = GLARE_WIN_PERIOD;
    const s8* crop;
    GlassMaskRef m;
    POLY_GT4 quad[2];
    POLY_GT4* p;
    s32 door, ci, id, i, j, n, pieces, pw, ph, col, v0, x0, y0, camX, camY,
        shift, row, L, lv, dd, tx, mx, my, nx, ny, rc[4];
    double t;
    s8* dirt;
    u16* hw;

    if (!g_GlassFx || g_StageId != STAGE_NO0 || pose < 34 || pose > 40) {
        return 0;
    }
    camX = g_Tilemap.scrollX.i.hi - g_cameraOffsetX; // world x - screen x
    camY = g_Tilemap.scrollY.i.hi - g_cameraOffsetY;
    if (GlassNudgeOf(e, x + camX, pose, &nx, &ny)) {
        return 0; // the Server shows the original sprite
    }
    door = pose >= 37;
    crop = GlassCrop(door);
    m.f = pose - 34;
    m.w = door ? 16 : 24;
    m.h = door ? 48 : 24;
    m.mirror = e->facingLeft != 0;
    GlassPaneRect(x, y, pose, m.mirror, nx, ny, rc);
    x0 = rc[0];
    y0 = rc[1];
    if (x0 + crop[2] <= -WIDE_X || x0 >= DISP_STAGE_W + WIDE_X ||
        y0 + crop[3] <= -WIDE_Y || y0 >= DISP_STAGE_H + WIDE_Y) {
        return 1; // off screen: nothing to build or draw
    }
    for (ci = 0; ci < GLASS_CLOCKS && c_GlassClockX[ci] != x + camX; ci++) {
    }
    if (ci == GLASS_CLOCKS || g_GpuUsage.gt4 + 2 >= MAX_POLY_GT4_COUNT) {
        return 0;
    }
    if (!s_GlassInit) {
        s_GlassInit = 1;
        GlassTileInit();
    }
    id = ci * 2 + door;
    if (s_GlassDirtKey[id] != pose + 64 * m.mirror) {
        s_GlassDirtKey[id] = pose + 64 * m.mirror;
        GlassDirt(&m, id, s_GlassDirt[id]);
    }
    dirt = s_GlassDirt[id];
    t = g_GameTimer / 60.0;
    L = door ? GLARE_PANE_INDEX_DOOR : GLARE_PANE_INDEX_FACE;
    row = door ? GLARE_WIN_ROW_DOOR : GLARE_WIN_ROW_FACE;
    shift = GlassRound(GLARE_PARALLAX_WINDOWS * camX);
    pieces = door ? 1 : 2;
    pw = crop[2] / pieces;
    col = door ? ci / 6 : 3 + ci / 6;
    v0 = ci % 6 * (pieces * crop[3]);
    s_GlassUsed |= 1 << col;

    // the texels: tone of the wall in the glass, darker where dirty
    for (n = 0; n < pieces; n++) {
        for (j = 0; j < crop[3]; j++) {
            my = crop[1] + j;
            hw = &s_GlassCol[col][(v0 + n * crop[3] + j) * 4];
            hw[0] = hw[1] = hw[2] = hw[3] = 0;
            for (i = 0; i < pw; i++) {
                mx = crop[0] + n * pw + i;
                if (!GlassGlass(&m, mx, my)) {
                    continue;
                }
                // where the pane would be without its nudge: the picture
                // moves with the pane
                lv = GlassWinTone(((x0 - nx + n * pw + i + shift) % P + P) % P,
                                  y0 - ny + j + row, t);
                dd = dirt[my * m.w + mx] * GLARE_DIRT_STEPS;
                if (lv == 2 && !dd) {
                    tx = 15; // the breathing light tone
                } else {
                    tx = lv == 2   ? L
                         : lv == 1 ? L + GlassRound(GLARE_WIN_DARK_STEPS / 2.0)
                                   : L + GLARE_WIN_DARK_STEPS;
                    tx = GlassIdx(GlassIdx(tx) + dd);
                }
                hw[i / 4] |= tx << (i % 4 * 4);
            }
        }
    }

    // one quad a piece, blended as the sprite (50/50)
    for (n = 0; n < pieces; n++) {
        p = &quad[n];
        setPolyGT4(p);
        p->tpage = getTPage(0, 0, GLASS_COL_X(col), 0);
        if (e->blendMode) {
            setSemiTrans(p, true);
            p->tpage += e->blendMode & BLEND_QUARTER;
        } else {
            setSemiTrans(p, false);
        }
        setShadeTex(p, true);
        p->clut = getClut(GLASS_CLUT_X, GLASS_CLUT_Y + door);
        p->x0 = p->x2 = x0 + n * pw;
        p->x1 = p->x3 = x0 + n * pw + pw;
        p->y0 = p->y1 = y0;
        p->y2 = p->y3 = y0 + crop[3];
        p->u0 = p->u2 = GLASS_COL_U;
        p->u1 = p->u3 = GLASS_COL_U + pw;
        p->v0 = p->v1 = v0 + n * crop[3];
        p->v2 = p->v3 = v0 + n * crop[3] + crop[3];
        p->r0 = p->g0 = p->b0 = p->r1 = p->g1 = p->b1 = 0x80;
        p->r2 = p->g2 = p->b2 = p->r3 = p->g3 = p->b3 = 0x80;
    }
    // the bands go into the slot first, so they draw after the glass
    // (the nudge moves them with the pane)
    ph = GlassRound(GLARE_PARALLAX_BANDS * camX) +
         GlassRound(GLARE_PARALLAX_BANDS * camY) * (s32)GLARE_SLANT -
         (nx + ny * (s32)GLARE_SLANT);
    for (n = 0; n < pieces; n++) {
        GlassGlareDraw(&quad[n], door ? GLARE_TEXEL_DOOR : GLARE_TEXEL_FACE,
                       (float)ph, ot, out);
    }
    for (n = 0; n < pieces && g_GpuUsage.gt4 < MAX_POLY_GT4_COUNT; n++) {
        **out = quad[n];
        addPrim(ot, *out);
        (*out)++;
        g_GpuUsage.gt4++;
    }
    return 1;
}

// After the entities: sends the changed columns and the CLUTs to VRAM.
static void GlassPaneFlush(void) {
    RECT r;
    s32 c, fresh;
    double t;

    if (!s_GlassUsed) {
        s_GlassIdle = 1;
        return;
    }
    // the first frame with panes: a stage load may have put F_NO0 back
    fresh = s_GlassIdle;
    s_GlassIdle = 0;
    for (c = 0; c < GLASS_COLS; c++) {
        if (!(s_GlassUsed >> c & 1) ||
            (!fresh && !memcmp(s_GlassCol[c], s_GlassSent[c],
                               sizeof(s_GlassCol[c])))) {
            continue;
        }
        memcpy(s_GlassSent[c], s_GlassCol[c], sizeof(s_GlassCol[c]));
        r.x = GLASS_COL_X(c);
        r.y = 0;
        r.w = 4;
        r.h = 240;
        LoadImage(&r, (u_long*)s_GlassCol[c]);
    }
    t = g_GameTimer / 60.0;
    for (c = 0; c < 2; c++) {
        memcpy(s_GlassClut[c], c_GlassClut81, sizeof(c_GlassClut81));
        s_GlassClut[c][15] =
            GlassBreath(c ? GLARE_PANE_INDEX_DOOR : GLARE_PANE_INDEX_FACE, t);
    }
    if (fresh || memcmp(s_GlassClut, s_GlassClutSent, sizeof(s_GlassClut))) {
        memcpy(s_GlassClutSent, s_GlassClut, sizeof(s_GlassClut));
        r.x = GLASS_CLUT_X;
        r.y = GLASS_CLUT_Y;
        r.w = 16;
        r.h = 2;
        LoadImage(&r, (u_long*)s_GlassClut);
    }
    s_GlassUsed = 0;
}
#endif // GLASS_GLARE_DRAW
#endif // GLASS_GLARE_H
