// SPDX-License-Identifier: AGPL-3.0-or-later
// The Saturn HUD of Saturn Maria: a vine frame, the HP and MP bars, the
// heart count and the MARIA plaque. Saturn GAME.PRG draws it with 8
// sprites: init func_0607672C, update UpdateCompactStatusHud
// (src/saturn/game_2a.c). The positions are g_AlternateStatusHud*
// (src/saturn/game/miscend.c).
//
// The art is Maria sprite resource 5 (StatusDispInit: DAT_06086388 =
// g_MariaSpriteBanks[11] = &g_MariaSpriteResources[5]). The user's Saturn
// files hold it: MARIA.PRG has the image table and 11 palettes, MAR_W.CHR
// has the 4bpp pixels. Nothing of it is in the source tree.
#include <stdio.h>
#include <game.h>
#include "pc.h"
#include "saturn_maria_fidelity.h"

#define HUD_SAT_PRG SOTN_DATA_DIR "/SATURN/MARIA.PRG"
#define HUD_SAT_CHR SOTN_DATA_DIR "/SATURN/MAR_W.CHR"
#define HUD_SAT_IMAGES_AT 0x21394 // 0x060C6394, 18 images + end mark
#define HUD_SAT_PALETTES_AT 0x21230 // 0x060C6230: u16 0x400B, 11 x 16
// MAR_W.CHR keeps the resources in load order, not in resource order
// (see the dove in pl_maria_saturn.c); resource 5 starts here. The
// weapon.rs order gives 0x41A0, which is other art.
#define HUD_SAT_CHR_AT 0xBB20
#define HUD_SAT_CHR_SIZE 0x1840
#define HUD_SAT_IMAGES 18
#define HUD_SAT_BANKS 11
#define HUD_SAT_MP_BANK 10
#define HUD_SAT_FRAME_BANK 1

// Page 0x1C: stage banks stop above row 384 at x >= 800. Both F_GAME
// files leave this half-page blank and Hud_PatchVram restores the HUD after
// their upload. The CLUTs sit below the pickup text strip (y 480..490) and
// above the Cross crash lines (y 504, 508).
#define HUD_SAT_VRAM_X 800
#define HUD_SAT_VRAM_Y 384
#define HUD_SAT_U0 (HUD_SAT_VRAM_X % 64 * 4)
#define HUD_SAT_V0 (HUD_SAT_VRAM_Y % 256)
#define HUD_SAT_ART_W 124
#define HUD_SAT_ART_H 96
#define HUD_SAT_CLUT_X 768
#define HUD_SAT_CLUT_Y 491
#define HUD_SAT_CLUT_SLOT 0x3E0

typedef struct {
    u8 u, v, w, h, top;
} HudSatImage;

static HudSatImage s_Img[HUD_SAT_IMAGES];
// Pack the plaques beside the vine. Trim only transparent padding to keep
// the right edge below u 256 and fit the digits in the last two rows.
static const struct {
    u8 u, v, top, bottom, right;
} s_Place[HUD_SAT_IMAGES] = {
    {44, 0, 4, 4, 0}, {44, 16}, {44, 32}, {44, 40}, {44, 56},
    {0, 0, 0, 0, 4},
    {44, 80}, {52, 80}, {60, 80}, {68, 80}, {76, 80}, {84, 80},
    {92, 80}, {100, 80}, {108, 80}, {116, 80}, {44, 88}, {52, 88},
};
// МАРІЯ at 1x, in the original 38x8 lettering area of image 0.
// Index 9 is the flat background, 15 is the ink in every charge palette.
#define HUD_SAT_NAME_X 19
#define HUD_SAT_NAME_Y 8
static const char s_NameUk[][39] = {
    "#.....#......#......#####....#...#####",
    "##...##.....#.#.....#....#...#..#....#",
    "##...##.....#.#.....#....#...#..#....#",
    "#.#.#.#....#...#....#....#...#..#....#",
    "#.#.#.#....#...#....#####....#...#####",
    "#..#..#....#####....#........#....#..#",
    "#..#..#...#.....#...#........#...#...#",
    "#.....#...#.....#...#........#..#....#",
};

static u16 s_Tpage;
static s32 s_State; // 0 = not loaded, 1 = ready, -1 = failed
static s32 s_Hp;    // the shown HP: moves 5 per frame
static u16 s_MpColours[16];

static u16 HudSat_Be16(const u8* p) { return (u16)(p[0] << 8 | p[1]); }

