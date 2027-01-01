// SPDX-License-Identifier: AGPL-3.0-or-later
#ifdef USE_SATURN_MARIA_PC
/* The PC build keeps its own Richter sensor arrays with a different layout. */
#define g_RicSensorsFloor SatMariaSensorsFloor
#define g_RicSensorsCeiling SatMariaSensorsCeiling
#define g_RicSensorsWall SatMariaSensorsWall
#define g_RicSensorsFloorDefault SatMariaSensorsFloorDefault
#define g_RicSensorsCeilingDefault SatMariaSensorsCeilingDefault
#define g_RicSensorsCeilingCrouch SatMariaSensorsCeilingCrouch
#define g_RicSensorsWallDefault SatMariaSensorsWallDefault
#define g_RicSensorsWallCrouch SatMariaSensorsWallCrouch
#endif
#include "../saturn/inc_asm.h"
#include "../saturn/sattypes.h"
#include "../saturn/maria.h"
/* T134: upstream maria.h declares g_MariaAnimFall as scalar. */

#include "../saturn/saturn_hw.h"
#include <maria_balance.h>
#ifdef USE_SATURN_MARIA_PC
#include <string.h>
#include "saturn_maria_pc.h"
#include "saturn_maria_fidelity.h"
#include "../saturn/satz/prototypes.h"

// called before their definitions; clang (Android) rejects that
void func_060A75AC(s32, u32, s16, s32);
void func_060A7F70(s32, u32, s16, s32);
void func_060A66C8(void);
void func_060A6A94(void);
void func_060A6B90(void);
void func_060A70B4(void);
void func_060A714C(void);
void func_060A8248(void);
void func_060A8308(void);
void func_060A8470(void);
void func_060A8534(void);
void func_060A8860(void);
void func_060A8AE8(void);
void func_060A8C14(void);
void func_060A8E34(void);
void func_060A8F2C(void);
void func_060A9064(void);
void func_060A9304(void);
void func_060A9608(void);
void func_060AA0A0(void);
void func_060AA260(void);
void func_060BABE0(void);
void func_060BDC7C(void);
#endif

/* g_Player here has the Saturn PlayerState layout, but the symbol is the PC
 * one. From padPressed (host 0x3B4) to timers[7] (0x3DB) the Saturn fields
 * cover PC fields: healAmount, damageTaken, grabState, grabDamage, unk6C-7E,
 * runDisable. Keep those Saturn fields here. padSim is the PC field
 * (SatMariaSimulatedPad). The PC pad fields (0x318..0x320) are not touched. */
static u32 s_SatMariaPadPressed;
static u32 s_SatMariaPadTapped;
static u32 s_SatMariaPadHeld;
static s32 s_SatMariaDemoTimer;

/* The held pad (Saturn PlayerPad bits) for the Agunea lock in
 * pl_maria_saturn.c. */
u32 SatMariaPadPressed(void) { return s_SatMariaPadPressed; }
static s16 s_SatMariaTimers[16];
#ifdef USE_SATURN_MARIA_PC
/* The host Saturn PlayerState ends at 0x470 (4 bytes after each SH-2
 * offset). The PC g_Player keeps saturnMariaTail for it (include/game.h). */
typedef char sat_maria_player_size_check[
    (sizeof(PlayerState) == 0x470) ? 1 : -1];
s32 CreateHPNumMove(s16 number, s16 type);
#endif

typedef enum {
    TELEPORT_CHECK_NONE = 0,
    TELEPORT_CHECK_TO_RTOP = 2,
    TELEPORT_CHECK_TO_TOP = 4
} TeleportCheck;

extern s32 g_PlayerX;
extern s32 g_PlayerY;
extern s32 g_WidePinY; // PLAYER_PIN_Y of game.h (C105)
void CheckCollision(s32 x, s32 y, Collider* result, u16 flags);
#ifdef USE_SATURN_MARIA_PC
/* Saturn code passes 16.16 positions and reads 16.16 collider offsets.
 * The PC CheckCollision (src/dra/collider.c) works in whole pixels. */
static void SatMariaCheckCollision(s32 x, s32 y, Collider* res, u16 flags) {
    CheckCollision(x >> 16, y >> 16, res, flags);
    res->unk4 = FIX(res->unk4);
    res->unk8 = FIX(res->unk8);
    res->unkC = FIX(res->unkC);
    res->unk10 = FIX(res->unk10);
    res->unk14 = FIX(res->unk14);
    res->unk18 = FIX(res->unk18);
    res->unk1C = FIX(res->unk1C);
    res->unk20 = FIX(res->unk20);
}
#define CheckCollision SatMariaCheckCollision
#endif
void RicSetStep(s16 step);
void RicSetAnimation(AnimationFrame* anim);
void MariaDecelerateX(s32 speed);
void RicDecelerateY(s32 speed);
void MariaSetStand(s32 velocityX);
void MariaSetWalk(s32 arg0);
void RicSetFall(void);
/* T123: Saturn Maria symbols used by the decompiled player update. */
#ifndef USE_SATURN_MARIA_PC
#define MARIA_PARTICLE_X ((s32*)0x60D2B80)
#define MARIA_PARTICLE_Y ((s32*)0x60D2C10)
#define MARIA_STAND_ANIM ((AnimationFrame*)0x060C28E8)
#define MARIA_SPRITE_IMAGES ((SaturnSpriteImage*)0x060C51A8)
#define MARIA_SPRITE_FRAMES ((AnimationFrame*)0x060C4BB0)
#define MARIA_SPRITE_RESOURCE ((SaturnSpriteResource*)0x60C6D68)
#define MARIA_PALETTE_WHITE ((u16*)0x60C6D72)
#define MARIA_PALETTE_LOAD_SRC ((void*)0x060C16CC)
#define MARIA_CLEAR_B ((void*)0x60D2CA0)
#define MARIA_GRAPHICS_FLAG ((u32*)0x60C176C)
#define MARIA_DEBUG_BYTE ((u8*)0x6038DCF)
#define MARIA_PREV_POS ((s32*)0x60D2C00)
#define MARIA_POS_DELTA ((s32*)0x60D2C98)
#define MARIA_SUBWPN_ANIMS ((AnimationFrame**)0x60C28A0)
#define MARIA_FRAME_PROPS ((FrameProperty*)0x60C37CC)
#endif

extern ButtonComboState g_MariaComboButtons[2];
extern s16 g_MariaPreviousAnimFrame;
/* T129: Saturn link needs definitions; PC build uses existing symbols. */
#ifdef USE_SATURN_MARIA_PC
extern s16 g_DeadPrologueTimer;
extern s16 D_801545AA;
extern s16 D_801545AC;
extern s32 dead_prologue_timer;
#else
s16 g_DeadPrologueTimer;
s16 D_801545AA;
s16 D_801545AC;
s32 dead_prologue_timer;
#endif
extern s32 rcos(s32 angle);
extern s32 rsin(s32 angle);
extern void func_060A9194(s32 arg0, s32 arg1);
extern void DestroyEntity(Entity* entity);
extern s32 AllocPrimitives(s32 type, s32 count);
extern s32 func_06008524(u32 dest, void* src, u32 cnt);
extern void func_0600B104(SpritePart* part, s32 arg1, s32 count);
extern void MariaSetInit(s32 step_s);
extern bool CalcPlayerDamage(DamageParam* damage);
extern AnimationFrame g_MariaAnim_060C2B04[];
extern AnimationFrame g_MariaAnim_060C2BB8[];
extern AnimationFrame g_MariaAnim_060C2BEC[];
extern AnimationFrame g_MariaAnim_060C309C[];
extern AnimationFrame g_MariaAnim_060C30EC[];
extern AnimationFrame g_MariaAnim_060C2F48[];
extern AnimationFrame g_MariaAnim_060C2F54[];
extern s32 func_060A9CE8(void);
extern s32 func_060A9990(s32 charged);
extern void func_060A9BC4(void);
void func_060A9DA4(void);
extern void func_060A9E40(void);
extern s32 func_060AAA2C(void);
#ifdef USE_SATURN_MARIA_PC
/* Animations live in the loaded MARIA.PRG (big-endian, read by
 * func_060AA608). The ric_anim_* names are the PSX Richter tables on PC, and
 * the SAT_DATA placeholders in pl_maria_saturn.c are empty, so point every
 * name at its PRG address. Addresses come from the literal pools of
 * MariaSetStand/Walk (0x060A9210, 0x060A926C), func_060A9304, RicSetFall,
 * func_060A9194, func_060A6A94 and func_060AA9EC. */
#define SAT_MARIA_ANIM(addr) ((AnimationFrame*)SAT_MARIA_ADDR(addr))
#define ric_anim_stand SAT_MARIA_ANIM(0x060C28E8)
#define ric_anim_stand_alt SAT_MARIA_ANIM(0x060C292C)
#define ric_anim_walk SAT_MARIA_ANIM(0x060C29B0)
#define ric_anim_run SAT_MARIA_ANIM(0x060C2A18)
#define ric_anim_crouch SAT_MARIA_ANIM(0x060C2AB0)
#define ric_anim_land_from_air_run SAT_MARIA_ANIM(0x060C2AA8)
#define g_MariaAnimFall (*SAT_MARIA_ANIM(0x060C2B38))
#define g_MariaAnimWalkStopFacingBitSet SAT_MARIA_ANIM(0x060C2A74)
#define g_MariaAnimWalkStopFacingBitClear SAT_MARIA_ANIM(0x060C2A40)
#define g_MariaAnimationGroups ((AnimationFrame**)SAT_MARIA_ADDR(0x060C28A0))
#define g_MariaFrameProperties ((FrameProperty*)SAT_MARIA_ADDR(0x060C37CC))
/* 2ADC, 2B18 and 2E4C are scalars in maria.h and are used as &name. */
#define g_MariaAnim_060C2ADC (*SAT_MARIA_ANIM(0x060C2ADC))
#define g_MariaAnim_060C2B04 SAT_MARIA_ANIM(0x060C2B04)
#define g_MariaAnim_060C2B18 (*SAT_MARIA_ANIM(0x060C2B18))
#define g_MariaAnim_060C2BB8 SAT_MARIA_ANIM(0x060C2BB8)
#define g_MariaAnim_060C2BEC SAT_MARIA_ANIM(0x060C2BEC)
#define g_MariaAnim_060C2C28 SAT_MARIA_ANIM(0x060C2C28)
#define g_MariaAnim_060C2D84 SAT_MARIA_ANIM(0x060C2D84)
#define g_MariaAnim_060C2DA8 SAT_MARIA_ANIM(0x060C2DA8)
#define g_MariaAnim_060C2DB8 SAT_MARIA_ANIM(0x060C2DB8)
#define g_MariaAnim_060C2E04 SAT_MARIA_ANIM(0x060C2E04)
#define g_MariaAnim_060C2E4C (*SAT_MARIA_ANIM(0x060C2E4C))
#define g_MariaAnim_060C2E64 SAT_MARIA_ANIM(0x060C2E64)
#define g_MariaAnim_060C2F48 SAT_MARIA_ANIM(0x060C2F48)
#define g_MariaAnim_060C2F54 SAT_MARIA_ANIM(0x060C2F54)
#define g_MariaAnim_060C2F8C SAT_MARIA_ANIM(0x060C2F8C)
#define g_MariaAnim_060C309C SAT_MARIA_ANIM(0x060C309C)
#define g_MariaAnim_060C30EC SAT_MARIA_ANIM(0x060C30EC)
#define g_MariaAnim_060C31AC SAT_MARIA_ANIM(0x060C31AC)
#define g_MariaAnim_060C3258 SAT_MARIA_ANIM(0x060C3258)
#define g_MariaAnim_060C32BC SAT_MARIA_ANIM(0x060C32BC)
#define g_MariaAnim_060C33D8 SAT_MARIA_ANIM(0x060C33D8)
#define g_MariaAnim_060C3518 SAT_MARIA_ANIM(0x060C3518)
#define g_MariaAnim_060C3704 SAT_MARIA_ANIM(0x060C3704)
#define g_MariaAnim_060C3720 SAT_MARIA_ANIM(0x060C3720)
static s16 DAT_060D1500[8];
static s16 DAT_060D1504;
static u8 DAT_06038FB0[0x20];
static u8 DAT_060C16D0[0x400];
#else
extern s16 DAT_060D1500[];
extern s16 DAT_060D1504;
extern u8 DAT_06038FB0[];
extern u8 DAT_060C16D0[];
#endif
#ifndef USE_SATURN_MARIA_PC
extern Primitive g_PrimBuf[];
#endif
extern u32 g_Timer;
/* T129: Saturn address unknown; PC provides symbol in pl_maria_saturn.c. */
#ifdef USE_SATURN_MARIA_PC
extern u16 D_609985A;
#else
u16 D_609985A;
#endif

typedef struct SprGourTbl {
    u16 entry[4];
} SprGourTbl;

extern SprGourTbl* GetSpriteObjectGourTbl(SpriteObject* obj);
void UpdateEntitySprite(Entity* self);

// GetTeleportToOtherCastle
static TeleportCheck func_060A5060(void) {
    if (PLAYER.step != MARIA_PL_S_STAND || PLAYER.step_s != 1) {
        return TELEPORT_CHECK_NONE;
    }
    if (g_CurrentRoom.stageID == STAGE_TOP) {
        if (ABS((g_Tilemap.left << 8) + g_PlayerX - 8079) < 4 &&
            ABS((g_Tilemap.top << 8) + g_PlayerY - 2127) < 4) {
            return TELEPORT_CHECK_TO_RTOP;
        }
    }
    if (g_CurrentRoom.stageID == STAGE_RTOP) {
        if (ABS((g_Tilemap.left << 8) + g_PlayerX - 8430) < 4 &&
            ABS((g_Tilemap.top << 8) + g_PlayerY - 14407) < 4) {
            return TELEPORT_CHECK_TO_TOP;
        }
    }
    return TELEPORT_CHECK_NONE;
}
s16 func_060A5154(void) {
    Collider collider;
    s32 yvar;
    s32 collisions;
    s32 i;
    s32 xCenter;
    s32 xRight;
    s32 xLeft;
    s32 filter;

    filter = EFFECT_SOLID_FROM_ABOVE | EFFECT_SOLID;
    xCenter = PLAYER.posX.val;
    xRight = PLAYER.posX.val + FIX(4);
    xLeft = PLAYER.posX.val - FIX(4);

    for (i = 0; i < 3; i++) {
        yvar = PLAYER.posY.val + g_MariaCollisionProbeYOffsets[i];
        collisions = 0;
        CheckCollision(xCenter, yvar, &collider, 0);
        if ((collider.effects & filter) == EFFECT_SOLID) {
            collisions++;
        }

        CheckCollision(xRight, yvar, &collider, 0);
        if ((collider.effects & filter) == EFFECT_SOLID) {
            collisions++;
        }

        CheckCollision(xLeft, yvar, &collider, 0);
        if ((collider.effects & filter) == EFFECT_SOLID) {
            collisions++;
        }

        if (collisions != 0) {
            return i + 1;
        }
    }

    return 0;
}
void func_060A5208(u16 params) {
    SaturnSpriteResource* res;
    Entity* e;
    Primitive* prim;
    s32 i;
    s32 radius;
    s32 intensity;
    s32 teleport;

    (void)params;

    g_CurrentEntity = &g_Entities[0];
    DestroyEntity(g_CurrentEntity);
    PLAYER.posX.val = 0x200000;
    PLAYER.posY.val = 0x200000;
    PLAYER.animSet = 0x8010;
    PLAYER.zPriority = 0x90;
    PLAYER.facingLeft = 0;
    PLAYER.palette = 0;
    PLAYER.scaleX = 0x100;
    PLAYER.scaleY = 0x100;
    PLAYER.unk26 = 0x18;

    memset(&g_Player, 0, sizeof(g_Player));
    s_SatMariaPadPressed = s_SatMariaPadTapped = s_SatMariaPadHeld = 0;
    s_SatMariaDemoTimer = 0;
    memset(s_SatMariaTimers, 0, sizeof(s_SatMariaTimers));
    memset(g_MariaComboButtons, 0, sizeof(g_MariaComboButtons));
    memset(MARIA_CLEAR_B, 0, 24);
    g_Player.vram_flag = 1;
    g_Player.unk04 = 1;
    MariaSetStand(0);
    RicSetAnimation(MARIA_STAND_ANIM);

    for (i = 0; i < 32; i++) {
        radius = (MTH_GetRand() & 0x3FF) + 0x100;
        intensity = (MTH_GetRand() & 0xFF) + 0x100;
        MARIA_PARTICLE_X[i] = ((rcos(radius) << 4) * intensity) >> 8;
        MARIA_PARTICLE_Y[i] = -(((rsin(radius) << 4) * intensity) >> 7);
    }

    res = MARIA_SPRITE_RESOURCE;
    g_CurrentEntity->unk0 = CreateSpriteObject(
        res->allocationIndex, res->flags, MARIA_SPRITE_IMAGES, 1);
    g_CurrentEntity->ext.spriteEntity.frames = MARIA_SPRITE_FRAMES;
    g_CurrentEntity->unk0->zPriority = 0x8F;
    *MARIA_DEBUG_BYTE = 0x80;
    *MARIA_GRAPHICS_FLAG = 1;
    (*SatMariaSimulatedPad()) = 0;
    s_SatMariaDemoTimer = 16;

    e = &g_Entities[E_AFTERIMAGE_1];
    for (i = 0; i < 3; i++, e++) {
        DestroyEntity(e);
        e->unk0 = CreateSpriteObject(
            res->allocationIndex, res->flags, MARIA_SPRITE_IMAGES, 1);
        e->unk0->zPriority = 0x8F;
        e->ext.spriteEntity.frames = MARIA_SPRITE_FRAMES;
        e->animSet = 0x8013;
        e->unk56 = i + 1;
        e->palette = 0;
        e->flags = 0x8020000;
    }

    e = &g_Entities[E_AFTERIMAGE_1];
    e->primIndex = AllocPrimitives(0, 6);
    if (e->primIndex >= 0) {
        e->flags |= FLAG_HAS_PRIMS;
        for (prim = &g_PrimBuf[e->primIndex]; prim != NULL; prim = prim->next) {
            prim->drawMode = 0x10A;
        }
    }

    teleport = D_80097C98;
    if (teleport == 6) {
        RicCreateEntFactoryFromEntity(
            g_CurrentEntity, FACTORY(0x4D, 1), 0);
        MariaSetInit(1);
    }
    if (teleport == 4) {
        RicCreateEntFactoryFromEntity(
            g_CurrentEntity, FACTORY(0x4D, 3), 0);
        MariaSetInit(3);
    }
    if (teleport == 5) {
        RicCreateEntFactoryFromEntity(
            g_CurrentEntity, FACTORY(0x4D, 5), 0);
        MariaSetInit(5);
    }
    func_06008524(0x25F00680, MARIA_PALETTE_LOAD_SRC, 0xA0);
}

extern s32 g_RicSensorsFloorDefault[];
extern s32 g_RicSensorsCeilingDefault[];
extern s32 g_RicSensorsCeilingCrouch[];
extern s32 g_RicSensorsWallDefault[];
extern s32 g_RicSensorsWallCrouch[];
void func_060AB294(void);
void func_060AB6C4(void);
void func_060ABAA4(void);
void func_060ABC54(void);

// Move Maria and resolve floor, ceiling, and wall contacts.
void func_060A54F0(s32 updateSensors) {
    Collider collider;
    s32 x, y, i;
    s32 velocityX = PLAYER.velocityX;
    s32 slope;

    g_Player.unk04 = g_Player.vram_flag;
    g_Player.vram_flag = 0;
    slope = g_Player.unk04 & 0xF000;

    if (updateSensors) {
        bool crouching = (g_Player.status & PLAYER_STATUS_CROUCH) != 0;
        for (i = 0; i < NUM_HORIZONTAL_SENSORS; i++) {
            g_RicSensorsFloor[i].y = g_RicSensorsFloorDefault[i];
            g_RicSensorsCeiling[i].y = crouching ? g_RicSensorsCeilingCrouch[i]
                                                 : g_RicSensorsCeilingDefault[i];
        }
        for (i = 0; i < NUM_VERTICAL_SENSORS; i++) {
            y = crouching ? g_RicSensorsWallCrouch[i] : g_RicSensorsWallDefault[i];
            g_RicSensorsWall[i].y = y;
            g_RicSensorsWall[i + NUM_VERTICAL_SENSORS].y = y;
        }
    }

    if (velocityX < 0 && !(g_Player.unk04 & TOUCHING_L_WALL)) {
        if (slope == 0xC000) {
            velocityX = velocityX * 10 / 16;
        } else if (slope == 0xD000) {
            velocityX = velocityX * 13 / 16;
        }
        PLAYER.posX.val += velocityX;
    } else if (velocityX > 0 && !(g_Player.unk04 & TOUCHING_R_WALL)) {
        if (slope == 0x8000) {
            velocityX = velocityX * 10 / 16;
        } else if (slope == 0x9000) {
            velocityX = velocityX * 13 / 16;
        }
        PLAYER.posX.val += velocityX;
    }

    PLAYER.posY.val += PLAYER.velocityY;
    for (i = 0; i < NUM_HORIZONTAL_SENSORS; i++) {
        x = PLAYER.posX.val + g_RicSensorsFloor[i].x;
        y = PLAYER.posY.val + g_RicSensorsFloor[i].y;
        CheckCollision(x, y, &g_Player.colFloor[i], 0);
        if (s_SatMariaTimers[MARIA_PL_T_7] &&
            (g_Player.colFloor[i].effects & EFFECT_SOLID_FROM_ABOVE)) {
            CheckCollision(x, y + FIX(12), &collider, 0);
            if (!(collider.effects & EFFECT_SOLID)) {
                g_Player.colFloor[i].effects = EFFECT_NONE;
            }
        }
    }
    func_060AB294();

    for (i = 0; i < NUM_HORIZONTAL_SENSORS; i++) {
        x = PLAYER.posX.val + g_RicSensorsCeiling[i].x;
        y = PLAYER.posY.val + g_RicSensorsCeiling[i].y;
        CheckCollision(x, y, &g_Player.colCeiling[i], 0);
    }
    func_060AB6C4();

    if (((g_Player.vram_flag & TOUCHING_GROUND) && PLAYER.velocityY >= 0) ||
        ((g_Player.vram_flag & TOUCHING_CEILING) && PLAYER.velocityY <= 0)) {
        PLAYER.posY.val &= ~0xFFFF;
    }

    for (i = 0; i < NUM_VERTICAL_SENSORS * 2; i++) {
        x = PLAYER.posX.val + g_RicSensorsWall[i].x;
        y = PLAYER.posY.val + g_RicSensorsWall[i].y;
        CheckCollision(x, y, &g_Player.colWall[i], 0);
    }
    func_060ABAA4();
    func_060ABC54();

    if (((g_Player.vram_flag & TOUCHING_R_WALL) && PLAYER.velocityX > 0) ||
        ((g_Player.vram_flag & TOUCHING_L_WALL) && PLAYER.velocityX < 0)) {
        PLAYER.posX.val &= ~0xFFFF;
    }
    if ((g_Player.vram_flag & TOUCHING_ANY_SLOPE) ||
        !(g_Player.colFloor[1].effects & EFFECT_SOLID) ||
        !(g_Player.colFloor[2].effects & EFFECT_SOLID) ||
        !(g_Player.colFloor[3].effects & EFFECT_SOLID)) {
        g_Player.vram_flag |= IN_AIR_OR_EDGE;
    }
}
ButtonComboState g_MariaComboButtons[2];
void func_060A9EC4(void);

// Track the up, down, down-forward, attack sequence for blade dash.
void func_060A5884(void) {
    ButtonComboState* combo = &g_MariaComboButtons[0];
    u32 direction = s_SatMariaPadPressed & 0xF000U;
    u32 downForward = PAD_DOWN | (PLAYER.facingLeft ? PAD_LEFT : PAD_RIGHT);

    switch (combo->buttonsCorrect) {
    case 0:
        if (!(s_SatMariaPadTapped & PAD_UP)) {
            return;
        }
        break;
    case 1:
        if (direction == PAD_DOWN) {
            break;
        }
        if (--combo->timer == 0) {
            combo->buttonsCorrect = 0;
        }
        return;
    case 2:
        if ((direction & downForward) == downForward) {
            break;
        }
        if (--combo->timer == 0) {
            combo->buttonsCorrect = 0;
        }
        return;
    case 3:
        if (--combo->timer == 0) {
            combo->buttonsCorrect = 0;
        }
        if (PLAYER.step > MARIA_PL_S_JUMP) {
            return;
        }
        if (g_Player.unk72 != 0) {
            combo->buttonsCorrect = 0;
        } else if (s_SatMariaPadTapped & PAD_SQUARE) {
            if (g_Player.unk46 == 0
#ifdef PLATFORM_PSYZ
                || (g_Player.unk46 == 3 && Balance_Maria()->bladeDashWithSubweapon)
#endif
            ) {
                func_060A9EC4();
            }
        }
        return;
    default:
        combo->buttonsCorrect = 0;
        return;
    }

    combo->timer = 20;
    combo->buttonsCorrect++;
}
#if defined(NON_MATCHING) || defined(USE_SATURN_MARIA_PC)
/* Super jump input (MARIA.PRG 0x060A59A8): Down, then Up within 16
 * frames, then Cross within 16 frames; 4 MP (0x060A5A92). State 0 waits for
 * Down held on a frame with no new press (padTapped +0x3B8 == 0). The old
 * port asked for Up released and velocityY < 0, so standing never started
 * it. State 2 accepts steps 0, 2, 3 and 4 with velocityY > 1.0, needs
 * unk46 == 0 (+0x432) and resets on unk72 (+0x45E, a ceiling). */
void func_060A59A8(void) {
    s16 state = DAT_060D1504;
    if (state == 0) {
        if ((s_SatMariaPadPressed & PAD_DOWN) && !s_SatMariaPadTapped) {
            DAT_060D1500[3] = 16;
            DAT_060D1504 = 1;
        }
    } else if (state == 1) {
        if (s_SatMariaPadPressed & 0x1000) {
            DAT_060D1500[3] = 16;
            DAT_060D1504 = state + 1;
        } else if (DAT_060D1500[3] > 0) {
            DAT_060D1500[3]--;
            if (DAT_060D1500[3] == 0) {
                DAT_060D1504 = 0;
            }
        }
    } else if (state == 2) {
        if (DAT_060D1500[3] != 0 && --DAT_060D1500[3] == 0) {
            DAT_060D1504 = 0;
            return;
        }
        if (!(s_SatMariaPadPressed & PAD_CROSS) || g_Player.unk46) {
            return;
        }
        if (PLAYER.step != 0 && PLAYER.step != 2 && PLAYER.step != 3 &&
            (PLAYER.step != 4 || PLAYER.velocityY <= FIX(1.0))) {
            return;
        }
        if (!g_Player.unk72) {
            if (g_Status.mp <= 3) {
                return;
            }
            g_Status.mp -= 4;
            func_060A9608();
        }
        DAT_060D1504 = 0;
    } else {
        DAT_060D1504 = 0;
    }
}
#endif
#ifndef USE_SATURN_MARIA_PC
#ifndef NON_MATCHING
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60A59A8, func_060A59A8);
#endif
#endif
#if defined(NON_MATCHING) || defined(USE_SATURN_MARIA_PC)
/* Charge (MARIA.PRG 0x060A5AD4). Hold square: g_Player.unk3FC (Saturn
 * +0x3FC) counts to 400 and func_060AAA2C turns it into level 1-3. From
 * level 1 the PRG copies a glow palette (0x060C16D0, 5 pulses of 32 bytes
 * per level) to CRAM 0x6038FB0 and sets PLAYER.palette (0x6099812) to 79.
 * The old port tested g_Player.unk70, counted a private timer that
 * func_060AAA2C never read, and wrote 79 to poseTimer. */
