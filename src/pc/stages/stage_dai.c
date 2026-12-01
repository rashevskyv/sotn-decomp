// SPDX-License-Identifier: AGPL-3.0-or-later
#include <psyz/module.h>
#include <game.h>
#include <cutscene.h>
#include <string.h>
#include "overlay.h"
#include "../pc.h"
#include "../../st/dai/dai.h"

extern AbbreviatedOverlay g_Overlay;
extern PfnEntityUpdate EntityUpdates[];
extern LayoutEntity* entityLayoutHorizontal[];
extern LayoutEntity* entityLayoutVertical[];
extern PfnEntityUpdate* PfnEntityUpdates;
extern LayoutEntity** g_pStObjLayoutHorizontal;
extern LayoutEntity** g_pStObjLayoutVertical;

// the Maria cutscene (room 0): its script holds PS1 addresses of the
// script+events data (cutscene_data.c) and of the
// two portraits (gfx_data.c)
extern u8 cutscene_script[];
extern const u32 cutscene_script_size;
extern u8 gfx_portrait_alucard[];
extern u8 gfx_portrait_maria[];

static void InitCutscenePc(void) {
    static CutsceneSymbolRange symbols[] = {
        {cutscene_script, 0x80183a94, 0},
        {gfx_portrait_alucard, 0x80192c64, 0xd80},
        {gfx_portrait_maria, 0x801939e4, 0xd80},
    };
    symbols[0].size = cutscene_script_size;
    CutscenePcAlloc(symbols, LEN(symbols));
}

void Psyz_ModuleStart(void* param) {
    Overlay* o = param;

    memcpy(o, &g_Overlay, sizeof(AbbreviatedOverlay));
    PfnEntityUpdates = EntityUpdates;
    g_pStObjLayoutHorizontal = entityLayoutHorizontal;
    g_pStObjLayoutVertical = entityLayoutVertical;
    InitCutscenePc();
}

void Psyz_ModuleStop(void) {}
