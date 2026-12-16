// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sel.h"
#ifdef PLATFORM_PSYZ
#include "../../pc/cheat_save.h"
#include <stdint.h>
// memcard.c: 0 copy, 1 game clear, else the new name (a pointer: 64 bits)
s32 func_801B3A94(intptr_t arg0);
void func_801B2700(s32 tpage, s32 otIdx);
void DrawHint8x8(u8* str, s32 x, s32 y, s32 tge);
void DrawSelectSerif(const u8* str, s32 count, s32 x, s32 y, s32 brightness);
// The file select shows one save in a tall window, one field per row. The
// other screens (two summaries at once) keep the PS1 window. The tall one is
// the PS1 art: its top, copies of a middle band, its bottom.
u32 SelectSerifColor(s32 brightness);
#define SAVE_TALL_Y 0x34
#define SAVE_MID 5
// the tall window sits this far right of the PS1 one
#define SAVE_DX 8
#define SAVE_TOP_H 0x28
#define SAVE_MID_V 0x20
#define SAVE_MID_H 0x10
#define SAVE_BOT_H 0x2C
#define SAVE_PRIMS (SAVE_MID + 3) // top, middles, bottom, separator

enum {
    SMALL_SAVE_X = 0x68,
    SMALL_SAVE_W = 0xB0,
    SMALL_SAVE_H = 0x50,
    SMALL_SAVE_Y = 0x58,
    SMALL_COPY_Y = 0x30,
    SMALL_SAVE_LEFT = 3,
    SMALL_SAVE_RIGHT = 3,
    SMALL_SAVE_FIRST_ROW = 5,
    SMALL_SAVE_ROW_H = 11,
    SMALL_SAVE_ZONE_COL = 6,
    SMALL_SAVE_ZONE_CELLS = 15,
    SMALL_SAVE_TEXT_CELLS = 21,
    SMALL_SAVE_MARK_CELLS = 11,
    SMALL_SAVE_MAP_COL = 10,
    SMALL_SAVE_CELL_W = 8,
};

static void DrawLocalizedHint(u8* str, s32 x, s32 y, s32 tge) {
    if (g_Lang) {
        DrawHint8x8(str, x, y, tge);
    } else {
        DrawString8x8(str, x, y, tge);
    }
}
// the mark of a save made with cheats, the same letter in every language:
// a red C on a black square, at the place of an 8x8 letter at x, y
static void DrawCheatMark(s32 x, s32 y) {
    static u8 c[] = {CH('C'), 0xFF};
    PortMenu_BoxedCell(x, y - 3, *(u8*)LANG_CELL((const char*)c), 0xFF2020);
}
// Leave a gap between the two rows of 8x11 digits in a save summary.
#define SAVE_STAT_Y(y, dy) ((y) + (g_Lang ? (dy) : 0))
#else
#define DrawHint8x8 DrawString8x8
#define DrawLocalizedHint DrawString8x8
#define SAVE_STAT_Y(y, dy) (y)
#endif

extern u8* ending_sprites[];
extern char g_AsciiSet[];
extern s32 g_MainMenuCursor;
extern s32 g_InputCursorPos;
extern s32 D_801BC3E0; // on-screen keyboard key position
extern s32 D_801BC3EC; // selected memory card block
extern s32 D_801D6B04;
extern s32 g_MemCardSelectorX;
extern s32 g_MemCardSelectorY;
extern char g_InputSaveName[12];

// BSS
static s32 D_801BAF08; // block icon animation index
static s32 D_801BAF0C;
static s32 D_801BAF10;
static s32 D_801BAF14;
static s32 D_801BAF18[NUM_GFX][2];
static s32 D_801BAFC0;
#ifdef PLATFORM_PSYZ
s32 MainMenuMaskPrimIndex; // DrawHint8x8 (utils.c) reads the fade mask
#else
static s32 MainMenuMaskPrimIndex;
#endif
static s32 g_SelNextCrossPressEngStep;
static s32 g_SelEng220NextStep;
#ifdef PLATFORM_PSYZ
static s32 sel_wings = -1; // SelBackdropWings
#endif

void Update(void);
void HandleTitleScreen(void);
void InitSel(s32 objLayoutId);
void HandleEndingSequence(void);
void func_801B17C8(void);

// DATA
Overlay g_Overlay = {
    /* 0x00 */ Update,
    /* 0x04 */ HandleTitleScreen,
    /* 0x08 */ PlayMovie,
    /* 0x0C */ InitSel,
    /* 0x10 */ NULL,
    /* 0x14 */ g_SpriteBanks,
    /* 0x18 */ g_Cluts,
    /* 0x1C */ NULL,
    /* 0x20 */ NULL,
    /* 0x24 */ g_EntityGfxs,
    /* 0x28 */ HandleEndingSequence,
    /* 0x2C */ NULL,
    /* 0x30 */ ending_sprites,
    /* 0x34 */ NULL,
    /* 0x38 */ NULL,
    /* 0x3C */ func_801B17C8,
};

// The five possible header options that are displayed on the top-left for each
// sub-menu in the main menu. The same graphics is also re-used for the main
// menu selectable options.
static s32 g_MenuHeadGfxU[] = {0x00, 0x80, 0x00, 0x00, 0x00};
static s32 g_MenuHeadGfxV[] = {0xC0, 0x90, 0xE0, 0x80, 0xA0};

static s32 g_MenuUnk084X[] = {0x10, 0x10, 0x18, 0x3D, 0x68, 0x80, 0x18, 0x98};
static s32 g_MenuUnk084Y[] = {0x08, 0x18, 0x38, 0x38, 0x38, 0x38, 0x40, 0x40};
static s32 g_MenuUnk084U0[] = {0x80, 0xA8, 0xE0, 0xE8, 0xE0, 0xE0, 0xE8, 0xF0};
static s32 g_MenuUnk084V0[] = {0xF0, 0xF0, 0x80, 0x80, 0x88, 0x88, 0x88, 0x88};
static s32 g_MenuUnk084U1[] = {0x28, 0x28, 0x08, 0x18, 0x08, 0x08, 0x08, 0x08};
static s32 g_MenuUnk084V1[] = {0x10, 0x10, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08};

#if REGION != REGION_JP
// FOr some reason, they duplicated the place name talbe at g_SaveAreaNames
static StageName stage_names[80] = {
    {_S("Marble"), _S("Gallery")},
    {_S("Outer"), _S("Wall")},
    {_S("Long"), _S("Library")},
    {_S("Catacombs"), _S("")},
    {_S("Olrox's"), _S("Quarters")},
    {_S("Abandoned"), _S("Mine")},
    {_S("Royal"), _S("Chapel")},
    {_S("Entrance"), _S("")},
    {_S(""), _S("")},
    {_S("Underground"), _S("Caverns")},
    {_S("Colosseum"), _S("")},
    {_S("Castle"), _S("Keep")},
    {_S("Alchemy"), _S("Laboratory")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S("Black Marble"), _S("Gallery")},
    {_S("Reverse"), _S("Outer Wall")},
    {_S("Forbidden"), _S("Library")},
    {_S("Floating"), _S("Catacombs")},
    {_S("Death Wing's"), _S("Lair")},
    {_S("Cave"), _S("")},
    {_S("Anti-Chapel"), _S("")},
    {_S("Reverse"), _S("Entrance")},
    {_S(""), _S("")},
#if VERSION >= VER_EU
    // bugfix: typo in the US build
    {_S("Reverse"), _S("Caverns")},
    {_S("Reverse"), _S("Colosseum")},
    {_S("Reverse"), _S("Keep")},
#else
    {_S("Reverce"), _S("Caverns")},
    {_S("Reverce"), _S("Colosseum")},
    {_S("Reverce"), _S("Keep")},
#endif
    {_S("Necromancy"), _S("Laboratory")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S("Entrance"), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
    {_S(""), _S("")},
};
#endif

void SetupFileChoose(void) {
    g_MainMenuCursor = 1;
    g_InputCursorPos = 0;
    D_801BC3E0 = 0;
    D_801D6B04 = 0;
    g_MemCardSelectorX = 0;
    g_MemCardSelectorY = 0;
}

static void func_801AC084(s32 arg0, s32 ypos) {
    Primitive* prim;
    s32 i;

    prim = &g_PrimBuf[D_801BAF18[arg0][0]];
    for (i = 0; i < 8; i++, prim = prim->next) {
        prim->x0 = g_MenuUnk084X[i] + 0x68;
        prim->y0 = g_MenuUnk084Y[i] + 0x58 + ypos;
        prim->u0 = g_MenuUnk084U0[i];
        prim->v0 = g_MenuUnk084V0[i];
        prim->u1 = g_MenuUnk084U1[i];
        prim->v1 = g_MenuUnk084V1[i];
        prim->tpage = 0xC;
        prim->clut = 0x200;
        prim->priority = 0x11;
        prim->drawMode = DRAW_HIDE;
    }
}

// Creates the buttons, displays, etc on main menu
#ifdef PLATFORM_PSYZ
static bool InitMainMenuUI(void) {
#else
void InitMainMenuUI(void) {
#endif
    Primitive* prim;
    s32 i;

#ifdef PLATFORM_PSYZ
    for (i = 0; i < NUM_GFX; i++) {
        D_801BAF18[i][0] = -1;
    }

#endif
    // Decoration at the top left for "Select Your Destiny"
    D_801BAF18[GFX_UNK_0][0] = g_api.AllocPrimitives(PRIM_GT4, 1);
#ifdef PLATFORM_PSYZ
    if (D_801BAF18[GFX_UNK_0][0] < 0) {
        goto alloc_failed;
    }
#endif
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_0][0]];
    SetTexturedPrimRect(prim, 0xD8, 0x10, 0x90, 0x48, 0, 0);
    func_801B1D88(prim);
    prim->tpage = 0xD;
    prim->clut = 0x201;
    prim->priority = 0x10;
    prim->drawMode = DRAW_DEFAULT;

    for (i = 0; i < NUM_MENU_OPTIONS; i++) {
        D_801BAF18[i + 1][0] = g_api.AllocPrimitives(PRIM_GT4, 1);
#ifdef PLATFORM_PSYZ
        if (D_801BAF18[i + 1][0] < 0) {
            goto alloc_failed;
        }
#endif
        prim = &g_PrimBuf[D_801BAF18[i + 1][0]];
        SetTexturedPrimRect(prim, i * 0x40 - 0x20, i * 0x28, 0x7F, 0x1F,
                            g_MenuHeadGfxU[i], g_MenuHeadGfxV[i]);
        func_801B1D88(prim);
        prim->tpage = 0xC;
        prim->clut = 0x200;
        prim->priority = 0x10;
        if (i == 0) {
            prim->drawMode = DRAW_HIDE;
        } else {
            prim->drawMode = DRAW_COLORS;
        }
    }

#if REGION == REGION_JP
    D_801BAF18[GFX_UNK_6][0] = g_api.AllocPrimitives(PRIM_GT4, 1);
#ifdef PLATFORM_PSYZ
    if (D_801BAF18[GFX_UNK_6][0] < 0) {
        goto alloc_failed;
    }
#endif
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_6][0]];
    SetTexturedPrimRect(prim, 0x20, 0xB0, 0x10, 0x30, 0xA0, 0x50);
    func_801B1D88(prim);
    prim->tpage = 0xC;
    prim->clut = 0x200;
    prim->priority = 0x10;
    prim->drawMode = DRAW_DEFAULT;
#else
    D_801BAF18[GFX_UNK_6][0] = g_api.AllocPrimitives(PRIM_GT4, 4);
#ifdef PLATFORM_PSYZ
    if (D_801BAF18[GFX_UNK_6][0] < 0) {
        goto alloc_failed;
    }
#endif
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_6][0]];
    SetTexturedPrimRect(prim, 0x20, 0xB0, 0x10, 0x10, 0xA0, 0x50);
    func_801B1D88(prim);
    prim->tpage = 0xC;
    prim->clut = 0x200;
    prim->priority = 0x10;
    prim->drawMode = DRAW_DEFAULT;

    prim = prim->next;
    SetTexturedPrimRect(prim, 0x20, 0xB0, 0x10, 0x10, 0xA0, 0x70);
    func_801B1D88(prim);
    prim->tpage = 0xC;
    prim->clut = 0x200;
    prim->priority = 0x10;
    prim->drawMode = DRAW_DEFAULT;

    prim = prim->next;
    SetTexturedPrimRect(prim, 0x20, 0xB0, 0x10, 0x10, 0xA0, 0x60);
    func_801B1D88(prim);
    prim->tpage = 0xC;
    prim->clut = 0x202;
    prim->priority = 0x10;
    prim->drawMode = DRAW_DEFAULT;

    prim = prim->next;
    SetTexturedPrimRect(prim, 0x20, 0xB0, 0x10, 0x10, 0xA0, 0x80);
    func_801B1D88(prim);
    prim->tpage = 0xC;
    prim->clut = 0x200;
    prim->priority = 0x10;
    prim->drawMode = DRAW_DEFAULT;
#endif

    D_801BAF18[GFX_UNK_7][0] = g_api.AllocPrimitives(PRIM_GT4, 1);
#ifdef PLATFORM_PSYZ
    if (D_801BAF18[GFX_UNK_7][0] < 0) {
        goto alloc_failed;
    }
#endif
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_7][0]];
    SetTexturedPrimRect(prim, 0x70, 0x30, 0xA0, 0x30, 0, 0x50);
    func_801B1D88(prim);
    prim->tpage = 0xC;
    prim->clut = 0x202;
    prim->priority = 0x10;
    prim->drawMode = DRAW_HIDE;

    D_801BAF18[GFX_UNK_8][0] = g_api.AllocPrimitives(PRIM_GT4, 1);
#ifdef PLATFORM_PSYZ
    if (D_801BAF18[GFX_UNK_8][0] < 0) {
        goto alloc_failed;
    }
#endif
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_8][0]];
    SetTexturedPrimRect(prim, 0x80, 0x48, 0xF, 0xF, 0xF0, 0xF0);
    func_801B1D88(prim);
    prim->tpage = 0xC;
    prim->clut = 0x200;
    prim->priority = 0x30;
    prim->drawMode = DRAW_HIDE;

    D_801BAF18[GFX_UNK_9][0] = g_api.AllocPrimitives(PRIM_SPRT, 3);
#ifdef PLATFORM_PSYZ
    if (D_801BAF18[GFX_UNK_9][0] < 0) {
        goto alloc_failed;
    }
#endif
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_9][0]];
    for (i = 0; i < 3; i++, prim = prim->next) {
        prim->x0 = (i * 0x80) + 0x30;
        prim->y0 = 0x60;
        prim->u0 = i * 0x80;
        prim->v0 = 0x78;
        prim->u1 = 0x80;
        prim->v1 = 0x78;
        if (i == 2) {
            prim->u0 = 0xE0;
            prim->v0 = 0;
            prim->u1 = 0x20;
        }
        prim->tpage = 0xD;
        prim->clut = 0x202;
        prim->priority = 0x10;
        prim->drawMode = DRAW_HIDE;
    }

    D_801BAF18[GFX_UNK_10][0] = g_api.AllocPrimitives(PRIM_GT4, 1);
#ifdef PLATFORM_PSYZ
    if (D_801BAF18[GFX_UNK_10][0] < 0) {
        goto alloc_failed;
    }
#endif
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_10][0]];
    SetTexturedPrimRect(prim, 0x40, 0x68, 0x20, 0x20, 0, 0x48);
    func_801B1D88(prim);
    prim->tpage = 0xD;
    prim->clut = 0x204;
    prim->priority = 0x30;
    prim->drawMode = DRAW_HIDE;

#ifdef PLATFORM_PSYZ
    D_801BAF18[GFX_WND_SAVE_SUMMARY][0] =
        g_api.AllocPrimitives(PRIM_GT4, SAVE_PRIMS);
    if (D_801BAF18[GFX_WND_SAVE_SUMMARY][0] < 0) {
        goto alloc_failed;
    }
    prim = &g_PrimBuf[D_801BAF18[GFX_WND_SAVE_SUMMARY][0]];
    for (i = 0; i < SAVE_PRIMS; i++, prim = prim->next) {
        SetTexturedPrimRect(prim, 0x68, 0x58, 0, 0, 0, 0);
        func_801B1D88(prim);
        prim->tpage = 0xC;
        prim->clut = 0x202;
        prim->priority = 0x10;
        prim->drawMode = DRAW_HIDE;
    }
    prim = &g_PrimBuf[D_801BAF18[GFX_WND_SAVE_SUMMARY][0]];
    SetTexturedPrimRect(prim, 0x68, 0x58, 0xB0, 0x50, 0, 0);
#else
    D_801BAF18[GFX_WND_SAVE_SUMMARY][0] = g_api.AllocPrimitives(PRIM_GT4, 1);
    prim = &g_PrimBuf[D_801BAF18[GFX_WND_SAVE_SUMMARY][0]];
    SetTexturedPrimRect(prim, 0x68, 0x58, 0xB0, 0x50, 0, 0);
    func_801B1D88(prim);
    prim->tpage = 0xC;
    prim->clut = 0x202;
    prim->priority = 0x10;
    prim->drawMode = DRAW_HIDE;
