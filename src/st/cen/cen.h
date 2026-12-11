// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef CEN_H
#define CEN_H

#define STAGE_IS_CEN

#include <stage.h>

enum Palettes {
    PAL_NONE = 0,
    PAL_BREAKABLE_DEBRIS = 0x159,
    PAL_ELEVATOR = 0x223,
};

typedef enum EntityID {
    /* 0x00 */ E_NONE,
    /* 0x01 */ E_ID_01,
    /* 0x02 */ E_EXPLOSION,
    /* 0x03 */ E_PRIZE_DROP,
    /* 0x04 */ E_NUMERIC_DAMAGE,
    /* 0x05 */ E_RED_DOOR,
    /* 0x06 */ E_INTENSE_EXPLOSION,
    /* 0x07 */ E_SOUL_STEAL_ORB,
    /* 0x08 */ E_ROOM_FOREGROUND,
    /* 0x09 */ E_STAGE_NAME_POPUP,
    /* 0x0A */ E_EQUIP_ITEM_DROP,
    /* 0x0B */ E_RELIC_ORB,
    /* 0x0C */ E_PERSISTENT_ITEM_DROP,
    /* 0x0D */ E_ENEMY_BLOOD,
    /* 0x0E */ E_MESSAGE_BOX,
    /* 0x0F */ E_DUMMY_0F,
    /* 0x10 */ E_DUMMY_10,
    /* 0x11 */ E_BACKGROUND_BLOCK,
    /* 0x12 */ E_ID_12,
    /* 0x13 */ E_ID_13,
    /* 0x14 */ E_EXPLOSION_VARIANTS,
    /* 0x15 */ E_GREY_PUFF,
    /* 0x16 */ E_CUTSCENE,
    /* 0x17 */ E_PLATFORM,
    /* 0x18 */ E_BOSS_MARIA,
    /* 0x19 */ E_ROOM_DARKNESS,
    /* 0x1A */ E_ELEVATOR_STATIONARY_UNUSED,
    /* 0x1B */ E_ELEVATOR_STATIONARY,
    /* 0x1C */ E_MOVING_ELEVATOR,
    /* 0x80 */ E_BREAKABLE_DEBRIS = 0x80,
} EntityID;

enum MarEntities {
    MAR_NONE,
    E_FACTORY,
    E_SMOKE_PUFF,              // MarEntitySmokePuff
    E_DRAGON_ATTACK,           // EntityMariaDragonAttack
    E_DOLL_ATTACK,             // EntityMariaDollAttack
    E_HIT_BY_CUT_BLOOD,        // MarEntityHitByCutBlood
    E_CRASH_SUMMON,            // EntityMariaCrashSummon
    E_TURTLE_ATTACK,           // EntityMariaTurtleAttack
    E_TURTLE_CRASH_VORTEX,     // EntityMariaTurtleCrashVortex
    E_80161C2C,                // func_maria_80161C2C
    E_OWL,                     // EntityMariaOwl
    E_TURTLE_CRASH,            // EntityMariaTurtleCrash
    E_DUMMY_12,                // MarEntityDummy
    E_DRAGON_CRASH,            // EntityMariaDragonCrash
    E_DRAGON_CRASH_BODY_PART,  // EntityMariaDragonCrashBodyPart
    E_DUMMY_15,                // MarEntityDummy
    E_UNK_16,                  // func_pspeu_092BEB40
    E_UNK_17,                  // func_pspeu_092BFD30
    E_UNK_18,                  // func_pspeu_092BFF78
    E_DUMMY_19,                // MarEntityDummy
    E_DUMMY_20,                // MarEntityDummy
    E_DUMMY_21,                // MarEntityDummy
    E_APPLY_MARIA_POWER_ANIM,  // MarEntityApplyMariaPowerAnim
    E_SLIDE_KICK,              // MarEntitySlideKick
    E_BLADE_DASH,              // MarEntityBladeDash
    E_801623E0,                // func_maria_801623E0
    E_80162604,                // func_maria_80162604
    E_DUMMY_27,                // MarEntityDummy
    E_DUMMY_28,                // MarEntityDummy
    E_80160F0C,                // func_maria_80160F0C
    E_NOT_IMPLEMENTED_4,       // MarEntityNotImplemented4
    E_BLINK_WHITE,             // MarEntityPlayerBlinkWhite
    E_DUMMY_32,                // MarEntityDummy
    E_DUMMY_33,                // MarEntityDummy
    E_SHRINKING_POWERUP_RING,  // MarEntityShrinkingPowerUpRing
    E_CAT_CRASH_ATTACK,        // EntityMariaCatCrashAttack
    E_CAT_ATTACK,              // EntityMariaCatAttack
    E_CAT_CRASH,               // EntityMariaCatCrash
    E_CARDINAL_ATTACK,         // EntityMariaCardinalAttack
    E_CARDINAL_CRASH,          // EntityMariaCardinalCrash
    E_HIT_BY_ICE,              // MarEntityHitByIce
    E_HIT_BY_LIGHTNING,        // MarEntityHitByLightning
    E_CARDINAL_CRASH_FIREBALL, // EntityMariaCardinalCrashFireball
    E_DUMMY_43,                // MarEntityDummy
    E_DUMMY_44,                // MarEntityDummy
    E_DUMMY_45,                // MarEntityDummy
    E_DUMMY_46,                // MarEntityDummy
    E_DUMMY_47,                // MarEntityDummy
    E_DUMMY_48,                // MarEntityDummy
    E_DUMMY_49,                // MarEntityDummy
    E_DOLL_ACTIVATE,           // EntityMariaDollActivate
    E_DUMMY_51,                // MarEntityDummy
    E_DUMMY_52,                // MarEntityDummy
    E_DUMMY_53,                // MarEntityDummy
    E_DUMMY_54,                // MarEntityDummy
    E_DUMMY_55,                // MarEntityDummy
    E_DUMMY_56,                // MarEntityDummy
    E_DUMMY_57,                // MarEntityDummy
    E_DUMMY_58,                // MarEntityDummy
    E_DUMMY_59,                // MarEntityDummy
    E_DUMMY_60,                // MarEntityDummy
    E_DUMMY_61,                // MarEntityDummy
    E_DUMMY_62,                // MarEntityDummy
    E_DUMMY_63,                // MarEntityDummy
    E_DUMMY_64,                // MarEntityDummy
    E_DUMMY_65,                // MarEntityDummy
    E_TELEPORT,                // MarEntityTeleport
    E_DUMMY_67,                // MarEntityDummy
    NUM_ENTITIES,
};