void func_060A5AD4(s32 arg0) {
    static const u8 tbl[8] = {0, 1, 2, 3, 4, 3, 2, 1};
    s32 idx;
    s32 tmp;

    if ((s_SatMariaPadPressed & PAD_SQUARE) && arg0) {
        idx = func_060AAA2C();
        if (idx != 0) {
            tmp = (idx * 5 + tbl[(g_Timer >> 1) & 7]) * 0x20;
#ifdef USE_SATURN_MARIA_PC
            SatMariaSetChargeGlow((u8*)SAT_MARIA_ADDR(0x060C16D0) + tmp);
#else
            memcpy(&DAT_06038FB0, (u8*)DAT_060C16D0 + tmp, 0x20);
#endif
            PLAYER.palette = 79;
            func_060AA8AC(1, 4);
        }
        if (g_Player.unk3FC == 0x172) {
            RicCreateEntFactoryFromEntity(g_CurrentEntity, 99, 0);
        }
        if (g_Player.unk3FC < 0x190) {
            g_Player.unk3FC++;
        }
    } else if (g_Player.unk3FC != 0) {
        PLAYER.palette = 0;
        g_Player.unk3FC = 0;
    }
}
#endif
#ifndef USE_SATURN_MARIA_PC
#ifndef NON_MATCHING
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60A5AD4, func_060A5AD4);
#endif
#endif
/* This file tests the Saturn PlayerPad bits (sattypes.h), but the PC
 * g_pads hold PSX bits. Convert PSX to Saturn at each read. Circle maps to
 * the Saturn C button (0x200), which has no PlayerPad name. */
static u32 SatMariaPad(u32 psx) {
    static const u16 map[][2] = {
        {0x0004, PAD_L1},      {0x0008, PAD_R1},     {0x0010, PAD_TRIANGLE},
        {0x0020, 0x0200},      {0x0040, PAD_CROSS},  {0x0080, PAD_SQUARE},
        {0x0800, PAD_START},   {0x1000, PAD_UP},     {0x2000, PAD_RIGHT},
        {0x4000, PAD_DOWN},    {0x8000, PAD_LEFT},
    };
    u32 sat = 0;
    s32 i;
    for (i = 0; i < (s32)(sizeof(map) / sizeof(map[0])); i++) {
        if (psx & map[i][0]) {
            sat |= map[i][1];
        }
    }
    return sat;
}
void SatMariaMain(u16 grabState);
void SatMariaRunHitTest(u16 damage) {
    s16 scene = s_SatMariaTimers[MARIA_PL_T_INVINCIBLE_SCENE];
    s16 invincible = s_SatMariaTimers[MARIA_PL_T_INVINCIBLE];

    s_SatMariaTimers[MARIA_PL_T_INVINCIBLE_SCENE] = 0;
    s_SatMariaTimers[MARIA_PL_T_INVINCIBLE] = 0;
    g_Player.damageTaken = damage;
    SatMariaMain(GRAB_NONE);
    s_SatMariaTimers[MARIA_PL_T_INVINCIBLE_SCENE] = scene;
    s_SatMariaTimers[MARIA_PL_T_INVINCIBLE] = invincible;
}

// The PC grab (pl_maria_saturn.c) sends its release hit past the i-frames.
void SatMariaClearHitTimer(void) { s_SatMariaTimers[MARIA_PL_T_INVINCIBLE] = 0; }

void SatMariaMain(u16 grabState) {
    DamageParam damage;
    SpriteObject* sprite;
    s32 i;
    s32 n;
    s32 newStatus;
    s32 statusArg;
    s32 damageEffects;
    s32 damageKind;
    s32 isDeadly;
    s32 teleport;
    s32 vramFlag;
    s32 div;
    s32 deltaX;
    s32 deltaY;
    s32 prevX;
    s32 prevY;
    s16 playerStep;
    s16 playerStepS;

    damageEffects = 0;
    damageKind = 0;
    damage.unkC = 0;
    g_CurrentEntity = &g_Entities[0];
    g_Player.unk4C = 0;
    g_Player.unk72 = func_060A5154();
    if (g_Player.unk72 != 0) {
        g_Player.runDisable = 1;
    }

    for (i = 0; i < 16; i++) {
        if (s_SatMariaTimers[i] == 0) {
            continue;
        }
        switch (i) {
        case MARIA_PL_T_2:
            PLAYER.palette = g_Player.damagePalette;
            break;
        case MARIA_PL_T_INVINCIBLE_SCENE:
            PLAYER.palette = (g_Timer & 1) ? 72 : 71;
            func_060AA8AC(1, 4);
            break;
        case MARIA_PL_T_AFTERIMAGE_DISABLE:
            func_060AA8AC(0, 0);
            break;
        }
        s_SatMariaTimers[i]--;
        if (s_SatMariaTimers[i] != 0) {
            continue;
        }
        switch (i) {
        case MARIA_PL_T_2:
            RicSetInvincibilityFrames(1, 16);
            PLAYER.palette = 0;
            break;
        case MARIA_PL_T_6:
            if (PLAYER.step == 3 && PLAYER.anim != &g_MariaAnimFall) {
                RicSetAnimation(&g_MariaAnimFall);
                g_Player.unk44 &= ~0x10;
            }
            break;
        case MARIA_PL_T_INVINCIBLE_SCENE:
            RicSetInvincibilityFrames(1, 16);
            break;
        case MARIA_PL_T_AFTERIMAGE_DISABLE:
            func_060AA948();
            break;
        }
    }

    if (D_80097C98 != 0) {
        (*SatMariaSimulatedPad()) = 0;
        s_SatMariaDemoTimer = 16;
    }
    s_SatMariaPadHeld = s_SatMariaPadPressed;
#ifdef USE_SATURN_MARIA_PC
    // PC stage and item code freezes the player through the PC demo_timer
    // (quick_item.c, stage_saturn.c). Take the longer of the two timers.
    if (*SatMariaPcDemoTimer() > s_SatMariaDemoTimer) {
        s_SatMariaDemoTimer = *SatMariaPcDemoTimer();
    }
#endif
    if (s_SatMariaDemoTimer != 0) {
        s_SatMariaDemoTimer--;
        if (s_SatMariaDemoTimer == 0) {
            *MARIA_GRAPHICS_FLAG = 1;
        }
        // The PC padSim holds PSX bits.
        s_SatMariaPadPressed = SatMariaPad((*SatMariaSimulatedPad()));
    } else {
        s_SatMariaPadPressed = SatMariaPad(g_pads[0].pressed);
        if (*MARIA_GRAPHICS_FLAG != 0) {
            *MARIA_GRAPHICS_FLAG = 0;
            s_SatMariaPadHeld = s_SatMariaPadPressed;
        }
    }
#ifdef USE_SATURN_MARIA_PC
    *SatMariaPcDemoTimer() = s_SatMariaDemoTimer; // PC code may poll it
#endif
    s_SatMariaPadTapped =
        s_SatMariaPadPressed & (s_SatMariaPadHeld ^ s_SatMariaPadPressed);

    if (PLAYER.step != 16) {
        teleport = func_060A5060();
        if (teleport != 0) {
            MariaSetInit(teleport);
        }
    }

    playerStep = PLAYER.step;
    playerStepS = PLAYER.step_s;
    if (PLAYER.step == 16) {
        func_060A59A8();
        func_060BABE0();
    } else if (PLAYER.step != 32) {
        // Step 12 is a stub. SatMariaGrab (pl_maria_saturn.c) runs the grab
        // and never passes a grab state here; keep the normal update.
        if (grabState >= GRAB_START) {
            func_060A59A8();
            func_060BABE0();
        } else if ((s_SatMariaTimers[MARIA_PL_T_INVINCIBLE_SCENE] |
                    s_SatMariaTimers[MARIA_PL_T_INVINCIBLE]) != 0) {
            func_060A59A8();
            func_060BABE0();
        } else if (PLAYER.hitParams != 0) {
            damage.effects = PLAYER.hitParams & ~0x1F;
            damage.damageKind = PLAYER.hitParams & 0x1F;
            damage.damageTaken = PLAYER.hitPoints;
            isDeadly = CalcPlayerDamage(&damage);
#ifdef USE_SATURN_MARIA_PC
            // The red number of the PC game (DRA EntityAlucard).
            if (damage.damageTaken) {
                CreateHPNumMove(damage.damageTaken, 0);
            }
#endif
            damageEffects = damage.effects;
            damageKind = damage.damageKind;
            RicSetStep(isDeadly ? 16 : 10);
        } else {
            func_060A59A8();
            func_060BABE0();
        }
    }

#ifdef PLATFORM_PSYZ
    if (Balance_Maria()->saturnBladeDashEnabled && PLAYER.step <= MARIA_PL_S_JUMP && grabState < GRAB_START) {
        func_060A5884();
    }
#endif
    g_Player.prev_step = PLAYER.step;
    g_Player.prev_step_s = PLAYER.step_s;
    switch (PLAYER.step) {
    case 0:
        func_060A66C8();
        break;
    case 1:
        func_060A6A1C();
        break;
    case 2:
        func_060A714C();
        break;
    case 3:
        func_060A70B4();
        break;
    case 4:
        func_060A6B90();
        break;
    case 8:
        func_060A8F2C();
        break;
    case 10:
        func_060A75AC(damageEffects, damageKind, playerStep, playerStepS);
        break;
    case 12:
        func_060A7DF4();
        break;
    case 16:
        func_060A7F70(damageEffects, damageKind, playerStep, playerStepS);
        break;
    case 18:
        func_060A8248();
        break;
    case 19:
        func_060A8308();
        break;
    case 20:
        func_060A83C8();
        break;
    case 21:
        func_060A8470();
        break;
    case 22:
        func_060A8534();
        break;
    case 23:
        func_060A8860();
        break;
    case 24:
        func_060A8E34();
        break;
    case 25:
        func_060A6A94();
        break;
    case 26:
        func_060A8C14();
        break;
    case 27:
        func_060A841C();
        break;
    case 32:
        func_060A8AE8();
        break;
    case 48:
    case 49:
    case 50:
    case 51:
    case 52:
    case 53:
        func_060A9064();
        break;
    }

    g_Player.unk08 = g_Player.status;
    newStatus = 0;
    statusArg = 1;
    switch (PLAYER.step) {
    case 0:
        if (PLAYER.step_s != 3) {
            newStatus = NO_AFTERIMAGE;
        }
        break;
    case 1:
        newStatus = NO_AFTERIMAGE;
        break;
    case 2:
        newStatus = (PLAYER.step_s == 2) ? NO_AFTERIMAGE : 0x08000020;
        break;
    case 3:
    case 4:
        newStatus = PLAYER_STATUS_UNK2000;
        break;
    case 8:
        newStatus = PLAYER_STATUS_UNK20000000;
#ifdef PLATFORM_PSYZ
        RicSetInvincibilityFrames(1, Balance_Maria()->saturnHighJumpInvincibility);
#else
        RicSetInvincibilityFrames(1, 4);
#endif
        break;
#ifdef PLATFORM_PSYZ
    case MARIA_PL_S_BLADEDASH:
        if (Balance_Maria()->bladeDashInvincibility) {
            RicSetInvincibilityFrames(1, Balance_Maria()->bladeDashInvincibility);
        }
        break;
#endif
    case 10:
        newStatus = 0x28010000;
        if (PLAYER.step_s == 0x80) {
            newStatus |= PLAYER_STATUS_UNK80000;
        }
        RicSetInvincibilityFrames(1, 48);
        statusArg = 0;
        break;
    case 12:
        newStatus = 0x28110040;
        RicSetInvincibilityFrames(1, 48);
        statusArg = 0;
        break;
    case 16:
        newStatus = 0x28050000;
        if (PLAYER.step_s == 0x80) {
            newStatus |= PLAYER_STATUS_UNK80000;
        }
        RicSetInvincibilityFrames(1, 48);
        statusArg = 0;
        break;
    case 18:
        RicSetInvincibilityFrames(1, 48);
        statusArg = 0;
        break;
    case 19:
    case 20:
    case 21:
    case 27:
    case 32:
        newStatus = NO_AFTERIMAGE;
        RicSetInvincibilityFrames(1, 48);
        statusArg = 0;
        break;
    case 22:
        newStatus = 0x28000000;
        RicSetInvincibilityFrames(1, 48);
        break;
    case 23:
    case 26:
        newStatus = PLAYER_STATUS_UNK20000000;
        if (g_CurrentRoom.stageID == 4 || g_CurrentRoom.stageID == 36) {
            newStatus |= 0x20;
        }
        break;
    case 48:
    case 49:
    case 50:
    case 51:
    case 52:
        newStatus = PLAYER_STATUS_UNK20000000;
        break;
    }

    if (s_SatMariaTimers[MARIA_PL_T_ATTACK]) {
        newStatus |= PLAYER_STATUS_UNK400;
    }
    if (s_SatMariaTimers[MARIA_PL_T_10]) {
        newStatus |= PLAYER_STATUS_SUBWPN;
    }
    if (s_SatMariaTimers[MARIA_PL_T_12]) {
        newStatus |= PLAYER_STATUS_SPELLCAST;
    }
    if (g_unkGraphicsStruct.D_80097448 != 0) {
        newStatus |= PLAYER_STATUS_UNK20000;
    }
    newStatus |= PLAYER_STATUS_UNK10000000;

    func_060A5AD4(statusArg);

    g_Player.status = newStatus;
#ifdef USE_SATURN_MARIA_PC
    SatMariaSetPcDeathStatus(newStatus);
#endif
    if (newStatus & PLAYER_STATUS_UNK20000000) {
        g_Status.D_80097BF8 |= 1;
    } else {
        g_Status.D_80097BF8 &= ~1; // MARIA.PRG 0x060A6216: and #-2
    }

    if ((g_Player.unk08 & PLAYER_STATUS_UNK10000) &&
        !(g_Player.status & PLAYER_STATUS_UNK10000)) {
        RicSetInvincibilityFrames(1, 48);
        s_SatMariaTimers[MARIA_PL_T_4] = 48;
        PLAYER.palette = 0;
    }
    // MARIA.PRG 0x060A6248: and #0x8000000, so the bit test, not newStatus.
    if (newStatus & NO_AFTERIMAGE) {
        func_060AA8AC(1, 4);
    }
    if ((s_SatMariaTimers[MARIA_PL_T_INVINCIBLE_SCENE] |
         s_SatMariaTimers[MARIA_PL_T_INVINCIBLE]) != 0) {
        g_Player.status |= PLAYER_STATUS_INVINCIBLE;
    }

    g_MariaPreviousAnimFrame = PLAYER.animCurFrame;
    func_060AA608(MARIA_FRAME_PROPS, MARIA_SUBWPN_ANIMS);

    sprite = PLAYER.unk0;
    if (PLAYER.palette == 0xFF) {
        func_0600B104(sprite->parts, 0, 1);
        sprite->flags |= 8;
    } else if (PLAYER.palette != 0) {
        if (PLAYER.palette & 0x40) {
            sprite->clutBase = 0x8000 | (PLAYER.palette & 0xF);
        } else {
            func_0600B104(sprite->parts, PLAYER.palette, 1);
        }
    } else {
        sprite->clutBase = *MARIA_PALETTE_WHITE;
    }

    PLAYER.hitboxState = 1;
    PLAYER.hitParams = 0;
    PLAYER.hitPoints = 0;
    g_Player.runDisable = 0;
    if (PLAYER.step == 16 && PLAYER.poseTimer < 0) {
        PLAYER.animCurFrame |= 0x8000;
    }

    if (g_Player.status & PLAYER_STATUS_STONE) {
        goto tail_end;
    }
    func_060AA0A0();

    if (g_unkGraphicsStruct.D_80097448 > 40 &&
        !g_CurrentEntity->nFramesInvincibility) {
        PLAYER.velocityX = PLAYER.velocityX * 3 / 4;
        PLAYER.velocityY = PLAYER.velocityY * 3 / 4;
    }

    prevX = MARIA_PREV_POS[0];
    prevY = MARIA_PREV_POS[1];
    MARIA_POS_DELTA[0] = PLAYER.posX.val - prevX;
    MARIA_POS_DELTA[1] = PLAYER.posY.val - prevY;
    MARIA_PREV_POS[0] = PLAYER.posX.val;
    MARIA_PREV_POS[1] = PLAYER.posY.val;
    vramFlag = g_Player.vram_flag;

    // MARIA.PRG 0x060A640E: a fast move (either axis above 2.0) is cut into
    // 8 substeps (12 when |vx| > 8.0), skipped above the screen top, as PS1
    // Richter (src/ric/pl_main.c). A slow move is always 4 quarter steps.
    if (ABS(PLAYER.velocityY) > 0x20000 || ABS(PLAYER.velocityX) > 0x20000) {
        div = (ABS(PLAYER.velocityX) > 0x80000) ? 12 : 8;
        PLAYER.velocityX /= div;
        PLAYER.velocityY /= div;
        if (PLAYER.posY.i.hi >= g_WidePinY) {
            func_060A54F0(1);
        }
        n = div - 1;
        for (i = 0; i < n; i++) {
            if (PLAYER.posY.i.hi >= g_WidePinY) {
                func_060A54F0(0);
            }
        }
        if (PLAYER.posY.i.hi < g_WidePinY) {
            PLAYER.posY.val = FIX(g_WidePinY - 1);
        }
        PLAYER.velocityX *= div;
        PLAYER.velocityY *= div;
    } else {
        // 0x060A64FE
        PLAYER.velocityX >>= 2;
        PLAYER.velocityY >>= 2;
        func_060A54F0(1);
        for (i = 0; i < 3; i++) {
            func_060A54F0(0);
        }
        PLAYER.velocityX <<= 2;
        PLAYER.velocityY <<= 2;
    }
    g_Player.unk04 = vramFlag;

    deltaX = PLAYER.posX.val - MARIA_PREV_POS[0];
    if (deltaX > 0xFFFFF) {
        deltaX = 0x100000;
    } else if (deltaX < -0x100000) {
        deltaX = -0x100000;
    }
    PLAYER.posX.val = MARIA_PREV_POS[0] + deltaX;

    deltaY = PLAYER.posY.val - MARIA_PREV_POS[1];
    if (deltaY > 0xFFFFF) {
        deltaY = 0x100000;
    } else if (deltaY < -0x100000) {
        deltaY = -0x100000;
    }
    PLAYER.posY.val = MARIA_PREV_POS[1] + deltaY;

    if (g_unkGraphicsStruct.D_80097448 > 40 &&
        !g_CurrentEntity->nFramesInvincibility) {
        PLAYER.velocityX = PLAYER.velocityX * 4 / 3;
        PLAYER.velocityY = PLAYER.velocityY * 4 / 3;
    }

tail_end:
    g_CurrentEntity->nFramesInvincibility = 0;
    func_060AA260();
    PLAYER.unk0->posX = PLAYER.posX.val;
    PLAYER.unk0->posY = PLAYER.posY.val;
}

void func_060A6624(u16 arg0) {
    s32 xOffset;

    xOffset = 3;
    if (PLAYER.facingLeft) {
        xOffset = -3;
    }
    PLAYER.posY.i.hi = PLAYER.posY.i.hi;
    PLAYER.posX.i.hi += xOffset;
    RicCreateEntFactoryFromEntity(g_CurrentEntity, 0x10004U, 0);
    PLAYER.posY.i.hi = PLAYER.posY.i.hi;
    PLAYER.posX.i.hi -= xOffset;
    if (arg0 & 1) {
        func_0600FB0C(3);
        PlaySfx(0x644);
    }
    if (arg0 & 2) {
        PLAYER.velocityX = 0;
        PLAYER.velocityY = 0;
    }
}
#if defined(NON_MATCHING) || defined(USE_SATURN_MARIA_PC)
void func_060A66C8(void) {
#ifdef USE_SATURN_MARIA_PC
    if (PLAYER.pose < 0x40 && s_SatMariaTimers[MARIA_PL_T_POISON] == 0) {
        if (g_unkGraphicsStruct.D_80097448 > 0x30) {
            s_SatMariaTimers[MARIA_PL_T_POISON] = 0x60;
        }
    }
    /* MARIA.PRG 0x060A6738 passes 0xC305C: UNK, SLIDE, CROUCH, ATTACK, CRASH,
     * JUMP, FACING, FALL. The old 0x20FD (from func_0600A764, not MARIA.PRG)
     * had CHECK_GROUND and no CHECK_ATTACK: she landed again on each frame
     * (walk, then run, with no input) and could not attack. */
    if (MariaCheckInput(0xC305C)) {
        return;
    }
    // MARIA.PRG 0x060A6748-0x060A69EA. Steps 0x40 (attack), 0x41 (kick) and
    // 0x42 (subweapon) wait for the end of the animation, then stand.
    MariaDecelerateX(0x2800);
    switch (PLAYER.step_s) {
    case 0:
        if (MariaCheckFacing()) {
            MariaSetWalk(0);
        } else if (s_SatMariaPadPressed & PAD_UP) {
            RicSetAnimation(SAT_MARIA_ANIM(
                (g_Player.vram_flag & 0x20) ? 0x060C28E0 : 0x060C28D8));
            PLAYER.step_s = 1;
        }
        break;
    case 1:
        if (MariaCheckFacing()) {
            MariaSetWalk(0);
        } else if (!(s_SatMariaPadPressed & PAD_UP)) {
            MariaSetStand(0);
        }
        break;
    case 3:
        if (PLAYER.poseTimer < 0) {
            if (s_SatMariaPadPressed & PAD_UP) {
                RicSetAnimation(SAT_MARIA_ANIM(0x060C28D8));
                PLAYER.step_s = 1;
            } else {
                MariaSetStand(0);
                RicSetAnimation(SAT_MARIA_ANIM(
                    (g_Player.vram_flag & 0x20) ? 0x060C2E40 : 0x060C2E34));
            }
        } else if (PLAYER.pose > 3 && MariaCheckFacing()) {
            MariaSetWalk(0);
        }
        break;
    case 0x40:
        func_060AA8AC(1, 1);
        if (PLAYER.poseTimer < 0) {
            g_Player.unk46 = 0;
            MariaSetStand(0);
            RicSetAnimation(SAT_MARIA_ANIM(
                (g_Player.vram_flag & 0x20) ? 0x060C3184 : 0x060C3164));
        } else if (PLAYER.pose <= 2) {
            MariaCheckFacing();
        } else if (PLAYER.pose > 6) {
            g_Player.unk46 = 0;
        }
        break;
    case 0x41:
        func_060AA8AC(1, 1);
        if (PLAYER.pose <= 2) {
            MariaCheckFacing();
        }
        if (PLAYER.poseTimer < 0) {
            g_Player.unk46 = 0;
            MariaSetStand(0);
            RicSetAnimation(SAT_MARIA_ANIM(
                (g_Player.vram_flag & 0x20) ? 0x060C2FF0 : 0x060C2FC8));
        }
        break;
    case 0x42:
        func_060AA8AC(1, 1);
        if (PLAYER.pose <= 2) {
            MariaCheckFacing();
        }
        if (PLAYER.poseTimer < 0) {
            g_Player.unk46 = 0;
            MariaSetStand(0);
        } else if (PLAYER.anim == SAT_MARIA_ANIM(0x060C2EA8) ||
                           PLAYER.anim == SAT_MARIA_ANIM(0x060C2E78)
                       ? PLAYER.pose > 6
                       : PLAYER.pose > 3) {
            g_Player.unk46 = 0;
        }
        break;
    default:
        break;
    }
#else
    if (PLAYER.pose < 0x40 && s_SatMariaTimers[MARIA_PL_T_POISON] == 0) {
        if (g_unkGraphicsStruct.D_80097448 > 0x30) {
            s16 xMod = (PLAYER.facingLeft != 0) ? -4 : 4;
            PLAYER.posX.i.hi += xMod;
            PLAYER.posY.i.hi -= 0x10;
            RicCreateEntFactoryFromEntity(g_CurrentEntity, MARIA_BP_EMBERS, 0);
            PLAYER.posY.i.hi += 0x10;
            PLAYER.posX.i.hi -= xMod;
            s_SatMariaTimers[MARIA_PL_T_POISON] = 0x60;
        }
    }
    if (((s32(*)(s32))func_0600A764)(0x20FD)) {
        return;
    }
    func_060AA948();
    switch (PLAYER.step_s) {
    case 0:
        if (MariaCheckFacing()) {
            func_060A714C();
        } else if (s_SatMariaPadPressed & PAD_UP) {
            RicSetAnimation((AnimationFrame*)g_MariaAnim_060C2F54);
            PLAYER.step_s = 1;
        }
        break;
    case 1:
        if (MariaCheckFacing()) {
            func_060A714C();
        } else if (!(s_SatMariaPadPressed & PAD_UP)) {
            RicSetStand(0);
        }
        break;
    case 3:
    case 0x40:
    case 0x41:
    case 0x42:
        if (PLAYER.step_s == 0x40 || PLAYER.step_s == 0x41) {
            RicSetStand(0);
        }
        break;
    default:
        break;
    }
#endif
}
#endif
#ifndef USE_SATURN_MARIA_PC
#ifndef NON_MATCHING
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60A66C8, func_060A66C8);
#endif
#endif

enum MariaInputChecks {
    CHECK_GROUND = 1,
    CHECK_FALL = 4,
    CHECK_FACING = 8,
    CHECK_JUMP = 0x10,
    CHECK_DOUBLEJUMP = 0x20,
    CHECK_CRASH = 0x40,
    CHECK_80 = 0x80,
    CHECK_GRAVITY_HIT = 0x200,
    CHECK_ATTACK = 0x1000,
    CHECK_CROUCH = 0x2000,
    CHECK_GRAVITY_FALL = 0x8000,
    CHECK_GRAVITY_JUMP = 0x10000,
    CHECK_GROUND_AFTER_HIT = 0x20000,
    CHECK_SLIDE = 0x40000,
    CHECK_UNK = 0x80000
};

#define MariaSetSpeedX(speed)                                                  \
    do {                                                                       \
        s32 _tmp_speed = (speed);                                              \
        if (g_CurrentEntity->facingLeft == 1)                                  \
            _tmp_speed = -_tmp_speed;                                          \
        g_CurrentEntity->velocityX = _tmp_speed;                               \
    } while (0)

void MariaStepWalk(void) {
    // CHECK_UNK extra
    if (!MariaCheckInput(CHECK_UNK | CHECK_FALL | CHECK_FACING | CHECK_JUMP |
                         CHECK_CRASH | CHECK_ATTACK | CHECK_CROUCH)) {
        MariaDecelerateX(FIX(0.15625)); // altered
        if (MariaCheckFacing() == 0) {
            MariaSetStand(0);
            return;
        }
        if (PLAYER.step_s != 0) {
            if (PLAYER.step_s) {
            }
        } else {
            MariaSetSpeedX(FIX(1.59375)); // altered
        }
    }
}

