// SPDX-License-Identifier: AGPL-3.0-or-later
/* T126: PC bridge for the Saturn Maria player.
 * The PRG bytes stay outside git. The playable card uses the Saturn Maria
 * callbacks from src/saturn/maria.c. Every skipped Saturn function logs once.
 */
#include <game.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pc.h"
#include "saturn_maria_pc.h"

/* Highest Saturn address used by maria.c is 0x60D2CA0. */
#define SAT_MARIA_WRAM_SIZE 0x2E0000
u8 g_SaturnMariaWorkRam[SAT_MARIA_WRAM_SIZE];
u8 g_SaturnMariaDebugByte;
/* Saturn Entity is 0xB8 bytes. Keep one private array for her entities. */
#define SAT_MARIA_ENTITY_COUNT 64
u8 g_SaturnMariaEntityStorage[0xB8 * SAT_MARIA_ENTITY_COUNT]
    __attribute__((aligned(16)));
void* g_SaturnMariaCurrentEntity;
/* Saturn Primitive is 0x28 bytes; keep a private pool for the playable path. */
#define SAT_MARIA_PRIM_COUNT 256
#define SAT_MARIA_PRIM_SIZE 0x28
u8 g_SaturnMariaPrimStorage[SAT_MARIA_PRIM_COUNT * SAT_MARIA_PRIM_SIZE]
    __attribute__((aligned(8)));

/* Saturn Maria uses 32-bit sensor points, unlike the PC Richter arrays. */
typedef struct {
    s32 x;
    s32 y;
} SaturnMariaPoint;

SaturnMariaPoint SatMariaSensorsFloor[4] = {
    {0, 28}, {0, 24}, {4, 24}, {-4, 24},
};
SaturnMariaPoint SatMariaSensorsCeiling[4] = {
    {0, -16}, {0, -16}, {4, -16}, {-4, -16},
};
SaturnMariaPoint SatMariaSensorsWall[14] = {
    {7, 23},  {7, 16},  {7, 8},  {7, 0},  {7, -8},  {7, -8},  {7, -15},
    {-7, 23}, {-7, 16}, {-7, 8}, {-7, 0}, {-7, -8}, {-7, -8}, {-7, -15},
};
s32 SatMariaSensorsFloorDefault[4] = {28, 24, 24, 24};
s32 SatMariaSensorsCeilingDefault[4] = {-16, -16, -16, -16};
s32 SatMariaSensorsCeilingCrouch[4] = {0, 0, 0, 0};
s32 SatMariaSensorsWallDefault[7] = {23, 16, 8, 0, -8, -8, -15};
s32 SatMariaSensorsWallCrouch[7] = {23, 16, 8, 4, 4, 1, 1};

void SatMariaDestroyEntity(void* entity) { memset(entity, 0, 0xB8); }

s32 SatMariaAllocPrimitives(s32 type, s32 count) {
    static s32 s_NextPrim;
    s32 base = s_NextPrim;
    s32 i;
    if (count < 1 || base + count > SAT_MARIA_PRIM_COUNT) {
        return -1;
    }
    for (i = 0; i < count; i++) {
        u8* prim = g_SaturnMariaPrimStorage + (base + i) * SAT_MARIA_PRIM_SIZE;
        u64 next = 0;
        memset(prim, 0, SAT_MARIA_PRIM_SIZE);
        prim[0] = (u8)type;
        if (i + 1 < count) {
            next = (u64)(uintptr_t)(g_SaturnMariaPrimStorage +
                                    (base + i + 1) * SAT_MARIA_PRIM_SIZE);
        }
        memcpy(prim + 0x20, &next, sizeof(next));
    }
    s_NextPrim += count;
    return base;
}

typedef struct {
    u16 stageID;
    u16 unk2;
    u16 unk4;
    u16 unk6;
    u16 unk8;
    u16 unkA;
    s32 unkC;
    s32 unk10;
} SaturnRoom;

/* Saturn-only globals referenced by the decompiled Maria player. */
SaturnRoom g_CurrentRoom;
s32 dead_prologue_timer;
u8 D_80174FB0;
u8 D_80174FB4;
u8 D_80174FB8;
u8 ric_anim_stand_alt[64];

static s32 s_SaturnMariaPrgLoaded;

s32 SaturnMariaPrgHere(void) {
    return Io_FileExists(SOTN_DATA_DIR "/SATURN/MARIA.PRG") ? 1 : 0;
}