void EntityExplosionVariants(Entity* entity);
void EntityGreyPuff(Entity* entity);

/*** Initializers ***/
extern EInit g_EInitBreakable;
extern EInit g_EInitObtainable;
extern EInit g_EInitSpawner;
extern EInit g_EInitInteractable;
extern EInit g_EInitCommon;
extern EInit g_EInitParticle;
extern EInit g_EInitLockCamera;

extern u16* D_80180574[];
extern u8 D_80180594[];
extern u8 D_8018059C[];
extern u16 D_801805A4[];
extern u8 D_801805B4[];
extern s16 D_801805BC[];
extern u16 D_80180EEC[];
extern u16 D_80180F1C[];
extern ObjInit D_8018125C[];

#include "../../maria/maria_common.h"

#if TARGET == TARGET_PSP || defined(MARIA_BOSS_PSP)
// MARIA_BOSS_PSP: the PC build of the PSP Maria boss (e_maria_pc.c). Her
// palette, VRAM and draw slots there follow sotn-ultimate's PS1 build of the
// same fight (renanbianchi/sotn-ultimate, AGPL-3.0, cen_mod_psp_weapons.h):
// on PC as on the PS1, Alucard holds the PSP's slots.
enum MarPalette {
    /* 0x812E */ PAL_UNK_812E = 0x812E,
    /* 0x812F */ PAL_UNK_812F,
#ifdef MARIA_BOSS_PSP
    // stage palettes CEN does not use (its own: 0x200-0x210, 0x223)
    PAL_MARIA = 0x8240,
#else
    /* 0x8130 */ PAL_MARIA = 0x8130,
#endif
    /* 0x8131 */ PAL_WPN_OWL,
    /* 0x8132 */ PAL_WPN_TURTLE,
    /* 0x8133 */ PAL_WPN_TURTLE_CRASH,
    /* 0x8134 */ PAL_WPN_CAT,
    /* 0x8135 */ PAL_WPN_CAT_CRASH,
    /* 0x8136 */ PAL_WPN_CARDINAL,
    /* 0x8137 */ PAL_WPN_DRAGON,
    /* 0x8138 */ PAL_WPN_DRAGON_CRASH,
    /* 0x8139 */ PAL_WPN_DOLL,
    /* 0x813A */ PAL_CRASH,
};

