// SPDX-License-Identifier: AGPL-3.0-or-later
#include <psyz/video.h>

enum {
    RELIC_HD_GARDEN = 0xFFFF,
    RELIC_HD_KEY_X = 62,
    RELIC_HD_KEY_Y = 0x130,
    RELIC_HD_BAND = 16,
    RELIC_HD_KEY_ROWS = 4 * RELIC_HD_BAND,
    RELIC_HD_SPRITE_W = 248,
};

// Keep the pixel text in its original VRAM slots. The 64 texel rows below
// it key one atlas with the fill and outline colours baked into the PNG.
// Four bands of 16 rows, one texel row per screen row, so the banner can
// break into rows; no CLUT participates in lookup.
static bool RelicTitleHdLoad(u16 id) {
    extern int g_HdTextures;
    RECT rect = {RELIC_HD_KEY_X, RELIC_HD_KEY_Y, 1, RELIC_HD_KEY_ROWS};
    static u32 page[RELIC_HD_KEY_ROWS / 2];

    // es uses the en HD folder, whose atlases hold the English words
    if (!g_HdTextures || g_Lang == PCLANG_ES) {
        return false;
    }
    page[0] = (u32)id << 16 | 0xC174;
    LoadImage(&rect, (u_long*)page);
    return true;
}

static bool RelicTitleHdReady(void) {
    int w, h;

    return Psyz_HdTexSize(RELIC_HD_KEY_X, RELIC_HD_KEY_Y, 1,
                          RELIC_HD_KEY_ROWS, 4, &w, &h);
}

static void RelicTitleHdPass(Primitive* prim, int row, int y,
                             int brightness, int drawMode) {
    enum { U = 4 * RELIC_HD_KEY_X, V = RELIC_HD_KEY_Y & 0xFF };

    prim->type = PRIM_GT4;
    prim->tpage = 0x10;
    prim->clut = PAL_UNK_1A1;
    prim->priority = 0x1FE;
    prim->u0 = prim->u2 = U;
    prim->u1 = prim->u3 = U + 4;
    prim->v0 = prim->v1 = V + row * RELIC_HD_BAND;
    prim->v2 = prim->v3 = V + (row + 1) * RELIC_HD_BAND;
    prim->x0 = prim->x2 = (256 - RELIC_HD_SPRITE_W) / 2;
    prim->x1 = prim->x3 = prim->x0 + RELIC_HD_SPRITE_W;
    prim->y0 = prim->y1 = y;
    prim->y2 = prim->y3 = y + 16;
    PGREY(prim, 0) = PGREY(prim, 1) = PGREY(prim, 2) = PGREY(prim, 3) = brightness;
    prim->drawMode = brightness ? drawMode : DRAW_HIDE;
}

static void RelicTitleHdDraw(Primitive* prim, int timer, bool visible,
                             bool description) {
    const int blend = DRAW_TPAGE2 | DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;
    // EntityStageNamePopup fades in the outline, then crossfades to the fill.
    const int outlineFrames = 43;
    int edge = timer < outlineFrames ? 3 * (timer + 1)
                                     : MAX(129 - 2 * (timer - outlineFrames + 1), 0);
    int ink = timer < outlineFrames ? 0 : 128 - edge;
    int outline = blend | (timer < outlineFrames ? DRAW_UNK_40 : 0);

    RelicTitleHdPass(prim, 0, 0xA0, visible ? ink : 0, blend);
    prim = prim->next;
    RelicTitleHdPass(prim, 1, 0xA0, visible ? edge : 0, outline);
    prim = prim->next;
    RelicTitleHdPass(prim, 2, 0xB3, visible && description ? ink : 0, blend);
    prim = prim->next;
    RelicTitleHdPass(prim, 3, 0xB3, visible && description ? edge : 0, outline);
}