void func_060A6A94(void) {
    s32 velocityX;

    if (g_Player.runDisable != 0) {
        func_060A926C(0);
        return;
    }

    s_SatMariaTimers[8] = 8;
    s_SatMariaTimers[1] = 8;

    if (MariaCheckInput(0x8305C) == 0) {
        MariaDecelerateX(FIX(0.15625));
        if (MariaCheckFacing() == 0) {
            MariaSetStand(PLAYER.velocityX >> 1);
            if (s_SatMariaTimers[0xB] == 0 && !(g_Player.vram_flag & 0xC)) {
                if (g_Player.vram_flag & 0x20) {
                    RicSetAnimation(g_MariaAnimWalkStopFacingBitSet);
                } else {
                    RicSetAnimation(g_MariaAnimWalkStopFacingBitClear);
                }
                RicCreateEntFactoryFromEntity(g_CurrentEntity, 0, 0);
            }
        } else if (PLAYER.step_s == 0) {
            velocityX = FIX(2.8125);
            if (g_CurrentEntity->facingLeft == 1) {
                velocityX = -velocityX;
            }
            g_CurrentEntity->velocityX = velocityX;
        }
    }
}
void func_060A6B90(void) {
    s32 facing;

    if (PLAYER.velocityY < FIX(-1) && (g_Player.unk44 & 0x40) &&
        (s_SatMariaPadPressed & PAD_CROSS)) {
        PLAYER.velocityY = FIX(-1);
    }
    if ((g_Player.vram_flag & TOUCHING_CEILING) &&
        (PLAYER.velocityY < FIX(-1))) {
        PLAYER.velocityY = FIX(-0.25);
        g_Player.unk44 |= 0x20;
    }
    if (MariaCheckInput(0x11029)) {
        return;
    }
    switch (PLAYER.step_s) {
    case 0:
        MariaDecelerateX(0x1400);
        facing = MariaCheckFacing();
        if (facing) {
            if (g_Player.vram_flag & 0x10) {
                MariaSetSpeedX(0x2D000);
            } else if (g_Player.unk44 & 1) {
                MariaSetSpeedX(0x19000);
            } else {
                MariaSetSpeedX(0x19800);
            }
            g_Player.unk44 &= ~4;
        } else {
            g_Player.unk44 &= ~0x10;
        }
        if (PLAYER.velocityY >= 0 &&
            g_CurrentEntity->anim != &g_MariaAnimFall) {
            RicSetAnimation(&g_MariaAnimFall);
        }
        break;
    case 1:
        MariaDecelerateX(0x1400);
        func_060AA8AC(1, 1);
        if (PLAYER.step_s >= 2) {
            facing = MariaCheckFacing();
            if (facing) {
                if (g_Player.vram_flag & 0x10) {
                    MariaSetSpeedX(0x2D000);
                } else {
                    MariaSetSpeedX(0x19800);
                }
                g_Player.unk44 &= ~4;
            } else if ((s_SatMariaPadPressed & PAD_RIGHT) &&
                       !PLAYER.facingLeft) {
                MariaSetSpeedX(0x2D000);
                g_Player.unk44 &= ~4;
            } else if ((s_SatMariaPadPressed & PAD_LEFT) &&
                       PLAYER.facingLeft) {
                MariaSetSpeedX(0x2D000);
                g_Player.unk44 &= ~4;
            } else {
                g_Player.unk44 &= ~0x10;
            }
        }
        break;
    case 0x40:
    case 0x42:
        MariaDecelerateX(0x1400);
        func_060AA8AC(1, 1);
        if (PLAYER.step_s <= 2) {
            facing = MariaCheckFacing();
            if (facing) {
                MariaSetSpeedX(0x2D000);
                g_Player.unk44 &= ~4;
            } else {
                g_Player.unk44 &= ~0x10;
            }
        } else {
            if (((s_SatMariaPadPressed & PAD_RIGHT) && !PLAYER.facingLeft) ||
                ((s_SatMariaPadPressed & PAD_LEFT) && PLAYER.facingLeft)) {
                MariaSetSpeedX(0x2D000);
                g_Player.unk44 &= ~4;
            } else {
                g_Player.unk44 &= ~0x10;
            }
        }
        if (PLAYER.poseTimer < 0) {
            g_Player.unk46 = 0;
            PLAYER.step_s = 0;
            RicSetAnimation(&g_MariaAnimFall);
        }
        break;
    case 0x41:
        // MARIA.PRG 0x060A6E28: finish the air kick before returning to fall.
        func_060AA8AC(1, 1);
        if (PLAYER.poseTimer < 0) {
            g_Player.unk46 = 0;
            PLAYER.step_s = 0;
            RicSetAnimation(&g_MariaAnimFall);
        }
        break;
    case 0x70:
        if (g_Player.unk44 & 0x80) {
            func_060A9474();
            if (!(s_SatMariaPadPressed & PAD_CROSS)) {
                PLAYER.velocityY = 0xFFFB4000;
            }
            g_Player.unk44 |= 0x40;
        }
        break;
    }
    if ((PLAYER.step_s == 0 || PLAYER.step_s == 1) &&
        (g_Player.unk44 & 1) && (s_SatMariaPadPressed & PAD_DOWN) &&
        (s_SatMariaPadTapped & PAD_CROSS)) {
        RicSetAnimation(g_MariaAnim_060C2F48);
        PLAYER.step_s = 0x70;
        RicCreateEntFactoryFromEntity(g_CurrentEntity, 0x10051, 0);
        g_Player.unk44 &= ~0x80;
        PLAYER.velocityY = 0x60000;
        if (facing) {
            MariaSetSpeedX(0x5A000);
        }
        PlaySfx(0x5CA);
    }
}

void func_060A70B4(void) {
    if (MariaCheckInput(CHECK_GROUND | CHECK_FACING | CHECK_DOUBLEJUMP |
                        CHECK_ATTACK |
                        CHECK_GRAVITY_FALL) == 0) {
        MariaDecelerateX(FIX(0.078125));
        if (PLAYER.step_s == 0) {
            if ((s_SatMariaTimers[MARIA_PL_T_5] != 0) &&
                ((s_SatMariaPadTapped & PAD_CROSS) != 0)) {
                func_060A9474();
                return;
            }
            if (MariaCheckFacing() != 0) {
                MariaSetSpeedX(FIX(0.9375));
            }
        }
    }
}
void func_060A714C(void) {
    s32 i;
    s16 xShift;
    s32 facing;

    if ((s_SatMariaPadTapped & PAD_CROSS) && !g_Player.unk46 &&
        (s_SatMariaPadPressed & PAD_DOWN)) {
        for (i = 0; i < NUM_HORIZONTAL_SENSORS; i++) {
            if (g_Player.colFloor[i].effects & EFFECT_SOLID_FROM_ABOVE) {
                s_SatMariaTimers[MARIA_PL_T_7] = 8;
                return;
            }
        }
    }
    if (MariaCheckInput(0x4100C)) {
        return;
    }
    if ((s_SatMariaPadTapped & PAD_CROSS) && !g_Player.unk46 &&
        !g_Player.unk72) {
        func_060A9474();
        return;
    }
    if (!g_Player.unk72 && !g_Player.unk46 &&
        (s_SatMariaPadTapped & PAD_TRIANGLE) && func_060A9CE8()) {
        return;
    }
    MariaDecelerateX(0x2800);
    switch (PLAYER.step_s) {
    case 0:
        if (g_Player.unk48 != 0) {
            g_Player.unk48--;
        } else if (g_unkGraphicsStruct.D_80097448 > 0x18 &&
                   !g_Player.unk48) {
            xShift = 9;
            if (PLAYER.facingLeft) {
                xShift = -xShift;
            }
            PLAYER.posX.i.hi += xShift;
            PLAYER.posY.i.hi += 2;
            RicCreateEntFactoryFromEntity(g_CurrentEntity, 0x10004, 0);
            PLAYER.posY.i.hi -= 2;
            PLAYER.posX.i.hi -= xShift;
            g_Player.unk48 = 0x60;
        }
        if (!(s_SatMariaPadPressed & PAD_DOWN) &&
            (!g_Player.unk72 || !(g_Player.vram_flag & TOUCHING_CEILING))) {
            RicSetAnimation(g_MariaAnim_060C2BEC);
            PLAYER.step_s = 2;
            return;
        }
        break;
    case 1:
        if (!(s_SatMariaPadPressed & PAD_DOWN) &&
            (!g_Player.unk72 || !(g_Player.vram_flag & TOUCHING_CEILING))) {
            if (MariaCheckFacing()) {
                func_060A926C(0);
                return;
            }
            PLAYER.anim = g_MariaAnim_060C2BEC;
            PLAYER.step_s = 2;
            PLAYER.pose = 0;
            PLAYER.poseTimer = 1;
        }
        break;
    case 4:
        if (PLAYER.poseTimer != -1) {
            return;
        }
        RicSetAnimation(ric_anim_crouch);
        PLAYER.step_s = 0;
        break;
    case 2:
        if (!g_Player.unk72 || !(g_Player.vram_flag & TOUCHING_CEILING)) {
            if (MariaCheckFacing()) {
                func_060A926C(0);
                return;
            }
            if (PLAYER.poseTimer == -1) {
                MariaSetStand(0);
                return;
            }
        }
        break;
    case 3:
        if (PLAYER.poseTimer < 0) {
            RicSetAnimation(ric_anim_crouch);
            PLAYER.step_s = 0;
            return;
        }
        break;
    case 0x40:
        func_060AA8AC(1, 1);
        if (PLAYER.pose < 3) {
            MariaCheckFacing();
            if (!(s_SatMariaPadPressed & PAD_DOWN) && !g_Player.unk72) {
                PLAYER.step = MARIA_PL_S_STAND;
                PLAYER.anim = ric_anim_land_from_air_run;
                return;
            }
        }
        if (PLAYER.poseTimer < 0) {
            g_Player.unk46 = 0;
            PLAYER.step_s = 0;
            RicSetAnimation(ric_anim_crouch);
        }
        break;
    case 0x41:
        func_060AA8AC(1, 1);
        // MARIA.PRG 0x060A74AA: wait for the crouch kick's end marker.
        if (PLAYER.poseTimer < 0) {
            g_Player.unk46 = 0;
            PLAYER.step_s = 0;
            RicSetAnimation(SAT_MARIA_ANIM(0x060C309C));
        }
        break;
    }
}

void func_060A7508(void) {
    Entity* entity;
    s16 attackerOffX;
    s16 playerOffX;
    s16 distance;

    entity = PLAYER.unkB4;
#ifdef USE_SATURN_MARIA_PC
    if (entity == NULL) {
        PLAYER.entityRoomIndex = PLAYER.facingLeft;
        return;
    }
#endif
    if (entity->facingLeft) {
        attackerOffX = -entity->hitboxOffX;
    } else {
        attackerOffX = entity->hitboxOffX;
    }

    if (PLAYER.facingLeft) {
        playerOffX = -PLAYER.hitboxOffX;
    } else {
        playerOffX = PLAYER.hitboxOffX;
    }

    distance = playerOffX + PLAYER.posX.i.hi - entity->posX.i.hi - attackerOffX;
    if (ABS(distance) < 16 && entity->velocityX != 0) {
        if (entity->velocityX < 0) {
            PLAYER.entityRoomIndex = 0;
        } else {
            PLAYER.entityRoomIndex = 1;
        }
        return;
    }

    if (distance < 0) {
        PLAYER.entityRoomIndex = 0;
    } else {
        PLAYER.entityRoomIndex = 1;
    }
}
#ifndef USE_SATURN_MARIA_PC
extern AnimationFrame g_MariaAnim_060C2C28[];
extern AnimationFrame g_MariaAnim_060C2D84[];
extern AnimationFrame g_MariaAnim_060C2DA8[];
#endif

bool CalcPlayerDamage(DamageParam* damage);
s32 func_8015CAAC(s32 speed);
void func_8015FA5C(s32 arg0);
void func_060A7F70(s32 damageEffect, u32 damageKind, s16 prevStep, s32 prevStepS);

static s32 g_MariaHitStunTimer;

// Handle knockback, elemental hit effects, and damage from impacts.
void func_060A75AC(
    s32 damageEffect, u32 damageKind, s16 prevStep, s32 prevStepS) {
    DamageParam damage;
    s16 xShift;
    s32 i;

    if (g_MariaHitStunTimer != 0) {
        g_MariaHitStunTimer--;
    }

    switch (PLAYER.step_s) {
    case 0:
        PLAYER.pose = PLAYER.poseTimer = 0;
        g_Player.unk44 = g_Player.unk46 = 0;
        PLAYER.drawFlags &= ~ENTITY_ROTATE;
        if (damageKind < DAMAGEKIND_16) {
            func_060A7508();
        } else {
            PLAYER.entityRoomIndex = PLAYER.facingLeft;
        }

        if (damageEffect & ELEMENT_THUNDER) {
            RicCreateEntFactoryFromEntity(g_CurrentEntity, MARIA_BP_HIT_BY_THUNDER, 0);
            PLAYER.velocityY = FIX(-4);
            func_8015CAAC(FIX(-1.5625));
            PLAYER.step_s = 1;
            RicSetAnimation(g_MariaAnim_060C2C28);
            g_Player.damagePalette = 0;
            RicCreateEntFactoryFromEntity(g_CurrentEntity, MARIA_BP_HIT_BY_THUNDER, 0);
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_RIC_BLINK, 0x46), 0);
            s_SatMariaTimers[MARIA_PL_T_2] = 6;
            PlaySfx(0x5D4);
        } else {
            if (damageEffect & ELEMENT_ICE) {
                damageKind = DAMAGEKIND_3;
            }
            if (damageKind == DAMAGEKIND_4 || damageKind == DAMAGEKIND_5) {
                g_Player.damageTaken = PLAYER.hitPoints;
                PLAYER.posY.val--;
                PLAYER.velocityY = FIX(-0.5);
                func_8015CAAC(FIX(-8));
                PLAYER.step_s = 2;
                RicSetAnimation(g_MariaAnim_060C2C28);
                s_SatMariaTimers[MARIA_PL_T_2] = 0x200;
                PLAYER.facingLeft = PLAYER.entityRoomIndex;
            } else if (damageKind == DAMAGEKIND_2) {
                switch (prevStep) {
                case MARIA_PL_S_STAND:
                case MARIA_PL_S_WALK:
                    PLAYER.velocityY = 0;
                    func_8015CAAC(FIX(-1.5625));
                    PLAYER.step_s = 6;
                    RicSetAnimation(g_MariaAnim_060C2C28);
                    PlaySfx(0x5D4);
                    RicCreateEntFactoryFromEntity(
                        g_CurrentEntity, MARIA_BP_SKID_SMOKE, 0);
                    break;
                case MARIA_PL_S_CROUCH:
                    PLAYER.velocityY = 0;
                    func_8015CAAC(FIX(-1.5625));
                    PLAYER.step_s = 7;
                    RicSetAnimation(g_MariaAnim_060C2D84);
                    RicCreateEntFactoryFromEntity(
                        g_CurrentEntity, MARIA_BP_SKID_SMOKE, 0);
                    PlaySfx(0x5D7);
                    break;
                case MARIA_PL_S_FALL:
                case MARIA_PL_S_JUMP:
                    PLAYER.velocityY = FIX(-3);
                    func_8015CAAC(FIX(-1.5625));
                    PLAYER.step_s = 1;
                    RicSetAnimation(g_MariaAnim_060C2C28);
                    PlaySfx(0x5D4);
                    break;
                }
            } else {
                switch (prevStep) {
                case MARIA_PL_S_CROUCH:
                    PLAYER.velocityY = 0;
                    func_8015CAAC(FIX(-2));
                    PLAYER.step_s = 7;
                    RicSetAnimation(g_MariaAnim_060C2D84);
                    RicCreateEntFactoryFromEntity(
                        g_CurrentEntity, MARIA_BP_SKID_SMOKE, 0);
                    break;
                case MARIA_PL_S_FALL:
                case MARIA_PL_S_JUMP:
                    PLAYER.velocityY = FIX(-3);
                    func_8015CAAC(FIX(-2));
                    PLAYER.step_s = 1;
                    RicSetAnimation(g_MariaAnim_060C2DA8);
                    break;
                default:
                    PLAYER.velocityY = FIX(-4);
                    func_8015CAAC(FIX(-2));
                    PLAYER.step_s = 1;
                    RicSetAnimation(g_MariaAnim_060C2C28);
                    break;
                }
                PlaySfx(0x5D6);
            }

            g_Player.damagePalette = 70;
            s_SatMariaTimers[MARIA_PL_T_2] = 6;
            if (damageEffect & ELEMENT_FIRE) {
                RicCreateEntFactoryFromEntity(
                    g_CurrentEntity, FACTORY(MARIA_BP_HIT_BY_FIRE, 1), 0);
                RicCreateEntFactoryFromEntity(
                    g_CurrentEntity, MARIA_BP_HOLYWATER_FLAMES, 0);
                RicCreateEntFactoryFromEntity(
                    g_CurrentEntity, FACTORY(MARIA_BP_RIC_BLINK, 0x43), 0);
                g_Player.damagePalette = 64;
                s_SatMariaTimers[MARIA_PL_T_2] = 16;
            } else if (damageEffect & ELEMENT_CUT) {
                RicCreateEntFactoryFromEntity(
                    g_CurrentEntity, FACTORY(MARIA_BP_HIT_BY_CUT, 5), 0);
                RicCreateEntFactoryFromEntity(
                    g_CurrentEntity, FACTORY(MARIA_BP_RIC_BLINK, 0x44), 0);
                s_SatMariaTimers[MARIA_PL_T_2] = 16;
            } else if (damageEffect & ELEMENT_ICE) {
                RicCreateEntFactoryFromEntity(g_CurrentEntity, MARIA_BP_HIT_BY_ICE, 0);
                s_SatMariaTimers[MARIA_PL_T_2] = 12;
                g_Player.damagePalette = 76;
            } else {
                if (damageEffect & ELEMENT_DARK) {
                    RicCreateEntFactoryFromEntity(
                        g_CurrentEntity, MARIA_BP_HIT_BY_DARK, 0);
                    RicCreateEntFactoryFromEntity(
                        g_CurrentEntity, FACTORY(MARIA_BP_RIC_BLINK, 0x56), 0);
                    s_SatMariaTimers[MARIA_PL_T_2] = 16;
                    g_Player.damagePalette = 68;
                }
                if (damageEffect & ELEMENT_HOLY) {
                    RicCreateEntFactoryFromEntity(
                        g_CurrentEntity, MARIA_BP_HIT_BY_HOLY, 0);
                    RicCreateEntFactoryFromEntity(
                        g_CurrentEntity, FACTORY(MARIA_BP_RIC_BLINK, 0x57), 0);
                    s_SatMariaTimers[MARIA_PL_T_2] = 8;
                    g_Player.damagePalette = 72;
                }
                if (!(damageEffect & (ELEMENT_FIRE | ELEMENT_THUNDER |
                                      ELEMENT_ICE | ELEMENT_HOLY |
                                      ELEMENT_DARK | ELEMENT_CUT))) {
                    RicCreateEntFactoryFromEntity(
                        g_CurrentEntity, FACTORY(MARIA_BP_RIC_BLINK, 0x53), 0);
                }
            }
        }

        if (g_Player.unk72 != 0) {
            PLAYER.velocityY = 0;
        }
        break;

    case 1:
        if ((g_Player.vram_flag & TOUCHING_CEILING) &&
            PLAYER.velocityY < FIX(-1)) {
            PLAYER.velocityY = FIX(-1);
        }
        MariaCheckInput(CHECK_80 | CHECK_GRAVITY_HIT | CHECK_GROUND_AFTER_HIT);
        break;

    case 2:
        if ((g_Player.unk04 & TOUCHING_ANY_SLOPE) &&
            !(g_Player.vram_flag & TOUCHING_ANY_SLOPE)) {
            goto bounce;
        }
        if ((g_Player.vram_flag & TOUCHING_ANY_SLOPE) && !(g_GameTimer & 1)) {
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_SMOKE_PUFF_2, 10), 0);
        }
        if (!(g_Player.vram_flag &
              (TOUCHING_CEILING | TOUCHING_R_WALL | TOUCHING_L_WALL))) {
            break;
        }
        if (g_Player.vram_flag & TOUCHING_CEILING) {
            func_060A6624(1);
            PLAYER.velocityY = 0;
            PLAYER.velocityX /= 2;
            g_MariaHitStunTimer = 24;
            PLAYER.step_s = 5;
            goto impactDamage;
        }
        if (g_CurrentRoom.stageID != 0x18 && g_CurrentRoom.stageID != 0x38 &&
            g_CurrentRoom.stageID != 0x12) {
            for (i = 2; i < NUM_VERTICAL_SENSORS; i++) {
                if (g_Player.colWall[i].effects & EFFECT_SIDE) {
                    break;
                }
            }
            if (i == NUM_VERTICAL_SENSORS) {
                for (i = NUM_VERTICAL_SENSORS + 2;
                     i < NUM_VERTICAL_SENSORS * 2; i++) {
                    if (g_Player.colWall[i].effects & EFFECT_SIDE) {
                        break;
                    }
                }
            }
            if (i == NUM_VERTICAL_SENSORS * 2) {
            bounce:
                PLAYER.velocityY = FIX(-4);
                func_8015CAAC(FIX(-1.5625));
                xShift = PLAYER.velocityX == 0 ? -3 : 3;
                PLAYER.posY.i.hi -= 4;
                PLAYER.posX.i.hi += xShift;
                RicCreateEntFactoryFromEntity(
                    g_CurrentEntity, FACTORY(MARIA_BP_EMBERS, 9), 0);
                PLAYER.posY.i.hi += 4;
                PLAYER.posX.i.hi -= xShift;
                PlaySfx(0x644);
                func_0600FB0C(2);
                PLAYER.step_s = 1;
                goto impactDamage;
            }
        }

        g_MariaHitStunTimer = 8;
        PlaySfx(0x644);
        PLAYER.velocityY = FIX(-2.5);
        func_0600FB0C(2);
        PLAYER.step_s = 3;
        RicCreateEntFactoryFromEntity(
            g_CurrentEntity, FACTORY(MARIA_BP_SKID_SMOKE_2, 8), 0);
    impactDamage:
        damage = (DamageParam){0, DAMAGEKIND_1, g_Player.damageTaken, 0};
        if (CalcPlayerDamage(&damage)) {
            RicSetStep(MARIA_PL_S_DEAD);
            func_060A7F70(0, DAMAGEKIND_2, MARIA_PL_S_HIT, 2);
        }
        break;

    case 3:
        if (g_MariaHitStunTimer == 0) {
            MariaSetSpeedX(FIX(0.75));
            MariaCheckInput(CHECK_80 | CHECK_GRAVITY_HIT | CHECK_GROUND_AFTER_HIT);
        }
        break;

    case 5:
        MariaDecelerateX(FIX(0.15625));
        if (g_MariaHitStunTimer != 0) {
            if ((g_Player.vram_flag & TOUCHING_CEILING) && !(g_GameTimer & 3)) {
                func_060A6624(0);
            }
        } else if ((g_Player.vram_flag & (TOUCHING_L_WALL | TOUCHING_R_WALL)) &&
                   !(g_Player.vram_flag & 0xFF03)) {
            PLAYER.velocityY += FIX(0.09375);
            if (PLAYER.velocityY > FIX(7)) {
                PLAYER.velocityY = FIX(7);
            }
            if (!(g_GameTimer & 3)) {
                RicCreateEntFactoryFromEntity(
                    g_CurrentEntity, FACTORY(MARIA_BP_SKID_SMOKE_3, 4), 0);
            }
        } else {
            PLAYER.step_s = 1;
            PLAYER.pose = PLAYER.poseTimer = 0;
        }
        break;

    case 6:
    case 7: {
        u16 hitSubstep = PLAYER.step_s;
        MariaDecelerateX(FIX(0.15625));
        if (!(g_Player.vram_flag & TOUCHING_GROUND)) {
            RicSetFall();
        }
        if (PLAYER.poseTimer < 0) {
            if (hitSubstep == 6) {
                MariaSetStand(PLAYER.velocityX);
            } else {
                func_060A9194(0, PLAYER.velocityX);
            }
        }
        break;
    }
    }
}
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60A7DF4, func_060A7DF4);
#ifndef USE_SATURN_MARIA_PC
extern AnimationFrame g_MariaAnim_060C2DB8[];
#endif
extern u8 g_MariaDeathEffectBuffer[80][64];
extern u16 g_MariaDeathEffectRowsRemaining;
extern u16 g_MariaDeathEffectPixelCursor;
extern struct {
    u8 b[4];
} D_060D2914;

void func_060A7F70(
    s32 damageEffect, u32 damageKind, s16 prevStep, s32 prevStepS) {
    s32 i, j;
    u16 cursor;
    u8 mask;
    u8 deathKind;

    switch (PLAYER.step_s) {
    case 0:
        PLAYER.pose = PLAYER.poseTimer = 0;
        g_Player.unk44 = g_Player.unk46 = 0;
        PLAYER.drawFlags &= ~ENTITY_ROTATE;
        func_060A7508();
        func_8015CAAC(FIX(-0.9375));
        RicSetAnimation(g_MariaAnim_060C2DB8);
        PLAYER.velocityY = FIX(-1.625);
        PlaySfx(0x721);

        if (damageEffect & ELEMENT_FIRE) {
            func_8015FA5C(0);
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_RIC_BLINK, 0x48), 0);
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_DEATH_BY_FIRE, 2), 0);
            deathKind = 1;
        } else if (damageEffect & ELEMENT_THUNDER) {
            func_8015FA5C(2);
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_RIC_BLINK, 0x4C), 0);
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_HIT_BY_THUNDER, 1), 0);
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_HIT_BY_THUNDER, 2), 0);
            deathKind = 2;
        } else if (damageEffect & ELEMENT_ICE) {
            func_8015FA5C(3);
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_RIC_BLINK, 0x4D), 0);
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, MARIA_BP_HIT_BY_ICE, 0);
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_HIT_BY_ICE, 1), 0);
            deathKind = 3;
            PLAYER.unk1C = 0x30;
        } else {
            func_8015FA5C(1);
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_RIC_BLINK, 0x4A), 0);
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_MULTIPLE_EMBERS, 5), 0);
            deathKind = 0;
        }

        // The COFF data stores the death kind as a big-endian word.
        D_060D2914.b[0] = D_060D2914.b[1] = D_060D2914.b[2] = 0;
        D_060D2914.b[3] = deathKind;
        PLAYER.step_s++;
        break;

    case 1:
        if (PLAYER.pose <= 3) {
            break;
        }
        PLAYER.step_s++;
        /* fall through */
    case 2:
        PLAYER.velocityY += 0xB00;
        if (PLAYER.velocityY > 0x1000) {
            PLAYER.velocityY >>= 2;
            PLAYER.velocityX >>= 3;
            g_MariaDeathEffectPixelCursor = 0;
            g_MariaDeathEffectRowsRemaining = 0x40;
            PLAYER.step_s++;
        }
        break;

    case 3:
        if (g_Timer & 1) {
            break;
        }
        if ((s16)g_MariaDeathEffectRowsRemaining > 16) {
            PLAYER.velocityY += 0x233;
        } else {
            PLAYER.velocityX = PLAYER.velocityY = 0;
        }
        // Clear one nibble in each row of the tiled 4bpp sprite.
        for (i = 0; i < 4; i++) {
            cursor = g_MariaDeathEffectPixelCursor;
            mask = cursor & 1 ? 0xF0 : 0x0F;
            for (j = 0; j < 40; j++) {
                s32 row = ((cursor & 0xFF) >> 4) + (j >> 3) * 16;
                s32 col = ((cursor >> 1) & 7) + (j & 7) * 8;
                g_MariaDeathEffectBuffer[row][col] &= mask;
            }
            g_MariaDeathEffectPixelCursor = (cursor + 0x23) & 0xFF;
        }
        if (--g_MariaDeathEffectRowsRemaining == 0) {
            PLAYER.velocityY = 0;
            PLAYER.step_s = 0x80;
        }
        break;
    }
}