#endif

    D_801BAF18[GFX_UNK_12][0] = g_api.AllocPrimitives(PRIM_SPRT, 8);
#ifdef PLATFORM_PSYZ
    if (D_801BAF18[GFX_UNK_12][0] < 0) {
        goto alloc_failed;
    }
#endif
    func_801AC084(0xC, 0);

    D_801BAF18[GFX_WND_CARD_1][0] = g_api.AllocPrimitives(PRIM_SPRT, 1);
#ifdef PLATFORM_PSYZ
    if (D_801BAF18[GFX_WND_CARD_1][0] < 0) {
        goto alloc_failed;
    }
#endif
    prim = &g_PrimBuf[D_801BAF18[GFX_WND_CARD_1][0]];
    prim->x0 = 0x18;
    prim->y0 = 0x38;
    prim->u0 = 0xB0;
    prim->v0 = 0;
    prim->u1 = 0x50;
    prim->v1 = 0x78;
    func_801B1D88(prim);
    prim->tpage = 0xC;
    prim->clut = 0x202;
    prim->priority = 0x10;
    prim->drawMode = DRAW_HIDE;

    D_801BAF18[GFX_WND_CARD_2][0] = g_api.AllocPrimitives(PRIM_SPRT, 1);
#ifdef PLATFORM_PSYZ
    if (D_801BAF18[GFX_WND_CARD_2][0] < 0) {
        goto alloc_failed;
    }
#endif
    prim = &g_PrimBuf[D_801BAF18[GFX_WND_CARD_2][0]];
    prim->x0 = 0x118;
    prim->y0 = 0x38;
    prim->u0 = 0x90;
    prim->v0 = 0;
    prim->u1 = 0x50;
    prim->v1 = 0x78;
    func_801B1D88(prim);
    prim->tpage = 0xD;
    prim->clut = 0x202;
    prim->priority = 0x10;
    prim->drawMode = DRAW_HIDE;

    D_801BAF18[GFX_UNK_15][0] = g_api.AllocPrimitives(PRIM_SPRT, 1);
#ifdef PLATFORM_PSYZ
    if (D_801BAF18[GFX_UNK_15][0] < 0) {
        goto alloc_failed;
    }
#endif
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_15][0]];
#if REGION == REGION_JP
    prim->x0 = 0x98;
#else
    prim->x0 = 0x94;
#endif
    prim->y0 = 0x10;
    prim->u0 = 0;
    prim->v0 = 0x40;
    prim->u1 = 0xD0;
    prim->v1 = 0x20;
    func_801B1D88(prim);
    prim->tpage = 6;
    prim->clut = PAL_UNK_1A1;
    prim->priority = 0x10;
    prim->drawMode = DRAW_HIDE;

    D_801BAF18[GFX_UNK_16][0] = g_api.AllocPrimitives(PRIM_SPRT, 1);
#ifdef PLATFORM_PSYZ
    if (D_801BAF18[GFX_UNK_16][0] < 0) {
        goto alloc_failed;
    }
#endif
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_16][0]];
    prim->x0 = 0xA0;
    prim->y0 = 0x60;
    prim->u0 = 0;
    prim->v0 = 0x60;
    prim->u1 = 0x70;
    prim->v1 = 0x30;
    func_801B1D88(prim);
    prim->tpage = 6;
    prim->clut = PAL_UNK_1A1;
    prim->priority = 0x20;
    prim->drawMode = DRAW_HIDE;

    D_801BAF18[GFX_UNK_17][0] = g_api.AllocPrimitives(PRIM_SPRT, 1);
#ifdef PLATFORM_PSYZ
    if (D_801BAF18[GFX_UNK_17][0] < 0) {
        goto alloc_failed;
    }
#endif
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_17][0]];
    prim->x0 = 0x60;
    prim->y0 = 0xC0;
    prim->u0 = 0;
    prim->v0 = 0x90;
#if REGION == REGION_JP
    prim->u1 = 0x70;
#else
    prim->u1 = 1;
#endif
    prim->v1 = 0x10;
    func_801B1D88(prim);
    prim->tpage = 6;
    prim->clut = PAL_UNK_1A1;
    prim->priority = 0x20;
    prim->drawMode = DRAW_DEFAULT;

    D_801BAF18[GFX_UNK_18][0] = g_api.AllocPrimitives(PRIM_GT4, 2);
#ifdef PLATFORM_PSYZ
    if (D_801BAF18[GFX_UNK_18][0] < 0) {
        goto alloc_failed;
    }
#endif
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_18][0]];
    SetTexturedPrimRect(prim, 0x68, 0x30, 0xB0, 0x50, 0, 0);
    func_801B1D88(prim);
    prim->tpage = 0xC;
    prim->clut = 0x202;
    prim->priority = 0x10;
    prim->drawMode = DRAW_HIDE;
    prim = prim->next;
    SetTexturedPrimRect(prim, 0xA8, 0x80, 0x30, 0x10, 0xB0, 0x80);
    func_801B1D88(prim);
    prim->tpage = 0xC;
    prim->clut = 0x200;
    prim->priority = 0x10;
    prim->drawMode = DRAW_HIDE;

    D_801BAF18[GFX_UNK_19][0] = g_api.AllocPrimitives(PRIM_SPRT, 8);
#ifdef PLATFORM_PSYZ
    if (D_801BAF18[GFX_UNK_19][0] < 0) {
        goto alloc_failed;
    }
#endif
    func_801AC084(0x13, -0x28);

    D_801BAF18[GFX_UNK_20][0] = g_api.AllocPrimitives(PRIM_SPRT, 1);
#ifdef PLATFORM_PSYZ
    if (D_801BAF18[GFX_UNK_20][0] < 0) {
        goto alloc_failed;
    }
#endif
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_20][0]];
    prim->x0 = 0xA0;
    prim->y0 = 0x38;
    prim->u0 = 0;
    prim->v0 = 0xA0;
    prim->u1 = 0x70;
    prim->v1 = 0x30;
    func_801B1D88(prim);
    prim->tpage = 6;
    prim->clut = PAL_UNK_1A1;
    prim->priority = 0x20;
    prim->drawMode = DRAW_HIDE;
#ifdef PLATFORM_PSYZ
    return true;

alloc_failed:
    for (i = 0; i < NUM_GFX; i++) {
        if (D_801BAF18[i][0] >= 0) {
            g_api.FreePrimitives(D_801BAF18[i][0]);
            D_801BAF18[i][0] = -1;
        }
    }
    return false;
#endif
}

static void func_801ACBE4(s32 gfxId, u16 drawMode) {
    Primitive* prim;

    prim = &g_PrimBuf[D_801BAF18[gfxId][0]];
    while (prim != NULL) {
        prim->drawMode = drawMode;
        prim = prim->next;
    }
}

void MenuHideAllGfx(void) {
    s32 i;

    for (i = 0; i < NUM_GFX; i++) {
        func_801ACBE4(i, 8);
    }
}

