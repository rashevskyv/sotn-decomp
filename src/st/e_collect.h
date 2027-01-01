// SPDX-License-Identifier: AGPL-3.0-or-later
//
// Section Sizes:
//
//         | Data  | RO Data | Text   | BSS  |
// --------+-------+---------+--------+------+
//  PSX US | 0x2F0 | 0x88    | 0x1AC0 | 0x40 |
//  PSX HD | 0x200 | 0x88    | 0x1570 | 0x40 |
//
#include <stage.h>

extern EInit g_EInitObtainable;
extern EInit g_EInitParticle;

#if TARGET == TARGET_PSP
#include "blit_char_psp.h"
#endif

#if STAGE == STAGE_ST0
static AnimateEntityFrame D_80180C94[] = {
    POSE(2, 0x1A, 0), POSE(2, 0x1B, 0), POSE(2, 0x1C, 0), POSE(2, 0x1D, 0),
    POSE(2, 0x1E, 0), POSE(2, 0x1F, 0), POSE(2, 0x20, 0), POSE(2, 0x21, 0),
    POSE(2, 0x20, 0), POSE(2, 0x1F, 0), POSE(2, 0x1E, 0), POSE(2, 0x1D, 0),
    POSE(2, 0x1C, 0), POSE(2, 0x1B, 0), POSE(2, 0x1A, 0), POSE_LOOP(0)};

static AnimateEntityFrame D_80180C98[] = {
    POSE(2, 0x22, 0), POSE(2, 0x23, 0), POSE(2, 0x24, 0), POSE(2, 0x25, 0),
    POSE(2, 0x26, 0), POSE(2, 0x27, 0), POSE(2, 0x28, 0), POSE(2, 0x29, 0),
    POSE(2, 0x28, 0), POSE(2, 0x27, 0), POSE(2, 0x26, 0), POSE(2, 0x25, 0),
    POSE(2, 0x24, 0), POSE(2, 0x23, 0), POSE_LOOP(0)};