// Maria's RicStepStandInAir
void func_060A8248(void) {
    s16 palettes[] = {0, 20, 21, 22};

    if (PLAYER.step_s == 0) {
        PLAYER.velocityY += FIX(0.21875);
        if (PLAYER.velocityY > 0) {
            PLAYER.velocityY = 0;
            PLAYER.step_s = 1;
        }
    } else {
        PLAYER.palette = palettes[PLAYER.poseTimer & 3];
        if (g_Player.unk4E != 0) {
            g_Player.unk46 = 0;
            RicSetStep(MARIA_PL_S_JUMP);
            RicSetAnimation(&g_MariaAnimFall);
            g_Player.unk44 = 0;
            PLAYER.palette = 0;
        }
    }

    if (g_Player.unk72 != 0) {
        PLAYER.velocityY = 0;
    }
}

// Maria's RicStepEnableFlameWhip
void func_060A8308(void) {
    if (PLAYER.animCurFrame == 181 && PLAYER.poseTimer == 1) {
        RicCreateEntFactoryFromEntity(g_CurrentEntity, MARIA_BP_35, 0);
        PlaySfx(0x62F);
    }

    if (PLAYER.poseTimer < 0) {
        MariaSetStand(0);
        g_Player.unk46 = 0;
        RicCreateEntFactoryFromEntity(
            g_CurrentEntity, FACTORY(MARIA_BP_RIC_BLINK, 0x45), 0);
        s_SatMariaTimers[MARIA_PL_T_POISON] = 0x800;
    }

    if (!(g_Player.vram_flag & TOUCHING_GROUND)) {
        RicSetFall();
        g_Player.unk46 = 0;
        RicCreateEntFactoryFromEntity(
            g_CurrentEntity, FACTORY(MARIA_BP_RIC_BLINK, 0x45), 0);
        s_SatMariaTimers[MARIA_PL_T_POISON] = 0x800;
    }
}

// func_060A83C8
void RicStepHydrostorm(void) {
    if (PLAYER.poseTimer < 0) {
        MariaSetStand(0);
        g_Player.unk46 = 0;
    }

    if ((g_Player.vram_flag & TOUCHING_GROUND) == 0) {
        RicSetFall();
        g_Player.unk46 = 0;
    }
}

// func_060A841C
void RicStepGenericSubwpnCrash(void) {
    if (g_Player.unk4E) {
        MariaSetStand(0);
        g_Player.unk46 = 0;
    }

    if (!(g_Player.vram_flag & TOUCHING_GROUND)) {
        RicSetFall();
        g_Player.unk46 = 0;
    }
}

void func_060A8470(void) {
    s32 timer;

    if (PLAYER.step_s == 0) {
        DAT_060D2918 = 0x200;
        PLAYER.step_s++;
    } else {
        MariaCheckFacing();
        timer = DAT_060D2918 - 1;
        DAT_060D2918 = timer;
        if (timer == 0) {
            g_Player.unk46 = 0;
            MariaSetStand(0);
            g_Player.unk4E = 1;
        }
    }

    if (s_SatMariaPadTapped & PAD_CROSS) {
        func_060A9474();
        g_Player.unk46 = 0;
        g_Player.unk4E = 1;
        DAT_060D2918 = 0;
    }

    if (!(g_Player.vram_flag & TOUCHING_GROUND)) {
        RicSetFall();
        g_Player.unk46 = 0;
        g_Player.unk4E = 1;
        DAT_060D2918 = 0;
    }
}
void func_060A8534(void) {
    switch (PLAYER.step_s) {
    case 0:
        g_CurrentEntity->flags |= FLAG_UNK_10000;
        g_unkGraphicsStruct.unk28 = 4;
        MariaDecelerateX(FIX(0.15625));
        if (PLAYER.velocityX == 0) {
            s_SatMariaTimers[MARIA_PL_T_INVINCIBLE_SCENE] = 4;
            RicCreateEntFactoryFromEntity(g_CurrentEntity, MARIA_BP_MARIA, 0);
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_RIC_BLINK, 9), 0);
            D_801545AC = 0;
            PLAYER.step_s++;
        }
        break;
    case 1:
        D_801545AA += 64;
        PLAYER.drawFlags = ENTITY_SCALEY;
        PLAYER.scaleY = (rsin(D_801545AA) >> 0xA) + 256;
        if (D_801545AC) {
            if (--D_801545AC == 0) {
                RicCreateEntFactoryFromEntity(
                    g_CurrentEntity, MARIA_BP_MARIA_POWERS_APPLIED, 0);
                g_DeadPrologueTimer = 0x90;
                PLAYER.step_s++;
            }
        }
        break;
    case 2:
        if (--g_DeadPrologueTimer == 0) {
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, MARIA_BP_REVIVAL_COLUMN, 0);
            PLAYER.velocityY = FIX(-1);
            PlaySfx(0x6E2);
            g_DeadPrologueTimer = 0x30;
            dead_prologue_timer = 0xA0;
            PLAYER.step_s++;
        }
        break;
    case 3:
        if (--g_DeadPrologueTimer == 0) {
            PLAYER.velocityY = 0;
            g_DeadPrologueTimer = 0xC0;
            RicCreateEntFactoryFromEntity(g_CurrentEntity, MARIA_BP_36, 0);
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_37, 2), 0);
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_38, 3), 0);
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_39, 4), 0);
            s_SatMariaTimers[MARIA_PL_T_INVINCIBLE_SCENE] = 0;
            PLAYER.step_s++;
        }
        if (g_Status.hp < g_Status.hpMax) {
            g_Status.hp++;
        }
        dead_prologue_timer--;
        if ((dead_prologue_timer >= 0) && (dead_prologue_timer % 20 == 0)) {
            PlaySfx(0x6E2);
        }
        break;
    case 4:
        if (--g_DeadPrologueTimer == 0) {
            g_DeadPrologueTimer = 0x10;
            PLAYER.step_s++;
        }
        if (g_Status.hp < g_Status.hpMax) {
            g_Status.hp++;
        }
        dead_prologue_timer--;
        if ((dead_prologue_timer >= 0) && (dead_prologue_timer % 20 == 0)) {
            PlaySfx(0x6E2);
        }
        break;
    case 5:
        if (g_DeadPrologueTimer == 5) {
            PLAYER.pose = 6;
            PLAYER.palette = 0;
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, MARIA_BP_BLUE_SPHERE, 0);
        }
        if (--g_DeadPrologueTimer == 0) {
            PlaySfx(0x62F);
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, MARIA_BP_BLUE_CIRCLE, 0);
            PLAYER.step_s++;
            break;
        }
        if (g_Status.hp < g_Status.hpMax) {
            g_Status.hp++;
        }
        dead_prologue_timer--;
        if ((dead_prologue_timer >= 0) && (dead_prologue_timer % 20 == 0)) {
            PlaySfx(0x6E2);
        }
        break;
    case 6:
        if (PLAYER.poseTimer < 0) {
            PLAYER.step_s++;
        }
        break;
    case 7:
        if (PLAYER.poseTimer < 0) {
            g_CurrentEntity->flags &= ~FLAG_UNK_10000;
            g_unkGraphicsStruct.unk28 = 0;
            s_SatMariaTimers[MARIA_PL_T_INVINCIBLE_SCENE] = 4;
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_RIC_BLINK, 9), 0);
        }
        break;
    }
}

void func_060A8860(void) {
    s32 isTouchingGround;

    isTouchingGround = 0;
    if (PLAYER.facingLeft == 0 && (g_Player.vram_flag & TOUCHING_R_WALL)) {
        isTouchingGround = 1;
    }
    if (PLAYER.facingLeft && (g_Player.vram_flag & TOUCHING_L_WALL)) {
        isTouchingGround = 1;
    }
    if (PLAYER.posX.i.hi >= 312 && PLAYER.facingLeft == 0) {
        isTouchingGround = 1;
    }
    if (PLAYER.posX.i.hi <= 8 && PLAYER.facingLeft) {
        isTouchingGround = 1;
    }
    if ((PLAYER.facingLeft == 0 &&
         (g_Player.colFloor[2].effects & EFFECT_UNK_8000)) ||
        (PLAYER.facingLeft &&
         (g_Player.colFloor[3].effects & EFFECT_UNK_8000))) {
        isTouchingGround = 1;
    }
    if (isTouchingGround && PLAYER.anim != g_MariaAnim_060C2E64) {
        RicSetAnimation(g_MariaAnim_060C2E64);
        if (PLAYER.velocityX > FIX(1)) {
            PLAYER.velocityX = FIX(2);
        }
        if (PLAYER.velocityX < FIX(-1)) {
            PLAYER.velocityX = FIX(-2);
        }
        RicCreateEntFactoryFromEntity(
            g_CurrentEntity, MARIA_BP_SKID_SMOKE, 0);
    }
    if (PLAYER.anim != &g_MariaAnim_060C2E4C) {
        if (MariaCheckInput(CHECK_FALL | CHECK_CRASH)) {
            return;
        }
    }
    if (PLAYER.anim != g_MariaAnim_060C2E64 && PLAYER.pose <= 3 &&
        MariaCheckInput(CHECK_FALL | CHECK_CRASH | CHECK_FACING |
                        CHECK_SLIDE)) {
        return;
    }
    MariaDecelerateX(FIX(0.15625));
    if (PLAYER.step_s == 0) {
        if (PLAYER.anim == g_MariaAnim_060C2E64 && PLAYER.pose <= 3 &&
            !(g_GameTimer & 3)) {
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, MARIA_BP_SKID_SMOKE, 0);
        }
        if (PLAYER.poseTimer < 0) {
            func_060A9194(3, PLAYER.velocityX);
        }
    }
}

void func_060A8A38(void) {
    s32 distance;

    if (g_CurrentRoom.stageID == STAGE_TOP) {
        distance = (g_Tilemap.left << 8) + g_PlayerX;
        if (distance < 0) {
            distance = -distance;
        }
        if ((distance - 0x1F8F) > 0) {
            PLAYER.posX.i.hi--;
        }

        distance = (g_Tilemap.left << 8) + g_PlayerX;
        if (distance < 0) {
            distance = -distance;
        }
        if ((distance - 0x1F8F) < 0) {
            PLAYER.posX.i.hi++;
        }
    }

    if (g_CurrentRoom.stageID == STAGE_RTOP) {
        distance = (g_Tilemap.left << 8) + g_PlayerX;
        if (distance < 0) {
            distance = -distance;
        }
        if ((distance - 0x20EE) > 0) {
            PLAYER.posX.i.hi--;
        }

        distance = (g_Tilemap.left << 8) + g_PlayerX;
        if (distance < 0) {
            distance = -distance;
        }
        if ((distance - 0x20EE) < 0) {
            PLAYER.posX.i.hi++;
        }
    }
}
// Hold Maria in place during a room entry or castle teleport.
void func_060A8AE8(void) {
    PLAYER.velocityY = 0;
    PLAYER.velocityX = 0;
    (*SatMariaSimulatedPad()) = 0;
    s_SatMariaDemoTimer = 4;

    switch (PLAYER.step_s) {
    case 0:
    case 2:
    case 4:
        if (PLAYER.step_s != 0) {
            func_060A8A38();
        }
        if (PLAYER.pose == 5 && PLAYER.poseTimer == 1 &&
            RicCreateEntFactoryFromEntity(
                g_CurrentEntity, FACTORY(MARIA_BP_TELEPORT, PLAYER.step_s),
                0) == NULL) {
            PLAYER.poseTimer = 2;
        }
        if (PLAYER.poseTimer < 0) {
            MariaSetStand(0);
        }
        break;
    case 1:
    case 3:
    case 5:
        if (PLAYER.poseTimer < 0) {
            MariaSetStand(0);
        }
        if (g_Player.warp_flag != 0) {
            MariaSetStand(0);
        }
        break;
    }
}
#ifndef USE_SATURN_MARIA_PC
extern AnimationFrame g_MariaAnim_060C3704[];
extern AnimationFrame g_MariaAnim_060C3720[];
#endif
void func_060A9194(s32 kind, s32 velocityX);

// Update the blade dash and transition into the jump or landing state.
void func_060A8C14(void) {
    u32 oppositeDirection;
    s32 wall;

    if (!(s_SatMariaPadPressed & 0x0200) && (g_Player.unk44 & 0x80)) {
        PLAYER.step = MARIA_PL_S_JUMP;
        RicSetAnimation(g_MariaAnim_060C3704);
        MariaSetSpeedX(FIX(-1.875));
        PLAYER.velocityY = g_Player.unk72 ? 0 : FIX(-4.5);
        g_Player.unk44 = (g_Player.unk44 | 0xA) & ~4;
        PLAYER.step_s = 2;
        return;
    }

    MariaDecelerateX(FIX(0.078125));
    PLAYER.velocityY += FIX(0.0625);
    if (g_Player.vram_flag & TOUCHING_GROUND) {
        g_CurrentEntity->velocityX /= 2;
        RicCreateEntFactoryFromEntity(g_CurrentEntity, MARIA_BP_SKID_SMOKE, 0);
        PLAYER.facingLeft = (PLAYER.facingLeft + 1) & 1;
        func_060A9194(3, PLAYER.velocityX);
        PlaySfx(0x64B);
        return;
    }

    if (PLAYER.velocityX < 0) {
        oppositeDirection = PAD_RIGHT;
        wall = TOUCHING_L_WALL;
    } else if (PLAYER.velocityX > 0) {
        oppositeDirection = PAD_LEFT;
        wall = TOUCHING_R_WALL;
    } else {
        return;
    }

    if (g_Player.vram_flag & wall) {
        PLAYER.velocityX = 0;
    }
    if (s_SatMariaPadPressed & oppositeDirection) {
        MariaDecelerateX(FIX(0.15625));
    }
    if (PLAYER.velocityX > -FIX(3) && PLAYER.velocityX < FIX(3)) {
        PLAYER.facingLeft = (PLAYER.facingLeft + 1) & 1;
        PLAYER.velocityX >>= 1;
        RicSetAnimation(g_MariaAnim_060C3720);
        g_Player.unk44 = 0xA;
        PLAYER.step_s = 2;
        PLAYER.step = MARIA_PL_S_JUMP;
    }
}
void func_060A8E34(void) {
    MariaDecelerateX(FIX(0.140625));

    if (g_Entities->poseTimer < 0 ||
        (g_Entities->velocityX >= 0 ? g_Entities->velocityX <= 0x7FFF
                                    : -g_Entities->velocityX <= 0x7FFF)) {
        g_Player.unk46 = 0;
        MariaSetStand(0);
        return;
    }

    if (g_Entities->pose > 0x11U && !(g_Player.vram_flag & 1)) {
        g_Player.unk46 = 0;
        RicSetFall();
        return;
    }

    if (!(g_GameTimer & 3) && g_Entities->pose <= 0x11U &&
        (g_Player.vram_flag & 1)) {
        RicCreateEntFactoryFromEntity(g_CurrentEntity, 0x20018U, 0);
    }

    if (g_Entities->pose == 0x12 && g_Entities->poseTimer == 1 &&
        (g_Player.vram_flag & 1)) {
        RicCreateEntFactoryFromEntity(g_CurrentEntity, 0, 0);
    }
}

void func_060A8F2C(void) {
    bool loadAnim;

    loadAnim = false;
    g_Player.high_jump_timer++;
    switch (PLAYER.step_s) {
    case 0:
        if (s_SatMariaPadPressed & (PAD_LEFT | PAD_RIGHT)) {
            if (PLAYER.facingLeft) {
                if (!(s_SatMariaPadPressed & PAD_LEFT)) {
                    MariaDecelerateX(FIX(0.078125));
                }
            } else {
                if (!(s_SatMariaPadPressed & PAD_RIGHT)) {
                    MariaDecelerateX(FIX(0.078125));
                }
            }
        } else {
            MariaDecelerateX(FIX(0.078125));
        }

        if (g_Player.vram_flag & TOUCHING_CEILING) {
            func_060A6624(3);
            g_Player.high_jump_timer = 0;
            PLAYER.step_s = 2;
        } else if (g_Player.high_jump_timer > 0x1C) {
            PLAYER.step_s = 1;
            PLAYER.velocityY = FIX(-6);
        }
        break;
    case 1:
        if (g_Player.vram_flag & TOUCHING_CEILING) {
            PLAYER.step_s = 2;
            func_060A6624(3);
            g_Player.high_jump_timer = 0;
        } else {
            PLAYER.velocityY += FIX(0.375);
            if (PLAYER.velocityY > FIX(0.5)) {
                loadAnim = true;
            }
        }
        break;
    case 2:
        if (g_Player.high_jump_timer > 4) {
            loadAnim = true;
        }
        break;
    }

    if (loadAnim) {
        RicSetAnimation(&g_MariaAnimFall);
        RicSetStep(4);
    }
}
void func_8015CC28(void);

void func_060A9064(void) {
    Entity* player = &PLAYER;

    if (player->poseTimer < 0) {
        if (player->step == 53) {
            PlaySfx(0x727);
        }
        if (SaturnMariaStepDucksMusic(player->step)) {
            PlaySfx(SET_MARIA_MUSIC_RESTORE);
        }
        MariaSetStand(0);
    } else {
        RicSetInvincibilityFrames(1, 50);
        func_8015CC28();
        switch (player->step) {
        case 49 ... 53:
            break;
        case 48:
            MariaDecelerateX(FIX(0.109375));
            if (player->pose == 20 && player->poseTimer == 1) {
                MariaSetSpeedX(FIX(5));
                PlaySfx(0x725);
            }
            break;
        }
    }
}

void func_060A9130(void) { RicSetStep(0xf0); }

// func_060A8EB8
void MariaSetInit(s32 step_s) {
    PLAYER.step = MARIA_PL_S_INIT;
    PLAYER.step_s = step_s;
    PLAYER.pose = PLAYER.poseTimer = 0;
    if (step_s & 1) {
        PLAYER.anim = D_80155950;
    } else {
        PLAYER.anim = D_8015591C;
    }
}

void func_060A9194(s32 arg0, s32 arg1) {
    AnimationFrame* anim = ric_anim_crouch;

    RicSetStep(MARIA_PL_S_CROUCH);
    g_Player.unk44 = 0;
    PLAYER.velocityX = arg1;
    PLAYER.velocityY = 0;

    if (arg0 == 1) {
        PLAYER.step_s = 4;
    } else if (arg0 == 2) {
        PLAYER.step_s = 1;
    } else if (arg0 == 3) {
        PLAYER.step_s = 0;
        anim = ric_anim_land_from_air_run;
    }

    RicSetAnimation(anim);
}

// func_060A9210
// new alt animation
void MariaSetStand(s32 velocityX) {
    PLAYER.velocityX = velocityX;
    PLAYER.velocityY = 0;
    g_Player.unk44 = 0;

    RicSetStep(MARIA_PL_S_STAND);

    if (g_Player.vram_flag & IN_AIR_OR_EDGE)
        RicSetAnimation(ric_anim_stand_alt);
    else
        RicSetAnimation(ric_anim_stand);
}

void MariaSetWalk(s32 arg0) {
    if (s_SatMariaTimers[MARIA_PL_T_8] && !g_Player.runDisable) {
        func_060A9304();
        return;
    }
    s_SatMariaTimers[MARIA_PL_T_CURSE] = 8;
    if (s_SatMariaTimers[MARIA_PL_T_CURSE]) {
        s_SatMariaTimers[MARIA_PL_T_8] = 12;
    }
    s_SatMariaTimers[MARIA_PL_T_CURSE] = 12;
    g_Player.unk44 = 0;
    RicSetStep(MARIA_PL_S_WALK);
    RicSetAnimation(ric_anim_walk);
    MariaSetSpeedX(FIX(1.59375));
    PLAYER.velocityY = 0;
}
void func_060A9304(void) {
    if (g_Player.runDisable) {
        MariaSetWalk(0);
        return;
    }

    g_Player.unk44 = 0;
    RicSetStep(MARIA_PL_S_RUN);
    RicSetAnimation(ric_anim_run);
    MariaSetSpeedX(FIX(2.8125));
    s_SatMariaTimers[MARIA_PL_T_RUN] = 40;
    PLAYER.velocityY = 0;
    RicCreateEntFactoryFromEntity(
        g_CurrentEntity, FACTORY(MARIA_BP_SMOKE_PUFF, 5), 0);
}

// _RicSetFall

void RicSetFall(void) {
    if (g_Player.prev_step != 0x19 && g_Player.prev_step != 0x17) {
        g_Entities->velocityX = 0;
    }
    if (g_Player.prev_step != 1 && g_Player.prev_step != 0x19) {
        RicSetAnimation(&g_MariaAnimFall);
    }
    if (g_Player.prev_step == 0x19) {
        g_Player.unk44 = 0x10;
    }
    RicSetStep(3);
    g_Entities->velocityY = FIX(2);
    s_SatMariaTimers[5] = 8;
    s_SatMariaTimers[6] = 8;
    s_SatMariaTimers[1] = 0;
    s_SatMariaTimers[8] = 0;
    if (g_Player.prev_step == 0x17) {
        s_SatMariaTimers[6] = 0;
        s_SatMariaTimers[5] = 0;
        g_Entities->pose = 2;
        g_Entities->poseTimer = 0x10;
        g_Entities->velocityX /= 2;
    }
}
void RicSetFall(void);

s32 func_060A9474(void) {
    PlayerState* player = &g_Player;
    s32 facing;
    s32 velocityX;

    if (player->unk72 != 0) {
        ((void (*)())RicSetFall)();
        return;
    }

    facing = MariaCheckFacing();
    if (facing != 0 || g_Entities->step == 0x17) {
        RicSetAnimation(&g_MariaAnim_060C2ADC);
        if (g_Entities->step == 0x19) {
            velocityX = FIX(2.8125);
            if (g_CurrentEntity->facingLeft == 1) {
                velocityX = -velocityX;
            }
            g_CurrentEntity->velocityX = velocityX;
            player->unk44 = 0x10;
        } else {
            velocityX = FIX(1.59375);
            if (g_CurrentEntity->facingLeft == 1) {
                velocityX = -velocityX;
            }
            g_CurrentEntity->velocityX = velocityX;
            player->unk44 = 0;
        }
    } else {
        RicSetAnimation(&g_MariaAnim_060C2B18);
        g_Entities->velocityX = facing;
        player->unk44 = 4;
    }

    RicSetStep(4);
    g_Entities->velocityY = FIX(-4);
}
void func_060A955C(void) {
    if (g_Player.unk44 & 1) {
        g_Player.unk44 &= ~0x20;
        g_Player.unk44 |= 0x100;
    } else {
        g_Player.unk44 |= 0x21;
        g_Player.unk44 &= ~2;
    }
    RicSetAnimation(&g_MariaAnim_060C2ADC);
    if (MariaCheckFacing()) {
        MariaSetSpeedX(FIX(1.5625));
    }
    PLAYER.step = MARIA_PL_S_JUMP;
    PLAYER.step_s = 0;
    PLAYER.velocityY = FIX(-4.75);
    if (g_Player.unk72) {
        PLAYER.velocityY = 0;
    }
}

void func_060A9608(void) {
    s32 velocityX = FIX(1.59375);
    AnimationFrame* anim = g_MariaAnim_060C2BB8;
    Entity* entity;
    s32 speed;

    RicSetStep(MARIA_PL_S_HIGHJUMP);
    if (MariaCheckFacing()) {
        velocityX = FIX(4.78125);
        anim = g_MariaAnim_060C2B04;
    }
    entity = g_CurrentEntity;
    speed = velocityX;
    if (entity->facingLeft == 1) {
        speed = -speed;
    }
    entity->velocityX = speed;
    PLAYER.velocityY = FIX(-7.5);
    g_Player.high_jump_timer = 0;
    RicSetAnimation(anim);
    func_8015CC28();
    RicCreateEntFactoryFromEntity(g_CurrentEntity, MARIA_BP_HIGH_JUMP, 0);
    PlaySfx(0x71D);
    s_SatMariaTimers[MARIA_PL_T_12] = 4;
    if (g_Player.unk72) {
        PLAYER.velocityY = 0;
    }
}


// func_060A96D4
s32 MariaCheckSubwpnChainLimit(s16 subwpnId, s16 limit) {
    Entity* entity;
    s32 i;
    s32 nFound;
    s32 nEmpty;

    // Iterate through entities 32-48 (which hold subweapons)
    // Any that match the proposed ID increments the count.
    // If at any point the count reaches the limit, return -1.
    entity = &g_Entities[32];
    for (i = 0, nFound = 0, nEmpty = 0; i < 16; i++, entity++) {
        if (!entity->entityId) {
            nEmpty++;
        }
        if (entity->ext.subweapon.subweaponId &&
            entity->ext.subweapon.subweaponId == subwpnId) {
            nFound++;
        }
        if (nFound >= limit) {
            return -1;
        }
    }
    // This will indicate that there is an available entity slot
    // to hold the subweapon we're trying to spawn.
    // At the end, if this is zero, there are none available so return
    // -1 to indicate there is no room for the proposed subweapon.
    if (nEmpty) {
        return 0;
    }
    return -1;
}

#ifdef USE_SATURN_MARIA_PC
s32 func_060AC09C(SubweaponDef* actualSubweapon, s32 isItemCrash, s32 useHearts);
/* Subweapon throw: UP + square (MARIA.PRG 0x060A973C). 0 = thrown; any
 * other value sends func_060A9990 on to the normal attack. */