static u16 HudSat_Colour(const u8* p) { // same 5-5-5 layout; 0 = clear
    u16 c = HudSat_Be16(p) & 0x7FFF;
    return c ? c | 0x8000 : 0;
}

const u8* Lang_PausePlate(void); // lang.c

// Reads resource 5 and sends it to VRAM.
static s32 HudSat_Upload(void) {
    static u8 tbl[(HUD_SAT_IMAGES + 1) * 4];
    static u8 pal[2 + HUD_SAT_BANKS * 32];
    static u8 chr[HUD_SAT_CHR_SIZE];
    static u16 dst[96 * 24]; // the biggest image: 48x96 at 4 px a word
    u16 clut[HUD_SAT_BANKS * 16];
    RECT r;
    s32 i, k, x, y, w, h, off, u, v, srcW, srcH, top;

    if (FileReadToBuf(HUD_SAT_PRG, tbl, HUD_SAT_IMAGES_AT, sizeof(tbl)) !=
            sizeof(tbl) ||
        FileReadToBuf(HUD_SAT_PRG, pal, HUD_SAT_PALETTES_AT, sizeof(pal)) !=
            sizeof(pal) ||
        FileReadToBuf(HUD_SAT_CHR, chr, HUD_SAT_CHR_AT, sizeof(chr)) !=
            sizeof(chr) ||
        // the end mark holds the size: a check that this is the right data
        HudSat_Be16(tbl + HUD_SAT_IMAGES * 4 + 2) * 8 != HUD_SAT_CHR_SIZE ||
        (HudSat_Be16(pal) & 0x3FFF) != HUD_SAT_BANKS) {
        return 0;
    }
    for (i = 0; i < HUD_SAT_IMAGES; i++) {
        srcW = tbl[i * 4] * 2;
        srcH = tbl[i * 4 + 1] * 2;
        top = s_Place[i].top;
        w = srcW - s_Place[i].right;
        h = srcH - top - s_Place[i].bottom;
        off = HudSat_Be16(tbl + i * 4 + 2) * 8;
        u = s_Place[i].u;
        v = s_Place[i].v;
        if (w <= 0 || h <= 0 || srcW % 4 || w % 4 ||
            w * h / 4 > LEN(dst) || off + srcW * srcH / 2 > HUD_SAT_CHR_SIZE ||
            u + w > HUD_SAT_ART_W || v + h > HUD_SAT_ART_H) {
            return 0;
        }
        const bool ukName = g_Lang == PCLANG_UK && i == 0 && srcW == 80 && srcH == 24;
        // the pause plaque takes the words of the PS1 uk plate
        const u8* ukPause =
            i == 4 && srcW == 80 && srcH == 24 ? Lang_PausePlate() : NULL;
        // Saturn: the left pixel in the high nibble; PSX: in the low one
        for (k = 0; k < w * h / 4; k++) {
            dst[k] = 0;
        }
        for (y = 0; y < srcH; y++) {
            for (x = 0; x < srcW; x++) {
                k = chr[off + (y * srcW + x) / 2] >> (x & 1 ? 0 : 4) & 15;
                if (ukName && y >= HUD_SAT_NAME_Y &&
                    y < HUD_SAT_NAME_Y + LEN(s_NameUk) && x >= HUD_SAT_NAME_X &&
                    x < HUD_SAT_NAME_X + LEN(s_NameUk[0]) - 1) {
                    k = s_NameUk[y - HUD_SAT_NAME_Y][x - HUD_SAT_NAME_X] == '#'
                            ? 15
                            : 9;
                }
                // plaque rows 6..18, cols 4..75 from plate rows 2..12
                if (ukPause && y >= 6 && y < 19 && x >= 4 && x < 76) {
                    const int px = x - 10, py = y - 5;
                    const bool ink =
                        px >= 3 && px < 61 && py >= 2 && py < 13 &&
                        (ukPause[py * 32 + px / 2] >> (px & 1) * 4 & 15) == 15;
                    k = ink ? 15 : 9;
                }
                if (x < w && y >= top && y < top + h) {
                    dst[((y - top) * w + x) / 4] |= k << (x % 4 * 4);
                } else if (k) {
                    return 0;
                }
            }
        }
        r.x = HUD_SAT_VRAM_X + u / 4;
        r.y = HUD_SAT_VRAM_Y + v;
        r.w = w / 4;
        r.h = h;
        LoadImage(&r, (u_long*)dst);
        s_Img[i].u = HUD_SAT_U0 + u;
        s_Img[i].v = HUD_SAT_V0 + v;
        s_Img[i].w = w;
        s_Img[i].h = h;
        s_Img[i].top = top;
    }
    for (i = 0; i < HUD_SAT_BANKS * 16; i++) { // Saturn: colour 0 is clear
        clut[i] = i % 16 ? HudSat_Colour(pal + 2 + i * 2) : 0;
        if (i / 16 == HUD_SAT_FRAME_BANK) {
            clut[i] = SatMariaDisplayColour(clut[i]);
        }
    }
    for (i = 0; i < LEN(s_MpColours); i++) {
        s_MpColours[i] = clut[HUD_SAT_MP_BANK * 16 + i];
    }
    for (i = 0; i < LEN(clut) / 16; i++) {
        r.x = HUD_SAT_CLUT_X + i % 2 * 16;
        r.y = HUD_SAT_CLUT_Y + i / 2;
        r.w = 16;
        r.h = 1;
        LoadImage(&r, (u_long*)(clut + i * 16));
    }
    s_Tpage = getTPage(0, 0, HUD_SAT_VRAM_X, HUD_SAT_VRAM_Y);
    return 1;
}