#ifdef PLATFORM_PSYZ
static bool InitMainMenuBackgroundAndFadeMask(void) {
#else
void InitMainMenuBackgroundAndFadeMask(void) {
#endif
    Primitive* prim;
    s32 i;

    // Seems to be the background on the main menu (dark blue/grey door thing?)
    D_801BAFC0 = g_api.AllocPrimitives(PRIM_GT4, 3);
#ifdef PLATFORM_PSYZ
    if (D_801BAFC0 < 0) {
        return false;
    }
#endif
    prim = &g_PrimBuf[D_801BAFC0];
    for (i = 0; i < 3; i++, prim = prim->next) {
        SetTexturedPrimRect(prim, i * 0x80, 0, 0x80, 0xF0, 0, 0);
        func_801B1D88(prim);
        prim->tpage = i + 0x89;
        prim->clut = 0x210;
        prim->drawMode = DRAW_COLORS;
    }

    // When the main menu is loaded in, it is covered by a black mask that fades
    // away. This part creates the initial mask, then MainMenuFadeIn deals
    // with fading it out.
    MainMenuMaskPrimIndex = g_api.AllocPrimitives(PRIM_TILE, 2);
#ifdef PLATFORM_PSYZ
    if (MainMenuMaskPrimIndex < 0) {
        g_api.FreePrimitives(D_801BAFC0);
        return false;
    }
#endif
    prim = &g_PrimBuf[MainMenuMaskPrimIndex];
    for (i = 0; prim != NULL; i++, prim = prim->next) {
        prim->x0 = (i & 1) * 0xC0;
        prim->u0 = 0xC0;
        prim->v0 = 0xF0;
        SetPrimGrey(prim, 0xFF);
        prim->priority = 0x1FD;
        prim->drawMode = DRAW_UNK_40 | DRAW_TPAGE | DRAW_TRANSP;
    }
#ifdef PLATFORM_PSYZ
    sel_wings = g_api.AllocPrimitives(PRIM_GT4, 2);
    return true;
#endif
}

#ifdef PLATFORM_PSYZ
#include <psyz/video.h>
// The wide view shows the whole display around the 384 frame
// (src/pc/wide.c). The HD backdrop gets one more stone wall at each side,
// 240x240 frame pixels. They are loose PNG files keyed on the first and the
// last 16-bit column of the backdrop (576,0 and 767,0, 1x240): the stock
// game, or a pack without them, draws nothing there. The fade mask (a TILE)
// grows over them (Wide_Tile).
// A wing is at least 240 wide and reaches the canvas edge (32:9 at 1080 rows
// shows 288 per side); RenderPrimitives skips x0 < -512.
int Wide_Canvas(int* x0, int* y0, int* x1, int* y1);

static void SelBackdropWings(void) {
    static const s16 col[] = {576, 767};
    Primitive* bg;
    Primitive* prim;
    s32 i, x0, u, tw, th, w, cx0, cy0, cx1, cy1, H;
    s32 hd;

    // not made yet, or gone: the new game start (Upd_Eng_18) clears the whole
    // prim buffer (func_801B2D1C), so the second prim has no next
    if (g_GameEngineStep <= Upd_Eng_Init || sel_wings < 0 ||
        g_PrimBuf[sel_wings].type != PRIM_GT4) {
        sel_wings = -1;
        return;
    }
    // The HD backdrop fills the whole canvas, no black bars: it is scaled so
    // its 240 rows fill the canvas rows, centred; a canvas wider than the
    // 384 frame shows the wings at the sides, a narrower one (4:3) crops the
    // sides. The stock art is not scaled.
    bg = &g_PrimBuf[D_801BAFC0];
    hd = Psyz_HdTexSize(col[0], 0, 1, 0xF0, 16, &tw, &th);
    if (!hd || !Wide_Canvas(&cx0, &cy0, &cx1, &cy1) || cy1 - cy0 < 240) {
        cx0 = 0, cy0 = 0, cx1 = DISP_MENU_W, cy1 = 0xF0;
    }
    H = cy1 - cy0;
#define BGX(t) (((cx0 + cx1) * 120 + ((t) - DISP_MENU_W / 2) * H) / 240)
    prim = bg;
    for (i = 0; i < 3 && prim; i++, prim = prim->next) {
        prim->x0 = prim->x2 = BGX(i * 0x80);
        prim->x1 = prim->x3 = BGX(i * 0x80 + 0x80);
        prim->y0 = prim->y1 = cy0;
        prim->y2 = prim->y3 = cy1;
    }
    prim = &g_PrimBuf[sel_wings];
    for (i = 0; i < 2 && prim; i++, prim = prim->next) {
        prim->drawMode = DRAW_HIDE;
        if ((bg->drawMode & DRAW_HIDE) || !hd ||
            !Psyz_HdTexSize(col[i], 0, 1, 0xF0, 16, &tw, &th)) {
            continue;
        }
        w = H; // the 240 art rows of a wing are 240 wide
        w = MIN(MAX(w, i ? cx1 - BGX(DISP_MENU_W) : BGX(0) - cx0), 512);
        x0 = i ? BGX(DISP_MENU_W) : BGX(0) - w;
        u = col[i] & 0x3F;
        prim->tpage = 0x100 | (col[i] >> 6); // 16-bit texels
        prim->x0 = prim->x2 = x0;
        prim->x1 = prim->x3 = x0 + w;
        prim->y0 = prim->y1 = cy0;
        prim->y2 = prim->y3 = cy1;
        prim->u0 = prim->u2 = u;
        prim->u1 = prim->u3 = u + 1;
        prim->v0 = prim->v1 = 0;
        prim->v2 = prim->v3 = 0xF0;
        prim->r0 = prim->r1 = prim->r2 = prim->r3 = bg->r0;
        prim->g0 = prim->g1 = prim->g2 = prim->g3 = bg->g0;
        prim->b0 = prim->b1 = prim->b2 = prim->b3 = bg->b0;
        prim->priority = bg->priority;
        prim->drawMode = bg->drawMode;
    }
#undef BGX
}
#endif

// On title screen, you press START. Then the screen goes black,
// and fades in gradually. This function handles that fade. Returns false
// as long as the fade-in is ongoing.
// Odd that this function can return false but not true. Perhaps there is a
// default-true behavior when a bool function exits without an explicit value?
// PSP version returns true at the end. True means the fade is complete.
bool MainMenuFadeIn(void) {
    Primitive* prim;
    s32 greyLevel;

    prim = &g_PrimBuf[MainMenuMaskPrimIndex];
    greyLevel = prim->r0;
    greyLevel -= 0x10;
    if (greyLevel < 0) {
        greyLevel = 0;
    }

    SetPrimGrey(prim, greyLevel);
    prim = prim->next;
    SetPrimGrey(prim, greyLevel);

    if (greyLevel != 0) {
        return false;
    }
    // Once the greyLevel is exhaused, we hide them.
    prim = &g_PrimBuf[MainMenuMaskPrimIndex];
    prim->drawMode = DRAW_HIDE;
    prim = prim->next;
    prim->drawMode = DRAW_HIDE;
#ifdef FIX_UB
    // BUG! return value 1 is never returned
    return true;
#endif
}

s32 func_801ACEC0(void) {
    Primitive* prim;
    s32 greyLevel;

    prim = &g_PrimBuf[MainMenuMaskPrimIndex];
    prim->drawMode = DRAW_UNK_40 | DRAW_TPAGE | DRAW_TRANSP;
    greyLevel = prim->r0;
    greyLevel += 0x10;
    if (greyLevel > 0xFF) {
        greyLevel = 0xFF;
    }

    SetPrimGrey(prim, greyLevel);
    prim = prim->next;
    prim->drawMode = DRAW_UNK_40 | DRAW_TPAGE | DRAW_TRANSP;
    SetPrimGrey(prim, greyLevel);

    if (g_api.func_80131F68()) {
        return 0;
    } else {
        return greyLevel == 0xFF;
    }
}

void func_801ACF7C(void) {
    func_801B1ED0();
#if TARGET != TARGET_PSP
    func_801B25D4("…選択決定取消入力未初期化確認", 0);
    func_801B25D4("はいえ不良", 1);
#endif
}

#if REGION == REGION_JP
#ifndef SOTN_STR
// indices into the glyph sheet built by func_801ACF7C
#define _S2_SEL(x) (x)
#endif
char* D_801803A8[9] = {
    _S2_SEL("…選択"),   _S2_SEL("…決定"),    _S2_SEL("…取消"),
    _S2_SEL("…入力"),   _S2_SEL("未初期化"), _S2_SEL("…はい"),
    _S2_SEL("…いいえ"), _S2_SEL("…確認"),    _S2_SEL("不良"),
};
#elif VERSION >= VER_US
char* D_801803A8[10] = {
    _S("Select"), _S("Decide"), _S("Cancel"),  _S("Input"), _S("Not for-"),
    _S("Yes"),    _S("No"),     _S("Confirm"), _S("Error"), _S("matted"),
};
#else
char* D_801803A8[9] = {
    _S("Select"), _S("Decide"),          _S("Cansel"),
    _S("Input"),  _S("Not initialized"), _S("Yes"),
    _S("No"),     _S("Confirm"),         _S("Error"),
};
#endif

#define STR_SELECT D_801803A8[0]
#define STR_DECIDE D_801803A8[1]
#define STR_CANCEL D_801803A8[2]
#define STR_INPUT D_801803A8[3]
#define STR_NOTFOR D_801803A8[4]
#define STR_YES D_801803A8[5]
#define STR_NO D_801803A8[6]
#define STR_CONFIRM D_801803A8[7]
#define STR_ERROR D_801803A8[8]
#ifdef PLATFORM_PSYZ
// the PS1 table has "Cansel" only: "Back" in English, the uk pack has "Назад"
// for it
extern int g_Lang;
#define STR_BACK (g_Lang ? STR_CANCEL : _S("Back"))
#endif
#define STR_MATTED D_801803A8[9]

static char* D_801803D0[] = {
    "Ａ", "Ｂ", "Ｃ", "Ｄ", "Ｅ", "Ｆ", "Ｇ", "Ｈ", "Ｉ", "Ｊ", "Ｋ",
    "Ｌ", "Ｍ", "Ｎ", "Ｏ", "Ｐ", "Ｑ", "Ｒ", "Ｓ", "Ｔ", "Ｕ", "Ｖ",
    "Ｗ", "Ｘ", "Ｙ", "Ｚ", "＆", "！", "−",  "．", "’",  "？", "　",
};

#if REGION == REGION_JP
extern const char* g_SaveAreaNames[];
#endif

void func_801ACFBC(s32 port, s32 slot, s32 textId) {
    char playerName[0x20];
    s32 i;

    playerName[0] = '\0';
    for (i = 0; i < 8; i++) {
        s32 charIndex = func_801B2984(g_SaveSummary[port].name[slot][i]);
        strcat(playerName, D_801803D0[charIndex]);
    }
#ifdef PLATFORM_PSYZ
    const char* saved = g_SaveSummary[port].name[slot];
    const char* hero = g_SaveSummary[port].character[slot] == PLAYER_RICHTER
                           ? "Richter"
                           : "Maria";
    const u8* localized = (const u8*)LANG_SJIS(hero);
    // name[10] may have no end: compare the 8 letters only
    if (localized != (const u8*)hero &&
        ((g_SaveSummary[port].character[slot] == PLAYER_RICHTER &&
          memcmp(saved, "richter ", 8) == 0) ||
         ((g_SaveSummary[port].character[slot] == PLAYER_MARIA ||
           g_SaveSummary[port].character[slot] == PLAYER_MARIA_SATURN) &&
          memcmp(saved, "maria   ", 8) == 0))) {
        // func_801B1FD8 reads 2 bytes a letter; enc_bios writes an ASCII
        // letter or space as 1 (uk i): make it full-width.
        u8* d = (u8*)playerName;
        for (i = 0; i < 8 && localized[0]; i++) {
            u8 c = *localized++;
            u16 w = c == ' '                ? 0x8140
                    : c >= 'a' && c <= 'z' ? 0x8281 + c - 'a'
                    : c >= 'A' && c <= 'Z' ? 0x8260 + c - 'A'
                                           : 0;
            if (w) {
                *d++ = w >> 8;
                *d++ = w;
            } else if (localized[0]) {
                *d++ = c;
                *d++ = *localized++;
            }
        }
        for (; i < 8; i++) { // pad with the blank "　"
            *d++ = 0x81;
            *d++ = 0x40;
        }
        *d = 0;
    }
#endif
    func_801B263C(playerName, textId);
#if REGION == REGION_JP
    func_801B25D4(g_SaveAreaNames[g_SaveSummary[port].stage[slot]], textId + 1);
#ifdef PLATFORM_PSYZ
    if (g_SaveSummary[port].character[slot] == PLAYER_RICHTER) {
#else
    if (g_SaveSummary[port].character[slot]) {
#endif
        func_801B25D4("リヒター", textId + 2);
#ifdef PLATFORM_PSYZ
    } else if (g_SaveSummary[port].character[slot] == PLAYER_MARIA) {
#ifdef USE_PLAYER_MARIA
        func_801B25D4("マリア", textId + 2);
#else
        func_801B25D4("　", textId + 2);
#endif
#endif
    } else if (g_SaveSummary[port].kind[slot] & SAVE_FLAG_CLEAR) {
        func_801B25D4("クリアー", textId + 2);
    } else if (g_SaveSummary[port].kind[slot] & SAVE_FLAG_REPLAY) {
        func_801B25D4("アナザープレイ", textId + 2);
    } else {
        func_801B25D4("　", textId + 2);
    }
#else
    func_801B25D4("　", textId + 1);
#ifdef PLATFORM_PSYZ
    if (g_SaveSummary[port].character[slot] == PLAYER_MARIA ||
        g_SaveSummary[port].character[slot] == PLAYER_MARIA_SATURN) {
        func_801B2608("Maria", textId + 2);
    } else if (g_SaveSummary[port].character[slot] == PLAYER_RICHTER) {
#else
    if (g_SaveSummary[port].character[slot]) {
#endif
        func_801B2608("Richter", textId + 2);
    } else if (g_SaveSummary[port].kind[slot] & SAVE_FLAG_CLEAR) {
        func_801B2608("Clear", textId + 2);
    } else if (g_SaveSummary[port].kind[slot] & SAVE_FLAG_REPLAY) {
        func_801B2608("Replay", textId + 2);
    } else {
        func_801B2608("　", textId + 2);
    }
#endif
}

#if VERSION >= VER_USPROTO
void PrintFileSelectPlaceName(s32 port, s32 slot, s32 y) {
#if REGION != REGION_JP
    volatile u32 pad; // !FAKE:

    s32 stage = g_SaveSummary[port].stage[slot];
#ifdef PLATFORM_PSYZ
    const u8* zone = (const u8*)Lang_Zone(stage);
    s32 row;
    // The summary has 14 cells per line and room for three serif lines.
    for (row = 0; zone && *zone != 0xFF && row < 3; row++) {
        s32 len, space = 0;
        for (len = 0; len < 14 && zone[len] != 0xFF; len++) {
            if (zone[len] == CH(' ')) {
                space = len;
            }
        }
        if (zone[len] != 0xFF && zone[len] != CH(' ') && space > 0) {
            len = space;
        }
        DrawSelectSerif(zone, len, 0xA0, y + row * 10, 0xDC);
        zone += len;
        while (*zone == CH(' ')) {
            zone++;
        }
    }
    if (zone) {
        return;
    }
    // a save of a fuller install: the inverted Saturn stages are past the table
    if (stage < 0 || stage >= LEN(stage_names)) {
        stage = LEN(stage_names) - 1;
    }
#endif
    // SEL_AREA (table 12) rows: 2 * stage + line
    DrawLocalizedHint(
        (u8*)LANG_ROW(12, stage * 2, (const char*)stage_names[stage].line1),
        0xA0, y, 1);
    DrawLocalizedHint(
        (u8*)LANG_ROW(12, stage * 2 + 1, (const char*)stage_names[stage].line2),
        0xA0, y + 8, 1);
#endif
}
#endif

void DrawYesNo(void) {
#if REGION == REGION_JP
    DrawString12x16(STR_YES, 0x30, 0xC0, 1);
    DrawString12x16(STR_NO, 0x30, 0xD0, 1);
#else
    DrawHint8x8(STR_YES, 0x34, 0xC4, 1);
    DrawHint8x8(STR_NO, 0x34, 0xD4, 1);
#endif
}

#if VERSION >= VER_US
void DrawNoYes(void) {
    DrawHint8x8(STR_NO, 0x34, 0xC4, 1);
    DrawHint8x8(STR_YES, 0x34, 0xD4, 1);
}
#endif

void DrawNavigationTips(NavigationTips mode) {
    Primitive* prim;

#if REGION == REGION_JP
    func_801ACBE4(GFX_UNK_6, 0);
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_6][0]];
    switch (mode) {
    case Tips_Generic:
        SetTexturedPrimRect(prim, 0x20, 0xB0, 0x10, 0x30, 0xA0, 0x50);
        break;
    case Tips_Input:
        SetTexturedPrimRect(prim, 0x120, 0x20, 0x10, 0x40, 0xA0, 0x50);
        break;
    case Tips_YesNo:
        SetTexturedPrimRect(prim, 0x20, 0xC0, 0x10, 0x20, 0xA0, 0x60);
        DrawYesNo();
        break;
    case Tips_Confirm:
        SetTexturedPrimRect(prim, 0x20, 0xC0, 0x10, 0x10, 0xA0, 0x60);
        DrawString12x16(STR_CONFIRM, 0x30, 0xC0, 1);
        break;
    case Tips_MenuNavigation:
        SetTexturedPrimRect(prim, 0x20, 0xB8, 0x10, 0x20, 0xA0, 0x50);
        break;
    }
#else

    func_801ACBE4(GFX_UNK_6, 8);
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_6][0]];

    switch (mode) {
    case Tips_Generic:
#ifdef PLATFORM_PSYZ
        // the file list: its labels start at 0x24 (func_801ADF94), so that
        // long ones end before the save box; the marks stay left of them
#define TIPS_GENERIC_X 0x10
#else
#define TIPS_GENERIC_X 0x20
#endif
        SetPrimRect(prim, TIPS_GENERIC_X, 0xB0, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
        prim = prim->next;
        SetPrimRect(prim, TIPS_GENERIC_X, 0xC0, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
        prim = prim->next;
        SetPrimRect(prim, TIPS_GENERIC_X, 0xD0, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
        break;

    case Tips_Input:
        SetPrimRect(prim, 0x120, 0x20, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
        prim = prim->next;
        SetPrimRect(prim, 0x120, 0x30, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
        prim = prim->next;
        SetPrimRect(prim, 0x120, 0x40, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
        prim = prim->next;
        SetPrimRect(prim, 0x120, 0x50, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
        break;

    case Tips_YesNo:
#if VERSION >= VER_US
    case Tips_NoYes:
#endif
        prim = prim->next;
        SetPrimRect(prim, 0x20, 0xC0, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
        prim = prim->next;
        SetPrimRect(prim, 0x20, 0xD0, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
#if VERSION >= VER_US
        if (mode == Tips_YesNo) {
            DrawYesNo();
        } else {
            DrawNoYes();
        }
#else
        DrawYesNo();
#endif
        break;

    case Tips_Confirm:
        prim = prim->next;
        SetPrimRect(prim, 0x20, 0xC0, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
        DrawHint8x8(STR_CONFIRM, 0x34, 0xC4, 1);
        break;

#ifdef PLATFORM_PSYZ
    case Tips_ConfirmBack: // Confirm and Back: the Yes and No marks
        prim = prim->next;
        SetPrimRect(prim, 0x20, 0xC0, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
        prim = prim->next;
        SetPrimRect(prim, 0x20, 0xD0, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
        DrawHint8x8(STR_CONFIRM, 0x34, 0xC4, 1);
        DrawHint8x8(STR_BACK, 0x34, 0xD4, 1);
        break;
#endif

    case Tips_MenuNavigation:
#ifdef PLATFORM_PSYZ
        // PC: select, decide and back, in the rows of the other screens
        SetPrimRect(prim, 0x20, 0xB0, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
        prim = prim->next;
        SetPrimRect(prim, 0x20, 0xC0, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
        prim = prim->next; // the mark of Back (Tips_ConfirmBack)
        SetPrimRect(prim, 0x20, 0xD0, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
        DrawHint8x8(STR_BACK, 0x34, 0xD4, 1);
#else
        SetPrimRect(prim, 0x20, 0xB8, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
        prim = prim->next;
        SetPrimRect(prim, 0x20, 0xC8, 0x10, 0x10);
        prim->drawMode = DRAW_DEFAULT;
#endif
        break;
    }
#endif
}

void func_801AD490(void) {
    Primitive* prim;
    s32 i;

    DrawNavigationTips(Tips_MenuNavigation);
#if REGION == REGION_JP
    DrawString12x16(STR_SELECT, 0x30, 0xB8, 1);
    DrawString12x16(STR_DECIDE, 0x30, 0xC8, 1);
#elif defined(PLATFORM_PSYZ)
    DrawHint8x8(STR_SELECT, 0x34, 0xB4, 1);
    DrawHint8x8(STR_DECIDE, 0x34, 0xC4, 1);
#else
    DrawHint8x8(STR_SELECT, 0x34, 0xBC, 1);
    DrawHint8x8(STR_DECIDE, 0x34, 0xCC, 1);
#endif
    DrawString16x16("select", 0xF0, 0x20, 1);
    DrawString16x16("your", 0x100, 0x30, 1);
    DrawString16x16("destiny", 0xE8, 0x40, 1);

#ifdef PLATFORM_PSYZ
    // An HD label is found by its clut (0x200) only, so the 0x203 of the
    // chosen label showed the 1x picture: with an HD file the label keeps
    // 0x200 and takes the colour of 0x203 / 0x200 (sum of colours 1..12, per
    // channel, read each frame: 0x203 may change) as its vertex colour.
    {
        u16 pal[2][16];
        RECT rc = {0, 0, 16, 1};
        s32 sum[2][3], tint[3], c, j, k, tw, th;

        for (k = 0; k < 2; k++) {
            c = g_ClutIds[k ? 0x203 : 0x200];
            rc.x = (c & 0x3F) << 4;
            rc.y = c >> 6;
            StoreImage(&rc, (u_long*)pal[k]);
        }
        DrawSync(0);
        for (k = 0; k < 2; k++) {
            sum[k][0] = sum[k][1] = sum[k][2] = 0;
            for (j = 1; j <= 12; j++) {
                sum[k][0] += pal[k][j] & 0x1F;
                sum[k][1] += (pal[k][j] >> 5) & 0x1F;
                sum[k][2] += (pal[k][j] >> 10) & 0x1F;
            }
        }
        for (k = 0; k < 3; k++) {
            tint[k] = sum[0][k] ? MIN(0xFF, 0x80 * sum[1][k] / sum[0][k]) : 0x80;
        }
        for (i = 0; i < NUM_MENU_OPTIONS; i++) {
            prim = &g_PrimBuf[D_801BAF18[i + 1][0]];
            if (!Psyz_HdTexSize(768 + g_MenuHeadGfxU[i] / 4, g_MenuHeadGfxV[i],
                                32, 32, 4, &tw, &th)) {
                prim->clut = i == g_MainMenuCursor ? 0x203 : 0x200;
                c = 0x80;
                prim->r0 = prim->r1 = prim->r2 = prim->r3 = c;
                prim->g0 = prim->g1 = prim->g2 = prim->g3 = c;
                prim->b0 = prim->b1 = prim->b2 = prim->b3 = c;
                continue;
            }
            prim->clut = 0x200;
            k = i == g_MainMenuCursor;
            prim->r0 = prim->r1 = prim->r2 = prim->r3 = k ? tint[0] : 0x80;
            prim->g0 = prim->g1 = prim->g2 = prim->g3 = k ? tint[1] : 0x80;
            prim->b0 = prim->b1 = prim->b2 = prim->b3 = k ? tint[2] : 0x80;
        }
        return;
    }
#endif
    for (i = 0; i < NUM_MENU_OPTIONS; i++) {
        prim = &g_PrimBuf[D_801BAF18[i + 1][0]];
        if (i == g_MainMenuCursor) {
            prim->clut = 0x203;
        } else {
            prim->clut = 0x200;
        }
    }
}

const char* D_80180454[] = {
#if REGION == REGION_JP
    "−＊＊＊＊＊−",     "−ゲームを始める−", "−名前を変える−",
    "−ファイルを写す−", "−ファイルを消す−",
#else
    "−＊＊＊＊＊−",  "− New Game −",   "− Change Name −",
    "− Copy File −", "− Erase File −",
#endif
};

void func_801AD590(void) {
    if (g_pads[0].tapped & (PAD_RIGHT | PAD_DOWN)) {
        g_api.PlaySfx(SFX_UI_MP_FULL); // MP sfx also used for Main Menu Select
        g_MainMenuCursor++;
        if (g_MainMenuCursor == 5) {
            g_MainMenuCursor = 1;
        }
    }
    if (g_pads[0].tapped & (PAD_LEFT | PAD_UP)) {
        g_api.PlaySfx(SFX_UI_MP_FULL);
        g_MainMenuCursor--;
        if (g_MainMenuCursor == 0) {
            g_MainMenuCursor = 4;
        }
    }
#if REGION == REGION_JP
    func_801B25D4(D_80180454[g_MainMenuCursor], 9);
#else
    func_801B2608(D_80180454[g_MainMenuCursor], 9);
#endif
}

static char* D_80180468 = "richter ";

#ifdef PLATFORM_PSYZ
static s32 s_SelNamePlayer; // the retail pick: Alucard, or Richter by name
#endif
void func_801AD66C(void) {
    s32 i;
    s32 nSpaces;
    char* strPtr;

    // check if the name only contain spaces
    nSpaces = 0;
    for (i = 0; i < 8; i++) {
        g_Status.saveName[i] = g_InputSaveName[i];
        if (g_InputSaveName[i] == ' ') {
            nSpaces++;
        }
    }

    // if it only contain spaces, set a default name
    if (nSpaces == 8) {
        strcpy(g_Status.saveName, "alucard ");
    }

    g_Status.saveName[8] = 0;
    g_Status.saveName[9] = 0;

    // check if the name is Richter
    strPtr = D_80180468;
    for (i = 0; i < 8; i++) {
        if (g_Status.saveName[i] != *strPtr++) {
            break;
        }
    }

    if (g_GameClearFlag != SAVE_FLAG_NORMAL) {
        g_GameClearFlag = SAVE_FLAG_REPLAY;
    }

    // play as Richter only if the game was previously cleared
    if (i == 8 && g_GameClearFlag != SAVE_FLAG_NORMAL) {
        g_PlayableCharacter = PLAYER_RICHTER;
    } else {
        g_PlayableCharacter = PLAYER_ALUCARD;
    }
#ifdef PLATFORM_PSYZ
    // charsel.h: the Player select cursor starts on the retail name choice.
    s_SelNamePlayer = g_PlayableCharacter;
#endif
}

void func_801AD78C(void) {
    Primitive* prim;

#if REGION == REGION_JP
    DrawString12x16(STR_SELECT, 0x130, 0x20, 1);
    DrawString12x16(STR_INPUT, 0x130, 0x30, 1);
    DrawString12x16(STR_CANCEL, 0x130, 0x40, 1);
    DrawString12x16(STR_DECIDE, 0x130, 0x50, 1);
#else
    DrawLocalizedHint(STR_SELECT, 0x134, 0x24, 1);
    DrawLocalizedHint(STR_INPUT, 0x134, 0x34, 1);
    DrawLocalizedHint((u8*)LANG_NAME_DELETE(STR_CANCEL), 0x134, 0x44, 1);
    DrawLocalizedHint(STR_DECIDE, 0x134, 0x54, 1);
#endif
    DrawString16x16("a b c d e f g h", 0x48, 0x70, 1);
    DrawString16x16("i j k l m n o p", 0x48, 0x88, 1);
    DrawString16x16("q r s t u v w x", 0x48, 0xA0, 1);
    DrawString16x16("y z & ! - . '  ", 0x48, 0xB8, 1);
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_8][0]];
    SetTexturedPrimRect(
        prim, g_InputCursorPos * 0x10 + 0x80, 0x48, 0xF, 0xF, 0xF0, 0xF0);
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_10][0]];
    SetTexturedPrimRect(prim, (D_801BC3E0 & 7) * 0x20 + 0x40,
                        (D_801BC3E0 & 0x18) * 3 + 0x68, 0x20, 0x20, 0, 0x48);
    if (g_Timer & 8) {
        func_801ACBE4(GFX_UNK_8, 0);
    } else {
        func_801ACBE4(GFX_UNK_8, 8);
    }
    DrawString16x16(g_InputSaveName, 0x80, 0x48, 1);
}

void UpdateNameEntry(void) {
    if (g_pads[0].repeat & PAD_RIGHT) {
        g_api.PlaySfx(SFX_UI_MOVE);
        D_801BC3E0 = (D_801BC3E0 & 0x18) | ((D_801BC3E0 + 1) & 7);
    }

    if (g_pads[0].repeat & PAD_DOWN) {
        g_api.PlaySfx(SFX_UI_MOVE);
        D_801BC3E0 = ((D_801BC3E0 + 8) & 0x18) | (D_801BC3E0 & 7);
    }

    if (g_pads[0].repeat & PAD_LEFT) {
        g_api.PlaySfx(SFX_UI_MOVE);
        D_801BC3E0 = (D_801BC3E0 & 0x18) | ((D_801BC3E0 - 1) & 7);
    }

    if (g_pads[0].repeat & PAD_UP) {
        g_api.PlaySfx(SFX_UI_MOVE);
        D_801BC3E0 = ((D_801BC3E0 - 8) & 0x18) | (D_801BC3E0 & 7);
    }

    if (g_pads[0].tapped & (PAD_R1 | PAD_R2)) {
        g_api.PlaySfx(SFX_UI_MP_FULL);
        g_InputCursorPos++;
        if (g_InputCursorPos == 8) {
            g_InputCursorPos = 0;
        }
    }

    if (g_pads[0].tapped & (PAD_L1 | PAD_L2)) {
        g_api.PlaySfx(SFX_UI_MP_FULL);
        g_InputCursorPos--;
        if (g_InputCursorPos == -1) {
            g_InputCursorPos = 7;
        }
    }

    if (g_pads[0].tapped & PAD_MENU_CONFIRM) { // Input Character
        g_api.PlaySfx(SFX_UI_NAME_ENTRY);
        g_InputSaveName[g_InputCursorPos] = g_AsciiSet[D_801BC3E0];
        g_InputCursorPos++;
        if (g_InputCursorPos == 8) {
            g_InputCursorPos = 0;
        }
    }

    if (g_pads[0].tapped & PAD_MENU_BACK) { // Backspace
        g_InputCursorPos--;
        if (g_InputCursorPos == -1) {
            g_InputCursorPos = 7;
        }
        g_InputSaveName[g_InputCursorPos] = ' ';
    }
}

void UpdateFileSelect(void) {
    if (g_SaveSummary[0].padding >= 0 || g_SaveSummary[1].padding >= 0) {
        if (g_pads[0].repeat & PAD_RIGHT) { // move selector to the right
            g_api.PlaySfx(SFX_UI_MOVE);
            g_MemCardSelectorX = (g_MemCardSelectorX + 1) % 6;
        }

        if (g_pads[0].repeat & PAD_DOWN) { // move selector down
            g_api.PlaySfx(SFX_UI_MOVE);
            g_MemCardSelectorY = (g_MemCardSelectorY + 4) % 5;
        }

        if (g_pads[0].repeat & PAD_LEFT) { // move selector to the left
            g_api.PlaySfx(SFX_UI_MOVE);
            g_MemCardSelectorX = (g_MemCardSelectorX + 5) % 6;
        }

        if (g_pads[0].repeat & PAD_UP) { // move selector up
            g_api.PlaySfx(SFX_UI_MOVE);
            g_MemCardSelectorY = (g_MemCardSelectorY + 1) % 5;
        }

        if (g_SaveSummary[0].padding > 0 && g_SaveSummary[1].padding > 0 &&
            (g_pads[0].tapped & (PAD_L2 + PAD_R2 + PAD_L1 + PAD_R1))) {
            g_api.PlaySfx(SFX_UI_MP_FULL);
            g_MemCardSelectorX = (g_MemCardSelectorX + 3) % 6;
        }

        if (g_SaveSummary[0].padding < 0) {
            g_MemCardSelectorX = (g_MemCardSelectorX % 3) + 3;
        }

        if (g_SaveSummary[1].padding < 0) {
            g_MemCardSelectorX = g_MemCardSelectorX % 3;
        }

        D_801D6B04 = (g_MemCardSelectorX % 3) + (g_MemCardSelectorY * 3) +
                     (g_MemCardSelectorX / 3) * 0xF;
    }
}

#ifdef PLATFORM_PSYZ
// set on Load from the main menu; name entry and load errors keep the cursor
static s32 s_CursorToNewest;

// The cursor goes to the file with the latest save or load; the last one wins
// a tie (same minute). No date and no load: it stays.
static void CursorToNewestSave(void) {
    const s32 last = SaveLast_Get();
    long long best = 0;
    s32 i, at = -1;

    for (i = 0; i < 2 * 15; i++) {
        const s32 port = i / 15, cell = i % 15;
        long long key = g_SaveKey[port][cell];
        if (g_SaveSummary[port].padding <= 0 ||
            g_SaveSummary[port].icon[cell] < 0) {
            continue;
        }
        if (key > best || (key && key == best &&
                           port * 15 + g_SaveSummary[port].slot[cell] == last)) {
            best = key;
            at = i;
        }
    }
    if (at >= 0) {
        g_MemCardSelectorX = at / 15 * 3 + at % 15 % 3;
        g_MemCardSelectorY = at % 15 / 3;
        D_801D6B04 = at;
    }
}

// ascii as menu cells
static void SummaryCells(u8* out, const char* a) {
    s32 n;
    for (n = 0; a[n] && n < 23; n++) {
        out[n] = CH(a[n]);
    }
    out[n] = 0xFF;
}

static s32 CellCount(const u8* str) {
    s32 n = 0;
    while (str[n] != 0xFF) {
        n++;
    }
    return n;
}

static void SummaryText(const u8* str, s32 x, s32 y) {
    DrawSelectSerif(str, CellCount(str), x, y, 0xDC);
}

static void SummaryAscii(const char* a, s32 x, s32 y) {
    u8 cells[24];
    SummaryCells(cells, a);
    SummaryText(cells, x, y);
}

// a port word (tools/lang/*_port.json), or its English text
static const u8* SummaryWord(s32 id, const char* en, u8* buf) {
    const char* w = g_Lang ? Lang_Port(id) : NULL;
    if (w) {
        return (const u8*)w;
    }
    SummaryCells(buf, en);
    return buf;
}

// wraps at 12 cells; returns the y under the last row
static s32 SummaryWrap(const u8* str, s32 x, s32 y) {
    while (*str != 0xFF) {
        s32 len, space = 0;
        for (len = 0; len < 12 && str[len] != 0xFF; len++) {
            if (str[len] == CH(' ')) {
                space = len;
            }
        }
        if (str[len] != 0xFF && str[len] != CH(' ') && space > 0) {
            len = space;
        }
        DrawSelectSerif(str, len, x, y, 0xDC);
        y += 12;
        str += len;
        while (*str == CH(' ')) {
            str++;
        }
    }
    return y;
}

// Take one line, preferring to break at a space.
static s32 SmallLineLength(const u8* str, s32 cols) {
    s32 n, space = 0;
    for (n = 0; n < cols && str[n] != 0xFF; n++) {
        if (str[n] == CH(' ')) {
            space = n;
        }
    }
    if (str[n] != 0xFF && str[n] != CH(' ') && space) {
        return space;
    }
    return n;
}

static const u8* SmallNextLine(const u8* str, s32 n) {
    str += n;
    while (*str == CH(' ')) {
        str++;
    }
    return str;
}

static void SmallNumber(const u8* label, const char* value, s32 x, s32 y,
                        s32 cells) {
    s32 len = CellCount(label);
    SummaryText(label, x, y);
    u8 buf[24];
    SummaryCells(buf, value);
    DrawSelectSerif(buf, MIN(CellCount(buf), cells),
                    x + len * SMALL_SAVE_CELL_W + 2, y, 0xDC);
}

static void DrawSmallSave(s32 port, s32 slot, s32 top) {
    const s32 left = SMALL_SAVE_X + SMALL_SAVE_LEFT;
    const s32 right = SMALL_SAVE_X + SMALL_SAVE_W - SMALL_SAVE_RIGHT;
    const s32 character = g_SaveSummary[port].character[slot];
    const bool maria =
        character == PLAYER_MARIA || character == PLAYER_MARIA_SATURN;
    const u8* mark = NULL;
    const u8* zone;
    const u8* label;
    u8 buf[24], markBuf[24];
    char value[24];
    s32 i, n, stage = g_SaveSummary[port].stage[slot];
    s32 map;
    s32 y = top + SMALL_SAVE_FIRST_ROW;

    label = SummaryWord(657, "Name", buf);
    SummaryText(label, left, y);
    s32 nameX = left + CellCount(label) * SMALL_SAVE_CELL_W + 1;
    for (i = 0; i < 8 && g_SaveSummary[port].name[slot][i]; i++) {
        char c = g_SaveSummary[port].name[slot][i];
        value[i] = c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
    }
    while (i > 0 && value[i - 1] == ' ') {
        i--;
    }
    value[i] = 0;
    if (character == PLAYER_RICHTER && !strcmp(value, "RICHTER")) {
        SummaryText(SummaryWord(45, "RICHTER", buf), nameX, y);
    } else if (maria && !strcmp(value, "MARIA")) {
        SummaryText(SummaryWord(46, "MARIA", buf), nameX, y);
    } else {
        SummaryAscii(value, nameX, y);
    }

    if (g_SaveSummary[port].kind[slot] & SAVE_FLAG_CLEAR) {
        mark = SummaryWord(662, "Clear", markBuf);
    } else if (g_SaveSummary[port].kind[slot] & SAVE_FLAG_REPLAY) {
        mark = SummaryWord(661, "Replay", markBuf);
    }
    if (mark) {
        // The name uses the rest of the first row. Put long single-word
        // marks on row two, where only the character and cheat mark share it.
        n = SmallLineLength(mark, SMALL_SAVE_MARK_CELLS);
        if (*SmallNextLine(mark, n) != 0xFF) {
            DrawSelectSerif(mark, n, right - n * SMALL_SAVE_CELL_W, y, 0xDC);
            mark = SmallNextLine(mark, n);
        }
    }

    y += SMALL_SAVE_ROW_H;
    if (character == PLAYER_RICHTER) {
        SummaryText(SummaryWord(45, "Richter", buf), left, y);
    } else if (maria) {
        SummaryText(SummaryWord(46, "Maria", buf), left, y);
    }
    if (g_SaveCheat[port][slot]) {
        DrawCheatMark(left + 8 * SMALL_SAVE_CELL_W, y);
    }
    if (mark) {
        n = MIN(CellCount(mark), SMALL_SAVE_MARK_CELLS);
        DrawSelectSerif(mark, n, right - n * SMALL_SAVE_CELL_W, y, 0xDC);
    }

    y += SMALL_SAVE_ROW_H;
    SummaryText(SummaryWord(658, "Place", buf), left, y);
    const s32 zoneX = left + SMALL_SAVE_ZONE_COL * SMALL_SAVE_CELL_W;
    zone = (const u8*)Lang_Zone(stage);
    if (zone) {
        n = SmallLineLength(zone, SMALL_SAVE_ZONE_CELLS);
        DrawSelectSerif(zone, n, zoneX, y, 0xDC);
        zone = SmallNextLine(zone, n);
        DrawSelectSerif(zone, MIN(CellCount(zone), SMALL_SAVE_TEXT_CELLS),
                        left, y + SMALL_SAVE_ROW_H, 0xDC);
    } else {
        if (stage < 0 || stage >= LEN(stage_names)) {
            stage = LEN(stage_names) - 1;
        }
        for (i = 0; i < 2; i++) {
            zone = (const u8*)LANG_ROW(12, stage * 2 + i,
                                     (const char*)(i ? stage_names[stage].line2
                                                     : stage_names[stage].line1));
            if (zone) {
                s32 cols = i ? SMALL_SAVE_TEXT_CELLS : SMALL_SAVE_ZONE_CELLS;
                DrawSelectSerif(zone, MIN(CellCount(zone), cols),
                                i ? left : zoneX, y + i * SMALL_SAVE_ROW_H, 0xDC);
            }
        }
    }

    y += 2 * SMALL_SAVE_ROW_H;
    snprintf(value, sizeof(value), "%d", (int)g_SaveSummary[port].level[slot]);
    SmallNumber(SummaryWord(663, "Level", buf), value, left, y, 3);
    map = g_SaveSummary[port].nRoomsExplored[slot] * 1000 / 942;
    snprintf(value, sizeof(value), "%d.%d%%", (int)(map / 10), (int)(map % 10));
    SmallNumber(SummaryWord(660, "Map", buf), value,
                left + SMALL_SAVE_MAP_COL * SMALL_SAVE_CELL_W, y, 6);

    y += SMALL_SAVE_ROW_H;
    snprintf(value, sizeof(value), "%d:%02d:%02d",
             (int)g_SaveSummary[port].playHours[slot],
             (int)g_SaveSummary[port].playMinutes[slot],
             (int)g_SaveSummary[port].playSeconds[slot]);
    SmallNumber(SummaryWord(659, "Time", buf), value, left, y, 8);

    y += SMALL_SAVE_ROW_H;
    snprintf(value, sizeof(value), "%d", (int)g_SaveSummary[port].gold[slot]);
    SmallNumber(SummaryWord(664, "Gold", buf), value, left, y, 8);
}

static void DrawSaveDetails(s32 port, s32 slot) {
    const s32 lx = 0x7A + SAVE_DX, vx = 0xB2 + SAVE_DX, cx = 0xC0 + SAVE_DX;
    const s32 character = g_SaveSummary[port].character[slot];
    const bool maria =
        character == PLAYER_MARIA || character == PLAYER_MARIA_SATURN;
    const u8* mark = NULL;
    const u8* zone;
    s32 y = SAVE_TALL_Y + 12;
    s32 i, map, stage, placeY, nameY;
    u8 buf[24];
    char text[24];

    SummaryText(SummaryWord(657, "Name", buf), lx, y);
    for (i = 0; i < 8; i++) {
        const char c = g_SaveSummary[port].name[slot][i];
        if (!c) {
            break;
        }
        text[i] = c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
    }
    for (; i > 0 && text[i - 1] == ' '; i--) {
    }
    text[i] = 0;
    if (character == PLAYER_RICHTER && !strcmp(text, "RICHTER")) {
        SummaryText(SummaryWord(45, "RICHTER", buf), vx, y);
    } else if (maria && !strcmp(text, "MARIA")) {
        SummaryText(SummaryWord(46, "MARIA", buf), vx, y);
    } else {
        SummaryAscii(text, vx, y);
    }
    y += 10; // the name row is 2 px lower, the rest stays

    SummaryText(SummaryWord(658, "Place", buf), lx, y);
    placeY = y;
    stage =g_SaveSummary[port].stage[slot];
    zone = (const u8*)Lang_Zone(stage);
    if (zone) {
        y = SummaryWrap(zone, vx, y);
    } else {
        // a save of a fuller install: inverted Saturn stages are past it
        if (stage < 0 || stage >= LEN(stage_names)) {
            stage = LEN(stage_names) - 1;
        }
        y = SummaryWrap((const u8*)LANG_ROW(12, stage * 2,
                                            (const char*)stage_names[stage].line1),
                        vx, y);
        y = SummaryWrap((const u8*)LANG_ROW(12, stage * 2 + 1,
                                            (const char*)stage_names[stage].line2),
                        vx, y);
    }

    if (y == placeY) { // a stage the PS1 table has no name for
        y += 12;
    }

    if (g_SaveSummary[port].kind[slot] & SAVE_FLAG_CLEAR) {
        mark = SummaryWord(662, "Clear", buf);
    } else if (g_SaveSummary[port].kind[slot] & SAVE_FLAG_REPLAY) {
        mark = SummaryWord(661, "Replay", buf);
    }
    if (mark) { // gold, with the fade of the screen
        const s32 v = SelectSerifColor(0xDC) & 0xFF;
        const u32 rgb = (v << 16) | ((v * 7 / 8) << 8) | (v / 2);
        const s32 n = CellCount(mark);
        for (i = 0; i < n; i++) {
            if (Lang_MenuCellAny(mark[i])) {
                PortMenu_Cell(cx - n * 4 + i * 8, y - 3, mark[i], rgb);
            }
        }
    }

    y = 0x80;
    SummaryText(SummaryWord(663, "Level", buf), lx, y);
    snprintf(text, sizeof(text), "%d", (int)g_SaveSummary[port].level[slot]);
    SummaryAscii(text, vx, y);
    y += 12;
    SummaryText(SummaryWord(664, "Gold", buf), lx, y);
    snprintf(text, sizeof(text), "%d", (int)g_SaveSummary[port].gold[slot]);
    SummaryAscii(text, vx, y);
    y += 12;
    SummaryText(SummaryWord(659, "Time", buf), lx, y);
    snprintf(text, sizeof(text), "%d:%02d:%02d",
             (int)g_SaveSummary[port].playHours[slot],
             (int)g_SaveSummary[port].playMinutes[slot],
             (int)g_SaveSummary[port].playSeconds[slot]);
    SummaryAscii(text, vx, y);
    y += 12;
    SummaryText(SummaryWord(660, "Map", buf), lx, y);
    map = g_SaveSummary[port].nRoomsExplored[slot] * 1000 / 942;
    snprintf(text, sizeof(text), "%d.%d%%", (int)(map / 10), (int)(map % 10));
    SummaryAscii(text, vx, y);
    nameY = 0xC3;
    if (g_SaveDate[port][slot][0]) { // the last activity and its date
        const u8* when = g_SaveLoaded[port][slot]
                             ? SummaryWord(667, "Loaded", buf)
                             : SummaryWord(666, "Saved", buf);
        SummaryText(when, cx - CellCount(when) * 4, 0xB1);
        SummaryAscii(g_SaveDate[port][slot],
                     cx - strlen(g_SaveDate[port][slot]) * 4, 0xBD);
        nameY = 0xC9;
    }
    // whose save this is: a typed name hides it
    mark = maria ? SummaryWord(46, "Maria", buf)
           : character == PLAYER_RICHTER ? SummaryWord(45, "Richter", buf)
                                         : SummaryWord(44, "Alucard", buf);
    SummaryText(mark, cx - CellCount(mark) * 4, nameY);
    if (g_SaveCheat[port][slot]) {
        DrawCheatMark(0x104 + SAVE_DX, SAVE_TALL_Y + 12);
    }
}

// the window of func_801ADF94: tall, or the PS1 rectangle at y
static void SetSaveWindow(bool tall, s32 y) {
    Primitive* prim = &g_PrimBuf[D_801BAF18[GFX_WND_SAVE_SUMMARY][0]];
    s32 i, top = SAVE_TALL_Y;

    if (!tall) {
        SetTexturedPrimRect(prim, SMALL_SAVE_X, y + SMALL_SAVE_Y,
                            SMALL_SAVE_W, SMALL_SAVE_H, 0, 0);
        for (i = 1, prim = prim->next; i < SAVE_PRIMS; i++, prim = prim->next) {
            prim->type = PRIM_GT4;
            SetTexturedPrimRect(prim, 0x68, y + 0x58, 0, 0, 0, 0);
        }
        return;
    }
    SetTexturedPrimRect(
        prim, 0x68 + SAVE_DX, top, 0xB0, SAVE_TOP_H, 0, 0);
    top += SAVE_TOP_H;
    for (i = 0; i < SAVE_MID; i++, top += SAVE_MID_H) {
        prim = prim->next;
        SetTexturedPrimRect(
            prim, 0x68 + SAVE_DX, top, 0xB0, SAVE_MID_H, 0, SAVE_MID_V);
    }
    prim = prim->next;
    SetTexturedPrimRect(
        prim, 0x68 + SAVE_DX, top, 0xB0, SAVE_BOT_H, 0,
        0x50 - SAVE_BOT_H);
    prim = prim->next; // the line under the mark
    prim->type = PRIM_TILE;
    prim->x0 = 0x77 + SAVE_DX;
    prim->y0 = 0x7B;
    prim->u0 = 0x92;
    prim->v0 = 1;
    prim->r0 = 0x40;
    prim->g0 = 0xA0;
    prim->b0 = 0x70;
    prim->priority = 0x12;
}
#endif

void func_801ADF94(s32 flags, s32 yOffset) {
    s32 slot;
    Primitive* prim;
    s32 percLo;
    s32 hideButtons;
    s32 icon;
    s32 x;
    s32 y;
    s32 port;
    s32 saveDescriptorString;
    s32 percHi;
    s32 color;
    s32 tge;
    s32 i;
#ifdef PLATFORM_PSYZ
    bool tall;
#endif

    saveDescriptorString = flags & 0x7F;
    hideButtons = flags & 0x80;
    port = D_801D6B04 / 15;
    slot = D_801D6B04 % 15;
    y = yOffset * 0x38;
#ifdef PLATFORM_PSYZ
    tall =!yOffset && saveDescriptorString > 0 &&
           saveDescriptorString != 3 && g_SaveSummary[port].padding != -3 &&
           g_SaveSummary[port].icon[slot] >= 0;
    SetSaveWindow(tall, y);
    if (tall) {
        func_801ACBE4(GFX_UNK_12, 8);
        func_801ACBE4(GFX_UNK_16, 8);
        DrawSaveDetails(port, slot);
    }
    if (saveDescriptorString > 0 && !tall) {
#else
    prim = &g_PrimBuf[D_801BAF18[GFX_WND_SAVE_SUMMARY][0]];
    SetTexturedPrimRect(prim, 0x68, y + 0x58, 0xB0, 0x50, 0, 0);
    if (saveDescriptorString > 0) {
#endif
        if (g_SaveSummary[port].padding == -3 || saveDescriptorString == 3) {
            func_801ACBE4(GFX_UNK_12, 8);
            func_801ACBE4(GFX_UNK_16, 8);
            DrawString16x16("new game", 128, 120 + y, 1);
        } else {
            icon = g_SaveSummary[port].icon[slot];
            if (icon >= 0) {
#ifdef PLATFORM_PSYZ
                func_801ACBE4(GFX_UNK_12, 8);
                func_801ACBE4(GFX_UNK_16, 8);
                DrawSmallSave(port, slot, y + SMALL_SAVE_Y);
#else
                func_801AC084(0xC, y);
                func_801ACBE4(GFX_UNK_12, 0);
                func_801ACBE4(GFX_UNK_16, 0);
                prim = &g_PrimBuf[D_801BAF18[GFX_UNK_16][0]];
                prim->y0 = y + 0x60;
                func_801ACFBC(port, slot, 6);
#ifdef PLATFORM_PSYZ
                if (g_SaveCheat[port][slot]) {
                    DrawCheatMark(0xFA, y + 0x62);
                }
#endif
#if VERSION >= VER_USPROTO
                PrintFileSelectPlaceName(port, slot, y + 0x70);
#endif
                DrawNumber8x8(g_SaveSummary[port].level[slot], 0x94,
                              SAVE_STAT_Y(y + 0x90, -1), 1);
                DrawNumber8x8(g_SaveSummary[port].playHours[slot], 0xC8,
                              SAVE_STAT_Y(y + 0x90, -1), 1);
                DrawTwoDigitsNumber8x8(g_SaveSummary[port].playMinutes[slot],
                                       0xE0, SAVE_STAT_Y(y + 0x90, -1), 1);
                DrawTwoDigitsNumber8x8(g_SaveSummary[port].playSeconds[slot],
                                       0xF8, SAVE_STAT_Y(y + 0x90, -1), 1);
                DrawNumber8x8(g_SaveSummary[port].gold[slot], 0xB4,
                              SAVE_STAT_Y(y + 0x98, 1), 1);
                percHi = g_SaveSummary[port].nRoomsExplored[slot];
                percHi = (percHi * 1000) / 942;
                percLo = percHi % 10;
                percHi = percHi / 10;
                DrawNumber8x8(percHi, 0xE8, SAVE_STAT_Y(y + 0x98, 1), 1);
                DrawGlyph(0xF0, SAVE_STAT_Y(y + 0x9C, 1), 8, 4, 0xE0, 0x8C,
                          0x200, 0xC, 1, 0x80);
                DrawNumber8x8(percLo, 0xF8, SAVE_STAT_Y(y + 0x98, 1), 1);
#endif
            } else {
                func_801ACBE4(GFX_UNK_12, 8);
                func_801ACBE4(GFX_UNK_16, 8);
                if (icon == -2) {
                    DrawString16x16("used", 0xA0, y + 0x78, 1);
                } else if (saveDescriptorString == 2) {
                    DrawString16x16("no data", 0x88, y + 0x78, 1);
                } else {
                    DrawString16x16("new game", 0x80, y + 0x78, 1);
                }
            }
        }
    }

    if (!hideButtons) {
#if REGION == REGION_JP
        DrawString12x16(STR_SELECT, 0x30, 0xB0, 1);
        DrawString12x16(STR_DECIDE, 0x30, 0xC0, 1);
        DrawString12x16(STR_CANCEL, 0x30, 0xD0, 1);
#else
#ifdef PLATFORM_PSYZ
        // Localized hints (e.g. "Decidir") can be wider than six cells.
        DrawHint8x8(STR_SELECT, 0x24, 0xB4, 1);
        DrawHint8x8(STR_DECIDE, 0x24, 0xC4, 1);
        DrawHint8x8(STR_CANCEL, 0x24, 0xD4, 1);
#else
        DrawHint8x8(STR_SELECT, 0x34, 0xB4, 1);
        DrawHint8x8(STR_DECIDE, 0x34, 0xC4, 1);
        DrawHint8x8(STR_CANCEL, 0x34, 0xD4, 1);
#endif
#endif
    }

    for (port = 0; port < PORT_COUNT; port++) {
        switch (g_SaveSummary[port].padding) {
        case -1:
            DrawString16x16("no", (port * 0x100) + 0x30, 0x58, 1);
            DrawString16x16("card", (port * 0x100) + 0x20, 0x68, 1);
            break;
        case -2:
#if IS_VER_INTL
            DrawLocalizedHint(STR_NOTFOR, (port * 0x100) + 0x1E, 0x6C, 1);
#ifdef PLATFORM_PSYZ
            DrawLocalizedHint(
                STR_MATTED, (port * 0x100) + 0x1E, g_Lang ? 0x77 : 0x74, 1);
#else
            DrawString8x8(STR_MATTED, (port * 0x100) + 0x1E, 0x74, 1);
#endif
#elif REGION == REGION_JP
            DrawString12x16(STR_NOTFOR, (port * 0x100) + 0x28, 0x68, 1);
#else
            DrawLocalizedHint(STR_NOTFOR, (port * 0x100) + 0x2C, 0x6C, 1);
#endif
            break;
        case -3:
#if REGION == REGION_JP
            DrawString12x16(STR_ERROR, (port * 0x100) + 0x32, 0x68, 1);
#else
            DrawLocalizedHint(STR_ERROR, (port * 0x100) + 0x36, 0x6C, 1);
#endif
            break;
        default:
            for (i = 0; i < BLOCK_PER_CARD; i++) {
                icon = g_SaveSummary[port].icon[i];
                x = 0x20 + (i % 3) * 0x18 + port * 0x100;
                y = 0x90 - (i / 3) * 0x10;
                if (((i % 3) + port * 3 == g_MemCardSelectorX) &&
                    saveDescriptorString != 3 &&
                    ((i / 3) == g_MemCardSelectorY) &&
                    saveDescriptorString > 0 && !D_801BAF10) {
                    tge = 0;

                    if (g_Timer & 0x10) {
                        color = g_Timer & 0xF;
                    } else {
                        color = 0xF - (g_Timer & 0xF);
                    }
                    color = color * 8 + 0x80;
                } else {
                    tge = 0;
                    color = 0x40;
                }
                if (icon == -2) {
                    DrawGlyph(
                        x, y, 0x10, 0x10, 0x90, 0x80, 0x200, 0xC, tge, color);
                }
                if (icon == -3) {
                    DrawGlyph(
                        x, y, 0x10, 0x10, 0x80, 0x80, 0x200, 0xC, tge, color);
                }
#ifdef PLATFORM_PSYZ
                if (icon >= 0 && g_SaveCheat[port][i]) { // saved with cheats
                    DrawCheatMark(x + 9, y + 8);
                }
#endif
                if (icon >= 0) {
                    DrawGlyph(x, y, 0x10, 0x10, icon * 0x10,
                              (D_801BAF08 % 3) * 0x10, icon + 0x220, 0x16, tge,
                              color);
                }
            }
            break;
        }
    }
}

void func_801AE6D0(void) {
    Primitive* prim;
    s32 port;
    s32 slot;
    s32 percLo;
    s32 percHi;
    s32 icon;

    port = D_801BC3EC / 15;
    slot = D_801BC3EC % 15;
    icon = g_SaveSummary[port].icon[slot];
    func_801ACBE4(GFX_UNK_18, 0x11);
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_18][0]];
#ifdef PLATFORM_PSYZ
    SetTexturedPrimRect(prim, SMALL_SAVE_X, SMALL_COPY_Y,
                        SMALL_SAVE_W, SMALL_SAVE_H, 0, 0);
#endif
    prim = prim->next;
    SetTexturedPrimRect(
        prim, 0xA8, (D_801BAF08 % 3) + 0x7F, 0x30, 0x10, 0xB0, 0x80);
    prim->drawMode = DRAW_DEFAULT;
    func_801ACBE4(GFX_UNK_19, 0);
    func_801ACBE4(GFX_UNK_20, 0);
#ifdef PLATFORM_PSYZ
    func_801ACBE4(GFX_UNK_19, 8);
    func_801ACBE4(GFX_UNK_20, 8);
    DrawSmallSave(port, slot, SMALL_COPY_Y);
#else
    func_801ACFBC(port, slot, 0xA);
#if VERSION >= VER_USPROTO
    PrintFileSelectPlaceName(port, slot, 0x48);
#endif
    DrawNumber8x8(
        g_SaveSummary[port].level[slot], 0x94, SAVE_STAT_Y(0x68, -1), 1);
    DrawNumber8x8(
        g_SaveSummary[port].playHours[slot], 0xC8, SAVE_STAT_Y(0x68, -1), 1);
    DrawTwoDigitsNumber8x8(
        g_SaveSummary[port].playMinutes[slot], 0xE0, SAVE_STAT_Y(0x68, -1), 1);
    DrawTwoDigitsNumber8x8(
        g_SaveSummary[port].playSeconds[slot], 0xF8, SAVE_STAT_Y(0x68, -1), 1);
    DrawNumber8x8(
        g_SaveSummary[port].gold[slot], 0xB4, SAVE_STAT_Y(0x70, 1), 1);
    percHi = g_SaveSummary[port].nRoomsExplored[slot];
    percHi = (percHi * 1000) / 942;
    percLo = percHi % 10;
    percHi = percHi / 10;
    DrawNumber8x8(percHi, 0xE8, SAVE_STAT_Y(0x70, 1), 1);
    DrawGlyph(
        0xF0, SAVE_STAT_Y(0x74, 1), 8, 4, 0xE0, 0x8C, 0x200, 0xC, 1, 0x80);
    DrawNumber8x8(percLo, 0xF8, SAVE_STAT_Y(0x70, 1), 1);
#endif
}

void func_801AE9A8(void) {
    Primitive* prim;
    s32 i;

    MenuHideAllGfx();
    func_801ACBE4(GFX_UNK_0, 0);

    for (i = 1; i < NUM_MENU_OPTIONS; i++) {
        func_801ACBE4(i + 1, 4);
        prim = &g_PrimBuf[D_801BAF18[i + 1][0]];
        SetTexturedPrimRect(prim, (i * 0x40) - 0x20, i * 0x28, 0x7F, 0x1F,
                            g_MenuHeadGfxU[i], g_MenuHeadGfxV[i]);
    }

    DrawNavigationTips(Tips_Generic);
#ifndef PLATFORM_PSYZ
    // 1 px wide outside the JP version: a stray pixel over the hint text
    func_801ACBE4(GFX_UNK_17, 0);
#endif
}

void func_801AEA8C(s32 arg0) {
    Primitive* prim;

    g_InputCursorPos = 0;
    D_801BC3E0 = 0;
    MenuHideAllGfx();
    func_801ACBE4(GFX_UNK_7, 0x11);
    func_801ACBE4(GFX_UNK_8, 0);
    func_801ACBE4(GFX_UNK_9, 0x11);
    func_801ACBE4(GFX_UNK_10, 0);

    if (arg0 == 0) {
        func_801ACBE4(GFX_UNK_1, 0);
        prim = &g_PrimBuf[D_801BAF18[GFX_UNK_1][0]];
        SetPrimRect(prim, 0x18, 0x18, 0x7F, 0x1F);
    } else {
        func_801ACBE4(GFX_FILE_DELETE, 0);
        prim = &g_PrimBuf[D_801BAF18[GFX_FILE_DELETE][0]];
        SetPrimRect(prim, 0x18, 0x18, 0x7F, 0x1F);
    }

    DrawNavigationTips(Tips_Input);
}

void SelectMainMenuOption(MainMenuCursor cursor) {
    Primitive* prim;
    s32 gfxId;

    g_SaveSummary[0].padding = 0;
    g_SaveSummary[1].padding = 0;
    MenuHideAllGfx();
    func_801ACBE4(GFX_WND_SAVE_SUMMARY, 0x11);
    func_801ACBE4(GFX_WND_CARD_1, 0x11);
    func_801ACBE4(GFX_WND_CARD_2, 0x11);
    func_801ACBE4(GFX_UNK_15, 0);

    switch (cursor) {
    case MAIN_MENU_CURSOR_FILE_SELECT:
        gfxId = GFX_FILE_SELECT;
        break;
    case MAIN_MENU_CURSOR_NAME_CHANGE:
        gfxId = GFX_NAME_CHANGE;
        break;
    case MAIN_MENU_CURSOR_FILE_COPY:
        gfxId = GFX_FILE_COPY;
        break;
    case MAIN_MENU_CURSOR_FILE_DELETE:
        gfxId = GFX_FILE_DELETE;
        break;
    }
    func_801ACBE4(gfxId, 0);

    // Relocate the graphics at the top-left of the screen
    prim = &g_PrimBuf[D_801BAF18[gfxId][0]];
    SetPrimRect(prim, 0x10, 0x10, 0x7F, 0x1F);
    prim->clut = 0x200;
}

void func_801AECA0(void) {
    s32 i;
    u8* ptr;

    for (i = 0; i < 0x10; i++) {
        ptr = g_saveIconTexture[i];
        LoadTPage((u_long*)ptr, 0, 0, (i * 4) + 0x180, 0x100, 0x10, 0x30);
    }

    g_api.func_800EA5E4(ANIMSET_OVL(4));
}

static void CheckIfMemcardsCanBeUsed(void) {
    s32 isCard0Full;
    s32 isCard1Full;
    s32 i;

    isCard0Full = true;
    isCard1Full = true;
    for (i = 0; i < BLOCK_PER_CARD; i++) {
        if (g_SaveSummary[0].icon[i] != -2) {
            isCard0Full = false;
        }
        if (g_SaveSummary[1].icon[i] != -2) {
            isCard1Full = false;
        }
    }

    D_801BAF10 = 0;
    if ((g_SaveSummary[0].padding < 0 || isCard0Full) &&
        (g_SaveSummary[1].padding < 0 || isCard1Full)) {
        D_801BAF10 = 1;
    }

    D_801BAF14 = 0;
    for (i = 0; i < BLOCK_PER_CARD; i++) {
        if ((g_SaveSummary[0].padding > 0 && g_SaveSummary[0].icon[i] == -3) ||
            (g_SaveSummary[1].padding > 0 && g_SaveSummary[1].icon[i] == -3)) {
            break;
        }
    }
    if (i == BLOCK_PER_CARD) {
        D_801BAF14 = 1;
    }
}

static void func_801AEE74(void) {
    s32 i;

    for (i = 0; i < BLOCK_PER_CARD; i++) {
        if (g_SaveSummary[0].icon[i] >= 0 || g_SaveSummary[1].icon[i] >= 0) {
            break;
        }
    }

    if (i == BLOCK_PER_CARD) {
        D_801BAF10 = 1;
    }
}

#ifdef PLATFORM_PSYZ
s32 DrawGothicCaption(
    const char* key, s32 cx, s32 cy, s32 maxW, s32 h, u32 rgb, s32 otIdx);
#include "charsel.h"

// The words of the plaques that the uk pack clears (tools/lang/uk/plates.py):
// НОСІЙ (en CARD) over an engraved 1 or 2 on each card window, ІМ'Я (en NAME)
// on the name window, in the gothic letters, between the windows (0x10) and
// the text (0x20).
static void SelPlateCaptions(void) {
    static const u8 gfx[] = {GFX_WND_CARD_1, GFX_WND_CARD_2};
    static const char* digit[] = {"#1", "#2"};
    Primitive* prim;
    s32 i, tw, th;
    // en: the 1x plates keep the stock words, so only the HD window sheets
    // (empty plaques) get them drawn; asked only while a window shows
#define PLATE_WORDS()                                                          \
    (g_Lang || Psyz_HdTexSize(768, 0, 64, 128, 4, &tw, &th))

    for (i = 0; i < 2; i++) {
        prim = &g_PrimBuf[D_801BAF18[gfx[i]][0]];
        if ((prim->drawMode & DRAW_HIDE) || !PLATE_WORDS()) {
            continue;
        }
        // the word first: the later prim of an OT entry is drawn first
        DrawGothicCaption(
            "#card", prim->x0 + 40, prim->y0 + 10, 24, 6, 0x808080, 0x18);
        DrawGothicCaption(
            digit[i], prim->x0 + 40, prim->y0 + 11, 20, 14, 0x402C10, 0x18);
    }
    prim = &g_PrimBuf[D_801BAF18[GFX_UNK_7][0]];
    if (!(prim->drawMode & DRAW_HIDE) && PLATE_WORDS()) {
        DrawGothicCaption(
            "#name", prim->x0 + 80, prim->y0 + 11, 19, 7, 0x808080, 0x18);
    }
#undef PLATE_WORDS
}
#endif

void Update(void) {
    s32 i;
    s32 port;
    s32 slot;
    s32 temp_s1;
    s32 var_s4;

    func_801B1F34();
    switch (g_GameEngineStep) {
#if VERSION >= VER_US
    case Upd_Eng_Init:
        func_801B18F4();
        SetMenuDisplayBuffer();
        g_GameEngineStep--;
        break;
    case Upd_Eng_MenuInit:
#else
    case Upd_Eng_Init:
#endif
        g_api.PlaySfx(MU_PRAYER);
        g_GameTimer = 0;
        D_801BAF08 = 0;
        func_801B2D6C();
#if VERSION < VER_US
        SetMenuDisplayBuffer();
#endif
        g_api.func_800EA5E4(ANIMSET_DRA(0));
        g_api.func_800EA5E4(ANIMSET_OVL(0));
        g_api.func_800EA5E4(ANIMSET_OVL(1));
        g_api.func_800EA5E4(ANIMSET_OVL(2));
        g_api.func_800EA5E4(ANIMSET_OVL(3));
#if VERSION >= VER_USPROTO
        g_api.func_800EA5E4(ANIMSET_OVL(6));
#endif
        SetupFileChoose();
#ifdef PLATFORM_PSYZ
        g_GameEngineStep = Upd_Eng_MenuPrimInit;
        // fall through
    case Upd_Eng_MenuPrimInit:
        if (!InitMainMenuBackgroundAndFadeMask()) {
            return;
        }
        if (!InitMainMenuUI()) {
            g_api.FreePrimitives(D_801BAFC0);
            g_api.FreePrimitives(MainMenuMaskPrimIndex);
            MainMenuMaskPrimIndex = -1;
            if (sel_wings >= 0) {
                g_api.FreePrimitives(sel_wings);
                sel_wings = -1;
            }
            return;
        }
#else
        InitMainMenuBackgroundAndFadeMask();
        InitMainMenuUI();
#endif
        func_801ACF7C();
        func_801AECA0();
        func_801B1F4C(9);
        func_801AD490();
#if defined(PLATFORM_PSYZ)
        g_GameEngineStep = Upd_Eng_MenuFadeIn;
#elif VERSION >= VER_US
        g_GameEngineStep += 2;
#else
        g_GameEngineStep++;
#endif
        break;
    case Upd_Eng_MenuFadeIn:
        func_801AD590();
        func_801AD490();
        if (MainMenuFadeIn()) {
            g_GameEngineStep++;
        }
        break;
    case Upd_Eng_MainMenuIdle:
        func_801AD590();
        func_801AD490();
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            switch (g_MainMenuCursor) {
            case 0:
                g_api.PlaySfx(SFX_UI_CONFIRM);
                g_GameEngineStep = Upd_Eng_0x10;
                break;
            case 1:
                g_api.PlaySfx(SFX_UI_CONFIRM);
#ifdef PLATFORM_PSYZ
                s_CursorToNewest = 1;
#endif
                g_GameEngineStep = Upd_Eng_FileSelect;
                break;
            case 2:
                g_api.PlaySfx(SFX_UI_CONFIRM);
                g_GameEngineStep = Upd_Eng_NameChange;
                break;
            case 3:
                g_api.PlaySfx(SFX_UI_CONFIRM);
                g_GameEngineStep = Upd_Eng_FileCopy;
                break;
            case 4:
                g_api.PlaySfx(SFX_UI_CONFIRM);
                g_GameEngineStep = Upd_Eng_FileDelete;
                break;
            default:
                g_api.PlaySfx(SFX_UI_ERROR);
                break;
            }
        }
#ifdef PLATFORM_PSYZ
        // PC: back from the first file select screen to the title menu
        else if (g_pads[0].tapped & (PAD_MENU_BACK | PAD_CIRCLE)) {
            g_api.PlaySfx(SET_UNK_80); // stop the music: the fade waits
            g_SelTitleReturn = 1;
            g_GameEngineStep = Upd_Eng_3;
        }
#endif
        break;
    case Upd_Eng_3:
        func_801AD590();
        func_801AD490();
        if (func_801ACEC0()) {
#ifdef PLATFORM_PSYZ
            // as the Upd_Eng_18 exit: drop the menu's prims and anim sets
            func_801B2D1C();
            g_api.func_800EA538(0);
#endif
            SetGameState(Game_Title);
        }
        break;
    case Upd_Eng_0x10:
        strcpy(g_InputSaveName, "        ");
        func_801AEA8C(0);
        g_GameEngineStep++;
        /* fallthrough */
    case Upd_Eng_17:
        for (i = 0; i < 8; i++) {
            if (g_InputSaveName[i] != ' ') {
                break;
            }
        }
        if ((g_pads[0].tapped & PAD_SELECT) ||
            ((g_pads[0].tapped & PAD_MENU_BACK) && i == 8 &&
             g_InputCursorPos == 0)) {
            g_GameEngineStep = Upd_Eng_FileSelect;
        } else {
            UpdateNameEntry();
            func_801AD78C();
            if (g_pads[0].tapped & PAD_START) {
                g_api.PlaySfx(SFX_UI_CONFIRM);
                func_801AD66C();
#ifdef PLATFORM_PSYZ
                // PC: the Saturn's Player select comes first (charsel.h)
                CharselInit();
                g_GameEngineStep = Upd_Eng_CharSelect;
                break;
#endif
                if (g_PlayableCharacter == PLAYER_ALUCARD) {
                    g_StageId = STAGE_ST0;
                } else {
                    g_StageId = STAGE_NO3;
                }
                D_8003C730 = 0;
                D_8006C378 = -1;
#ifdef PLATFORM_PSYZ
                SaveCheckpoint_Set(-1, -1);
#endif
                if (D_801BAF10) {
                    D_80097924 = -1;
                } else {
                    D_80097924 = D_801D6B04 / 15;
                }
                g_api.PlaySfx(SET_UNK_80);
                g_GameEngineStep++;
            }
        }
        break;
#ifdef PLATFORM_PSYZ
    case Upd_Eng_CharSelect:
        CharselUpdate();
        break;
#endif
    case Upd_Eng_18:
#ifndef PLATFORM_PSYZ
        func_801AD78C();
#endif
        if (func_801ACEC0()) {
            func_801B18F4();
            func_801B19F4();
            func_801B1DA8();
            func_801B2D1C();
            g_api.func_800EA538(0);
            if (g_PlayableCharacter == PLAYER_ALUCARD) {
                SetGameState(Game_VideoPlayback);
            } else {
                g_GameStep++;
            }
        }
#ifdef PLATFORM_PSYZ
        else {
            // the only way here: shown while the menu fades out. Not on the
            // last frame: func_801B2D1C clears the fade mask prims, but these
            // polys go straight to the OT and would show once unfaded, in
            // the 256-wide stage display (Richter and Alucard only).
            CharselDraw();
        }
#endif
        break;
    case Upd_Eng_FileSelect:
        SelectMainMenuOption(MAIN_MENU_CURSOR_FILE_SELECT);
#if REGION == REGION_JP
        func_801B25D4("メモリーカードをチェックしています。", 4);
        func_801B25D4("メモリーカードを抜かないでください。", 5);
#else
        func_801B2608("Checking Memory Card．", 4);
        func_801B2608("Do not remove Memory Card．", 5);
#endif
        func_801B3120();
        g_GameEngineStep++;
        /* fallthrough */
    case Upd_Eng_49:
        func_801ADF94(0x80, 0);
        D_800978C4 = 0;
        if (func_801B3164()) {
            D_800978C4 = 1;
            g_GameEngineStep++;
            CheckIfMemcardsCanBeUsed();
            if (g_SaveSummary[0].padding == -2 ||
                g_SaveSummary[1].padding == -2) {
                g_SelNextCrossPressEngStep = Upd_Eng_FileSelect;
                g_SelEng220NextStep = Upd_Eng_FileSelect + 2;
                g_GameEngineStep = Upd_Eng_0x200;
            }
        }
        break;
    case Upd_Eng_50:
#ifdef PLATFORM_PSYZ
        // C157: a Clear save would start the hints on the RICHTER name hint;
        // the port picks Richter in the character select menu instead.
        D_801BAF0C = 0xFF;
        if (s_CursorToNewest) {
            s_CursorToNewest = 0;
            CursorToNewestSave();
        }
#else
        if (g_GameClearFlag == SAVE_FLAG_NORMAL) {
            D_801BAF0C = 0xFF;
        } else {
            D_801BAF0C = 0x2FF;
        }
#endif
        if (g_SaveSummary[0].padding < 0) {
            g_MemCardSelectorX = (g_MemCardSelectorX % 3) + 3;
        }
        if (g_SaveSummary[1].padding < 0) {
            g_MemCardSelectorX = g_MemCardSelectorX % 3;
        }
        if (D_801BAF10) {
#if REGION == REGION_JP
            func_801B25D4("このまま始めるとセーブ", 4);
            func_801B25D4("できませんがよろしいですか？", 5);
#else
            func_801B2608("You won’t be able to save", 4);
            func_801B2608("your game． Is that OK？", 5);
#endif
            func_801ADF94(0x83, 0);
            DrawNavigationTips(Tips_YesNo);
            g_GameEngineStep = Upd_Eng_64;
        } else {
            DrawNavigationTips(Tips_Generic);
            func_801ADF94(1, 0);
            func_801B25D4("　", 4);
            func_801B25D4("　", 5);
            g_GameEngineStep++;
        }
        break;
    case Upd_Eng_64:
        func_801ADF94(0x81, 0);
        DrawNavigationTips(Tips_YesNo);
        if (g_pads[0].tapped & PAD_MENU_BACK) {
            func_801AE9A8();
            func_801AD490();
            g_GameEngineStep = Upd_Eng_MainMenuIdle;
        } else if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            g_api.PlaySfx(SFX_UI_CONFIRM);
            g_GameEngineStep = Upd_Eng_0x10;
        }
        break;
    case Upd_Eng_65:
        func_801ADF94(0x83, 0);
        DrawNavigationTips(Tips_YesNo);
        if (g_pads[0].tapped & PAD_MENU_BACK) {
            D_801BAF0C = 0xFF;
            DrawNavigationTips(Tips_Generic);
#if REGION == REGION_JP
            func_801B25D4("ロードするファイルを", 4);
            func_801B25D4("選択してください。", 5);
#else
            func_801B2608("Select file to be loaded．", 4);
            func_801B2608("", 5);
#endif
            g_GameEngineStep = Upd_Eng_51;
        } else if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            g_api.PlaySfx(SFX_UI_CONFIRM);
            g_GameEngineStep = Upd_Eng_0x10;
        }
        break;
    case Upd_Eng_51:
        if (g_pads[0].tapped & PAD_MENU_BACK) {
            func_801AE9A8();
            func_801AD490();
            g_GameEngineStep = Upd_Eng_MainMenuIdle;
        } else {
            UpdateFileSelect();
            func_801ADF94(1, 0);
            D_801BAF0C++;
            if (D_801BAF0C == 0x100) {
#if REGION == REGION_JP
                func_801B25D4("ロードするファイルを", 4);
                func_801B25D4("選択してください。", 5);
#else
                func_801B2608("Select file to be loaded．", 4);
                func_801B2608("", 5);
#endif
            }
            if (D_801BAF0C == 0x200) {
#if REGION == REGION_JP
                if (D_801BAF14) {
                    func_801B25D4("スタートボタンを押すと", 4);
                    func_801B25D4("新しいゲームを始めます。", 5);
                } else {
                    func_801B25D4("ＮＥＷ　ＧＡＭＥを選ぶと", 4);
                    func_801B25D4("新しいゲームを始めます。", 5);
                }
#else
                if (D_801BAF14) {
                    func_801B2608("Press Start button", 4);
#if VERSION == VER_USPROTO
                    func_801B2608("to bigin new game．", 5);
#else
                    func_801B2608("to begin new game．", 5);
#endif
                } else {
                    func_801B2608("Select New Game", 4);
                    func_801B2608("to start from beginning．", 5);
                }
#endif
#ifdef PLATFORM_PSYZ
                // C157: Richter comes from the character select menu, so the
                // port never rotates to the "Input RICHTER" name hint.
                D_801BAF0C = 0;
#else
                if (g_GameClearFlag == SAVE_FLAG_NORMAL) {
                    D_801BAF0C = 0;
                }
#endif
            }
            if (D_801BAF0C == 0x300) {
#if defined(PLATFORM_PSYZ)
                // C157: no RICHTER name hint in the port.
#elif REGION == REGION_JP
                func_801B25D4("名前をＲＩＣＨＴＥＲにすると", 4);
                func_801B25D4("リヒターでプレイできます。", 5);
#else
                func_801B2608("Input ””RICHTER”” to play", 4);
                func_801B2608("as Richter Belmont．", 5);
#endif
                D_801BAF0C = 0;
            }
            if ((g_pads[0].tapped & PAD_START) && D_801BAF14) {
                g_api.PlaySfx(SFX_UI_CONFIRM);
#if REGION == REGION_JP
                func_801B25D4("このまま始めるとセーブ", 4);
                func_801B25D4("できませんがよろしいですか？", 5);
#else
                func_801B2608("You won’t be able to save", 4);
                func_801B2608("your game． Is that OK？", 5);
#endif
                func_801ADF94(0x81, 0);
                DrawNavigationTips(Tips_YesNo);
                g_GameEngineStep = Upd_Eng_65;
            } else if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
                port = D_801D6B04 / 15;
                slot = D_801D6B04 % 15;
                if (g_SaveSummary[port].icon[slot] >= 0) {
                    g_api.PlaySfx(SFX_UI_CONFIRM);
                    g_GameEngineStep = Upd_Eng_0x100;
                } else if (g_SaveSummary[port].icon[slot] == -3) {
                    g_api.PlaySfx(SFX_UI_CONFIRM);
                    g_GameEngineStep = Upd_Eng_0x10;
                } else {
                    g_api.PlaySfx(SFX_UI_ERROR);
                }
            }
        }
        break;
    case Upd_Eng_NameChange:
        SelectMainMenuOption(MAIN_MENU_CURSOR_FILE_DELETE);
        func_801ACBE4(GFX_UNK_15, 0);
#if REGION == REGION_JP
        func_801B25D4("メモリーカードをチェックしています。", 4);
        func_801B25D4("メモリーカードを抜かないでください。", 5);
#else
        func_801B2608("Checking Memory Card．", 4);
        func_801B2608("Do not remove Memory Card．", 5);
#endif
        func_801B3120();
        g_GameEngineStep++;
        /* fallthrough */
    case Upd_Eng_145:
        func_801ADF94(0x80, 0);
        D_800978C4 = 0;
        if (func_801B3164()) {
            D_800978C4 = 1;
            g_GameEngineStep++;
            CheckIfMemcardsCanBeUsed();
            if (g_SaveSummary[0].padding == -2 ||
                g_SaveSummary[1].padding == -2) {
                g_SelNextCrossPressEngStep = Upd_Eng_NameChange;
                g_SelEng220NextStep = Upd_Eng_NameChange + 2;
                g_GameEngineStep = Upd_Eng_0x200;
            }
        }
        break;
    case Upd_Eng_146:
        func_801ACBE4(GFX_UNK_15, 0);
        if (g_SaveSummary[0].padding < 0) {
            g_MemCardSelectorX = (g_MemCardSelectorX % 3) + 3;
        }
        if (g_SaveSummary[1].padding < 0) {
            g_MemCardSelectorX = g_MemCardSelectorX % 3;
        }
        func_801AEE74();
        if (D_801BAF10) {
#if REGION == REGION_JP
            func_801B1F4C(5);
            func_801B25D4("データがありません。", 4);
#else
            func_801B2608("No data found", 4);
            func_801B2608("on this Memory Card．", 5);
#endif
            func_801ADF94(0x82, 0);
            DrawNavigationTips(Tips_Confirm);
            g_GameEngineStep = Upd_Eng_0xA0;
        } else {
            DrawNavigationTips(Tips_Generic);
            func_801ADF94(2, 0);
#if REGION == REGION_JP
            func_801B25D4("名前を変更するファイルを", 4);
            func_801B25D4("選択してください。", 5);
#else
            func_801B2608("Select the file", 4);
            func_801B2608("you wish to rename．", 5);
#endif
            g_GameEngineStep++;
        }
        break;
    case Upd_Eng_0xA0:
#ifdef PLATFORM_PSYZ
        DrawNavigationTips(Tips_ConfirmBack);
#else
        DrawNavigationTips(Tips_Confirm);
#endif
        func_801ADF94(0x82, 0);
#ifdef PLATFORM_PSYZ
        if (g_pads[0].tapped & (PAD_MENU_CONFIRM | PAD_MENU_BACK)) {
#else
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
#endif
            g_api.PlaySfx(SFX_UI_CONFIRM);
            func_801AE9A8();
            func_801AD490();
            g_GameEngineStep = Upd_Eng_MainMenuIdle;
        }
        break;
    case Upd_Eng_147:
        if (g_pads[0].tapped & PAD_MENU_BACK) {
            func_801AE9A8();
            func_801AD490();
            g_GameEngineStep = Upd_Eng_MainMenuIdle;
        } else {
            UpdateFileSelect();
            func_801ADF94(2, 0);
            if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
                port = D_801D6B04 / 15;
                slot = D_801D6B04 % 15;
                if (g_SaveSummary[port].icon[slot] >= 0) {
                    g_api.PlaySfx(SFX_UI_CONFIRM);
                    g_GameEngineStep++;
                } else {
                    g_api.PlaySfx(SFX_UI_ERROR);
                }
            }
        }
        break;
    case Upd_Eng_148:
        strcpy(g_InputSaveName, "        ");
        func_801AEA8C(1);
        g_GameEngineStep++;
        /* fallthrough */
    case Upd_Eng_149:
        for (i = 0; i < 8; i++) {
            if (g_InputSaveName[i] != ' ') {
                break;
            }
        }
        if ((g_pads[0].tapped & PAD_SELECT) ||
            (g_pads[0].tapped & PAD_MENU_BACK && i == 8 &&
             g_InputCursorPos == 0)) {
            SelectMainMenuOption(MAIN_MENU_CURSOR_FILE_DELETE);
            g_GameEngineStep = Upd_Eng_146;
        } else {
            UpdateNameEntry();
            func_801AD78C();
            if (g_pads[0].tapped & PAD_START) {
                SelectMainMenuOption(MAIN_MENU_CURSOR_FILE_DELETE);
                var_s4 = 0;
                for (i = 0; i < 8; i++) {
                    if (g_InputSaveName[i] == ' ') {
                        var_s4++;
                    }
                }
                if (var_s4 == 8) {
                    g_GameEngineStep = Upd_Eng_146;
                } else {
                    func_801ACBE4(GFX_UNK_15, 0);
#if REGION == REGION_JP
                    func_801B25D4("名前を変更しています。", 4);
                    func_801B25D4("メモリーカードを抜かないでください。", 5);
#else
                    func_801B2608("Changing Name．", 4);
                    func_801B2608("Do not remove Memory Card．", 5);
#endif
                    g_api.PlaySfx(SFX_UI_CONFIRM);
                    g_GameEngineStep++;
                }
            }
        }
        break;
    case Upd_Eng_150:
        func_801ACBE4(GFX_UNK_6, 8);
        func_801ADF94(0x82, 0);
        func_801B38B4(D_801D6B04, D_801D6B04);
        g_GameEngineStep++;
        break;
    case Upd_Eng_151:
        func_801ADF94(0x82, 0);
        D_800978C4 = 0;
        temp_s1 = func_801B3A94(g_InputSaveName);
        if (temp_s1 != 0) {
            D_800978C4 = 1;
        }
        if (temp_s1 == 1) {
            func_801B1F4C(5);
#if REGION == REGION_JP
            func_801B25D4("名前を変更しました。", 4);
#else
            func_801B2608("Name changed．", 4);
#endif
            func_801ACBE4(GFX_UNK_15, 0);
            g_GameEngineStep += 2;
        }
        if (temp_s1 == -1) {
            func_801B1F4C(5);
#if REGION == REGION_JP
            func_801B25D4("ロードエラーです。", 4);
#else
            func_801B2608("Loading error．", 4);
#endif
            func_801ACBE4(GFX_UNK_15, 0);
            g_GameEngineStep++;
        }
        if (temp_s1 == -3) {
            func_801B1F4C(5);
#if REGION == REGION_JP
            func_801B25D4("セーブエラーです。", 4);
#else
            func_801B2608("Save error．", 4);
#endif
            func_801ACBE4(GFX_UNK_15, 0);
            g_GameEngineStep++;
        }
        break;
    case Upd_Eng_152:
        DrawNavigationTips(Tips_Confirm);
        func_801ADF94(0x82, 0);
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            g_api.PlaySfx(SFX_UI_CONFIRM);
            func_801ACBE4(GFX_UNK_15, 8);
            g_GameEngineStep = Upd_Eng_NameChange;
        }
        break;
    case Upd_Eng_153:
        DrawNavigationTips(Tips_Confirm);
        func_801ADF94(0x82, 0);
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            g_api.PlaySfx(SFX_UI_CONFIRM);
            g_GameEngineStep = Upd_Eng_146;
        }
        break;
    case Upd_Eng_FileCopy:
        SelectMainMenuOption(MAIN_MENU_CURSOR_NAME_CHANGE);
#if REGION == REGION_JP
        func_801B25D4("メモリーカードをチェックしています。", 4);
        func_801B25D4("メモリーカードを抜かないでください。", 5);
#else
        func_801B2608("Checking Memory Card．", 4);
        func_801B2608("Do not remove Memory Card．", 5);
#endif
        func_801B3120();
        g_GameEngineStep++;
        /* fallthrough */
    case Upd_Eng_81:
        func_801ADF94(0x80, 0);
        D_800978C4 = 0;
        if (func_801B3164()) {
            D_800978C4 = 1;
            g_GameEngineStep++;
            CheckIfMemcardsCanBeUsed();
            if (g_SaveSummary[0].padding == -2 ||
                g_SaveSummary[1].padding == -2) {
                g_SelNextCrossPressEngStep = Upd_Eng_FileCopy;
                g_SelEng220NextStep = Upd_Eng_FileCopy + 2;
                g_GameEngineStep = Upd_Eng_0x200;
            }
        }
        break;
    case Upd_Eng_82:
        if (g_SaveSummary[0].padding < 0) {
            g_MemCardSelectorX = (g_MemCardSelectorX % 3) + 3;
        }
        if (g_SaveSummary[1].padding < 0) {
            g_MemCardSelectorX = g_MemCardSelectorX % 3;
        }
        func_801AEE74();
        if (D_801BAF10) {
#if REGION == REGION_JP
            func_801B1F4C(5);
            func_801B25D4("データがありません。", 4);
#else
            func_801B2608("No data found", 4);
            func_801B2608("on this Memory Card．", 5);
#endif
            func_801ADF94(0x82, 0);
            DrawNavigationTips(Tips_Confirm);
            g_GameEngineStep = Upd_Eng_0x60;
        } else {
            DrawNavigationTips(Tips_Generic);
            func_801ADF94(2, 0);
#if REGION == REGION_JP
            func_801B25D4("コピーするファイルを", 4);
            func_801B25D4("選択してください。", 5);
#else
            func_801B2608("Select file", 4);
            func_801B2608("to be copied．", 5);
#endif
            g_GameEngineStep++;
        }
        break;
    case Upd_Eng_0x60:
#ifdef PLATFORM_PSYZ
        DrawNavigationTips(Tips_ConfirmBack);
#else
        DrawNavigationTips(Tips_Confirm);
#endif
        func_801ADF94(0x82, 0);
#ifdef PLATFORM_PSYZ
        if (g_pads[0].tapped & (PAD_MENU_CONFIRM | PAD_MENU_BACK)) {
#else
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
#endif
            g_api.PlaySfx(SFX_UI_CONFIRM);
            func_801AE9A8();
            func_801AD490();
            g_GameEngineStep = Upd_Eng_MainMenuIdle;
        }
        break;
    case Upd_Eng_83:
        if (g_pads[0].tapped & PAD_MENU_BACK) {
            func_801AE9A8();
            func_801AD490();
            g_GameEngineStep = Upd_Eng_MainMenuIdle;
        } else {
            UpdateFileSelect();
            func_801ADF94(2, 0);
            if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
                port = D_801D6B04 / 15;
                slot = D_801D6B04 % 15;
                if (g_SaveSummary[port].icon[slot] >= 0) {
#if REGION == REGION_JP
                    func_801B1F4C(5);
                    func_801B25D4("どこにコピーしますか？", 4);
#else
                    func_801B2608("Where do you want", 4);
                    func_801B2608("to copy to？", 5);
#endif
                    D_801BC3EC = D_801D6B04;
                    g_api.PlaySfx(SFX_UI_CONFIRM);
                    g_GameEngineStep++;
                } else {
                    g_api.PlaySfx(SFX_UI_ERROR);
                }
            }
        }
        break;
    case Upd_Eng_84:
        UpdateFileSelect();
        func_801ADF94(2, 1);
        func_801AE6D0();
        if (g_pads[0].tapped & PAD_MENU_BACK) {
            func_801ACBE4(GFX_UNK_18, 8);
            func_801ACBE4(GFX_UNK_19, 8);
            func_801ACBE4(GFX_UNK_20, 8);
#if REGION == REGION_JP
            func_801B25D4("コピーするファイルを", 4);
            func_801B25D4("選択してください。", 5);
#else
            func_801B2608("Select file", 4);
            func_801B2608("to be copied．", 5);
#endif
            g_GameEngineStep--;
        } else {
            if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
                port = D_801D6B04 / 15;
                slot = D_801D6B04 % 15;
                if (D_801BC3EC != D_801D6B04
#ifdef PLATFORM_PSYZ
                    // a cheated file never replaces a clean one
                    && !(g_SaveSummary[port].icon[slot] >= 0 &&
                         g_SaveCheat[D_801BC3EC / 15][D_801BC3EC % 15] &&
                         !g_SaveCheat[port][slot])
#endif
                ) {
                    if (g_SaveSummary[port].icon[slot] >= 0) {
#if REGION == REGION_JP
                        func_801B25D4("データが上書きされますが", 4);
                        func_801B25D4("よろしいですか？", 5);
#else
                        func_801B1F4C(5);
                        func_801B2608("OK to overwrite data？", 4);
#endif
                        g_api.PlaySfx(SFX_UI_CONFIRM);
                        g_GameEngineStep = Upd_Eng_89;
                    } else if (g_SaveSummary[port].icon[slot] != -2) {
#if REGION == REGION_JP
                        func_801B25D4("データをコピーしています。", 4);
                        func_801B25D4(
                            "メモリーカードを抜かないでください。", 5);
#else
                        func_801B2608("Copying data．", 4);
                        func_801B2608("Do not remove Memory Card．", 5);
#endif
                        g_api.PlaySfx(SFX_UI_CONFIRM);
                        g_GameEngineStep++;
                    }
                } else {
                    g_api.PlaySfx(SFX_UI_ERROR);
                }
            }
        }
        break;
    case Upd_Eng_85:
        func_801ACBE4(GFX_UNK_6, 8);
        func_801ADF94(0x82, 1);
        func_801AE6D0();
        func_801B38B4(D_801BC3EC, D_801D6B04);
        g_GameEngineStep++;
        break;
    case Upd_Eng_86:
        func_801ADF94(0x82, 1);
        func_801AE6D0();
        D_800978C4 = 0;
        temp_s1 = func_801B3A94(0);
        if (temp_s1 != 0) {
            D_800978C4 = 1;
        }
        if (temp_s1 == 1) {
            func_801B1F4C(5);
#if REGION == REGION_JP
            func_801B25D4("コピーしました。", 4);
#else
            func_801B2608("File copied．", 4);
#endif
            func_801ACBE4(GFX_UNK_15, 0);
            g_GameEngineStep += 2;
        }
        if (temp_s1 == -1) {
            func_801B1F4C(5);
#if REGION == REGION_JP
            func_801B25D4("ロードエラーです。", 4);
#else
            func_801B2608("Loading error．", 4);
#endif
            func_801ACBE4(GFX_UNK_15, 0);
            g_GameEngineStep++;
        }
        if (temp_s1 == -3) {
            func_801B1F4C(5);
#if REGION == REGION_JP
            func_801B25D4("セーブエラーです。", 4);
#else
            func_801B2608("Save error．", 4);
#endif
            func_801ACBE4(GFX_UNK_15, 0);
            g_GameEngineStep++;
        }
        break;
    case Upd_Eng_87:
        DrawNavigationTips(Tips_Confirm);
        func_801ADF94(0x82, 1);
        func_801AE6D0();
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            g_api.PlaySfx(SFX_UI_CONFIRM);
            func_801ACBE4(GFX_UNK_15, 8);
            g_GameEngineStep = Upd_Eng_FileCopy;
        }
        break;
    case Upd_Eng_88:
        DrawNavigationTips(Tips_Confirm);
        func_801ADF94(0x82, 1);
        func_801AE6D0();
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            g_api.PlaySfx(SFX_UI_CONFIRM);
            func_801ACBE4(GFX_UNK_18, 8);
            func_801ACBE4(GFX_UNK_19, 8);
            func_801ACBE4(GFX_UNK_20, 8);
            g_GameEngineStep = Upd_Eng_82;
        }
        break;
    case Upd_Eng_89:
        DrawNavigationTips(Tips_YesNo);
        func_801ADF94(0x82, 1);
        func_801AE6D0();
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            g_api.PlaySfx(SFX_UI_CONFIRM);
#if REGION == REGION_JP
            func_801B25D4("データをコピーしています。", 4);
            func_801B25D4("メモリーカードを抜かないでください。", 5);
#else
            func_801B2608("Copying data．", 4);
            func_801B2608("Do not remove Memory Card．", 5);
#endif
            g_GameEngineStep = Upd_Eng_85;
        } else {
            if (g_pads[0].tapped & PAD_MENU_BACK) {
                func_801B1F4C(5);
                func_801B25D4("どこにコピーしますか？", 4);
                DrawNavigationTips(Tips_Generic);
                g_GameEngineStep = Upd_Eng_84;
            }
            DrawYesNo();
        }
        break;
    case Upd_Eng_FileDelete:
        SelectMainMenuOption(MAIN_MENU_CURSOR_FILE_COPY);
