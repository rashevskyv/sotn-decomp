// SPDX-License-Identifier: AGPL-3.0-or-later
// The Saturn HUD of Saturn Maria: a vine frame, a pink HP bar, an MP bar,
// the heart count and the MARIA plaque. Saturn GAME.PRG draws it with 8
// sprites: init 0x0607672C, update UpdateCompactStatusHud (0x06076A04).
// The positions are g_AlternateStatusHud* (src/saturn/game/miscend.c).
// The pixels come from the user's Saturn files at run time. s_Src says
// where; while it is empty, the stock Richter-style HUD draws as before.
#include <stdio.h>
#include <game.h>
#include "pc.h"

typedef struct {
    const char* file; // in data/SATURN; NULL: the source is not known yet
    u32 images;   // file offset: SaturnSpriteImage table (u8 w/2, u8 h/2,
                  // u16 pixel offset in 8-byte units), as MAR_W.CHR
    u32 pixels;   // file offset of 4bpp pixels, high nibble first
    u32 palettes; // file offset: u16 count, then 16 colours per palette
    u16 vramX, vramY; // 4bpp area for the images (x in VRAM halfwords)
    u16 clutX, clutY; // palette i goes to (clutX + 16 * i, clutY)
} HudSatSrc;

// ponytail: all zero until T217 finds the file, the offsets and a free
// VRAM area; then fill this one line.
static const HudSatSrc s_Src = {0};

#define HUD_SAT_IMAGES 18   // textures 0..17 of the HUD resource
#define HUD_SAT_PALETTES 26 // MP bar: palette 10 + (1..15)

typedef struct {
    u8 u, v, w, h;
} HudSatImage;

static HudSatImage s_Img[HUD_SAT_IMAGES];
static u16 s_Tpage;
static s32 s_State; // 0 = not loaded, 1 = ready, -1 = failed
static s32 s_Hp;    // the shown HP: moves 5 per frame (0x06076AA0)

static u16 HudSat_Be16(const u8* p) { return (u16)(p[0] << 8 | p[1]); }

static s32 HudSat_Read(u32 offset, void* dst, s32 size) {
    char path[256];

    snprintf(path, sizeof(path), SOTN_DATA_DIR "/SATURN/%s", s_Src.file);
    return FileReadToBuf(path, dst, offset, size) == size;
}

// Reads the images and the palettes and sends them to VRAM.
static s32 HudSat_Upload(void) {
    static u8 tbl[HUD_SAT_IMAGES * 4];
    static u8 pal[2 + HUD_SAT_PALETTES * 32];
    static u8 src[128 * 128 / 2];
    static u16 dst[128 * 128 / 4];
    u16 clut[HUD_SAT_PALETTES * 16];
    RECT r;
    s32 i, k, x, y, w, h, n, u = 0, v = 0, rowH = 0;

    if (!s_Src.file || !HudSat_Read(s_Src.images, tbl, sizeof(tbl)) ||
        !HudSat_Read(s_Src.palettes, pal, sizeof(pal)) ||
        (HudSat_Be16(pal) & 0xFF) < HUD_SAT_PALETTES) {
        return 0;
    }
    for (i = 0; i < HUD_SAT_IMAGES; i++) {
        w = tbl[i * 4] * 2;
        h = tbl[i * 4 + 1] * 2;
        n = w * h / 2;
        if (w > 128 || h > 128 ||
            !HudSat_Read(s_Src.pixels + HudSat_Be16(tbl + i * 4 + 2) * 8,
                         src, n)) {
            return 0;
        }
        if (u + w > 256) { // next row of the 256-pixel tpage
            u = 0;
            v += rowH;
            rowH = 0;
        }
        if (v + h > 256) {
            return 0;
        }
        // PSX 4bpp: the first pixel in the low nibble; rows padded to 4
        for (k = 0; k < LEN(dst); k++) {
            dst[k] = 0;
        }
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                k = src[(y * w + x) / 2] >> (x & 1 ? 0 : 4) & 15;
                dst[y * ((w + 3) / 4) + x / 4] |= k << (x % 4 * 4);
            }
        }
        r.x = s_Src.vramX + u / 4;
        r.y = s_Src.vramY + v;
        r.w = (w + 3) / 4;
        r.h = h;
        LoadImage(&r, (u_long*)dst);
        s_Img[i].u = u;
        s_Img[i].v = v;
        s_Img[i].w = w;
        s_Img[i].h = h;
        u += (w + 3) & ~3;
        rowH = h > rowH ? h : rowH;
    }
    for (i = 0; i < LEN(clut); i++) { // same 5-5-5 layout; 0 = transparent
        k = HudSat_Be16(pal + 2 + i * 2) & 0x7FFF;
        clut[i] = k ? k | 0x8000 : 0;
    }
    r.x = s_Src.clutX;
    r.y = s_Src.clutY;
    r.w = LEN(clut);
    r.h = 1;
    LoadImage(&r, (u_long*)clut);
    s_Tpage = getTPage(0, 0, s_Src.vramX, s_Src.vramY);
    return 1;
}