s32 SaturnMariaLoadPrg(void) {
    int bytes;
    if (s_SaturnMariaPrgLoaded) {
        return 1;
    }
    if (!SaturnMariaPrgHere()) {
        fprintf(stderr, "[satmaria] MARIA.PRG missing: card stays locked\n");
        return 0;
    }
    memset(g_SaturnMariaWorkRam, 0, sizeof(g_SaturnMariaWorkRam));
    bytes = FileReadToBuf(SOTN_DATA_DIR "/SATURN/MARIA.PRG",
                          g_SaturnMariaWorkRam, 0,
                          sizeof(g_SaturnMariaWorkRam));
    if (bytes <= 0) {
        fprintf(stderr, "[satmaria] MARIA.PRG read failed\n");
        return 0;
    }
    s_SaturnMariaPrgLoaded = 1;
    fprintf(stderr, "[satmaria] MARIA.PRG loaded: %d bytes\n", bytes);
    return 1;
}

void SaturnMariaLogStub(const char* name) {
    enum { MAX_STUBS = 256 };
    static const char* seen[MAX_STUBS];
    static int count;
    int i;
    for (i = 0; i < count; i++) {
        if (!strcmp(seen[i], name)) {
            return;
        }
    }
    if (count < MAX_STUBS) {
        seen[count++] = name;
    }
    fprintf(stderr, "[satmaria] stub %s\n", name);
}

extern void func_060A5BE8(void);
extern void func_060A5208(u16 params);
extern void SatMariaGetPlayerSensor(Collider* col);

/* The Saturn original is an entity update loop in the unbuilt PRG. The
 * first-playable path does not need its own entities, so log the skip. */
void func_060AC604(void) { SaturnMariaLogStub("func_060AC604"); }

void InitPlayerMariaSaturn(void) {
    SaturnMariaLoadPrg();
    g_PlOvl.D_8013C000 = func_060A5BE8;
    g_PlOvl.D_8013C004 = func_060A5208;
    g_PlOvl.D_8013C008 = func_060AC604;
    g_PlOvl.GetPlayerSensor = SatMariaGetPlayerSensor;
    fprintf(stderr, "[satmaria] player 3 ready\n");
}

s32 MTH_GetRand(void) { return (s32)rand(); }

char* GetMenuItemName(s32 id) {
    (void)id;
    SaturnMariaLogStub("GetMenuItemName");
    return "";
}

/* Storage for Saturn-only data names. PCs never execute the PRG code. */
#define SAT_DATA(name) unsigned char name[4096]
SAT_DATA(DAT_00252000);
SAT_DATA(DAT_002B2000);
SAT_DATA(DAT_0605AEC0);
SAT_DATA(DAT_0605C6E4);
SAT_DATA(DAT_0605cd70);
SAT_DATA(DAT_060D2918);
SAT_DATA(DAT_060D2A94);
SAT_DATA(DAT_060D2B04);
SAT_DATA(DMA_CpuResult);
SAT_DATA(D_060D2914);
SAT_DATA(D_609985A);
SAT_DATA(Scl_s_reg);
SAT_DATA(SpGourTbl);
SAT_DATA(d_0605DB60);
SAT_DATA(g_MariaAfterimageFadeSteps);
SAT_DATA(g_MariaAfterimageFadeThresholds);
SAT_DATA(g_MariaAfterimageTimers);
SAT_DATA(g_MariaAnimFall);
SAT_DATA(g_MariaAnimRisingEmber);
SAT_DATA(g_MariaAnimWalkStopFacingBitClear);
SAT_DATA(g_MariaAnimWalkStopFacingBitSet);
SAT_DATA(g_MariaAnim_060C2AA8);
SAT_DATA(g_MariaAnim_060C2ADC);
SAT_DATA(g_MariaAnim_060C2B04);
SAT_DATA(g_MariaAnim_060C2B18);
SAT_DATA(g_MariaAnim_060C2B38);
SAT_DATA(g_MariaAnim_060C2BB8);
SAT_DATA(g_MariaAnim_060C2BEC);
SAT_DATA(g_MariaAnim_060C2C28);
SAT_DATA(g_MariaAnim_060C2D84);
SAT_DATA(g_MariaAnim_060C2DA8);
SAT_DATA(g_MariaAnim_060C2DB8);
SAT_DATA(g_MariaAnim_060C2E04);
SAT_DATA(g_MariaAnim_060C2E4C);
SAT_DATA(g_MariaAnim_060C2E64);
SAT_DATA(g_MariaAnim_060C2F48);
SAT_DATA(g_MariaAnim_060C2F8C);
SAT_DATA(g_MariaAnim_060C30EC);
SAT_DATA(g_MariaAnim_060C31AC);
SAT_DATA(g_MariaAnim_060C3258);
SAT_DATA(g_MariaAnim_060C32BC);
SAT_DATA(g_MariaAnim_060C33D8);
SAT_DATA(g_MariaAnim_060C3518);
SAT_DATA(g_MariaAnim_060C3704);
SAT_DATA(g_MariaAnim_060C3720);
SAT_DATA(g_MariaAnimationGroups);
SAT_DATA(g_MariaBlueprintColors);
SAT_DATA(g_MariaCastleMapBitmap);
SAT_DATA(g_MariaCastleMapState);
SAT_DATA(g_MariaCollisionProbeYOffsets);
SAT_DATA(g_MariaDeathEffectBuffer);
SAT_DATA(g_MariaDeathEffectPixelCursor);
SAT_DATA(g_MariaDeathEffectRowsRemaining);
SAT_DATA(g_MariaEmptyAnimMarker);
SAT_DATA(g_MariaEntity060BCFF4CombatConfig);
SAT_DATA(g_MariaEntity060BD0D0Anim0);
SAT_DATA(g_MariaEntity060BD0D0Anim1);
SAT_DATA(g_MariaEntity060BD0D0Anim2);
SAT_DATA(g_MariaEntity060BD150CombatConfig);
SAT_DATA(g_MariaEntity87Anim0);
SAT_DATA(g_MariaEntity87CombatConfig);
SAT_DATA(g_MariaFrameProperties);
SAT_DATA(g_MariaInitialAfterimageTimers);
SAT_DATA(g_MariaMapIconIndices);
SAT_DATA(g_MariaMapRevealPattern);
SAT_DATA(g_MariaMapRevealRowIndices);
SAT_DATA(g_MariaMapUiPositionsA);
SAT_DATA(g_MariaMapUiPositionsB);
SAT_DATA(g_MariaPrimitiveSizeIndices);
SAT_DATA(g_MariaSavedMapPlaneConfig);
SAT_DATA(g_MariaSavedMapVramBase);
SAT_DATA(g_MariaSpriteResources);
SAT_DATA(g_MariaSubweaponDefs);
SAT_DATA(g_SaturnSharedOpaquePuffFrames1);
SAT_DATA(g_SaturnSharedSpriteBank1Frames);
SAT_DATA(g_SaturnSharedSpriteBank1Resource);
SAT_DATA(g_SaturnSharedSpriteBank7Resource);
SAT_DATA(g_SaturnSharedSpriteBank9Resource);
SAT_DATA(g_StatusMenuLabelPointers);