// After F_GAME is loaded (Hud_PatchVram): send the art again.
// ponytail: a read that fails here leaves prims 10/11 as last drawn.
void HudSat_Reload(void) {
    if (s_State > 0) {
        s_State = HudSat_Upload() ? 1 : -1;
    }
}

// The number of extra prims the Saturn HUD needs in the Richter chain.
s32 HudSat_Extra(void) {
    if (g_PlayableCharacter != PLAYER_MARIA_SATURN) {
        return 0;
    }
    if (!s_State) {
        s_State = HudSat_Upload() ? 1 : -1;
        fprintf(stderr, "[hudsat] %s\n",
                s_State > 0 ? "Saturn HUD loaded"
                            : "MARIA.PRG/MAR_W.CHR not read: stock HUD");
    }
    s_Hp = g_Status.hp;
    return s_State > 0 ? 2 : 0;
}

void SetTexturedPrimRect(
    Primitive* poly, s32 x, s32 y, s32 width, s32 height, s32 u, s32 v);

static void HudSat_Sprite(Primitive* p, s32 img, s32 pal, s32 x, s32 y) {
    HudSatImage* m = &s_Img[img];

    SetTexturedPrimRect(p, x, y + m->top, m->w, m->h, m->u, m->v);
    p->tpage = s_Tpage;
    g_ClutIds[HUD_SAT_CLUT_SLOT + pal] =
        GetClut(HUD_SAT_CLUT_X + pal % 2 * 16, HUD_SAT_CLUT_Y + pal / 2);
    p->clut = HUD_SAT_CLUT_SLOT + pal;
    p->priority = 0x1F0;
    p->drawMode = DRAW_ABSPOS;
}

// A bar: image 17 (8x8, the same every row) stretched up from (x, y).
static void HudSat_Bar(Primitive* p, s32 pal, s32 x, s32 y, s32 w, s32 h) {
    HudSat_Sprite(p, 17, pal, x, y - h);
    p->x1 = p->x3 = x + w;
    p->y2 = p->y3 = y;
    p->drawMode = h > 0 ? DRAW_ABSPOS : DRAW_HIDE;
}

// GAME.PRG 0x0607689A sets up the MP polygon. 0x06076A04 selects one
// colour, index 15 below full MP or a ping-pong pulse when full.
static void HudSat_MpBar(Primitive* p) {
    s32 h = g_Status.mpMax > 0 ? g_Status.mp * 57 / g_Status.mpMax : 0;
    u16 colour = s_MpColours[SatMariaMpColourIndex(g_Timer, h == 57)];
    p->type = PRIM_G4;
    p->x0 = p->x2 = 25;
    p->x1 = p->x3 = 29;
    p->y0 = p->y1 = 116 - h;
    p->y2 = p->y3 = 116;
    p->r0 = p->r1 = p->r2 = p->r3 = (colour & 31) << 3;
    p->g0 = p->g1 = p->g2 = p->g3 = ((colour >> 5) & 31) << 3;
    p->b0 = p->b1 = p->b2 = p->b3 = ((colour >> 10) & 31) << 3;
    p->priority = 0x1F0;
    p->drawMode = h > 0 ? DRAW_ABSPOS | DRAW_COLORS : DRAW_HIDE;
}

