// SPDX-License-Identifier: AGPL-3.0-or-later
#include <psyz/module.h>
#include <game.h>
#include <string.h>
#include "overlay.h"
#include "../../st/np3/np3.h"

extern AbbreviatedOverlay g_Overlay;
extern PfnEntityUpdate EntityUpdates[];
extern LayoutEntity* entityLayoutHorizontal[];
extern LayoutEntity* entityLayoutVertical[];
extern PfnEntityUpdate* PfnEntityUpdates;
extern LayoutEntity** g_pStObjLayoutHorizontal;
extern LayoutEntity** g_pStObjLayoutVertical;

extern u_long* cluts[];
extern u16 e_slogra_p[];

static void PatchSlograPalettePc(void) {
    // On NP3: PAL_BULK_(0x2D90, e_slogra_p, 0x90),
    // On NZ0: PAL_BULK_(0x2270, e_slogra_p, 0x30),
    // NP3 wrongly assigns a color count of 0x90, while the real color data
    // only has 0x30 colors. This results on the PC port crashing when the
    // stage loader attempts reading beyond the end of the array. Patch the
    // PAL_BULK to 0x30, same as NZ0.
    u_long** palDefs = (u_long**)cluts[0];
    for (int i = 1; palDefs[i] != PAL_TERMINATE(); i++) {
        if (palDefs[i] == (u_long*)e_slogra_p) {
            palDefs[i - 1] = (u_long*)0x30;
            break;
        }
    }
}

#ifdef ENABLE_SATURN_STAGES
// Room 1 is the Saturn shaft (stitch.rs): its candles are the Saturn's
// (breakable type 3, e_breakable.c). np3_candle.py converts their frames
// into the build folder; they go to a sprite bank, VRAM and cluts that NP3
// leaves free.
#include "np3_candle.h"
extern s16** spriteBanks[];
extern u_long** gfxBanks[];
extern RoomHeader rooms[];
static u_long* s_SaturnPal[256];
static u_long* s_SaturnCluts[] = {(u_long*)s_SaturnPal};
#ifdef NP3_SATURN_WARG
extern u16 e_zombie_p[];
static u16 s_WargPal[] = {
#include "../../st/no3/gen/e_warg_rider_p.h"
};
#endif
// the room's graphics bank: the room load and the pause menu's close (it
// draws over this VRAM) upload it
static struct {
    GfxBankKind kind;
    GfxEntry entries[2];
} s_CandleBank = {
    GFX_BANK_4BPP,
    {{(u_long*)((NP3_CANDLE_VRAM_X << 16) | NP3_CANDLE_VRAM_Y),
      (u_long*)((128 << 16) | 128), (u_long*)s_Np3CandleGfx},
     {(u_long*)-1}},
};
// gfxBanks (gen/graphics_banks.h) has 19 slots; the last ones are empty
#define NP3_CANDLE_GFX_BANK 18

static void LoadSaturnCandle(Overlay* o) {
    u_long** pal = (u_long**)cluts[0];
    RoomHeader* room;
    s32 n;

    spriteBanks[NP3_SATURN_CANDLE_BANK] = s_Np3CandleSprites;
    gfxBanks[NP3_CANDLE_GFX_BANK] = (u_long**)&s_CandleBank;
    for (room = rooms; room->left != 0x40; room++) {
        if (room->left == 2 && room->top == 41 && !room->load.objGfxId) {
            room->load.objGfxId = NP3_CANDLE_GFX_BANK + 1;
        }
    }
    // NP3's palette list with the candle's cluts added at its end; the last
    // 10 entries hold the candle (3), the Warg (6) and PAL_TERMINATE, so the
    // list has no spare entries: grow s_SaturnPal before adding more
    for (n = 0; pal[n] != PAL_TERMINATE() && n < LEN(s_SaturnPal) - 10; n++) {
        s_SaturnPal[n] = pal[n];
    }
    s_SaturnPal[n++] = (u_long*)(NP3_CANDLE_CLUT_BASE * COLORS_PER_PAL);
    s_SaturnPal[n++] = (u_long*)(NP3_CANDLE_CLUT_COUNT * COLORS_PER_PAL);
    s_SaturnPal[n++] = (u_long*)s_Np3CandlePals;
#ifdef NP3_SATURN_WARG
    _Static_assert(NP3_CANDLE_CLUT_BASE + NP3_CANDLE_CLUT_COUNT <=
                       PAL_SATURN_WARG,
                   "candle cluts overlap Warg");
    // the Warg's cluts 0-3: NO3's 0x2D0-0x2D3 (its e_warg_rider_p from 0x50,
    // then the first clut of e_zombie_p)
    s_SaturnPal[n++] = (u_long*)(PAL_SATURN_WARG * COLORS_PER_PAL);
    s_SaturnPal[n++] = (u_long*)0x30;
    s_SaturnPal[n++] = (u_long*)(s_WargPal + 0x50);
    s_SaturnPal[n++] = (u_long*)((PAL_SATURN_WARG + 3) * COLORS_PER_PAL);
    s_SaturnPal[n++] = (u_long*)0x10;
    s_SaturnPal[n++] = (u_long*)e_zombie_p;
#endif
    s_SaturnPal[n] = PAL_TERMINATE();
    o->cluts = s_SaturnCluts;
}
#endif