// After F_GAME is loaded (Hud_PatchVram): send the pixels again.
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
        if (s_Src.file) {
            fprintf(stderr, "[hudsat] %s: %s\n", s_Src.file,
                    s_State > 0 ? "loaded" : "read failed, stock HUD");
        }
    }
    s_Hp = g_Status.hp;
    return s_State > 0 ? 2 : 0;
}

void SetTexturedPrimRect(
    Primitive* poly, s32 x, s32 y, s32 width, s32 height, s32 u, s32 v);

static void HudSat_Sprite(Primitive* p, s32 tex, s32 pal, s32 x, s32 y) {
    HudSatImage* m = &s_Img[tex];

    SetTexturedPrimRect(p, x, y, m->w, m->h, m->u, m->v);
    p->tpage = s_Tpage;
    p->clut = getClut(s_Src.clutX + pal * 16, s_Src.clutY);
    p->priority = 0x1F0;
    p->drawMode = DRAW_ABSPOS;
}

// A bar: texture 17 stretched up from its bottom (x, y), len pixels tall.
static void HudSat_Bar(Primitive* p, s32 pal, s32 x, s32 y, s32 len) {
    HudSat_Sprite(p, 17, pal, x, y - len);
    p->y2 = p->y3 = y;
    p->drawMode = len > 0 ? DRAW_ABSPOS : DRAW_HIDE;
}

s32 func_060AAA2C(void); // charge level 0..3 (maria_saturn_c.c)

// Draws over the stock Richter chain after DrawRichterHudSubweapon.
// Chain: 0 frame, 1/3/4 boss bar (stock), 2 HP bar, 5/6 hearts, 7/8
// sub-weapon (stock), 9 plaque, 10 hearts hundreds, 11 MP bar.
// Returns 0 when the stock HUD must draw.
s32 HudSat_Draw(Primitive* p) {
    Primitive* q[12];
    s32 i, h, t, pal;

    if (g_PlayableCharacter != PLAYER_MARIA_SATURN || s_State <= 0) {
        return 0;
    }
    for (i = 0; i < LEN(q); i++, p = p->next) {
        if (!p) {
            return 0; // the chain was made before the pixels were ready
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
    HudSat_Bar(q[2], 0, 4, 116, h);

    // MP: 57 pixels; full MP pulses palettes 11..24, else palette 25
    h = g_Status.mpMax > 0 ? g_Status.mp * 57 / g_Status.mpMax : 0;
    t = g_Timer & 16 ? g_Timer & 15 : ~g_Timer & 15;
    pal = g_Status.mp == g_Status.mpMax ? (t + 1 > 14 ? 14 : t + 1) : 15;
    HudSat_Bar(q[11], 10 + pal, 25, 116, h);

    // hearts: textures 6..15 are the digits; leading zeros hidden
    t = g_Status.hearts;
    HudSat_Sprite(q[10], 6 + t / 100 % 10, 0, 16, 29);
    HudSat_Sprite(q[5], 6 + t / 10 % 10, 0, 24, 29);
    HudSat_Sprite(q[6], 6 + t % 10, 0, 32, 29);
    if (t <= 99) {
        q[10]->drawMode = DRAW_HIDE;
    }
    if (t <= 9) {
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
    HudSat_Sprite(q[9], 0, pal, 45, 21);
    q[9]->priority = 0x1EF;
    return 1;
}
