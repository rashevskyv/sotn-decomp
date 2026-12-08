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
extern RoomHeader rooms[];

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
static u_long* s_SaturnPal[256];
static u_long* s_SaturnCluts[] = {(u_long*)s_SaturnPal};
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
    // NP3's palette list with the candle's cluts added at its end
    for (n = 0; pal[n] != PAL_TERMINATE() && n < LEN(s_SaturnPal) - 4; n++) {
        s_SaturnPal[n] = pal[n];
    }
    s_SaturnPal[n++] = (u_long*)(NP3_CANDLE_CLUT_BASE * COLORS_PER_PAL);
    s_SaturnPal[n++] = (u_long*)(NP3_CANDLE_CLUT_COUNT * COLORS_PER_PAL);
    s_SaturnPal[n++] = (u_long*)s_Np3CandlePals;
    s_SaturnPal[n] = PAL_TERMINATE();
    o->cluts = s_SaturnCluts;
}
#endif

void Psyz_ModuleStart(void* param) {
    Overlay* o = param;

    memcpy(o, &g_Overlay, sizeof(AbbreviatedOverlay));
    PfnEntityUpdates = EntityUpdates;
    g_pStObjLayoutHorizontal = entityLayoutHorizontal;
    g_pStObjLayoutVertical = entityLayoutVertical;
    PatchSlograPalettePc();
    UseSaveRoomEntities(rooms, 3, 42, 5, 39);
#ifdef ENABLE_SATURN_STAGES
    LoadSaturnCandle(o);
#endif
}

void Psyz_ModuleStop(void) {}