#ifdef NP3_SATURN_WARG
// Saturn Maria: room 0 (the first screen after the ride) has the Saturn's
// Warg (STAGE_0X room 0: entity 0x4A at Saturn x 480, y 632; the Saturn's x
// is 5/4 of the PSX x, so PSX x 384, where NO3 has its Warg) in place of the
// PSX Owl Knight (E_OWL at 304, 641). Room 0 then loads the Warg's graphics
// (NO3's graphics bank 6 without the zombie) instead of the Owl Knight's.
static u8 s_WargG0[] = {
#include "../../st/no3/gen/e_warg_rider_g0.h"
};
static u8 s_WargG1[] = {
#include "../../st/no3/gen/e_warg_rider_g1.h"
};
static u8 s_WargG2[] = {
#include "../../st/no3/gen/e_warg_rider_g2.h"
};
static u8 s_WargG3[] = {
#include "../../st/no3/gen/e_warg_rider_g3.h"
};
static u8 s_WargG4[] = {
#include "../../st/no3/gen/e_warg_rider_g4.h"
};
extern u8 e_explosion_g[];
extern s16* sprites_no3_5[]; // NO3's sprite bank 6 (no3/gen/sprites.c)
static u_long* s_WargBank[] = {
    (u_long*)GFX_BANK_COMPRESSED,
    GFX_ENTRY(0x100, 0x080, 128, 128, s_WargG0),
    GFX_ENTRY(0x100, 0x0A0, 128, 128, s_WargG1),
    GFX_ENTRY(0x180, 0x080, 128, 128, s_WargG2),
    GFX_ENTRY(0x180, 0x0A0, 128, 128, s_WargG3),
    GFX_ENTRY(0x100, 0x0C0, 128, 128, s_WargG4),
    GFX_ENTRY(0x180, 0x120, 128, 128, e_explosion_g),
    GFX_TERMINATE(),
};
#define NP3_WARG_GFX_BANK 17 // an empty slot of gfxBanks

// moves the entry to its place in a list sorted by x (or y)
static void SortLayoutEntry(LayoutEntity* e, bool byY) {
    LayoutEntity t;
#define KEY(p) (byY ? (p)->posY : (p)->posX)
    while ((e + 1)->posX < 0xFFFE && KEY(e + 1) < KEY(e)) {
        t = e[0], e[0] = e[1], e[1] = t;
        e++;
    }
    while ((e - 1)->posX < 0xFFFE && KEY(e - 1) > KEY(e)) {
        t = e[0], e[0] = e[-1], e[-1] = t;
        e--;
    }
#undef KEY
}

// the module stays loaded across games, so each start sets room 0 for the
// character who plays
static void SetRoom0Enemy(void) {
    static u8 s_OwlGfx;
    bool warg = g_PlayableCharacter == PLAYER_MARIA_SATURN;
    RoomHeader* room = rooms;
    LayoutEntity* e;
    s32 list, id;

    if (!s_OwlGfx) {
        s_OwlGfx = room->load.objGfxId;
    }
    spriteBanks[NP3_SATURN_WARG_BANK] = sprites_no3_5;
    gfxBanks[NP3_WARG_GFX_BANK] = s_WargBank;
    room->load.objGfxId = warg ? NP3_WARG_GFX_BANK + 1 : s_OwlGfx;
    for (list = 0; list < 2; list++) {
        e = (list ? entityLayoutVertical
                  : entityLayoutHorizontal)[room->load.objLayoutId];
        for (; e->posX != 0xFFFF; e++) {
            id = e->entityId & 0x3FF;
            if (id != E_OWL && id != E_SATURN_WARG) {
                continue;
            }
            e->entityId = (e->entityId & ~0x3FF) |
                          (warg ? E_SATURN_WARG : E_OWL);
            e->posX = warg ? 384 : 304;
            e->posY = warg ? 632 : 641;
            SortLayoutEntry(e, list);
            break;
        }
    }
}
#endif

void Psyz_ModuleStart(void* param) {
    Overlay* o = param;

    memcpy(o, &g_Overlay, sizeof(AbbreviatedOverlay));
    PfnEntityUpdates = EntityUpdates;
    g_pStObjLayoutHorizontal = entityLayoutHorizontal;
    g_pStObjLayoutVertical = entityLayoutVertical;
    PatchSlograPalettePc();
#ifdef ENABLE_SATURN_STAGES
    LoadSaturnCandle(o);
#endif
#ifdef NP3_SATURN_WARG
    SetRoom0Enemy();
#endif
}

void Psyz_ModuleStop(void) {}