#if REGION == REGION_JP
        func_801B25D4("メモリーカードをチェックしています。", 4);
        func_801B25D4("メモリーカードを抜かないでください。", 5);
#else
        func_801B2608("Checking Memory Card．", 4);
        func_801B2608("Do not remove Memory Card．", 5);
#endif
        func_801B3120();
        g_GameEngineStep++;
        /* fallthrough */
    case Upd_Eng_113:
        func_801ADF94(0x80, 0);
        D_800978C4 = 0;
        if (func_801B3164()) {
            D_800978C4 = 1;
            g_GameEngineStep++;
            CheckIfMemcardsCanBeUsed();
            if (g_SaveSummary[0].padding == -2 ||
                g_SaveSummary[1].padding == -2) {
                g_SelNextCrossPressEngStep = Upd_Eng_FileDelete;
                g_SelEng220NextStep = Upd_Eng_FileDelete + 2;
                g_GameEngineStep = Upd_Eng_0x200;
            }
        }
        break;
    case Upd_Eng_114:
        if (g_SaveSummary[0].padding < 0) {
            g_MemCardSelectorX = (g_MemCardSelectorX % 3) + 3;
        }
        if (g_SaveSummary[1].padding < 0) {
            g_MemCardSelectorX = g_MemCardSelectorX % 3;
        }
        func_801AEE74();
        if (D_801BAF10) {
#if REGION == REGION_JP
            func_801B1F4C(5);
            func_801B25D4("データがありません。", 4);
#else
            func_801B2608("No data found", 4);
            func_801B2608("on this Memory Card．", 5);
#endif
            func_801ADF94(0x82, 0);
            DrawNavigationTips(Tips_Confirm);
            g_GameEngineStep = Upd_Eng_0x80;
        } else {
            DrawNavigationTips(Tips_Generic);
            func_801ADF94(2, 0);
#if REGION == REGION_JP
            func_801B25D4("消去するファイルを", 4);
            func_801B25D4("選択してください。", 5);
#else
            func_801B2608("Select file", 4);
            func_801B2608("to be erased．", 5);
#endif
            g_GameEngineStep++;
        }
        break;
    case Upd_Eng_0x80:
#ifdef PLATFORM_PSYZ
        DrawNavigationTips(Tips_ConfirmBack);
#else
        DrawNavigationTips(Tips_Confirm);
#endif
        func_801ADF94(0x82, 0);
#ifdef PLATFORM_PSYZ
        if (g_pads[0].tapped & (PAD_MENU_CONFIRM | PAD_MENU_BACK)) {
#else
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
#endif
            g_api.PlaySfx(SFX_UI_CONFIRM);
            func_801AE9A8();
            func_801AD490();
            g_GameEngineStep = Upd_Eng_MainMenuIdle;
        }
        break;
    case Upd_Eng_115:
        if (g_pads[0].tapped & PAD_MENU_BACK) {
            func_801AE9A8();
            func_801AD490();
            g_GameEngineStep = Upd_Eng_MainMenuIdle;
        } else {
            UpdateFileSelect();
            func_801ADF94(2, 0);
            DrawNavigationTips(Tips_Generic);
            if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
                port = D_801D6B04 / 15;
                slot = D_801D6B04 % 15;
                if (g_SaveSummary[port].icon[slot] >= 0) {
                    func_801B1F4C(5);
#if REGION == REGION_JP
                    func_801B25D4("消去してよろしいですか？", 4);
#else
                    func_801B2608("Is it OK to erase file？", 4);
#endif
                    g_api.PlaySfx(SFX_UI_CONFIRM);
                    g_GameEngineStep++;
                } else {
                    g_api.PlaySfx(SFX_UI_ERROR);
                }
            }
        }
        break;
    case Upd_Eng_116:
        DrawNavigationTips(Tips_YesNo);
        func_801ADF94(0x82, 0);
        if (g_pads[0].tapped & PAD_MENU_BACK) {
#if REGION == REGION_JP
            func_801B25D4("消去するファイルを", 4);
#if VERSION >= VER_JP12
            func_801B25D4("選択してください。", 5);
#else
            func_801B25D4("選んでください。", 5);
#endif
#else
            func_801B2608("Select file", 4);
            func_801B2608("to be erased．", 5);
#endif
            g_GameEngineStep--;
        } else if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            func_801ACBE4(GFX_UNK_15, 8);
            g_api.PlaySfx(SFX_UI_CONFIRM);
            g_GameEngineStep++;
        }
        break;
    case Upd_Eng_117:
        func_801ACBE4(GFX_UNK_6, 8);
        func_801ADF94(0x82, 0);
        func_801B3E14(D_801D6B04);
        g_GameEngineStep++;
        break;
    case Upd_Eng_118:
        func_801ADF94(0x82, 0);
        D_800978C4 = 0;
        temp_s1 = func_801B3E2C();
        if (temp_s1 != 0) {
            D_800978C4 = 1;
        }
        if (temp_s1 == 1) {
            func_801B1F4C(5);
#if REGION == REGION_JP
            func_801B25D4("消去しました。", 4);
#else
            func_801B2608("File erased．", 4);
#endif
            func_801ACBE4(GFX_UNK_15, 0);
            g_GameEngineStep += 2;
        }
        if (temp_s1 == -1) {
            func_801B1F4C(5);
#if REGION == REGION_JP
            func_801B25D4("デリートエラーです。", 4);
#else
            func_801B2608("Delete error．", 4);
#endif
            func_801ACBE4(GFX_UNK_15, 0);
            g_GameEngineStep++;
        }
        break;
    case Upd_Eng_119:
        DrawNavigationTips(Tips_Confirm);
        func_801ADF94(0x82, 0);
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            g_api.PlaySfx(SFX_UI_CONFIRM);
            func_801ACBE4(GFX_UNK_15, 8);
            g_GameEngineStep = Upd_Eng_FileDelete;
        }
        break;
    case Upd_Eng_120:
        DrawNavigationTips(Tips_Confirm);
        func_801ADF94(0x82, 0);
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            g_api.PlaySfx(SFX_UI_CONFIRM);
            g_GameEngineStep = Upd_Eng_114;
        }
        break;
    case Upd_Eng_0x100:
        func_801ACBE4(GFX_UNK_6, 8);
        func_801ADF94(0x81, 0);