s32 func_060A973C(void) {
    SubweaponDef def;
    AnimationFrame* anim;
    s32 id;

    if (!(s_SatMariaPadPressed & PAD_UP)) {
        return 1;
    }
    id = func_060AC09C(&def, 0, 0);
    if (id <= 0) {
        return 1;
    }
    if (!def.blueprintNum) {
        return 4;
    }
    // PC only: an unported subweapon entity would spend hearts and show
    // nothing, so the normal attack runs instead (log once).
    if (!SatMariaBlueprintPorted(def.blueprintNum)) {
        RicCreateEntFactoryFromEntity(g_CurrentEntity, def.blueprintNum, 0);
        return 1;
    }
    if (MariaCheckSubwpnChainLimit(id, def.chainLimit) < 0) {
        return 2;
    }
    if (g_Player.unk72) {
        return 5;
    }
    if (!RicCreateEntFactoryFromEntity(g_CurrentEntity, def.blueprintNum, 0)) {
        return 2;
    }
    g_Status.hearts -= def.heartCost;
    s_SatMariaTimers[10] = 4;
    if (id == 1 || id == 9) {
        anim = SAT_MARIA_ANIM((g_Player.vram_flag & 0x20) ? 0x060C2F00
                                                          : 0x060C2ED8);
    } else {
        anim = SAT_MARIA_ANIM((g_Player.vram_flag & 0x20) ? 0x060C2EA8
                                                          : 0x060C2E78);
    }
    switch (PLAYER.step) {
    case 0:
    case 1:
    case 2:
        PLAYER.step = 0;
        RicSetAnimation(anim);
        break;
    case 3:
    case 4:
        PLAYER.step = 4;
        RicSetAnimation(SAT_MARIA_ANIM(0x060C2F00));
        break;
    case 25:
        PLAYER.step = 0;
        RicCreateEntFactoryFromEntity(g_CurrentEntity, 0, 0);
        RicSetAnimation(anim);
        break;
    }
    g_Player.unk46 = 3;
    PLAYER.step_s = 0x42;
    s_SatMariaTimers[10] = 4;
    return 0;
}
#else
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60A973C, func_060A973C);
#endif

int func_060A9958(int param_1) {
    int iVar2;

    iVar2 = (int)(char)g_MariaInitialAfterimageTimers[param_1];
    if (!(iVar2 <= g_Status.mp)) {
        iVar2 = 0;
    } else {
        g_Status.mp -= iVar2;
    }
    return iVar2;
}

const u32 pad_060a998c = 0xAAAAAAAB;

#ifdef USE_SATURN_MARIA_PC
/* Square: the fireball attack. charged = square released after a hold
 * (MARIA.PRG 0x060A9990). Nonzero tells MariaCheckInput that the input is
 * used (caller 0x060AAFB2 tests only r0 != 0). With too little MP the PRG
 * returns the level (r0 = r8 at 0x060A9A14, then 0x060A9A30 -> 0x060A9B96)
 * and starts nothing; this port keeps that. A tap has level 0, so it
 * returns 0; a charged release returns 1..3, and the caller then returns 2
 * (0x060AAFE4-0x060AAFE8): the release is used up, as on the Saturn. A NULL
 * factory returns 0 (0x060A9A46-0x060A9A4C); a step past 25 returns 0
 * (0x060A9A84-0x060A9A88). */
s32 SatMariaShotCost(s32 level) {
    return (s8) * (u8*)SAT_MARIA_ADDR(0x060C1980 + level);
}

s32 func_060A9990(s32 charged) {
    s32 voice = MTH_GetRand() % 3;
    s32 level = 0;
    s32 cost;

    if (charged) {
        PLAYER.palette = 0;
        level = func_060AAA2C();
        if (!level) {
            return 0;
        }
    } else if (!func_060A973C()) {
        PlaySfx(0x71C + voice);
        return 1;
    }
    // MP cost table (s8) at 0x060C1980: 5, 10, 30, 60.
    cost = SatMariaShotCost(level);
    if (cost <= 0 || cost > g_Status.mp) {
        return level;
    }
    if (!RicCreateEntFactoryFromEntity(
            g_CurrentEntity, charged ? level + 92 : 79, 0)) {
        return 0;
    }
    // A rejected PC shot (including the two-shot cap) spends no MP.
    g_Status.mp -= cost;
    PlaySfx(0x71C + voice);
    switch (PLAYER.step) {
    case 2:
        if (PLAYER.step_s != 2) {
            RicSetAnimation(SAT_MARIA_ANIM(0x060C30B0));
            PLAYER.velocityX = 0;
            break;
        }
        /* fallthrough */
    case 0:
    case 1:
        PLAYER.step = 0;
        RicSetAnimation(SAT_MARIA_ANIM(0x060C3760));
        PLAYER.velocityX = 0;
        break;
    case 3:
    case 4:
        PLAYER.step = 4;
        RicSetAnimation(SAT_MARIA_ANIM(
            (s_SatMariaPadPressed & PAD_DOWN) ? 0x060C3114 : 0x060C30EC));
        break;
    case 25:
        PLAYER.step = 0;
        RicSetAnimation(SAT_MARIA_ANIM(0x060C3760));
        RicCreateEntFactoryFromEntity(g_CurrentEntity, 0, 0);
        break;
    default:
        return 0;
    }
    PLAYER.pose = 3;
    g_Player.unk46 = 1;
    PLAYER.step_s = 0x40;
    s_SatMariaTimers[9] = 4;
    return 1;
}

/* Circle: the kick (MARIA.PRG 0x060A9BC4). The PRG function sets no r0:
 * it ignores the factory result (0x060A9C86), and its caller returns 1
 * after it on every path (0x060AB05C-0x060AB062). So it is void here. */
void func_060A9BC4(void) {
    s32 kind;

    switch (PLAYER.step) {
    case MARIA_PL_S_CROUCH:
    case MARIA_PL_S_STAND:
    case MARIA_PL_S_WALK:
        // PC only: MariaCheckInput tests attack before crouch (as the PRG
        // does), so Down + Circle pressed on the same grounded frame gave the
        // standing kick. The port takes it as the crouch kick (C145).
        if (SatMariaKickUsesCrouch(
                PLAYER.step == MARIA_PL_S_CROUCH, PLAYER.step_s == 2,
                s_SatMariaPadPressed & PAD_DOWN,
                g_Player.vram_flag & TOUCHING_GROUND)) {
            if (PLAYER.step != MARIA_PL_S_CROUCH) {
                g_Player.unk44 = 0; // as func_060A9194 on crouch entry
            }
            PLAYER.step = MARIA_PL_S_CROUCH;
            RicSetAnimation(SAT_MARIA_ANIM(0x060C3080));
            kind = 1;
            PLAYER.velocityX = 0;
            break;
        }
        PLAYER.step = MARIA_PL_S_STAND;
        RicSetAnimation(SAT_MARIA_ANIM(0x060C2FA4));
        kind = 0;
        PLAYER.velocityX = 0;
        break;
    case 3:
    case 4:
        PLAYER.step = 4;
        if (PLAYER.velocityY > 0) {
            RicSetAnimation(SAT_MARIA_ANIM(0x060C2F18));
            kind = 3;
        } else {
            RicSetAnimation(SAT_MARIA_ANIM(0x060C3734));
            kind = 2;
        }
        break;
    case 25:
        func_060A9DA4();
        return;
    default:
        return;
    }
    RicCreateEntFactoryFromEntity(g_CurrentEntity, (kind << 16) | 80, 0);
    PlaySfx(0x71F);
    g_Player.unk46 = 2;
    PLAYER.step_s = 0x41;
    s_SatMariaTimers[9] = 4;
}
#else
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60A9990, func_060A9990);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60A9BC4, func_060A9BC4);
#endif

s32 func_060A9CE8(void) {
    s32 pad[5];
    return 1;
}

void func_060A9CF8(void) { RicSetStep(0x16); }

void func_060A9D10(void) {
    MariaCheckFacing();
    RicSetStep(MARIA_PL_S_SLIDE);
    RicSetAnimation(&g_MariaAnim_060C2E4C);
    g_CurrentEntity->velocityY = 0;
    MariaSetSpeedX(FIX(6.625));
    func_060AA948();
    RicCreateEntFactoryFromEntity(g_CurrentEntity, MARIA_BP_25, 0);
    RicCreateEntFactoryFromEntity(g_CurrentEntity, MARIA_BP_SKID_SMOKE, 0);
    PlaySfx(0x617);
    s_SatMariaTimers[MARIA_PL_T_12] = 4;
}
void func_060A9DA4(void) {
    g_Player.unk44 = 0;
    RicSetStep(MARIA_PL_S_SLIDE_KICK);
    RicSetAnimation(g_MariaAnim_060C2F8C);
    g_CurrentEntity->velocityY = FIX(-2);
    MariaSetSpeedX(FIX(6.625));
    func_060AA948();
    RicCreateEntFactoryFromEntity(g_CurrentEntity, MARIA_BP_25, 0);
    PlaySfx(0x71D);
    s_SatMariaTimers[MARIA_PL_T_12] = 4;
    RicCreateEntFactoryFromEntity(g_CurrentEntity, MARIA_BP_31, 0);
}
#ifndef USE_SATURN_MARIA_PC
extern AnimationFrame g_MariaAnim_060C2E04[];
#endif

// Start the standing backdash.
void func_060A9E40(void) {
    s32 speed;
    Entity* entity;

    PLAYER.step = MARIA_PL_S_STAND;
    PLAYER.step_s = 3;
    speed = FIX(-4.375);
    entity = g_CurrentEntity;
    if (entity->facingLeft == 1) {
        speed = -speed;
    }
    entity->velocityX = speed;
    PLAYER.velocityY = 0;
    RicSetAnimation(g_MariaAnim_060C2E04);
    RicCreateEntFactoryFromEntity(g_CurrentEntity, MARIA_BP_SKID_SMOKE, 0);
    g_Player.unk46 = 0;
    PlaySfx(0x616);
}

// Start the blade dash and enable its afterimages.
void func_060A9EC4(void) {
    s32 speed;
    Entity* entity;

    RicSetStep(MARIA_PL_S_BLADEDASH);
    RicSetAnimation(&g_MariaAnim_060C2ADC);
    entity = g_CurrentEntity;
    entity->velocityY = 0;
    speed = FIX(6.625);
    if (entity->facingLeft == 1) {
        speed = -speed;
    }
    entity->velocityX = speed;
    g_Player.unk46 = 5;
    s_SatMariaTimers[MARIA_PL_T_12] = 4;
    RicCreateEntFactoryFromEntity(entity, MARIA_BP_BLADE_DASH, 0);
    func_8015CC28();
    PlaySfx(0x71F);
    PlaySfx(0x71A);
}
#ifndef USE_SATURN_MARIA_PC
extern AnimationFrame g_MariaAnim_060C3518[];
extern AnimationFrame g_MariaAnim_060C31AC[];
extern AnimationFrame g_MariaAnim_060C33D8[];
extern AnimationFrame g_MariaAnim_060C32BC[];
extern AnimationFrame g_MariaAnim_060C3258[];
#endif

// Select the spell state and spawn its effect.
void func_060A9F84(u32 spell) {
    static const struct {
        AnimationFrame* anim;
        u8 step;
        u8 blueprint;
        u16 sfx;
    } spells[] = {
        {g_MariaAnim_060C3518, 0x30, 0x53, 0x5CC},
        {g_MariaAnim_060C31AC, 0x31, 0x54, 0x5D3},
        {g_MariaAnim_060C33D8, 0x32, 0x55, 0x5D2},
        {g_MariaAnim_060C32BC, 0x33, 0x56, 0x5D1},
        {g_MariaAnim_060C3258, 0x34, 0x57, 0x5D0},
        {g_MariaAnim_060C3258, 0x35, 0x17, 0},
    };

    if (spell >= LEN(spells)) {
        spell = 0;
    }
    RicSetAnimation(spells[spell].anim);
    RicSetStep(spells[spell].step);
    func_8015FA5C(spell + 5);
    g_CurrentEntity->velocityY = 0;
    g_CurrentEntity->velocityX = 0;
    if (SaturnMariaStepDucksMusic(PLAYER.step)) {
        PlaySfx(SET_MARIA_MUSIC_DUCK);
    }
    if (spells[spell].sfx != 0) {
        PlaySfx(spells[spell].sfx);
    }
    if (spell == 3) {
        func_060AA8AC(1, 1);
    } else if (spell == 5) {
        RicCreateEntFactoryFromEntity(g_CurrentEntity, 0x66, 0);
    }
    RicCreateEntFactoryFromEntity(g_CurrentEntity, spells[spell].blueprint, 0);
}
#ifdef USE_SATURN_MARIA_PC
// The SH-2 capture and fade routines read these byte tables from MARIA.PRG.
#define g_MariaAfterimageTimers ((const u8*)SAT_MARIA_ADDR(0x060C1988))
#define g_MariaAfterimageFadeSteps ((const u8*)SAT_MARIA_ADDR(0x060C199C))
#define g_MariaAfterimageFadeThresholds ((const u8*)SAT_MARIA_ADDR(0x060C19AC))
#else
extern u8 g_MariaAfterimageTimers[];
extern u8 g_MariaAfterimageFadeSteps[];
extern u8 g_MariaAfterimageFadeThresholds[];
#endif
void func_0600AA18(s32 mode);

// Shared with the player update and afterimage renderer.
s16 g_MariaPreviousAnimFrame;
u8 g_MariaAfterimageSlots[6];
#ifdef USE_SATURN_MARIA_PC
SatMariaGhost g_SatMariaGhosts[3];
#endif

// Capture the player sprite and advance the afterimage ring.
void func_060AA0A0(void) {
    Entity* trail = &g_Entities[E_AFTERIMAGE_1];
    ET_AfterImage* afterimage = &trail->ext.afterImage;
    Primitive* prim;
    u8 slot;
    s32 i;

    if (afterimage->disableFlag) {
        return;
    }

    if (((s_SatMariaPadTapped | (s_SatMariaPadHeld & ~s_SatMariaPadPressed)) &
         ~8U) ||
        PLAYER.velocityY > FIX(0.5)) {
        afterimage->index = 0;
        afterimage->timer = 0;
    } else {
        if (afterimage->index > 9) {
            return;
        }
        if (afterimage->timer == 0) {
            afterimage->timer = g_MariaAfterimageTimers[afterimage->index];
        }
        if (--afterimage->timer == 0) {
            afterimage->index++;
            afterimage->timer = g_MariaAfterimageTimers[afterimage->index];
        }
    }

    if (trail->poseTimer != 0) {
        trail->poseTimer--;
        return;
    }

    if (trail->flags & FLAG_HAS_PRIMS) {
        prim = &g_PrimBuf[trail->primIndex];
        for (i = 0; prim != NULL && i < trail->entityId; i++) {
            prim = prim->next;
        }
        if (prim != NULL) {
            prim->unk6 = prim->unk8 = prim->unkA = 0x80;
            prim->x0 = PLAYER.posX.val >> 16;
            prim->y0 = PLAYER.posY.val >> 16;
            prim->x1 = g_MariaPreviousAnimFrame;
            prim->y1 = 0;
            prim->x2 = PLAYER.facingLeft;
            prim->y2 = PLAYER.palette;
            func_0600AA18(1);
        }
    }

    slot = (u8)trail->entityId;
    for (i = 0; i < LEN(g_MariaAfterimageSlots); i++) {
        u8 age = slot + LEN(g_MariaAfterimageSlots) - i;
        if (age > 5) {
            age -= LEN(g_MariaAfterimageSlots);
        }
        g_MariaAfterimageSlots[i] = age;
    }
    trail->poseTimer = 2;
    if (++trail->entityId > 5) {
        trail->entityId = 0;
    }
}
#ifdef USE_SATURN_MARIA_PC
s32 SatMariaInvincibleScene(void) {
    return s_SatMariaTimers[MARIA_PL_T_INVINCIBLE_SCENE];
}
void SatMariaSetInvincibleScene(s32 frames) {
    s_SatMariaTimers[MARIA_PL_T_INVINCIBLE_SCENE] = frames;
}
void SatMariaSetKickHit(s32 hit) {
    if (hit) {
        g_Player.unk44 |= 0x80;
    } else {
        g_Player.unk44 &= ~0x80;
    }
}
#endif
void func_060AA260(void) {
    Entity* afterImage;
    Entity* ghost;
    Primitive* prim;
    SpriteObject* sprite;
    SprGourTbl* gour;
    s32 i;
    s32 fadeStep;
    s32 fadeThreshold;
    s32 resetAnim;
    u32 color;

    afterImage = &g_Entities[E_AFTERIMAGE_1];
    if (!(afterImage->flags & FLAG_HAS_PRIMS)) {
        return;
    }
    resetAnim = afterImage->ext.afterImage.resetFlag;
    prim = &g_PrimBuf[afterImage->primIndex];
    fadeStep = g_MariaAfterimageFadeSteps[afterImage->ext.afterImage.index];
    fadeThreshold =
        g_MariaAfterimageFadeThresholds[afterImage->ext.afterImage.index];
    if (prim == NULL) {
        return;
    }

    for (i = 0; prim != NULL; i++, prim = prim->next) {
        if ((u16)prim->unk6 > (u16)fadeThreshold) {
            prim->unk6 -= fadeStep;
        }
        // 0x060AA2CC: cmp/hi #111 skips, so the blue rises below 112.
        if ((u16)prim->unk6 <= 111 && (u16)prim->unkA <= 239) {
            prim->unkA += 6;
        }
        if ((u16)prim->unk6 > 87) {
            prim->y1 = 0;
        } else {
            prim->y1 = 16;
        }
        if ((u16)prim->unk6 <= (u16)fadeThreshold) {
            prim->x1 = 0;
        }

        if (((g_Timer ^ (u32)i) & 1) == 0) {
            continue;
        }
#ifdef USE_SATURN_MARIA_PC
        // The PC draws the ghosts as PS1 player entities 1-3
        // (SatMariaGhostsToPc); hand over the state the Saturn sprite gets.
        {
            SatMariaGhost* g = &g_SatMariaGhosts[i >> 1];
            if (resetAnim != 0) {
                prim->x1 = 0;
            }
            g->x = prim->x0;
            g->y = prim->y0;
            g->frame = prim->x1;
            g->facing = (u8)prim->x2;
            g->age = (afterImage->entityId + 11 - i) % 6;
            g->blend = (u8)prim->y1;
            g->r = (u8)prim->unk6;
        }
        continue;
#endif
        ghost =&g_Entities[E_AFTERIMAGE_1 + (i >> 1)];
        ghost->posX.i.hi = prim->x0;
        ghost->posY.i.hi = prim->y0;
        ghost->animCurFrame = prim->x1;
        ghost->unk1C = (u8)(prim->y1 >> 8);
        ghost->facingLeft = prim->x3;
        ghost->palette = prim->y3;
        ghost->zPriority = D_609985A - 2;
        if (resetAnim != 0) {
            ghost->animCurFrame = 0;
            prim->x1 = 0;
        }

        UpdateEntitySprite(ghost);
        sprite = ghost->unk0;
        sprite->slotAndStreamId = (sprite->slotAndStreamId & 0xFF80) |
                                  ((g_MariaAfterimageSlots[0] + 64) & 0x7F);
        if (prim->y1 != 0) {
            sprite->flags |= 0x80;
        } else {
            sprite->flags &= ~0x80;
        }
        sprite->clutBase = D_609985A - (g_MariaAfterimageSlots[0] + 2);
        sprite->slotAndStreamId |= 0x80;

        gour = GetSpriteObjectGourTbl(sprite);
        color = 0x8000 + (((u16)prim->unkA >> 3) << 10) +
                (((u16)prim->unk6 >> 3) << 5) + ((u16)prim->unk6 >> 3);
        gour->entry[0] = color;
        gour->entry[1] = color;
        gour->entry[2] = color;
    }
}


// RicSetStep
void RicSetStep(s16 step) {
    PLAYER.step = step;
    PLAYER.step_s = 0;
}

void RicSetAnimation(AnimationFrame* anim) {
    g_CurrentEntity->anim = anim;
    g_CurrentEntity->poseTimer = 0;
    g_CurrentEntity->pose = 0;
}

#include "update_entity_sprite.h"

INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AA608, func_060AA608);

// func_060AA754
void MariaDecelerateX(s32 speed) {
    if (g_CurrentEntity->velocityX < 0) {
        g_CurrentEntity->velocityX += speed;
        if (g_CurrentEntity->velocityX > 0) {
            g_CurrentEntity->velocityX = 0;
        }
    } else {
        g_CurrentEntity->velocityX -= speed;
        if (g_CurrentEntity->velocityX < 0)
            g_CurrentEntity->velocityX = 0;
    }
}

// func_060AA784
void RicDecelerateY(s32 speed) {
    if (g_CurrentEntity->velocityY < 0) {
        g_CurrentEntity->velocityY += speed;
        if (g_CurrentEntity->velocityY > 0) {
            g_CurrentEntity->velocityY = 0;
        }
    } else {
        g_CurrentEntity->velocityY -= speed;
        if (g_CurrentEntity->velocityY < 0) {
            g_CurrentEntity->velocityY = 0;
        }
    }
}

// func_060AA7B4
s32 RicCheckFacing(void) {
    if (g_Player.unk44 & 2) {
        return 0;
    }

    if (PLAYER.facingLeft == 1) {
        if (s_SatMariaPadPressed & PAD_RIGHT) {
            PLAYER.facingLeft = 0;
            g_Player.unk4C = 1;
            return -1;
        } else if (s_SatMariaPadPressed & PAD_LEFT) {
            return 1;
        }
    } else {
        if (s_SatMariaPadPressed & PAD_RIGHT) {
            return 1;
        }
        if (s_SatMariaPadPressed & PAD_LEFT) {
            PLAYER.facingLeft = 1;
            g_Player.unk4C = 1;
            return -1;
        }
    }
    return 0;
}

// func_060AA830
int func_8015CAAC(s32 speed) {
    if (PLAYER.entityRoomIndex == 1)
        speed = -speed;
    PLAYER.velocityX = speed;
    return speed;
}

// func_060AA854
void RicSetInvincibilityFrames(s32 kind, s16 invincibilityFrames) {
    if (!kind) {
        RicCreateEntFactoryFromEntity(
            g_CurrentEntity, FACTORY(MARIA_BP_RIC_BLINK, 0x15), 0);
        if (s_SatMariaTimers[MARIA_PL_T_INVINCIBLE_SCENE] <=
            invincibilityFrames) {
            s_SatMariaTimers[MARIA_PL_T_INVINCIBLE_SCENE] = invincibilityFrames;
        }
    } else if (s_SatMariaTimers[MARIA_PL_T_INVINCIBLE] <= invincibilityFrames) {
        s_SatMariaTimers[MARIA_PL_T_INVINCIBLE] = invincibilityFrames;
    }
}

// DisableAfterImage

void func_060AA8AC(s32 resetAnims, s32 arg1) {
    Entity* entity;
    Primitive* prim;
    s32 i;

    if (resetAnims != 0) {
        g_Entities[1].ext.afterImage.resetFlag = 1;
        entity = &g_Entities[1];
        i = 0;
        for (; i <= 2; i++) {
            entity->animCurFrame = 0;
            entity->unk0->flags = 0;
            entity++;
        }

        prim = (g_Entities[E_AFTERIMAGE_1].flags & FLAG_HAS_PRIMS)
                   ? &g_PrimBuf[g_Entities[E_AFTERIMAGE_1].primIndex]
                   : NULL;
        while (prim != NULL) {
            prim->x1 = 0;
            prim = prim->next;
        }
    }

    g_Entities[1].ext.afterImage.disableFlag = 1;
    g_Entities[1].ext.afterImage.index = 10;

    if (arg1 != 0) {
        if (arg1 <= 3) {
            s_SatMariaTimers[MARIA_PL_T_AFTERIMAGE_DISABLE] = 4;
        } else {
            s_SatMariaTimers[MARIA_PL_T_AFTERIMAGE_DISABLE] = arg1;
        }
    }
}

// func_060AA948
void func_8015CC28(void) {
    g_Entities[E_AFTERIMAGE_1].ext.afterImage.disableFlag =
        g_Entities[E_AFTERIMAGE_1].ext.afterImage.resetFlag =
            g_Entities[E_AFTERIMAGE_1].ext.afterImage.index =
                g_Entities[E_AFTERIMAGE_1].ext.afterImage.timer = 0;
}

void func_060AA974(void) { func_060AA8AC(1, 1); }

void func_060AA9EC(void) {
    g_CurrentEntity = &PLAYER;
    if (g_unkGraphicsStruct.unk28 == 4) {
        func_060AA608(g_MariaFrameProperties, g_MariaAnimationGroups);
    }
}