#else
static AnimateEntityFrame D_80180C94[] = {POSE(1, 0x0E, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180C98[] = {
    POSE(2, 3, 0),    POSE(6, 4, 0),    POSE(5, 5, 0),    POSE(5, 6, 0),
    POSE(4, 7, 0),    POSE(3, 8, 0),    POSE(4, 9, 0),    POSE(5, 0x0A, 0),
    POSE(5, 0x0B, 0), POSE(6, 0x0C, 0), POSE(7, 3, 0),    POSE(6, 4, 0),
    POSE(5, 5, 0),    POSE(5, 6, 0),    POSE(4, 7, 0),    POSE(3, 8, 0),
    POSE(4, 9, 0),    POSE(5, 0x0A, 0), POSE(5, 0x0B, 0), POSE(6, 0x0C, 0),
    POSE(2, 0x0D, 0), POSE_LOOP(0)};
#endif
static AnimateEntityFrame D_80180CC4[] = {
    POSE(4, 0x14, 0), POSE(7, 0x15, 0), POSE(6, 0x16, 0), POSE(3, 0x17, 0),
    POSE(3, 0x18, 0), POSE(6, 0x19, 0), POSE(2, 0x15, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180CD4[] = {POSE(1, 0x1A, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180CD8[] = {POSE(1, 0x1B, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180CDC[] = {POSE(1, 0x1C, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180CE0[] = {POSE(1, 0x1D, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180CE4[] = {POSE(1, 0x1E, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180CE8[] = {POSE(1, 0x1F, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180CEC[] = {POSE(1, 0x20, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180CF0[] = {POSE(1, 0x21, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180CF4[] = {
    POSE(2, 0x22, 0), POSE(2, 0x23, 0), POSE(2, 0x24, 0),
    POSE(2, 0x25, 0), POSE(2, 0x26, 0), POSE(2, 0x27, 0),
    POSE(2, 0x28, 0), POSE(2, 0x29, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180D08[] = {
    POSE(0x1A, 0x0F, 0), POSE(6, 0x10, 0), POSE(4, 0x11, 0), POSE(2, 0x12, 0),
    POSE(4, 0x11, 0),    POSE(6, 0x10, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180D18[] = {POSE(1, 0x13, 0), POSE_LOOP(0)};
#if STAGE != STAGE_ST0
static AnimateEntityFrame D_80180D1C[] = {
    POSE(5, 0x2A, 0), POSE(5, 0x2B, 0), POSE(5, 0x2C, 0),
    POSE(5, 0x2D, 0), POSE(5, 0x2E, 0), POSE(5, 0x2F, 0),
    POSE(5, 0x30, 0), POSE(5, 0x31, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180D30[] = {
    POSE(5, 0x32, 0), POSE(5, 0x33, 0), POSE(5, 0x34, 0),
    POSE(5, 0x35, 0), POSE(5, 0x36, 0), POSE(5, 0x37, 0),
    POSE(5, 0x38, 0), POSE(5, 0x39, 0), POSE_LOOP(0)};
#else
static AnimateEntityFrame D_80180D1C[] = {POSE(5, 0x19, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180D30[] = {POSE(5, 0x18, 0), POSE_LOOP(0)};
#endif
static AnimateEntityFrame D_80180D44[] = {
    POSE(5, 0x3A, 0), POSE(5, 0x3B, 0), POSE(5, 0x3C, 0),
    POSE(5, 0x3D, 0), POSE(5, 0x3E, 0), POSE(5, 0x3F, 0),
    POSE(5, 0x40, 0), POSE(5, 0x41, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180D58[] = {
    POSE(5, 0x42, 0), POSE(5, 0x43, 0), POSE(5, 0x44, 0),
    POSE(5, 0x45, 0), POSE(5, 0x46, 0), POSE(5, 0x47, 0),
    POSE(5, 0x48, 0), POSE(5, 0x49, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180D6C[] = {
    POSE(5, 0x4A, 0), POSE(5, 0x4B, 0), POSE(5, 0x4C, 0),
    POSE(5, 0x4D, 0), POSE(5, 0x4E, 0), POSE(5, 0x4F, 0),
    POSE(5, 0x50, 0), POSE(5, 0x51, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180D80[] = {
    POSE(5, 0x52, 0), POSE(5, 0x53, 0), POSE(5, 0x54, 0),
    POSE(5, 0x55, 0), POSE(5, 0x56, 0), POSE(5, 0x57, 0),
    POSE(5, 0x58, 0), POSE(5, 0x59, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180D94[] = {
    POSE(5, 0x5A, 0), POSE(5, 0x5B, 0), POSE(5, 0x5C, 0),
    POSE(5, 0x5D, 0), POSE(5, 0x5E, 0), POSE(5, 0x5F, 0),
    POSE(5, 0x60, 0), POSE(5, 0x61, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180DA8[] = {
    POSE(5, 0x62, 0), POSE(5, 0x63, 0), POSE(5, 0x64, 0),
    POSE(5, 0x65, 0), POSE(5, 0x66, 0), POSE(5, 0x67, 0),
    POSE(5, 0x68, 0), POSE(5, 0x69, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_80180DBC[] = {
    POSE(5, 0x6A, 0), POSE(5, 0x6B, 0), POSE(5, 0x6C, 0),
    POSE(5, 0x6D, 0), POSE(5, 0x6E, 0), POSE(5, 0x6F, 0),
    POSE(5, 0x70, 0), POSE(5, 0x71, 0), POSE_LOOP(0)};
#if STAGE != STAGE_ST0
static AnimateEntityFrame D_80180DD0[] = {POSE(1, 0x8F, 0), POSE_LOOP(0)};
#endif
static s8 unusedStuff[] = {-4, -4, 4, -4, -4, 4, 4, 4, 0x80, 0x00};
static u16 aluric_subweapons_idx[] = {1, 2, 4, 3, 6, 5, 7, 8, 9};
static u16 aluric_subweapons_id[] = {0, 14, 15, 17, 16, 19, 18, 20, 21, 22};

// Gold appears up here on PSX, down lower on PSP
#if TARGET != TARGET_PSP && STAGE != STAGE_ST0
const char* g_goldCollectTexts[] = {
    _S("$1"),   _S("$25"),  _S("$50"),   _S("$100"),  _S("$250"),
    _S("$400"), _S("$700"), _S("$1000"), _S("$2000"), _S("$5000"),
};
static u32 c_GoldPrizes[] = {1, 25, 50, 100, 250, 400, 700, 1000, 2000, 5000};
#endif

#if STAGE == STAGE_ST0
static u32 c_GoldPrizes[] = {1, 5, 10, 20, 40, 70, 100, 200, 400, 1000};
#endif

AnimateEntityFrame* g_SubweaponAnimPrizeDrop[] = {
    D_80180C94, D_80180C98, D_80180CC4, D_80180CD4, D_80180CD8,
    D_80180CDC, D_80180CE0, D_80180CE4, D_80180CE8, D_80180CEC,
    D_80180CF0, D_80180CF4, D_80180D08, D_80180D18,
#if STAGE != STAGE_ST0
    D_80180D58, D_80180D44, D_80180D1C, D_80180D30, D_80180D6C,
    D_80180D80, D_80180D94, D_80180DA8, D_80180DBC, D_80180DD0,
#else
    D_80180D1C, D_80180D1C, D_80180D1C, D_80180D30, D_80180D1C,
    D_80180D1C, D_80180D1C, D_80180D1C, D_80180D1C,
#endif
};

#if (TARGET == TARGET_PSP || defined(USE_PLAYER_MARIA)) && STAGE != STAGE_ST0
// Maria's animal from a pickup (14..22) and the pickup of an animal (0..4)
static u16 maria_subweapons_idx[] = {1, 2, 4, 3, 0, 0, 0, 0, 0};
static u16 maria_subweapons_id[] = {19, 14, 15, 17, 16};
#if TARGET != TARGET_PSP
void func_psp_090E4C90(void); // 5F60C.c: the HUD copy of her second slot
#endif
#endif

#if (TARGET == TARGET_PSP || defined(USE_PLAYER_MARIA)) && STAGE != STAGE_ST0
static AnimateEntityFrame D_psp_09246398[] = {
    POSE(5, 0xA1, 0), POSE(5, 0xA2, 0), POSE(5, 0xA3, 0),
    POSE(5, 0xA4, 0), POSE(5, 0xA5, 0), POSE(5, 0xA6, 0),
    POSE(5, 0xA7, 0), POSE(5, 0xA8, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_psp_092463B0[] = {
    POSE(5, 0xA9, 0), POSE(5, 0xAA, 0), POSE(5, 0xAB, 0),
    POSE(5, 0xAC, 0), POSE(5, 0xAD, 0), POSE(5, 0xAE, 0),
    POSE(5, 0xAF, 0), POSE(5, 0xB0, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_psp_092463C8[] = {
    POSE(5, 0xB1, 0), POSE(5, 0xB2, 0), POSE(5, 0xB3, 0),
    POSE(5, 0xB4, 0), POSE(5, 0xB5, 0), POSE(5, 0xB6, 0),
    POSE(5, 0xB7, 0), POSE(5, 0xB8, 0), POSE_LOOP(0)};
static AnimateEntityFrame D_psp_092463E0[] = {
    POSE(5, 0xB9, 0), POSE(5, 0xBA, 0), POSE(5, 0xBB, 0),
    POSE(5, 0xBC, 0), POSE(5, 0xBD, 0), POSE(5, 0xBE, 0),
    POSE(5, 0xBF, 0), POSE(5, 0xC0, 0), POSE_LOOP(0)};
AnimateEntityFrame* g_MariaSubweaponAnimPrizeDrop[] = {
    D_80180C94,     D_80180C98,     D_80180CC4,     D_80180CD4, D_80180CD8,
    D_80180CDC,     D_80180CE0,     D_80180CE4,     D_80180CE8, D_80180CEC,
    D_80180CF0,     D_80180CF4,     D_80180D08,     D_80180D18, D_psp_09246398,
    D_psp_092463B0, D_psp_092463E0, D_psp_092463C8, D_80180C94, D_80180D80,
    D_80180C94,     D_80180C94,     D_80180C94,     D_80180DD0,
};
#endif

#if TARGET == TARGET_PSP && STAGE != STAGE_ST0
#if STAGE != STAGE_ST0
const char* g_goldCollectTexts[] = {GOLD_COLLECT_TEXT};
static u32 c_GoldPrizes[] = {1, 25, 50, 100, 250, 400, 700, 1000, 2000, 5000};
#else
static u32 c_GoldPrizes[] = {1, 5, 10, 20, 40, 70, 100, 200, 400, 1000};
#endif

#endif

static s16 g_PrizeDropCollisionOffsets[] = {-6, 4, 0, -8};
#if VERSION >= VER_BETA_HD && STAGE != STAGE_ST0
// Note that this array is in data. MAD/ST0 have it in rodata.
s8 c_HeartPrizes[] = {1, 5};
#endif

static void PrizeDropFall(void) {
    if (g_CurrentEntity->velocityY >= 0) {
        g_CurrentEntity->ext.equipItemDrop.fallSpeed +=
            g_CurrentEntity->ext.equipItemDrop.gravity;
        g_CurrentEntity->velocityX =
            g_CurrentEntity->ext.equipItemDrop.fallSpeed;
        if (g_CurrentEntity->velocityX == FIX(1) ||
            g_CurrentEntity->velocityX == FIX(-1)) {
            g_CurrentEntity->ext.equipItemDrop.gravity =
                -g_CurrentEntity->ext.equipItemDrop.gravity;
        }
    }

    if (g_CurrentEntity->velocityY < FIX(0.25)) {
        g_CurrentEntity->velocityY += FIX(0.125);
    }
}

static void PrizeDropFall2(u16 arg0) {
    Collider collider;

    if (g_CurrentEntity->velocityX < 0) {
        g_api.CheckCollision(g_CurrentEntity->posX.i.hi,
                             g_CurrentEntity->posY.i.hi - 7, &collider, 0);
        if (collider.effects & EFFECT_NOTHROUGH) {
            g_CurrentEntity->velocityY = 0;
        }
    }

    g_api.CheckCollision(g_CurrentEntity->posX.i.hi,
                         g_CurrentEntity->posY.i.hi + 7, &collider, 0);

    if (arg0) {
        if (!(collider.effects & EFFECT_NOTHROUGH)) {
            MoveEntity();
            FallEntity();
            return;
        }

        g_CurrentEntity->velocityX = 0;
        g_CurrentEntity->velocityY = 0;

        if (collider.effects & EFFECT_SINK) {
            g_CurrentEntity->posY.val += FIX(0.125);
            return;
        }

        g_CurrentEntity->posY.i.hi += collider.unk18;
        return;
    }

    if (!(collider.effects & EFFECT_NOTHROUGH)) {
        MoveEntity();
        PrizeDropFall();
    }
}

// This function is messy, maybe there's a better way.
static void CollectHeart(u16 heartIdx) {
#if VERSION < VER_BETA_HD || STAGE == STAGE_ST0
    s8 heartPrizes[2] = {0x01, 0x05};
    s8 mad_unknown[2] = {0x01, 0x02};
#else
#define heartPrizes c_HeartPrizes
#endif

    g_api.PlaySfx(SFX_HEART_PICKUP);
    g_Status.hearts += heartPrizes[heartIdx];

    if (g_Status.hearts > g_Status.heartsMax) {
        g_Status.hearts = g_Status.heartsMax;
    }

    DestroyEntity(g_CurrentEntity);
}

static s32 g_ExplosionYVelocities[] = {
    FIX(-1.0), FIX(-1.5), FIX(-1.5), FIX(-1.5), FIX(-3.0)};

static AnimateEntityFrame anim_small[] = {
    POSE(2, 1, 0), POSE(2, 2, 0), POSE(2, 3, 0), POSE(2, 4, 0), POSE(2, 5, 0),
    POSE(2, 6, 0), POSE(2, 7, 0), POSE(2, 8, 0), POSE_LOOP(0)};

AnimateEntityFrame g_bigRedFireballAnim[] = {
    POSE(1, 9, 0),  POSE(2, 10, 0), POSE(2, 11, 0), POSE(2, 12, 0),
    POSE(2, 13, 0), POSE(2, 14, 0), POSE(2, 15, 0), POSE(2, 16, 0),
    POSE(2, 17, 0), POSE(2, 18, 0), POSE(3, 19, 0), POSE(4, 20, 0),
    POSE_LOOP(0)};

static AnimateEntityFrame anim_small_multiple[] = {
    POSE(2, 0x15, 0), POSE(2, 0x16, 0), POSE(2, 0x17, 0), POSE(2, 0x18, 0),
    POSE(2, 0x19, 0), POSE(2, 0x1A, 0), POSE(2, 0x1B, 0), POSE(2, 0x1C, 0),
    POSE(2, 0x1D, 0), POSE(2, 0x1E, 0), POSE(2, 0x1F, 0), POSE(2, 0x20, 0),
    POSE(2, 0x21, 0), POSE(2, 0x22, 0), POSE(2, 0x23, 0), POSE(2, 0x24, 0),
    POSE(2, 0x25, 0), POSE(2, 0x26, 0), POSE(2, 0x27, 0), POSE(2, 0x28, 0),
    POSE(2, 0x29, 0), POSE(2, 0x2A, 0), POSE_LOOP(0)};

AnimateEntityFrame g_explosionBigAnim[] = {
    POSE(2, 0x2B, 0), POSE(2, 0x2C, 0), POSE(2, 0x2D, 0), POSE(2, 0x2E, 0),
    POSE(2, 0x2F, 0), POSE(2, 0x30, 0), POSE(2, 0x31, 0), POSE(2, 0x32, 0),
    POSE(2, 0x33, 0), POSE(2, 0x34, 0), POSE(2, 0x35, 0), POSE(2, 0x36, 0),
    POSE(2, 0x37, 0), POSE(2, 0x38, 0), POSE(2, 0x39, 0), POSE(2, 0x3A, 0),
    POSE(2, 0x3B, 0), POSE(2, 0x3C, 0), POSE(2, 0x3D, 0), POSE(2, 0x3E, 0),
    POSE(2, 0x3F, 0), POSE(2, 0x40, 0), POSE(2, 0x41, 0), POSE(2, 0x42, 0),
    POSE_LOOP(0)};

// This doesn't seem to be used in any of the currently decompiled code.
static AnimateEntityFrame D_80180F6C[] = {POSE(1, 0x43, 0), POSE_LOOP(0)};

static AnimateEntityFrame* g_ExplosionAnimations[] = {
    anim_small,         g_bigRedFireballAnim, anim_small_multiple,
    g_explosionBigAnim, D_80180F6C,
};

void CollectGold(u16 goldSize) {
    g_api.PlaySfx(SFX_GOLD_PICKUP);
    goldSize -= 2;
#ifdef PLATFORM_PSYZ
    // port: the gold multiplier cheat; the corner text keeps the base amount
    g_Status.gold += c_GoldPrizes[goldSize] * g_CheatMult[g_Cheat.goldMult];
#else
    g_Status.gold += c_GoldPrizes[goldSize];
#endif
    if (g_Status.gold > MAX_GOLD) {
        g_Status.gold = MAX_GOLD;
    }
#if STAGE != STAGE_ST0
    if (g_unkGraphicsStruct.BottomCornerTextTimer) {
        g_api.FreePrimitives(g_unkGraphicsStruct.BottomCornerTextPrims);
        g_unkGraphicsStruct.BottomCornerTextTimer = 0;
    }

    BottomCornerText(g_goldCollectTexts[goldSize], true);
    DestroyEntity(g_CurrentEntity);
#endif
}

#if VERSION < VER_BETA_HD || STAGE == STAGE_ST0
void func_801937BC(void) {}

void UnusedDestroyCurrentEntity(void) { DestroyEntity(g_CurrentEntity); }
#endif

#if (TARGET == TARGET_PSP || defined(USE_PLAYER_MARIA)) && STAGE != STAGE_ST0
#include "collect_subweapon_psp.h"
#else
#include "collect_subweapon.h"
#endif

#if STAGE != STAGE_ST0
void CollectHeartVessel(void) {
#if VERSION < VER_BETA_HD
    if (0) { // MAD doesn't need to test character, is always alucard
#else
    if (g_PlayableCharacter != PLAYER_ALUCARD) {
#endif
        g_api.PlaySfx(SFX_HEART_PICKUP);
        g_Status.hearts += HEART_VESSEL_RICHTER;

        if (g_Status.hearts > g_Status.heartsMax) {
            g_Status.hearts = g_Status.heartsMax;
        }
    } else {
        // Alucard's version
        g_api.PlaySfx(SFX_HEART_PICKUP);
        g_api.func_800FE044(HEART_VESSEL_INCREASE, 0x4000);
    }
    DestroyEntity(g_CurrentEntity);
}

static void CollectLifeVessel(void) {
    g_api.PlaySfx(SFX_HEART_PICKUP);
    g_api.func_800FE044(LIFE_VESSEL_INCREASE, 0x8000);
    DestroyEntity(g_CurrentEntity);
}
#endif

// MAD doesn't take an argument, others do
#if VERSION < VER_BETA_HD || (TARGET != TARGET_PSP && STAGE == STAGE_ST0)
static void CollectDummy(void) { DestroyEntity(g_CurrentEntity); }
// Extra unused function, putting it in this same if-block.
Entity* func_801939C4(void) {
    g_CurrentEntity->step = 3;
    g_CurrentEntity->params = 4;
    return g_CurrentEntity;
}
#else
static void CollectDummy(u16 id) { DestroyEntity(g_CurrentEntity); }
#endif

// if self->params & 0x8000 then the item will not disappear
// ST0 seems to contain the earliest known version of this entity.
// MAD has some very minor enhancements that brings it closer to the US build,
// such as Life/Heart upgrade drops.
// US essentially adds castle flags for unique drops
// PSP iterates on top of the US version by adding drops for Maria
// PSP ST0 iterates on top of ST0 with the only change on CollectDummy params
void EntityPrizeDrop(Entity* self) {
    Primitive* prim;
    u16 itemId;
    s16 index;
    s32 primIndex;
    Collider collider;

    // if self->params & 0x8000 then the item will not disappear
    itemId = self->params & 0x7FFF;
    if (self->step) {
#if (TARGET == TARGET_PSP || defined(USE_PLAYER_MARIA)) && STAGE != STAGE_ST0
        if (g_PlayableCharacter == PLAYER_MARIA) {
            AnimateEntity(g_MariaSubweaponAnimPrizeDrop[itemId], self);
        } else {
            AnimateEntity(g_SubweaponAnimPrizeDrop[itemId], self);
        }
#else
        AnimateEntity(g_SubweaponAnimPrizeDrop[itemId], self);
#endif
    }
#if VERSION >= VER_JP11 && TARGET != TARGET_PSP && STAGE != STAGE_ST0
    if (self->step > 1 && self->step < 5 && self->hitFlags) {
#else
    if (self->step && self->step < 5 && self->hitFlags) {
#endif
        self->step = 5;
    }
#if STAGE == STAGE_ST0
    self->palette = PAL_ALUCARD;
#else
    self->palette = 0;
#endif
    if (self->unk6D[0] >= 0x18 && !(g_GameTimer & 2) && self->params != 1) {
        self->palette = PAL_FLAG(PAL_FILL_WHITE);
    }
    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitObtainable);
        self->zPriority = g_unkGraphicsStruct.g_zEntityCenter - 0x14;
        self->blendMode = BLEND_NO;
#if STAGE == STAGE_ST0
        if (itemId > 22) {
#else
        if (itemId > 23) {
#endif
            itemId = self->params = 0;
        }

#if (TARGET == TARGET_PSP || defined(USE_PLAYER_MARIA)) && STAGE != STAGE_ST0
        if (g_PlayableCharacter == PLAYER_MARIA && itemId >= 0xE &&
            itemId < 23) {
            switch (itemId) {
            case 14:
                itemId = self->params = 15;
                break;
            case 15:
                itemId = self->params = 14;
                break;
            case 21:
                itemId = self->params = 16;
                break;
            case 17:
                itemId = self->params = 17;
                break;
            case 19:
                itemId = 19;
                self->params = 19;
                break;
            default:
                itemId = self->params = 0;
                break;
            }
        }

        if (itemId >= 14 && itemId < 23 &&
            g_PlayableCharacter != PLAYER_MARIA) {
            s32 subWeaponId = aluric_subweapons_id[g_Status.subWeapon];
            if (itemId == subWeaponId) {
                itemId = 1;
                self->params = 1;
            }
        }
#else
        if (itemId >= 14 && itemId < 23 &&
            itemId == aluric_subweapons_id[g_Status.subWeapon]) {
            itemId = 1;
            self->params = 1;
        }
#endif
        if (!itemId || itemId == 2) {
            self->hitboxWidth = 4;
        }
        break;
    case 1:
        g_api.CheckCollision(self->posX.i.hi, self->posY.i.hi, &collider, 0);
        if (collider.effects & EFFECT_NOTHROUGH_PLUS) {
            DestroyEntity(self);
        } else {
            self->step++;
#if VERSION >= VER_BETA_HD && STAGE != STAGE_ST0
            index = self->ext.equipItemDrop.castleFlag;
            if (index) {
                index--;
                g_CastleFlags[(index >> 3) + ENEMY_LIST_RAREDROP_1B0] |=
                    1 << (index & 7);
            }
#endif
        }
        if (!itemId) {
            self->ext.equipItemDrop.fallSpeed = FIX(-1);
            self->ext.equipItemDrop.gravity = 0x800;
        }
        break;
    case 2:
#if STAGE == STAGE_ST0 || VERSION < VER_BETA_MAD
        if (self->velocityX < 0) {
#else
        if (self->velocityY < 0) {
#endif
            g_api.CheckCollision(
                self->posX.i.hi, self->posY.i.hi - 7, &collider, 0);
            if (collider.effects & EFFECT_NOTHROUGH) {
                self->velocityY = 0;
            }
        }
        MoveEntity();
        g_api.CheckCollision(
            self->posX.i.hi, self->posY.i.hi + 7, &collider, 0);
        if (itemId) {
            if (collider.effects & EFFECT_NOTHROUGH && self->velocityY > 0) {
                self->velocityX = 0;
                self->velocityY = 0;
                self->posY.i.hi += collider.unk18;
                self->ext.equipItemDrop.aliveTimer = 0xF0;
                self->step++;
            } else {
                FallEntity();
            }
            CheckFieldCollision(g_PrizeDropCollisionOffsets, 2);
        } else if (collider.effects & EFFECT_NOTHROUGH) {
            self->posY.i.hi += collider.unk18;
            self->ext.equipItemDrop.aliveTimer = 0x60;
            self->step++;
        } else {
            PrizeDropFall();
        }
        break;
    case 3:
        PrizeDropFall2(itemId);
        if (!(self->params & 0x8000) && !--self->ext.equipItemDrop.aliveTimer) {
            if (itemId) {
                self->ext.equipItemDrop.aliveTimer = 80;
            } else {
                self->ext.equipItemDrop.aliveTimer = 64;
            }
            self->step++;
        }
        break;
    case 4:
        PrizeDropFall2(itemId);
        if (--self->ext.equipItemDrop.aliveTimer) {
            if (self->ext.equipItemDrop.aliveTimer & 2) {
                self->animCurFrame = 0;
            }
        } else {
            DestroyEntity(self);
            return;
        }
        break;
    case 5:
        if (itemId < 2) {
            CollectHeart(itemId);
        } else if (itemId < 12) {
            CollectGold(itemId);
#if STAGE != STAGE_ST0
        } else if (itemId == 12) {
            CollectHeartVessel();
#endif
        } else if (itemId < 14) {
#if VERSION < VER_BETA_HD || (TARGET != TARGET_PSP && STAGE == STAGE_ST0)
            // this is only allowed in BETA PSX and ST0 PSX, not on ST0 PSP
            // probably due to a compilation error fix
            CollectDummy();
#else
            CollectDummy(itemId);
#endif
        } else if (itemId < 23) {
            CollectSubweapon(itemId);
#if STAGE != STAGE_ST0
        } else if (itemId == 23) {
            CollectLifeVessel();
#endif
        } else {
            DestroyEntity(self);
            return;
        }
        break;
#if VERSION >= VER_BETA_HD && STAGE != STAGE_ST0
    case 6:
#endif
    case 7:
        switch (self->step_s) {
        case 0:
            self->animCurFrame = 0;
#if (TARGET == TARGET_PSP || defined(USE_PLAYER_MARIA)) && STAGE != STAGE_ST0
            if (itemId >= 14 && itemId < 23) {
                s32 subWeaponId;
                if (g_PlayableCharacter == PLAYER_MARIA) {
                    subWeaponId = maria_subweapons_id[g_Status.D_80097C40];
                    if (itemId == subWeaponId) {
                        itemId = 1;
                        self->params = 1;
                    }
                } else {
                    subWeaponId = aluric_subweapons_id[g_Status.subWeapon];
                    if (itemId == subWeaponId) {
                        itemId = 1;
                        self->params = 1;
                    }
                }
            }
#else
            if (itemId >= 14 && itemId < 23 &&
                itemId == aluric_subweapons_id[g_Status.subWeapon]) {
                itemId = 1;
                self->params = 1;
            }
#endif
            primIndex = g_api.AllocPrimitives(PRIM_GT4, 1);
            if (primIndex != -1) {
                self->primIndex = primIndex;
                self->flags |= FLAG_HAS_PRIMS;
                prim = &g_PrimBuf[primIndex];
                prim->tpage = 0x1A;
                prim->clut = 0x170;
#if VERSION < VER_BETA_HD || STAGE == STAGE_ST0
                prim->u0 = prim->u2 = 0;
                prim->u1 = prim->u3 = 0x20;
                prim->v0 = prim->v1 = 0;
                prim->v2 = prim->v3 = 0x20;
                PRED(prim) = 0x80;
                PGRN(prim) = 0x80;
                PBLU(prim) = 0x80;
#else
                prim->u0 = prim->u2 = prim->v0 = prim->v1 = 0;
                prim->u1 = prim->u3 = prim->v2 = prim->v3 = 0x20;
                PCOL(prim) = 0x80;
#endif
                prim->drawMode = DRAW_HIDE;
                prim->priority = self->zPriority + 1;
                self->step_s++;
            }
            break;
        case 1:
            MoveEntity();
            g_api.CheckCollision(
                self->posX.i.hi, self->posY.i.hi + 7, &collider, 0);
            if (collider.effects & EFFECT_NOTHROUGH && self->velocityY > 0) {
                self->velocityX = 0;
                self->velocityY = 0;
                self->posY.i.hi += collider.unk18;
                self->step_s++;
            } else {
                FallEntity();
            }
            CheckFieldCollision(g_PrizeDropCollisionOffsets, 2);
            self->animCurFrame = 0;
            if (self->ext.equipItemDrop.sparkleTimer) {
                self->ext.equipItemDrop.sparkleTimer--;
            } else {
                prim = &g_PrimBuf[self->primIndex];
                prim->x0 = prim->x2 = self->posX.i.hi - 1;
                prim->x1 = prim->x3 = self->posX.i.hi + 1;
                prim->y0 = prim->y1 = self->posY.i.hi - 1;
                prim->y2 = prim->y3 = self->posY.i.hi + 1;
                prim->drawMode = DRAW_TPAGE2 | DRAW_TPAGE | DRAW_COLORS |
                                 DRAW_UNK02 | DRAW_TRANSP;
            }
            break;
        case 2:
            PrizeDropFall2(itemId);
            prim = &g_PrimBuf[self->primIndex];
            self->ext.equipItemDrop.sparkleTimer++;
            if (self->ext.equipItemDrop.sparkleTimer < 17) {
                index = self->ext.equipItemDrop.sparkleTimer;
                self->animCurFrame = 0;
            } else {
                index = 32 - self->ext.equipItemDrop.sparkleTimer;
                PRED(prim) -= 8;
                PGRN(prim) -= 8;
                PBLU(prim) -= 8;
            }
            prim->x0 = prim->x2 = self->posX.i.hi - index;
            prim->x1 = prim->x3 = self->posX.i.hi + index;
            prim->y0 = prim->y1 = self->posY.i.hi - index;
            prim->y2 = prim->y3 = self->posY.i.hi + index;
            if (self->ext.equipItemDrop.sparkleTimer == 32) {
                g_api.FreePrimitives(self->primIndex);
                self->flags &= ~FLAG_HAS_PRIMS;
                self->ext.equipItemDrop.aliveTimer = 208;
                self->step = 3;
                self->step_s = 0;
            }
            break;
        }
        break;
    }
}

// params: (& 0xFF) The explosion type
//         (& 0xF0) These explosion types use a different (hardcoded) palette
//                  and drawMode
//         (& 0xFF00) If non-zero, ((& 0xFF00) >> 8) will override zPriority
void EntityExplosion(Entity* entity) {
    if (!entity->step) {
        InitializeEntity(g_EInitParticle);
        entity->pose = 0;
        entity->poseTimer = 0;
        entity->animSet = ANIMSET_DRA(2);
        entity->blendMode = BLEND_TRANSP | BLEND_ADD;
        if (entity->params & 0xF0) {
            entity->palette = PAL_FLAG(PAL_UNK_195);
            entity->blendMode = BLEND_TRANSP;
        }

        if (entity->params & 0xFF00) {
            entity->zPriority = (entity->params & 0xFF00) >> 8;
        }
        entity->params &= 15;
        entity->velocityY = g_ExplosionYVelocities[entity->params];
    } else {
        entity->posY.val += entity->velocityY;

        if (!AnimateEntity(g_ExplosionAnimations[entity->params], entity)) {
            DestroyEntity(entity);
        }
    }
}

// Weird difference here. These functions are not related.
// But MAD has one and not the other.
#if VERSION < VER_BETA_HD || STAGE == STAGE_ST0
static Point16 g_collectVelocity[] = {
    {0x0160, 0xFD20}, {0xFE80, 0xFC90}, {0x00E0, 0xFC20}, {0xFF40, 0xFD30},
    {0x0020, 0xFB60}, {0xFFC0, 0xFCC0}, {0x0090, 0xFC40}, {0xFFA0, 0xFC30},
};
// Also, this function is never called.
void Unreferenced_MAD_ST0_func(Entity* self) {
    if (self->step != 0) {
        if (self->posY.i.hi >= 0xF1) {
            DestroyEntity(self);
            return;
        }
        FallEntity();
        MoveEntity();
        return;
    }

    InitializeEntity(g_EInitBreakable);
    self->animCurFrame = self->ext.unusedMadST0.animframe;
    self->velocityX = g_collectVelocity[self->ext.unusedMadST0.velIndex].x;
    self->velocityY = g_collectVelocity[self->ext.unusedMadST0.velIndex].y;

    if (self->params != 0) {
        self->zPriority -= 1;
    }
}
#else
static void BlinkItem(Entity* self, u16 timer) {
    Primitive* prim;
    s32 temp;
    prim = &g_PrimBuf[self->primIndex];

    prim->x0 = prim->x2 = self->posX.i.hi - 7;
    prim->x1 = prim->x3 = prim->x0 + 14;

    prim->y0 = prim->y1 = self->posY.i.hi - 7;
    prim->y2 = prim->y3 = prim->y0 + 14;

    if (timer & 2) {
        PCOL(prim) = 0xFF;
    } else {
        PCOL(prim) = 0x80;
    }
}
#endif

#if TARGET == TARGET_PSP
char* obtainedStr;
#endif

void EntityEquipItemDrop(Entity* self) {
    Collider collider;
    Primitive* prim;
    s16 i;
    u16 itemId;
    s16 index;
    s32 primIndex;
    const char* name;

    itemId = self->params & 0x7FFF;
    if (
#if VERSION >= VER_JP11 && TARGET != TARGET_PSP && STAGE != STAGE_ST0
        self->step >= 2 &&
#else
        self->step &&
#endif
        self->step < 5 && self->hitFlags) {
        self->step = 5;
    }

    switch (self->step) {
    case 0:
#if VERSION >= VER_BETA_HD && STAGE != STAGE_ST0
        if (g_PlayableCharacter != PLAYER_ALUCARD) {
            self->params = 0;
            self->pfnUpdate = EntityPrizeDrop;
            self->entityId = 3;
            SetStep(0);
            EntityPrizeDrop(self);
            return;
        }
#endif
        InitializeEntity(g_EInitObtainable);
        self->ext.equipItemDrop.timer = 0;
        break;
    case 1:
        g_api.CheckCollision(self->posX.i.hi, self->posY.i.hi, &collider, 0);
        if (collider.effects & EFFECT_NOTHROUGH_PLUS) {
            DestroyEntity(self);
            break;
        }

        for (i = 0; i < LEN(g_ItemIconSlots); i++) {
            if (!g_ItemIconSlots[i]) {
                break;
            }
        }
        if (i >= LEN(g_ItemIconSlots)) {
            DestroyEntity(self);
            return;
        }
#if VERSION >= VER_BETA_HD && STAGE != STAGE_ST0
        index = self->ext.equipItemDrop.castleFlag;
        if (index) {
            index--;
            g_CastleFlags[(index >> 3) + ENEMY_LIST_RAREDROP_1B0] |=
                1 << (index & 7);
        }
#endif
        primIndex = g_api.AllocPrimitives(PRIM_GT4, 1);
        if (primIndex == -1) {
            DestroyEntity(self);
            return;
        }
        self->flags |= FLAG_HAS_PRIMS;
        self->primIndex = primIndex;
        g_ItemIconSlots[i] = 0x1E0;
#if VERSION >= VER_BETA_HD && STAGE != STAGE_ST0
        self->ext.equipItemDrop.iconSlot = i;
#endif
#ifdef PLATFORM_PSYZ
        if (itemId >= SATURN_DROP_BASE) { // the Saturn's own (items.h)
            g_api.LoadEquipIcon(
                g_api.equipDefs[SATURN_DROP_HAND(itemId)].icon,
                g_api.equipDefs[SATURN_DROP_HAND(itemId)].iconPalette, i);
        } else
#endif
        if (itemId < NUM_HAND_ITEMS) {
            g_api.LoadEquipIcon(g_api.equipDefs[itemId].icon,
                                g_api.equipDefs[itemId].iconPalette, i);
        } else {
            itemId -= NUM_HAND_ITEMS;
            g_api.LoadEquipIcon(g_api.accessoryDefs[itemId].icon,
                                g_api.accessoryDefs[itemId].iconPalette, i);
        }

        prim = &g_PrimBuf[primIndex];
        prim->tpage = 0x1A;
        prim->clut = i + 464;

#if TARGET == TARGET_PSP
        prim->u0 = prim->u2 = (i & 7) * 0x10 + 1;
        prim->u1 = prim->u3 = prim->u0 + 0xE;

        prim->v0 = prim->v1 = (i & 0x18) * 2 + 0x81;
#else
        prim->u0 = prim->u2 = (u8)(i & 7) * 0x10 + 1;
        prim->u1 = prim->u3 = prim->u0 + 0xE;

        prim->v0 = prim->v1 = (u8)(i & 0x18) * 2 + 0x81;
#endif
        prim->v2 = prim->v3 = prim->v0 + 0xE;

        prim->priority = 0x80;
        prim->drawMode = DRAW_UNK02 | DRAW_COLORS;

        self->ext.equipItemDrop.timer = 128;
        self->step++;
        break;
    case 2:
#if VERSION < VER_BETA_HD || STAGE == STAGE_ST0
        if (self->velocityX < 0) {
#else
        if (self->velocityY < 0) {
#endif
            g_api.CheckCollision(
                self->posX.i.hi, self->posY.i.hi - 7, &collider, 0);
            if (collider.effects & EFFECT_NOTHROUGH) {
                self->velocityY = 0;
            }
        }
        MoveEntity();
        g_api.CheckCollision(
            self->posX.i.hi, self->posY.i.hi + 7, &collider, 0);
        if ((collider.effects & EFFECT_NOTHROUGH) && self->velocityY > 0) {
            self->velocityX = 0;
            self->velocityY = 0;
            self->posY.i.hi += collider.unk18;
            self->ext.equipItemDrop.aliveTimer = 240;
            self->step++;
        } else {
            FallEntity();
        }
        CheckFieldCollision(g_PrizeDropCollisionOffsets, 2);
        break;
    case 3:
        PrizeDropFall2(1);
        if (!(self->params & 0x8000)) {
            if (!--self->ext.equipItemDrop.aliveTimer) {
                self->ext.equipItemDrop.aliveTimer = 80;
                self->step++;
            }
#if VERSION >= VER_BETA_HD && STAGE != STAGE_ST0
        } else {
            i = self->ext.equipItemDrop.iconSlot;
            g_ItemIconSlots[i] = 0x10;
#endif
        }
        break;
    case 4:
        PrizeDropFall2(1);
        if (--self->ext.equipItemDrop.aliveTimer) {
            prim = &g_PrimBuf[self->primIndex];
            if (self->ext.equipItemDrop.aliveTimer & 2) {
                prim->drawMode = DRAW_HIDE;
            } else {
                prim->drawMode = DRAW_UNK02;
            }
        } else {
            DestroyEntity(self);
        }
        break;
    case 5:
        if (g_unkGraphicsStruct.BottomCornerTextTimer) {
            g_api.FreePrimitives(g_unkGraphicsStruct.BottomCornerTextPrims);
            g_unkGraphicsStruct.BottomCornerTextTimer = 0;
        }
        g_api.PlaySfx(SFX_ITEM_PICKUP);
#ifdef PLATFORM_PSYZ
        if (itemId >= SATURN_DROP_BASE) { // the Saturn's own (items.h)
            name = g_api.equipDefs[SATURN_DROP_HAND(itemId)].name;
            g_api.AddToInventory(SATURN_DROP_HAND(itemId), EQUIP_HAND);
        } else
#endif
        if (itemId < NUM_HAND_ITEMS) {
            name = g_api.equipDefs[itemId].name;
            g_api.AddToInventory(itemId, EQUIP_HAND);
        } else {
            itemId -= NUM_HAND_ITEMS;
            name = g_api.accessoryDefs[itemId].name;
            g_api.AddToInventory(itemId, EQUIP_ARMOR);
        }
        BottomCornerText(name, true);
        DestroyEntity(self);
        break;
    }

    if (self->step > 1) {
#if VERSION < VER_BETA_HD || STAGE == STAGE_ST0
        prim = &g_PrimBuf[self->primIndex];
        prim->x0 = prim->x2 = self->posX.i.hi - 7;
        prim->x1 = prim->x3 = prim->x0 + 0xE;
        prim->y0 = prim->y1 = self->posY.i.hi - 7;
        prim->y2 = prim->y3 = prim->y0 + 0xE;
        if (self->ext.equipItemDrop.timer) {
            self->ext.equipItemDrop.timer--;
            if (self->ext.equipItemDrop.timer & 2) {
                PCOL(prim) = 0xFF;
            } else {
                PCOL(prim) = 0x80;
            }
        }
#else
        if (self->ext.equipItemDrop.timer) {
            self->ext.equipItemDrop.timer--;
        }
        BlinkItem(self, self->ext.equipItemDrop.timer);
#endif
    }
}

#if REGION != REGION_JP && STAGE != STAGE_ST0
#include "blit_char.h"
#endif

#if TARGET == TARGET_PSP && STAGE != STAGE_ST0
extern char* obtainedStr; // BSS
#else
const char* g_RelicOrbTexts[] = {
#if REGION == REGION_JP || STAGE == STAGE_ST0
    "を入手した"
#else
    "Obtained ",
#endif
};
#endif

s16 g_RelicOrbTextBg1EY[] = {16, 12, 8, 4, 0, -4, -8, -12};
s16 g_RelicOrbTextBg1SY[] = {-32, -26, -20, -13, -7, -1, 5, 12};
s16 g_RelicOrbTextBg2SY[] = {-16, -12, -8, -4, 0, 4, 8, 12};
s16 g_RelicOrbTextBg2EY[] = {32, 26, 20, 13, 7, 1, -5, -12};
#if STAGE != STAGE_ST0 && VERSION >= VER_BETA_MAD
s16 g_RelicOrbSparkleX[] = {-8, 4, -2, 8, 0, 4, -4, 2};
s16 g_RelicOrbSparkleY[] = {-2, 2, 4, -3, 0, 2, -4, 3};
#endif

extern u16 msgBoxTpage[0x600];

#if defined(PLATFORM_PSYZ) && STAGE != STAGE_ST0 && VERSION >= VER_BETA_MAD && \
    REGION != REGION_JP
// relic_hint: the description of the relic under the banner "Obtained NAME",
// in the same font (BlitChar) at full size, one or two lines, as part of the
// banner: the same entity, prims and lifetime. The textures go under the
// name's one in VRAM (y 0x110 and 0x120), the prims 7 and 8 are sprites: one
// texel is one pixel, so the text is not blurred.
// The description is the game's own text (g_api.relicDefs[].desc; uk: the
// swapped Shift-JIS text); ASCII digits and marks of the en text become the
// full width ones, which the font has.
#include "relic_title_hd.h"
// the title's row dissolve, for the text of the banner when it closes
#include "stage_name_dissolver.h"

#define RELIC_DESC 1
#define RELIC_DESC_PRIMS 9
#define RELIC_ANIM_PRIMS 7  // the sparkle loop at the end of the entity
#define RELIC_DESC_SRC 0xFA  // the text at full size: bytes of 2 px per row
// rows of a description line (texture, sprite, box) and the first glyph row
// that is copied: a serif cell has its 11 rows at the glyph rows 2..12
#define RELIC_DESC_LH (MSG_FONT_CELLS ? 12 : 16)
#define RELIC_DESC_ROW0 (MSG_FONT_CELLS ? 2 : 0)
// the box: the top edge is 0x9B and the ink of the name starts 7 rows under it
// (cell row 2). The lower edge goes 7 rows under the ink of the last line: the
// same margin on top and below. The ink ends (cell rows, 12x16 glyph, measured
// with the descenders of p and u) at row 15 in the name line and 14 in a
// description line; a serif cell has 11 rows (2..12). The stock box ends at
// 0xB3: PAD is how far the lower edge goes down (plus RELIC_DESC_LH for each
// description line), NAME_PAD when there is no description.
#define RELIC_NAME_INK_END (MSG_FONT_CELLS ? 13 : 15)
#define RELIC_DESC_INK_END (MSG_FONT_CELLS ? 13 : 14)
#define RELIC_DESC_PAD (RELIC_DESC_INK_END + 7 - RELIC_DESC_LH)
#define RELIC_NAME_PAD (RELIC_NAME_INK_END + 7 - 0xB3 + 0xA0)
#define RELIC_DESC_LINE 0x78 // the widest line: 240 px, the 4:3 screen less box
#define RELIC_DESC_ROW 0x80  // the line textures: bytes per row
#define RELIC_LETTER(c)                                                        \
    (((c) >= 'a' && (c) <= 'z') || ((c) >= 'A' && (c) <= 'Z'))
static u16 s_DescW[2]; // the width of each line in px, 0 = none

// the text as the codes BlitChar reads: letters and space are one byte, all
// the rest two (Shift-JIS; the digits and marks of ASCII become full width)
static void RelicDescCodes(const char* s, char* out, int max) {
    int n = 0;
    u8 c;
    for (; *s && n < max - 2; s++) {
        c = *s;
        if (RELIC_LETTER(c) || c == ' ') {
            out[n++] = c;
        } else if (c >= 0x81) {
            if (!s[1]) {
                break;
            }
            out[n++] = c;
            out[n++] = *++s;
        } else if (c >= '0' && c <= '9') {
            out[n++] = 0x82;
            out[n++] = 0x4F + (c - '0');
        } else {
            out[n++] = 0x81;
            out[n++] = c == '.'    ? 0x44
                       : c == ','  ? 0x43
                       : c == '-'  ? 0x5D
                       : c == '\'' ? 0x66
                       : c == '+'  ? 0x7B
                       : c == '!'  ? 0x49
                       : c == '?'  ? 0x48
                       : c == ':'  ? 0x46
                                   : 0x45;
        }
    }
    out[n] = 0;
}

// Blits the codes into pix (stride 0x100). The spaces are noted: the place
// before (spx) and after (spe) them, in bytes of 2 px. Returns the width.
static u16 RelicDescBlit(const char* a, const char* b, u8* pix, const char** sp,
                         u16* spx, u16* spe, int* n) {
    u16 x = 0;
    char tmp[2];
    while (a < b && x < RELIC_DESC_SRC) {
        if (*a == ' ') {
            if (*n < 24) {
                sp[*n] = a;
                spx[*n] = x;
            }
            a = BlitChar(a, &x, pix, 0x100);
            if (*n < 24) {
                spe[(*n)++] = x;
            }
        } else {
            tmp[0] = a[0];
            tmp[1] = a[1];
            BlitChar(tmp, &x, pix, 0x100);
            a += RELIC_LETTER(*a) ? 1 : 2;
            // BlitChar skips the pair after a closing quote (81 68 81 68)
            if ((u8)tmp[0] == 0x81 && (u8)tmp[1] == 0x68 && a + 1 < b) {
                a += 2;
            }
        }
    }
    return x;
}

// The columns x0..x1 (bytes) of the rows of src into dst, as they are (no
// scaling, so no blur). Returns the width in px.
static u16 RelicDescCopy(const u8* src, u16 x0, u16 x1, u8* dst) {
    u16 n = MIN(x1 - x0, RELIC_DESC_ROW - 2), y;
    for (y = 0; y < RELIC_DESC_LH; y++) {
        memcpy(dst + y * RELIC_DESC_ROW,
               src + (y + RELIC_DESC_ROW0) * 0x100 + x0, n);
    }
    return n * 2;
}

// Builds the textures of the lines (VRAM y 0x110, 0x120). The name texture is
// in the VRAM already, so g_Pix[0] is free: the text goes full size into the
// first 0x1000 bytes, the lines after them.
static void RelicDescBuild(const char* desc) {
    char codes[96];
    const char* sp[24];
    u16 spx[24], spe[24], total, mid;
    int n = 0, i, best = 0;
    u8* scr = g_Pix[0];
    u8* l1 = g_Pix[0] + 0x1000;
    u8* l2 = g_Pix[0] + 0x1800;
    const char* end;

    s_DescW[0] = s_DescW[1] = 0;
    if (!desc || !*desc) {
        return;
    }
    RelicDescCodes(desc, codes, sizeof(codes));
    end = codes + strlen(codes);
    for (i = 0; i < 0x2000; i++) {
        scr[i] = 0;
    }
    total = RelicDescBlit(codes, end, scr, sp, spx, spe, &n);
    if (total <= RELIC_DESC_LINE || n == 0) {
        s_DescW[0] = RelicDescCopy(scr, 0, total, l1);
    } else { // two lines: cut at the space nearest to the middle
        mid = total / 2;
        for (i = 1; i < n; i++) {
            if (abs((int)spx[i] - mid) < abs((int)spx[best] - mid)) {
                best = i;
            }
        }
        s_DescW[0] = RelicDescCopy(scr, 0, spx[best], l1);
        s_DescW[1] = RelicDescCopy(scr, spe[best], total, l2);
    }
    LoadTPage((u_long*)l1, 0, 0, 0, 0x110, RELIC_DESC_ROW * 2, RELIC_DESC_LH);
    if (s_DescW[1]) {
        LoadTPage((u_long*)l2, 0, 0, 0, 0x120, RELIC_DESC_ROW * 2,
                  RELIC_DESC_LH);
    }
}

// The sprites of the lines (the 8th and the 9th prim): centred under the
// banner, hidden until the banner shows (step 9).
static void RelicDescPrims(Primitive* prim) {
    int i, k, w, x, y;
    for (i = 0; i < 7; i++) {
        prim = prim->next;
    }
    for (k = 0; k < 2; k++, prim = prim->next) {
        prim->drawMode = DRAW_HIDE;
        if (!s_DescW[k]) {
            continue;
        }
        w = s_DescW[k];
        x = 0x80 - w / 2;
        y = 0xB3 + k * RELIC_DESC_LH;
        prim->type = PRIM_SPRT;
        prim->tpage = 0x10;
        prim->clut = PAL_UNK_1A1;
        prim->u0 = 0;
        prim->v0 = 0x10 + k * 0x10;
        prim->u1 = w;
        prim->v1 = RELIC_DESC_LH;
        prim->x0 = x;
        prim->y0 = y;
        PCOL(prim) = 0x80;
        prim->priority = 0x1FE;
    }
}

// The banner closes as the area name does (e_stage_name_us.h): the text
// breaks into rows of 1 px (StageNamePopupDissolver, 112 frames), then the box
// shrinks. A new prim list: the two box prims and one prim per text row.
static void RelicRow(Primitive* p, int x, int y, int w, int u, int uw, int v) {
    p->tpage = 0x10;
    p->clut = PAL_UNK_1A1;
    p->priority = 0x1FE;
    p->u0 = p->u2 = u;
    p->u1 = p->u3 = u + uw;
    p->v0 = p->v1 = v;
    p->v2 = p->v3 = v + 1;
    p->x0 = p->x2 = x;
    p->x1 = p->x3 = x + w;
    p->y0 = p->y1 = y;
    p->y2 = p->y3 = y + 1;
}

// The pixel text appears as the area name does: it brightens 3 a frame for
// the 43 frames of the outline (RelicTitleHdDraw), in the CLUT that blends,
// then takes the stock look. The HD outline has no pixel layer of its own.
static void RelicPixelFadeIn(Primitive* prim, int timer) {
    if (prim->drawMode == DRAW_HIDE) {
        return;
    }
    if (timer < 43) {
        prim->clut = PAL_UNK_19F;
        PCOL(prim) = 3 * (timer + 1);
        prim->drawMode = DRAW_TPAGE2 | DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;
    } else {
        prim->clut = PAL_UNK_1A1;
        PCOL(prim) = 0x80;
    }
}

static bool RelicDissolveStart(Entity* self) {
    Primitive* old = &g_PrimBuf[self->primIndex];
    const bool hd = self->step_s == 2 && RelicTitleHdReady();
    const int lines = hd ? (s_DescW[0] != 0)
                         : (s_DescW[0] != 0) + (s_DescW[1] != 0);
    const int lineH = hd ? 16 : RELIC_DESC_LH;
    const int rows = 16 + lines * lineH;
    Primitive* prim;
    Primitive* box;
    s32 primIndex;
    int i, k, w;

    primIndex = g_api.AllocPrimitives(PRIM_GT4, 2 + rows);
    if (primIndex == -1) {
        return false;
    }
    prim = &g_PrimBuf[primIndex];
    for (i = 0, box = old->next; i < 2; i++, box = box->next) {
        Primitive* next = prim->next;
        *prim = *box;
        prim->next = next;
        prim = next;
    }
    for (i = 0; i < rows; i++, prim = prim->next) {
        k = i < 16 ? 0 : (i - 16) / lineH; // the description line
        if (hd) {
            // the fill bands of the atlas: 0 name, 2 description
            RelicRow(prim, (256 - RELIC_HD_SPRITE_W) / 2,
                     i < 16 ? 0xA0 + i : 0xB3 + i - 16, RELIC_HD_SPRITE_W,
                     4 * RELIC_HD_KEY_X, 4,
                     (RELIC_HD_KEY_Y & 0xFF) + (i < 16 ? i : 32 + i - 16));
        } else if (i < 16) {
            RelicRow(prim, old->x0, 0xA0 + i, old->u1, 0, old->u1, i);
        } else {
            w = s_DescW[k];
            RelicRow(prim, 0x80 - w / 2, 0xB3 + i - 16, w, 0, w,
                     0x10 + k * 0x10 + (i - 16) % lineH);
        }
        if (!hd) {
            // the title's CLUT blends: the rows fade out, not to black
            prim->clut = PAL_UNK_19F;
        }
        PGREY(prim, 0) = PGREY(prim, 1) = PGREY(prim, 2) = PGREY(prim, 3) = 128;
        // the title's stagger: the upper half goes right, the lower left
        prim->p1 = i < rows / 2 ? i * 4 : -((rows - i) * 4);
        prim->p3 = 0;
        prim->drawMode = DRAW_TPAGE2 | DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;
    }
    g_api.FreePrimitives(self->primIndex);
    self->primIndex = primIndex;
    return true;
}
#else
#define RELIC_ANIM_PRIMS 0x7FFF
#endif

#if defined(PLATFORM_PSYZ) && defined(STAGE_IS_NZ0)
void EntityRelicOrb(Entity* self);

static bool GardenHatchBannerReady(void) {
    Entity* e;

    for (e = &g_Entities[STAGE_ENTITY_START]; e < &g_Entities[TOTAL_ENTITY_COUNT];
         e++) {
        if (e->pfnUpdate == EntityRelicOrb &&
            e->entityId != E_GARDEN_HATCH_MESSAGE &&
            (e->step >= 5 || (e->step && e->hitFlags))) {
            return false;
        }
    }
    return true;
}

static void RelicTakesBannerPriority(void) {
    Entity* e;

    for (e = &g_Entities[224]; e < &g_Entities[256]; e++) {
        if (e->entityId != E_GARDEN_HATCH_MESSAGE || !e->step) {
            continue;
        }
        g_api.FreePrimitives(e->primIndex);
        e->flags &= ~FLAG_HAS_PRIMS;
        e->step = 0;
        return;
    }
}
#endif

// params: (& 0x7FFF) Relic ID
void EntityRelicOrb(Entity* self) {
#if STAGE == STAGE_ST0 || VERSION < VER_BETA_MAD
    const int PrimCount = 3;
#elif defined(RELIC_DESC)
    const int PrimCount = RELIC_DESC_PRIMS;
#else
    const int PrimCount = 7;
#endif
    // prim 0: green rectangle for Obtained text bg
    // prim 1: blue rectangle for Obtained text bg

#if VERSION < VER_BETA_HD || STAGE == STAGE_ST0
    const int MaxItemSlots = LEN(g_ItemIconSlots);
#else
    const int MaxItemSlots = LEN(g_ItemIconSlots) - 1;
#endif
    u16 relicId;
#if VERSION == VER_BETA_TEK || TARGET == TARGET_PSP || STAGE == STAGE_ST0
    u16 isObtainedTextStored;
#else
    bool isObtainedTextStored;
#endif
#ifdef PLATFORM_PSYZ
#ifdef STAGE_IS_NZ0
    const bool gardenBanner = self->entityId == E_GARDEN_HATCH_MESSAGE;
#else
    const bool gardenBanner = false;
#endif
#endif
    RECT rect;
    Primitive* prim;
    const char* msg;
    s32 primIndex;
    s16 iconSlot;
    s32 i;
    u8* chPix;
    u16 var_s8;
    u16 msgLen;
#ifdef PLATFORM_PSYZ
    u8 relicQuoted, relicUk;
    char relicPre[32];
#endif

    // unnamed variables
    u8* var_v0_5;
    u16 var_s2;
#if TARGET == TARGET_PSP
    char sp34[0x100];
#endif

// The unk7C variable matches different other variables
// in different versions. We use this as a hack to match everywhere.
#if STAGE == STAGE_ST0 || VERSION < VER_BETA_MAD
#define orbUnk7C isObtainedTextStored
#else
#define orbUnk7C var_s2
#endif

#if REGION == REGION_JP || STAGE == STAGE_ST0
    u16 vramX;
    u16* chPixSrc;
    u16* chPixDst;
    u16 ch;
#endif

    relicId = self->params & 0x7FFF;
    if (self->step && self->step < 5 && self->hitFlags) {
        self->step = 5;
    }

    switch (self->step) {
    case 0:
#if defined(PLATFORM_PSYZ) && defined(STAGE_IS_NZ0)
        if (gardenBanner) {
            if (!GardenHatchBannerReady()) {
                return;
            }
            primIndex = g_api.AllocPrimitives(PRIM_GT4, PrimCount);
            if (primIndex == -1) {
                return;
            }
            self->primIndex = primIndex;
            self->flags = FLAG_HAS_PRIMS | FLAG_UNK_10000;
            for (prim = &g_PrimBuf[primIndex]; prim != NULL; prim = prim->next) {
                prim->drawMode = DRAW_HIDE;
            }
            if (g_unkGraphicsStruct.BottomCornerTextTimer) {
                g_api.FreePrimitives(g_unkGraphicsStruct.BottomCornerTextPrims);
                g_unkGraphicsStruct.BottomCornerTextTimer = 0;
            }
            self->step = 5;
            return;
        }
#endif
#if STAGE != STAGE_ST0
        // If the relic was previously obtained, do not spawn it.
        if (g_Status.relics[relicId] & RELIC_FLAG_FOUND) {
            DestroyEntity(self);
            return;
        }
#endif
        InitializeEntity(g_EInitObtainable);
        for (iconSlot = 0; iconSlot < MaxItemSlots; iconSlot++) {
            if (!g_ItemIconSlots[iconSlot]) {
                break;
            }
        }

        if (iconSlot >= MaxItemSlots) {
            self->step = 0;
            return;
        }

        primIndex = g_api.AllocPrimitives(PRIM_GT4, PrimCount);
        if (primIndex == -1) {
            self->step = 0;
            return;
        }
        self->flags |= FLAG_HAS_PRIMS;
        self->primIndex = primIndex;
#if STAGE == STAGE_ST0
        g_api.LoadEquipIcon(g_api.equipDefs[relicId].icon,
                            g_api.equipDefs[relicId].iconPalette, iconSlot);
#elif VERSION < VER_BETA_MAD
        // TEK relics have no icon yet, they all borrow the one of equipment 3
        self->ext.relicOrb.iconSlot = iconSlot;
        g_api.LoadEquipIcon(
            g_api.equipDefs[3].icon, g_api.equipDefs[3].iconPalette, iconSlot);
#else
        self->ext.relicOrb.iconSlot = iconSlot;
#if VERSION >= VER_BETA_HD
        g_ItemIconSlots[iconSlot] = 0x10;
#endif
        g_api.LoadEquipIcon(g_api.relicDefs[relicId].icon,
                            g_api.relicDefs[relicId].iconPalette, iconSlot);
#endif
        prim = &g_PrimBuf[primIndex];
        for (i = 0; prim != NULL; i++) {
            if (i != 0) {
#if STAGE == STAGE_ST0 || VERSION < VER_BETA_MAD
                prim->type = PRIM_G4;
#endif
                prim->drawMode = DRAW_HIDE;
            } else {
                prim->tpage = 0x1A;
                prim->clut = iconSlot + 0x1D0;
                // Pulls iconSlot & 0b00111
                prim->u0 = prim->u2 = ((iconSlot & 7) << 4) + 1;
                prim->u1 = prim->u3 = prim->u0 + 14;
                // Pulls iconSlot & 0b11000
                prim->v0 = prim->v1 = ((iconSlot & 24) << 1) + 0x81;
                prim->v2 = prim->v3 = prim->v0 + 14;
#if STAGE != STAGE_ST0 && VERSION >= VER_BETA_MAD
                prim->drawMode = DRAW_COLORS | DRAW_UNK02;
#else
                prim->drawMode = DRAW_UNK02;
#endif
            }
#if STAGE == STAGE_ST0 || VERSION < VER_BETA_MAD
            prim->priority = 0xC0;
#else
            prim->priority = 0x7E;
#endif
            prim = prim->next;
        }
#if STAGE != STAGE_ST0 && VERSION >= VER_BETA_MAD
        self->posY.i.lo = 0x8000;
        self->velocityY = FIX(0.25);
        self->ext.relicOrb.floatTimer = 64;
        self->ext.relicOrb.yFloatSpeed = -FIX(0.0078125);
#endif
        break;
#if VERSION < VER_BETA_MAD
    case 1:
        iconSlot = self->ext.relicOrb.iconSlot;
        g_ItemIconSlots[iconSlot] = 0x10;
        break;
#elif STAGE != STAGE_ST0
    case 1:
        // The relic floats in the air
        self->velocityY += self->ext.relicOrb.yFloatSpeed;
        if (!--self->ext.relicOrb.floatTimer) {
            self->ext.relicOrb.floatTimer = 64;
            self->ext.relicOrb.yFloatSpeed = -self->ext.relicOrb.yFloatSpeed;
        }
        MoveEntity();
        iconSlot = self->ext.relicOrb.iconSlot;
        g_ItemIconSlots[iconSlot] = 0x10;
        break;
#endif
    case 5:
#if defined(PLATFORM_PSYZ) && defined(STAGE_IS_NZ0)
        if (!gardenBanner) {
            RelicTakesBannerPriority();
#endif
#if STAGE != STAGE_ST0
        g_api.func_800FE044(relicId, 0x2000);
#if VERSION >= VER_BETA_HD
        msg = g_api.relicDefs[relicId].name;
        if (relicId >= RELIC_SWORD_CARD && relicId < RELIC_FAERIE_CARD) {
            g_Status.relics[relicId] ^= RELIC_FLAG_ACTIVE;
        }
#endif
        self->flags |= FLAG_UNK_10000;
#else
        g_api.PlaySfx(SFX_UNK_618);

        g_Status.relics[relicId] = 3;
#endif

#if defined(PLATFORM_PSYZ) && defined(STAGE_IS_NZ0)
        }
#endif
        // Reserve space in the VRAM to store the pre-render texture with the
        // "obtained" relic message
        rect.x = 0;
        rect.y = 256;
        rect.w = 64;
        rect.h = 16;
        ClearImage(&rect, 0, 0, 0);

        prim = &g_PrimBuf[self->primIndex];
#if STAGE == STAGE_ST0 || VERSION < VER_BETA_MAD
        for (i = 0; prim != NULL; i++) {
#else
        for (i = 0; i < 3; i++) {
#endif
            if (i == 0) {
                prim->type = PRIM_SPRT;
                prim->tpage = 0x10;
                prim->x0 = 0x10;
                prim->y0 = 0xA0;
                prim->u0 = 0;
                prim->v0 = 0;
                prim->u1 = 0xF0;
                prim->v1 = 0x10;
#if STAGE == STAGE_ST0
                prim->clut = 0x1F8;
#else
                prim->clut = PAL_UNK_1A1;
#endif
                prim->priority = 0x1FE;
                prim->drawMode = DRAW_HIDE;
            } else {
#if STAGE != STAGE_ST0 && VERSION >= VER_BETA_MAD
                prim->type = PRIM_G4;
#endif
                prim->x0 = prim->x1 = prim->x2 = prim->x3 = 0x80;
                prim->y0 = prim->y1 = prim->y2 = prim->y3 = 0xA7;
                PRED(prim) = 0;
                PGRN(prim) = 0;
                PBLU(prim) = 0;

                if (i == 1) {
                    PBLU(prim) = 0x80;
                } else {
                    PGRN(prim) = 0x80;
                }
                prim->priority = 0x1FD;
                prim->drawMode = DRAW_TPAGE | DRAW_TRANSP;
            }
            prim = prim->next;
        }

        self->step++;
        break;

    case 6:
        // This case creates the texture "Obtained RELIC_NAME" and stores it
        // in the VRAM
        msgLen = 0;
        var_s2 = 0;
        isObtainedTextStored = false;
#if TARGET == TARGET_PSP && STAGE != STAGE_ST0
        msg = g_api.relicDefs[relicId].name;
        switch (g_UserLanguage) {
        case LANG_EN:
        default:
            obtainedStr = "Obtained";
            break;
        case LANG_FR:
            obtainedStr = "Obtenu \xB1 ";
            break;
        case LANG_SP:
            obtainedStr = "Tienes";
            break;
        case LANG_GE:
            obtainedStr = "erhalten";
            break;
        case LANG_IT:
            obtainedStr = "Ottenuto";
            break;
        }

        if (g_UserLanguage != LANG_GE) {
            sprintf(&sp34, "%s %s", obtainedStr, msg);
        } else {
            sprintf(&sp34, "%s %s", msg, obtainedStr);
        }
        msgLen = strlen(sp34);
        BlitChar(&sp34[0], 0, 12, 0x100);
#elif REGION == REGION_JP || STAGE == STAGE_ST0
        vramX = 0;
        msg = g_api.relicDefs[relicId].name;
        while (true) {
            ch = *msg++;
            if (ch == 0) {
                if (isObtainedTextStored) {
                    break;
                }
                isObtainedTextStored = true;
                msg = g_RelicOrbTexts[0];
            } else {
                ch = (ch << 8) | *msg++;
                chPixSrc = g_api.func_80106A28(ch, 1);
                if (chPixSrc != NULL) {
                    chPixDst = &msgBoxTpage[msgLen * 0x30];
                    for (i = 0; i < 0x30; i++) {
                        *chPixDst++ = *chPixSrc++;
                    }
                    LoadTPage((u_long*)&msgBoxTpage[msgLen * 0x30], 0, 0, vramX,
                              0x100, 0xC, 0x10);
                    vramX += 3;
                    msgLen++;
                }
            }
        }
#else
    msg = LANG_SJIS(g_RelicOrbTexts[0]);
    chPix = g_Pix[0];
#ifdef PLATFORM_PSYZ
    if (gardenBanner) {
        msg = LANG_SJIS("Underground Garden open");
    }
    // uk: "Отримано «" NAME "»". The stock names start with a space (for the
    // relic list): it would make a double gap after the opening quote.
    relicUk = relicQuoted = !gardenBanner && msg != g_RelicOrbTexts[0];
relicRetry:
#endif
    var_v0_5 = (u8*)chPix;
    for (i = 0; i < 0xC00; i++) {
        *var_v0_5++ = 0;
    }

    msgLen = 0;
#ifdef PLATFORM_PSYZ
    // The retry above runs the loop again.
    isObtainedTextStored = gardenBanner;
#endif
    while (true) {
        if (*msg == 0) {
            if (isObtainedTextStored) {
#ifdef PLATFORM_PSYZ
                if (relicQuoted == 1) {
                    relicQuoted = 2;
                    msg = "\x81\xE2"; // the closing quote of the font
                    continue;
                }
#endif
                break;
            }
            msg = g_api.relicDefs[relicId].name;
#ifdef PLATFORM_PSYZ
            while (relicUk && *msg == ' ') {
                msg++;
            }
#endif
            isObtainedTextStored = true;
        } else {
            msg = BlitChar(msg, &msgLen, chPix, 0xC0);
        }
    }
#ifdef PLATFORM_PSYZ
    // a name too wide for the box and the screen (252 px) goes without quotes
    if (relicQuoted && msgLen > 0x7E) {
        strcpy(relicPre, LANG_SJIS(g_RelicOrbTexts[0]));
        relicPre[strlen(relicPre) - 2] = 0; // the opening quote
        msg = relicPre;
        relicQuoted = 0;
        goto relicRetry;
    }
#endif

#ifdef RELIC_DESC
    // Upload only the sampled page, keeping the stage title at VRAM x=64.
    for (i = 1; i < 0x10; i++) {
        memmove(chPix + i * 0x80, chPix + i * 0xC0, 0x80);
    }
    LoadTPage(chPix, 0, 0, 0, 0x100, 0x100, 0x10);
    self->step_s = RelicTitleHdLoad(gardenBanner ? RELIC_HD_GARDEN : relicId);
    RelicDescBuild(!gardenBanner && g_RelicHint ? g_api.relicDefs[relicId].desc
                                               : NULL);
    RelicDescPrims(&g_PrimBuf[self->primIndex]);
#else
    LoadTPage(chPix, 0, 0, 0, 0x100, 0x180, 0x10);
#endif
#endif
        self->ext.relicOrb.unk7E = msgLen;
        self->ext.relicOrb.unk7C = 0;
        self->step++;
        break;
    case 7:
        // Animates the blue/green rectangle for the Obtain text bg
#ifdef RELIC_DESC
        // the box of the area name: it grows from the middle, 8 px a frame to
        // each side and 4 px up and down; then the text (step 9)
        {
            s32 half = self->ext.relicOrb.unk7E; // the name, half in px
            s32 left, bottom;
            bool grows = false;

            // step_s: 0 no HD, 1 HD loaded (pixel text), 2 HD shown. Decide
            // once, so the box and step 9 agree. The HD description is
            // always one line (relic_title_hd.h).
            // Frame 8: the HD picture has had the time to load.
            if (++self->ext.relicOrb.unk7C == 8 && self->step_s &&
                RelicTitleHdReady()) {
                self->step_s = 2;
            }
            half = MAX(half, MAX(s_DescW[0], s_DescW[1]) / 2) + 6;
            half = CLAMP(half, 0x60, 0x7E); // stay inside the screen
            left = 0x80 - half;
            bottom = 0xB3 +
                     (s_DescW[0]
                          ? RELIC_DESC_LH *
                                    (s_DescW[1] && self->step_s != 2 ? 2 : 1) +
                                RELIC_DESC_PAD
                          : RELIC_NAME_PAD);
            prim = g_PrimBuf[self->primIndex].next;
            for (i = 0; i < 2; i++, prim = prim->next) {
                if (i == 0) {
                    prim->b0 = prim->b1 = 0; // blue below
                } else {
                    prim->g2 = prim->g3 = 0; // green on top, as the title
                }
                if (prim->y0 > 0x9B) {
                    prim->y0 = prim->y1 = MAX(prim->y0 - 4, 0x9B);
                    grows = true;
                }
                if (prim->y2 < bottom) {
                    prim->y2 = prim->y3 = MIN(prim->y2 + 4, bottom);
                    grows = true;
                }
                if (prim->x0 > left) {
                    prim->x0 = prim->x2 = MAX(prim->x0 - 8, left);
                    prim->x1 = prim->x3 = 0x100 - prim->x0;
                    grows = true;
                }
            }
            if (!grows && self->ext.relicOrb.unk7C >= 8) {
                self->ext.relicOrb.unk7C = 0;
                self->step = 9;
            }
        }
        break;
#endif
        prim = &g_PrimBuf[self->primIndex];
        prim = prim->next;
#if STAGE == STAGE_ST0 || VERSION < VER_BETA_MAD
        for (i = 0; prim != NULL; i++) {
#else
        for (i = 0; i < 2; i++) {
#endif
            if (i == 0) {
                prim->x2 -= 3;
                prim->x3 += 3;
                prim->y0 = prim->y1 -= 4;
                prim->y2 = prim->y3 += 2;
            } else {
                prim->x0 -= 3;
                prim->x1 += 3;
                prim->y0 = prim->y1 -= 2;
                prim->y2 = prim->y3 += 4;
            }
            prim = prim->next;
        }

        if (++self->ext.relicOrb.unk7C == 8) {
            self->ext.relicOrb.unk7C = 0;
            self->step++;
        }
        break;

    case 8:
        orbUnk7C = self->ext.relicOrb.unk7C;
        prim = &g_PrimBuf[self->primIndex];
        prim = prim->next;
#if STAGE == STAGE_ST0 || VERSION < VER_BETA_MAD
        for (i = 0; prim != NULL; i++) {
#else
        for (i = 0; i < 3; i++) {
#endif
            if (i == 0) {
                prim->x1 = 0x80 - (orbUnk7C + 1) * 0xC;
                prim->x0 = 0x80 + (orbUnk7C + 1) * 0xC;
                prim->x2 = 0x68 + (orbUnk7C * 0x78) / 7;
                prim->x3 = 0x98 - (orbUnk7C * 0x78) / 7;
                prim->y0 = prim->y1 = g_RelicOrbTextBg1SY[orbUnk7C] + 0xA7;
                prim->y2 = prim->y3 = g_RelicOrbTextBg1EY[orbUnk7C] + 0xA7;
                prim->b2 = prim->b3 -= 0x10;
            } else {
                prim->x0 = 0x68 + (orbUnk7C * 0x78) / 7;
                prim->x1 = 0x98 - (orbUnk7C * 0x78) / 7;
                prim->x3 = 0x80 - (orbUnk7C + 1) * 0xC;
                prim->x2 = 0x80 + (orbUnk7C + 1) * 0xC;
                prim->y0 = prim->y1 = g_RelicOrbTextBg2SY[orbUnk7C] + 0xA7;
                prim->y2 = prim->y3 = g_RelicOrbTextBg2EY[orbUnk7C] + 0xA7;
                prim->g0 = prim->g1 -= 0x10;
            }
            prim = prim->next;
        }

        if (++self->ext.relicOrb.unk7C == 8) {
            self->step++;
            self->ext.relicOrb.unk7C = 0;
        }
        break;

    case 9:
        prim = &g_PrimBuf[self->primIndex];
#if REGION != REGION_JP && STAGE != STAGE_ST0
        prim->x0 = 0x80 - self->ext.relicOrb.unk7E;
#else
        prim->x0 = 0x80 - self->ext.relicOrb.unk7E * 6;
#endif
        prim->drawMode = DRAW_DEFAULT;
#ifdef RELIC_DESC
        {
            bool hd = self->step_s == 2 && RelicTitleHdReady();
            Primitive* box;

            if (self->step_s == 2 && !hd) {
                // the HD key is lost: show the pixel lines and grow the
                // box once by the second line (the step 8 edge rule)
                self->step_s = 1;
                box = prim->next;
                for (iconSlot = 0; s_DescW[1] && iconSlot < 2; iconSlot++) {
                    if (box->y0 >= box->y2) {
                        box->y0 = box->y1 += RELIC_DESC_LH;
                    } else {
                        box->y2 = box->y3 += RELIC_DESC_LH;
                    }
                    box = box->next;
                }
            }
            if (self->ext.relicOrb.unk7E * 2 > 0xF0) {
                prim->u1 = MIN(self->ext.relicOrb.unk7E * 2, 0xFF);
            }
            if (self->step_s) {
                RelicTitleHdDraw(prim->next->next->next,
                                 self->ext.relicOrb.unk7C, hd, s_DescW[0]);
            }
            prim->drawMode = hd ? DRAW_HIDE : DRAW_DEFAULT;
            RelicPixelFadeIn(prim, self->ext.relicOrb.unk7C);
            for (iconSlot = 0; iconSlot < RELIC_ANIM_PRIMS; iconSlot++) {
                prim = prim->next;
            }
            for (i = 0; i < 2; i++, prim = prim->next) {
                prim->drawMode = !hd && s_DescW[i] ? DRAW_DEFAULT : DRAW_HIDE;
                RelicPixelFadeIn(prim, self->ext.relicOrb.unk7C);
            }
        }
#endif
        self->ext.relicOrb.unk7C++;
#ifdef PLATFORM_PSYZ
        // the port: the relic banner stays 3x longer (stock 0x60, ST0 0x100)
#if STAGE == STAGE_ST0
        if (self->ext.relicOrb.unk7C > 0x100 * 3) {
#else
        if (self->ext.relicOrb.unk7C > 0x60 * 3) {
#endif
#elif STAGE == STAGE_ST0
        if (self->ext.relicOrb.unk7C > 0x100) {
#else
        if (self->ext.relicOrb.unk7C > 0x60) {
#endif
#ifdef RELIC_DESC
            if (RelicDissolveStart(self)) {
                self->ext.relicOrb.unk7C = 0;
                self->step = 10;
                return;
            }
#endif
            DestroyEntity(self);
            return;
        }
        break;
#ifdef RELIC_DESC
    case 10: // the text breaks apart
    case 11: // and the box shrinks
        prim = &g_PrimBuf[self->primIndex];
        for (i = 0; i < 2; i++, prim = prim->next) {
            if (self->step == 11) {
                prim->y0 = prim->y1 += 2;
                prim->y2 = prim->y3 -= 2;
                prim->x0 = prim->x2 -= 2;
                prim->x1 = prim->x3 += 2;
                if (prim->y2 < prim->y0) {
                    DestroyEntity(self);
                    return;
                }
            }
        }
        for (; prim != NULL; prim = prim->next) {
            StageNamePopupDissolver(prim);
        }
        if (self->step == 10 && ++self->ext.relicOrb.unk7C == 112) {
            self->step = 11;
        }
        return;
#endif
    }

    if (self->step < 2) {
#if STAGE == STAGE_ST0 || VERSION < VER_BETA_MAD
        prim = &g_PrimBuf[self->primIndex];
        prim->x0 = prim->x2 = self->posX.i.hi - 7;
        prim->x1 = prim->x3 = prim->x0 + 14;
        prim->y0 = prim->y1 = self->posY.i.hi - 7;
        prim->y2 = prim->y3 = prim->y0 + 14;
#elif VERSION == VER_BETA_MAD
        // This is just the function BlinkItem inlined
        prim = &g_PrimBuf[self->primIndex];
        prim->x0 = prim->x2 = self->posX.i.hi - 7;
        prim->x1 = prim->x3 = prim->x0 + 14;
        prim->y0 = prim->y1 = self->posY.i.hi - 7;
        prim->y2 = prim->y3 = prim->y0 + 14;

        if (g_Timer & 2) {
            PCOL(prim) = 0xFF;
        } else {
            PCOL(prim) = 0x80;
        }
#else
    BlinkItem(self, g_Timer);
    prim = &g_PrimBuf[self->primIndex];
#endif
#if STAGE != STAGE_ST0 && VERSION >= VER_BETA_MAD
        // Animates the four sparkles while the relic is floating
        for (i = 0; i < 3; i++) { // Skip the first three primitives
            prim = prim->next;
        }

        if (!self->ext.relicOrb.sparkleCycle) {
            for (i = 0; i < 4; i++) {
                if (prim->drawMode == DRAW_HIDE) {
                    prim->tpage = 0x1A;
                    prim->clut = PAL_UNK_1B1;
                    prim->u0 = prim->u2 = 0;
                    prim->u1 = prim->u3 = 0x10;
                    prim->v0 = prim->v1 = 0x50;
                    prim->v2 = prim->v3 = 0x60;

                    var_s8 = self->ext.relicOrb.sparkleAnim & 7;
                    iconSlot = self->posX.i.hi;
                    iconSlot += g_RelicOrbSparkleX[var_s8];
                    prim->x0 = prim->x2 = iconSlot - 6;
                    prim->x1 = prim->x3 = iconSlot + 6;

                    iconSlot = self->posY.i.hi;
                    iconSlot += g_RelicOrbSparkleY[var_s8];
                    prim->y0 = prim->y1 = iconSlot - 6;
                    prim->y2 = prim->y3 = iconSlot + 6;

                    PRED(prim) = 0x80;
                    PGRN(prim) = 0x80;
                    PBLU(prim) = 0x80;
                    prim->p1 = 0;
                    prim->priority = 0x7F;
                    prim->drawMode = DRAW_TPAGE2 | DRAW_TPAGE | DRAW_COLORS |
                                     DRAW_UNK02 | DRAW_TRANSP;
                    break;
                }
                prim = prim->next;
            }

            self->ext.relicOrb.sparkleCycle = 4;
            self->ext.relicOrb.sparkleAnim++;
        } else {
            self->ext.relicOrb.sparkleCycle--;
        }
    }

    prim = &g_PrimBuf[self->primIndex];
    for (i = 0; i < 3; i++) {
        prim = prim->next;
    }

#ifdef RELIC_DESC
    // From step 9 the HD atlas uses the four sparkle primitives.
    if (self->step == 9 && self->step_s) {
        return;
    }
#endif
#ifdef PLATFORM_PSYZ
    for (i = 3; prim != NULL && i < RELIC_ANIM_PRIMS; i++) {
#else
    while (prim != NULL) {
#endif
        if (prim->drawMode != DRAW_HIDE) {
            if (prim->p1 & 3) {
                prim->y0 = prim->y1--;
                prim->y2 = prim->y3--;
            } else {
                prim->y2 = prim->y3 -= 2;
                prim->x0 = prim->x2++;
                prim->x1 = prim->x3--;
            }
            PRED(prim) -= 6;
            PGRN(prim) -= 6;
            PBLU(prim) -= 6;
            prim->p1++;
            if (prim->p1 > 0x10) {
                prim->drawMode = DRAW_HIDE;
            }
        }
        prim = prim->next;
#endif
    }
}

#if STAGE != STAGE_ST0
// defined in d_prize_drops.c
extern u16 PrizeDrops[];

// EntityPersistentItemDrop: Handles persistent room item drops (hearts, relics,
// items, equipment). Checks g_CastleFlags via HEART_DROP_CASTLE_FLAG to prevent
// re-spawning already collected items. Looks up item ID in PrizeDrops[] and
// delegates entity update behavior to EntityPrizeDrop or EntityEquipItemDrop
// depending on item index range (< 128 vs >= 128). params: Local index of this
// drop
void EntityPersistentItemDrop(Entity* self) {
    u16 index;
    u8 value;
    PfnEntityUpdate update;

    if (!self->step) {
        index = self->ext.persistentDrop.unkB4 =
            self->params + HEART_DROP_CASTLE_FLAG;
#if VERSION < VER_BETA_MAD
        value = g_CastleFlags[CASTLE_COLLECTIBLES_100] >> (index & 7);
#else
        value = g_CastleFlags[(index >> 3) + CASTLE_COLLECTIBLES_100] >>
                (index & 7);
#endif
        if (value & 1) {
            DestroyEntity(self);
            return;
        }

        index -= HEART_DROP_CASTLE_FLAG;
        index = PrizeDrops[index];
        if (index < 128) {
            self->unkB8 = (Entity*)EntityPrizeDrop;
        } else {
            self->unkB8 = (Entity*)EntityEquipItemDrop;
            index -= 128;
        }
        self->params = index + 0x8000;
    } else {
        index = self->ext.persistentDrop.unkB4;
        if (self->step < 5) {
            if (self->hitFlags) {
#if VERSION < VER_BETA_MAD
                g_CastleFlags[CASTLE_COLLECTIBLES_100] |= 1 << (index & 7);
#else
                g_CastleFlags[(index >> 3) + CASTLE_COLLECTIBLES_100] |=
                    1 << (index & 7);
#endif
                self->step = 5;
            }
        }
    }
    update = (PfnEntityUpdate)self->unkB8;
    update(self);
}

#if VERSION >= VER_BETA_HD
#ifdef PLATFORM_PSYZ
// The width in px of the widest line of a message box text, a multiple of 4,
// at most 252. The port font is wider than the PSX BIOS font, so the text can
// be wider than the box; BlitChar then wraps its last letters into the next
// row, over the first letter. The only place that knows the BlitChar cell.
static u16 MessageBoxTextW(const char* str) {
    u16 lineW = 0;
    u16 maxW = 0;

    while (*str) {
        if (*str == 1) {
            str++;
            lineW = 0;
        } else {
            if (lineW + 6 > maxW) {
                maxW = lineW + 6; // BlitChar copies 6 bytes per row
            }
            str = BlitChar(str, &lineW, (u8*)g_Pix[0], 126);
        }
    }
    maxW = (maxW * 2 + 3) & ~3;
    return maxW > 252 ? 252 : maxW;
}
#endif

// params: message box duration, in frames
// ext.messageBox.label: box size and text to render
void EntityMessageBox(Entity* self) {
    const u16 VramX = 0;
    const u16 VramY = 0x180;
    const int FontW = 12;
    const int FontH = 16;
    const int FontLen = FontW * FontH / 2 / sizeof(u16); // 4bpp

    Primitive* prim;
    s32 i;
    const char* str;
    s32 primIndex;
    u16 xOffset;
    u8* chPix;
    u8* dstPix;
    u8 ch;
    RECT rect;

    u16 x;
    u16 y;
    u16 nCh;

    u16 chjp;
    u16* srcJpPix;
    u16* dstJpPix;

    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitObtainable);
        self->flags |= FLAG_UNK_10000;
        self->flags ^= FLAG_POS_CAMERA_LOCKED;
        if (!self->params) {
            self->params = 96; // default to 96 frames, or 1.5 seconds
        }

        primIndex = g_api.AllocPrimitives(PRIM_GT4, 3);
        if (primIndex == -1) {
            self->step = 0;
            return;
        }
        self->flags |= FLAG_HAS_PRIMS;
        self->primIndex = primIndex;
        prim = &g_PrimBuf[primIndex];
        while (prim != NULL) {
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }

        str = self->ext.messageBox.label;
        self->ext.messageBox.width = *str++;
        self->ext.messageBox.height = *str++;
        self->ext.messageBox.label += 2;
#ifdef PLATFORM_PSYZ
        // the box is the size of the text: the port glyph is 16 rows high and
        // wider than the PSX one, so the stock width and height do not fit
        self->ext.messageBox.label = (char*)LANG_SJIS(self->ext.messageBox.label);
        self->ext.messageBox.width = MessageBoxTextW(self->ext.messageBox.label);
        self->ext.messageBox.height = 16;
        for (str = self->ext.messageBox.label; *str; str++) {
            if (*str == 1) {
                self->ext.messageBox.height += 16;
            }
        }
#endif
        break;
    case 1:
        rect.x = 0;
        rect.y = 0x180;
        rect.w = 0x40;
        rect.h = self->ext.messageBox.height;
        ClearImage(&rect, 0, 0, 0);

        prim = &g_PrimBuf[self->primIndex];
        for (i = 0; prim != NULL; i++) {
            if (i == 0) {
                prim->type = PRIM_SPRT;
                prim->tpage = 0x10;
                prim->x0 = self->posX.i.hi - self->ext.messageBox.width / 2;
                prim->y0 = self->posY.i.hi - self->ext.messageBox.height / 2;
                prim->u0 = 0;
                prim->v0 = 0x80;
                prim->u1 = self->ext.messageBox.width;
                prim->v1 = self->ext.messageBox.height;
                prim->clut = PAL_UNK_1A1;
#if VERSION >= VER_JP12 && TARGET != TARGET_PSP
                prim->priority = 0x1FC;
#else
                prim->priority = 0x1FD;
#endif
                prim->drawMode = DRAW_HIDE;
            } else {
                prim->type = PRIM_G4;
                prim->x0 = prim->x2 =
                    self->posX.i.hi - self->ext.messageBox.width / 2 - 4;
                prim->x1 = prim->x3 =
                    self->posX.i.hi + self->ext.messageBox.width / 2 + 4;
                PRED(prim) = 0;
                PGRN(prim) = 0;
                PBLU(prim) = 0;
                if (i == 1) {
                    prim->y0 = prim->y1 = prim->y2 = prim->y3 =
                        self->posY.i.hi - self->ext.messageBox.height / 2 - 4;
                    PBLU(prim) = 0x80;
                } else {
                    prim->y0 = prim->y1 = prim->y2 = prim->y3 =
                        self->posY.i.hi + self->ext.messageBox.height / 2 + 4;
                    PGRN(prim) = 0x80;
                }
#if VERSION >= VER_JP12 && TARGET != TARGET_PSP
                prim->priority = 0x1FB;
#else
                prim->priority = 0x1FC;
#endif
                prim->drawMode = DRAW_TPAGE | DRAW_TRANSP;
            }
            prim = prim->next;
        }
        self->step++;
        break;
    case 2:
#if REGION != REGION_JP
        dstPix = g_Pix[0];
        chPix = dstPix;
        str = self->ext.messageBox.label;
        xOffset = 0;
        for (i = 0;
             i < self->ext.messageBox.width / 2 * self->ext.messageBox.height;
             i++) {
            *chPix++ = 0;
        }

        chPix = dstPix;
        while (true) {
            if (*str == 0) {
                break;
            }
            if (*str == 1) {
                str++;
                xOffset = 0;
                chPix = &dstPix[self->ext.messageBox.width * 8];
            } else {
                str = BlitChar(
                    str, &xOffset, chPix, self->ext.messageBox.width >> 1);
            }
        }
        LoadTPage((u_long*)dstPix, 0, 0, VramX, VramY,
                  self->ext.messageBox.width, self->ext.messageBox.height);
#elif TARGET == TARGET_PSP
        nCh = 0;
        x = VramX;
        y = VramY;
        str = self->ext.messageBox.label;
        BlitChar(str, 0, 0, 0x180);
#elif VERSION >= VER_BETA_HD
        nCh = 0;
        x = VramX;
        y = VramY;
        str = self->ext.messageBox.label;
        while (true) {
            chjp = *str++;
            if (!chjp) {
                break;
            }
            if (chjp == 1) {
                y += FontH;
                x = 0;
            } else {
                chjp = (*str++ | (chjp << 8));
                srcJpPix = g_api.func_80106A28(chjp, 1);
                if (srcJpPix) {
                    dstJpPix = &msgBoxTpage[nCh * FontLen];
                    for (i = 0; i < FontLen; i++) {
                        *dstJpPix++ = *srcJpPix++;
                    }
                    LoadTPage(
                        &msgBoxTpage[nCh * FontLen], 0, 0, x, y, FontW, FontH);
                    x += 3;
                    nCh++;
                }
            }
        }
#endif
        self->ext.messageBox.duration = 0;
        self->step++;
        break;
    case 3:
        self->ext.messageBox.duration++;
        prim = &g_PrimBuf[self->primIndex];
        prim = prim->next;
        for (i = 0; prim != NULL; i++) {
            if (i == 0) {
                prim->y2 = prim->y3 =
                    prim->y0 + (self->ext.messageBox.height + 8) *
                                   self->ext.messageBox.duration / 8;
                prim->b0 = prim->b1 -= 0x10;
            } else {
                prim->y0 = prim->y1 =
                    prim->y2 - (self->ext.messageBox.height + 8) *
                                   self->ext.messageBox.duration / 8;
                prim->g2 = prim->g3 -= 0x10;
            }
            prim = prim->next;
        }
        if (self->ext.messageBox.duration == 8) {
            self->ext.messageBox.duration = 0;
            self->step++;
        }
        break;
    case 4:
        prim = &g_PrimBuf[self->primIndex];
        prim->drawMode = DRAW_DEFAULT;
        self->ext.messageBox.duration++;
        if (self->ext.messageBox.duration > self->params) {
            DestroyEntity(self);
        }
        break;
    }
}
#endif

#endif