enum MarAnimset {
    ANIMSET_EN_MARIA = ANIMSET_OVL(1),
    ANIMSET_PL_MARIA = ANIMSET_OVL(3),
    ANIMSET_WPN_OWL = ANIMSET_OVL(4),
    ANIMSET_WPN_TURTLE = ANIMSET_OVL(5),
    ANIMSET_WPN_CAT = ANIMSET_OVL(6),
    ANIMSET_WPN_CARDINAL = ANIMSET_OVL(7),
    ANIMSET_WPN_DRAGON = ANIMSET_OVL(8),
    ANIMSET_WPN_DOLL = ANIMSET_OVL(9),
};

#define MAR_SFX_OFFSET 21
// the weapons' VRAM blocks (unk5A = tpage << 2 | quadrant of a 128x128 4bpp
// block) and her body's image slot (unk5A; the afterimages the next 3) with
// the g_PlayerDraw entry that colours it. On PC slot 0xC and the PSP blocks
// are Alucard's: stage sprite pages 18/19 (x 0x80-0xFF, y 0x100-0x1FF) and
// slot 8, as sotn-ultimate's PS1 build
#ifdef MARIA_BOSS_PSP
#define MAR_UNK5A_CRASH 0x48    // x 0x80 y 0x100
#define MAR_UNK5A_CARDINAL 0x49 // x 0xA0 y 0x100
#define MAR_UNK5A_OWL 0x4A      // x 0x80 y 0x180
#define MAR_UNK5A_CAT 0x4B      // x 0xA0 y 0x180
#define MAR_UNK5A_TURTLE 0x4C   // x 0xC0 y 0x100
#define MAR_UNK5A_DRAGON 0x4D   // x 0xE0 y 0x100
#define MAR_UNK5A_DOLL 0x4E     // x 0xC0 y 0x180
#define MAR_UNK5A_BODY 8
#define MAR_PLDRAW_BODY 8
// MarMain tests the hit palettes for bit 0x200, which the PC PAL_MARIA has
#define MAR_HIT_PAL 0x8130
#else
#define MAR_UNK5A_TURTLE 0x50
#define MAR_UNK5A_CARDINAL 0x51
#define MAR_UNK5A_CAT 0x54
#define MAR_UNK5A_DRAGON 0x55
#define MAR_UNK5A_OWL 0x58
#define MAR_UNK5A_DOLL 0x59
#define MAR_UNK5A_CRASH 0x5C
#define MAR_UNK5A_BODY 0xC
#define MAR_PLDRAW_BODY 5
#define MAR_HIT_PAL PAL_MARIA
#endif
#define MAR_TPAGE(unk5A) ((unk5A) >> 2)
#ifdef MARIA_BOSS_PSP
#define MAR_CALC_DAMAGE(damage) MariaBossDamage(damage)
#else
#define MAR_CALC_DAMAGE(damage) g_api.CalcPlayerDamageMaria(damage)
#endif
#define MARIA g_Entities[STAGE_ENTITY_START]
#define MARIA_AFTERIMAGE_1 g_Entities[STAGE_ENTITY_START + E_AFTERIMAGE_1]
#define MARIA_AFTERIMAGE_2 g_Entities[STAGE_ENTITY_START + E_AFTERIMAGE_2]
#define MARIA_AFTERIMAGE_3 g_Entities[STAGE_ENTITY_START + E_AFTERIMAGE_3]
extern PlayerState g_Maria;
#ifdef MARIA_BOSS_PSP
// e_maria_pc.c: the PC glue of the boss
// the PSP engine's own damage (wall slams) on her, not on Alucard's g_Status
bool MariaBossDamage(DamageParam* damage);
extern bool g_CenPsp;            // the PSP scene in this visit (maria_boss)
u8* MariaBossScript(s32 params); // the PSP script of a scene (cutscene.c)
s32 MariaBossVoice(s32 pspId);   // its carrier XA id, 0: no clip
bool IsAlucardTarget(void);      // her homing crashes may aim at him
#endif
#ifdef MARIA_BOSS_PSP_ENGINE // the e_maria_*.c of the boss (CMakeLists.txt)
#define FntPrint(...) ((void)0) // the PSP's debug text
// her PSP voice and animal sounds: the ids the PC banks hold
s32 MariaBossSfx(s32 sfxId);
#define PlaySfx(id) PlaySfx(MariaBossSfx(id))
// the boss update; e_maria_pc.c dispatches E_BOSS_MARIA to it or to the
// PS1 Maria of e_maria.c
#define EntityMaria EntityMariaPsp
#endif
#endif

#endif