s32 func_060AAA2C(void) {
    s32 ret = 0;

    if (g_Player.unk3FC > 300) {
        ret = 3;
    } else if (g_Player.unk3FC > 200) {
        ret = 2;
    } else if (g_Player.unk3FC > 100) {
        ret = 1;
    }

    return ret;
}
int MariaCheckInput(s32 checks) {
    s32 velYChange;
    u32 effects;

    if ((checks & CHECK_FACING) && g_Player.unk46 == 0) {
        MariaCheckFacing();
    }
    velYChange = 0;
    if (checks & CHECK_GRAVITY_FALL) {
        velYChange = 0x3400;
    }
    if (checks & CHECK_GRAVITY_JUMP) {
        if (PLAYER.velocityY < 0x6000 && PLAYER.velocityY > 0xFFFFE000 &&
            !(g_Player.unk44 & 0x20) && (s_SatMariaPadPressed & PAD_CROSS)) {
            velYChange = 0xA66;
        } else {
            velYChange = 0x3400;
        }
    }
    if (checks & CHECK_GRAVITY_HIT) {
        if (PLAYER.velocityY < 0x6000 && PLAYER.velocityY > 0xFFFFE000) {
            velYChange = 0x1A00;
        } else {
            velYChange = 0x3400;
        }
    }
    if (g_unkGraphicsStruct.D_80097448 > 0x28) {
        velYChange /= 4;
    }
    PLAYER.velocityY += velYChange;
    if (PLAYER.velocityY > 0x70000) {
        PLAYER.velocityY = 0x70000;
    }
    if ((checks & CHECK_80) && (g_Player.vram_flag & TOUCHING_CEILING) &&
        (PLAYER.velocityY < FIX(-1))) {
        PLAYER.velocityY = FIX(-1);
    }
    if (PLAYER.velocityY >= 0) {
        if ((checks & CHECK_GROUND) && (g_Player.vram_flag & TOUCHING_GROUND)) {
            switch (g_Player.unk46) {
            case 0:
            default:
                if (g_Player.unk44 & 8) {
                    func_060A9194(3, PLAYER.velocityX);
                    PlaySfx(SFX_STOMP_SOFT_A);
                    RicCreateEntFactoryFromEntity(g_CurrentEntity, 0, 0);
                    return true;
                }
                if (PLAYER.velocityY > 0x6E000) {
                    func_060A9194(1, 0);
                    PlaySfx(SFX_STOMP_SOFT_A);
                    RicCreateEntFactoryFromEntity(g_CurrentEntity, 0, 0);
                } else if (s_SatMariaPadPressed & (PAD_LEFT | PAD_RIGHT)) {
                    if ((g_Player.unk44 & 0x10) && !g_Player.runDisable) {
                        func_060A9304();
                    } else {
                        func_060A926C(0);
                    }
                } else {
                    // MARIA.PRG 0x060AAC2A: no direction lands in the stand
                    PlaySfx(0x64C); // SFX_STOMP_SOFT_B in include/sfx.h
                    MariaSetStand(0);
                }
                return true;
            case 1:
                if (PLAYER.velocityY > 0x6E000) {
                    func_060A9194(1, 0);
                    PlaySfx(0x647);
                    RicCreateEntFactoryFromEntity(g_CurrentEntity, 0, 0);
                } else {
                    PLAYER.step = MARIA_PL_S_STAND;
                    PLAYER.anim = g_MariaAnim_060C30EC;
                    if (!(g_Player.unk44 & 8)) {
                        PLAYER.velocityX = 0;
                    } else {
                        RicCreateEntFactoryFromEntity(g_CurrentEntity, 0, 0);
                        PlaySfx(0x647);
                    }
                }
                PLAYER.velocityY = 0;
                g_Player.unk44 = 0;
                return true;
            case 2:
                func_060A9194(0, 0);
                PlaySfx(SFX_STOMP_SOFT_A);
                if (!(g_Player.unk44 & 8)) {
                    PLAYER.velocityX = 0;
                } else {
                    RicCreateEntFactoryFromEntity(g_CurrentEntity, 0, 0);
                    PlaySfx(SFX_STOMP_SOFT_A);
                }
                PLAYER.velocityY = 0;
                g_Player.unk44 = 0;
                return true;
            case 3:
                if (PLAYER.velocityY > 0x6E000 || (g_Player.unk44 & 8)) {
                    PlaySfx(SFX_STOMP_SOFT_A);
                    RicCreateEntFactoryFromEntity(g_CurrentEntity, 0, 0);
                }
                PLAYER.velocityY = 0;
                if (!(g_Player.unk44 & 8)) {
                    PLAYER.velocityX = 0;
                }
                PLAYER.step = MARIA_PL_S_STAND;
                PLAYER.anim = g_MariaAnim_060C30EC;
                g_Player.unk44 = 0;
                return true;
            }
        } else if ((checks & CHECK_GROUND_AFTER_HIT) &&
                   (g_Player.vram_flag & TOUCHING_GROUND)) {
            func_060A9194(1, PLAYER.velocityX);
            PlaySfx(SFX_STOMP_SOFT_A);
            RicCreateEntFactoryFromEntity(g_CurrentEntity, 0, 0);
            return true;
        }
    }
    if ((checks & CHECK_FALL) && !(g_Player.vram_flag & TOUCHING_GROUND)) {
        if (g_Player.unk46) {
            if (g_Player.unk46 == 1) {
                PLAYER.step_s = 0x40;
                PLAYER.step = MARIA_PL_S_JUMP;
                PLAYER.anim = g_MariaAnim_060C2F48;
                return true;
            }
            if (g_Player.unk46 == 3) {
                PLAYER.step_s = 0x42;
                PLAYER.step = MARIA_PL_S_JUMP;
                PLAYER.anim = g_MariaAnim_060C2F48;
                return true;
            }
        } else {
            RicSetFall();
            return true;
        }
    }
    if ((checks & CHECK_CRASH) && (s_SatMariaPadTapped & PAD_TRIANGLE) &&
        func_060A9CE8()) {
        return true;
    }
    if ((checks & CHECK_SLIDE) &&
        !(PLAYER.facingLeft == 0 &&
          g_Player.colFloor[2].effects & EFFECT_UNK_8000) &&
        !(PLAYER.facingLeft &&
          g_Player.colFloor[3].effects & EFFECT_UNK_8000) &&
        (PLAYER.posX.i.hi < 312 || PLAYER.facingLeft != 0) &&
        (PLAYER.posX.i.hi >= 5 || !PLAYER.facingLeft) &&
        (s_SatMariaPadPressed & PAD_DOWN) &&
        (s_SatMariaPadTapped & PAD_CROSS)) {
        func_060A9D10();
        return true;
    }
    if ((checks & CHECK_JUMP) && (s_SatMariaPadTapped & PAD_CROSS)) {
        func_060A9474();
        return true;
    }
    // MARIA.PRG 0x060AAF6C: the air jump. 0x060A955C sets 0x21 on the first
    // one and 0x100 on the second, so a third press does nothing.
    if ((checks & CHECK_DOUBLEJUMP) && (s_SatMariaPadTapped & PAD_CROSS) &&
        (g_Player.unk44 & 0x101) != 0x101) {
        func_060A955C();
        return true;
    }
    // MARIA.PRG 0x060AAF94: tap square to attack, C (PSX circle) to kick,
    // release square for the charged attack.
    // PC cadence approximation: let the PRG attack poses play out between
    // taps. Jump, movement and landing checks still run above this point.
    if ((checks & CHECK_ATTACK) &&
        !SatMariaAttackPlaying(PLAYER.step_s, PLAYER.poseTimer)) {
        if (s_SatMariaPadTapped & PAD_SQUARE) {
            if (func_060A9990(0)) {
                return true;
            }
        } else if (s_SatMariaPadTapped & 0x0200) {
            func_060A9BC4();
            return true;
        } else if (s_SatMariaPadHeld & ~s_SatMariaPadPressed & PAD_SQUARE) {
            if (func_060A9990(1)) {
                return true;
            }
        }
    }
    if ((checks & CHECK_CROUCH) && (s_SatMariaPadPressed & PAD_DOWN)) {
        func_060A9194(2, 0);
        return true;
    }
    if ((checks & CHECK_UNK) &&
        g_CurrentEntity->anim != g_MariaAnim_060C2E04 &&
        (s_SatMariaPadTapped & PAD_R1)) {
        func_060A9E40();
        return true;
    }
    return false;
}

void func_060AB088(void) {
    s32 ret;
    s16 y;
    s32 i;
    s32 effects;
    s32 x;
    s32 checkY;
    s16* yPtr;

    ret = 0;
    yPtr = &PLAYER.posY.i.hi;
    y = *yPtr;
    if (g_Player.vram_flag & 1) {
        return;
    }
    if (g_Player.unk78 == 1) {
        return;
    }
    if (y > 47) {
        if (y <= 176) {
            return;
        }
        *yPtr = y + 32;
        while (1) {
            for (i = 0; i < NUM_HORIZONTAL_SENSORS; i++) {
                x = PLAYER.posX.val + g_RicSensorsCeiling[i].x;
                checkY = *yPtr + g_RicSensorsCeiling[i].y;
                CheckCollision(x, checkY, &g_Player.colCeiling[i], 0);
                effects = g_Player.colCeiling[i].effects & 0x41;
                if (effects == 1 ||
                    (g_Player.colCeiling[2].effects & 0x41) == 1 ||
                    (g_Player.colCeiling[3].effects & 0x41) == 1) {
                    PLAYER.velocityY = 0;
                    ret = 1;
                    (*yPtr)++;
                } else {
                    break;
                }
            }
            if (!ret) {
                break;
            }
            if (*yPtr - 8 <= 176) {
                break;
            }
        }
        if (ret) {
            *yPtr -= 8;
        } else {
            *yPtr = 2;
        }
        return;
    }
    *yPtr = y - 16;
    while (1) {
        for (i = 0; i < NUM_HORIZONTAL_SENSORS; i++) {
            x = PLAYER.posX.val + g_RicSensorsFloor[i].x;
            checkY = *yPtr + g_RicSensorsFloor[i].y;
            CheckCollision(x, checkY, &g_Player.colFloor[i], 0);
            effects = g_Player.colFloor[i].effects & 0x81;
            if (effects != 1 &&
                (g_Player.colFloor[1].effects & 0x81) != 1 &&
                (g_Player.colFloor[2].effects & 0x81) != 1 &&
                (g_Player.colFloor[3].effects & 0x81) != 1) {
                break;
            }
            PLAYER.velocityY = 0;
            ret = 1;
            (*yPtr)--;
        }
        if (!ret) {
            break;
        }
        if (*yPtr + 8 > 47) {
            break;
        }
    }
    if (ret) {
        *yPtr += 8;
    } else {
        *yPtr += 16;
    }
}


// func_060AB258
void RicGetPlayerSensor(Collider* col) {
    col->unk14 = g_RicSensorsWall[0].x;
    col->unk1C = g_RicSensorsWall[0].y;
    col->unk18 = g_RicSensorsFloor[1].y - FIX(1);
    col->unk20 = g_RicSensorsCeiling[1].y + FIX(1);
}

// Resolve floor contact, including one-sided surfaces and slope edges.
void func_060AB294(void) {
    Collider col;
    s32 i;
    s32 yOffset = 0;
    s32 x, y, xOffset, xMax;
    u32 effects, surface, slopeDirection, flags;

    if (g_unkGraphicsStruct.unk20) {
        g_Player.vram_flag = TOUCHING_GROUND;
        return;
    }
    if (PLAYER.velocityY == 0 && (g_Player.unk04 & TOUCHING_GROUND)) {
        i = 0;
        yOffset = FIX(4);
    } else {
        i = 1;
    }

    for (; i < NUM_HORIZONTAL_SENSORS; i++, yOffset = 0) {
        Collider* floor = &g_Player.colFloor[i];
        if (floor->effects & EFFECT_SOLID_FROM_BELOW) {
            continue;
        }
        if (!(floor->effects & EFFECT_SIDE) && PLAYER.velocityY < 0 &&
            !(PLAYER.step == MARIA_PL_S_SLIDE_KICK &&
              (floor->effects & EFFECT_UNK_8000))) {
            continue;
        }

        surface = floor->effects &
                  (EFFECT_UNK_8000 | EFFECT_UNK_0800 | EFFECT_SOLID);
        if (surface == EFFECT_SOLID || (surface & EFFECT_UNK_0800)) {
            x = PLAYER.posX.val + g_RicSensorsFloor[i].x;
            y = PLAYER.posY.val + g_RicSensorsFloor[i].y;
            CheckCollision(x, y + floor->unk18 - FIX(1), &col, 0);
            effects = col.effects;
            if (!(effects & EFFECT_SOLID)) {
                if (floor->effects == EFFECT_SOLID && PLAYER.velocityY < 0 &&
                    PLAYER.step != MARIA_PL_S_SLIDE_KICK) {
                    continue;
                }
                PLAYER.posY.val += yOffset +
                    ((surface & EFFECT_UNK_0800) ? floor->unk8 : floor->unk18);
                g_Player.vram_flag |= TOUCHING_GROUND;
                return;
            }
            if ((effects & (EFFECT_UNK_8000 | EFFECT_BLOCK)) ==
                (EFFECT_UNK_8000 | EFFECT_SOLID)) {
                if (i < 2) {
                    g_Player.vram_flag |= (effects & 0x7000) |
                                          TOUCHING_ANY_SLOPE | TOUCHING_GROUND;
                    PLAYER.posY.val += yOffset + floor->unk8 + col.unk18 - FIX(1);
                    return;
                }
                slopeDirection = i == 2 ? 0 : EFFECT_UNK_4000;
                if ((effects & EFFECT_UNK_4000) == slopeDirection) {
                    floor->effects = effects;
                    floor->unk10 = floor->unk8;
                }
            }
        }
        if (surface == (EFFECT_UNK_8000 | EFFECT_SOLID) && i < 2) {
            g_Player.vram_flag |= floor->effects & 0xF001;
            PLAYER.posY.val += yOffset + floor->unk18;
            return;
        }
    }

    effects = g_Player.colFloor[1].effects;
    if (effects & EFFECT_SINK) {
        g_Player.vram_flag |= TOUCHING_GROUND | VRAM_FLAG_UNK10;
        if (!(g_Timer & 3)) {
            PLAYER.posY.val += FIX(1);
        }
        return;
    }
    if (effects & EFFECT_WATER) {
        g_Player.vram_flag |= VRAM_FLAG_UNK80;
    }
    if (PLAYER.velocityY < 0) {
        return;
    }

    x = PLAYER.posX.val + g_RicSensorsFloor[0].x;
    y = PLAYER.posY.val + g_RicSensorsFloor[0].y + FIX(10);
    CheckCollision(x, y, &col, 0);
    if (col.effects & (EFFECT_UNK_8000 | EFFECT_SOLID)) {
        return;
    }
    if (g_Player.colFloor[2].effects & g_Player.colFloor[3].effects &
        EFFECT_UNK_8000) {
        return;
    }

    for (i = 2; i < NUM_HORIZONTAL_SENSORS; i++) {
        Collider* floor = &g_Player.colFloor[i];
        effects = floor->effects;
        if (!(effects & EFFECT_UNK_8000)) {
            continue;
        }
        flags = (effects & 0x7000) | TOUCHING_ANY_SLOPE | TOUCHING_GROUND;
        if (i == 2) {
            slopeDirection = EFFECT_UNK_4000;
            xOffset = floor->unk4;
            xMax = FIX(10) + xOffset;
        } else {
            slopeDirection = 0;
            xOffset = floor->unkC;
            xMax = FIX(10) - xOffset;
        }
        x = PLAYER.posX.val + g_RicSensorsFloor[i].x + xOffset;
        y = PLAYER.posY.val + g_RicSensorsFloor[i].y;
        if ((effects & EFFECT_UNK_4000) == slopeDirection) {
            CheckCollision(x, y, &col, 0);
            if (col.effects & EFFECT_SOLID) {
                PLAYER.posY.val += (col.unk18 + FIX(0.5)) & ~0xFFFF;
                g_Player.vram_flag |= flags;
                return;
            }
        } else if (xMax > 0 && (effects & EFFECT_SOLID)) {
            CheckCollision(x, y + floor->unk10, &col, 0);
            if (col.effects & EFFECT_SOLID) {
                PLAYER.posY.val += col.unk18 + floor->unk10;
                g_Player.vram_flag |= flags;
                return;
            }
        }
    }
}
// Resolve overhead contact while preserving a preceding floor correction.
void func_060AB6C4(void) {
    Collider col;
    s32 i;
    s32 x, y, xOffset, xMax, yOffset;
    u32 effects, surface, slopeDirection, flags;

    if (g_unkGraphicsStruct.unk20) {
        return;
    }

    for (i = 1; i < NUM_HORIZONTAL_SENSORS; i++) {
        Collider* ceiling = &g_Player.colCeiling[i];
        if (ceiling->effects & EFFECT_SOLID_FROM_ABOVE) {
            continue;
        }
        surface = ceiling->effects &
                  (EFFECT_UNK_8000 | EFFECT_UNK_0800 | EFFECT_SOLID);
        if (surface == EFFECT_SOLID || (surface & EFFECT_UNK_8000)) {
            if ((PLAYER.step == MARIA_PL_S_SLIDE_KICK ||
                 PLAYER.step == MARIA_PL_S_SLIDE) &&
                !(ceiling->effects & EFFECT_SOLID)) {
                continue;
            }

            x = PLAYER.posX.val + g_RicSensorsCeiling[i].x;
            y = PLAYER.posY.val + g_RicSensorsCeiling[i].y;
            CheckCollision(x, y + ceiling->unk10 + FIX(1), &col, 0);
            effects = col.effects;
            if (!(effects & EFFECT_SOLID)) {
                if (ceiling->effects == EFFECT_SOLID && PLAYER.velocityY > 0) {
                    continue;
                }
                g_Player.vram_flag |= TOUCHING_CEILING;
                if (!(g_Player.vram_flag & TOUCHING_GROUND) &&
                    (g_Player.unk04 & (EFFECT_SOLID_FROM_ABOVE | EFFECT_SOLID)) !=
                        (EFFECT_SOLID_FROM_ABOVE | EFFECT_SOLID)) {
                    PLAYER.posY.val += (ceiling->effects & EFFECT_UNK_8000)
                                           ? ceiling->unk10
                                           : ceiling->unk20;
                }
                return;
            }

            if ((effects & (EFFECT_UNK_0800 | EFFECT_BLOCK)) ==
                    (EFFECT_UNK_0800 | EFFECT_SOLID) &&
                i >= 2) {
                slopeDirection = i == 2 ? 0 : EFFECT_UNK_4000;
                if ((effects & EFFECT_UNK_4000) == slopeDirection) {
                    g_Player.colFloor[i].effects = effects;
                    g_Player.colFloor[i].unk8 = g_Player.colFloor[i].unk10;
                }
            }
            if (effects == EFFECT_BLOCK) {
                continue;
            }
            if (!(effects & EFFECT_UNK_0800) ||
                (i < 2 && (effects & EFFECT_BLOCK) == EFFECT_SOLID)) {
                g_Player.vram_flag |= TOUCHING_CEILING | TOUCHING_CEILING_SLOPE |
                                      ((effects >> 4) & 0x700);
                if (!(g_Player.vram_flag & TOUCHING_GROUND)) {
                    PLAYER.posY.val += FIX(1) + ceiling->unk10 + col.unk20;
                }
                return;
            }
        }
        if (surface == (EFFECT_UNK_0800 | EFFECT_SOLID) && i < 2) {
            g_Player.vram_flag |= TOUCHING_CEILING | TOUCHING_CEILING_SLOPE |
                                  ((ceiling->effects >> 4) & 0x700);
            if (!(g_Player.vram_flag & TOUCHING_GROUND)) {
                PLAYER.posY.val += ceiling->unk20;
            }
            return;
        }
    }

    if (PLAYER.velocityY > 0) {
        return;
    }
    x = PLAYER.posX.val + g_RicSensorsCeiling[0].x;
    y = PLAYER.posY.val + g_RicSensorsCeiling[0].y - FIX(10);
    CheckCollision(x, y, &col, 0);
    if (col.effects & EFFECT_SOLID) {
        return;
    }
    if (g_Player.colCeiling[2].effects & g_Player.colCeiling[3].effects &
        EFFECT_UNK_0800) {
        return;
    }

    for (i = 2; i < NUM_HORIZONTAL_SENSORS; i++) {
        Collider* ceiling = &g_Player.colCeiling[i];
        effects = ceiling->effects;
        if (!(effects & EFFECT_UNK_0800)) {
            continue;
        }
        flags = TOUCHING_CEILING | TOUCHING_CEILING_SLOPE |
                ((effects >> 4) & 0x700);
        if (i == 2) {
            slopeDirection = EFFECT_UNK_4000;
            xOffset = ceiling->unk4;
            xMax = FIX(10) + xOffset;
        } else {
            slopeDirection = 0;
            xOffset = ceiling->unkC;
            xMax = FIX(10) - xOffset;
        }
        x = PLAYER.posX.val + g_RicSensorsCeiling[i].x + xOffset;
        y = PLAYER.posY.val + g_RicSensorsCeiling[i].y;
        if ((effects & EFFECT_UNK_4000) != slopeDirection) {
            if (xMax <= 0 || !(effects & EFFECT_SOLID)) {
                continue;
            }
            y += ceiling->unk8;
            yOffset = ceiling->unk8;
        } else {
            yOffset = 0;
        }
        CheckCollision(x, y, &col, 0);
        if (col.effects & EFFECT_SOLID) {
            if (!(g_Player.vram_flag & TOUCHING_GROUND)) {
                PLAYER.posY.val += col.unk20 + yOffset;
            }
            g_Player.vram_flag |= flags;
            return;
        }
    }
}
// Resolve right-wall contact from the right-facing sensor bank.
void func_060ABAA4(void) {
    Collider probe;
    s32 i, x, y;
    u32 effects, top, bottom;
    const u32 slopeMask = EFFECT_UNK_8000 | EFFECT_UNK_4000 | EFFECT_UNK_0800;
    const u32 edgeMask = EFFECT_UNK_8000 | EFFECT_UNK_0800 | EFFECT_SIDE;

    if (g_unkGraphicsStruct.unk20) {
        return;
    }

    effects = g_Player.unk04 & (slopeMask | EFFECT_UNK_0400 | EFFECT_BLOCK);
    if (effects == (EFFECT_UNK_8000 | EFFECT_BLOCK) ||
        effects == (EFFECT_UNK_0800 | EFFECT_BLOCK) ||
        effects == (EFFECT_UNK_8000 | EFFECT_UNK_0800 | EFFECT_BLOCK)) {
        g_Player.vram_flag |= TOUCHING_R_WALL;
        return;
    }

    for (i = 0; i < NUM_VERTICAL_SENSORS; i++) {
        Collider* wall = &g_Player.colWall[i];
        effects = wall->effects & (slopeMask | EFFECT_BLOCK);
        switch (effects) {
        case EFFECT_UNK_8000 | EFFECT_UNK_4000 | EFFECT_SOLID:
        case EFFECT_UNK_8000 | EFFECT_UNK_4000 | EFFECT_BLOCK:
        case EFFECT_UNK_4000 | EFFECT_UNK_0800 | EFFECT_SOLID:
        case EFFECT_UNK_4000 | EFFECT_UNK_0800 | EFFECT_BLOCK:
        case EFFECT_UNK_8000 | EFFECT_BLOCK:
        case EFFECT_UNK_0800 | EFFECT_BLOCK:
        case EFFECT_BLOCK:
            x = PLAYER.posX.val + g_RicSensorsWall[i].x + wall->unk4 - FIX(1);
            y = PLAYER.posY.val + g_RicSensorsWall[i].y;
            CheckCollision(x, y, &probe, 0);
            if (!(probe.effects & EFFECT_SOLID)) {
                g_Player.vram_flag |= TOUCHING_R_WALL;
                PLAYER.posX.val += wall->unk4;
                return;
            }
            break;
        }

        if (g_Player.vram_flag & TOUCHING_GROUND) {
            continue;
        }
        effects &= slopeMask;
        top = g_Player.colWall[0].effects;
        bottom = g_Player.colWall[NUM_VERTICAL_SENSORS - 1].effects;
        if ((effects == EFFECT_UNK_8000 && i != 0 &&
             ((top & EFFECT_UNK_0800) || !(top & edgeMask))) ||
            (effects == EFFECT_UNK_0800 && i != NUM_VERTICAL_SENSORS - 1 &&
             ((bottom & EFFECT_UNK_8000) || !(bottom & edgeMask)))) {
            g_Player.vram_flag |= TOUCHING_R_WALL;
            PLAYER.posX.val += wall->unk4;
            return;
        }
    }
}
// Resolve left-wall contact from the left-facing sensor bank.
void func_060ABC54(void) {
    Collider probe;
    s32 i, x, y;
    u32 effects, top, bottom;
    const u32 slopeMask = EFFECT_UNK_8000 | EFFECT_UNK_4000 | EFFECT_UNK_0800;
    const u32 edgeMask = EFFECT_UNK_8000 | EFFECT_UNK_0800 | EFFECT_SIDE;

    if (g_unkGraphicsStruct.unk20) {
        return;
    }

    effects = g_Player.unk04 & (slopeMask | EFFECT_UNK_0400 | EFFECT_BLOCK);
    if (effects == (EFFECT_UNK_8000 | EFFECT_UNK_4000 | EFFECT_BLOCK) ||
        effects == (EFFECT_UNK_0800 | EFFECT_UNK_0400 | EFFECT_BLOCK) ||
        effects == (slopeMask | EFFECT_UNK_0400 | EFFECT_BLOCK)) {
        g_Player.vram_flag |= TOUCHING_L_WALL;
        return;
    }

    for (i = NUM_VERTICAL_SENSORS; i < NUM_VERTICAL_SENSORS * 2; i++) {
        Collider* wall = &g_Player.colWall[i];
        effects = wall->effects & (slopeMask | EFFECT_BLOCK);
        switch (effects) {
        case EFFECT_UNK_8000 | EFFECT_SOLID:
        case EFFECT_UNK_8000 | EFFECT_BLOCK:
        case EFFECT_UNK_0800 | EFFECT_SOLID:
        case EFFECT_UNK_0800 | EFFECT_BLOCK:
        case EFFECT_UNK_8000 | EFFECT_UNK_4000 | EFFECT_BLOCK:
        case EFFECT_UNK_4000 | EFFECT_UNK_0800 | EFFECT_BLOCK:
        case EFFECT_BLOCK:
            x = PLAYER.posX.val + g_RicSensorsWall[i].x + wall->unkC + FIX(1);
            y = PLAYER.posY.val + g_RicSensorsWall[i].y;
            CheckCollision(x, y, &probe, 0);
            if (!(probe.effects & EFFECT_SOLID)) {
                g_Player.vram_flag |= TOUCHING_L_WALL;
                PLAYER.posX.val += wall->unkC;
                return;
            }
            break;
        }

        if (g_Player.vram_flag & TOUCHING_GROUND) {
            continue;
        }
        effects &= slopeMask;
        top = g_Player.colWall[NUM_VERTICAL_SENSORS].effects;
        bottom = g_Player.colWall[NUM_VERTICAL_SENSORS * 2 - 1].effects;
        if ((effects == (EFFECT_UNK_8000 | EFFECT_UNK_4000) &&
             i != NUM_VERTICAL_SENSORS &&
             ((top & EFFECT_UNK_0800) || !(top & edgeMask))) ||
            (effects == (EFFECT_UNK_4000 | EFFECT_UNK_0800) &&
             i != NUM_VERTICAL_SENSORS * 2 - 1 &&
             ((bottom & EFFECT_UNK_8000) || !(bottom & edgeMask)))) {
            g_Player.vram_flag |= TOUCHING_L_WALL;
            PLAYER.posX.val += wall->unkC;
            return;
        }
    }
}

#define E_NONE 0
// func_060AB980
Entity* RicGetFreeEntity(s16 start, s16 end) {
    Entity* entity = &g_Entities[start];
    s16 i;

    for (i = start; i < end; i++, entity++) {
        if (entity->entityId == E_NONE) {
            return entity;
        }
    }
    return NULL;
}

// func_060AB9C0
Entity* RicGetFreeEntityReverse(s16 start, s16 end) {
    Entity* entity = &g_Entities[end - 1];
    s16 i;
    for (i = end - 1; i >= start; i--, entity--) {
        if (entity->entityId == E_NONE) {
            return entity;
        }
    }
    return NULL;
}

#define LEN(x) ((s32)(sizeof(x) / sizeof(*(x))))
s32 D_80174F80[11];
// func_060ABA08
// extra loop vs. ric version
void func_8015F9F0(Entity* entity) {
    s32 i;
    s32 enemyId;
    if (entity < &g_Entities[32]) {
        for (i = 0;; i++) {
            for (enemyId = 3; enemyId < LEN(D_80174F80) - 4; enemyId++) {
                if (D_80174F80[enemyId] == i) {
                    D_80174F80[enemyId] = i + 1;
                    entity->enemyId = enemyId;
                    return;
                }
            }
        }
    } else {
        for (i = 0;; i++) {
            for (enemyId = 7; enemyId < LEN(D_80174F80); enemyId++) {
                if (D_80174F80[enemyId] == i) {
                    D_80174F80[enemyId] = i + 1;
                    entity->enemyId = enemyId;
                    return;
                }
            }
        }
    }
}

// func_060ABEF8
void func_8015FA5C(s32 arg0) {
    g_MariaEmptyAnimMarker = g_MariaBlueprintColors[arg0][0];
    D_80174FB0 = g_MariaBlueprintColors[arg0][1];
    D_80174FB4 = g_MariaBlueprintColors[arg0][2];
    D_80174FB8 = g_MariaBlueprintColors[arg0][3];
}

#ifdef USE_SATURN_MARIA_PC
/* The PC g_MariaSubweaponDefs is a zero placeholder. Read the 16 big-endian
 * records of MARIA.PRG 0x060C1B02 (0x14 bytes each). Id 0 costs 30000
 * hearts, so an unknown id is never usable. */