#if REGION == REGION_JP
        func_801B25D4("データをロードしています。", 4);
        func_801B25D4("メモリーカードを抜かないでください。", 5);
#else
        func_801B2608("Loading Memory Card．", 4);
        func_801B2608("Do not remove Memory Card．", 5);
#endif
        func_801ACBE4(GFX_UNK_15, 0);
        func_801B367C(D_801D6B04);
        g_GameEngineStep++;
        break;
    case Upd_Eng_257:
        func_801ADF94(0x81, 0);
        D_800978C4 = 0;
        temp_s1 = TryLoadFromMemcard();
        if (temp_s1 != 0) {
            D_800978C4 = 1;
        }
        if (temp_s1 == 1) {
            D_8003C730 = 1;
            D_80097924 = D_801D6B04 / 15;
            D_8006C378 = g_SaveSummary[D_80097924].slot[D_801D6B04 % 15];
#ifdef PLATFORM_PSYZ
            SaveLast_Set(D_80097924, MEMCARD_ID, D_8006C378);
            SaveCheckpoint_Set(D_80097924, D_8006C378);
#endif
            g_api.PlaySfx(SET_UNK_80);
            g_GameEngineStep = Upd_Eng_260;
        }
        if (temp_s1 == -1) {
            func_801B1F4C(5);
#if REGION == REGION_JP
            func_801B25D4("ロードエラーです。", 4);
#else
            func_801B2608("Loading error．", 4);
#endif
            func_801ACBE4(GFX_UNK_15, 0);
            g_GameEngineStep++;
        }
        if (temp_s1 == -2) {
            func_801B1F4C(5);
#if REGION == REGION_JP
            func_801B25D4("バージョンエラーです。", 4);
#else
            func_801B2608("Version error．", 4);
#endif
            func_801ACBE4(GFX_UNK_15, 0);
            g_GameEngineStep++;
        }
        break;
    case Upd_Eng_258:
        func_801ADF94(0x81, 0);
        if (g_pads[0].tapped) {
            func_801ACBE4(GFX_UNK_15, 8);
            g_GameEngineStep = Upd_Eng_FileSelect;
        }
        break;
    case Upd_Eng_260:
        func_801ADF94(0x81, 0);
        if (func_801ACEC0()) {
            g_GameStep++;
        }
        break;
    case Upd_Eng_0x200:
