// SPDX-License-Identifier: AGPL-3.0-or-later
#include <psyz/video.h>

enum {
    RELIC_HD_GARDEN = 0xFFFF,
    RELIC_HD_WIDTH = 64,
    RELIC_HD_HEIGHT = 16,
    RELIC_HD_SPRITE_W = 248,
};

// The last word keys the page to the PNGs from stage_names_hd.py. The
// quads never sample the key. If the pack is missing, the caller uploads
// the original pixel text over this page in the same frame.
static bool RelicTitleHdLoad(u16 id) {
    extern int g_HdTextures;
    RECT rect = {0, 0x100, RELIC_HD_WIDTH, RELIC_HD_HEIGHT};
    u32 page[RELIC_HD_WIDTH * RELIC_HD_HEIGHT / 2] = {0};
    int w, h;

    if (!g_HdTextures) {
        return false;
    }
    page[LEN(page) - 1] = (u32)id << 16 | 0xC174;
    LoadImage(&rect, (u_long*)page);
    return Psyz_HdTexSize(0, 0x100, RELIC_HD_WIDTH, RELIC_HD_HEIGHT, 4, &w, &h);
}

static void RelicTitleHdPass(Primitive* prim, u16 clut, int brightness,
                             int drawMode) {
    prim->type = PRIM_GT4;
    prim->tpage = 0x10;
    prim->clut = clut;
    prim->priority = 0x1FE;
    prim->u0 = prim->u2 = prim->v0 = prim->v1 = 0;
    prim->u1 = prim->u3 = RELIC_HD_SPRITE_W;
    prim->v2 = prim->v3 = RELIC_HD_HEIGHT;
    prim->x0 = prim->x2 = (256 - RELIC_HD_SPRITE_W) / 2;
    prim->x1 = prim->x3 = prim->x0 + RELIC_HD_SPRITE_W;
    prim->y0 = prim->y1 = 0xA0;
    prim->y2 = prim->y3 = 0xA0 + RELIC_HD_HEIGHT;
    PGREY(prim, 0) = PGREY(prim, 1) = PGREY(prim, 2) = PGREY(prim, 3) = brightness;
    prim->drawMode = brightness ? drawMode : DRAW_HIDE;
}

static void RelicTitleHdDraw(Primitive* fill, int timer) {
    Primitive* outline = fill->next->next->next;
    const int blend = DRAW_TPAGE2 | DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;
    // EntityStageNamePopup fades in the outline, then crossfades to the fill.
    const int outlineFrames = 43;
    int edge = timer < outlineFrames ? 3 * (timer + 1)
                                     : MAX(129 - 2 * (timer - outlineFrames + 1), 0);
    int ink = timer < outlineFrames ? 0 : 128 - edge;

    RelicTitleHdPass(fill, PAL_UNK_19F, ink, blend);
    RelicTitleHdPass(outline, PAL_UNK_19D, edge,
                     blend | (timer < outlineFrames ? DRAW_UNK_40 : 0));
}