/* The Saturn init needs a non-null sprite object. PC rendering does not use
 * it, so one aligned scratch object is enough for the playable path. */
static u8 s_SaturnMariaSpriteObject[0x40] __attribute__((aligned(8)));
void* CreateSpriteObject(u16 charBase, u16 clutBase, void* images, s32 maxParts) {
    (void)charBase;
    (void)clutBase;
    (void)images;
    (void)maxParts;
    SaturnMariaLogStub("CreateSpriteObject");
    memset(s_SaturnMariaSpriteObject, 0, sizeof(s_SaturnMariaSpriteObject));
    return s_SaturnMariaSpriteObject;
}

/* GetSpriteObjectGourTbl returns a table even though PC rendering ignores it. */
typedef struct {
    u16 entry[4];
} SaturnMariaGourTbl;
static SaturnMariaGourTbl s_SaturnMariaGourTbl;
SaturnMariaGourTbl* GetSpriteObjectGourTbl(void* sprite) {
    (void)sprite;
    SaturnMariaLogStub("GetSpriteObjectGourTbl");
    return &s_SaturnMariaGourTbl;
}

/* Logged no-op bodies for unported Saturn functions. */
#define SAT_STUB(name) void name(void) { SaturnMariaLogStub(#name); }
SAT_STUB(DMA_CpuMemCopy2);
SAT_STUB(MariaCheckFacing);
SAT_STUB(SPR_2LookupTblNoToVram);
SAT_STUB(SclProcess);
SAT_STUB(func_06008524);
SAT_STUB(func_0600AA18);
SAT_STUB(func_0600B0B8);
SAT_STUB(func_0600B104);
SAT_STUB(func_0600FB0C);
SAT_STUB(func_060732E4);
SAT_STUB(func_060784A8);
SAT_STUB(func_06078550);
SAT_STUB(func_06078684);
SAT_STUB(func_06078700);
SAT_STUB(func_060A59A8);
SAT_STUB(func_060A5AD4);
SAT_STUB(func_060A66C8);
SAT_STUB(func_060A6A1C);
SAT_STUB(func_060A7DF4);
SAT_STUB(func_060A83C8);
SAT_STUB(func_060A841C);
SAT_STUB(func_060A9064);
SAT_STUB(func_060A926C);
SAT_STUB(func_060A9990);
SAT_STUB(func_060A9BC4);
SAT_STUB(func_060AA608);
SAT_STUB(func_060AA948);
SAT_STUB(func_060ABE94);
SAT_STUB(func_060BABE0);
SAT_STUB(func_060BD638);
SAT_STUB(func_060BD81C);
SAT_STUB(func_060BDAD0);
SAT_STUB(func_060BE72C);
SAT_STUB(func_060BF180);
SAT_STUB(func_060BF3D0);
