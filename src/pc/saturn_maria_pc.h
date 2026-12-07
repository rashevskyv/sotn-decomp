// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SATURN_MARIA_PC_H
#define SATURN_MARIA_PC_H

#include <stdint.h>
#include "game.h"

#define SAT_MARIA_BASE 0x060A5000u

#ifdef USE_SATURN_MARIA_PC
#define SAT_MARIA_ADDR(addr) \
    ((void*)(g_SaturnMariaWorkRam + ((uintptr_t)(addr) - SAT_MARIA_BASE)))

extern u8 g_SaturnMariaWorkRam[];
extern u8 g_SaturnMariaDebugByte;
extern u8 g_SaturnMariaEntityStorage[];
extern u8 g_SaturnMariaPrimStorage[];
extern Entity* g_SaturnMariaCurrentEntity;

/* Saturn entities and primitives use a different layout. Give the PRG its own
 * arrays so the PC player overlays keep their original layouts. */
#define g_Entities ((Entity*)g_SaturnMariaEntityStorage)
#define g_PrimBuf ((Primitive*)g_SaturnMariaPrimStorage)
#define g_CurrentEntity g_SaturnMariaCurrentEntity
#define DestroyEntity SatMariaDestroyEntity
#define AllocPrimitives SatMariaAllocPrimitives

/* Saturn Maria reuses Richter helper names. Keep the PC Richter symbols. */
#define RicStepHydrostorm SatMariaStepHydrostorm
#define RicStepGenericSubwpnCrash SatMariaStepGenericSubwpnCrash
#define RicSetFall SatMariaSetFall
#define RicSetStep SatMariaSetStep
#define RicSetAnimation SatMariaSetAnimation
/* The PC bridge spawns the attack entities in the PC entity array. */
#define RicCreateEntFactoryFromEntity SatMariaCreateEntFactory
Entity* SatMariaCreateEntFactory(Entity* source, u32 factoryParams, s32 arg2);
#define RicCheckFacing SatMariaCheckFacing
#define func_8015CAAC SatMariaFunc_8015CAAC
#define RicSetInvincibilityFrames SatMariaSetInvincibilityFrames
void SatMariaSetInvincibilityFrames(s32 kind, s16 invincibilityFrames);
#define func_8015CC28 SatMariaFunc_8015CC28
#define RicGetPlayerSensor SatMariaGetPlayerSensor
#define func_8015F9F0 SatMariaFunc_8015F9F0
#define func_8015FA5C SatMariaFunc_8015FA5C
#define func_80162E9C SatMariaFunc_80162E9C
#define func_8016840C SatMariaFunc_8016840C

#define MARIA_PARTICLE_X ((s32*)SAT_MARIA_ADDR(0x60D2B80))
#define MARIA_PARTICLE_Y ((s32*)SAT_MARIA_ADDR(0x60D2C10))
#define MARIA_STAND_ANIM ((AnimationFrame*)SAT_MARIA_ADDR(0x060C28E8))
#define MARIA_SPRITE_IMAGES ((SaturnSpriteImage*)SAT_MARIA_ADDR(0x060C51A8))
#define MARIA_SPRITE_FRAMES ((AnimationFrame*)SAT_MARIA_ADDR(0x060C4BB0))
#define MARIA_SPRITE_RESOURCE ((SaturnSpriteResource*)SAT_MARIA_ADDR(0x60C6D68))
#define MARIA_PALETTE_WHITE ((u16*)SAT_MARIA_ADDR(0x60C6D72))
#define MARIA_PALETTE_LOAD_SRC (SAT_MARIA_ADDR(0x060C16CC))
#define MARIA_CLEAR_B ((void*)SAT_MARIA_ADDR(0x60D2CA0))
#define MARIA_GRAPHICS_FLAG ((u32*)SAT_MARIA_ADDR(0x60C176C))
#define MARIA_DEBUG_BYTE (&g_SaturnMariaDebugByte)

