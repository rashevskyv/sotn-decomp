// SPDX-License-Identifier: AGPL-3.0-or-later
// BO6 (Richter) module glue. Based on artesanalintelligence/sotn-vita 4f0a257
// (src/pc/bosses/boss_bo6.c, src/boss/bo6/bss_pc.c, src/boss/bo6/tiledef.c,
// src/boss/bo6/background_block_init.c).
#include <psyz/module.h>
#include <game.h>
#include <cutscene.h>
#include <string.h>
#include "../stages/overlay.h"
#include "../pc.h"
#include "../boss/bo6/bo6.h"

extern AbbreviatedOverlay2 g_BossOverlay;
extern PfnEntityUpdate EntityUpdates[];
extern LayoutEntity* entityLayoutHorizontal[];
extern LayoutEntity* entityLayoutVertical[];
extern PfnEntityUpdate* PfnEntityUpdates;
extern LayoutEntity** g_pStObjLayoutHorizontal;
extern LayoutEntity** g_pStObjLayoutVertical;

// bss that holds pointers, so it can not live in the PSX-sized bss blob
s32 g_SkipCutscene;
Dialogue g_Dialogue;
u32 g_CutsceneFlags;
PlayerState g_Ric;
s32 g_IsCutsceneDone;

// tile definition, still asm on PSX
#include "../../boss/bo6/gen/bo6_tiledef_bo6.h"

// background block init, still asm on PSX (same as BO4's)
static u8 AnimFrames_801804D8[] = {0x10, 0x0B, 0x00, 0x00};
static u8 AnimFrames_801804DC[] = {
    0x08, 0x0C, 0x08, 0x0D, 0x08, 0x0E, 0x08, 0x0F, 0x08, 0x10, 0x00, 0x00,
};
ObjInit2 BackgroundBlockInit[] = {
    {
        .animSet = ANIMSET_OVL(1),
        .zPriority = 0x69,
        .facingLeft = 0,
        .unk5A = 0,
        .palette = 0,
        .drawFlags = ENTITY_DEFAULT,
        .blendMode = BLEND_NO,
        .flags = 0,
        .animFrames = AnimFrames_801804D8,
    },
    {
        .animSet = ANIMSET_OVL(1),
        .zPriority = 0x69,
        .facingLeft = 0,
        .unk5A = 0,
        .palette = 0,
        .drawFlags = ENTITY_DEFAULT,
        .blendMode = BLEND_TRANSP | BLEND_ADD,
        .flags = 0,
        .animFrames = AnimFrames_801804DC,
    }};

// contiguous copies of the PSX data (generated d_pc_data.c, d_pc_sprites.c)
extern u8 bo6_pc_data_blob[];
extern u8 bo6_pc_sprites_blob[];

const u8* Lang_File(const char* name, u32* len);

// The stock phase-two script plays Richter's XA clip without displaying a
// box. Keep its event timeline and the handshake that starts the attack.
u8* Bo6_PhaseTwoScript(void) {
    static const u8 setup[] = {
        SET_EVENTS(0x9A4E8), PLAY_SOUND(0x91), SCRIPT_UNKNOWN_11(),
        SET_POS(60, 28), LOAD_PORTRAIT(0x9C2A8, 0), SET_PORTRAIT(1, 0),
        PLAY_SOUND(0x3E1), WAIT_FOR_SOUND(), SET_SPEED(2),
    };
    static const u8 resume[] = {
        SET_WAIT(45), NEXT_DIALOG(), CLOSE_DIALOG(), SET_FLAG(2),
        SCRIPT_UNKNOWN_11(), SET_FLAG(3), SCRIPT_UNKNOWN_20(0x336),
        END_CUTSCENE(),
    };
    static const u8 en[] = "Magnificent!\001But now feel my\001unbridled wrath!";
    static const u8 enPsp[] = "Such power!\001My greatest attack!";
    static u8 script[sizeof(setup) + 96 + sizeof(resume)];
    const bool psp = g_VoiceSet == VOICE_PSP && Voice_SetAvailable(VOICE_PSP);
    const u8* text = psp ? enPsp : en;
    u32 length = strlen((const char*)text);
    if (g_Lang) {
        u32 size;
        const u8* uk = Lang_File(psp ? "bo6_phase2psp" : "bo6_phase2", &size);
        if (uk && size <= 96) {
            text = uk;
            length = size;
        }
    }
    memcpy(script, setup, sizeof(setup));
    memcpy(script + sizeof(setup), text, length);
    memcpy(script + sizeof(setup) + length, resume, sizeof(resume));
    return script;
}

static void InitCutscenePc(void) {
    // cutscene scripts, their events and the portraits are in these blocks.
    // The scripts (cutscene_script_0..2, assets/boss/bo6/
    // cutscene_script_psx.yaml) are a range of their own: a uk script table
    // matches a range from its first byte (cutscene_pc.c).
#define BO6_SCRIPTS 0x8019A0D0
#define BO6_EVENTS 0x8019A4C7
    static const CutsceneSymbolRange symbols[] = {
        {bo6_pc_data_blob, 0x80180614, 0x80182F70 - 0x80180614},
        {bo6_pc_sprites_blob, 0x8018303C, BO6_SCRIPTS - 0x8018303C},
        {bo6_pc_sprites_blob + (BO6_SCRIPTS - 0x8018303C), BO6_SCRIPTS,
         BO6_EVENTS - BO6_SCRIPTS},
        {bo6_pc_sprites_blob + (BO6_EVENTS - 0x8018303C), BO6_EVENTS,
         0x801A6320 - BO6_EVENTS},
    };
    CutscenePcAlloc(symbols, LEN(symbols));
}

void Psyz_ModuleStart(void* param) {
    Overlay* o = param;

    memcpy(o, &g_BossOverlay, sizeof(AbbreviatedOverlay2));
    PfnEntityUpdates = EntityUpdates;
    g_pStObjLayoutHorizontal = entityLayoutHorizontal;
    g_pStObjLayoutVertical = entityLayoutVertical;
    InitCutscenePc();
}

void Psyz_ModuleStop(void) {}