static SubweaponDef SatMariaSubweaponDef(u32 id) {
    const u8* r = (const u8*)SAT_MARIA_ADDR(0x060C1B02) + (id < 16 ? id : 0) * 20;
    SubweaponDef d;

    d.attack = SaturnMariaReadS16(r);
    d.heartCost = SaturnMariaReadS16(r + 2);
    d.attackElement = SaturnMariaReadU16(r + 4);
    d.chainLimit = r[6];
    d.nFramesInvincibility = r[7];
    d.stunFrames = SaturnMariaReadU16(r + 8);
    d.anim = r[10];
    d.blueprintNum = r[11];
    d.hitboxState = SaturnMariaReadU16(r + 12);
    d.hitEffect = SaturnMariaReadU16(r + 14);
    d.crashId = r[16];
    d.unk11 = r[17];
    d.entityRoomIndex = SaturnMariaReadU16(r + 18);
    return d;
}
#define SAT_MARIA_SUBWPN(id) SatMariaSubweaponDef(id)
#else
#define SAT_MARIA_SUBWPN(id) g_MariaSubweaponDefs[id]
#endif

void MariaSetSubweaponParams(Entity* self) {
    SubweaponDef def = SAT_MARIA_SUBWPN(self->ext.subweapon.subweaponId);
    SubweaponDef* subweaponDef = &def;

    if (s_SatMariaTimers[13] != 0) {
        self->attack = subweaponDef->attack * 2;
    } else {
        self->attack = subweaponDef->attack;
    }
    self->attackElement = subweaponDef->attackElement;
    self->hitboxState = subweaponDef->hitboxState;
    self->nFramesInvincibility = subweaponDef->nFramesInvincibility;
    self->stunFrames = subweaponDef->stunFrames;
    self->hitEffect = subweaponDef->hitEffect;
    self->entityRoomIndex = subweaponDef->entityRoomIndex;
    self->attack = func_800FD664(self->attack);
    func_060ABE94(self);
}

void func_060ABFF0(Entity* entity, MariaAttackDef* def) {
    entity->attack = def->attack;
    entity->hitboxWidth = def->hitboxWidth;
    entity->hitboxHeight = def->hitboxHeight;
    entity->hitboxOffX = def->hitboxOffX;
    entity->hitboxOffY = def->hitboxOffY;
    entity->attackElement = def->attackElement;
    entity->hitboxState = def->hitboxState;
    entity->nFramesInvincibility = def->nFramesInvincibility;
    entity->stunFrames = def->stunFrames;
    entity->hitEffect = def->hitEffect;
    entity->entityRoomIndex = def->entityRoomIndex;
    entity->attack = func_800FD664(entity->attack);
    func_060ABE94(entity);
}
s32 func_060AC09C(
    SubweaponDef* actualSubweapon, s32 isItemCrash, s32 useHearts) {
    SubweaponDef subweapon;

    if (isItemCrash == 0) {
        *actualSubweapon = SAT_MARIA_SUBWPN(g_Status.subWeapon);
        if (g_Status.hearts >= actualSubweapon->heartCost) {
            if (useHearts != 0) {
                g_Status.hearts -= actualSubweapon->heartCost;
            }
            return g_Status.subWeapon;
        }
    } else {
        subweapon = SAT_MARIA_SUBWPN(g_Status.subWeapon);
        *actualSubweapon = SAT_MARIA_SUBWPN(subweapon.crashId);
        if (g_Status.hearts >= actualSubweapon->heartCost) {
            if (useHearts != 0) {
                g_Status.hearts -= actualSubweapon->heartCost;
            }
            return g_Status.subWeapon;
        }
    }
    return -1;
}
s32 func_060AC148(Primitive* prim, s16 posX, s16 posY) {
    s16 offset;
    s16 xOffset;
    u16* texture;
    u16* frameWord = (u16*)&prim->x1;
    u8 frame = ((u8*)frameWord)[1];

    if (frame >= 3) {
        offset = 4;
    } else {
        offset = 6;
    }

    if (frame == 6) {
        return -1;
    }

    xOffset = offset | 1;
    prim->x0 = posX - xOffset;
    prim->y0 = posY - offset;
    prim->x2 = posX + xOffset;
    prim->y2 = posY + offset;

    texture = DAT_0605AEC0[g_MariaSpriteResources[1].allocationIndex +
                           g_MariaPrimitiveSizeIndices[frame]];
    prim->unk8 = texture[0];
    prim->unkA = texture[1];

    prim->y1++;
    if (!(prim->y1 & 1)) {
        (*frameWord)++;
    }
    return 0;
}

const u16 pad_060AC1F8[] = {0xAAAA, 0xAAAB};
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AC1FC, func_060AC1FC);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AC458, func_060AC458);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AC604, func_060AC604);
void func_060AC850(void) {
    Entity* entity;
    s32 i;

    if (PLAYER.unk0 != NULL) {
        g_CurrentEntity = entity = &g_Entities[UNK_ENTITY_4];
        i = UNK_ENTITY_4;
        do {
            if (!(entity->flags & FLAG_UNK_20000)) {
                DestroyEntity(entity);
            }
            if ((entity->flags & FLAG_UNK_02000000) && (entity->step != 0)) {
                entity->flags |= FLAG_UNK_00200000;
                entity->pfnUpdate(entity);
                entity->flags &= ~FLAG_UNK_00200000;
            }
            i++;
            g_CurrentEntity++;
            entity++;
        } while (i <= 0x3F);
        ((s32(*)(s32, s32))func_060AA8AC)(1, 3);
    }
}
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AC90C, RicCreateEntFactoryFromEntity);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AC9E0, func_060AC9E0);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60ACD98, func_060ACD98);
void func_060ACE84(Entity* entity) {
    extern void MariaSetSubweaponParams(Entity*);

    if (g_Entities[PLAYER_CHARACTER].step != 26) {
        DestroyEntity(entity);
        return;
    }
    entity->posX.i.hi = g_Entities[PLAYER_CHARACTER].posX.i.hi;
    entity->posY.i.hi = g_Entities[PLAYER_CHARACTER].posY.i.hi;
    entity->facingLeft = g_Entities[PLAYER_CHARACTER].facingLeft;
    if (entity->step == 0) {
        entity->flags = (FLAG_UNK_20000 | FLAG_POS_PLAYER_LOCKED) |
                        FLAG_KEEP_ALIVE_OFFCAMERA;
        entity->hitboxOffX = 25;
        entity->hitboxWidth = 11;
        entity->hitboxHeight = 9;
        entity->ext.subweapon.subweaponId = 23;
        ((void (*)())MariaSetSubweaponParams)(entity);
        entity->step++;
    }
    if (g_Entities[PLAYER_CHARACTER].animCurFrame == 140) {
        entity->hitboxOffY = 0;
    }
    if (g_Entities[PLAYER_CHARACTER].animCurFrame == 141) {
        entity->hitboxOffY = 12;
    }
    if (entity->hitFlags) {
        g_Player.unk44 |= 0x80;
    } else {
        g_Player.unk44 &= ~0x80;
    }
    entity->hitFlags = 0;
}
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60ACF8C, func_060ACF8C);
void func_060AD048(Entity* arg0) {
    extern void MariaSetSubweaponParams(Entity*);

    if (PLAYER.step != 8) {
        DestroyEntity(arg0);
        return;
    }

    arg0->posX.i.hi = PLAYER.posX.i.hi;
    arg0->posY.i.hi = PLAYER.posY.i.hi;
    arg0->facingLeft = PLAYER.facingLeft;

    if (arg0->step == 0) {
        arg0->flags = 0x04060000;
        arg0->hitboxOffX = 7;
        arg0->hitboxOffY = -0x1A;
        arg0->hitboxWidth = 0xA;
        arg0->hitboxHeight = 0xC;
        arg0->ext.subweapon.subweaponId = 0x16;
        ((void (*)())MariaSetSubweaponParams)(arg0);
        arg0->step++;
    }
}
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AD0E8, func_060AD0E8);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AD248, func_060AD248);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AD3A8, func_060AD3A8);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AD7D8, func_060AD7D8);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AE014, func_060AE014);
void func_060AE2C8(Entity* self) {
    switch (self->step) {
    case 0:
        self->unk0 = CreateSpriteObject(
            g_SaturnSharedSpriteBank1Resource.allocationIndex,
            g_SaturnSharedSpriteBank1Resource.flags,
            g_SaturnSharedSpriteBank1Resource.images, 5);
        if (self->unk0 != NULL) {
            self->ext.spriteEntity.frames = g_SaturnSharedSpriteBank1Frames;
            self->unk0->zPriority = g_Entities->zPriority + 4;
            self->animSet = 2;
            self->anim = g_MariaAnimRisingEmber;
            self->flags = 0x00170000;
            self->velocityY = (MTH_GetRand() & 0x3FFF) - FIX(1);
            self->step++;
        } else {
            DestroyEntity(self);
        }
        break;

    case 1:
        if (self->pose == 6) {
            if (self->poseTimer == 1 && (MTH_GetRand() & 1)) {
                RicCreateEntFactoryFromEntity(self, 4, 0);
            }
        }
        self->posY.val += self->velocityY;
        if (self->poseTimer < 0) {
            DestroyEntity(self);
        }
        break;
    }
}
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AE3C0, func_060AE3C0);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AE730, func_060AE730);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AE8D8, func_060AE8D8);

void func_060AEAB8() {}

#define E_WEAPON 0x10
#define STAGE_ENTITY_START 64

// func_060AEAC4
bool func_80162E9C(Entity* entity) {
    Entity* e;
    s32 i;
    s16 objId;
    s16 params;

    objId = entity->entityId;
    params = entity->params;
    for (e = &g_Entities[E_WEAPON], i = E_WEAPON; i < STAGE_ENTITY_START; e++,
        i++) {
        if (objId == e->entityId && params == e->params && e != entity) {
            return true;
        }
    }
    return false;
}

INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AEB18, func_060AEB18);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AEFB4, func_060AEFB4);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AF17C, func_060AF17C);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AF444, func_060AF444);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AFAB4, func_060AFAB4);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60AFBA4, func_060AFBA4);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B0220, func_060B0220);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B0474, func_060B0474);

void func_060B099C(Entity* self) { DestroyEntity(self); }

void func_060B09B4() {}

const u16 pad_60B09BC = 0;

s32 func_060B09C0() { return 0; }

const u16 pad_60B09C8 = 0;

INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B09CC, func_060B09CC);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B1474, func_060B1474);
void func_060B18C8(Entity* entity) {
    SpriteObject* sprite;

    if (entity->step == 0) {
        sprite = CreateSpriteObject(
            g_SaturnSharedSpriteBank9Resource.allocationIndex,
            (u16)(g_SaturnSharedSpriteBank7Resource.flags + 0x1C),
            g_SaturnSharedSpriteBank9Resource.images, 1);
        entity->unk0 = sprite;
        if (sprite != NULL) {
            entity->ext.spriteEntity.frames = g_SaturnSharedOpaquePuffFrames1;
            entity->unk0->zPriority = PLAYER.zPriority + 2;
            entity->anim = &g_MariaEntity87Anim0;
            entity->flags = 0x08100000;
            entity->posY.i.hi -= 6;
            entity->velocityY = FIX(-0.5);
            ((s32(*)(Entity*, MariaAttackDef*))func_060ABFF0)(
                entity, &g_MariaEntity87CombatConfig);
            PlaySfx(0x65C);
            entity->step++;
        } else {
            DestroyEntity(entity);
            return;
        }
    } else {
        if (entity->poseTimer < 0) {
            DestroyEntity(entity);
            return;
        }
        entity->posY.val += entity->velocityY;
    }
}
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B199C, func_060B199C);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B1A58, func_060B1A58);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B1E78, func_060B1E78);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B2474, func_060B2474);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B2604, func_060B2604);

// func_060B295C
void MariaEntityCrashReboundStoneParticles(Entity* entity) {
    switch (entity->step) {
    case 0:
        entity->flags = FLAG_KEEP_ALIVE_OFFCAMERA;
        entity->ext.subweapon.subweaponId = PL_W_CRASH_REBOUND_STONE;
        ((s32(*)())MariaSetSubweaponParams)(entity);
        entity->hitboxWidth = 5;
        entity->hitboxHeight = 4;
        entity->step++;
        break;
    case 1:
        entity->ext.subweapon.timer++;
        if (entity->ext.subweapon.timer > 3) {
            DestroyEntity(entity);
        }
        break;
    }
}

INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B29D4, func_060B29D4);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B2E7C, func_060B2E7C);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B2FC8, func_060B2FC8);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B30BC, func_060B30BC);

void func_060B3678() {}

INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B3684, func_060B3684);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B382C, func_060B382C);

// func_060B4470
void MariaEntityStopwatchCrashLightning(Entity* entity) {
    switch (entity->step) {
    case 0:
        entity->flags = FLAG_KEEP_ALIVE_OFFCAMERA;
        entity->ext.subweapon.subweaponId = PL_W_30;
        ((s32(*)())MariaSetSubweaponParams)(entity);
        entity->hitboxWidth = 10;
        entity->hitboxHeight = 8;
        entity->step++;
        break;
    case 1:
        entity->ext.subweapon.timer++;
        if (entity->ext.subweapon.timer > 4) {
            DestroyEntity(entity);
        }
        break;
    }
}

INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B44E8, func_060B44E8);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B4598, func_060B4598);

void func_060B46A0(Entity* self) { DestroyEntity(self); }

// should be able to remove when next function is decompiled
const u16 pad_060B46B8 = 0xAAAA;
const u16 pad_060B46BA = 0xAAAB;

INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B46BC, func_060B46BC);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B4B80, func_060B4B80);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B4CF4, func_060B4CF4);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B5C3C, func_060B5C3C);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B5E28, func_060B5E28);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B626C, func_060B626C);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B668C, func_060B668C);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B6C94, func_060B6C94);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B72B4, func_060B72B4);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B776C, func_060B776C);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B7A48, func_060B7A48);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B7E08, func_060B7E08);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B7F50, func_060B7F50);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B805C, func_060B805C);

void func_060B82AC() {}

INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B82B8, func_060B82B8);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B85C8, func_060B85C8);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B868C, func_060B868C);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B89F0, func_060B89F0);

// func_060B8AC4
s32 func_8016840C(s32 y, s32 x) {
    Collider collider;
    s32 xShift;
    if (g_CurrentEntity->velocityX == 0) {
        return 0;
    }
    CheckCollision(g_CurrentEntity->posX.val + x, g_CurrentEntity->posY.val + y,
                   &collider, 0);
    if (g_CurrentEntity->velocityX > 0) {
        xShift = collider.unk14;
    } else {
        xShift = collider.unk1C;
    }
    if (collider.effects & EFFECT_SIDE) {
        g_CurrentEntity->posX.val += xShift;
        return 2;
    }
    return 0;
}

INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B8B24, func_060B8B24);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B9048, func_060B9048);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B9404, func_060B9404);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B96C0, func_060B96C0);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B99A8, func_060B99A8);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B9B88, func_060B9B88);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B9D88, func_060B9D88);
#if defined(NON_MATCHING) || defined(USE_SATURN_MARIA_PC)
/* The spell commands, MARIA.PRG 0x060B9FE0-0x060BAC74. Each parser n has a
 * {state, timer} pair at 0x060D2CA0 + n * 4 (MARIA_CLEAR_B, cleared at init)
 * and a facing latch at 0x060D2A80 + n * 2, set while in state 0. A state
 * reads the held d-pad (padPressed & 0xF000): "==" is the PRG exact test,
 * "has" its masked test. A missed state counts its 20-frame timer down and
 * goes back to state 0. The last state wants attack (square or C) newly
 * pressed while Maria stands, walks or crouches, and the spell's MP
 * (0x060C7B30[spell], big-endian). On a cast the state is not reset. */
#ifdef USE_SATURN_MARIA_PC
#define MARIA_CMD_FACING ((s16*)SAT_MARIA_ADDR(0x060D2A80))
s32 SatMariaSpellCost(s32 spell) {
    return SaturnMariaReadS16((u8*)SAT_MARIA_ADDR(0x060C7B30) + spell * 2);
}
#define MARIA_SPELL_COST(i) SatMariaSpellCost(i)
s32 SatMariaOwlCount(void); // pl_maria_saturn.c: the PC attack slots
#else
#define MARIA_CMD_FACING ((s16*)0x060D2A80)
#define MARIA_SPELL_COST(i) (((s16*)0x060C7B30)[i])
static s32 SatMariaOwlCount(void) {
    Entity* e;
    s32 n = 0;
    for (e = &g_Entities[16]; e < &g_Entities[31]; e++) {
        n += e->entityId == 77;
    }
    return n;
}
#endif

static s32 SatMariaCmdNext(s16* c) {
    c[1] = 20;
    c[0]++;
    return 0;
}

static s32 SatMariaCmdMiss(s16* c) {
    if (--c[1] <= 0) {
        c[0] = 0;
    }
    return 0;
}

/* The last state. Step 25 counts only for Dragon and Invincibility. */
static s32 SatMariaCmdReady(s16* c, s32 slideOk, s32 sceneCheck) {
    u16 step = PLAYER.step;

    if (--c[1] <= 0) {
        c[0] = 0;
        return 0;
    }
    if (step > 2 && !(slideOk && step == 25)) {
        return 0;
    }
    if (g_Player.unk72) {
        c[0] = 0;
        return 0;
    }
    if (g_Player.unk46) {
        return 0;
    }
    if (sceneCheck && s_SatMariaTimers[MARIA_PL_T_INVINCIBLE_SCENE]) {
        return 0; // g_Player +0x3E2
    }
    return (s_SatMariaPadTapped & (PAD_SQUARE | 0x200)) != 0;
}

static s32 SatMariaCmdPay(s32 spell) {
    s32 cost = MARIA_SPELL_COST(spell);

    if (cost > g_Status.mp) {
        return 0;
    }
    g_Status.mp -= cost;
    return cost != 0;
}

#define CMD_DIR (s_SatMariaPadPressed & 0xF000)
#define CMD_HAS(m) ((CMD_DIR & (m)) == (m))
#define CMD_STEP(cond) ((cond) ? SatMariaCmdNext(c) : SatMariaCmdMiss(c))

/* 0x060B9FE0, spell 0 Guardian Knuckle: Down (new), Down+Fwd, Fwd. */
s32 func_060B9FE0(void) {
    s16* c = (s16*)MARIA_CLEAR_B + 0;
    s32 fwd = MARIA_CMD_FACING[0] ? PAD_LEFT : PAD_RIGHT;

    switch (c[0]) {
    case 0:
        MARIA_CMD_FACING[0] = PLAYER.facingLeft;
        return (s_SatMariaPadTapped & PAD_DOWN) ? SatMariaCmdNext(c) : 0;
    case 1:
        return CMD_STEP(CMD_DIR == (PAD_DOWN | fwd));
    case 2:
        return CMD_STEP(CMD_DIR == fwd);
    default:
        if (!SatMariaCmdReady(c, 0, 0) || !SatMariaCmdPay(0)) {
            return 0;
        }
        func_060A9F84(0);
        return 1;
    }
}

/* 0x060BA148, spell 1 Turtle Healing: Back (new), has Up+Back, has Up,
 * has Up+Fwd, Fwd. */
s32 func_060BA148(void) {
    s16* c = (s16*)MARIA_CLEAR_B + 2;
    s32 fwd = MARIA_CMD_FACING[1] ? PAD_LEFT : PAD_RIGHT;
    s32 back = MARIA_CMD_FACING[1] ? PAD_RIGHT : PAD_LEFT;

    switch (c[0]) {
    case 0:
        MARIA_CMD_FACING[1] = PLAYER.facingLeft;
        back = PLAYER.facingLeft ? PAD_RIGHT : PAD_LEFT;
        return (s_SatMariaPadTapped & back) ? SatMariaCmdNext(c) : 0;
    case 1:
        return CMD_STEP(CMD_HAS(PAD_UP | back));
    case 2:
        return CMD_STEP(CMD_HAS(PAD_UP));
    case 3:
        return CMD_STEP(CMD_HAS(PAD_UP | fwd));
    case 4:
        return CMD_STEP(CMD_DIR == fwd);
    default:
        if (!SatMariaCmdReady(c, 0, 0) || !SatMariaCmdPay(1)) {
            return 0;
        }
        func_060A9F84(1);
        return 1;
    }
}

/* 0x060BA32C, spell 2 Flameburst: Up (new), has Down, has Down+Fwd, Fwd. */
s32 func_060BA32C(void) {
    s16* c = (s16*)MARIA_CLEAR_B + 4;
    s32 fwd = MARIA_CMD_FACING[2] ? PAD_LEFT : PAD_RIGHT;

    switch (c[0]) {
    case 0:
        MARIA_CMD_FACING[2] = PLAYER.facingLeft;
        return (s_SatMariaPadTapped & PAD_UP) ? SatMariaCmdNext(c) : 0;
    case 1:
        return CMD_STEP(CMD_HAS(PAD_DOWN));
    case 2:
        return CMD_STEP(CMD_HAS(PAD_DOWN | fwd));
    case 3:
        return CMD_STEP(CMD_DIR == fwd);
    default:
        if (!SatMariaCmdReady(c, 0, 0) || !SatMariaCmdPay(2)) {
            return 0;
        }
        func_060A9F84(2);
        return 1;
    }
}

/* 0x060BA4BC, spell 3 Dragon Summon: Back (new), Fwd, has Down+Fwd, Down,
 * has Down+Back, Back, Fwd. */
s32 func_060BA4BC(void) {
    s16* c = (s16*)MARIA_CLEAR_B + 6;
    s32 fwd = MARIA_CMD_FACING[3] ? PAD_LEFT : PAD_RIGHT;
    s32 back = MARIA_CMD_FACING[3] ? PAD_RIGHT : PAD_LEFT;

    switch (c[0]) {
    case 0:
        MARIA_CMD_FACING[3] = PLAYER.facingLeft;
        back = PLAYER.facingLeft ? PAD_RIGHT : PAD_LEFT;
        return (s_SatMariaPadTapped & back) ? SatMariaCmdNext(c) : 0;
    case 1:
        return CMD_STEP(CMD_DIR == fwd);
    case 2:
        return CMD_STEP(CMD_HAS(PAD_DOWN | fwd));
    case 3:
        return CMD_STEP(CMD_DIR == PAD_DOWN);
    case 4:
        return CMD_STEP(CMD_HAS(PAD_DOWN | back));
    case 5:
        return CMD_STEP(CMD_DIR == back);
    case 6:
        return CMD_STEP(CMD_DIR == fwd);
    default:
        if (!SatMariaCmdReady(c, 1, 0) || !SatMariaCmdPay(3)) {
            return 0;
        }
        func_060A9F84(3);
        return 1;
    }
}

/* 0x060BA6E8, spell 4 Owl Summon: hold Up more than 60 frames, then (Up
 * still held) Up+Fwd, Fwd, Down+Fwd, Down. With 2 owls out (entity 77 in
 * slots 16-30) it takes the MP and casts nothing. */
s32 func_060BA6E8(void) {
    s16* c = (s16*)MARIA_CLEAR_B + 8;
    s32 fwd = MARIA_CMD_FACING[4] ? PAD_LEFT : PAD_RIGHT;
    s32 owls;

    switch (c[0]) {
    case 0:
        MARIA_CMD_FACING[4] = PLAYER.facingLeft;
        c[1] = (s_SatMariaPadPressed & PAD_UP) ? c[1] + 1 : 0;
        if (c[1] > 60) {
            c[0]++;
        }
        return 0;
    case 1:
        if (!(s_SatMariaPadPressed & PAD_UP)) {
            c[1] = c[0] = 0;
            return 0;
        }
        return CMD_DIR == (PAD_UP | fwd) ? SatMariaCmdNext(c) : 0;
    case 2:
        return CMD_STEP(CMD_DIR == fwd);
    case 3:
        return CMD_STEP(CMD_DIR == (PAD_DOWN | fwd));
    case 4:
        return CMD_STEP(CMD_DIR == PAD_DOWN);
    default:
        if (!SatMariaCmdReady(c, 0, 0)) {
            return 0;
        }
        owls = SatMariaOwlCount();
        if (!SatMariaCmdPay(4)) {
            return 0;
        }
        if (owls <= 1) {
            func_060A9F84(4);
        }
        return 1;
    }
}

/* 0x060BA914, spell 5 Invincibility: Up (the only new button), then a full
 * turn Up+Fwd, Fwd, Down+Fwd, Down, Down+Back, Back, Up+Back, then hold Up
 * until the timer passes 60 (41 frames), let go, Down. Not while the
 * invincibility timer (g_Player +0x3E2) runs. */
s32 func_060BA914(void) {
    s16* c = (s16*)MARIA_CLEAR_B + 10;
    s32 fwd = MARIA_CMD_FACING[5] ? PAD_LEFT : PAD_RIGHT;
    s32 back = MARIA_CMD_FACING[5] ? PAD_RIGHT : PAD_LEFT;

    switch (c[0]) {
    case 0:
        MARIA_CMD_FACING[5] = PLAYER.facingLeft;
        return s_SatMariaPadTapped == PAD_UP ? SatMariaCmdNext(c) : 0;
    case 1:
        return CMD_STEP(CMD_DIR == (PAD_UP | fwd));
    case 2:
        return CMD_STEP(CMD_DIR == fwd);
    case 3:
        return CMD_STEP(CMD_DIR == (PAD_DOWN | fwd));
    case 4:
        return CMD_STEP(CMD_DIR == PAD_DOWN);
    case 5:
        return CMD_STEP(CMD_DIR == (PAD_DOWN | back));
    case 6:
        return CMD_STEP(CMD_DIR == back);
    case 7:
        return CMD_STEP(CMD_DIR == (PAD_UP | back));
    case 8:
        if (!(s_SatMariaPadPressed & PAD_UP)) {
            c[0] = 0;
            return 0;
        }
        if (++c[1] > 60) {
            c[0]++;
            c[1] = 20;
        }
        return 0;
    case 9:
        if (!(s_SatMariaPadPressed & PAD_UP)) {
            c[0]++;
            c[1] = 20;
        }
        return 0;
    case 10:
        return CMD_STEP(CMD_DIR == PAD_DOWN);
    default:
        if (!SatMariaCmdReady(c, 1, 1) || !SatMariaCmdPay(5)) {
            return 0;
        }
        func_060A9F84(5);
        return 1;
    }
}
#undef CMD_DIR
#undef CMD_HAS
#undef CMD_STEP