#if IS_VER_INTL
        DrawNavigationTips(Tips_NoYes);
#else
        DrawNavigationTips(Tips_YesNo);
#endif
        func_801ADF94(0x80, 0);
        if (g_SaveSummary[0].padding != -2) {
            g_GameEngineStep = Upd_Eng_0x210;
        } else {
#if REGION == REGION_JP
            func_801B25D4("スロット１のカードを", 4);
            func_801B25D4("フォーマットしますか？", 5);
#else
            func_801B2608("Format Memory Card", 4);
            func_801B2608("in slot １？", 5);
#endif
            g_GameEngineStep++;
        }
        break;
    case Upd_Eng_513:
        func_801ADF94(0x80, 0);
#if IS_VER_INTL
        if (g_pads[0].tapped & PAD_MENU_BACK) {
#else
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
#endif
            g_api.PlaySfx(SFX_UI_CONFIRM);
            func_801ACBE4(GFX_UNK_6, 8);
            MemCardSetPort(0);
            g_GameEngineStep++;
        } else {
#if IS_VER_INTL
            if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
#else
            if (g_pads[0].tapped & PAD_MENU_BACK) {
#endif
                g_GameEngineStep = Upd_Eng_0x210;
            }
#if IS_VER_INTL
            DrawNoYes();
#else
            DrawYesNo();
#endif
        }
        break;
    case Upd_Eng_514:
        func_801ADF94(0x80, 0);
        D_800978C4 = 0;
        temp_s1 = MemCardInitAndFormat();
        if (temp_s1 != 0) {
            D_800978C4 = 1;
        }
        if (temp_s1 == 1) {
            func_801B1F4C(5);
#if REGION == REGION_JP
            func_801B25D4("フォーマットしました。", 4);
#else
            func_801B2608("Formatting completed．", 4);
#endif
            func_801ACBE4(GFX_UNK_15, 0);
            g_GameEngineStep += 2;
        }
        if (temp_s1 == -1) {
            func_801B1F4C(5);
#if REGION == REGION_JP
            func_801B25D4("フォーマットエラーです。", 4);
#else
            func_801B2608("Formatting error．", 4);
#endif
            func_801ACBE4(GFX_UNK_15, 0);
            g_GameEngineStep++;
        }
        break;
    case Upd_Eng_515:
        DrawNavigationTips(Tips_Confirm);
        func_801ADF94(0x80, 0);
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            g_api.PlaySfx(SFX_UI_CONFIRM);
            func_801ACBE4(GFX_UNK_15, 8);
            g_GameEngineStep = g_SelNextCrossPressEngStep;
        }
        break;
    case Upd_Eng_516:
        DrawNavigationTips(Tips_Confirm);
        func_801ADF94(0x80, 0);
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            g_api.PlaySfx(SFX_UI_CONFIRM);
            g_GameEngineStep = g_SelNextCrossPressEngStep;
        }
        break;
    case Upd_Eng_0x210:
        func_801ADF94(0x80, 0);