s32 DMA_CpuResult(void);
void DMA_CpuMemCopy2(void* dst, void* src, unsigned long cnt);
void func_060BE72C(void* ptr);
#define MARIA_PREV_POS ((s32*)SAT_MARIA_ADDR(0x60D2C00))
#define MARIA_POS_DELTA ((s32*)SAT_MARIA_ADDR(0x60D2C98))
#define MARIA_SUBWPN_ANIMS ((AnimationFrame**)SAT_MARIA_ADDR(0x60C28A0))
#define MARIA_FRAME_PROPS ((FrameProperty*)SAT_MARIA_ADDR(0x60C37CC))
#define g_Status (*(SatMariaPcStatus*)&g_Status)
// Maria's own sounds: bank 1 ids go to her Saturn WAVs (pl_maria_saturn.c)
#define PlaySfx SatMariaPlaySfx
#endif

/* After-image ghosts from func_060AA260; pl_maria_saturn.c draws them. */
typedef struct {
    s16 x, y, frame;
    u8 facing, age, blend, r;
} SatMariaGhost;
extern SatMariaGhost g_SatMariaGhosts[3];

s32 SaturnMariaPrgHere(void);
s32 SaturnMariaLoadPrg(void);
void InitPlayerMariaSaturn(void);
void SatMariaUpdate(void);
void SatMariaHitTest(int damage, int deadly);
void SatMariaRunHitTest(u16 damage);
u32* SatMariaSimulatedPad(void);
u32 SatMariaPadPressed(void);
s32* SatMariaPcDemoTimer(void);
void SatMariaSetPcDeathStatus(u32 status);
void SaturnMariaLogStub(const char* name);
/* Charge glow (MARIA.PRG 0x060A5AD4): 16 big-endian Saturn colours. */
void SatMariaSetChargeGlow(const u8* beColours);
/* Nonzero when SatMariaCreateEntFactory runs this blueprint. */
s32 SatMariaBlueprintPorted(u32 blueprint);
/* PlaySfx for Maria's code: Saturn bank 1 ids (0x700-0x72F) play her
 * SD_MARI.CRT sounds (src/pc/saturn_sfx.c), the rest the PS1 sound. */
void SatMariaPlaySfx(s16 id);
bool SaturnSfx_PlayMaria(s16 id);
/* maria_saturn_c.c state for the PC hitboxes of pl_maria_saturn.c: the
 * scene timer, and g_Player.unk44 bit 0x80 (the slide kick hit). */
s32 SatMariaInvincibleScene(void);
/* Invincibility (blueprint 0x66) sets the scene timer, g_Player +0x3E2. */
void SatMariaSetInvincibleScene(s32 frames);
void SatMariaSetKickHit(s32 hit);

/* The PC PlayerStatus fields that the Saturn code uses. maria_saturn_c.c
 * sees the Saturn PlayerStatus type, whose offsets differ; it reads the PC
 * g_Status through this view. pl_maria_saturn.c checks the offsets. */
typedef struct {
    u8 pad[0x274]; // PC offsetof(PlayerStatus, hp)
    s32 hp, hpMax, hearts, heartsMax, mp, mpMax;
    s32 statsBase[4], statsEquip[4], statsTotal[4];
    s32 level;
    u32 exp;
    s32 gold, killCount;
    u32 D_80097BF8, subWeapon;
    u32 equipment[7];
    u32 attackHands[2];
    s32 defenseEquip;
} SatMariaPcStatus;

#ifdef USE_SATURN_MARIA
// These commands go through the PC port's 16-bit sound queue.
#define SET_MARIA_MUSIC_DUCK 0x7F00
#define SET_MARIA_MUSIC_RESTORE 0x7F01

static inline bool SaturnMariaStepDucksMusic(u16 step) {
    return step >= 49 && step <= 53;
}

void Music_SetMariaDucking(bool enabled);
void Music_UpdateMariaVolume(void);
s16 Music_ScaleMariaVolume(s16 volume);
#endif

/* PRG data stays big-endian. Pointer slots hold a 32-bit offset from
 * SAT_MARIA_BASE after load. Never store a host pointer in a PRG slot. */
u16 SaturnMariaReadU16(const void* p);
s16 SaturnMariaReadS16(const void* p);
u32 SaturnMariaReadU32(const void* p);
void* SaturnMariaPrgSlotPtr(const void* slot);
AnimationFrame SaturnMariaReadAnimFrame(const AnimationFrame* frame);

s32 SatMariaShotCost(s32 level);
s32 SatMariaSpellCost(s32 spell);

#endif
