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
// MP bar: palette 10 (a red-to-white ramp) moved by 0..11 colours
#define HUD_SAT_MP_SHIFTS 12

// VRAM no one used in hidden runs of Saturn Maria (play, pause, walk):
// the art (256x128 4bpp). Its 23 CLUTs (11 palettes, 12 MP ramps) sit in
// the free part of the same block, two a row, under images 3 and 4 (x 192
// of row 256 is in the second frame buffer). A prim names a CLUT by its
// g_ClutIds slot: port slots above the stock 0x300, below NAME_CLUT 0x3FE.
// Hud_PatchVram sends it again after each F_GAME load.
#define HUD_SAT_VRAM_X 448
#define HUD_SAT_VRAM_Y 256
#define HUD_SAT_CLUT_X HUD_SAT_VRAM_X
#define HUD_SAT_CLUT_Y (HUD_SAT_VRAM_Y + 48)
#define HUD_SAT_CLUT_SLOT 0x3E0

typedef struct {
    u8 u, v, w, h;
} HudSatImage;

static HudSatImage s_Img[HUD_SAT_IMAGES];
static u16 s_Tpage;
static s32 s_State; // 0 = not loaded, 1 = ready, -1 = failed
static s32 s_Hp;    // the shown HP: moves 5 per frame

static u16 HudSat_Be16(const u8* p) { return (u16)(p[0] << 8 | p[1]); }

static u16 HudSat_Colour(const u8* p) { // same 5-5-5 layout; 0 = clear
    u16 c = HudSat_Be16(p) & 0x7FFF;
    return c ? c | 0x8000 : 0;
}

// Reads resource 5 and sends it to VRAM.
static s32 HudSat_Upload(void) {
    static u8 tbl[(HUD_SAT_IMAGES + 1) * 4];
    static u8 pal[2 + HUD_SAT_BANKS * 32];
    static u8 chr[HUD_SAT_CHR_SIZE];
    static u16 dst[96 * 24]; // the biggest image: 48x96 at 4 px a word
    u16 clut[(HUD_SAT_BANKS + HUD_SAT_MP_SHIFTS) * 16];
    RECT r;
    s32 i, k, x, y, w, h, off, u = 0, v = 0, rowH = 0;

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
        w = tbl[i * 4] * 2;
        h = tbl[i * 4 + 1] * 2;
        off = HudSat_Be16(tbl + i * 4 + 2) * 8;
        if (w * h / 4 > LEN(dst) || off + w * h / 2 > HUD_SAT_CHR_SIZE) {
            return 0;
        }
        if (u + w > 256) { // next row of the 256-pixel tpage
            u = 0;
            v += rowH;
            rowH = 0;
        }
        // Saturn: the left pixel in the high nibble; PSX: in the low one
        for (k = 0; k < w * h / 4; k++) {
            dst[k] = 0;
        }
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                k = chr[off + (y * w + x) / 2] >> (x & 1 ? 0 : 4) & 15;
                dst[(y * w + x) / 4] |= k << (x % 4 * 4);
            }
        }
        r.x = HUD_SAT_VRAM_X + u / 4;
        r.y = HUD_SAT_VRAM_Y + v;
        r.w = w / 4;
        r.h = h;
        LoadImage(&r, (u_long*)dst);
        s_Img[i].u = u;
        s_Img[i].v = v;
        s_Img[i].w = w;
        s_Img[i].h = h;
        u += w;
        rowH = h > rowH ? h : rowH;
    }
    for (i = 0; i < HUD_SAT_BANKS * 16; i++) { // Saturn: colour 0 is clear
        clut[i] = i % 16 ? HudSat_Colour(pal + 2 + i * 2) : 0;
    }
    for (i = 0; i < HUD_SAT_MP_SHIFTS * 16; i++) {
        k = i / 16 + i % 16; // shift + colour; image 17 uses colours 1..3
        k = k > 15 ? 15 : k;
        clut[HUD_SAT_BANKS * 16 + i] =
            i % 16 ? HudSat_Colour(pal + 2 + (10 * 16 + k) * 2) : 0;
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

    SetTexturedPrimRect(p, x, y, m->w, m->h, m->u, m->v);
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
    HudSat_Sprite(q[0], 5, 1, 2, 24);
    q[0]->priority = 0x1EF;

    // HP: 90 pixels at full, the shown value moves 5 per frame
    t = g_Status.hp;
    s_Hp = s_Hp < t ? (s_Hp + 5 > t ? t : s_Hp + 5)
                    : (s_Hp - 5 < t ? t : s_Hp - 5);
    h = g_Status.hpMax > 0 ? s_Hp * 90 / g_Status.hpMax : 0;
    HudSat_Bar(q[2], 0, 4, 116, 8, h);

    // MP: 57 pixels. Saturn moves palette 10 by 4 colours a step (1..14
    // pulse at full MP, 15 else) and so reads past the 11 palettes of this
    // resource. ponytail: a ramp shift that looks like the Saturn shot
    // (pink; full MP pulses red to white); exact once the Saturn VRAM
    // palette table is known.
    h = g_Status.mpMax > 0 ? g_Status.mp * 57 / g_Status.mpMax : 0;
    t = g_Timer & 16 ? g_Timer & 15 : ~g_Timer & 15; // 0..15..0
    pal = g_Status.mp == g_Status.mpMax ? t * (HUD_SAT_MP_SHIFTS - 1) / 15
                                        : 10;
    HudSat_Bar(q[11], HUD_SAT_BANKS + pal, 25, 116, 4, h);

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