#if IS_VER_INTL
        DrawNoYes();
#else
        DrawYesNo();
#endif
        if (g_SaveSummary[1].padding != -2) {
            g_GameEngineStep = Upd_Eng_0x220;
        } else {
#if REGION == REGION_JP
            func_801B25D4("スロット２のカードを", 4);
            func_801B25D4("フォーマットしますか？", 5);
#else
            func_801B2608("Format Memory Card", 4);
#endif
#if REGION == REGION_JP
#elif VERSION >= VER_EU
            func_801B2608("in slot ２？", 5);
#else
    // bug: should be slot 2
    func_801B2608("in slot １？", 5);
#endif
            g_GameEngineStep++;
        }
        break;
    case Upd_Eng_529:
        func_801ADF94(0x80, 0);
#if IS_VER_INTL
        if (g_pads[0].tapped & PAD_MENU_BACK) {
#else
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
#endif
            g_api.PlaySfx(SFX_UI_CONFIRM);
            func_801ACBE4(GFX_UNK_6, 8);
            MemCardSetPort(1);
            g_GameEngineStep++;
        } else {
#if IS_VER_INTL
            if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
#else
            if (g_pads[0].tapped & PAD_MENU_BACK) {
#endif
                g_GameEngineStep = Upd_Eng_0x220;
            }
#if IS_VER_INTL
            DrawNoYes();
#else
            DrawYesNo();
#endif
        }
        break;
    case Upd_Eng_530:
        func_801ADF94(0x80, 0);
        D_800978C4 = 0;
        temp_s1 = MemCardInitAndFormat();
        if (temp_s1 != 0) {
            D_800978C4 = 1;
        }
        if (temp_s1 == 1) {
            func_801B1F4C(5);
#if IS_VER_INTL
            func_801B2608("Formatting completed．", 4);
#else
            func_801B25D4("フォーマットしました。", 4);
#endif
            func_801ACBE4(GFX_UNK_15, 0);
            g_GameEngineStep += 2;
        }
        if (temp_s1 == -1) {
            func_801B1F4C(5);
#if IS_VER_INTL
            func_801B2608("Formatting error．", 4);
#else
            func_801B25D4("フォーマットエラーです。", 4);
#endif
            func_801ACBE4(GFX_UNK_15, 0);
            g_GameEngineStep++;
        }
        break;
    case Upd_Eng_531:
        DrawNavigationTips(Tips_Confirm);
        func_801ADF94(0x80, 0);
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            g_api.PlaySfx(SFX_UI_CONFIRM);
            func_801ACBE4(GFX_UNK_15, 8);
            g_GameEngineStep = g_SelNextCrossPressEngStep;
        }
        break;
    case Upd_Eng_532:
        DrawNavigationTips(Tips_Confirm);
        func_801ADF94(0x80, 0);
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            g_api.PlaySfx(SFX_UI_CONFIRM);
            g_GameEngineStep = g_SelNextCrossPressEngStep;
        }
        break;
    case Upd_Eng_0x220:
        func_801ADF94(0x80, 0);
        if (D_801BAF10) {
            DrawNavigationTips(Tips_YesNo);
        }
        g_GameEngineStep = g_SelEng220NextStep;
        break;
    }
#ifdef PLATFORM_PSYZ
    SelBackdropWings();
    SelPlateCaptions();
    Buttons_SelPrims(&g_PrimBuf[D_801BAF18[GFX_UNK_6][0]]);
#endif
    g_GameTimer++;
    if (g_GameTimer == 10) {
        g_GameTimer = 0;
        D_801BAF08++;
        D_801BAF08 = D_801BAF08 % 3;
    }
}

void func_801B17C8(void) {
    s32 var_s0;

    switch (g_MenuStep) {
    case 0:
        if (D_80097924 == -1 || D_8006C378 == -1) {
            g_GameStep++;
        } else {
            D_800978C4 = 0;
            g_MenuStep++;
        }
        break;

    case 1:
        func_801B3A54(D_80097924, D_8006C378);
        g_MenuStep++;
        break;

    case 2:
        D_800978C4 = 0;
        var_s0 = func_801B3A94(1);
        if (var_s0 != 0) {
            D_800978C4 = 1;
            g_GameStep++;
        }
        break;
    }
}