s32 func_060AAA2C(void); // charge level 0..3 (maria_saturn_c.c)

// The plaque in the pause: images 1..4 open "PAUSE PUSH START", then back
// (UpdateCompactStatusHud, g_PlayerHud.unk24: 0x15 holds, 0x33.. closes).
static s32 HudSat_PlaqueImage(s32 t, s32* y) {
    static const u8 open[][3] = {
        {0x06, 1, 0x19}, {0x0C, 2, 0x1D}, {0x11, 3, 0x19}, {0x33, 4, 0x15},
        {0x39, 3, 0x19}, {0x3D, 2, 0x1D}, {0x42, 1, 0x19}, {0x48, 0, 0x15}};
    s32 i;

    if (t) {
        for (i = 0; i < LEN(open); i++) {
            if (t < open[i][0]) {
                *y = open[i][2];
                return open[i][1];
            }
        }
    }
    *y = 0x15;
    return 0;
}

// Draws over the stock Richter chain after DrawRichterHudSubweapon.
// Chain: 0 frame, 1/3/4 boss bar (stock), 2 HP bar, 5/6 hearts, 7/8
// sub-weapon (stock), 9 plaque, 10 hearts hundreds, 11 MP bar.
// Returns 0 when the stock HUD must draw.
s32 HudSat_Draw(Primitive* p, s32 pauseStep) {
    static const u8 iconXY[9][2] = {
        {20, 45}, {18, 36}, {20, 37}, {17, 40}, {20, 37},
        {20, 37}, {25, 46}, {19, 42}, {17, 37},
    };
    Primitive* q[12];
    s32 i, h, t, pal, y;

    if (g_PlayableCharacter != PLAYER_MARIA_SATURN || s_State <= 0) {
        return 0;
    }
    for (i = 0; i < LEN(q); i++, p = p->next) {
        if (!p) {
            return 0; // the chain was made before the art was ready
        }
        q[i] = p;
    }
    HudSat_Sprite(q[0], 5, HUD_SAT_FRAME_BANK, 2, 24);

    // One icon below the hearts (GAME.PRG DAT_06085d3c). On PC reuse the
    // Richter texture and place its top-left at the Saturn HUD position.
    if (g_Status.subWeapon && g_Status.subWeapon <= LEN(iconXY)) {
        Primitive* icon = q[7];
        const u8* xy = iconXY[g_Status.subWeapon - 1];
        SetTexturedPrimRect(icon, xy[0], xy[1], icon->x1 - icon->x0,
                            icon->y2 - icon->y0, icon->u0, icon->v0);
    }
    q[0]->priority = 0x1EF;

    // HP: 90 pixels at full, the shown value moves 5 per frame
    t = g_Status.hp;
    s_Hp = s_Hp < t ? (s_Hp + 5 > t ? t : s_Hp + 5)
                    : (s_Hp - 5 < t ? t : s_Hp - 5);
    h = g_Status.hpMax > 0 ? s_Hp * 90 / g_Status.hpMax : 0;
    HudSat_Bar(q[2], 0, 4, 116, 8, h);

    HudSat_MpBar(q[11]);

    // hearts: images 6..15 are the digits 0..9; leading zeros hidden
    t = g_Status.hearts;
    HudSat_Sprite(q[10], 6 + t / 100 % 10, 0, 16, 29);
    HudSat_Sprite(q[5], 6 + t / 10 % 10, 0, 24, 29);
    HudSat_Sprite(q[6], 6 + t % 10, 0, 32, 29);
    if (t < 100) {
        q[10]->drawMode = DRAW_HIDE;
    }
    if (t < 10) {
        q[5]->drawMode = DRAW_HIDE;
    }

    // plaque: the charge flashes palettes 3/4 (slow, then fast), then 5/6
    switch (func_060AAA2C()) {
    case 3:
        pal = 5 + (g_GameTimer >> 2 & 1);
        break;
    case 2:
        pal = 3 + (g_GameTimer >> 2 & 1);
        break;
    case 1:
        pal = 3 + (g_GameTimer >> 3 & 1);
        break;
    default:
        pal = 0;
        break;
    }
    i = HudSat_PlaqueImage(pauseStep, &y);
    HudSat_Sprite(q[9], i, pal, 45, y);
    q[9]->priority = 0x1EF;
    return 1;
}