/* 0x060BABE0: the parsers in this order; the first cast stops the rest. */
void func_060BABE0(void) {
    static s32 (*const parsers[])(void) = {
        func_060BA32C, func_060BA148, func_060BA4BC,
        func_060B9FE0, func_060BA6E8, func_060BA914,
    };
    s32 i;

    for (i = 0; i < 6 && !parsers[i](); i++) {
    }
}
#else
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60B9FE0, func_060B9FE0);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BA148, func_060BA148);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BA32C, func_060BA32C);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BA4BC, func_060BA4BC);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BA6E8, func_060BA6E8);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BA914, func_060BA914);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BABE0, func_060BABE0);
#endif
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BAC78, func_060BAC78);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BADA8, func_060BADA8);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BAFF0, func_060BAFF0);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BB334, func_060BB334);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BB4AC, func_060BB4AC);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BB724, func_060BB724);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BB868, func_060BB868);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BBEF8, func_060BBEF8);
Entity* func_060BC024(Entity* self) {
    Entity* entity;
    Entity* last;
    s32 direction;
    s32 count;

    last = NULL;
    direction = -1;
    if (self->facingLeft != 0) {
        direction = 1;
    }

    entity = &g_Entities[0x40];
    count = 0;
    for (; entity != &g_Entities[0xC0]; entity++) {
        if (entity->entityId == 0 || entity->hitboxState == 0) {
            continue;
        }
        if (entity->posX.i.hi < -0x10) {
            continue;
        }
        if (entity->posX.i.hi > 0x150) {
            continue;
        }
        if (entity->posY.i.hi > 0xF0) {
            continue;
        }
        if (entity->posY.i.hi < 0) {
            continue;
        }
        if (entity->hitPoints > 0x6FFF) {
            continue;
        }
        if (entity->flags & 0x80000) {
            count++;
            last = entity;
        } else if ((entity->posX.i.hi - self->posX.i.hi) * direction > 0) {
            entity->flags |= 0x80000;
            return entity;
        }
    }

    if (count != 0) {
        return last;
    }
    return NULL;
}
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BC0F4, func_060BC0F4);
u16 func_060BC23C(Entity* self) {
    if (self->step > 4) {
        if (self->velocityX != 0) {
            if (self->velocityX < 0) {
                self->facingLeft = 0;
            } else {
                self->facingLeft = 1;
            }
        }
    } else {
        self->ext.bat.batIndex++;
        if ((u16)self->ext.bat.batIndex > 50U) {
            self->ext.bat.batIndex = 0;
            if (ABS(self->ext.bat.randomMovementScaler + PLAYER.posX.i.hi -
                    self->posX.i.hi) <= 29 &&
                ABS(self->ext.bat.angleStep + PLAYER.posY.i.hi -
                    self->posY.i.hi) <= 29) {
                if (self->facingLeft == PLAYER.facingLeft) {
                    self->facingLeft = !self->facingLeft;
                    self->ext.bat.batIndex = 0;
                }
            } else if (self->velocityX != 0) {
                if (self->velocityX < 0) {
                    self->facingLeft = 0;
                } else {
                    self->facingLeft = 1;
                }
            }
        }
    }
    return self->facingLeft;
}
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BC320, func_060BC320);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BCBD8, func_060BCBD8);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BCCE8, func_060BCCE8);
void func_060BCFF4(Entity* arg0) {
    switch (arg0->step) {
    case 0:
        ((s32(*)(Entity*, MariaAttackDef*))func_060ABFF0)(
            arg0, &g_MariaEntity060BCFF4CombatConfig);
        arg0->flags = 0x04020000;
        arg0->step++;
        break;
    case 1:
        if (g_Entities->poseTimer < 0) {
            s_SatMariaTimers[0xD] = 0x7D0;
            arg0->step++;
        }
        break;
    default:
        if (s_SatMariaTimers[0xD] == 0) {
            DestroyEntity(arg0);
            return;
        }
        break;
    }

    arg0->posX.i.hi = g_Entities->posX.i.hi;
    arg0->posY.i.hi = g_Entities->posY.i.hi;
    arg0->facingLeft = g_Entities->facingLeft;
    arg0->hitboxOffX = g_Entities->hitboxOffX;
    arg0->hitboxOffY = g_Entities->hitboxOffY;
    arg0->hitboxWidth = g_Entities->hitboxWidth;
    arg0->hitboxHeight = g_Entities->hitboxHeight;
}
typedef struct {
    /* 0x00 */ AnimationFrame* anims[4];
    /* 0x10 */ u16 spriteIds[8];
} MariaEntity060BD0D0Work;

void func_060BD0D0(Entity* self) {
    volatile MariaEntity060BD0D0Work work;

    work.anims[0] = g_MariaEntity060BD0D0Anim0;
    work.anims[1] = g_MariaEntity060BD0D0Anim0;
    work.anims[2] = g_MariaEntity060BD0D0Anim1;
    work.anims[3] = g_MariaEntity060BD0D0Anim2;
    work.spriteIds[0] = 0x100;
    work.spriteIds[1] = 0x104;
    work.spriteIds[2] = 0x108;
    work.spriteIds[3] = 0x10C;
    work.spriteIds[4] = 0x110;
    work.spriteIds[5] = 0x10C;
    work.spriteIds[6] = 0x108;
    work.spriteIds[7] = 0x104;

    DestroyEntity(g_CurrentEntity);
}
void func_060BD150(Entity* self) {
    switch (self->step) {
    case 0:
        self->flags = 0x60000;
        ((s32(*)(Entity*, MariaAttackDef*))func_060ABFF0)(
            self, &g_MariaEntity060BD150CombatConfig);
        self->ext.et_060BD150.timer = 300;
        RicCreateEntFactoryFromEntity(self, 100, 0);
        self->step++;
        break;

    case 1:
        if (((s32(*)())func_060AAA2C)() != 3) {
            self->step++;
        }
        break;

    case 2:
        if (--self->ext.et_060BD150.timer < 0) {
            RicCreateEntFactoryFromEntity(self, 0x10064, 0);
            self->step++;
        }
        break;

    default:
        DestroyEntity(self);
        return;
    }

    if (self->hitFlags) {
        RicCreateEntFactoryFromEntity(self, 100, 0);
        self->hitFlags = 0;
    }

    self->posX.i.hi = g_Entities->posX.i.hi;
    self->posY.i.hi = g_Entities->posY.i.hi;
    self->facingLeft = g_Entities->facingLeft;
}
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BD244, func_060BD244);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BD474, func_060BD474);

void func_060BD5F0(void) {
    memset(&g_MariaCastleMapState, 0, 4);
#ifdef USE_SATURN_MARIA_PC
    memcpy(CASTLE_MAP_BITMAP, SAT_MARIA_ADDR(0x060C7D60),
           CASTLE_MAP_BITMAP_SIZE);
#else
    memcpy(CASTLE_MAP_BITMAP, g_MariaCastleMapBitmap, CASTLE_MAP_BITMAP_SIZE);
#endif

    func_060BDC7C();
}

void func_060BD638(u8 edges, u8* dst) {
    u8* pixel;
    s32 row;

    if (edges & 0xC0) {
        pixel = dst;
        for (row = 0; row < 5; row++) {
            if (!(*pixel & 0x70)) {
                *pixel |= 0x70;
            }
            if (!(*pixel & 0x07)) {
                *pixel |= 0x07;
            }
            pixel++;
            if (!(*pixel & 0x70)) {
                *pixel |= 0x70;
            }
            if (!(*pixel & 0x07)) {
                *pixel |= 0x07;
            }
            pixel++;
            if (!(*pixel & 0x70)) {
                *pixel |= 0x70;
            }
            if (!(*pixel & 0x07)) {
                *pixel |= 0x07;
            }
            pixel += CASTLE_MAP_BITMAP_PITCH - 2;
        }
    }
    pixel = dst + 2;
    if (edges & 0x30) {
        for (row = 0; row < 5; row++) {
            if (!(*pixel & 0x07)) {
                *pixel |= 0x07;
            }
            pixel++;
            if (!(*pixel & 0x70)) {
                *pixel |= 0x70;
            }
            if (!(*pixel & 0x07)) {
                *pixel |= 0x07;
            }
            pixel++;
            if (!(*pixel & 0x70)) {
                *pixel |= 0x70;
            }
            if (!(*pixel & 0x07)) {
                *pixel |= 0x07;
            }
            pixel++;
            if (!(*pixel & 0x70)) {
                *pixel |= 0x70;
            }
            pixel += CASTLE_MAP_BITMAP_PITCH - 3;
        }
    }
    pixel = dst + 5;
    if (edges & 0x0C) {
        for (row = 0; row < 5; row++) {
            if (!(*pixel & 0x70)) {
                *pixel |= 0x70;
            }
            if (!(*pixel & 0x07)) {
                *pixel |= 0x07;
            }
            pixel++;
            if (!(*pixel & 0x70)) {
                *pixel |= 0x70;
            }
            if (!(*pixel & 0x07)) {
                *pixel |= 0x07;
            }
            pixel++;
            if (!(*pixel & 0x70)) {
                *pixel |= 0x70;
            }
            if (!(*pixel & 0x07)) {
                *pixel |= 0x07;
            }
            pixel += CASTLE_MAP_BITMAP_PITCH - 2;
        }
    }
    pixel = dst + 7;
    if (edges & 0x03) {
        for (row = 0; row < 5; row++) {
            if (!(*pixel & 0x07)) {
                *pixel |= 0x07;
            }
            pixel++;
            if (!(*pixel & 0x70)) {
                *pixel |= 0x70;
            }
            if (!(*pixel & 0x07)) {
                *pixel |= 0x07;
            }
            pixel++;
            if (!(*pixel & 0x70)) {
                *pixel |= 0x70;
            }
            if (!(*pixel & 0x07)) {
                *pixel |= 0x07;
            }
            pixel++;
            if (!(*pixel & 0x70)) {
                *pixel |= 0x70;
            }
            pixel += CASTLE_MAP_BITMAP_PITCH - 3;
        }
    }
}
void func_060BD81C(u8 edges, u8* dst) {
    u8* pixel;
    s32 row;

    pixel = dst;
    if (!(edges & 0xC0)) {
        for (row = 0; row < 4; row++) {
            if ((*pixel & 0x70) != 0x70) {
                *pixel &= 0x0F;
            }
            if ((*pixel & 0x07) != 0x07) {
                *pixel &= 0xF0;
            }
            pixel++;
            if ((*pixel & 0x70) != 0x70) {
                *pixel &= 0x0F;
            }
            if ((*pixel & 0x07) != 0x07) {
                *pixel &= 0xF0;
            }
            pixel++;
            if ((*pixel & 0x70) != 0x70) {
                *pixel &= 0x0F;
            }
            pixel += CASTLE_MAP_BITMAP_PITCH - 2;
        }
    }
    pixel = dst + 2;
    if (!(edges & 0x30)) {
        for (row = 0; row < 4; row++) {
            if ((*pixel & 0x07) != 0x07) {
                *pixel &= 0xF0;
            }
            pixel++;
            if ((*pixel & 0x70) != 0x70) {
                *pixel &= 0x0F;
            }
            if ((*pixel & 0x07) != 0x07) {
                *pixel &= 0xF0;
            }
            pixel++;
            if ((*pixel & 0x70) != 0x70) {
                *pixel &= 0x0F;
            }
            if ((*pixel & 0x07) != 0x07) {
                *pixel &= 0xF0;
            }
            pixel += CASTLE_MAP_BITMAP_PITCH - 2;
        }
    }
    pixel = dst + 5;
    if (!(edges & 0x0C)) {
        for (row = 0; row < 4; row++) {
            if ((*pixel & 0x70) != 0x70) {
                *pixel &= 0x0F;
            }
            if ((*pixel & 0x07) != 0x07) {
                *pixel &= 0xF0;
            }
            pixel++;
            if ((*pixel & 0x70) != 0x70) {
                *pixel &= 0x0F;
            }
            if ((*pixel & 0x07) != 0x07) {
                *pixel &= 0xF0;
            }
            pixel++;
            if ((*pixel & 0x70) != 0x70) {
                *pixel &= 0x0F;
            }
            pixel += CASTLE_MAP_BITMAP_PITCH - 2;
        }
    }
    pixel = dst + 7;
    if (!(edges & 0x03)) {
        for (row = 0; row < 4; row++) {
            if ((*pixel & 0x07) != 0x07) {
                *pixel &= 0xF0;
            }
            pixel++;
            if ((*pixel & 0x70) != 0x70) {
                *pixel &= 0x0F;
            }
            if ((*pixel & 0x07) != 0x07) {
                *pixel &= 0xF0;
            }
            pixel++;
            if ((*pixel & 0x70) != 0x70) {
                *pixel &= 0x0F;
            }
            if ((*pixel & 0x07) != 0x07) {
                *pixel &= 0xF0;
            }
            pixel += CASTLE_MAP_BITMAP_PITCH - 2;
        }
    }
}
void func_060BD9E8(u8 walls, u8* dst) {
    u8* p;
    s32 i;

    if (walls & 0x40) {
        p = dst;
        for (i = 0; i < 5; i++) {
            *p++ |= 0x88;
            *p++ |= 0x88;
            *p |= 0x88;
            p += 0x9E;
        }
    }
    if (walls & 0x10) {
        p = dst + 2;
        for (i = 0; i < 5; i++) {
            *p++ |= 0x08;
            *p++ |= 0x88;
            *p++ |= 0x88;
            *p |= 0x80;
            p += 0x9D;
        }
    }
    if (walls & 4) {
        p = dst + 5;
        for (i = 0; i < 5; i++) {
            *p++ |= 0x88;
            *p++ |= 0x88;
            *p |= 0x88;
            p += 0x9E;
        }
    }
    if (walls & 1) {
        p = dst + 7;
        for (i = 0; i < 5; i++) {
            *p++ |= 0x08;
            *p++ |= 0x88;
            *p++ |= 0x88;
            *p |= 0x80;
            p += 0x9D;
        }
    }
}

INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BDAD0, func_060BDAD0);
void func_060BDC7C(void) {
    u8* dst;
    u8* revealDst;
    s32 mapOffset;
    s32 mapIndex;
    s32 row;
    s32 col;
    s32 revealRow;
    u32 revealCol;

    dst = CASTLE_MAP_BITMAP;
    mapOffset = 0;
    if (g_CurrentRoom.stageID & 0x20) {
        mapOffset = 0x0400;
        revealDst = dst + 0x6970;
        for (revealRow = 0; revealRow <= 3; revealRow++) {
            for (revealCol = 0; revealCol <= 10; revealCol++) {
                revealDst[revealCol] = g_MariaMapRevealPattern[revealCol];
            }
            revealDst += CASTLE_MAP_BITMAP_PITCH;
        }
    }

    row = 0;
    mapIndex = mapOffset;
    for (; row <= 0x3F; row++) {
        for (col = 0; col <= 0x0F; col++) {
            func_060BD638(g_CastleMap[mapIndex++], dst);
            dst += CASTLE_MAP_CELL_WIDTH;
        }
        dst += CASTLE_MAP_BITMAP_PITCH * 3;
    }

    func_060BDAD0();
    dst = CASTLE_MAP_BITMAP;
    row = 0;
    mapIndex = mapOffset;
    for (; row <= 0x3F; row++) {
        for (col = 0; col <= 0x0F; col++) {
            func_060BD9E8(g_CastleMap[mapIndex++], dst);
            dst += CASTLE_MAP_CELL_WIDTH;
        }
        dst += CASTLE_MAP_BITMAP_PITCH * 3;
    }

    dst = CASTLE_MAP_BITMAP;
    row = 0;
    mapIndex = mapOffset;
    for (; row <= 0x3F; row++) {
        for (col = 0; col <= 0x0F; col++) {
            func_060BD81C(g_CastleMap[mapIndex++], dst);
            dst += CASTLE_MAP_CELL_WIDTH;
        }
        dst += CASTLE_MAP_BITMAP_PITCH * 3;
    }
}
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BDDA0, func_060BDDA0);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BDED8, func_060BDED8);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BE064, func_060BE064);

typedef struct {
    u16 unk_0000[0xC00];
    u16 colors0[4];
    u16 colors1[4];
} SpGourTblData;

extern SpGourTblData* SpGourTbl;

void func_060BE258(void) {
    s32* ptr;
    u16* colors0;
    u16* colors1;

    ptr = func_060784A8();
    func_060BE72C(ptr);
    g_MariaSavedMapVramBase = DAT_060476A0;
    g_MariaSavedMapPlaneConfig = DAT_060476A4;
    if (g_PlayableCharacter == 0) {
        DAT_060476A0 = DAT_00252000;
        DAT_060476A4 = 1;
    }
    colors0 = SpGourTbl->colors0;
    colors0[0] = colors0[1] = 0xB18C;
    colors0[2] = colors0[3] = 0xD294;
    colors1 = SpGourTbl->colors1;
    colors1[0] = colors1[1] = colors1[2] = colors1[3] = 0x9084;
    DAT_0605C6E4 = 1;
}
void func_060BE308(s32* src) {
    s32* dst;
    Unk0605DB60* entry;
    s32 i;

    dst = (s32*)((DAT_0605AEC0[0][0] * 8) + 0x25C00000ul);
    DMA_CpuMemCopy2(dst, src, 0x8400);
    while (DMA_CpuResult() == 2) {
    }

    entry = d_0605DB60;
    for (i = 0; i <= 0x1F; i++) {
        entry->unkC = entry->unk8;
        entry->unkE = entry->unkA;
        entry++;
    }

    dst = (s32*)((SPR_2LookupTblNoToVram(0x10) * 8) + 0x25C00000ul);
    DMA_CpuMemCopy2(dst, src + 0x4200, 0x400);
    while (DMA_CpuResult() == 2) {
    }

    dst = (s32*)0x25F00800;
    DMA_CpuMemCopy2(dst, src + 0x4400, 0x200);
    while (DMA_CpuResult() == 2) {
    }
}

s32 DAT_06086390;
u8* DAT_060476A0;
s32 DAT_060476A4;
s32* func_060784A8();

void func_060BE3D4(void) {
    s32* iVar2;
    iVar2 = func_060784A8();
    ((void (*)())func_060BE308)(iVar2);
    DAT_060476A0 = g_MariaSavedMapVramBase;
    DAT_060476A4 = g_MariaSavedMapPlaneConfig;
}

// same sequence of funcs as in richter

void func_060BE414(void) {
    s32* iVar2;
    DAT_06086390 = 0;
    iVar2 = func_060784A8();
    iVar2[0x4500] = 0xffffffff;
}

void func_060BE440(void) {
    s32* work;
    u8* area;
    u8* dst;
    s32 i;
    u32 clear_size;
    u8* table_base;
    s32 table_offset;
    u32 dma_offset;

    DAT_06086390 = 1;
    work = func_060784A8();
    work[0x4500] = -1;

    clear_size = 0xA000U;
    area = (u8*)(work + 0x4501);
    memset(area, 0, clear_size);
    dst = area;

    i = 0;
    do {
        func_06078700(dst, (s8*)g_StatusMenuLabelPointers[7 + i], 4);
        dst += 0x180;
        i++;
    } while (i <= 10);

    i = 0;
    do {
        func_06078700(dst, (s8*)g_StatusMenuLabelPointers[18 + i], 4);
        dst += 0x180;
        i++;
    } while (i <= 7);

    i = 0;
    do {
        func_06078700(dst, (s8*)g_StatusMenuLabelPointers[i], 4);
        dst += 0x180;
        i++;
    } while (i <= 1);

    table_base = (u8*)DAT_0605AEC0;
    table_offset = 8;
    dma_offset = *(u16*)(table_base + table_offset);
    dma_offset *= 8U;
    dma_offset += 0x25C00000U;
    DMA_CpuMemCopy2((s32*)(uptr)dma_offset, work + 0x4501, 0xFC0U);
    while (DMA_CpuResult() == 2) {
    }
}

void func_060BE54C(void) {
    s32* base;
    s32* dst;
    u8* text;
    s32 slot;
    s32 i;

    DAT_06086390 = 2;
    base = func_060784A8();
    base[0x4500] = -1;
    memset(base + 0x4501, 0, 0xA000);

    text = (u8*)(base + 0x4501);
    for (i = 0; i <= 7; i++) {
        func_06078700(text, GetMenuItemName(i), 12);
        text += 0x480;
    }
    func_06078700(text, (s8*)g_StatusMenuLabelPointers[2], 6);

    slot = 2;
    dst = (s32*)((DAT_0605AEC0[slot][0] * 8) + 0x25C00000ul);
    DMA_CpuMemCopy2(dst, base + 0x4501, 0x1320);
    while (DMA_CpuResult() == 2) {
    }
}
void func_060BE618(void) {
    s32* base;
    s32* dst;
    u8* text;
    s32 slot;
    s32 i;

    DAT_06086390 = 3;
    base = func_060784A8();
    base[0x4500] = -1;
    memset(base + 0x4501, 0, 0xA000);

    text = (u8*)(base + 0x4501);
    for (i = 0; i <= 0x1F; i++) {
        func_06078700(text, GetMenuItemName(i), 12);
        text += 0x480;
    }

    slot = 2;
    dst = (s32*)((DAT_0605AEC0[slot][0] * 8) + 0x25C00000ul);
    DMA_CpuMemCopy2(dst, base + 0x4501, 0x4800);
    while (DMA_CpuResult() == 2) {
    }
}

void func_060BE6D4(void) {
    int* iVar2;
    DAT_06086390 = 4;
    iVar2 = func_060784A8();
    iVar2[0x4500] = 0xffffffff;
}

void func_060BE700(void) {
    int* iVar2;
    DAT_06086390 = 5;
    iVar2 = func_060784A8();
    iVar2[0x4500] = 0xffffffff;
}

INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BE72C, func_060BE72C);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BE854, func_060BE854);
extern s16 g_ButtonMask[];

bool func_060BE994(void) {
    s32 buf[9];
    s32 i;
    s32 bitMask_Assigned;
    s32* buttonConfig;

    for (i = 0; i < 9; i++) {
        buf[i] = 0;
    }

    buttonConfig = g_Settings.buttonConfig;
    for (i = 0; i < 8; i++) {
        buf[*buttonConfig++] = 1;
    }

    for (i = 0; i < 9; i++) {
        if (buf[i] == 0) {
            g_Settings.buttonConfig[8] = i;
            break;
        }
    }

    for (i = 0; i < 9; i++) {
        g_Settings.buttonMask[i] = g_ButtonMask[g_Settings.buttonConfig[i]];
    }

    bitMask_Assigned = 0;
    buttonConfig = g_Settings.buttonConfig;
    for (i = 0; i < 9; i++) {
        bitMask_Assigned |= 1 << *buttonConfig++;
    }
    if (bitMask_Assigned == 0xFF) {
        return true;
    } else {
        return false;
    }
}
void func_060BEA54(void) {
    Point16* pos;
    s32 i;
    s32 value;
    s32 buttonConfig;

    pos = g_MariaMapUiPositionsA;
    for (i = 0; i < 4; i++) {
        func_06078684(0x1C0, g_Status.statsBase[i], pos++);
        if (g_Status.statsEquip[i] != 0) {
            if (g_Status.statsEquip[i] > 0) {
                func_06078550(0x1C0, 0x0B, pos++);
                value = g_Status.statsEquip[i];
            } else {
                func_06078550(0x1C0, 0x0D, pos++);
                value = -g_Status.statsEquip[i];
            }
            func_06078684(0x1C0, value, pos++);
        } else {
            pos += 2;
        }
    }

    pos = g_MariaMapUiPositionsB;
    buttonConfig = g_Settings.buttonConfig[0];
    func_06078550(0x1C0, g_MariaMapIconIndices[buttonConfig], pos++);
    func_06078684(0x1C0, g_Status.attackHands[0], pos++);
    buttonConfig = g_Settings.buttonConfig[2];
    func_06078550(0x1C0, g_MariaMapIconIndices[buttonConfig], pos++);
    func_06078684(0x1C0, g_Status.attackHands[1], pos++);
    func_06078684(0x1C0, g_Status.defenseEquip, pos);
}

INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BEB74, func_060BEB74);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BEE30, func_060BEE30);

void func_060BF0F4(u32 param_1) {
    int first;
    int cur;
    int offset;
    int i;
    u8* ptr;

    if (param_1 == 6)
        offset = 0x28;
    else if (param_1 & 1)
        offset = 0x28;
    else
        offset = 0;

    first = g_MariaMapRevealRowIndices[param_1];

    for (cur = first; cur < first + 4; cur++) {
        uptr tile = cur << 6;

        ptr = (u8*)tile;
        ptr += (u32)0x25E58000 + offset;

        for (i = 0; i < 0x20; i++)
            HW_STORE(ptr++, 0);

        if (offset == 0x28) {
            ptr = (u8*)(0x25E58800 + tile);

            for (i = 0; i < 0x10; i++)
                HW_STORE(ptr++, 0);
        }
    }
}

INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BF180, func_060BF180);

u32 D_06085534;
u8 DAT_06057f68;

s32 func_060732E4(u16);

void func_060BF35C(void) {
    if (DAT_0605cd70.unk8 != 0) {
        if (DAT_0605cd70.unk8 == 1) {
            goto after;
        }
        return;
    } else {
        func_060732E4(DAT_0605cd70.unk0);
        DAT_0605cd70.unk8 += 1;
    }
after:
    if ((DAT_06057f68 == 0) && (SatMariaPad(g_pads[0].tapped) & PAD_CROSS)) {
        D_06085534 = 6;
        DAT_06057f68 = 4;
    }
    func_060BF180();
}

INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BF3D0, func_060BF3D0);

void func_060BF704(void) {
    switch (DAT_0605cd70.unk8) {
    case 0:
        func_060732E4(DAT_0605cd70.unk0);
        DAT_0605cd70.unk8++;
        /* fall through */
    case 1:
        if (DAT_06057f68 == 0 && (SatMariaPad(g_pads[0].tapped) & PAD_CROSS)) {
            D_06085534 = 6;
            DAT_06057f68 = 4;
        }
        if (DAT_06057f68 == 3) {
            DAT_06057f68 = 0;
        }
        if (DAT_06057f68 == 6) {
            DAT_0605cd70.unk0 = 6;
            DAT_0605cd70.unk8 = 0;
            Scl_s_reg.dispenbl &= ~0x003F;
            SclProcess = 1;
        }
        func_060BF3D0();
    }
}
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BF7B0, func_060BF7B0);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BFA68, func_060BFA68);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BFBF8, func_060BFBF8);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BFD24, func_060BFD24);
void func_060BFE38(void) {
    s32 i;
    s32 swapped;
    s32 time;
    s32 stageId;

    for (i = 0; i < 28; i++) {
        DAT_060D2A94[i] = TimeAttackController(i, 0);
        if (DAT_060D2A94[i] == 0) {
            DAT_060D2A94[i] = 1000000;
        }
        DAT_060D2B04[i] = i;
    }

    do {
        swapped = false;
        for (i = 0; i < 27; i++) {
            if (DAT_060D2A94[i] > DAT_060D2A94[i + 1]) {
                time = DAT_060D2A94[i];
                DAT_060D2A94[i] = DAT_060D2A94[i + 1];
                DAT_060D2A94[i + 1] = time;
                stageId = DAT_060D2B04[i];
                DAT_060D2B04[i] = DAT_060D2B04[i + 1];
                DAT_060D2B04[i + 1] = stageId;
                swapped++;
            }
        }
    } while (swapped);
}
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60BFECC, func_060BFECC);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60C00B4, func_060C00B4);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60C0428, func_060C0428);
INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60C0920, func_060C0920);

u32* d_06086234;
u32* d_06086250;

void func_060C0A5C(void) {
    if (d_06086234 == 0) {
        memset((void*)0x25E58288, 0, 0xC);
        memset((void*)0x25E582C8, 0, 0xC);
    }

    if (d_06086250 == 0) {
        memset((void*)0x25E58348, 0, 0xC);
        memset((void*)0x25E58388, 0, 0xC);
    }

    if (g_GameClearFlag == 0) {
        memset((void*)0x25E584C8, 0, 0x10);
        memset((void*)0x25E58508, 0, 0x10);
    }
}

INCLUDE_ASM("asm/saturn/maria/f_nonmat", f60C0AE4, func_060C0AE4);
