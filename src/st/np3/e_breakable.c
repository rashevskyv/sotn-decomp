// SPDX-License-Identifier: AGPL-3.0-or-later
#include "np3.h"

static u8 anim_1[] = {4, 1, 4, 2, 0, 0};
static u8 anim_2[] = {4, 0, 4, 0, 0};
#ifdef ENABLE_SATURN_STAGES
// type 3: the Saturn shaft's (room 1, stitch.rs) candle on a stand, the
// Saturn's STAGE_01 breakable type 3 (np3_candle.py): frames 1-4 at 5 ticks,
// hitbox from the floor up to the bowl (the Saturn box, 8 high and raised
// by 40, is out of reach of a standing attack)
static u8 anim_saturn[] = {5, 1, 5, 2, 5, 3, 5, 4, 0, 0};
static s16 hitbox_offy[8] = {0, 0, 0, -24};
#define BREAKABLE_HITBOX_OFFY_SATURN hitbox_offy
static u8* g_eBreakableAnimations[8] = {anim_1, anim_2, NULL, anim_saturn};
static u8 g_eBreakableHitboxes[8] = {8, 8, 0, 24};
static u8 g_eBreakableExplosionTypes[8] = {0, 0, 0, 0};
static u16 g_eBreakableanimSets[8] = {
    ANIMSET_DRA(3), ANIMSET_DRA(3), 0, ANIMSET_OVL(NP3_SATURN_CANDLE_BANK)};
static u8 blend_modes[8] = {
    BLEND_TRANSP | BLEND_QUARTER,
    BLEND_TRANSP | BLEND_ADD,
    BLEND_NO,
    BLEND_NO,
};
#else
static u8* g_eBreakableAnimations[8] = {anim_1, anim_2};
static u8 g_eBreakableHitboxes[8] = {8, 8};
static u8 g_eBreakableExplosionTypes[8] = {0, 0};
static u16 g_eBreakableanimSets[8] = {ANIMSET_DRA(3), ANIMSET_DRA(3)};
static u8 blend_modes[8] = {
    BLEND_TRANSP | BLEND_QUARTER,
    BLEND_TRANSP | BLEND_ADD,
};
#endif

// Stripped on PSP
static u8 unused[] = {0, 0, 0, 0, 0, 0, 0, 0};

#include "../e_breakable.h"
