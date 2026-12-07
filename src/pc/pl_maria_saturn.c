// SPDX-License-Identifier: AGPL-3.0-or-later
/* T126: PC bridge for the Saturn Maria player.
 * The PRG bytes stay outside git. The playable card uses the Saturn Maria
 * callbacks from src/saturn/maria.c. Every skipped Saturn function logs once.
 */
#include <game.h>
#include <maria_balance.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pc.h"
#include "move_stats.h"
#include "saturn_maria_pc.h"
#include "saturn_maria_fidelity.h"

/* maria_saturn_c.c reads the PC g_Status through SatMariaPcStatus. Before
 * this view its Saturn offsets wrote MP to statsBase[3] (luck). */
#define SAT_MARIA_STATUS_AT(f, g)                                             \
    typedef char sat_maria_status_##f[(__builtin_offsetof(SatMariaPcStatus, g) == \
                                       __builtin_offsetof(PlayerStatus, g))  \
                                          ? 1                                 \
                                          : -1]
SAT_MARIA_STATUS_AT(hp, hp);
SAT_MARIA_STATUS_AT(hearts, hearts);
SAT_MARIA_STATUS_AT(mp, mp);
SAT_MARIA_STATUS_AT(stats, statsBase);
SAT_MARIA_STATUS_AT(bf8, D_80097BF8);
SAT_MARIA_STATUS_AT(subwpn, subWeapon);
SAT_MARIA_STATUS_AT(equip, equipment);
SAT_MARIA_STATUS_AT(hands, attackHands);
SAT_MARIA_STATUS_AT(defense, defenseEquip);
#undef SAT_MARIA_STATUS_AT

/* Highest Saturn address used by maria.c is 0x60D2CA0. */
#define SAT_MARIA_WRAM_SIZE 0x2E0000
u8 g_SaturnMariaWorkRam[SAT_MARIA_WRAM_SIZE];
u8 g_SaturnMariaDebugByte;
/* maria.c uses the Saturn Entity type. It is 0xF0 bytes in this build. */
#define SAT_MARIA_ENTITY_COUNT 64
#define SAT_MARIA_ENTITY_SIZE 0xF0
u8 g_SaturnMariaEntityStorage[SAT_MARIA_ENTITY_SIZE * SAT_MARIA_ENTITY_COUNT]
    __attribute__((aligned(16)));
void* g_SaturnMariaCurrentEntity;
/* Saturn Primitive is 0x28 bytes; keep a private pool for the playable path. */
#define SAT_MARIA_PRIM_COUNT 256
#define SAT_MARIA_PRIM_SIZE 0x28
#define SAT_MARIA_PC_PAL 0x8114

/* This mirrors src/saturn/sattypes.h Entity as the host compiler lays it out.
 * Pointers are 8 bytes here, so the offsets are 4 bytes after the ROM ones. */
typedef struct SatMariaEntity {
    void* unk0;                 /* 0x00 */
    s32 posX;                   /* 0x08 */
    s32 posY;                   /* 0x0C */
    s32 velocityX;              /* 0x10 */
    s32 velocityY;              /* 0x14 */
    s16 hitboxOffX;             /* 0x18 */
    s16 hitboxOffY;             /* 0x1A */
    u16 facingLeft;             /* 0x1C */
    u16 palette;                /* 0x1E */
    u8 unk1C;                   /* 0x20 */
    u8 drawFlags;               /* 0x21 */
    s16 rotate;                 /* 0x22 */
    s16 scaleX;                 /* 0x24 */
    s16 scaleY;                 /* 0x26 */
    s16 unk24;                  /* 0x28 */
    s16 unk26;                  /* 0x2A */
    u8 pad2C[4];
    void (*pfnUpdate)(void);    /* 0x30 */
    u16 step;                   /* 0x38 */
    u16 step_s;                 /* 0x3A */
    u16 params;                 /* 0x3C */
    u16 entityRoomIndex;        /* 0x3E */
    u32 flags;                  /* 0x40 */
    u16 enemyId;                /* 0x44 */
    u16 hitboxState;            /* 0x46 */
    s16 hitPoints;              /* 0x48 */
    s16 attack;                 /* 0x4A */
    s16 attackElement;          /* 0x4C */
    u16 hitParams;              /* 0x4E */
    u8 hitboxWidth;             /* 0x50 */
    u8 hitboxHeight;            /* 0x51 */
    u8 hitFlags;                /* 0x52 */
    u8 nFramesInvincibility;    /* 0x53 */
    u8 pad54[4];
    void* anim;                 /* 0x58 */
    u16 pose;                   /* 0x60 */
    s16 poseTimer;              /* 0x62 */
    s16 animSet;                /* 0x64 */
    s16 animCurFrame;           /* 0x66 */
    s16 stunFrames;             /* 0x68 */
    s16 unk56;                  /* 0x6A */
    u8 pad6C[4];
    struct SatMariaEntity* parent;    /* 0x70 */
    struct SatMariaEntity* nextPart;  /* 0x78 */
    s16 primIndex;              /* 0x80 */
    u16 zPriority;              /* 0x82 */
    u16 unk68;                  /* 0x84 */
    u16 hitEffect;              /* 0x86 */
    u8 opacity;                 /* 0x88 */
    u8 pad89[11];
    u16 entityId;               /* 0x94 */
    u8 pad96[82];
    struct SatMariaEntity* unkB4; /* 0xE8 */
} SatMariaEntity;

typedef char sat_maria_entity_size_check[(sizeof(SatMariaEntity) == 0xF0) ? 1 : -1];
typedef char sat_maria_entity_unkb4_check[
    (__builtin_offsetof(SatMariaEntity, unkB4) == 0xE8) ? 1 : -1];

static SatMariaEntity* SatMariaPlayer(void) {
    return (SatMariaEntity*)g_SaturnMariaEntityStorage;
}

void* CreateSpriteObject(u16 charBase, u16 clutBase, void* images, s32 maxParts);
u8 g_SaturnMariaPrimStorage[SAT_MARIA_PRIM_COUNT * SAT_MARIA_PRIM_SIZE]
    __attribute__((aligned(8)));

/* Saturn Maria uses 32-bit sensor points, unlike the PC Richter arrays.
 * The Saturn code adds them to 16.16 positions, so they are 16.16 too. */
typedef struct {
    s32 x;
    s32 y;
} SaturnMariaPoint;

#define S16(v) ((v) * 0x10000)
SaturnMariaPoint SatMariaSensorsFloor[4] = {
    {0, S16(28)}, {0, S16(24)}, {S16(4), S16(24)}, {S16(-4), S16(24)},
};
SaturnMariaPoint SatMariaSensorsCeiling[4] = {
    {0, S16(-16)}, {0, S16(-16)}, {S16(4), S16(-16)}, {S16(-4), S16(-16)},
};
SaturnMariaPoint SatMariaSensorsWall[14] = {
    {S16(7), S16(23)},  {S16(7), S16(16)},  {S16(7), S16(8)},
    {S16(7), 0},        {S16(7), S16(-8)},  {S16(7), S16(-8)},
    {S16(7), S16(-15)}, {S16(-7), S16(23)}, {S16(-7), S16(16)},
    {S16(-7), S16(8)},  {S16(-7), 0},       {S16(-7), S16(-8)},
    {S16(-7), S16(-8)}, {S16(-7), S16(-15)},
};
s32 SatMariaSensorsFloorDefault[4] = {S16(28), S16(24), S16(24), S16(24)};
s32 SatMariaSensorsCeilingDefault[4] = {
    S16(-16), S16(-16), S16(-16), S16(-16)};
s32 SatMariaSensorsCeilingCrouch[4] = {0, 0, 0, 0};
s32 SatMariaSensorsWallDefault[7] = {
    S16(23), S16(16), S16(8), 0, S16(-8), S16(-8), S16(-15)};
s32 SatMariaSensorsWallCrouch[7] = {
    S16(23), S16(16), S16(8), S16(4), S16(4), S16(1), S16(1)};
#undef S16

void SatMariaDestroyEntity(void* entity) {
    memset(entity, 0, sizeof(SatMariaEntity));
}

static s32 s_NextPrim;

s32 SatMariaAllocPrimitives(s32 type, s32 count) {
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
static s32 s_SaturnMariaPrgSize;

s32 SaturnMariaPrgHere(void) {
    return Io_FileExists(SOTN_DATA_DIR "/SATURN/MARIA.PRG") ? 1 : 0;
}

static u32 SatMariaReadBe32(const u8* p) {
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3];
}

static void SatMariaWriteBe32(u8* p, u32 v) {
    p[0] = (u8)(v >> 24);
    p[1] = (u8)(v >> 16);
    p[2] = (u8)(v >> 8);
    p[3] = (u8)v;
}

u16 SaturnMariaReadU16(const void* p) {
    const u8* b = (const u8*)p;
    return (u16)(((u16)b[0] << 8) | b[1]);
}

s16 SaturnMariaReadS16(const void* p) { return (s16)SaturnMariaReadU16(p); }

u32 SaturnMariaReadU32(const void* p) {
    return SatMariaReadBe32((const u8*)p);
}

void* SaturnMariaPrgSlotPtr(const void* slot) {
    u32 offset = SatMariaReadBe32((const u8*)slot);
    if (offset >= (u32)s_SaturnMariaPrgSize) {
        return NULL;
    }
    return g_SaturnMariaWorkRam + offset;
}

AnimationFrame SaturnMariaReadAnimFrame(const AnimationFrame* frame) {
    AnimationFrame out;
    out.duration = SaturnMariaReadU16(&frame->duration);
    out.pose = SaturnMariaReadU16(&frame->pose);
    return out;
}

/* Tables with proven 32-bit SH-2 pointers. The package arrays end at the
 * first slot outside the PRG; the other counts come from their C consumers. */
typedef struct {
    u32 offset;
    u32 count;
    u32 stride;
} SatMariaRelocTable;

static const SatMariaRelocTable s_SatMariaRelocTables[] = {
    {0x00003C, 2, 4},   {0x000040, 2, 4},   {0x01D36C, 11, 4},
    {0x01D758, 72, 4},  {0x01D8A0, 14, 4},  {0x01FBB0, 382, 4},
    {0x020A18, 55, 4},  {0x020DA8, 2, 4},   {0x020E48, 4, 4},
    {0x020F40, 13, 4},  {0x021198, 38, 4},  {0x021414, 5, 4},
    {0x021524, 9, 4},   {0x021770, 17, 4},  {0x0218E8, 20, 4},
    {0x021A1C, 10, 4},  {0x021B5C, 14, 4},  {0x021CC0, 19, 4},
    {0x021D68, 18, 12}, {0x021D6C, 18, 12}, {0x021E04, 18, 4},
};

static void SaturnMariaRelocatePrg(void) {
    u32 i, j, relocated = 0;
    for (i = 0; i < LEN(s_SatMariaRelocTables); i++) {
        const SatMariaRelocTable* t = &s_SatMariaRelocTables[i];
        for (j = 0; j < t->count; j++) {
            u32 off = t->offset + j * t->stride;
            u32 value;
            if (off + 4 > (u32)s_SaturnMariaPrgSize) {
                continue;
            }
            value = SatMariaReadBe32(g_SaturnMariaWorkRam + off);
            if (value >= SAT_MARIA_BASE &&
                value - SAT_MARIA_BASE < (u32)s_SaturnMariaPrgSize) {
                SatMariaWriteBe32(g_SaturnMariaWorkRam + off,
                                  value - SAT_MARIA_BASE);
                relocated++;
            }
        }
    }
    fprintf(stderr, "[satmaria] relocated %u PRG pointers\n", relocated);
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
    s_SaturnMariaPrgSize = bytes;
    SaturnMariaRelocatePrg();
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

extern void SatMariaMain(u16 grabState);
extern void SatMariaClearHitTimer(void);
extern bool CalcPlayerDamage(DamageParam* damage);
extern void func_060A5208(u16 params);
extern void SatMariaGetPlayerSensor(Collider* col);

/* The Saturn sensor values are 16.16; PC callers expect whole pixels. */
static void SatMariaGetPlayerSensorPc(Collider* col) {
    SatMariaGetPlayerSensor(col);
    col->unk14 >>= 16;
    col->unk18 >>= 16;
    col->unk1C >>= 16;
    col->unk20 >>= 16;
}

/* Player-side PC entities: the attack hitboxes below and the DRA ones
 * (HP numbers in 0x38-0x40, item effects). This is the PSX
 * UpdatePlayerEntities loop (src/dra/7879C.c) for slots 4-63. */
extern PfnEntityUpdate g_DraEntityTbl[];
void func_060AC604(void) {
    Entity* e;
    s16 x, y;

    for (e = &g_Entities[4]; e < &g_Entities[64]; e++) {
        if (!e->entityId) {
            continue;
        }
        if (!e->step && e->entityId < 0xD0) {
            e->pfnUpdate = g_DraEntityTbl[e->entityId];
        }
        if (!e->pfnUpdate) {
            continue;
        }
        if (g_unkGraphicsStruct.unk28 && !(e->flags & FLAG_UNK_10000)) {
            continue;
        }
        g_CurrentEntity = e;
        e->pfnUpdate(e);
        if (!e->entityId || (e->flags & FLAG_KEEP_ALIVE_OFFCAMERA)) {
            continue;
        }
        x = e->posX.i.hi;
        y = e->posY.i.hi;
        if (x > 288 + WIDE_X || x < -32 - WIDE_X || y > 256 || y < -16) {
            DestroyEntity(e);
        }
    }
}

/* PRG data address to host pointer. */
#define SAT_PRG(addr) (g_SaturnMariaWorkRam + ((addr) - SAT_MARIA_BASE))
#define SAT_MARIA_ATTACK_ID 0xF0

enum {
    SAT_KICK_COMBAT = 0x060C21AC,
    SAT_FIREBALL_COMBAT = 0x060C7A98,
    SAT_CHARGED1_COMBAT = 0x060C7AE0,
    SAT_CHARGED2_COMBAT = 0x060C7AF0,
    SAT_CHARGED3_COMBAT = 0x060C7B00,
    SAT_KNUCKLE_COMBAT = 0x060C7B68,
    SAT_FLAME_COMBAT = 0x060C7BB8,
    SAT_DRAGON_COMBAT = 0x060C7BFA,
    SAT_OWL_COMBAT = 0x060C7CF0,
    SAT_INVINCIBILITY_COMBAT = 0x060C7D02,
    SAT_DRAGON_LIMIT_ADDR = 0x060C33CC,
    SAT_OWL_LIMIT = 2000,
    SAT_INVINCIBILITY_LIMIT = 2000,
    SAT_DASH_ATTACK = 17,
    SAT_SLIDE_ATTACK = 18,
    SAT_SLIDE_KICK_ATTACK = 23,
    SAT_STOPWATCH_ID = 6,
    SAT_STOPWATCH_START_COUNT = 5,
    SAT_STOPWATCH_TICK_FRAMES = 81,
};

static s32 SatMariaCombatAttack(u32 addr) {
    return SaturnMariaReadS16(SAT_PRG(addr));
}

static s32 SatMariaDragonLimit(void) {
    return SaturnMariaReadU16(SAT_PRG(SAT_DRAGON_LIMIT_ADDR));
}

static void SatMariaSetAttackId(Entity* e);

/* A 16-byte big-endian combat record of MARIA.PRG (0x060ABFF0). */
static void SatMariaSetCombat(Entity* e, u32 addr) {
    const u8* r = SAT_PRG(addr);
    s32 attack = SatMariaCombatAttack(addr);

    if (g_api.CalcDealDamageMaria) {
        attack = g_api.CalcDealDamageMaria(attack);
    }
    e->attack = attack;
    e->hitboxWidth = r[2];
    e->hitboxHeight = r[3];
    e->hitboxOffX = (s8)r[4];
    e->hitboxOffY = (s8)r[5];
    e->attackElement = SaturnMariaReadU16(r + 6);
    e->hitboxState = SaturnMariaReadU16(r + 8);
    e->nFramesInvincibility = r[10];
    e->stunFrames = r[11];
    e->hitEffect = SaturnMariaReadU16(r + 12);
    e->entityRoomIndex = SaturnMariaReadU16(r + 14);
    SatMariaSetAttackId(e);
}

/* 0x060ABF40, the Saturn RicSetSubweaponParams: the 20-byte record
 * 0x060C1B02 + id * 20 (the PS1 SubweaponDef). The attack doubles while
 * the scene timer runs (g_Player +0x3E2). */
static s32 SatMariaSubweaponAttack(s32 id, s32 numerator) {
    const u8* r = SAT_PRG(0x060C1B02 + id * 20);
    s32 attack = SaturnMariaReadS16(r) * numerator / 2;

#ifdef PLATFORM_PSYZ
    if (id == SAT_SLIDE_KICK_ATTACK) {
        attack = attack * Balance_Maria()->saturnSlideKickNumerator / 2;
    }
#endif
    return attack;
}

static void SatMariaSetSubweaponParamsScaled(Entity* e, s32 id, s32 numerator) {
    const u8* r = SAT_PRG(0x060C1B02 + id * 20);
    s32 attack = SatMariaSubweaponAttack(id, numerator);

    if (SatMariaInvincibleScene()) {
        attack *= 2;
    }
    if (g_api.CalcDealDamageMaria) {
        attack = g_api.CalcDealDamageMaria(attack);
    }
    e->attack = attack;
    e->attackElement = SaturnMariaReadU16(r + 4);
    e->nFramesInvincibility = r[7];
    e->stunFrames = SaturnMariaReadU16(r + 8);
    e->hitboxState = SaturnMariaReadU16(r + 12);
    e->hitEffect = SaturnMariaReadU16(r + 14);
    e->entityRoomIndex = SaturnMariaReadU16(r + 18);
    SatMariaSetAttackId(e);
}

static void SatMariaSetSubweaponParams(Entity* e, s32 id) {
    SatMariaSetSubweaponParamsScaled(e, id, 2);
}

#ifdef PLATFORM_PSYZ
bool SatMariaMoveVisible(MoveStat move) {
    return move != MOVE_BLADE_DASH || Balance_Maria()->saturnBladeDashEnabled;
}

MoveStats SatMariaMoveStats(MoveStat move) {
    const MariaBalance* balance = Balance_Maria();
    switch (move) {
    case MOVE_KNUCKLE:
        return (
            MoveStats){.mp = {SatMariaSpellCost(0)},
                       .damage = {SatMariaCombatAttack(SAT_KNUCKLE_COMBAT)}};
    case MOVE_HEALING:
        return (MoveStats){.mp = {SatMariaSpellCost(1)}};
    case MOVE_FLAMEBURST:
        return (MoveStats){.mp = {SatMariaSpellCost(2)},
                           .damage = {SatMariaCombatAttack(SAT_FLAME_COMBAT)}};
    case MOVE_DRAGON:
        return (MoveStats){.mp = {SatMariaSpellCost(3)},
                           .damage = {SatMariaCombatAttack(SAT_DRAGON_COMBAT)},
                           .frames = SatMariaDragonLimit()};
    case MOVE_OWL_SUMMON:
        return (MoveStats){.mp = {SatMariaSpellCost(4)},
                           .damage = {SatMariaCombatAttack(SAT_OWL_COMBAT)},
                           .frames = SAT_OWL_LIMIT};
    case MOVE_INVINCIBILITY:
        return (MoveStats){
            .mp = {SatMariaSpellCost(5)},
            .damage = {SatMariaCombatAttack(SAT_INVINCIBILITY_COMBAT)},
            .frames = SAT_INVINCIBILITY_LIMIT};
    case MOVE_BLADE_DASH:
        return (MoveStats){
            .damage = {SatMariaSubweaponAttack(
                SAT_DASH_ATTACK, balance->saturnBladeDashNumerator)}};
    case MOVE_FIREBALL:
        return (
            MoveStats){.mp = {SatMariaShotCost(0)},
                       .damage = {SatMariaCombatAttack(SAT_FIREBALL_COMBAT)}};
    case MOVE_CHARGED_SHOT:
        return (MoveStats){
            .mp = {SatMariaShotCost(1), SatMariaShotCost(2),
                   SatMariaShotCost(3)},
            .damage = {SatMariaCombatAttack(SAT_CHARGED1_COMBAT),
                       SatMariaCombatAttack(SAT_CHARGED2_COMBAT),
                       SatMariaCombatAttack(SAT_CHARGED3_COMBAT)}};
    case MOVE_KICK:
    case MOVE_CROUCH_KICK:
        return (MoveStats){
            .damage = {SatMariaCombatAttack(
                SAT_KICK_COMBAT + (move == MOVE_CROUCH_KICK ? 16 : 0))}};
    case MOVE_SLIDE:
        return (MoveStats){
            .damage = {SatMariaSubweaponAttack(SAT_SLIDE_ATTACK, 2)}};
    case MOVE_SLIDE_KICK:
        return (MoveStats){
            .damage = {SatMariaSubweaponAttack(SAT_SLIDE_KICK_ATTACK, 2)}};
    case MOVE_SUBWEAPON:
        if (g_Status.subWeapon == SAT_STOPWATCH_ID) {
            return (MoveStats){.frames = (SAT_STOPWATCH_START_COUNT + 1) *
                                         SAT_STOPWATCH_TICK_FRAMES};
        }
        if (g_Status.subWeapon > 0 && g_Status.subWeapon <= 9) {
            return (MoveStats){
                .damage = {SatMariaSubweaponAttack(g_Status.subWeapon, 2)}};
        }
        break;
    default:
        break;
    }
    return (MoveStats){0};
}
#endif

/* 0x060ABE94, called by both combat setters. */
static void SatMariaSetAttackId(Entity* e) {
    // func_060ABA08 (src/saturn/maria.c:1063): an attacker below slot 32
    // takes the least used id of 3..6. Each id has its own hit cooldown per
    // enemy (unk6D, src/st/collision.h), so the kick and the fireball no longer
    // block each other. The counts are taken from the live attack slots,
    // as the PS1 main loop recounts them (src/maria/pl_blueprints.c:313).
    // A tie goes to the id after the last one given, so a new attack does
    // not inherit the cooldown of an attack that just ended.
    // Slots 0x20 and up (the sub-weapons) take ids 7..10 from their own
    // slots (the else branch of func_060ABA08).
    {
        static s32 s_NextId[2] = {3, 7};
        s32 hi = e >= &g_Entities[0x20];
        s32 lo = hi ? 7 : 3;
        s32 count[11] = {0};
        s32 k, id, best = s_NextId[hi];
        Entity* o;

        for (o = &g_Entities[hi ? 0x20 : 0x12]; o < &g_Entities[hi ? 0x30 : 0x20]; o++) {
            if (o != e && o->entityId && o->enemyId >= lo && o->enemyId < lo + 4) {
                count[o->enemyId]++;
            }
        }
        for (k = 1; k < 4; k++) {
            id = lo + (s_NextId[hi] - lo + k) % 4;
            if (count[id] < count[best]) {
                best = id;
            }
        }
        e->enemyId = best;
        s_NextId[hi] = best == lo + 3 ? lo : best + 1;
    }
}

/* Kick hitbox (blueprint 80). It follows Maria while her kick runs
 * (step_s 0x41) and is live for the PRG pose window of its kind. */
static void SatMariaKickUpdate(Entity* self) {
    SatMariaEntity* pl = SatMariaPlayer();
    s32 kind = (self->params >> 8) & 3;
    const u8* window = SAT_PRG(0x060C21EC + kind * 4);

    if (pl->step_s != 0x41) {
        DestroyEntity(self);
        return;
    }
    self->posX.val = pl->posX;
    self->posY.val = pl->posY;
    self->facingLeft = pl->facingLeft;
    if (!self->step) {
        if (pl->pose >= SaturnMariaReadU16(window)) {
            SatMariaSetCombat(self, SAT_KICK_COMBAT + kind * 16);
            self->step++;
        }
    } else if (pl->pose > SaturnMariaReadU16(window + 2)) {
        DestroyEntity(self);
    }
}

/* Slide hitbox (blueprint 25, 0x060ACD98; PS1 RicEntitySlideKick). It
 * lives while Maria slides (step 0x17, anim 0x060C2E4C) and hits from pose
 * 2 to pose 7. */
static void SatMariaSlideUpdate(Entity* self) {
    SatMariaEntity* pl = SatMariaPlayer();

    if (pl->step != 0x17 || pl->anim != SAT_PRG(0x060C2E4C)) {
        DestroyEntity(self);
        return;
    }
    self->posX.i.hi = pl->posX >> 16;
    self->posY.i.hi = pl->posY >> 16;
    self->facingLeft = pl->facingLeft;
    if (!self->step) {
        self->flags = FLAG_KEEP_ALIVE_OFFCAMERA | FLAG_POS_PLAYER_LOCKED |
                      FLAG_UNK_20000;
        self->hitboxOffX = 25;
        self->hitboxOffY = 12;
        self->hitboxWidth = 11;
        self->hitboxHeight = 9;
        SatMariaSetSubweaponParams(self, SAT_SLIDE_ATTACK);
        self->ext.subweapon.timer = self->hitboxState;
        self->step++;
    }
    self->hitboxState = pl->pose > 1 ? self->ext.subweapon.timer : 0;
    if (pl->pose > 7) {
        DestroyEntity(self);
    }
}

/* Slide kick hitbox (blueprint 31, 0x060ACE84; PS1 func_80160D2C). A hit
 * sets g_Player.unk44 bit 0x80: the slide kick step bounces off it. */
static void SatMariaSlideKickUpdate(Entity* self) {
    SatMariaEntity* pl = SatMariaPlayer();

    if (pl->step != 0x1A) {
        DestroyEntity(self);
        return;
    }
    self->posX.i.hi = pl->posX >> 16;
    self->posY.i.hi = pl->posY >> 16;
    self->facingLeft = pl->facingLeft;
    if (!self->step) {
        self->flags = FLAG_KEEP_ALIVE_OFFCAMERA | FLAG_POS_PLAYER_LOCKED |
                      FLAG_UNK_20000;
        self->hitboxOffX = 25;
        self->hitboxWidth = 11;
        self->hitboxHeight = 9;
        SatMariaSetSubweaponParams(self, SAT_SLIDE_KICK_ATTACK);
        self->step++;
    }
    if (pl->animCurFrame == 0x8C) {
        self->hitboxOffY = 0;
    }
    if (pl->animCurFrame == 0x8D) {
        self->hitboxOffY = 12;
    }
    SatMariaSetKickHit(self->hitFlags != 0);
    self->hitFlags = 0;
}

/* Saturn sound ids 0x700-0x72F are bank 1, the character package (the
 * 0.BIN sound table at 0x3D5D5, 5 bytes from id 0x600, first byte 1): for
 * Maria SD_MARI.CRT. The PS1 sounds with the same ids are monster sounds of
 * the stage banks (0x728 is the Gremlin's), so these play the WAVs of
 * src/pc/saturn_sfx.c, or nothing. The other ids are the common bank. */
void SatMariaPlaySfx(s16 id) {
    if (id >= 0x700 && id <= 0x72F) {
        SaturnSfx_PlayMaria(id);
        return;
    }
    PlaySfx(id);
}

/* Fireball (blueprint 79, func_060B9404): the Saturn square attack.
 * Maria shoots it from her hand (the PSP version throws doves). The PRG
 * data: combat record 0x060C7A98 (attack 15, element 0x20 HIT, 16x8 box),
 * MP 0x060C1980[0] = 5; the charged shots are blueprints 93-95.
 * Steps 0-1 hold it at her hand each frame; step 2 lets it go, and from
 * then on only its own velocity moves it. Its 9 frames are PC frames from
 * s_SatMariaFireballFrame0 on (0 = no graphics). */
#define SAT_MARIA_FIREBALL_PAL 0x811E
#define SAT_MARIA_FIREBALL_IMAGES 8
#define SAT_MARIA_FIREBALL_FRAMES 9
static s32 s_SatMariaFireballFrame0;
static struct {
    RECT rect;
    u16 pixels[0x100 / sizeof(u16)];
} s_SatMariaFireballImages[SAT_MARIA_FIREBALL_IMAGES];
static u8 s_SatMariaFireballFrameImage[SAT_MARIA_FIREBALL_FRAMES];

/* Saturn animation {u16 duration, u16 pose}; duration 0 loops. Pose p
 * shows PC frame frame0 + p (frame0 0 = no graphics). */
static void SatMariaPrgAnimate(Entity* self, u32 anim, s32 frame0) {
    const u8* a = SAT_PRG(anim) + self->pose * 4;

    if (!SaturnMariaReadU16(a)) {
        self->pose = 0;
        a = SAT_PRG(anim);
    }
    self->animCurFrame = frame0 ? frame0 + SaturnMariaReadU16(a + 2) : 0;
    if (++self->poseTimer >= SaturnMariaReadU16(a)) {
        self->poseTimer = 0;
        self->pose++;
    }
}

static void SatMariaFireballAnimate(Entity* self, u32 anim) {
    s32 frame, img;

    SatMariaPrgAnimate(self, anim, s_SatMariaFireballFrame0);
    if (self->animCurFrame) {
        frame = self->animCurFrame - s_SatMariaFireballFrame0;
        if (frame <= 0 || frame >= SAT_MARIA_FIREBALL_FRAMES) {
            self->animCurFrame = 0;
            return;
        }
        img = s_SatMariaFireballFrameImage[frame];
        LoadImage(&s_SatMariaFireballImages[img].rect,
                  (u_long*)s_SatMariaFireballImages[img].pixels);
    }
}

static void SatMariaFireballOffset(Entity* self, SatMariaEntity* pl, s32 i) {
    const s8* off = (const s8*)SAT_PRG(0x060C7AA8);
    s32 dx = off[i * 2] << 16;

    self->posX.val = pl->facingLeft ? pl->posX - dx : pl->posX + dx;
    self->posY.val = pl->posY + (off[i * 2 + 1] << 16) + pl->velocityY;
}

static void SatMariaFireballUpdate(Entity* self) {
    SatMariaEntity* pl = SatMariaPlayer();
    u8* anim = pl->anim;
    s32 v = self->params;

    switch (self->step) {
    case 0:
        if (anim == SAT_PRG(0x060C3760)) {
            v = 0;
        } else if (anim == SAT_PRG(0x060C30B0)) {
            v = 1;
        } else if (anim == SAT_PRG(0x060C30EC)) {
            v = 2;
        } else {
            v = 3;
        }
        self->params = v;
        // 0x060B9468: the PRG passes 0x060C7A98 to 0x060ABFF0. splat names
        // that range maria/entanims, but this is the record the PRG uses.
        SatMariaSetCombat(self, SAT_FIREBALL_COMBAT);
        self->step++;
        /* fallthrough */
    case 1:
        self->facingLeft = pl->facingLeft;
        if (anim != SAT_PRG(0x060C3760) && anim != SAT_PRG(0x060C30B0) &&
            anim != SAT_PRG(0x060C30EC) && anim != SAT_PRG(0x060C3114)) {
            self->step++;
            return;
        }
        SatMariaFireballOffset(self, pl, v + 4);
        if (pl->pose > 3) {
            self->step++;
        }
        return;
    case 2:
        // The PRG makes the sprite here: CreateSpriteObject with the images
        // at 0x060C656C, frames 0x060C6524, zPriority = Maria's - 2.
        self->animSet = 0x8010;
        self->palette = SAT_MARIA_FIREBALL_PAL;
        self->zPriority = g_Entities[0].zPriority - 2;
        self->pose = self->poseTimer = 0;
        SatMariaPlaySfx(0x728); // 0x060B954C
        // Flags at 0x060B9584/0x060B95A4: the straight fireball keeps its place
        // in the room when the camera scrolls (FLAG_POS_CAMERA_LOCKED, the
        // loop in src/dra/5087C.c). The diagonal one (0x00100000) has no
        // camera lock in the PRG, so it moves with the screen.
        if (v == 3) {
            self->velocityX = self->facingLeft ? -0x27991 : 0x27991;
            self->velocityY = 0x27991;
            self->flags = FLAG_UNK_100000;
        } else {
            self->velocityX = self->facingLeft ? -0x38000 : 0x38000;
            self->velocityY = 0;
            self->flags = FLAG_POS_CAMERA_LOCKED | FLAG_UNK_100000;
        }
        SatMariaFireballOffset(self, pl, v);
        self->step++;
        return;
    case 3:
        // 0x060B9610-0x060B961E: the PRG sets the 6x4 box in flight
        self->hitboxWidth = 6;
        self->hitboxHeight = 4;
        self->step++;
        /* fallthrough */
    default:
        if (self->hitFlags) {
            DestroyEntity(self);
            return;
        }
        self->posX.val += self->velocityX;
        self->posY.val += self->velocityY;
        // Anims 0x060C7AB8 (poses 1-4) and 0x060C7ACC (diagonal, 5-8).
        SatMariaFireballAnimate(self, v == 3 ? 0x060C7ACC : 0x060C7AB8);
        return;
    }
}

/* Knife (blueprint 43, child 0x26, func_060B626C; PS1 RicEntitySubwpnKnife).
 * The factory throws 3 knives 4 frames apart; params 0-2 put them 3 px
 * apart. A knife starts 32 px in front of Maria and flies 10 px a frame.
 * The Saturn sprite is frame 0xC0 of the shared bank 0 (frames 0x0604501C,
 * image 71, 24x8): the knife item art. Its pixels are in each stage CHR,
 * not in MARIA.CHR or MAR_W.CHR, so the PC draws the same art from the PS1
 * VRAM (tpage 0x1C, CLUT 0x1AB, as the RIC and DRA knives). */
static void SatMariaKnifeUpdate(Entity* self) {
    static s32 s_Spread; // 0x060D2A7C
    Collider col;
    Primitive* prim;
    s16 angle[4], xs[4], ys[4];
    s32 i, x, y, dx, xCol;

    xCol = self->velocityX > 0 ? 8 : (self->velocityX < 0 ? -8 : 0);
    switch (self->step) {
    case 0:
        self->primIndex = g_api.AllocPrimitives(PRIM_GT4, 2);
        if (self->primIndex == -1) {
            DestroyEntity(self);
            return;
        }
        self->flags = FLAG_POS_CAMERA_LOCKED | FLAG_HAS_PRIMS; // 0x08800000
        self->ext.subweapon.subweaponId = 1; // the dagger, PRG +0xAC
        SatMariaSetSubweaponParams(self, 1);
        self->hitboxWidth = 4;
        self->hitboxHeight = 2;
        self->hitboxOffX = 4;
        self->hitboxOffY = 0;
        self->posX.i.hi += self->facingLeft ? -32 : 32;
        if (self->params & 0xFF00) {
            self->posY.i.hi +=
                SaturnMariaReadS16(SAT_PRG(0x060C79BC) + (s_Spread++ & 7) * 2);
        } else {
            self->posY.i.hi += 3 * (self->params & 0xFF) - 3;
        }
        prim = &g_PrimBuf[self->primIndex];
        prim->tpage = 0x1C;
        prim->clut = 0x1AB;
        prim->u0 = prim->u1 = 0x18;
        prim->v0 = prim->v2 = 0x18;
        prim->u2 = prim->u3 = 0x20;
        prim->v1 = prim->v3 = 0;
        prim->priority = PLAYER.zPriority + 2;
        prim->drawMode = DRAW_HIDE | DRAW_UNK02;
        prim = prim->next;
        prim->type = PRIM_LINE_G2;
        prim->priority = PLAYER.zPriority + 2;
        prim->drawMode =
            DRAW_TPAGE2 | DRAW_TPAGE | DRAW_HIDE | DRAW_UNK02 | DRAW_TRANSP;
        prim->r0 = 0x7F;
        prim->g0 = 0x3F;
        prim->b0 = 0;
        self->velocityX = self->facingLeft ? -0xA0000 : 0xA0000;
        SatMariaPlaySfx(0x60C); // SFX_WEAPON_SWISH_C
        self->step++;
        return;
    case 1:
        self->ext.subweapon.timer++;
        if (self->hitFlags == 1) {
            self->ext.subweapon.timer = 4;
            self->step = 3;
            self->hitboxState = 0;
            return;
        }
        for (i = 0; i < 10; i++) {
            self->posX.i.hi += xCol > 0 ? 1 : (xCol < 0 ? -1 : 0);
            g_api.CheckCollision(
                self->posX.i.hi + xCol, self->posY.i.hi, &col, 0);
            if (self->hitFlags == 2 || (col.effects & EFFECT_BLOCK)) {
                // 0x060B64E2. ponytail: the PRG also spawns the spark
                // FACTORY(42, 2) here; blueprint 42 is not ported.
                self->ext.subweapon.timer = 64;
                self->velocityX = -(self->velocityX >> 3);
                self->velocityY = FIX(-2.5);
                self->hitboxState = 0;
                g_PrimBuf[self->primIndex].next->drawMode |= DRAW_HIDE;
                SatMariaPlaySfx(0x6A4); // SFX_UI_SUBWEAPON_TINK
                self->step++;
                return;
            }
        }
        x = self->posX.i.hi;
        y = self->posY.i.hi;
        dx = self->facingLeft ? -12 : 12;
        prim = &g_PrimBuf[self->primIndex];
        prim->x0 = prim->x2 = x - dx;
        prim->x1 = prim->x3 = x + dx;
        prim->y0 = prim->y1 = y - 4;
        prim->y2 = prim->y3 = y + 4;
        prim->drawMode &= ~DRAW_HIDE;
        // The trail (0x060B654E): a line from 8 px behind the knife.
        prim = prim->next;
        prim->x0 = x - (self->facingLeft ? -8 : 8);
        prim->x1 = x - dx * (self->ext.subweapon.timer >> 1);
        prim->y0 = prim->y1 = y - 2;
        prim->drawMode &= ~DRAW_HIDE;
        return;
    case 2:
        // 0x060B65AA: it falls back spinning and blinks out.
        if (--self->ext.subweapon.timer == 0) {
            DestroyEntity(self);
            return;
        }
        self->posX.val += self->velocityX;
        self->posY.val += self->velocityY;
        self->velocityY += FIX(0.125);
        self->rotate += self->facingLeft ? 0x80 : -0x80;
        prim = &g_PrimBuf[self->primIndex];
        angle[0] = 0x800 - 0xD2;
        angle[1] = 0xD2;
        angle[2] = 0x800 + 0xD2;
        angle[3] = -0xD2;
        if (self->facingLeft) {
            angle[0] = 0xD2;
            angle[1] = 0x800 - 0xD2;
            angle[2] = -0xD2;
            angle[3] = 0x800 + 0xD2;
        }
        x = self->posX.i.hi;
        y = self->posY.i.hi;
        for (i = 0; i < 4; i++) {
            s16 a = angle[i] + self->rotate;
            xs[i] = x + (s16)((rcos(a) * 0xCA0) >> 0x14);
            ys[i] = y + (s16)((rsin(a) * 0xCA0) >> 0x14);
        }
        prim->x0 = xs[0];
        prim->y0 = ys[0];
        prim->x1 = xs[1];
        prim->y1 = ys[1];
        prim->x2 = xs[2];
        prim->y2 = ys[2];
        prim->x3 = xs[3];
        prim->y3 = ys[3];
        // drawFlags 0x80 at timer 32: the PRG blinks it.
        if (self->ext.subweapon.timer <= 32 && (self->ext.subweapon.timer & 2)) {
            prim->drawMode |= DRAW_HIDE;
        } else {
            prim->drawMode &= ~DRAW_HIDE;
        }
        return;
    case 3:
        // 0x060B6632: after a hit it stays 4 more frames.
        if (--self->ext.subweapon.timer < 0) {
            DestroyEntity(self);
        }
        return;
    }
}

/* Holy Water (blueprint 6, child 7, func_060B8B24; PS1 RicEntitySubwpnHolyWater).
 * The PRG throws a short lob with gravity, breaks on the floor or an enemy,
 * waits 10 frames, then runs along the floor for 80 frames and drops a flame
 * every 4 frames. The flask sprite is Maria's own (MAR_W.CHR image 19, frame
 * 0x060C5A18[29], palette 0x060C5AF4): draw slot 15, CLUT 0x11F. */
#define SAT_MARIA_FLASK_DRAW 15
#define SAT_MARIA_FLASK_PAL 0x811F
static s32 s_SatMariaFlaskFrame;

/* func_060B89F0 = RicCheckHolyWaterCollision (src/ric/pl_subweapon_holywater.c). */
static s32 SatMariaHolyWaterFloor(Entity* self, s16 baseY) {
    const u32 full = EFFECT_UNK_8000 | EFFECT_UNK_4000 | EFFECT_UNK_2000 |
                     EFFECT_UNK_1000 | EFFECT_UNK_0800 | EFFECT_SOLID;
    const u32 no800 = full & ~EFFECT_UNK_0800;
    const u32 set1 = EFFECT_UNK_8000 | EFFECT_UNK_0800 | EFFECT_SOLID;
    const u32 set2 = EFFECT_UNK_8000 | EFFECT_SOLID;
    Collider res1, res2;
    s16 x = self->posX.i.hi;
    s16 y = self->posY.i.hi + baseY;
    s16 newY;
    s32 eff;

    g_api.CheckCollision(x, y, &res1, 0);
    eff = res1.effects & full;
    g_api.CheckCollision(x, y - 1 + res1.unk18, &res2, 0);
    newY = baseY + self->posY.i.hi + res1.unk18;
    if ((eff & set1) == EFFECT_SOLID || (eff & set1) == (EFFECT_UNK_0800 | EFFECT_SOLID)) {
        eff = res2.effects & no800;
        if (!(eff & EFFECT_SOLID)) {
            self->posY.i.hi = newY;
            return 1;
        }
        if ((res2.effects & set2) == set2) {
            self->posY.i.hi = newY - 1 + res2.unk18;
            return eff;
        }
        return 0;
    }
    if ((eff & set2) == set2) {
        self->posY.i.hi = newY;
        return eff & no800;
    }
    return 0;
}

/* The PRG wall test (0x060B8C84): 4 px ahead, 7 px up; a wall pushes it out. */
static s32 SatMariaHolyWaterWall(Entity* self) {
    Collider col;

    if (!self->velocityX) {
        return 0;
    }
    g_api.CheckCollision(self->posX.i.hi + (self->velocityX > 0 ? 4 : -4),
                         self->posY.i.hi - 7, &col, 0);
    if (col.effects & EFFECT_SIDE) {
        self->posX.i.hi += self->velocityX > 0 ? col.unk14 : col.unk1C;
        self->posX.i.lo = 0;
        return 2;
    }
    return 0;
}

static void SatMariaHolyWaterFlameUpdate(Entity* self);
static Entity* SatMariaFreeSlot(s32 kind);

/* FACTORY(7, index) (0x060B8DCC): one flame, no delay, origin 0 = at the
 * flask. The PS1 factory gives the child params = index << 8. */
static void SatMariaHolyWaterFlame(Entity* self) {
    Entity* e = SatMariaFreeSlot(1);

    if (e) {
        e->pfnUpdate = SatMariaHolyWaterFlameUpdate;
        e->params = (self->ext.holywater.unk82 & 0xFF) << 8;
        e->posX.val = self->posX.val;
        e->posY.val = self->posY.val;
        e->facingLeft = self->facingLeft;
    }
    self->ext.holywater.unk82++;
}

static void SatMariaHolyWaterUpdate(Entity* self) {
    s32 col = 0;
    s32 v;

    if (self->step > 2) {
        self->posY.i.hi += 5;
    }
    switch (self->step) {
    case 0:
        self->flags = FLAG_POS_CAMERA_LOCKED;
        self->animSet = 0x8010;
        self->animCurFrame = s_SatMariaFlaskFrame;
        self->unk5A = SAT_MARIA_FLASK_DRAW;
        self->palette = SAT_MARIA_FLASK_PAL;
        self->zPriority = PLAYER.zPriority + 2;
        self->posX.i.hi += self->facingLeft ? -16 : 16;
        self->posY.i.hi -= 16;
        // 0x060B8C00: Saturn rsin/rcos use the PS1 scale (4096 = 1.0).
        self->ext.holywater.angle = (rand() & 0xFF) + 0xD80;
        if (self->facingLeft) {
            self->ext.holywater.angle += 0xFC00;
        }
        self->velocityX = rcos(self->ext.holywater.angle) * 28;
        self->velocityY = rsin(self->ext.holywater.angle) * 28;
        self->ext.holywater.subweaponId = 3;
        SatMariaSetSubweaponParams(self, 3);
        self->hitboxWidth = 5;
        self->hitboxHeight = 4;
        self->ext.holywater.unk80 = 0x200;
        self->step++;
        break;
    case 1:
        self->posY.val += self->velocityY;
        self->velocityY += 0x2B00;
        col = SatMariaHolyWaterFloor(self, 0);
        self->posX.val += self->velocityX;
        col |= SatMariaHolyWaterWall(self);
        if (col & 2) {
            self->velocityX = -self->velocityX;
            col = 1;
        }
        if ((col & 1) || self->hitFlags) {
            // ponytail: the glass shards, blueprint 40 (child 0x23), are not
            // ported; the flames below carry the attack.
            SatMariaPlaySfx(0x68A);
            self->animSet = 0;
            self->animCurFrame = 0;
            self->hitboxState = 0;
            self->ext.holywater.timer = 10;
            self->step = 2;
        }
        break;
    case 2:
        // 0x060B8D8C: unlike the PS1 RIC it waits 10 frames and keeps velX.
        if (--self->ext.holywater.timer == 0) {
            self->ext.holywater.timer = 80;
            self->step++;
        }
        break;
    case 3:
        if (!(self->ext.holywater.timer & 3)) {
            SatMariaHolyWaterFlame(self);
            self->velocityX -= self->velocityX >> 5;
        }
        col = SatMariaHolyWaterFloor(self, 6);
        v = self->velocityX;
        if ((v < 0 && (col & 0xF000) == 0xC000) ||
            (v > 0 && (col & 0xF000) == 0x8000)) {
            v = v * 10 / 16;
        }
        if ((v < 0 && (col & 0xF000) == 0xD000) ||
            (v > 0 && (col & 0xF000) == 0x9000)) {
            v = v * 13 / 16;
        }
        self->posX.val += v;
        SatMariaHolyWaterWall(self);
        if (!(col & 1)) {
            self->velocityX >>= 1;
            self->step++;
        }
        break;
    case 4:
        if (!(self->ext.holywater.timer & 3)) {
            SatMariaHolyWaterFlame(self);
        }
        self->velocityY += 0x2B00;
        if (self->velocityY > FIX(4)) {
            self->velocityY = FIX(4);
        }
        self->posY.val += self->velocityY;
        col = SatMariaHolyWaterFloor(self, 0);
        self->posX.val += self->velocityX;
        SatMariaHolyWaterWall(self);
        if (col & 1) {
            self->velocityX <<= 1;
            self->step--;
        }
        break;
    }
    if (self->step > 2) {
        if (--self->ext.holywater.timer < 0) {
            DestroyEntity(self);
            return;
        }
        if (self->ext.holywater.timer == 2) {
            self->step = 5;
        }
        self->posY.i.hi -= 5;
        self->hitboxState = 0;
    }
    // ponytail: the PRG also sets Saturn g_Player timer +0x3CE = 2 here
    // (PS1 PL_T_3); nothing on the PC bridge reads it.
}

/* Holy Water flame (blueprint 7, child 8, func_060B9048; PS1
 * RicEntitySubwpnHolyWaterFlame). Same steps and timing as the PS1 one; the
 * PRG box is 5 px wide (PS1 4). The PRG draws one distorted sprite; the PC
 * draws the PS1 flame from the DRA VRAM (tpage 0x1A, CLUT 0x1B0) in 4 GT4. */
static void SatMariaHolyWaterFlameUpdate(Entity* self) {
    static const u8 tex[] = {28, 0, 28, 16, 28, 32, 28, 48,
                             60, 0, 60, 16, 60, 32, 60, 48};
    Primitive* prim;
    s16 xs[5], ys[5], angle, height;
    s32 i, variant = self->params >> 8;
    u8 texX = tex[(g_GameTimer & 7) * 2];
    u8 texY = tex[(g_GameTimer & 7) * 2 + 1];
    u8 r, g, b;

    switch (self->step) {
    case 0:
        r = (rand() & 0x3F) + 0x2F;
        g = (rand() & 0x3F) + 0x6F;
        b = (rand() & 0x7F) + 0x6F;
        self->primIndex = g_api.AllocPrimitives(PRIM_GT4, 4);
        if (self->primIndex == -1) {
            DestroyEntity(self);
            return;
        }
        for (prim = &g_PrimBuf[self->primIndex], i = 0; prim; prim = prim->next, i++) {
            prim->r0 = prim->r1 = prim->r2 = prim->r3 = r;
            prim->g0 = prim->g1 = prim->g2 = prim->g3 = g;
            prim->b0 = prim->b1 = prim->b2 = prim->b3 = b;
            if (i == 0) {
                prim->r0 = prim->r1 = prim->g0 = prim->g1 = prim->b0 = prim->b1 = 0;
            }
            prim->clut = PAL_UNK_1B0;
            prim->tpage = 0x1A;
            prim->priority = PLAYER.zPriority + 2;
            prim->drawMode = DRAW_UNK_40 | DRAW_TPAGE2 | DRAW_TPAGE | DRAW_HIDE |
                             DRAW_COLORS | DRAW_UNK02 | DRAW_TRANSP;
        }
        self->flags = FLAG_POS_CAMERA_LOCKED | FLAG_HAS_PRIMS;
        self->ext.holywater.timer = 1;
        self->step++;
        return;
    case 1:
        if (--self->ext.holywater.timer == 0) {
            self->ext.holywater.subweaponId = 11;
            SatMariaSetSubweaponParams(self, 11);
            self->ext.holywater.hitboxState = self->hitboxState;
            self->hitboxWidth = 5;
            // ponytail: the embers, FACTORY(4, 3) at y - 10 (child 5), are
            // not ported.
            self->ext.holywater.timer = 80;
            self->ext.holywater.unk80 = (rand() & 0xF) + 0x12;
            self->ext.holywater.angle = rand() & 0xFFF;
            self->step++;
        }
        return;
    }
    angle = self->ext.holywater.angle;
    self->ext.holywater.angle += 0xC0;
    for (i = 0; i < 4; i++) {
        xs[i] = self->posX.i.hi + (rsin(angle + i * 0x400) >> 10);
    }
    xs[4] = self->posX.i.hi;
    xs[0] = self->posX.i.hi + (self->facingLeft ? 1 : -1);
    angle = (self->ext.holywater.timer - 16) * 64 + 0xC00;
    height = (rsin(angle) >> 8) + self->ext.holywater.unk80;
    height = height * 3 >> 1;
    ys[0] = self->posY.i.hi - height;
    ys[4] = self->posY.i.hi;
    ys[2] = (ys[0] + ys[4]) / 2;
    ys[1] = (ys[0] + ys[2]) / 2;
    ys[3] = (ys[2] + ys[4]) / 2;
    if (--self->ext.holywater.timer < 0) {
        DestroyEntity(self);
        return;
    }
    self->hitboxState = (self->ext.holywater.timer & 3) || self->ext.holywater.timer < 21
                            ? 0
                            : self->ext.holywater.hitboxState;
    for (prim = &g_PrimBuf[self->primIndex], i = 0; prim; prim = prim->next, i++) {
        if (self->ext.holywater.timer <= variant * 2 + 0x18) {
            if (prim->g0 >= 10) {
                prim->g0 -= 5;
            }
            if (prim->b0 >= 10) {
                prim->b0 -= 5;
            }
            if (prim->r0 >= 16) {
                prim->r0 -= 8;
            }
            prim->g1 = prim->g2 = prim->g3 = prim->g0;
            prim->r1 = prim->r2 = prim->r3 = prim->r0;
            prim->b1 = prim->b2 = prim->b3 = prim->b0;
        }
        prim->x0 = xs[i] - 8;
        prim->x1 = xs[i] + 8;
        prim->y0 = prim->y1 = ys[i];
        prim->x2 = xs[i + 1] - 8;
        prim->x3 = xs[i + 1] + 8;
        prim->y2 = prim->y3 = ys[i + 1];
        prim->drawMode &= ~DRAW_HIDE;
        prim->u0 = prim->u1 = texX + 0x80 - i * 7;
        prim->u2 = prim->u3 = texX + 0x80 - (i + 1) * 7;
        prim->v0 = prim->v2 = texY + 0x80;
        prim->v1 = prim->v3 = texY + 0x90;
        if (ys[4] - ys[0] < 7) {
            DestroyEntity(self);
            return;
        }
    }
    self->hitboxHeight = height >> 1;
    self->hitboxOffY = -height >> 1;
}

Entity* SatMariaCreateEntFactory(Entity* source, u32 factoryParams, s32 arg2);

/* Spells (cast steps 0x30-0x35, parser func_060BABE0). Their PRG fields
 * that the PC Entity has no name for live here. */
typedef struct {
    Entity* target; // Owl +0x8C
    s16 timer;      // +0x94: the summon sound, all spells
    s16 count;      // +0x80
    s16 life;       // Owl +0x7C
    s16 offX, offY; // Owl +0x84/+0x86: hover point from Maria
    s16 wait;       // Owl +0x88
    s16 targetId;   // Owl +0x90
    s16 angle;      // Owl +0x30, Dragon +0x1E
    s16 phase;      // Dragon +0x82
    s16 flip;       // Owl func_060BC23C counter
    s16 frame;      // the Saturn animCurFrame (+0x52)
    s16 hitboxState;
    Entity* leader;  // Dragon +0x88: the part in front
    s16 trail[5][3]; // Dragon +0x8C: x, y, angle of the last 5 frames
    s16 trailIdx;    // Dragon +0x62
} SatMariaSpell;
typedef char sat_maria_spell_size_check[
    (sizeof(SatMariaSpell) <= sizeof(((Entity*)0)->ext)) ? 1 : -1];
#define SPELL(e) ((SatMariaSpell*)&(e)->ext)

/* First PC frame of the owl (MAR_W.CHR resource 11) and turtle (9) art;
 * 0 = not installed (SatMariaInstallChr). Resource 9 is the water splash
 * under the turtle; the turtle itself is in Maria's own frames. Texture
 * slots 13 and 12, CLUTs 0x8115 and 0x8116 (the PSP Maria owl and turtle
 * ids). */
#define SAT_MARIA_OWL_DRAW 13
#define SAT_MARIA_OWL_PAL 0x8115
#define SAT_MARIA_TURTLE_DRAW 12
#define SAT_MARIA_TURTLE_PAL 0x8116
static s32 s_SatMariaOwlFrame0;
static s32 s_SatMariaTurtleFrame0;

/* The dragon head (MAR_W.CHR resource 12 image 3, 56x112) and body
 * (image 4, 48x40), palette bank 1 into CLUT 0x117. Each draw slot has
 * one VRAM area (g_PlayerDraw rect0) loaded per entity, so the head takes
 * the turtle slot (VRAM 0x221,0x181) and all body parts the owl slot
 * (0x231,0x181). */
#define SAT_MARIA_DRAGON_PAL 0x8117
static s32 s_SatMariaDragonFrame0; // head; the body is the next frame

static void SatMariaSpellFollow(Entity* self, SatMariaEntity* pl) {
    self->posX.val = pl->posX;
    self->posY.val = pl->posY;
    self->facingLeft = pl->facingLeft;
}

/* Every summon plays 0x5CF once, at a frame of its own (+0x94). */
static void SatMariaSpellChime(Entity* self, s32 frame) {
    if (++SPELL(self)->timer == frame) {
        SatMariaPlaySfx(0x5CF);
    }
}

/* Guardian Knuckle (blueprint 83, func_060BADA8, cast step 0x30). It
 * lives while Maria's anim is 0x060C3518. From pose 21 on, the punch
 * (combat 0x060C7B68: attack 50, 32x16 box 32 px in front) is live; Maria
 * dashes at pose 20 (func_060A9064). The fist is frame 0x060C7B3C[pose]
 * of the frames 0x060C6770 (16 = none), at Maria's position; the PC
 * draws it on the turtle draw slot (SatMariaInstallKnuckle). ponytail:
 * the 16 blue trail prims (func_060BAC78) are not drawn. */
#define SAT_MARIA_KNUCKLE_PAL 0x8118 // PAL_WPN_CAT of the PS1 Maria
static s32 s_SatMariaKnuckleFrame0;
static void SatMariaKnuckleUpdate(Entity* self) {
    SatMariaEntity* pl = SatMariaPlayer();
    s32 n;

    if (pl->anim != SAT_PRG(0x060C3518)) {
        DestroyEntity(self);
        return;
    }
    if (!self->step) {
        self->flags = FLAG_KEEP_ALIVE_OFFCAMERA | FLAG_POS_PLAYER_LOCKED |
                      FLAG_UNK_20000;
        self->animSet = 0x8010;
        self->unk5A = SAT_MARIA_TURTLE_DRAW;
        self->palette = SAT_MARIA_KNUCKLE_PAL;
        self->zPriority = PLAYER.zPriority + 2;
        self->step++;
    }
    if (self->step == 1 && pl->pose > 20) {
        SatMariaSetCombat(self, SAT_KNUCKLE_COMBAT);
        self->step++;
    }
    SatMariaSpellFollow(self, pl);
    n = pl->pose < 0x24 ? SAT_PRG(0x060C7B3C)[pl->pose] : 16;
    self->animCurFrame =
        s_SatMariaKnuckleFrame0 && n < 16 ? s_SatMariaKnuckleFrame0 + n : 0;
}

/* Turtle Healing (blueprint 84, func_060BAFF0, cast step 0x31). When
 * Maria's anim turns 0x060C31E8 it heals a quarter of the max HP, once.
 * It ends when her anim is neither 0x060C31AC nor 0x060C31E8; then the
 * PRG makes blueprint 33 (0x060AEB18). Blueprint 88 (0x060AE3C0, params
 * 2) is the turtle outline. The turtle frame is 0x060C7B78[Maria's pose]
 * of the frames 0x060C68E8. ponytail: the 2 water prims are not drawn. */
static void SatMariaTurtleUpdate(Entity* self) {
    SatMariaEntity* pl = SatMariaPlayer();
    s32 hp;

    if (pl->anim != SAT_PRG(0x060C31AC) && pl->anim != SAT_PRG(0x060C31E8)) {
        SatMariaCreateEntFactory(self, 0x00580021, 0);
        DestroyEntity(self);
        return;
    }
    SatMariaSpellChime(self, 56);
    switch (self->step) {
    case 0:
        self->flags = FLAG_KEEP_ALIVE_OFFCAMERA | FLAG_POS_PLAYER_LOCKED |
                      FLAG_UNK_20000;
        self->animSet = 0x8010;
        self->unk5A = SAT_MARIA_TURTLE_DRAW;
        self->palette = SAT_MARIA_TURTLE_PAL;
        self->zPriority = PLAYER.zPriority + 4;
        SatMariaCreateEntFactory(self, 0x00020058, 0);
        self->step++;
        /* fallthrough */
    case 1:
        if (pl->anim == SAT_PRG(0x060C31E8)) {
            hp = g_Status.hp + g_Status.hpMax / 4;
            g_Status.hp = hp > g_Status.hpMax ? g_Status.hpMax : hp;
            SatMariaPlaySfx(0x72F);
            self->step++;
        }
        break;
    case 2:
        if (++SPELL(self)->count > 15) {
            self->step++;
        }
        break;
    default:
        if (pl->pose == 26 && SPELL(self)->count) {
            SPELL(self)->count--;
        }
        break;
    }
    SatMariaSpellFollow(self, pl);
    SPELL(self)->frame = SAT_PRG(0x060C7B78)[pl->pose];
    self->animCurFrame =
        s_SatMariaTurtleFrame0 && self->step > 1 && SPELL(self)->frame < 10
            ? s_SatMariaTurtleFrame0 + SPELL(self)->frame
            : 0;
}

/* Flameburst shot (blueprint 89, func_060BB334). 10 px a frame at a random
 * angle of 0x200 around Maria's front, 14 frames (anim 0x060C7B98), combat
 * 0x060C7BB8 (attack 20, 16x16, fire); params 1 (one cast in 32) doubles
 * the attack. The PRG sprite is fire art of the common bank (0x060474A0),
 * not in MARIA.PRG; the PC draws the PS1 flame of the Holy Water. */
static void SatMariaFlameShotUpdate(Entity* self) {
    static const u8 tex[] = {28, 0, 28, 16, 28, 32, 28, 48,
                             60, 0, 60, 16, 60, 32, 60, 48};
    Primitive* prim;
    s16 x, y, angle;
    s32 k;

    if (!self->step) {
        self->primIndex = g_api.AllocPrimitives(PRIM_GT4, 1);
        if (self->primIndex == -1) {
            DestroyEntity(self);
            return;
        }
        prim = &g_PrimBuf[self->primIndex];
        prim->r0 = prim->r1 = prim->r2 = prim->r3 = 0x80;
        prim->g0 = prim->g1 = prim->g2 = prim->g3 = 0x80;
        prim->b0 = prim->b1 = prim->b2 = prim->b3 = 0x80;
        prim->clut = PAL_UNK_1B0;
        prim->tpage = 0x1A;
        prim->priority = PLAYER.zPriority + 2;
        prim->drawMode = DRAW_UNK_40 | DRAW_TPAGE2 | DRAW_TPAGE | DRAW_HIDE |
                         DRAW_COLORS | DRAW_UNK02 | DRAW_TRANSP;
        self->flags = FLAG_KEEP_ALIVE_OFFCAMERA | FLAG_POS_CAMERA_LOCKED |
                      FLAG_HAS_PRIMS;
        angle = (self->facingLeft ? 0x700 : 0xF00) + (rand() & 0x1FF);
        self->velocityX = rcos(angle) * 160;
        self->velocityY = -rsin(angle) * 128;
        self->posX.val += self->velocityX * 2;
        self->posY.val += self->velocityY * 2;
        SatMariaSetCombat(self, SAT_FLAME_COMBAT);
        if (self->params) {
            self->attack *= 2;
        }
        self->step++;
    }
    self->posX.val += self->velocityX;
    self->posY.val += self->velocityY;
    if (++self->poseTimer > 14) {
        DestroyEntity(self);
        return;
    }
    prim = &g_PrimBuf[self->primIndex];
    x = self->posX.i.hi;
    y = self->posY.i.hi;
    k = (g_GameTimer + self->poseTimer) & 7;
    prim->x0 = prim->x2 = x - 8;
    prim->x1 = prim->x3 = x + 8;
    prim->y0 = prim->y1 = y - 8;
    prim->y2 = prim->y3 = y + 8;
    prim->u0 = prim->u2 = tex[k * 2] + 0x80;
    prim->u1 = prim->u3 = tex[k * 2] + 0x80 + 16;
    prim->v0 = prim->v1 = tex[k * 2 + 1] + 0x80;
    prim->v2 = prim->v3 = tex[k * 2 + 1] + 0x90;
    prim->drawMode &= ~DRAW_HIDE;
}

/* Charged shots: blueprints 93-95, the level 1-3 of the hold-square charge.
 * func_060A9990 casts bp = level + 92 on release (MP 10/30/60).
 * PRG children: 93 = 0x060B9B88 (child 82), 94 = 0x060B9D88 (child 83),
 * 95 = 0x060B96C0 (child 84). Shared start: aim index from Maria's anim
 * (as the fireball), the fireball offset table 0x060C7AA8, Maria's facing.
 * Art of 93/94: resource 0x060C6D74 (images 0x060C5CF8, MAR_W.CHR 0),
 * frames 0x060C5A18; the high byte of a part's flags is its palette bank
 * (SatMariaInstallShots). 95 keeps a fireball frame.
 */
#define SAT_MARIA_CHARGED_SPEED 0x44000
#define SAT_MARIA_CHARGED_DRAW 14
#define SAT_MARIA_SHOT_PAL 0x8119 // bank 0; 0x811A bank 1, 0x811B bank 3
static s32 s_SatMariaShotFrame0;

static void SatMariaChargedShotStart(Entity* self, u32 combat, u16 sfx) {
    SatMariaEntity* pl = SatMariaPlayer();
    u8* anim = pl->anim;
    s32 v;

    if (anim == SAT_PRG(0x060C3760)) {
        v = 0;
    } else if (anim == SAT_PRG(0x060C30B0)) {
        v = 1;
    } else if (anim == SAT_PRG(0x060C30EC)) {
        v = 2;
    } else {
        v = 3;
    }
    SatMariaSetCombat(self, combat);
    self->facingLeft = pl->facingLeft;
    SatMariaFireballOffset(self, pl, v);
    self->animSet = 0x8010;
    self->unk5A = SAT_MARIA_CHARGED_DRAW;
    self->palette = SAT_MARIA_FIREBALL_PAL;
    self->zPriority = g_Entities[0].zPriority - 2;
    self->pose = self->poseTimer = 0;
    if (sfx) {
        SatMariaPlaySfx(sfx);
    }
}

/* Blueprint 93, child 82 (func_060B9B88). Level 1. Straight shot, combat
 * 0x060C7AE0 (attack 30, 4x8), flags 0x08000000 (camera lock only), sfx 0x722.
 * It dies on hit. Frames 1-8 of 0x060C5A18 in turn (+0x52), from scale 0x40;
 * then scaleX (+0x20) and scaleY (+0x22) grow 16 a frame up to 0x180/0x100. */
static void SatMariaChargedShot1Update(Entity* self) {
    if (!self->step) {
        SatMariaChargedShotStart(self, SAT_CHARGED1_COMBAT, 0x722);
        self->velocityX = self->facingLeft ? -SAT_MARIA_CHARGED_SPEED : SAT_MARIA_CHARGED_SPEED;
        self->velocityY = 0;
        self->flags = FLAG_POS_CAMERA_LOCKED;
        // The art faces left: the PRG sets facing = !Maria's (0x060B9C7C).
        self->facingLeft ^= 1;
        self->palette = SAT_MARIA_SHOT_PAL;
        self->drawFlags = ENTITY_SCALEX | ENTITY_SCALEY;
        self->scaleX = self->scaleY = 0x40;
        self->pose = 1;
        self->step++;
    } else {
        if (self->hitFlags) {
            DestroyEntity(self);
            return;
        }
        self->posX.val += self->velocityX;
        self->posY.val += self->velocityY;
        self->scaleX = self->scaleX + 16 > 0x180 ? 0x180 : self->scaleX + 16;
        self->scaleY = self->scaleY + 16 > 0x100 ? 0x100 : self->scaleY + 16;
    }
    self->animCurFrame = s_SatMariaShotFrame0 ? s_SatMariaShotFrame0 + self->pose : 0;
    if (++self->pose > 8) {
        self->pose = 1;
    }
}

/* Blueprint 94, child 83 (func_060B9D88). Level 2. Straight shot, combat
 * 0x060C7AF0 (attack 40, 9x9), flags 0x08100000, sfx 0x723. The PRG never reads
 * the hit flags: the shot pierces. ponytail: no afterimage trail (the PRG
 * copies itself with params != 0; those copies have no hitbox). Off-screen
 * culling is left to the engine, as the PRG leaves it. */
static void SatMariaChargedShot2Update(Entity* self) {
    if (!self->step) {
        SatMariaChargedShotStart(self, SAT_CHARGED2_COMBAT, 0x723);
        self->velocityX = self->facingLeft ? -SAT_MARIA_CHARGED_SPEED : SAT_MARIA_CHARGED_SPEED;
        self->velocityY = 0;
        self->flags = FLAG_POS_CAMERA_LOCKED | FLAG_UNK_100000;
        self->step++;
        return;
    }
    self->posX.val += self->velocityX;
    self->posY.val += self->velocityY;
    // Anim 0x060C7B10: frames 9-12 (bank 1) with frame 16 (bank 3) between.
    SatMariaPrgAnimate(self, 0x060C7B10, s_SatMariaShotFrame0);
    self->palette = SAT_MARIA_SHOT_PAL +
                    (self->animCurFrame == s_SatMariaShotFrame0 + 16 ? 2 : 1);
}

/* Blueprint 95, child 84 (func_060B96C0). Level 3. It is a beam, not a shot:
 * no velocity. Its hitbox runs from Maria's hand to the screen edge, with
 * half-width = posX / 2 (facing left) or (320 - posX) / 2 (facing right), and
 * offX = that width. Combat 0x060C7B00 (attack 45). It lives 4 ticks of 4
 * frames (poseTimer, PRG +0x7D). It dies at spawn when posX > 319. The PRG
 * beam drawing (prims) and its spawns (blueprint 96, sfx 0x724) are not ported.
 * ponytail: drawn as one fireball frame at the hand; the beam is only the hitbox. */
static void SatMariaChargedShot3Update(Entity* self) {
    s32 w;

    if (!self->step) {
        SatMariaChargedShotStart(self, SAT_CHARGED3_COMBAT, 0);
        self->unk5A = 0; // this shot uses the same texture coordinates as the fireball
        if (self->posX.i.hi > 319) {
            DestroyEntity(self);
            return;
        }
        w = self->facingLeft ? (self->posX.i.hi >> 1) : ((320 - self->posX.i.hi) >> 1);
        self->hitboxWidth = w;
        self->hitboxOffX = w;
        self->poseTimer = 4;
        self->step++;
        return;
    }
    if (!(g_GameTimer & 3) && --self->poseTimer <= 0) {
        DestroyEntity(self);
        return;
    }
    SatMariaFireballAnimate(self, 0x060C7AB8);
}

/* Flameburst (blueprint 85, func_060BB4AC, cast step 0x32). Maria's anims
 * 0x060C33D8 (raise), 0x060C3438 (charge), 0x060C34D4 (burst); while the
 * burst anim runs it makes one shot (blueprint 89) a frame, 22 px in front
 * of her. ponytail: the charge flame sprite (frames 0x060C6A1C,
 * MAR_W.CHR resource 10) and the screen tint (0x060277D8) are not
 * ported. */
static void SatMariaFlameburstUpdate(Entity* self) {
    SatMariaEntity* pl = SatMariaPlayer();
    Entity* e;

    if (pl->anim != SAT_PRG(0x060C33D8) && pl->anim != SAT_PRG(0x060C3438) &&
        pl->anim != SAT_PRG(0x060C34D4)) {
        DestroyEntity(self);
        return;
    }
    SatMariaSpellChime(self, 104);
    SatMariaSpellFollow(self, pl);
    switch (self->step) {
    case 0:
        self->flags = FLAG_KEEP_ALIVE_OFFCAMERA | FLAG_POS_PLAYER_LOCKED |
                      FLAG_UNK_20000;
        SPELL(self)->count = (rand() & 31) == 0;
        self->step++;
        /* fallthrough */
    case 1:
        if (pl->anim == SAT_PRG(0x060C3438)) {
            SatMariaPlaySfx(0x72A);
            self->step++;
        } else if (pl->pose == 15 && pl->poseTimer == 1) {
            SatMariaCreateEntFactory(self, 0x00010058, 0);
        }
        return;
    case 2:
        if (pl->anim == SAT_PRG(0x060C34D4)) {
            SatMariaPlaySfx(0x72B);
            self->step++;
        }
        break;
    }
    if (pl->anim == SAT_PRG(0x060C34D4)) {
        e = SatMariaCreateEntFactory(self, (SPELL(self)->count << 16) | 89, 0);
        if (e && e->pfnUpdate == SatMariaFlameShotUpdate) {
            e->posX.i.hi += pl->facingLeft ? -22 : 22;
            e->posY.i.hi += 3;
        }
    }
}

/* func_060BC024: the next enemy for a summon to chase. The PRG marks the
 * one it gives (flag 0x80000) and prefers an unmarked one ahead of the
 * summon. ponytail: no mark on PC (that bit is a PC flag too): the first
 * enemy ahead, else the last one on screen. */
static Entity* SatMariaSpellTarget(Entity* self) {
    Entity* e;
    Entity* last = NULL;
    s32 dir = self->facingLeft ? 1 : -1;

    for (e = &g_Entities[0x40]; e < &g_Entities[0xC0]; e++) {
        if (!e->entityId || !e->hitboxState || e->posX.i.hi < -16 ||
            e->posX.i.hi > 336 || e->posY.i.hi > 240 || e->posY.i.hi < 0 ||
            e->hitPoints > 0x6FFF) {
            continue;
        }
        if ((e->posX.i.hi - self->posX.i.hi) * dir > 0) {
            return e;
        }
        last = e;
    }
    return last;
}

/* The point a summon aims at: the target's hitbox. */
static void SatMariaSpellAim(Entity* t, s16* x, s16* y) {
    *x = t->posX.i.hi + (t->facingLeft ? -t->hitboxOffX : t->hitboxOffX);
    *y = t->posY.i.hi + t->hitboxOffY;
}

/* func_060BC0F4: steer to the hover point (Maria + offX/offY). Returns 1
 * while far, 2 when there, 0 when there on one axis only. */
static s32 SatMariaOwlSteer(Entity* self) {
    SatMariaSpell* s = SPELL(self);
    s32 dx = (s16)(PLAYER.posX.i.hi + s->offX - self->posX.i.hi);
    s32 dy = (s16)(PLAYER.posY.i.hi + s->offY - self->posY.i.hi);
    s32 d2 = dx * dx + dy * dy, speed, vx, vy, r = 1;

    s->angle = ratan2(-dy, dx);
    if (d2 > 3600) {
        speed = 40;
    } else if (d2 > 400) {
        speed = 16;
    } else if (d2 > 100) {
        speed = 10;
    } else {
        r = 0;
        if (dx > 2) {
            self->velocityX = 0x4000;
        } else if (dx >= -2) {
            r = 1;
        } else {
            self->velocityX = -0x4000;
        }
        if (dy > 2) {
            self->velocityY = 0x4000;
        } else if (dy >= -2) {
            r++;
        } else {
            self->velocityY = -0x4000;
        }
        return r == 2 ? 2 : 0;
    }
    vx = rcos(s->angle) * speed;
    vy = -rsin(s->angle) * speed;
    if (self->velocityX > vx) {
        self->velocityX -= 0x1000;
    } else if (self->velocityX < vx) {
        self->velocityX += 0x1000;
    }
    if (self->velocityY > vy) {
        self->velocityY -= 0x1000;
    } else if (self->velocityY < vy) {
        self->velocityY += 0x1000;
    }
    return r;
}

/* Saturn animation {u16 duration, u16 frame} at self->anim (a PRG
 * address); duration 0 loops. Sets the Saturn frame and the PC one. */
static void SatMariaSpellAnimate(Entity* self, s32 frame0) {
    const u8* a = (const u8*)self->anim + self->pose * 4;

    if (!SaturnMariaReadU16(a)) {
        self->pose = 0;
        a = (const u8*)self->anim;
    }
    SPELL(self)->frame = SaturnMariaReadU16(a + 2);
    self->animCurFrame = frame0 ? frame0 + SPELL(self)->frame : 0;
    if (++self->poseTimer >= SaturnMariaReadU16(a)) {
        self->poseTimer = 0;
        self->pose++;
    }
}

/* Owl Summon (blueprint 87, func_060BC320, cast step 0x34). Up to two
 * owls (the parser counts them). The owl rises over Maria, hovers by her
 * (and sits on her shoulder while she stands), and now and then dives at
 * an enemy (state 5: combat 0x060C7CF0, attack 30, an 8x8 box) and flies
 * off screen. After 2000 frames it slows down and fades.
 * ponytail: no feather trail (blueprint 92) nor sparkle (blueprint 91);
 * Unk_060AA754/784 (0x800) are not known; no fade, it just goes. */
static void SatMariaOwlUpdate(Entity* self) {
    static u16 s_OwlCount; // 0x060C7D00
    SatMariaEntity* pl = SatMariaPlayer();
    SatMariaSpell* s = SPELL(self);
    s32 res, standing, vx, vy, n = 0;
    s16 ax, ay, d;
    Entity* t;

    standing = pl->step == 0 && pl->step_s == 1;
    SatMariaSpellChime(self, 88);
    switch (self->step) {
    case 0:
        s->count = s_OwlCount++;
        self->zPriority = PLAYER.zPriority + (s->count & 1 ? 4 : -4);
        self->flags = FLAG_KEEP_ALIVE_OFFCAMERA | FLAG_POS_CAMERA_LOCKED;
        self->animSet = 0x8010;
        self->unk5A = SAT_MARIA_OWL_DRAW;
        self->palette = SAT_MARIA_OWL_PAL;
        self->anim = (AnimationFrame*)SAT_PRG(0x060C7C5C);
        self->posX.i.hi = PLAYER.posX.i.hi + (pl->facingLeft ? -9 : 9);
        self->posY.i.hi = PLAYER.posY.i.hi - 50;
        self->facingLeft = !pl->facingLeft;
        SatMariaCreateEntFactory(self, 0x00040058, 0);
        self->step++;
        break;
    case 1:
        if (pl->animCurFrame != 0x100) {
            break;
        }
        SatMariaPlaySfx(0x72D);
        self->step_s = 0;
        self->step++;
        break;
    case 2:
        if (++self->step_s > 15) {
            SatMariaSetCombat(self, SAT_OWL_COMBAT);
            s->hitboxState = self->hitboxState;
            self->velocityY = FIX(-2);
            self->step++;
        }
        break;
    case 3:
        self->velocityY += 0x2000;
        if (self->velocityY >= 0) {
            s->offX = self->posX.i.hi - PLAYER.posX.i.hi;
            s->offY = self->posY.i.hi - PLAYER.posY.i.hi;
            self->step++;
            self->step_s = 0;
        }
        break;
    case 4:
        res = SatMariaOwlSteer(self);
        self->hitFlags = 0;
        if (self->step_s == 0 && ++s->wait > 100 && !(rand() & 31)) {
            s->wait = 0;
            t = SatMariaSpellTarget(self);
            if (t) {
                s->target = t;
                s->targetId = t->entityId;
                SatMariaSpellAim(t, &ax, &ay);
                s->angle = ratan2(self->posY.i.hi - ay, ax - self->posX.i.hi);
                self->velocityX = rcos(s->angle) * 48;
                self->velocityY = -rsin(s->angle) * 48;
                if (self->velocityY >= 0) {
                    d = abs(0xC00 - (s->angle & 0xFFF));
                    self->anim = (AnimationFrame*)SAT_PRG(
                        d > 0x2AB ? 0x060C7C94 : d > 0x155 ? 0x060C7C8C : 0x060C7C84);
                    self->pose = self->poseTimer = 0;
                } else {
                    self->anim = (AnimationFrame*)SAT_PRG(
                        -self->velocityY > abs(self->velocityX) ? 0x060C7C5C : 0x060C7C70);
                }
                self->step++;
                break;
            }
        }
        if (self->step_s < 2) {
            if (standing) {
                self->step_s++;
            }
        } else if (standing) {
            d = self->zPriority > PLAYER.zPriority ? 6 : -6;
            s->offX = pl->facingLeft ? d : -d;
            s->offY = -15;
            if (res == 2) {
                if (self->anim != (AnimationFrame*)SAT_PRG(0x060C7C9C)) {
                    self->anim = (AnimationFrame*)SAT_PRG(0x060C7C9C);
                    self->pose = self->poseTimer = 0;
                }
                s->life--;
            }
        } else {
            s->offX = rand() & 31;
            s->offY = -30 - (rand() & 15);
            self->anim = (AnimationFrame*)SAT_PRG(0x060C7C5C);
            self->poseTimer = 4;
            self->pose = rand() & 3;
            self->step_s = 0;
        }
        break;
    case 5:
        self->hitboxWidth = self->hitboxHeight = 8;
        self->hitboxState = s->hitboxState;
        t = s->target;
        if (self->hitFlags || t->entityId != s->targetId) {
            self->step++;
            break;
        }
        SatMariaSpellAim(t, &ax, &ay);
        ax -= self->posX.i.hi;
        ay -= self->posY.i.hi;
        if (abs(ax) <= 20 && abs(ay) <= 20) {
            self->step++;
            break;
        }
        d = ratan2(-ay, ax);
        self->velocityX += rcos(d) * 16;
        self->velocityY -= rsin(d) * 16;
        s->angle = ratan2(-self->velocityY, self->velocityX);
        vx = self->velocityX >> 16;
        vy = self->velocityY >> 16;
        if (vx * vx + vy * vy > 9) {
            self->velocityX = rcos(s->angle) * 48;
            self->velocityY = -rsin(s->angle) * 48;
        }
        break;
    case 6:
        if ((u16)(self->posX.i.hi + 32) > 384 || (u16)(self->posY.i.hi + 32) > 304) {
            s->offX = rand() & 31;
            s->offY = -30 - (rand() & 15);
            self->anim = (AnimationFrame*)SAT_PRG(0x060C7C70);
            self->hitboxWidth = self->hitboxHeight = 0;
            self->step++;
        }
        break;
    case 7:
        if (!SatMariaOwlSteer(self)) {
            self->anim = (AnimationFrame*)SAT_PRG(0x060C7C5C);
            self->step = 4;
            self->step_s = 0;
        }
        break;
    case 100:
        vx = self->velocityX;
        vy = self->velocityY;
        if (vx > 0xC000) {
            self->velocityX -= 0x8000, n++;
        } else if (vx < -0xC000) {
            self->velocityX += 0x8000, n++;
        }
        if (vy > 0xC000) {
            self->velocityY -= 0x8000, n++;
        } else if (vy < -0xC000) {
            self->velocityY += 0x8000, n++;
        }
        if (!n) {
            s->count = 0x100;
            self->step++;
        }
        break;
    case 101:
        s->count -= 9;
        if (s->count < 0) {
            DestroyEntity(self);
            return;
        }
        break;
    default:
        DestroyEntity(self);
        return;
    }
    // The 16-byte record has a 0x0 box; only state 5 hits.
    if (self->step != 5) {
        self->hitboxState = 0;
    }
    self->posX.val += self->velocityX;
    self->posY.val += self->velocityY;
    // func_060BC23C: face the way it flies; while it hovers, every 50
    // frames, and turn away from Maria when it is by her.
    if (self->step > 4) {
        if (self->velocityX) {
            self->facingLeft = self->velocityX > 0;
        }
    } else if (++s->flip > 50) {
        s->flip = 0;
        if (abs(s->offX + PLAYER.posX.i.hi - self->posX.i.hi) <= 29 &&
            abs(s->offY + PLAYER.posY.i.hi - self->posY.i.hi) <= 29) {
            if (self->facingLeft == PLAYER.facingLeft) {
                self->facingLeft ^= 1;
            }
        } else if (self->velocityX) {
            self->facingLeft = self->velocityX > 0;
        }
    }
    if (++s->life > SAT_OWL_LIMIT && self->step <= 99) {
        self->step = 100;
    }
    SatMariaSpellAnimate(self, s_SatMariaOwlFrame0);
    if ((s->frame == 5 || s->frame == 9) && self->poseTimer == 1 &&
        (self->anim == (AnimationFrame*)SAT_PRG(0x060C7C5C) ||
         self->anim == (AnimationFrame*)SAT_PRG(0x060C7C70) ||
         self->anim == (AnimationFrame*)SAT_PRG(0x060C7C9C))) {
        SatMariaPlaySfx(0x72E);
    }
}

/* Reflect the outward component before the full-size head crosses the view. */
static void SatMariaDragonClipAxis(s32* pos, s32* velocity, s32 lo, s32 hi) {
    s32 margin = MIN(64, (hi - lo) / 2);
    s32 first = FIX(lo + margin);
    s32 last = FIX(hi - margin);

    if (hi < lo) {
        return;
    }
    if (*pos < first) {
        *pos = first;
        *velocity = abs(*velocity);
    } else if (*pos > last) {
        *pos = last;
        *velocity = -abs(*velocity);
    }
}

/* Dragon body part (blueprint 90, func_060BB868; params n = 0..15, each
 * part makes part n + 1 on its 4th frame). All parts fade with the head
 * after its lifetime (597 frames from 0x060C33CC). Even parts hit
 * (combat 0x060C7BFA: attack 25, 16x16). Timing and head offset cross-checked
 * with sotn-ultimate, mods/sotn-ultimate/src/maria_saturn/mar_specials.h.
 * The head (n = 0) flies 4 px a frame and turns by 8/64 of its speed a
 * frame to the held d-pad direction. Each part keeps x, y and angle of
 * its last 5 frames; a body part takes the oldest of the part in front.
 * The PRG draws a distorted sprite: corners at radius count * 63 >> 8
 * (head) or count * 31 >> 8 (body), at angle +-0x12E or +-0x1C5 and
 * their opposites, texture top to the front. The PC scales and rotates
 * the entity sprite to the same corners (mirrored: top-left at +angle).
 * ponytail: the PRG keeps the trail only when its +0x88 entity has
 * +0x74 == 79 (not decoded); here every part keeps it. */
static void SatMariaDragonPartUpdate(Entity* self) {
    SatMariaSpell* s = SPELL(self);
    SatMariaSpell* l;
    s32 n = self->params >> 8;
    s32 pad, dir, r, c, w, h;
    s16* p;

    switch (self->step) {
    case 0:
        self->flags = FLAG_KEEP_ALIVE_OFFCAMERA | FLAG_POS_CAMERA_LOCKED;
        self->animSet = 0x8010;
        self->unk5A = n ? SAT_MARIA_OWL_DRAW : SAT_MARIA_TURTLE_DRAW;
        self->palette = SAT_MARIA_DRAGON_PAL;
        self->zPriority = 0x1E0 - n; // Below the HUD at 0x1EF and above.
        self->drawFlags = ENTITY_SCALEX | ENTITY_SCALEY | ENTITY_ROTATE;
        s->count = 0;
        s->phase = 1;
        if (!(n & 1)) {
            SatMariaSetCombat(self, SAT_DRAGON_COMBAT);
        }
        if (!n) {
            self->posX.i.hi += self->facingLeft ? -22 : 22;
            self->posY.i.hi -= 12;
        }
        s->angle = self->facingLeft ? 0x800 : 0;
        self->facingLeft = 1;
        self->velocityX = rcos(s->angle) * 64;
        self->velocityY = 0;
        self->step++;
        break;
    case 1:
        s->count += 16;
        if (s->count >= (n <= 11 ? 0x100 : 0x100 - (n - 11) * 48)) {
            self->step++;
        }
        /* fallthrough */
    case 2:
        if (s->phase++ == 3 && n <= 14) {
            Entity* next = SatMariaCreateEntFactory(self, ((n + 1) << 16) | 90, 0);
            if (next && next != self) {
                SPELL(next)->leader = self;
                SPELL(next)->target = n ? s->target : self;
            }
        }
        if (s->phase > SatMariaDragonLimit() ||
            (s->target && (s->target->pfnUpdate != SatMariaDragonPartUpdate ||
                           s->target->step == 3))) {
            self->step++;
            s->phase = 16;
            self->hitboxState = 0;
            self->drawFlags |= ENTITY_OPACITY;
        }
        break;
    case 3:
        if (--s->phase == 0) {
            DestroyEntity(self);
            return;
        }
        break;
    }
    p = s->trail[s->trailIdx];
    s->trailIdx = s->trailIdx < 4 ? s->trailIdx + 1 : 0;
    p[0] = self->posX.i.hi;
    p[1] = self->posY.i.hi;
    p[2] = s->angle;
    if (n) {
        if (!s->leader || s->leader->pfnUpdate != SatMariaDragonPartUpdate) {
            s->leader = NULL; // the part in front is gone: stay
        }
    }
    if (n && s->leader) {
        l = SPELL(s->leader);
        p = l->trail[l->trailIdx < 4 ? l->trailIdx + 1 : 0];
        self->posX.i.hi = p[0];
        self->posY.i.hi = p[1];
        s->angle = p[2];
    } else if (!n) {
        const RECT* clip = &g_GpuBuffers[0].draw.clip;
        s32 scrollX = g_Tilemap.scrollX.i.hi;
        s32 left = MAX(-WIDE_X, -scrollX);
        s32 right = MIN(DISP_STAGE_W + WIDE_X, (s32)g_Tilemap.hSize * 256 - scrollX);
        s32 top = clip->y + g_WideHoldY;

        pad = SatMariaPadPressed(); // Saturn bits: Up 0x1000, Down 0x2000,
        dir = -1;                   // Left 0x4000, Right 0x8000
        if (pad & 0x1000) {
            dir = pad & 0x8000 ? 0xE00 : pad & 0x4000 ? 0xA00 : 0xC00;
        } else if (pad & 0x2000) {
            dir = pad & 0x8000 ? 0x200 : pad & 0x4000 ? 0x600 : 0x400;
        } else if (pad & 0x8000) {
            dir = 0;
        } else if (pad & 0x4000) {
            dir = 0x800;
        }
        if (dir >= 0) {
            self->velocityX += rcos(dir) * 8;
            self->velocityY += rsin(dir) * 8;
            s->angle = ratan2(self->velocityY, self->velocityX);
            self->velocityX = rcos(s->angle) * 64;
            self->velocityY = rsin(s->angle) * 64;
        }
        self->posX.val += self->velocityX;
        self->posY.val += self->velocityY;
        SatMariaDragonClipAxis(&self->posX.val, &self->velocityX, left, right - 1);
        SatMariaDragonClipAxis(
            &self->posY.val, &self->velocityY, top, top + clip->h - 1);
        s->angle = ratan2(self->velocityY, self->velocityX);
    }
    r = (s->count * (n ? 31 : 63)) >> 8;
    if (self->step == 3) {
        r = r * s->phase / 16;
        self->opacity = s->phase * 8;
    }
    c = n ? 0x1C5 : 0x12E;
    w = n ? 48 : 56;
    h = n ? 40 : 112;
    self->scaleX = r * rsin(c) / (w * 8);
    self->scaleY = r * rcos(c) / (h * 8);
    self->rotate = 0xC00 - s->angle;
    self->animCurFrame =
        s_SatMariaDragonFrame0 && r ? s_SatMariaDragonFrame0 + !!n : 0;
}

/* Dragon Summon (blueprint 86, func_060BBEF8, cast step 0x33). It lives
 * while Maria's anim is one of 0x060C32BC, 0x060C32F8, 0x060C3390,
 * 0x060C33B0; when it turns 0x060C3390 it makes the first body part
 * (blueprint 90) and goes. Blueprint 88 params 3 is the dragon outline.
 * The cast is long in the PRG too: the last anim holds 597 + 56 frames. */
static void SatMariaDragonUpdate(Entity* self) {
    SatMariaEntity* pl = SatMariaPlayer();
    u8* anim = pl->anim;

    if (anim != SAT_PRG(0x060C32BC) && anim != SAT_PRG(0x060C32F8) &&
        anim != SAT_PRG(0x060C3390) && anim != SAT_PRG(0x060C33B0)) {
        DestroyEntity(self);
        return;
    }
    SatMariaSpellChime(self, 80);
    SatMariaSpellFollow(self, pl);
    switch (self->step) {
    case 0:
        self->flags = FLAG_KEEP_ALIVE_OFFCAMERA | FLAG_POS_PLAYER_LOCKED;
        SatMariaCreateEntFactory(self, 0x00030058, 0);
        self->step++;
        /* fallthrough */
    case 1:
        if (anim == SAT_PRG(0x060C3390)) {
            if (s_SatMariaDragonFrame0 &&
                SatMariaCreateEntFactory(self, 90, 0)) {
                SatMariaPlaySfx(0x72C);
            }
            self->step++;
        }
        return;
    default:
        DestroyEntity(self);
        return;
    }
}

static bool SatMariaHasDragonHead(void) {
    const Entity* e;

    for (e = &g_Entities[0x12]; e < &g_Entities[0x30]; e++) {
        if (e->pfnUpdate == SatMariaDragonPartUpdate && !e->params) {
            return true;
        }
    }
    return false;
}

/* Invincibility (blueprint 0x66, func_060BCFF4, cast step 0x35). It hits
 * with Maria's own box (combat 0x060C7D02: attack 20); when her cast anim
 * ends it starts the 2000-frame scene timer (Maria takes no damage, the
 * sub-weapons hit twice as hard) and goes when the timer ends. Blueprint
 * 0x17 (0x060AE3C0 x4) is the four beasts. */
static void SatMariaInvincibilityUpdate(Entity* self) {
    SatMariaEntity* pl = SatMariaPlayer();

    switch (self->step) {
    case 0:
        SatMariaSetCombat(self, SAT_INVINCIBILITY_COMBAT);
        self->flags = FLAG_KEEP_ALIVE_OFFCAMERA | FLAG_POS_PLAYER_LOCKED |
                      FLAG_UNK_20000;
        self->step++;
        break;
    case 1:
        if (pl->poseTimer < 0) {
            SatMariaSetInvincibleScene(SAT_INVINCIBILITY_LIMIT);
            self->step++;
        }
        break;
    default:
        if (!SatMariaInvincibleScene()) {
            DestroyEntity(self);
            return;
        }
        break;
    }
    SatMariaSpellFollow(self, pl);
    self->hitboxOffX = pl->hitboxOffX;
    self->hitboxOffY = pl->hitboxOffY;
    self->hitboxWidth = pl->hitboxWidth;
    self->hitboxHeight = pl->hitboxHeight;
}

/* Axe (blueprint 19, child 36, func_060B668C, sub-weapon id 2).
 * PS1 counterpart: RicEntitySubwpnThrownAxe (src/ric/pl_subweapons.c).
 * PRG: step 0 init, step 1 flight, step 2 bounce. The start speed is random:
 * X = -(2.0 + rand 0..1), Y = -(6.0 + rand 0..2), sign flipped when the
 * player faces left. The blade spins 0x80 a frame (0xC0 after a bounce).
 * It plays the swish each time the spin passes a multiple of 0x400, with
 * volume ext unk98 (starts 0x7F, minus 8 each swish).
 * Gravity FIX(34/128) in flight, FIX(18/128) after a bounce.
 * A hit with hitFlags 2 bounces it: X halves and reverses, Y = -3.0.
 * The blade corners use radius 26 in X and 21 in Y (PS1 uses 21 for both).
 * The trail is four GT4 pieces that copy the blade every 2 frames.
 * The PS1 axe texture uses tpage 0x1C and CLUT 0x1AB.
 * Saturn supplies ten RGB555 Gouraud offsets at 0x060C79CC.
 */
#define SAT_MARIA_AXE_TRAIL_FRAMES 10

/* One blade corner: centre (cx, cy), angle ang (4096 = one turn). */
static void SatMariaAxePoint(s32 cx, s32 cy, s32 ang, s16* x, s16* y) {
    *x = cx + (((rcos((s16)ang) << 4) * 26) >> 16);
    *y = cy - (((rsin((s16)ang) << 4) * 21) >> 16);
}

static void SatMariaAxeUpdate(Entity* self) {
    Primitive* head;
    Primitive* prim;
    s32 i, off, rgbIdx, clut;
    s32 a[4];
    s16 x, y;

    switch (self->step) {
    case 0: // 0x060B66D2, init
        self->primIndex = g_api.AllocPrimitives(PRIM_GT4, 5);
        if (self->primIndex == -1) {
            DestroyEntity(self);
            return;
        }
        // 0x0C820000 = POS_CAMERA_LOCKED | KEEP_ALIVE_OFFCAMERA | HAS_PRIMS | UNK_20000
        self->flags = FLAG_POS_CAMERA_LOCKED | FLAG_KEEP_ALIVE_OFFCAMERA |
                      FLAG_HAS_PRIMS | FLAG_UNK_20000;
        self->facingLeft = (PLAYER.facingLeft + 1) & 1;
        self->velocityX = FIX(-2) - (rand() & 0xFFFF);
        if (self->facingLeft) {
            self->velocityX = -self->velocityX;
        }
        self->velocityY = FIX(-6) - (rand() & 0x1FFFF);
        self->ext.subwpnAxe.unk7C = self->facingLeft ? 0x400 : 0xC00;
        self->posY.i.hi -= 12;
        head = &g_PrimBuf[self->primIndex];
        for (prim = head, i = 0; prim != NULL; i++, prim = prim->next) {
            prim->tpage = 0x1C;
            prim->u0 = 0;
            prim->v0 = 0;
            prim->u1 = 0x18;
            prim->v1 = 0;
            prim->u2 = 0;
            prim->v2 = 0x28;
            prim->u3 = 0x18;
            prim->v3 = 0x28;
            prim->priority = PLAYER.zPriority - 2;
            if (i != 0) {
                prim->drawMode = DRAW_UNK_100 | DRAW_TPAGE2 | DRAW_TPAGE |
                                 DRAW_HIDE | DRAW_COLORS | DRAW_TRANSP;
                self->ext.subwpnAxe.unk8C[i - 1] = 0;
                self->ext.subwpnAxe.unk90[i - 1] = 0;
                self->ext.subwpnAxe.unk94[i - 1] = 0;
            } else {
                prim->drawMode = DRAW_UNK_100 | DRAW_HIDE;
            }
        }
        self->ext.subwpnAxe.subweaponId = 2;
        SatMariaSetSubweaponParams(self, 2);
        self->hitboxWidth = 12;
        self->hitboxHeight = 12;
        SatMariaPlaySfx(0x60C); // SFX_WEAPON_SWISH_C
        self->ext.subwpnAxe.unk98 = 0x7F;
        self->step++;
        break;

    case 1: // flight, func_060B668C 0x060B688C
        self->ext.subwpnAxe.unk7C += self->facingLeft ? -0x80 : 0x80;
        if (!(self->ext.subwpnAxe.unk7C & 0x3FF)) {
            g_api.PlaySfxVolPan(0x60C, self->ext.subwpnAxe.unk98, 0);
            self->ext.subwpnAxe.unk98 -= 8;
            if (self->ext.subwpnAxe.unk98 < 0) {
                self->ext.subwpnAxe.unk98 = 0;
            }
        }
        self->velocityY += FIX(34.0 / 128);
        if (self->velocityY > FIX(8)) {
            self->velocityY = FIX(8);
        }
        self->posX.val += self->velocityX;
        self->posY.val += self->velocityY;
        if (self->posY.i.hi > 0x100) {
            DestroyEntity(self);
            return;
        }
        if (self->hitFlags == 2) {
            self->hitboxState = 0;
            self->velocityX = -(self->velocityX / 2);
            self->velocityY = FIX(-3);
            self->step = 2;
        }
        break;

    case 2: // bounce, 0x060B692A
        self->ext.subwpnAxe.unk7C += self->facingLeft ? 0xC0 : -0xC0;
        self->velocityY += FIX(18.0 / 128);
        if (self->velocityY > FIX(8)) {
            self->velocityY = FIX(8);
        }
        self->posX.val += self->velocityX;
        self->posY.val += self->velocityY;
        if (self->posY.i.hi > 0x100) {
            DestroyEntity(self);
            return;
        }
        break;
    }

    // Trail pose: each 2 frames one trail slot restarts (0x060B697C tail).
    if (self->poseTimer == 0) {
        i = self->pose;
        self->ext.subwpnAxe.unk8C[i] = 0;
        self->ext.subwpnAxe.unk90[i] = 1;
        self->ext.subwpnAxe.unk94[i] = 1;
        self->pose = (i + 1) & 3;
        self->poseTimer = 2;
    } else {
        self->poseTimer--;
    }

    clut = ((g_GameTimer >> 1) & 1) + 0x1AB;
    head = &g_PrimBuf[self->primIndex];
    for (prim = head, i = 0; prim != NULL; i++, prim = prim->next) {
        prim->clut = clut;
        if (i == 0) {
            if (self->facingLeft) {
                a[0] = 0x560; a[1] = 0x2A0; a[2] = 0xAA0; a[3] = 0xD60;
            } else {
                a[0] = 0x2A0; a[1] = 0x560; a[2] = 0xD60; a[3] = 0xAA0;
            }
            off = self->ext.subwpnAxe.unk7C;
            SatMariaAxePoint(self->posX.i.hi, self->posY.i.hi, a[0] + off, &x, &y);
            prim->x0 = x; prim->y0 = y;
            SatMariaAxePoint(self->posX.i.hi, self->posY.i.hi, a[1] + off, &x, &y);
            prim->x1 = x; prim->y1 = y;
            SatMariaAxePoint(self->posX.i.hi, self->posY.i.hi, a[2] + off, &x, &y);
            prim->x2 = x; prim->y2 = y;
            SatMariaAxePoint(self->posX.i.hi, self->posY.i.hi, a[3] + off, &x, &y);
            prim->x3 = x; prim->y3 = y;
            prim->drawMode &= ~DRAW_HIDE;
        } else if (self->ext.subwpnAxe.unk90[i - 1]) {
            if (self->ext.subwpnAxe.unk94[i - 1]) {
                self->ext.subwpnAxe.unk94[i - 1] = 0;
                prim->x0 = head->x0; prim->y0 = head->y0;
                prim->x1 = head->x1; prim->y1 = head->y1;
                prim->x2 = head->x2; prim->y2 = head->y2;
                prim->x3 = head->x3; prim->y3 = head->y3;
            }
            rgbIdx = self->ext.subwpnAxe.unk8C[i - 1]++;
            if (rgbIdx < SAT_MARIA_AXE_TRAIL_FRAMES) {
                const u8* rgb = SAT_PRG(0x060C79CC) + rgbIdx * 4;
                // Saturn's neutral channel is 16, PS1's is 0x80.
                prim->r0 = prim->r1 = prim->r2 = prim->r3 = rgb[0] << 3;
                prim->g0 = prim->g1 = prim->g2 = prim->g3 = rgb[1] << 3;
                prim->b0 = prim->b1 = prim->b2 = prim->b3 = rgb[2] << 3;
                prim->drawMode &= ~DRAW_HIDE;
            } else {
                self->ext.subwpnAxe.unk90[i - 1] = 0;
                prim->drawMode |= DRAW_HIDE;
            }
        }
    }
}

/* Cross (blueprint 2, child 3, func_060B7A48, sub-weapon id 4, 1 heart).
 * PS1 counterpart: RicEntitySubwpnCross (src/ric/pl_subweapon_cross.c).
 * A boomerang: speed 0x47400 in the facing direction, slowed by 0x1400 a
 * frame while it spins 0x80 a frame (rotate starts at 0xC00). Below 0.75 it
 * spins 0x100 a frame and turns; then it speeds up to 2.5 and flies back.
 * Art: the PRG frames 0x060C5F40[1-8] (anim 0x060C79F4, the same poses as
 * the PS1 anim_cross_boomerang), installed by SatMariaInstallCross into
 * draw slot 15 (shared with the flask) and CLUT 0x11D. */
#define SAT_MARIA_CROSS_PAL 0x811D
static s32 s_SatMariaCrossFrame0;

static void SatMariaCrossUpdate(Entity* self) {
    s32 accel;

    switch (self->step) {
    case 0: // 0x060B7A7E
        self->flags = FLAG_POS_CAMERA_LOCKED | FLAG_KEEP_ALIVE_OFFCAMERA;
        self->animSet = 0x8010;
        self->unk5A = SAT_MARIA_FLASK_DRAW;
        self->palette = SAT_MARIA_CROSS_PAL;
        self->facingLeft = PLAYER.facingLeft;
        self->zPriority = PLAYER.zPriority;
        self->velocityX = self->facingLeft ? -0x47400 : 0x47400;
        self->drawFlags = ENTITY_ROTATE;
        self->rotate = 0xC00;
        SatMariaSetSubweaponParams(self, 4);
        self->hitboxWidth = 8;
        self->hitboxHeight = 8;
        self->posY.i.hi -= 8;
        SatMariaPlaySfx(0x69F);
        self->step++;
        break;
    case 1: // 0x060B7B30: wait for Maria's pose 1, then fly in the same frame
        if (PLAYER.pose == 1) {
            self->step++;
        }
        // fall through
    case 2: // spin 0x80, slow down
        accel = self->facingLeft ? -0x1400 : 0x1400;
        self->rotate -= 0x80;
        self->posX.val += self->velocityX;
        self->velocityX -= accel;
        if (abs(self->velocityX) <= 0xBFFF) {
            self->step++;
        }
        break;
    case 3: // spin 0x100, turn around
        accel = self->facingLeft ? -0x1400 : 0x1400;
        self->rotate -= 0x100;
        self->posX.val += self->velocityX;
        self->velocityX -= accel;
        if (abs(self->velocityX) > 0xBFFF) {
            self->step++;
        }
        break;
    case 4: // speed up to 2.5
        accel = self->facingLeft ? -0x1400 : 0x1400;
        self->velocityX -= accel;
        if (abs(self->velocityX) > 0x28000) {
            self->step++;
        }
        // fall through
    default:
        // ponytail: the PRG tail (0x060B7C5C) also catches the cross on
        // Maria's box and spawns the trail (blueprint 5); here it only flies
        // on until it leaves the screen.
        if (self->posX.i.hi < -24 || self->posX.i.hi > 344) {
            DestroyEntity(self);
            return;
        }
        self->rotate -= 0x80;
        self->posX.val += self->velocityX;
        break;
    }
    SatMariaPrgAnimate(self, 0x060C79F4, s_SatMariaCrossFrame0);
}

// Saturn Maria sub-weapon: Bible.
// PRG: MARIA.PRG func_060B5E28 (0x060B5E28 .. ~0x060B626C), blueprint 61, child 53.
// PS1 counterpart: RicEntitySubwpnBible (src/ric/pl_subweapons.c, sotn-decomp).
// Sub-weapon id 5 (PL_W_BIBLE). Attack and element come from SatMariaSetSubweaponParams.
//
// Case lines for SatMariaBlueprintUpdate (integrator adds them):
//   case 61: return SatMariaBibleUpdate; // child 53


/* The PRG draws the book from the main program's sprite set (0x060457F0),
 * not from MARIA.PRG. On PC the PS1 book (F_GAME.BIN, tpage 0x1E,
 * CLUT 0x17F) is lost under Maria's HUD, so SatMariaInstallFGame copies it
 * to a PC frame: draw slot 15 (shared with the flask). CLUT 0x17F (F_GAME)
 * stays in VRAM.
 * ponytail: the sprite mirrors when Maria faces left; the PS1 prim does
 * not. */
#define SAT_MARIA_BIBLE_PAL 0x817F
static s32 s_SatMariaBibleFrame;

static void SatMariaBibleUpdate(Entity* self) {
    s32 sp48;
    s32 sp44;
    s32 sp40;
    s32 psp_s8;
    s32 psp_s7;
    s32 psp_s6;
    s32 psp_s5;
    s32 psp_s4;
    s32 psp_s3;
    s32 psp_s2;
    s32 psp_s1;

    // ponytail: PRG seed for psp_s4 (0x060B6098..0x060B60A6) not traced yet; 0 as in the PS1 PSP build.
    psp_s4 = 0;

    switch (self->step) {
    case 0:
        self->flags = FLAG_KEEP_ALIVE_OFFCAMERA | FLAG_UNK_20000;
        self->animSet = 0x8010;
        self->unk5A = SAT_MARIA_FLASK_DRAW;
        self->palette = SAT_MARIA_BIBLE_PAL;
        self->animCurFrame = 0; // hidden until step 1
        self->zPriority = PLAYER.zPriority + 1;
        if (self->facingLeft) {
            sp44 = 0x20;
        } else {
            sp44 = -0x20;
        }
        self->ext.et_BibleSubwpn.unk84 = sp44;
        self->ext.et_BibleSubwpn.subweaponId = 5;
        SatMariaSetSubweaponParams(self, 5);
        self->hitboxWidth = 6;
        self->hitboxHeight = 6;
        self->step++;
        break;
    case 1:
        self->animCurFrame = s_SatMariaBibleFrame;
        self->ext.et_BibleSubwpn.unk86++;
        self->step++;
        // fall through
    case 2:
        self->ext.et_BibleSubwpn.unk7C++;
        self->ext.et_BibleSubwpn.unk7E++;
        if (self->ext.et_BibleSubwpn.unk7E >= 0x30) {
            self->step++;
        }
        break;
    case 3:
        self->ext.et_BibleSubwpn.unk7C++;
        if (self->ext.et_BibleSubwpn.unk7C >= 0x12C) {
            self->flags &= ~FLAG_KEEP_ALIVE_OFFCAMERA;
            if (self->facingLeft) {
                sp40 = FIX(-12);
            } else {
                sp40 = FIX(12);
            }
            self->velocityX = sp40;
            self->velocityY = FIX(-12);
            SatMariaPlaySfx(0x6B2); // SFX_BIBLE_SCRAPE
            self->ext.et_BibleSubwpn.unk86++;
            self->step++;
        }
        break;
    }

    switch (self->ext.et_BibleSubwpn.unk86) {
    case 0:
        break;
    case 1:
        // Orbit around the player. Same math as the PS1 code.
        psp_s2 = rsin(self->ext.et_BibleSubwpn.unk80);
        psp_s1 = rcos(self->ext.et_BibleSubwpn.unk80);
        psp_s5 = (psp_s2 * self->ext.et_BibleSubwpn.unk7E) >> 0xC;
        psp_s3 = (psp_s1 * self->ext.et_BibleSubwpn.unk7E) >> 0xC;
        psp_s7 = (psp_s1 * psp_s5 + psp_s2 * psp_s3);
        sp48 = (psp_s1 * psp_s3 - psp_s2 * psp_s5);
        psp_s5 = psp_s7 >> 0xC;
        psp_s3 = sp48 >> 0xC;
        psp_s2 = rsin(self->ext.et_BibleSubwpn.unk82);
        psp_s1 = rcos(self->ext.et_BibleSubwpn.unk82);
        psp_s7 = ((psp_s1 * psp_s5) + (psp_s2 * psp_s4)) >> 0xC;
        psp_s6 = ((psp_s1 * psp_s4) - (psp_s2 * psp_s5)) >> 0xC;
        psp_s4 = psp_s6;
        if (self->facingLeft) {
            psp_s6 = ((psp_s1 * psp_s4) + (psp_s2 * psp_s3)) >> 0xC;
        } else {
            psp_s6 = ((psp_s1 * psp_s4) - (psp_s2 * psp_s3)) >> 0xC;
        }
        self->ext.et_BibleSubwpn.unk80 += self->facingLeft ? 0x80 : -0x80;
        self->ext.et_BibleSubwpn.unk80 &= 0xFFF;
        self->ext.et_BibleSubwpn.unk82 += self->ext.et_BibleSubwpn.unk84;
        if (abs(self->ext.et_BibleSubwpn.unk82) >= 0x200) {
            self->ext.et_BibleSubwpn.unk84 *= -1;
        }
        self->posX.i.hi = PLAYER.posX.i.hi + psp_s7;
        self->posY.i.hi = PLAYER.posY.i.hi + psp_s6;
        self->zPriority = PLAYER.zPriority + (psp_s3 < 0 ? 2 : -2);
        break;
    case 2:
        // Flight after the throw. Gravity is FIX(2) per frame.
        self->posX.val += self->velocityX;
        self->posY.val += self->velocityY;
        self->velocityY -= FIX(2);
        break;
    }

    if (self->ext.et_BibleSubwpn.unk86) {
        // ponytail: PS1 spawns BP_BIBLE_TRAIL here every frame. The PRG has no
        // trail factory call, so no trail is spawned. Add a factory call if the
        // PRG adds one later.
        if (g_GameTimer % 10 == 0) {
            SatMariaPlaySfx(0x6EF); // SFX_BIBLE_SUBWPN_SWISH
        }
    }
    // ponytail: PRG writes g_Player+0x3DC = 4 (0x060B5F4E) during setup. Not ported:
    // purpose unknown, to be traced.
}

// Saturn Maria sub-weapon: Stopwatch.
// PRG: MARIA.PRG func_060B4CF4 (0x060B4CF4 .. ~0x060B5C3C), blueprint 63, child 55.
// PS1 counterpart: RicEntitySubwpnStopwatch (src/ric/319C4.c, sotn-decomp).
// Sub-weapon id 6 (PL_W_STOPWATCH). Attack 0, it only freezes enemies.
//
// Case lines for SatMariaBlueprintUpdate (integrator adds them):
//   case 63: return SatMariaStopwatchUpdate; // child 55

/* The PS1 watch (tpage 0x1E, u 0x98, v 0xC0, 16x24, CLUT 0x17F) lies under
 * Maria's HUD on PC, so the body is an entity sprite (draw slot 15, the frame
 * from SatMariaInstallStopwatch); the PS1 prim corners become rotPivot,
 * scale and rotate. The two countdown digits stay PS1 prims (tpage 0x1A,
 * intact in VRAM). */
static short* s_SatMariaWatchFrame;
static s32 s_SatMariaWatchSlot;

static void SatMariaStopwatchUpdate(Entity* self) {
    s32 psp_s4;
    s32 psp_s3;
    s32 psp_s2;
    s32 psp_s1;
    s32 oy;
    Primitive* prim;

    // Pause: enemies are frozen by the time-stop flag, so end the freeze when they pause.
    if (g_unkGraphicsStruct.pauseEnemies) {
        g_unkGraphicsStruct.D_800973FC = 0;
        if (self->step && self->step < 4) {
            self->step = 4;
        }
    }

    switch (self->step) {
    case 0:
        self->primIndex = g_api.AllocPrimitives(PRIM_GT4, 2);
        if (self->primIndex == -1 || !s_SatMariaWatchFrame) {
            SatMariaDestroyEntity(self);
            return;
        }
        self->flags = FLAG_POS_CAMERA_LOCKED | FLAG_KEEP_ALIVE_OFFCAMERA |
                      FLAG_HAS_PRIMS | FLAG_UNK_20000;
        self->animSet = 0x8010;
        self->unk5A = SAT_MARIA_FLASK_DRAW;
        self->palette = SAT_MARIA_BIBLE_PAL; // CLUT 0x17F
        self->animCurFrame = 0;               // hidden until step 1
        self->zPriority = PLAYER.zPriority + 1;
        prim = &g_PrimBuf[self->primIndex];
        prim->tpage = 0x1A;
        prim->clut = 0x186;
        prim->priority = PLAYER.zPriority + 3;
        prim->drawMode = DRAW_UNK_100 | DRAW_HIDE | DRAW_UNK02;
        prim = prim->next;
        prim->tpage = 0x1A;
        prim->clut = 0x186;
        prim->priority = PLAYER.zPriority + 3;
        prim->drawMode = DRAW_UNK_100 | DRAW_HIDE | DRAW_UNK02;

        // ponytail: PRG branches on (params & 0xFF00) for the crash variant
        // (BP 66, then crash lightning). Only the normal stopwatch is ported.
        // BP 64 (the stopwatch circle child) is not ported yet: no circle.
        self->ext.ricStopWatch.crashIndex = 0;
        self->ext.ricStopWatch.subweaponId = SAT_STOPWATCH_ID;
        SatMariaSetSubweaponParams(self, SAT_STOPWATCH_ID);
        SatMariaPlaySfx(0x6AD); // SFX_UI_ALERT_TINK
        g_unkGraphicsStruct.D_800973FC = 1;
        self->step++;
        break;
    case 1:
        self->animCurFrame = s_SatMariaWatchSlot;
        self->ext.ricStopWatch.unk84.val += 0x18000;
        if (self->ext.ricStopWatch.unk84.val >= 0x1A0000) {
            self->step++;
        }
        break;
    case 2:
        self->ext.ricStopWatch.unk84.val += 0xFFFF0000;
        if (self->ext.ricStopWatch.unk84.val <= 0x100000) {
            self->ext.ricStopWatch.t = SAT_STOPWATCH_START_COUNT;
            SatMariaPlaySfx(0x6A1); // SFX_STOPWATCH_TICK
            self->step++;
        }
        break;
    case 3:
        self->ext.ricStopWatch.unk7E++;
        if (self->ext.ricStopWatch.unk7E >= SAT_STOPWATCH_TICK_FRAMES) {
            SatMariaPlaySfx(0x6A1); // SFX_STOPWATCH_TICK
            self->ext.ricStopWatch.unk7E = 0;
            self->ext.ricStopWatch.unk90 = 1;
            self->ext.ricStopWatch.t--;
            if (self->ext.ricStopWatch.t < 0) {
                self->step++;
                break;
            }
        }
        if (self->ext.ricStopWatch.t < SAT_STOPWATCH_START_COUNT) {
            prim = &g_PrimBuf[self->primIndex];
            if (self->ext.ricStopWatch.t >= 10) {
                self->ext.ricStopWatch.unk92 = 1;
                psp_s1 = 8 * (self->ext.ricStopWatch.t / 10);
                prim->u0 = prim->u2 = psp_s1 + 0x18;
                prim->v0 = prim->v1 = 0x40;
                prim->u1 = prim->u3 = psp_s1 + 0x1E;
                prim->v2 = prim->v3 = 0x49;
                prim->drawMode &= ~DRAW_HIDE;
                prim = prim->next;
            } else {
                self->ext.ricStopWatch.unk92 = 0;
            }
            psp_s1 = 8 * (self->ext.ricStopWatch.t % 10);
            if (psp_s1 == 0) {
                psp_s1 = 0x50;
            }
            prim->u0 = prim->u2 = psp_s1 + 0x18;
            prim->v0 = prim->v1 = 0x40;
            prim->u1 = prim->u3 = psp_s1 + 0x1E;
            prim->v2 = prim->v3 = 0x49;
            prim->drawMode &= ~DRAW_HIDE;
        }
        break;
    case 4:
        self->flags &= ~FLAG_POS_PLAYER_LOCKED;
        prim = &g_PrimBuf[self->primIndex];
        prim->drawMode |= DRAW_HIDE;
        prim = prim->next;
        prim->drawMode |= DRAW_HIDE;
        self->posX.i.hi += self->facingLeft ? 6 : -6;
        self->posY.i.hi -= self->ext.ricStopWatch.unk84.val >> 0x10;
        self->ext.ricStopWatch.t = 0;
        self->step++;
        break;
    case 5:
        self->ext.ricStopWatch.t++;
        if (self->ext.ricStopWatch.t >= 4) {
            // ponytail: PS1 tints the white fill to 0x40/0x40/0x60; the
            // entity sprite has no colour tint, so the flash stays white.
            self->palette = PAL_FLAG(PAL_FILL_WHITE);
            SatMariaPlaySfx(0x6A4); // SFX_UI_SUBWEAPON_TINK
            self->step++;
        }
        break;
    case 6:
        self->ext.ricStopWatch.t++;
        if (self->ext.ricStopWatch.t > 14) {
            // ponytail: PS1 spawns FACTORY(BP_EMBERS, 7) here; BP 4 is not ported.
            self->step++;
        }
        break;
    case 7:
        g_unkGraphicsStruct.D_800973FC = 0;
        SatMariaDestroyEntity(self);
        return;
    }

    if (!self->step) {
        return;
    }

    if (self->step < 5) {
        // Ease the stopwatch toward a point in front of the player.
        psp_s1 = PLAYER.posX.val + (PLAYER.facingLeft ? FIX(8) : FIX(-8));
        psp_s2 = PLAYER.posY.val - FIX(16);
        self->posX.val += (psp_s1 - self->posX.val) / 12;
        self->posY.val += (psp_s2 - self->posY.val) / 4;
        if (PLAYER.facingLeft != self->facingLeft) {
            if (abs(psp_s1 - self->posX.val) < FIX(1)) {
                self->facingLeft = PLAYER.facingLeft;
            } else if (!self->facingLeft && psp_s1 < self->posX.val) {
                self->facingLeft = PLAYER.facingLeft;
            } else if (self->facingLeft && self->posX.val < psp_s1) {
                self->facingLeft = PLAYER.facingLeft;
            }
        }
    }

    // The body. PS1 centre: (posX -6 facing right / +6 left, posY - unk84).
    // Frame offsets are mirrored by the renderer, rotPivotX too.
    oy = self->step < 5 ? -(self->ext.ricStopWatch.unk84.val >> 0x10) : 0;
    s_SatMariaWatchFrame[1] = (self->step < 5 ? -6 : 0) - 8;
    s_SatMariaWatchFrame[2] = oy - 12;
    self->rotPivotX = self->step < 5 ? -6 : 0;
    self->rotPivotY = oy;
    if (self->step < 3) {
        if (self->ext.ricStopWatch.unk82 < 0x64) {
            self->ext.ricStopWatch.unk82 += 4;
        }
        if (self->ext.ricStopWatch.unk80 < 0x1000) {
            self->ext.ricStopWatch.unk80 += 0x80;
        }
        self->drawFlags = ENTITY_SCALEX | ENTITY_SCALEY | ENTITY_ROTATE;
        self->scaleX = self->scaleY = self->ext.ricStopWatch.unk82 * 0x100 / 100;
        // PS1 rotates the prim the same way for both facings.
        self->rotate = self->facingLeft ? -self->ext.ricStopWatch.unk80
                                        : self->ext.ricStopWatch.unk80;
    } else if (self->step < 5) {
        if (self->ext.ricStopWatch.unk84.val <= 0x100000) {
            if (self->ext.ricStopWatch.unk90) {
                self->ext.ricStopWatch.unk88 = (rand() % 0x40 + 0x200) * 0x100;
                self->ext.ricStopWatch.unk90 = 0;
            } else {
                self->ext.ricStopWatch.unk88 = (rand() % 0x80 + 0x100) * 0x100;
            }
            if (self->ext.ricStopWatch.unk80 >= 0) {
                self->ext.ricStopWatch.unk80 = -(rand() % 0x40 + 0x40);
            } else {
                self->ext.ricStopWatch.unk80 = rand() % 0x40 + 0x40;
            }
        }
        self->ext.ricStopWatch.unk84.val += self->ext.ricStopWatch.unk88;
        self->ext.ricStopWatch.unk88 -= 0x4000;
        self->drawFlags = ENTITY_ROTATE;
        self->rotate = self->facingLeft ? -self->ext.ricStopWatch.unk80
                                        : self->ext.ricStopWatch.unk80;
    } else {
        // The flash: a column, half width 8 - t, half height 12 + 32 t (max 0x80).
        psp_s4 = 8 - self->ext.ricStopWatch.t;
        if (psp_s4 <= 0) {
            psp_s4 = 1;
        }
        psp_s3 = (self->ext.ricStopWatch.t << 16 >> 11) + 0xC;
        if (psp_s3 >= 0x80) {
            psp_s3 = 0x80;
        }
        self->drawFlags = ENTITY_SCALEX | ENTITY_SCALEY;
        self->scaleX = psp_s4 * 0x100 / 8;
        self->scaleY = psp_s3 * 0x100 / 12;
    }

    if (self->step < 4) {
        prim = &g_PrimBuf[self->primIndex];
        psp_s2 = self->posY.i.hi - 0xE;
        if (self->ext.ricStopWatch.unk92) {
            psp_s1 = self->posX.i.hi - (self->facingLeft ? 10 : -4);
            if (self->ext.ricStopWatch.unk7E < 8) {
                prim->x0 = prim->x2 = psp_s1 - (self->ext.ricStopWatch.unk7E / 2);
                prim->x1 = prim->x3 = psp_s1 + (self->ext.ricStopWatch.unk7E / 2);
                prim->y0 = prim->y1 = (psp_s2 - 8) - (7 - self->ext.ricStopWatch.unk7E);
                prim->y2 = prim->y3 = (psp_s2 + 8) + (7 - self->ext.ricStopWatch.unk7E);
            } else if (self->ext.ricStopWatch.unk7E >= 0x44) {
                psp_s4 = (0x50 - (self->ext.ricStopWatch.unk7E + 4)) / 2;
                if (psp_s4 < 0) {
                    psp_s4 = 0;
                }
                psp_s3 = self->ext.ricStopWatch.unk7E - 0x44;
                if (psp_s3 > 8) {
                    psp_s3 = 8;
                }
                prim->x0 = prim->x2 = psp_s1 - psp_s4;
                prim->x1 = prim->x3 = psp_s1 + psp_s4;
                prim->y0 = prim->y1 = (psp_s2 - 8) - psp_s3;
                prim->y2 = prim->y3 = (psp_s2 + 8) + psp_s3;
            } else {
                prim->x0 = prim->x2 = psp_s1 - 4;
                prim->x1 = prim->x3 = psp_s1 + 4;
                prim->y0 = prim->y1 = psp_s2 - 8;
                prim->y2 = prim->y3 = psp_s2 + 8;
            }
            psp_s1 = self->posX.i.hi - (self->facingLeft ? 4 : -10);
            prim = prim->next;
            if (self->ext.ricStopWatch.unk7E < 0xC) {
                psp_s4 = (self->ext.ricStopWatch.unk7E - 4) / 2;
                if (psp_s4 < 0) {
                    psp_s4 = 0;
                }
                psp_s3 = 7 - (self->ext.ricStopWatch.unk7E - 4);
                if (psp_s3 < 0) {
                    psp_s3 = 0;
                }
                prim->x0 = prim->x2 = psp_s1 - psp_s4;
                prim->x1 = prim->x3 = psp_s1 + psp_s4;
                prim->y0 = prim->y1 = (psp_s2 - 8) - psp_s3;
                prim->y2 = prim->y3 = (psp_s2 + 8) + psp_s3;
            } else if (self->ext.ricStopWatch.unk7E >= 0x48) {
                prim->x0 = prim->x2 = psp_s1 - ((0x50 - self->ext.ricStopWatch.unk7E) / 2);
                prim->x1 = prim->x3 = psp_s1 + ((0x50 - self->ext.ricStopWatch.unk7E) / 2);
                prim->y0 = prim->y1 = (psp_s2 - 8) - (-0x48 + self->ext.ricStopWatch.unk7E);
                prim->y2 = prim->y3 = (psp_s2 + 8) + (-0x48 + self->ext.ricStopWatch.unk7E);
            } else {
                prim->x0 = prim->x2 = psp_s1 - 4;
                prim->x1 = prim->x3 = psp_s1 + 4;
                prim->y0 = prim->y1 = psp_s2 - 8;
                prim->y2 = prim->y3 = psp_s2 + 8;
            }
        } else {
            psp_s1 = self->posX.i.hi - (self->facingLeft ? 4 : -4);
            if (self->ext.ricStopWatch.unk7E < 8) {
                prim->x0 = prim->x2 = psp_s1 - (self->ext.ricStopWatch.unk7E / 2);
                prim->x1 = prim->x3 = psp_s1 + (self->ext.ricStopWatch.unk7E / 2);
                prim->y0 = prim->y1 = (psp_s2 - 8) - (7 - self->ext.ricStopWatch.unk7E);
                prim->y2 = prim->y3 = (psp_s2 + 8) + (7 - self->ext.ricStopWatch.unk7E);
            } else if (self->ext.ricStopWatch.unk7E >= 0x48) {
                prim->x0 = prim->x2 = psp_s1 - ((0x50 - self->ext.ricStopWatch.unk7E) / 2);
                prim->x1 = prim->x3 = psp_s1 + ((0x50 - self->ext.ricStopWatch.unk7E) / 2);
                prim->y0 = prim->y1 = (psp_s2 - 8) - (-0x48 + self->ext.ricStopWatch.unk7E);
                prim->y2 = prim->y3 = (psp_s2 + 8) + (-0x48 + self->ext.ricStopWatch.unk7E);
            } else {
                prim->x0 = prim->x2 = psp_s1 - 5;
                prim->x1 = prim->x3 = psp_s1 + 5;
                prim->y0 = prim->y1 = psp_s2 - 8;
                prim->y2 = prim->y3 = psp_s2 + 8;
            }
        }
    }
}

/* Rebound Stone (sub-weapon id 7, blueprint 50, child 42, func_060B09CC).
 * PS1 counterpart: EntitySubwpnReboundStone (src/dra/84B88.c, also RicEntitySubwpnReboundStone).
 * PRG literals checked against the PS1 code: launch angle 0x980 (facing left) and 0xE80
 * (right), wall bounds -0x40..0x140, bounce angles 0x800 / 0x400 / 0x600.
 * Speed 0x400 and life 0x40 come from the PS1 code. The trail is 16 PrimLineG2 prims. */

static void SatMariaReboundBounce1(Entity* self, s32 bounceAngle) {
    self->ext.reboundStone.stoneAngle =
        (bounceAngle * 2) - self->ext.reboundStone.stoneAngle;
    if (self->ext.reboundStone.unk82 == 0) {
        self->ext.reboundStone.unk80++;
        self->ext.reboundStone.unk82++;
    }
}

static void SatMariaReboundBounce2(Entity* self, s32 bounceAngle) {
    if (self->ext.reboundStone.unk82 == 0) {
        SatMariaReboundBounce1(self, bounceAngle);
    }
}

#define REBOUND_HIT_MASK                                                       \
    (EFFECT_UNK_8000 | EFFECT_UNK_4000 | EFFECT_UNK_2000 | EFFECT_UNK_1000 |  \
     EFFECT_UNK_0800 | EFFECT_BLOCK)
#define REBOUND_KEEP_MASK                                                      \
    (EFFECT_UNK_8000 | EFFECT_UNK_4000 | EFFECT_UNK_2000 | EFFECT_UNK_1000 |  \
     EFFECT_UNK_0800 | EFFECT_UNK_0400 | EFFECT_UNK_0200 | EFFECT_UNK_0100)

/* Probe one point of the stone path and pick the bounce angle.
 * vertical = 1: Y probe, delta is deltaY (floor when > 0, ceiling when < 0).
 * vertical = 0: X probe, delta is deltaX (right wall when > 0, left when < 0). */
static void SatMariaReboundProbe(Entity* self, s32 x, s32 y, s32 delta, s32 vertical) {
    Collider col;
    s32 f;

    g_api.CheckCollision(x, y, &col, 0);
    f = col.effects & REBOUND_HIT_MASK;
    if (!(f & EFFECT_SOLID)) {
        return;
    }
    f &= REBOUND_KEEP_MASK;

    if (vertical && delta > 0) {
        if (f == EFFECT_NONE || (f & EFFECT_UNK_0800)) {
            SatMariaReboundBounce1(self, 0x800);
        }
        if (f == EFFECT_UNK_8000) SatMariaReboundBounce2(self, 0x200);
        if (f == (EFFECT_UNK_8000 | EFFECT_UNK_1000)) SatMariaReboundBounce2(self, 0x12E);
        if (f == (EFFECT_UNK_8000 | EFFECT_UNK_2000)) SatMariaReboundBounce2(self, 0xA0);
        if (f == (EFFECT_UNK_8000 | EFFECT_UNK_4000)) SatMariaReboundBounce2(self, 0x600);
        if (f == (EFFECT_UNK_8000 | EFFECT_UNK_4000 | EFFECT_UNK_1000)) SatMariaReboundBounce2(self, 0x6D2);
        if (f == (EFFECT_UNK_8000 | EFFECT_UNK_4000 | EFFECT_UNK_2000)) SatMariaReboundBounce2(self, 0x760);
    }
    if (vertical && delta < 0) {
        if (f == EFFECT_NONE || (f & EFFECT_UNK_8000)) {
            SatMariaReboundBounce1(self, 0x800);
        }
        if (f == EFFECT_UNK_0800) SatMariaReboundBounce2(self, 0xE00);
        if (f == (EFFECT_UNK_0800 | EFFECT_UNK_1000)) SatMariaReboundBounce2(self, 0xED2);
        if (f == (EFFECT_UNK_0800 | EFFECT_UNK_2000)) SatMariaReboundBounce2(self, 0xF60);
        if (f == (EFFECT_UNK_0800 | EFFECT_UNK_4000)) SatMariaReboundBounce2(self, 0xA00);
        if (f == (EFFECT_UNK_0800 | EFFECT_UNK_4000 | EFFECT_UNK_1000)) SatMariaReboundBounce2(self, 0x92E);
        if (f == (EFFECT_UNK_0800 | EFFECT_UNK_4000 | EFFECT_UNK_2000)) SatMariaReboundBounce2(self, 0x8A0);
    }
    if (!vertical && delta > 0) {
        if (f == EFFECT_NONE || TEST_BITS(f, EFFECT_UNK_4000 | EFFECT_UNK_0800) ||
            TEST_BITS(f, EFFECT_UNK_8000 | EFFECT_UNK_4000)) {
            SatMariaReboundBounce1(self, 0x400);
        }
        if (f == EFFECT_UNK_0800) SatMariaReboundBounce2(self, 0xE00);
        if (f == (EFFECT_UNK_0800 | EFFECT_UNK_1000)) SatMariaReboundBounce2(self, 0xED2);
        if (f == (EFFECT_UNK_0800 | EFFECT_UNK_2000)) SatMariaReboundBounce2(self, 0xF60);
        if (f == EFFECT_UNK_8000) SatMariaReboundBounce2(self, 0x200);
        if (f == (EFFECT_UNK_8000 | EFFECT_UNK_1000)) SatMariaReboundBounce2(self, 0x12E);
        if (f == (EFFECT_UNK_8000 | EFFECT_UNK_2000)) SatMariaReboundBounce2(self, 0xA0);
    }
    if (!vertical && delta < 0) {
        if (f == EFFECT_NONE || (f & (EFFECT_UNK_4000 | EFFECT_UNK_0800)) == EFFECT_UNK_0800 ||
            (f & (EFFECT_UNK_8000 | EFFECT_UNK_4000)) == EFFECT_UNK_8000) {
            SatMariaReboundBounce1(self, 0x400);
        }
        if (f == (EFFECT_UNK_0800 | EFFECT_UNK_4000)) SatMariaReboundBounce2(self, 0xA00);
        if (f == (EFFECT_UNK_0800 | EFFECT_UNK_4000 | EFFECT_UNK_1000)) SatMariaReboundBounce2(self, 0x92E);
        if (f == (EFFECT_UNK_0800 | EFFECT_UNK_4000 | EFFECT_UNK_2000)) SatMariaReboundBounce2(self, 0x8A0);
        if (f == (EFFECT_UNK_8000 | EFFECT_UNK_4000)) SatMariaReboundBounce2(self, 0x600);
        if (f == (EFFECT_UNK_8000 | EFFECT_UNK_4000 | EFFECT_UNK_1000)) SatMariaReboundBounce2(self, 0x6D2);
        if (f == (EFFECT_UNK_8000 | EFFECT_UNK_4000 | EFFECT_UNK_2000)) SatMariaReboundBounce2(self, 0x760);
    }
}

/* Rebound Stone update. Flies at speed 0x400 on stoneAngle, bounces off walls and floors,
 * and leaves a trail of line prims that ends at the stone. Step 2 fades the trail out. */
static void SatMariaReboundStoneUpdate(Entity* self) {
    PrimLineG2* prim;
    Collider collider;
    s32 speed = 0x400;
    s32 originX = self->posX.i.hi; // stone position at frame start (throw point on step 0)
    s32 originY = self->posY.i.hi;
    s32 currX, currY, deltaX, deltaY, i, colliderFlags, collX, collY;

    self->ext.reboundStone.unk82 = 0;

    switch (self->step) {
    case 0:
        self->primIndex = g_api.AllocPrimitives(PRIM_LINE_G2, 16);
        if (self->primIndex == -1) {
            SatMariaDestroyEntity(self);
            return;
        }
        for (prim = (PrimLineG2*)&g_PrimBuf[self->primIndex], i = 0; prim != NULL;
             i++, prim = prim->next) {
            PGREY(prim, 0) = PGREY(prim, 1) = 0xFF;
            prim->priority = PLAYER.zPriority + 2;
            prim->drawMode = DRAW_TPAGE2 | DRAW_TPAGE | DRAW_UNK02 | DRAW_TRANSP;
            if (i != 0) {
                prim->drawMode |= DRAW_HIDE;
            }
            prim->x0 = prim->x1 = originX;
            prim->y0 = prim->y1 = originY;
            prim->timer = 20;
        }
        self->flags = FLAG_POS_CAMERA_LOCKED | FLAG_KEEP_ALIVE_OFFCAMERA | FLAG_HAS_PRIMS;
        self->zPriority = PLAYER.zPriority + 2;
        // Launch angle: 0x980 facing left, 0xE80 facing right, plus rand() in -0x40..0x3F.
        self->ext.reboundStone.stoneAngle =
            (PLAYER.facingLeft ? 0x980 : 0xE80) + ((rand() & 0x7F) - 0x40);
        self->ext.reboundStone.lifeTimer = 0x40;
        self->ext.reboundStone.subweaponId = 7;
        SatMariaSetSubweaponParams(self, 7); // PS1 func_8011A290
        self->hitboxWidth = 4;
        self->hitboxHeight = 4;
        // ponytail: PS1 sets g_Player.timers[ALU_T_USE_SUBWPN] = 4 here. No Saturn player timer
        // mapped yet (PRG 0x060B0B.. writes it). Re-fire is limited by the throw code only.
        g_api.CheckCollision(self->posX.i.hi, self->posY.i.hi, &collider, 0);
        if (collider.effects & EFFECT_SOLID) {
            self->ext.reboundStone.unk84 = 4;
        }
        self->step++;
        SatMariaPlaySfx(0x60C); // SFX_WEAPON_SWISH_C
        break;

    case 1:
        deltaX = rcos(self->ext.reboundStone.stoneAngle) * 0x10;
        deltaY = -rsin(self->ext.reboundStone.stoneAngle) * 0x10;
        currX = self->posX.val;
        currY = self->posY.val;
        if (!self->ext.reboundStone.unk84) {
            for (i = 0; i < 6; i++) {
                // Y probe, then X probe. A bounce sets unk82 and ends the loop.
                SatMariaReboundProbe(self, FIX_TO_I(currX), FIX_TO_I(currY + deltaY), deltaY, 1);
                SatMariaReboundProbe(self, FIX_TO_I(currX + deltaX), FIX_TO_I(currY), deltaX, 0);
                if (self->ext.reboundStone.unk82) {
                    break;
                }
                currX += deltaX;
                currY += deltaY;
            }
        } else {
            self->ext.reboundStone.unk84--;
        }
        if (self->ext.reboundStone.unk82) {
            // ponytail: the PRG spawns the bounce spark with factory 0x2002A
            // (bp 42, PS1 bp 10); bp 42 is not ported, so no spark.
            SatMariaPlaySfx(0x6A4); // SFX_UI_SUBWEAPON_TINK
        }
        if (self->posX.i.hi < -0x40 || self->posX.i.hi > 0x140 ||
            self->posY.i.hi < -0x40 || self->posY.i.hi > 0x140 ||
            self->ext.reboundStone.unk80 == 15) {
            self->step = 2;
        } else {
            deltaX = ((rcos(self->ext.reboundStone.stoneAngle) << 4) * speed) >> 8;
            self->posX.val += deltaX;
            deltaY = -((rsin(self->ext.reboundStone.stoneAngle) << 4) * speed) >> 8;
            self->posY.val += deltaY;
        }
        break;

    case 2:
        if (--self->ext.reboundStone.lifeTimer == 0) {
            SatMariaDestroyEntity(self);
            return;
        }
        if (self->ext.reboundStone.lifeTimer == 0x20) {
            self->hitboxState = 0;
        }
        for (prim = (PrimLineG2*)&g_PrimBuf[self->primIndex]; prim != NULL; prim = prim->next) {
            prim->timer = 0;
        }
        break;
    }

    // Trail update: prim i ends at the stone when i == unk80. Line brightness fades.
    prim = (PrimLineG2*)&g_PrimBuf[self->primIndex];
    colliderFlags = self->step == 2 ? 4 : 2;
    for (i = 0; prim != NULL; i++, prim = prim->next) {
        if (self->ext.reboundStone.unk82 && i == self->ext.reboundStone.unk80) {
            prim->x0 = originX;
            prim->y0 = originY;
            prim->drawMode &= ~DRAW_HIDE;
        }
        if (i == self->ext.reboundStone.unk80) {
            prim->x1 = self->posX.i.hi;
            prim->y1 = self->posY.i.hi;
        }
        if (!(prim->drawMode & DRAW_HIDE)) {
            if (prim->timer) {
                prim->timer--;
            } else {
                if (colliderFlags < prim->b1) {
                    prim->b1 -= colliderFlags;
                }
                PGREY(prim, 0) = PGREY(prim, 1);
            }
        }
    }
}

/* Vibhuti (sub-weapon id 8, blueprint 49, child 43, func_060B1474, PRG 0x060B1474-0x060B18C8).
 * PS1 counterpart: EntitySubwpnThrownVibhuti (src/dra/84B88.c).
 * The entity is a ring of ash puffs (FakePrim list). Each puff flies out from the player,
 * falls with gravity, and lands on the floor. The entity itself is a hitbox that follows
 * one puff per frame (timer & 7). Lifetime timer 0x80 (PRG literal 0x0080 checked).
 * Puffs are white tile prims. The PRG allocates 24 entries (AllocPrimitives(3, 24)
 * at 0x060B14A4), the PS1 code 13. */

static void SatMariaVibhutiUpdate(Entity* self) {
    Collider col;
    FakePrim* prim;
    s16 randomAngle;
    s16 x, y, temp;
    s32 i;

    switch (self->step) {
    case 0:
        self->primIndex = g_api.AllocPrimitives(PRIM_TILE_ALT, 24);
        if (self->primIndex == -1) {
            SatMariaDestroyEntity(self);
            return;
        }
        self->flags = FLAG_POS_CAMERA_LOCKED | FLAG_HAS_PRIMS;
        self->ext.subweapon.subweaponId = 8; // PRG: +0xAC = 8
        SatMariaSetSubweaponParams(self, 8);  // PRG func_060ABF40
        self->hitboxWidth = self->hitboxHeight = 4;
        self->ext.subweapon.timer = 0x80;
        prim = (FakePrim*)&g_PrimBuf[self->primIndex];
        x = self->posX.i.hi;
        y = self->posY.i.hi - 8;
        i = 0;
        while (true) {
            prim->drawMode = DRAW_UNK02;
            prim->priority = PLAYER.zPriority + 2;
            if (prim->next == NULL) {
                prim->drawMode &= ~DRAW_HIDE;
                prim->y0 = prim->x0 = prim->w = 0;
                break;
            }
            prim->posX.i.hi = x;
            prim->posY.i.hi = y;
            prim->posX.i.lo = prim->posY.i.lo = 0;
            randomAngle = (rand() & 0xFF) + 0x100;
            temp = (rand() & 0xFF) + 0x80;
            prim->velocityX.val = ((rcos(randomAngle) << 4) * temp >> 9);
            prim->velocityX.val += FIX(0.5);
            prim->velocityY.val = -((rsin(randomAngle) << 4) * temp >> 9);
            prim->velocityX.val = (prim->velocityX.val * 3) >> 1;
            if (self->facingLeft) {
                prim->velocityX.val = -prim->velocityX.val;
            }
            prim->posY.i.hi -= 4;
            prim->delay = 1;
            prim->x0 = prim->posX.i.hi;
            prim->y0 = prim->posY.i.hi;
            prim->r0 = prim->g0 = prim->b0 = 0xFF;
            prim->w = 2;
            prim->h = 2;
            i++;
            prim = prim->next;
        }
        SatMariaPlaySfx(0x60C); // SFX_WEAPON_SWISH_C
        // ponytail: PS1 sets g_Player.timers[ALU_T_USE_SUBWPN] = 4. No Saturn player timer mapped yet.
        self->step++;
        break;

    case 1:
        temp = self->facingLeft ? -2 : 2; // probe offset toward the travel direction
        if (--self->ext.subweapon.timer == 0) {
            SatMariaDestroyEntity(self);
            return;
        }
        prim = (FakePrim*)&g_PrimBuf[self->primIndex];
        i = 0;
        while (true) {
            if (prim->next == NULL) {
                prim->drawMode &= ~DRAW_HIDE;
                prim->y0 = prim->x0 = prim->w = 0;
                break;
            }
            prim->posX.i.hi = prim->x0;
            prim->posY.i.hi = prim->y0;
            if (prim->delay) {
                if (prim->velocityX.val != 0) {
                    prim->posX.val += prim->velocityX.val;
                    g_api.CheckCollision(prim->posX.i.hi + temp, prim->posY.i.hi, &col, 0);
                    if (col.effects & EFFECT_SIDE) {
                        prim->velocityX.val = 0;
                    }
                }
                prim->posY.val += prim->velocityY.val;
                prim->velocityY.val += FIX(12.0 / 128);
                if (prim->velocityY.val > FIX(4)) {
                    prim->velocityY.val = FIX(4);
                }
                if (prim->velocityY.val > 0) {
                    g_api.CheckCollision(prim->posX.i.hi, prim->posY.i.hi, &col, 0);
                    if (col.effects & EFFECT_SOLID) {
                        prim->delay = 0;
                        prim->posY.i.hi += col.unk18;
                        prim->posY.i.hi -= (i % 3 + 1);
                        prim->w = prim->h = 3;
                    }
                }
            }
            // The hitbox follows the puff that is due this frame.
            if ((self->ext.subweapon.timer & 7) == i) {
                self->posX.i.hi = prim->posX.i.hi;
                self->posY.i.hi = prim->posY.i.hi;
                self->hitboxWidth = self->hitboxHeight = (prim->drawMode & DRAW_HIDE) ? 0 : 4;
                self->hitboxOffY = prim->delay ? 0 : -6;
            }
            if (self->hitFlags && ((self->ext.subweapon.timer + 1) & 7) == i) {
                prim->drawMode = DRAW_HIDE;
            }
            if (self->ext.subweapon.timer - 1 == i) {
                prim->drawMode = DRAW_HIDE;
            }
            i++;
            prim->x0 = prim->posX.i.hi;
            prim->y0 = prim->posY.i.hi;
            prim = prim->next;
        }
        self->hitFlags = 0;
        break;
    }
}

/* Agunea (sub-weapon id 9, blueprint 51, child 44, func_060B1A58, PRG
 * 0x060B1A58-0x060B1E78) and its lightning arc (blueprint 52, child 45,
 * func_060B1E78). PS1 counterparts: RicEntitySubwpnAgunea and
 * RicEntityAguneaHitEnemy (src/ric/2F8E8.c); the PRG follows the Richter
 * code: no flash blueprint, factory 52 params 0, 5 hearts a bolt when
 * hearts > 4, one free bolt when there are fewer. */

static void SatMariaAguneaUpdate(Entity* self);

static u8 SatMariaAguneaFade(Primitive* prim, u8 amount) {
    u8* chan[12] = {&prim->r0, &prim->g0, &prim->b0, &prim->r1, &prim->g1, &prim->b1,
                    &prim->r2, &prim->g2, &prim->b2, &prim->r3, &prim->g3, &prim->b3};
    u8 isEnd = 0;
    s32 i;

    for (i = 0; i < 12; i++) { // PS1 PrimDecreaseBrightness
        *chan[i] -= amount;
        if (*chan[i] < 16) {
            *chan[i] = 16;
        } else {
            isEnd |= 1;
        }
    }
    return isEnd;
}

/* The arc (blueprint 52). It grows a chain of GT4 segments from Maria to the
 * bolt, flashes white, then fades. The PS1 checks entityId 0x2C (child 44);
 * PC attack entities all have SAT_MARIA_ATTACK_ID, so it checks the update
 * function. */
static void SatMariaAguneaHitEnemyUpdate(Entity* self) {
    Entity* parent = self->ext.et_801291C4.parent;
    Primitive* prim;
    Primitive* next;
    s16 arctan, angle, xOffset, yOffset, temp_s2;
    s32 i, var_s3, var_s8;

    self->posX.i.hi = PLAYER.posX.i.hi;
    self->posY.i.hi = (PLAYER.posY.i.hi + PLAYER.hitboxOffY) - 8;

    if (!parent || !parent->entityId || parent->pfnUpdate != SatMariaAguneaUpdate) {
        if (self->step == 0) {
            SatMariaDestroyEntity(self);
            return;
        }
        if (self->step == 1 || self->step == 2 || self->step == 4) {
            self->step = 3;
        }
    }

    switch (self->step) {
    case 0:
        self->primIndex = g_api.AllocPrimitives(PRIM_GT4, 0x28);
        if (self->primIndex == -1) {
            SatMariaDestroyEntity(self);
            return;
        }
        self->flags = FLAG_KEEP_ALIVE_OFFCAMERA | FLAG_HAS_PRIMS;
        self->facingLeft = PLAYER.facingLeft;
        self->ext.et_801291C4.unk84 = ((rand() & 0x3FF) - 0x200) & 0xFFF;
        self->ext.et_801291C4.unk90 = (self->params >> 8) & 0xFF;
        prim = &g_PrimBuf[self->primIndex];
        self->ext.et_801291C4.prim1 = prim;
        self->ext.et_801291C4.prim2 = prim;
        for (i = 0; prim != NULL;) {
            prim->tpage = 0x1A;
            prim->clut = PAL_UNK_194;
            prim->u0 = prim->u1 = i * 0x10 + 0x90;
            prim->u2 = prim->u3 = prim->u0 + 0x10;
            prim->v0 = prim->v2 = 0xD0;
            prim->v1 = prim->v3 = 0xC0;
            prim->x0 = self->posX.i.hi;
            prim->y0 = self->posY.i.hi;
            prim->x2 = self->posX.i.hi;
            prim->y2 = self->posX.i.hi; // PS1 code: y2 from posX
            prim->r0 = prim->g0 = prim->b0 = 0xF0;
            LOW(prim->r1) = LOW(prim->r0);
            LOW(prim->r2) = LOW(prim->r0);
            LOW(prim->r3) = LOW(prim->r0);
            prim->priority = self->zPriority;
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
            i++;
            if (i > 5) {
                i = 0;
            }
        }
        prim = self->ext.et_801291C4.prim1;
        prim->x0 = self->posX.i.hi;
        prim->y0 = self->posY.i.hi;
        prim->x1 = prim->x0;
        prim->y1 = prim->y1 - 0x10;
        prim->x2 = self->posX.i.hi;
        prim->y2 = self->posY.i.hi;
        prim->x3 = prim->x2;
        prim->y3 = prim->y2 - 0x10;
        self->ext.et_801291C4.prim2 = prim;
        while (prim != NULL) {
            prim->clut = PAL_UNK_194;
            prim->r0 = prim->g0 = prim->b0 = 0x80;
            LOW(prim->r1) = LOW(prim->r0);
            LOW(prim->r2) = LOW(prim->r0);
            LOW(prim->r3) = LOW(prim->r0);
            prim->priority = self->zPriority;
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }
        self->ext.et_801291C4.unk88 = 0;
        self->step++;
        break;

    case 1:
        for (i = 0; i < 2; i++) {
            prim = self->ext.et_801291C4.prim2;
            temp_s2 = self->ext.et_801291C4.unk84;
            xOffset = parent->posX.i.hi - prim->x2;
            yOffset = parent->posY.i.hi - prim->y2;
            if (abs(xOffset) < 8 && abs(yOffset) < 8) {
                self->step++;
                break;
            }
            var_s3 = abs(xOffset) < 0x40 && abs(yOffset) < 0x40;
            if (!self->ext.et_801291C4.unk88) {
                self->ext.et_801291C4.unk88 = var_s3 ? 2 : 4;
                arctan = ratan2(-yOffset, xOffset);
                angle = arctan - temp_s2;
                if (angle > 0x800) {
                    angle = 0x1000 - angle;
                }
                if (angle < -0x800) {
                    angle = 0x1000 + angle;
                }
                self->ext.et_801291C4.unk86 = var_s3 ? angle / 2 : angle / 4;
            }
            temp_s2 += self->ext.et_801291C4.unk86;
            if (!var_s3) {
                temp_s2 += 0x180 - ((rand() & 3) << 8);
            }
            temp_s2 &= 0xFFF;
            next = prim->next;
            if (next == NULL) {
                self->step++;
                return;
            }
            LOW(next->x0) = LOW(prim->x2);
            LOW(next->x1) = LOW(prim->x3);
            self->ext.et_801291C4.unk84 = temp_s2;
            self->ext.et_801291C4.prim2 = next;
            xOffset = (rcos(temp_s2) * 0xC) >> 0xC;
            yOffset = -((rsin(temp_s2) * 0xC) >> 0xC);
            next->x2 = next->x0 + xOffset;
            next->y2 = next->y0 + yOffset;
            angle = temp_s2 - 0x400;
            var_s8 = 0x10 - (self->params * 4);
            xOffset = (var_s8 * rcos(angle)) >> 0xC;
            yOffset = -((var_s8 * rsin(angle)) >> 0xC);
            next->x3 = next->x2 + xOffset;
            next->y3 = next->y2 + yOffset;
            next->drawMode = DRAW_COLORS | DRAW_UNK02;
            self->ext.et_801291C4.unk88--;
        }
        break;

    case 2:
        if (!self->step_s) {
            for (prim = self->ext.et_801291C4.prim1; prim != NULL; prim = prim->next) {
                prim->clut = PAL_FILL_WHITE;
            }
            self->step_s++;
            return;
        }
        for (prim = self->ext.et_801291C4.prim1; prim != NULL; prim = prim->next) {
            prim->clut = PAL_UNK_194;
            prim->r0 = prim->g0 = prim->b0 = 0x60;
            LOW(prim->r1) = LOW(prim->r0);
            LOW(prim->r2) = LOW(prim->r0);
            LOW(prim->r3) = LOW(prim->r0);
        }
        self->step_s = 0;
        self->step++;
        break;

    case 3:
        var_s8 = 1;
        for (prim = self->ext.et_801291C4.prim1; prim != NULL; prim = prim->next) {
            var_s8 &= !SatMariaAguneaFade(prim, 4);
        }
        if (var_s8) {
            for (prim = self->ext.et_801291C4.prim1; prim != NULL; prim = prim->next) {
                prim->drawMode = DRAW_HIDE;
            }
            SatMariaDestroyEntity(self);
        }
        break;
    }
}

/* The bolt (blueprint 51). It flies forward at FIX(6); on a hit it locks on
 * the enemy (unkB8) while Up + attack are held and calls an arc every 12
 * frames. ponytail: the PS1 transform early-out (g_Player.status) and the
 * sub-weapon timer are not ported. */
static void SatMariaAguneaUpdate(Entity* self) {
    Primitive* prim;
    s16 tempX, tempY;
    Entity* arc;

    switch (self->step) {
    case 0:
        self->primIndex = g_api.AllocPrimitives(PRIM_GT4, 1);
        if (self->primIndex == -1) {
            SatMariaDestroyEntity(self);
            return;
        }
        self->flags = FLAG_POS_CAMERA_LOCKED | FLAG_KEEP_ALIVE_OFFCAMERA | FLAG_HAS_PRIMS;
        self->facingLeft = PLAYER.facingLeft;
        self->ext.agunea.subweaponId = 9;
        SatMariaSetSubweaponParams(self, 9); // PRG func_060ABF40
        self->hitboxWidth = self->hitboxHeight = 4;
        self->hitboxOffX = 4;
        self->hitboxOffY = 0;
        self->posY.i.hi = self->ext.agunea.unk82 = PLAYER.posY.i.hi + PLAYER.hitboxOffY - 8;
        self->posX.i.hi = self->ext.agunea.unk80 = PLAYER.posX.i.hi;
        prim = &g_PrimBuf[self->primIndex];
        prim->type = PRIM_LINE_G2;
        prim->priority = PLAYER.zPriority + 2;
        prim->drawMode = DRAW_UNK_200 | DRAW_UNK_100 | DRAW_TPAGE2 | DRAW_TPAGE | DRAW_TRANSP;
        prim->r1 = 0x60;
        prim->g1 = 0;
        prim->b1 = 0x80;
        self->velocityX = self->facingLeft ? -FIX(6) : FIX(6);
        SatMariaPlaySfx(0x60C); // SFX_WEAPON_SWISH_C
        self->step++;
        break;

    case 1:
        self->posX.val += self->velocityX;
        if (self->posX.i.hi < -0x40 || self->posX.i.hi > 0x140 ||
            self->posY.i.hi < -0x20 || self->posY.i.hi > 0x120) {
            self->step = 2;
        }
        if (self->hitFlags) {
            self->ext.agunea.parent = self->unkB8;
            self->step = 3;
        }
        break;

    case 4:
        self->posX.i.hi = self->ext.agunea.parent->posX.i.hi;
        self->posY.i.hi = self->ext.agunea.parent->posY.i.hi;
        if (++self->ext.agunea.unk7C < 16) {
            break;
        }
        // Fallthrough
    case 2:
        prim = &g_PrimBuf[self->primIndex];
        if (prim->r1 < 5) {
            SatMariaDestroyEntity(self);
            return;
        }
        break;

    case 3:
        // PRG: pad word +0x3B0 & 0x1400, Saturn PAD_UP | PAD_SQUARE (sattypes.h).
        if ((SatMariaPadPressed() & 0x1400) != 0x1400) {
            self->step = 4;
        }
        if (!self->ext.agunea.parent->entityId) {
            self->step = 2;
            return;
        }
        if (self->ext.agunea.unk7C && (self->ext.agunea.parent->hitPoints > 0x7000 ||
                                       !self->ext.agunea.parent->hitPoints ||
                                       !self->ext.agunea.parent->hitboxState)) {
            self->step = 2;
            return;
        }
        tempX = self->posX.i.hi = self->ext.agunea.parent->posX.i.hi;
        tempY = self->posY.i.hi = self->ext.agunea.parent->posY.i.hi;
        if ((self->ext.agunea.unk7C % 12) == 0) {
            self->posX.i.hi += (rand() & 0xF) - 8;
            self->posY.i.hi += (rand() & 0xF) - 8;
            arc = NULL;
            if (g_Status.hearts >= 5) {
                g_Status.hearts -= 5;
                arc = SatMariaCreateEntFactory(self, 52, 0);
                SatMariaPlaySfx(0x665); // SFX_THUNDER_B
            } else if (self->ext.agunea.unk84 == 0) {
                arc = SatMariaCreateEntFactory(self, 52, 0);
                SatMariaPlaySfx(0x665);
                self->ext.agunea.unk84++;
            } else {
                self->step = 4;
            }
            if (arc) { // the PC factory does not pass the source
                arc->ext.et_801291C4.parent = self;
            }
        }
        self->posX.i.hi = tempX;
        self->posY.i.hi = tempY;
        self->ext.agunea.unk7C++;
        break;
    }

    prim = &g_PrimBuf[self->primIndex];
    if (prim->r1 >= 4) prim->r1 -= 4;
    if (prim->g1 >= 4) prim->g1 -= 4;
    if (prim->b1 >= 4) prim->b1 -= 4;
    if (prim->b1 < 5) {
        prim->drawMode |= DRAW_HIDE;
    }
    prim->x0 = self->ext.agunea.unk80;
    prim->y0 = self->ext.agunea.unk82;
    prim->x1 = self->posX.i.hi;
    prim->y1 = self->posY.i.hi;
}

#ifdef PLATFORM_PSYZ
/* Saturn 0x060ACF8C: the hitbox follows Maria through pose 18. */
static void SatMariaBladeDashUpdate(Entity* self) {
    const SatMariaEntity* pl = SatMariaPlayer();

    if (pl->step != 24 || pl->pose > 18) {
        DestroyEntity(self);
        return;
    }
    self->posX.i.hi = pl->posX >> 16;
    self->posY.i.hi = pl->posY >> 16;
    self->facingLeft = pl->facingLeft;
    if (!self->step) {
        self->flags = FLAG_KEEP_ALIVE_OFFCAMERA | FLAG_POS_PLAYER_LOCKED |
                      FLAG_UNK_20000;
        self->hitboxWidth = 25;
        self->hitboxHeight = 20;
        SatMariaSetSubweaponParamsScaled(
            self, SAT_DASH_ATTACK, Balance_Maria()->saturnBladeDashNumerator);
        self->step++;
    }
}

/* Register Saturn hit entities by child ID from g_MariaEntityUpdates.
 * The factory supplies position, facing and params. The update owns the
 * lifetime and can follow Maria by reading SatMariaPlayer(). Use
 * SatMariaSetCombat or SatMariaSetSubweaponParams to read the original PRG
 * combat record and set up damage and per-enemy cooldowns. */
static const PfnEntityUpdate s_SatMariaHitUpdates[] = {
    [24] = SatMariaBladeDashUpdate,
};
#endif

/* The ported blueprints: their entity functions (the factory table
 * 0x060C1F24, 6 bytes a blueprint; byte 0 indexes the function table
 * 0x060C1DB0). */
static PfnEntityUpdate SatMariaBlueprintUpdate(u32 blueprint) {
#ifdef PLATFORM_PSYZ
    if (blueprint < 105) {
        u8 child = *SAT_PRG(0x060C1F24 + blueprint * 6);
        if (child < LEN(s_SatMariaHitUpdates) && s_SatMariaHitUpdates[child]) {
            return s_SatMariaHitUpdates[child];
        }
    }
#endif
    switch (blueprint) {
    case 6:
        return SatMariaHolyWaterUpdate; // child 7
    case 43:
        return SatMariaKnifeUpdate; // child 0x26
    case 25:
        return SatMariaSlideUpdate; // child 0x17
    case 31:
        return SatMariaSlideKickUpdate; // child 0x27
    case 79:
        return SatMariaFireballUpdate; // child 0x45
    case 80:
        return SatMariaKickUpdate; // child 0x46
    case 83:
        return SatMariaKnuckleUpdate; // child 73
    case 84:
        return SatMariaTurtleUpdate; // child 74
    case 85:
        return SatMariaFlameburstUpdate; // child 75
    case 86:
        return SatMariaDragonUpdate; // child 76
    case 87:
        return SatMariaOwlUpdate; // child 77
    case 89:
        return SatMariaFlameShotUpdate; // child 78
    case 90:
        return SatMariaDragonPartUpdate; // child 79
    case 93:
        return SatMariaChargedShot1Update; // child 82
    case 94:
        return SatMariaChargedShot2Update; // child 83
    case 95:
        return SatMariaChargedShot3Update; // child 84
    case 19:
        return SatMariaAxeUpdate; // child 36
    case 2:
        return SatMariaCrossUpdate; // child 3
    case 61:
        return SatMariaBibleUpdate; // child 53
    case 63:
        return SatMariaStopwatchUpdate; // child 55
    case 50:
        return SatMariaReboundStoneUpdate; // child 42
    case 49:
        return SatMariaVibhutiUpdate; // child 43
    case 51:
        return SatMariaAguneaUpdate; // child 44
    case 52:
        return SatMariaAguneaHitEnemyUpdate; // child 45
    case 102:
        return SatMariaInvincibilityUpdate; // child 91
    }
    return NULL;
}

s32 SatMariaBlueprintPorted(u32 blueprint) {
    return SatMariaBlueprintUpdate(blueprint) != NULL;
}

/* The Owl command (0x060BA6E8) counts entity 77, the owl (blueprint 87,
 * child 0x4D), in Saturn slots 16-30. The PC owls are PC attack entities. */
s32 SatMariaOwlCount(void) {
    PfnEntityUpdate owl = SatMariaBlueprintUpdate(87);
    Entity* e;
    s32 n = 0;

    for (e = &g_Entities[16]; owl && e < &g_Entities[31]; e++) {
        n += e->entityId && e->pfnUpdate == owl;
    }
    return n;
}

/* A free slot. The subweapons (blueprint kind 1, B_WEAPON) go to 0x20-0x2F,
 * where MariaCheckSubwpnChainLimit counts them; the rest to 0x12-0x1F. */
static Entity* SatMariaFreeSlot(s32 kind) {
    Entity* e = &g_Entities[kind == 1 ? 0x20 : 0x12];
    Entity* end = &g_Entities[kind == 1 ? 0x30 : 0x20];

    for (; e < end; e++) {
        if (!e->entityId) {
            DestroyEntity(e);
            e->entityId = SAT_MARIA_ATTACK_ID;
            return e;
        }
    }
    return NULL;
}

/* The factory (PS1 RicEntityFactory) for a blueprint with a delay or more
 * than one child. Record: {child, amount, nPerCycle | flags, tCycle,
 * kind | origin << 3, delay}. The ported ones have origin 3: follow Maria,
 * and stop when she is hit. */
static void SatMariaFactoryUpdate(Entity* self) {
    SatMariaEntity* pl = SatMariaPlayer();
    Entity* e;
    s32 i;

    if (pl->step == 10) { // MARIA_PL_S_HIT
        DestroyEntity(self);
        return;
    }
    self->posX.val = pl->posX;
    self->posY.val = pl->posY;
    if (self->ext.factory.delay && --self->ext.factory.delay) {
        return;
    }
    self->ext.factory.delay = self->ext.factory.tCycle;
    for (i = 0; i < self->ext.factory.nPerCycle; i++) {
        e = SatMariaFreeSlot(self->ext.factory.kind);
        if (!e) {
            if (self->ext.factory.isNonCritical) {
                DestroyEntity(self);
            }
            return;
        }
        e->pfnUpdate = SatMariaBlueprintUpdate(self->params);
        e->params = self->ext.factory.paramsBase +
                    (self->ext.factory.incParamsKind
                         ? self->ext.factory.spawnIndex
                         : i);
        e->posX.val = self->posX.val;
        e->posY.val = self->posY.val;
        e->facingLeft = self->facingLeft;
        if (++self->ext.factory.spawnIndex == self->ext.factory.amount) {
            DestroyEntity(self);
            return;
        }
    }
}

/* Saturn RicCreateEntFactoryFromEntity (saturn_maria_pc.h). Only the
 * attack blueprints are ported; the others log once and get a dummy. A
 * blueprint with one child and no delay is made at once, as before. */
Entity* SatMariaCreateEntFactory(Entity* source, u32 factoryParams, s32 arg2) {
    static SatMariaEntity s_Dummy;
    static u8 s_Logged[0x100];
    u32 bp = factoryParams & 0xFFF;
    u16 paramsBase = (factoryParams & 0xFF0000) >> 8;
    const u8* d = SAT_PRG(0x060C1F24 + bp * 6);
    Entity* e;

    (void)source;
    (void)arg2;
    if (!SatMariaBlueprintPorted(bp)) {
        if (bp < LEN(s_Logged) && !s_Logged[bp]) {
            s_Logged[bp] = 1;
            fprintf(stderr, "[satmaria] stub blueprint %u\n", bp);
        }
        memset(&s_Dummy, 0, sizeof(s_Dummy));
        return (Entity*)&s_Dummy;
    }
    // The Saturn factory shares slots 18-47 across kind 7. On PC,
    // cap ordinary shots at the two seen in the Saturn reference.
    if (bp == 79) {
        s32 count = 0;
        for (e = &g_Entities[0x12]; e < &g_Entities[0x20]; e++) {
            count += e->entityId && e->pfnUpdate == SatMariaFireballUpdate;
        }
        if (count >= 2) {
            return NULL;
        }
    }
    e = SatMariaFreeSlot(0);
    if (!e && bp == 90) {
        // Saturn kind 7 can use both ranges. The dragon needs 16 slots.
        e = SatMariaFreeSlot(1);
    }
    if (!e) {
        return NULL;
    }
    if (d[1] > 1 || d[5]) {
        e->pfnUpdate = SatMariaFactoryUpdate;
        e->flags = FLAG_KEEP_ALIVE_OFFCAMERA;
        e->params = bp;
        e->ext.factory.amount = d[1];
        e->ext.factory.nPerCycle = d[2] & 0x3F;
        e->ext.factory.isNonCritical = (d[2] >> 7) & 1;
        e->ext.factory.incParamsKind = (d[2] >> 6) & 1;
        e->ext.factory.tCycle = d[3];
        e->ext.factory.kind = d[4] & 7;
        e->ext.factory.delay = d[5];
        e->ext.factory.paramsBase = paramsBase;
    } else {
        e->pfnUpdate = SatMariaBlueprintUpdate(bp);
        e->params = paramsBase;
    }
    e->posX.val = SatMariaPlayer()->posX;
    e->posY.val = SatMariaPlayer()->posY;
    e->facingLeft = SatMariaPlayer()->facingLeft;
    return e;
}

#if defined(SAT_MARIA_PC_GFX_AVAILABLE) && SAT_MARIA_PC_GFX_AVAILABLE
#include "sat_maria_pc_gfx.h"
#ifdef USE_PLAYER_MARIA
extern void MarLoadGraphics(void);
#endif

s32 func_060AA608(FrameProperty* frameProps, AnimationFrame** anims);
static u16 s_SatMariaClut[16];
static short* s_SatMariaFrameSlots[0x200];

/* Palette 0x114: g_ClutIds[0x114] is GetClut(0x40, 0xF1) (func_800EAD7C).
 * The player graphics queued at a stage load (MarLoadGraphics, F_GAME)
 * write that row after the install, so SatMariaUpdate sends it each frame.
 * ponytail: 32 bytes a frame; upload only after a load if it ever costs. */
static u16 s_SatMariaFireballClut[16];
static u16 s_SatMariaFlaskClut[16];
static u16 s_SatMariaCrossClut[16];
static u16 s_SatMariaOwlClut[16];
static u16 s_SatMariaTurtleClut[16];
static u16 s_SatMariaDragonClut[16];
static u16 s_SatMariaKnuckleClut[16];
static u16 s_SatMariaShotClut[3][16];
static void SatMariaLoadClut(void) {
    RECT rect = {0x40, 0xF1, 16, 1};
    RECT fireball = {0xE0, 0xF1, 16, 1}; // g_ClutIds[0x11E]
    RECT flask = {0xF0, 0xF1, 16, 1};    // g_ClutIds[0x11F]
    RECT cross = {0xD0, 0xF1, 16, 1};    // g_ClutIds[0x11D]
    RECT owl = {0x50, 0xF1, 16, 1};      // g_ClutIds[0x115]
    RECT turtle = {0x60, 0xF1, 16, 1};   // g_ClutIds[0x116]
    RECT dragon = {0x70, 0xF1, 16, 1};   // g_ClutIds[0x117]
    RECT knuckle = {0x80, 0xF1, 16, 1};  // g_ClutIds[0x118]
    RECT shot = {0x90, 0xF1, 16, 1};     // g_ClutIds[0x119-0x11B]
    int i;
    LoadImage(&rect, (u_long*)s_SatMariaClut);
    LoadImage(&fireball, (u_long*)s_SatMariaFireballClut);
    LoadImage(&flask, (u_long*)s_SatMariaFlaskClut);
    LoadImage(&cross, (u_long*)s_SatMariaCrossClut);
    LoadImage(&owl, (u_long*)s_SatMariaOwlClut);
    LoadImage(&turtle, (u_long*)s_SatMariaTurtleClut);
    LoadImage(&dragon, (u_long*)s_SatMariaDragonClut);
    LoadImage(&knuckle, (u_long*)s_SatMariaKnuckleClut);
    for (i = 0; i < 3; i++, shot.x += 16) {
        LoadImage(&shot, (u_long*)s_SatMariaShotClut[i]);
    }
}

/* Saturn colour to PSX: same 5-5-5 layout; 0 stays transparent. */
static u16 SatMariaColour(const u8* be) {
    u16 c = SaturnMariaReadU16(be) & 0x7FFF;
    return c ? c | 0x8000 : 0;
}

/* The PRG copies the glow to CRAM and sets palette 79. On PC it replaces
 * Maria's CLUT until the next SatMariaLoadClut, one frame later; the PRG
 * sends it again every frame while the charge lasts. Entry 0 stays
 * transparent. */
void SatMariaSetChargeGlow(const u8* beColours) {
    RECT rect = {0x40, 0xF1, 16, 1};
    u16 glow[16];
    int i;

    glow[0] = s_SatMariaClut[0];
    for (i = 1; i < 16; i++) {
        glow[i] = SatMariaDisplayColour(SatMariaColour(beColours + i * 2));
    }
    LoadImage(&rect, (u_long*)glow);
}

/* Fireball graphics (func_060B9404 step 2: resource 0x060C6DBC).
 * MAR_W.CHR holds raw 4bpp images, high nibble first, in load order; the
 * fireball starts at 0xD360: images 0-3 the straight shot, 4-7 the diagonal
 * one, in the blue-white CLUT 0x060C6548 (the only CLUT of that resource). (tools/saturn/assets weapon.rs puts it at 0xC9E0: it misses that
 * the knuckle resource 0x060C6DC8, 2432 bytes, is loaded at 0x3AA0, before
 * the cross; SatMariaInstallCross lists the load order.) Images 0x060C656C: u8 w/2, u8 h/2, u16 offset in 8-byte units.
 * Frames 0x060C6524: one part each, pivot at +6/+8, image at +10.
 * Palette 0x060C6548 (count, then 16 colours). */
#define SAT_MARIA_FIREBALL_CHR_OFFSET 0xD360
#define SAT_MARIA_FIREBALL_CHR_SIZE 0x420
static struct {
    u16 count;
    SpritePart part;
} s_SatMariaFireballFrames[SAT_MARIA_FIREBALL_FRAMES];

static void SatMariaInstallFireball(void) {
    static u8 chr[SAT_MARIA_FIREBALL_CHR_SIZE];
    const u8* t = SAT_PRG(0x060C656C);
    const u8* f;
    s32 i, k, n, off, img, u, v;
    // Two columns on the player texture page, below slots 12/14/15
    // and to the left of the owl. Each image has its own rectangle.
    const s32 x0 = 0x222, y0 = 0x1B8;
    s32 y = y0;

    s_SatMariaFireballFrame0 = 0;
    if (FileReadToBuf(SOTN_DATA_DIR "/SATURN/MAR_W.CHR", chr,
                      SAT_MARIA_FIREBALL_CHR_OFFSET, sizeof(chr)) <
        (int)sizeof(chr)) {
        fprintf(stderr, "[satmaria] MAR_W.CHR missing: fireball not drawn\n");
        return;
    }
    for (i = 0; i < SAT_MARIA_FIREBALL_IMAGES; i++, t += 4) {
        RECT* r = &s_SatMariaFireballImages[i].rect;
        u8* pixels = (u8*)s_SatMariaFireballImages[i].pixels;
        if (i == SAT_MARIA_FIREBALL_IMAGES / 2) {
            y = y0;
        }
        r->x = x0 + i / (SAT_MARIA_FIREBALL_IMAGES / 2) * 7;
        r->y = y;
        r->w = t[0] / 2;
        r->h = t[1] * 2;
        n = r->w * r->h * 2;
        off = SaturnMariaReadU16(t + 2) * 8;
        if (t[0] % 2 || r->w < 1 || r->w > 6 || !r->h ||
            y + r->h >= 0x200 || n > (s32)sizeof(s_SatMariaFireballImages[i].pixels) ||
            off + n > (s32)sizeof(chr)) {
            return;
        }
        for (k = 0; k < n; k++) {
            pixels[k] = (u8)((chr[off + k] >> 4) | (chr[off + k] << 4));
        }
        y += r->h + 1;
    }
    t = SAT_PRG(0x060C656C);
    for (k = 1; k < SAT_MARIA_FIREBALL_FRAMES; k++) {
        f = SaturnMariaPrgSlotPtr(SAT_PRG(0x060C6524) + k * 4);
        if (!f || (img = SaturnMariaReadU16(f + 10)) >= SAT_MARIA_FIREBALL_IMAGES) {
            return;
        }
        const RECT* r = &s_SatMariaFireballImages[img].rect;
        u = (r->x & 0x3F) * 4;
        v = r->y & 0xFF;
        s_SatMariaFireballFrameImage[k] = img;
        s_SatMariaFireballFrames[k].count = 1;
        s_SatMariaFireballFrames[k].part = (SpritePart){
            .offsetx = SaturnMariaReadS16(f + 6) - t[img * 4],
            .offsety = SaturnMariaReadS16(f + 8) - t[img * 4 + 1],
            .width = r->w * 4,
            .height = r->h,
            .tileset = getTPage(0, 0, r->x, r->y) << 2,
            .left = u,
            .top = v,
            .right = u + r->w * 4,
            .bottom = v + r->h,
        };
        s_SatMariaFrameSlots[SAT_MARIA_FRAME_COUNT + k] =
            (short*)&s_SatMariaFireballFrames[k];
    }
    for (i = 0; i < 16; i++) {
        s_SatMariaFireballClut[i] = i ? SatMariaColour(SAT_PRG(0x060C6548 + 2 + i * 2)) : 0;
    }
    g_PlayerDraw[SAT_MARIA_CHARGED_DRAW].enableColorBlend = 0;
    g_PlayerDraw[SAT_MARIA_CHARGED_DRAW].flipX = 0;
    s_SatMariaFireballFrame0 = SAT_MARIA_FRAME_COUNT;
}

/* The flask (func_060B8B24 step 0: resource 0x060C6D74 = images 0x060C5CF8,
 * palette 0x060C5AF4). Frame 0x060C5A18[29] is image 19 (8x6, MAR_W.CHR
 * 0x1140) with its pivot at 0,0, in palette bank 6 (flags 0x600). Image slot: after Maria's images;
 * frame slot: after the 9 fireball frames. */
static void SatMariaInstallFlask(void) {
    static u8 g[4 + 8 * 6 / 2];
    static short frame[4];
    const u8* t = SAT_PRG(0x060C5CF8 + 19 * 4);
    s32 k, n = 2 * t[0] * t[1];
    PlayerDraw* draw = &g_PlayerDraw[SAT_MARIA_FLASK_DRAW];
    s32 img = 256 + SAT_MARIA_IMAGE_COUNT;

    s_SatMariaFlaskFrame = 0;
    if (n != (s32)sizeof(g) - 4 ||
        FileReadToBuf(SOTN_DATA_DIR "/SATURN/MAR_W.CHR", g + 4,
                      SaturnMariaReadU16(t + 2) * 8, n) < n) {
        fprintf(stderr, "[satmaria] MAR_W.CHR flask missing: not drawn\n");
        return;
    }
    g[0] = t[0] * 2;
    g[1] = t[1] * 2;
    g[2] = g[3] = 0;
    for (k = 4; k < (s32)sizeof(g); k++) {
        g[k] = (u8)((g[k] >> 4) | (g[k] << 4));
    }
    g_PlOvlSpritesheet[img] = g;
    frame[0] = (short)(img | 0x8000);
    frame[1] = -t[0];
    frame[2] = -t[1];
    s_SatMariaFrameSlots[SAT_MARIA_FRAME_COUNT + SAT_MARIA_FIREBALL_FRAMES] = frame;
    for (k = 0; k < 16; k++) { // bank 6: frame flags 0x600
        s_SatMariaFlaskClut[k] =
            k ? SatMariaColour(SAT_PRG(0x060C5AF4 + 2 + (6 * 16 + k) * 2)) : 0;
    }
    draw->enableColorBlend = 0;
    draw->flipX = 0;
    s_SatMariaFlaskFrame = SAT_MARIA_FRAME_COUNT + SAT_MARIA_FIREBALL_FRAMES;
}

/* The cross (func_060B7A48 step 0: resource 0x060C6D98 = images 0x060C5FB8,
 * palette 0x060C5F74 bank 0; MAR_W.CHR 0x4420). MAR_W.CHR holds the
 * resources in this load order: 0x060C6D74 at 0, 6D80 0x1780, 6D8C 0x1A80,
 * 6DC8 (knuckle) 0x3AA0, 6D98 (cross) 0x4420, 6DA4 0x4B20, 6DB0 0x6360,
 * 6DBC (fireball) 0xD360, 6DD4 0xD780, 6DE0 0xDA60, 6DEC 0xEE60, 6DF8
 * 0xFE40; each starts where the last image table end mark of the one
 * before points, and the last ends at the file size 0x111C0.
 * Frames 0x060C5F40[1-8]: u16 flags at +4 (0x30 = flipped both ways),
 * pivot at +6/+8, image (0-4, 24x20) at +10. A flipped frame gets its own
 * reversed copy of the image. Image slots after the flask, frame slots
 * after the flask frame. */
#define SAT_MARIA_CROSS_CHR 0x4420
#define SAT_MARIA_CROSS_FRAMES 8
static void SatMariaInstallCross(void) {
    static u8 gfx[SAT_MARIA_CROSS_FRAMES][4 + 24 * 20 / 2];
    static short frames[SAT_MARIA_CROSS_FRAMES][4];
    s32 img0 = 256 + SAT_MARIA_IMAGE_COUNT + 1;
    s32 frame0 = SAT_MARIA_FRAME_COUNT + SAT_MARIA_FIREBALL_FRAMES + 1;
    s32 i, k, n, img, flags;
    const u8* f;
    const u8* t;
    u8* g;

    s_SatMariaCrossFrame0 = 0;
    for (i = 0; i < SAT_MARIA_CROSS_FRAMES; i++) {
        g = gfx[i];
        f = SaturnMariaPrgSlotPtr(SAT_PRG(0x060C5F40) + (i + 1) * 4);
        img = f ? SaturnMariaReadU16(f + 10) : 99;
        flags = f ? SaturnMariaReadU16(f + 4) & 0x30 : 0;
        t = SAT_PRG(0x060C5FB8 + img * 4);
        n = 2 * t[0] * t[1];
        if (img > 4 || (flags && flags != 0x30) || n != (s32)sizeof(gfx[0]) - 4 ||
            FileReadToBuf(SOTN_DATA_DIR "/SATURN/MAR_W.CHR", g + 4,
                          SAT_MARIA_CROSS_CHR + SaturnMariaReadU16(t + 2) * 8,
                          n) < n) {
            fprintf(stderr, "[satmaria] MAR_W.CHR cross missing: not drawn\n");
            return;
        }
        g[0] = t[0] * 2;
        g[1] = t[1] * 2;
        g[2] = g[3] = 0;
        for (k = 4; k < n + 4; k++) { // Saturn: high nibble first
            g[k] = (u8)((g[k] >> 4) | (g[k] << 4));
        }
        if (flags) { // both ways: the pixels in reverse order
            for (k = 0; k < n / 2; k++) {
                u8 b = g[4 + k];
                g[4 + k] = (u8)((g[3 + n - k] >> 4) | (g[3 + n - k] << 4));
                g[3 + n - k] = (u8)((b >> 4) | (b << 4));
            }
        }
        g_PlOvlSpritesheet[img0 + i] = g;
        frames[i][0] = (short)((img0 + i) | 0x8000);
        frames[i][1] = SaturnMariaReadS16(f + 6) - t[0];
        frames[i][2] = SaturnMariaReadS16(f + 8) - t[1];
        s_SatMariaFrameSlots[frame0 + i] = frames[i];
    }
    for (k = 0; k < 16; k++) {
        s_SatMariaCrossClut[k] = k ? SatMariaColour(SAT_PRG(0x060C5F74 + 2 + k * 2)) : 0;
    }
    s_SatMariaCrossFrame0 = frame0 - 1; // anim pose 1 is frame 1
}

/* The PS1 book of the Bible (DRA EntitySubwpnBible: tpage 0x1E, u 0x98,
 * v 0xD8) and the stopwatch (v 0xC0), both 16x24, CLUT 0x17F. F_GAME.BIN
 * puts them in tile block 27 (VRAM x 0x3A0, y 384; LoadStageTileset), row
 * v - 0x80, halfword 6. Sprite n gets the image and frame slots after the
 * cross. Returns the frame, or NULL when F_GAME.BIN is missing. */
static short* SatMariaInstallFGame(s32 n, s32 row, s32* slotOut) {
    static u8 rows[24 * 64];
    static u8 g[2][4 + 16 * 24 / 2];
    static short frame[2][4];
    s32 img = 256 + SAT_MARIA_IMAGE_COUNT + 1 +
              SAT_MARIA_CROSS_FRAMES + n;
    s32 slot = SAT_MARIA_FRAME_COUNT + SAT_MARIA_FIREBALL_FRAMES + 1 +
               SAT_MARIA_CROSS_FRAMES + n;
    s32 y;

    *slotOut = 0;
    if (FileReadToBuf(SOTN_DATA_DIR "/BIN/F_GAME.BIN", rows,
                      27 * 0x2000 + row * 64, sizeof(rows)) < (s32)sizeof(rows)) {
        fprintf(stderr, "[satmaria] F_GAME.BIN sub-weapon art missing: not drawn\n");
        return NULL;
    }
    g[n][0] = 16;
    g[n][1] = 24;
    g[n][2] = g[n][3] = 0;
    for (y = 0; y < 24; y++) { // PS1 4bpp: the PC sheet layout already
        memcpy(g[n] + 4 + y * 8, rows + y * 64 + 6 * 2, 8);
    }
    g_PlOvlSpritesheet[img] = g[n];
    frame[n][0] = (short)(img | 0x8000);
    frame[n][1] = -8;
    frame[n][2] = -12;
    s_SatMariaFrameSlots[slot] = frame[n];
    *slotOut = slot;
    return frame[n];
}

/* One image of a MAR_W.CHR spell resource (resource table 0x060C6E18):
 * t is its entry (u8 w/2, u8 h/2, u16 offset in 8-byte units from chr).
 * flags 0x10 flips X, 0x20 flips Y. The image goes to sheet slot *img and
 * a frame centred on cx, cy to frame slot *slot; both move on. Returns 0
 * when MAR_W.CHR is missing. */
static u8 s_SatMariaChrPool[0x10000];
static s32 s_SatMariaChrUsed;
static short s_SatMariaChrFrames[64][4];
static s32 s_SatMariaChrFramesUsed;
static s32 SatMariaChrSprite(u32 chr, const u8* t, s32 flags, s32 cx, s32 cy,
                             s32* img, s32* slot) {
    s32 w = t[0] * 2, h = t[1] * 2, len = t[0] * h;
    s32 k, x, y;
    u8* g = s_SatMariaChrPool + s_SatMariaChrUsed;
    short* frame;
    u8 b;

    if (s_SatMariaChrUsed + 4 + len > (s32)sizeof(s_SatMariaChrPool) ||
        s_SatMariaChrFramesUsed >= LEN(s_SatMariaChrFrames) ||
        FileReadToBuf(SOTN_DATA_DIR "/SATURN/MAR_W.CHR", g + 4,
                      chr + SaturnMariaReadU16(t + 2) * 8, len) < len) {
        fprintf(stderr, "[satmaria] MAR_W.CHR 0x%X missing: not drawn\n", chr);
        return 0;
    }
    s_SatMariaChrUsed += 4 + len;
    g[0] = w;
    g[1] = h;
    g[2] = g[3] = 0;
    g += 4;
    for (k = 0; k < len; k++) { // Saturn: high nibble first
        g[k] = (u8)((g[k] >> 4) | (g[k] << 4));
    }
    for (y = 0; y < h && (flags & 0x10); y++) {
        for (x = 0; x < w / 4; x++) {
            b = g[y * w / 2 + x];
            g[y * w / 2 + x] = (u8)((g[y * w / 2 + w / 2 - 1 - x] >> 4) |
                                    (g[y * w / 2 + w / 2 - 1 - x] << 4));
            g[y * w / 2 + w / 2 - 1 - x] = (u8)((b >> 4) | (b << 4));
        }
    }
    for (y = 0; y < h / 2 && (flags & 0x20); y++) {
        for (x = 0; x < w / 2; x++) {
            b = g[y * w / 2 + x];
            g[y * w / 2 + x] = g[(h - 1 - y) * w / 2 + x];
            g[(h - 1 - y) * w / 2 + x] = b;
        }
    }
    g_PlOvlSpritesheet[*img] = g - 4;
    frame = s_SatMariaChrFrames[s_SatMariaChrFramesUsed++];
    frame[0] = (short)(*img | 0x8000);
    frame[1] = cx - t[0];
    frame[2] = cy - t[1];
    s_SatMariaFrameSlots[*slot] = frame;
    ++*img;
    ++*slot;
    return 1;
}

/* Palette bank n (16 colours after the u16 count) of a resource. */
static void SatMariaChrClut(u32 pal, s32 bank, u16* clut) {
    s32 k;

    for (k = 0; k < 16; k++) {
        clut[k] = k ? SatMariaColour(SAT_PRG(pal + 2 + (bank * 16 + k) * 2)) : 0;
    }
}

/* Frames 1..n-1 of a PRG frame table, one part each: flags +4, centre
 * +6/+8, image +10 of the table images. Returns the frame of Saturn frame
 * 0, or 0 when MAR_W.CHR is missing. */
static s32 SatMariaInstallChr(u32 chr, u32 images, u32 frames, s32 n, u32 pal,
                              u16* clut, s32* img, s32* slot) {
    s32 frame0 = *slot - 1;
    s32 i;
    const u8* f;

    for (i = 1; i < n; i++) {
        f = SaturnMariaPrgSlotPtr(SAT_PRG(frames) + i * 4);
        if (!f || f[0] != 1 ||
            !SatMariaChrSprite(chr, SAT_PRG(images) + SaturnMariaReadU16(f + 10) * 4,
                               SaturnMariaReadU16(f + 4),
                               SaturnMariaReadS16(f + 6),
                               SaturnMariaReadS16(f + 8), img, slot)) {
            return 0;
        }
    }
    SatMariaChrClut(pal, 0, clut);
    return frame0;
}

/* The Guardian Knuckle fist (resource 0x060C6DC8: images 0x060C67D8,
 * palette 0x060C67B4; MAR_W.CHR 0x3AA0, 0x980 bytes). Frames 1-15 of
 * 0x060C6770 have 3-4 parts (flags +0, centre +2/+4, image +6, 8 bytes
 * each, from +4); the PC frame has one image, so the parts are drawn into
 * one image of the frame's bounding box, later parts on top.
 * ponytail: part order on top not checked against the Saturn VDP1 order. */
#define SAT_MARIA_KNUCKLE_CHR 0x3AA0
#define SAT_MARIA_KNUCKLE_CHR_SIZE 0x980
static s32 SatMariaInstallKnuckle(s32* img, s32* slot) {
    static u8 chr[SAT_MARIA_KNUCKLE_CHR_SIZE];
    s32 frame0 = *slot - 1;
    s32 i, j, x, y, x0, y0, x1, y1, w, h, pw, ph, ox, oy, fl, v, d;
    const u8* f;
    const u8* p;
    const u8* t;
    const u8* src;
    u8* g;
    short* frame;

    if (FileReadToBuf(SOTN_DATA_DIR "/SATURN/MAR_W.CHR", chr,
                      SAT_MARIA_KNUCKLE_CHR, sizeof(chr)) < (s32)sizeof(chr)) {
        fprintf(stderr, "[satmaria] MAR_W.CHR knuckle missing: not drawn\n");
        return 0;
    }
    for (i = 1; i < 16; i++) {
        f = SaturnMariaPrgSlotPtr(SAT_PRG(0x060C6770) + i * 4);
        if (!f) {
            return 0;
        }
        x0 = y0 = 0x7FFF;
        x1 = y1 = -0x7FFF;
        for (j = 0; j < f[0]; j++) {
            p = f + 4 + j * 8;
            t = SAT_PRG(0x060C67D8) + SaturnMariaReadU16(p + 6) * 4;
            ox = SaturnMariaReadS16(p + 2);
            oy = SaturnMariaReadS16(p + 4);
            x0 = ox - t[0] < x0 ? ox - t[0] : x0;
            y0 = oy - t[1] < y0 ? oy - t[1] : y0;
            x1 = ox + t[0] > x1 ? ox + t[0] : x1;
            y1 = oy + t[1] > y1 ? oy + t[1] : y1;
        }
        w = (x1 - x0 + 7) & ~7;
        h = y1 - y0;
        if (s_SatMariaChrUsed + 4 + w * h / 2 > (s32)sizeof(s_SatMariaChrPool) ||
            s_SatMariaChrFramesUsed >= LEN(s_SatMariaChrFrames)) {
            return 0;
        }
        g = s_SatMariaChrPool + s_SatMariaChrUsed;
        s_SatMariaChrUsed += 4 + w * h / 2;
        memset(g, 0, 4 + w * h / 2);
        g[0] = w;
        g[1] = h;
        for (j = 0; j < f[0]; j++) {
            p = f + 4 + j * 8;
            t = SAT_PRG(0x060C67D8) + SaturnMariaReadU16(p + 6) * 4;
            fl = SaturnMariaReadU16(p);
            pw = t[0] * 2;
            ph = t[1] * 2;
            ox = SaturnMariaReadS16(p + 2) - t[0] - x0;
            oy = SaturnMariaReadS16(p + 4) - t[1] - y0;
            src = chr + SaturnMariaReadU16(t + 2) * 8;
            for (y = 0; y < ph; y++) {
                for (x = 0; x < pw; x++) {
                    v = src[(y * pw + x) / 2]; // Saturn: high nibble first
                    v = x & 1 ? v & 15 : v >> 4;
                    if (!v) {
                        continue;
                    }
                    d = ((oy + (fl & 0x20 ? ph - 1 - y : y)) * w + ox +
                         (fl & 0x10 ? pw - 1 - x : x));
                    g[4 + d / 2] = d & 1 ? (g[4 + d / 2] & 15) | (v << 4)
                                         : (g[4 + d / 2] & 0xF0) | v;
                }
            }
        }
        g_PlOvlSpritesheet[*img] = g;
        frame = s_SatMariaChrFrames[s_SatMariaChrFramesUsed++];
        frame[0] = (short)(*img | 0x8000);
        frame[1] = x0;
        frame[2] = y0;
        s_SatMariaFrameSlots[*slot] = frame;
        ++*img;
        ++*slot;
    }
    SatMariaChrClut(0x060C67B4, 0, s_SatMariaKnuckleClut);
    return frame0;
}

/* Charged shot art (resource 0x060C6D74, MAR_W.CHR 0): frames 1-12 of
 * 0x060C5A18 and frame 16, at PC frame s_SatMariaShotFrame0 + n. Banks 0,
 * 1 and 3 of palette 0x060C5AF4 go to CLUTs 0x119-0x11B. */
static s32 SatMariaInstallShots(s32* img, s32* slot) {
    s32 frame0 = SatMariaInstallChr(0, 0x060C5CF8, 0x060C5A18, 13, 0x060C5AF4,
                                    s_SatMariaShotClut[0], img, slot);
    const u8* f = SaturnMariaPrgSlotPtr(SAT_PRG(0x060C5A18) + 16 * 4);

    if (!frame0 || !f) {
        return 0;
    }
    *slot = frame0 + 16; // Saturn frames 13-15 are not used by 93/94
    if (!SatMariaChrSprite(0, SAT_PRG(0x060C5CF8) + SaturnMariaReadU16(f + 10) * 4,
                           SaturnMariaReadU16(f + 4), SaturnMariaReadS16(f + 6),
                           SaturnMariaReadS16(f + 8), img, slot)) {
        return 0;
    }
    SatMariaChrClut(0x060C5AF4, 1, s_SatMariaShotClut[1]);
    SatMariaChrClut(0x060C5AF4, 3, s_SatMariaShotClut[2]);
    return frame0;
}

static void SatMariaInstallGfx(void) {
    PlayerDraw* draw;
    Entity* e;
    int i;
    s32 img, slot;

    for (i = 0; i < SAT_MARIA_IMAGE_COUNT; i++) {
        g_PlOvlSpritesheet[256 + i] = (u8*)g_SatMariaSpriteSheet[i];
    }
    for (i = 0; i < LEN(s_SatMariaFrameSlots); i++) {
        s_SatMariaFrameSlots[i] = i < SAT_MARIA_FRAME_COUNT
                                      ? g_SatMariaFrames[i]
                                      : g_SatMariaFrames[1];
    }
    SatMariaInstallFireball();
    SatMariaInstallFlask();
    SatMariaInstallCross();
    SatMariaInstallFGame(0, 0xD8 - 0x80, &s_SatMariaBibleFrame);
    s_SatMariaWatchFrame =
        SatMariaInstallFGame(1, 0xC0 - 0x80, &s_SatMariaWatchSlot);
    s_SatMariaChrUsed = s_SatMariaChrFramesUsed = 0;
    img = 256 + SAT_MARIA_IMAGE_COUNT + 1 +
          SAT_MARIA_CROSS_FRAMES + 2;
    slot = SAT_MARIA_FRAME_COUNT + SAT_MARIA_FIREBALL_FRAMES + 1 +
           SAT_MARIA_CROSS_FRAMES + 2;
    s_SatMariaOwlFrame0 = SatMariaInstallChr(0xEE60, 0x060C6BB8, 0x060C6B5C, 13,
                                             0x060C6B94, s_SatMariaOwlClut,
                                             &img, &slot);
    s_SatMariaTurtleFrame0 = SatMariaInstallChr(0xD780, 0x060C695C, 0x060C68E8,
                                                19, 0x060C6938,
                                                s_SatMariaTurtleClut, &img,
                                                &slot);
    s_SatMariaDragonFrame0 = slot;
    if (!SatMariaChrSprite(0xFE40, SAT_PRG(0x060C6D50 + 3 * 4), 0, 0, 0, &img,
                           &slot) ||
        !SatMariaChrSprite(0xFE40, SAT_PRG(0x060C6D50 + 4 * 4), 0, 0, 0, &img,
                           &slot)) {
        s_SatMariaDragonFrame0 = 0;
    }
    SatMariaChrClut(0x060C6D0C, 1, s_SatMariaDragonClut);
    s_SatMariaKnuckleFrame0 = SatMariaInstallKnuckle(&img, &slot);
    s_SatMariaShotFrame0 = SatMariaInstallShots(&img, &slot);
    g_PlayerDraw[SAT_MARIA_OWL_DRAW].enableColorBlend = 0;
    g_PlayerDraw[SAT_MARIA_OWL_DRAW].flipX = 0;
    // Slot 13 shares VRAM 0x221,0x101 with ghost slot 1 (InitRenderer);
    // 0x231,0x181 (60x127 px, same tpage) is free.
    g_PlayerDraw[SAT_MARIA_OWL_DRAW].rect0.x = 0x231;
    g_PlayerDraw[SAT_MARIA_OWL_DRAW].rect0.y = 0x181;
    g_PlayerDraw[SAT_MARIA_TURTLE_DRAW].enableColorBlend = 0;
    g_PlayerDraw[SAT_MARIA_TURTLE_DRAW].flipX = 0;
    g_api.o.spriteBanks[0x10] = (SpriteParts**)s_SatMariaFrameSlots;
    for (i = 0; i < 16; i++) {
        s_SatMariaClut[i] = SatMariaDisplayColour(g_SatMariaPalette[i]);
    }
    SatMariaLoadClut();
#ifdef USE_PLAYER_MARIA
    MarLoadGraphics();
#endif
    for (i = 0; i < 4; i++) {
        draw = &g_PlayerDraw[i];
        draw->enableColorBlend = 0;
        draw->flipX = 0;
        draw->r0 = draw->g0 = draw->b0 = 0x80;
        draw->r1 = draw->g1 = draw->b1 = 0x80;
        draw->r2 = draw->g2 = draw->b2 = 0x80;
        draw->r3 = draw->g3 = draw->b3 = 0x80;
    }
    for (i = 0, e = &g_Entities[1]; i < 3; i++, e++) {
        memset(e, 0, sizeof(*e));
        e->animSet = 0x8010;
        e->unk5A = i + 1;
        e->palette = SAT_MARIA_PC_PAL;
        e->flags = FLAG_UNK_20000 | FLAG_POS_CAMERA_LOCKED;
    }
    fprintf(stderr, "[satmaria] installed %d sprites and %d frames\n",
            SAT_MARIA_IMAGE_COUNT, SAT_MARIA_FRAME_COUNT);
}

/* func_060AA260 tints the Saturn ghost sprites; the PC draws them like the
 * PS1 MarUpdateAfterImages (src/maria/pl_utils.c): entities 1-3 with the
 * colour in g_PlayerDraw[1-3]. */
static void SatMariaGhostsToPc(void) {
    int i;

    for (i = 0; i < 3; i++) {
        const SatMariaGhost* g = &g_SatMariaGhosts[i];
        Entity* e = &g_Entities[1 + i];
        PlayerDraw* d = &g_PlayerDraw[1 + i];

        e->animSet = 0x8010;
        e->unk5A = i + 1;
        e->palette = SAT_MARIA_PC_PAL;
        e->posX.i.hi = g->x;
        e->posY.i.hi = g->y;
        e->animCurFrame = (u32)g->frame < SAT_MARIA_FRAME_COUNT ? g->frame : 0;
        e->facingLeft = g->facing;
        // Approximate the Saturn Gouraud + colour calculation with PS1
        // half-blend for newer copies and quarter-add for fading copies.
        // Keep blue at neutral modulation as red and green fade out.
        e->blendMode = g->blend ? BLEND_QUARTER : BLEND_TRANSP;
        e->zPriority = g_Entities[0].zPriority - 2 - g->age;
        d->r0 = d->r1 = d->r2 = d->r3 = g->r;
        d->g0 = d->g1 = d->g2 = d->g3 = g->r;
        d->b0 = d->b1 = d->b2 = d->b3 = 0x80;
        d->enableColorBlend = 1;
        d->flipX = g_SatMariaFlips[e->animCurFrame] ? 2 : 0;
    }
}
#else
void SatMariaSetChargeGlow(const u8* beColours) { (void)beColours; }
#endif

/* The private array and the live entities are separate. Copy each field
 * explicitly; never alias the two arrays. */
static void SatMariaEntityToPc(void) {
    SatMariaEntity* s = SatMariaPlayer();
    Entity* p = &g_Entities[0];

    p->posX.val = s->posX;
    p->posY.val = s->posY;
    p->velocityX = s->velocityX;
    p->velocityY = s->velocityY;
    p->hitboxOffX = s->hitboxOffX;
    p->hitboxOffY = s->hitboxOffY;
    p->facingLeft = s->facingLeft;
    // Saturn palette 0 is Maria's normal one; 79 is the charge glow, which
    // SatMariaSetChargeGlow writes into her PC CLUT.
    p->palette = (s->palette == 0 || s->palette == 79) ? SAT_MARIA_PC_PAL
                                                       : s->palette;
    p->drawFlags = s->drawFlags;
    p->scaleX = s->scaleX;
    p->scaleY = s->scaleY;
    p->rotate = s->rotate;
    p->step = s->step;
    p->step_s = s->step_s;
    p->params = s->params;
    p->entityRoomIndex = s->entityRoomIndex;
    p->flags = s->flags;
    p->enemyId = s->enemyId;
    p->hitboxState = s->hitboxState;
    p->hitPoints = s->hitPoints;
    p->attack = s->attack;
    p->attackElement = s->attackElement;
    p->hitParams = s->hitParams;
    p->hitboxWidth = s->hitboxWidth;
    p->hitboxHeight = s->hitboxHeight;
    p->hitFlags = s->hitFlags;
    p->nFramesInvincibility = s->nFramesInvincibility;
    p->pose = s->pose;
    p->poseTimer = s->poseTimer;
    p->animSet = s->animSet;
    p->animCurFrame = s->animCurFrame;
    p->stunFrames = s->stunFrames;
    p->unk5A = (u16)s->unk56;
    p->primIndex = s->primIndex;
    p->zPriority = s->zPriority;
    p->unk68 = s->unk68;
    p->hitEffect = s->hitEffect;
    p->opacity = s->opacity;
}

static SatMariaEntity s_SatMariaAttacker;

/* Only the fields the PC game loop writes on the player: position (rooms,
 * warps), movement, step and the hit result. The drawing and animation
 * fields belong to the Saturn code. A stage load clears the PC entity
 * (DestroyEntitiesFromIndex) after the Saturn init has set them, so a copy
 * back would zero zPriority and the animation every load. */
static void SatMariaPcToEntity(void) {
    Entity* p = &g_Entities[0];
    SatMariaEntity* s = SatMariaPlayer();

    s->posX = p->posX.val;
    s->posY = p->posY.val;
    s->velocityX = p->velocityX;
    s->velocityY = p->velocityY;
    s->facingLeft = p->facingLeft;
    s->step = p->step;
    s->step_s = p->step_s;
    s->params = p->params;
    s->entityRoomIndex = p->entityRoomIndex;
    s->flags = p->flags;
    s->enemyId = p->enemyId;
    s->hitboxState = p->hitboxState;
    s->hitPoints = p->hitPoints;
    s->attack = p->attack;
    s->attackElement = p->attackElement;
    s->hitParams = p->hitParams;
    s->hitboxWidth = p->hitboxWidth;
    s->hitboxHeight = p->hitboxHeight;
    s->hitFlags = p->hitFlags;
    s->nFramesInvincibility = p->nFramesInvincibility;
    s->stunFrames = p->stunFrames;
    s->hitEffect = p->hitEffect;

    s->unkB4 = NULL;
    if (p->hitParams && p->unkB8) {
        const Entity* attacker = p->unkB8;
        s_SatMariaAttacker.posX = attacker->posX.val;
        s_SatMariaAttacker.velocityX = attacker->velocityX;
        s_SatMariaAttacker.hitboxOffX = attacker->hitboxOffX;
        s_SatMariaAttacker.facingLeft = attacker->facingLeft;
        s->unkB4 = &s_SatMariaAttacker;
    }
}

static void SatMariaInit(u16 params) {
    s_NextPrim = 0;
    func_060A5208(params);
}

void InitPlayerMariaSaturn(void) {
    SaturnMariaLoadPrg();
#if defined(SAT_MARIA_PC_GFX_AVAILABLE) && SAT_MARIA_PC_GFX_AVAILABLE
    SatMariaInstallGfx();
#endif
    // The wrapper mirrors the PC and Saturn player entities around the update.
    g_PlOvl.D_8013C000 = SatMariaUpdate;
    g_PlOvl.D_8013C004 = SatMariaInit;
    g_PlOvl.D_8013C008 = func_060AC604;
    g_PlOvl.GetPlayerSensor = SatMariaGetPlayerSensorPc;
    fprintf(stderr, "[satmaria] player 3 ready\n");
}

/* Saturn step 12 (func_060A7DF4) is a stub, so the PC runs the grab here
 * like the PS1 MarStepBossGrab (src/maria/pl_steps.c:755-801). Maria stays
 * still while held: the grabber moves her (Akmodan II) or counts her
 * velocity (Darkwing Bat, e_darkwing_bat.c:122,151). Returns 1 while held. */
#define SAT_MARIA_GRAB_TIMEOUT 600
static int SatMariaGrab(void) {
    static u16 s_LastState;
    static int s_StateFrames;
    static int s_Held;
    Entity* p = &g_Entities[0];
    DamageParam damage = {0};

    if (g_Player.grabState != s_LastState) {
        s_LastState = g_Player.grabState;
        s_StateFrames = 0;
    }
    switch (g_Player.grabState) {
    case GRAB_NONE:
        if (!s_Held) {
            return 0;
        }
        // The grabber cleared the grab without a release (Wraith,
        // e_mod_wraith.c:352,385). The PS1 MarStepBossGrab sends her to
        // PL_S_HIT step_s 1 (pl_steps.c:798-801): a hit without damage.
        s_Held = 0;
        SatMariaClearHitTimer();
        p->hitParams = DAMAGEKIND_3;
        p->hitPoints = 0;
        return 0;
    case GRAB_START:
        p->velocityX = p->velocityY = 0;
        g_Player.grabState = GRAB_HELD;
        break;
    case GRAB_DAMAGE:
        damage.damageKind = DAMAGEKIND_1;
        damage.damageTaken = g_Player.grabDamage;
        if (!CalcPlayerDamage(&damage)) {
            g_Player.grabState = GRAB_HELD;
            break;
        }
        g_Player.grabDamage = 0; // deadly: the hit below runs the death step
        /* fallthrough */
    case GRAB_RELEASE:
        // The normal hit (step 10) knocks her free. It skips the i-frames,
        // as the PS1 sets PL_S_HIT directly.
        g_Player.grabState = GRAB_NONE;
        s_Held = 0;
        SatMariaClearHitTimer();
        p->hitParams = DAMAGEKIND_3;
        p->hitPoints = g_Player.grabDamage;
        return 0;
    }
    // ponytail: a grabber that dies or leaves without a reset would hold
    // her forever; free her after 10 s without a grab state change.
    if (++s_StateFrames > SAT_MARIA_GRAB_TIMEOUT) {
        g_Player.grabState = GRAB_NONE;
        s_Held = 0;
        return 0;
    }
    // The Saturn update is skipped, so drop contacts as its end would.
    s_Held = 1;
    p->hitParams = 0;
    p->hitPoints = 0;
    return 1;
}

/* Run one Saturn player update, then mirror the fields the PC renderer and
 * game loop read. The game loop calls it once per frame (g_PlOvl.D_8013C000).
 * maria_saturn_c.c reads g_SaturnMariaCurrentEntity, not the PC
 * g_CurrentEntity (saturn_maria_pc.h), so set that one. */
void SatMariaUpdate(void) {
    static int s_PlayerInitDone;
    SatMariaEntity* s = SatMariaPlayer();

    // A character change reloads the stage but does not call the Saturn init
    // callback. Run it once here so the afterimage entities have sprites.
    if (!s_PlayerInitDone) {
        InitPlayerMariaSaturn();
        SatMariaInit(0);
#if defined(SAT_MARIA_PC_GFX_AVAILABLE) && SAT_MARIA_PC_GFX_AVAILABLE
        // The stage reload replaces g_api, so install the bank again.
        SatMariaInstallGfx();
#endif
        s_PlayerInitDone = 1;
    }
#if defined(SAT_MARIA_PC_GFX_AVAILABLE) && SAT_MARIA_PC_GFX_AVAILABLE
    g_api.o.spriteBanks[0x10] = (SpriteParts**)s_SatMariaFrameSlots;
    SatMariaLoadClut();
#endif
    // A save made before her Saturn stats (InitStatsAndGear, 5F60C.c), or a
    // hero switch, brings smaller maxima: raise them to the Saturn start
    // values once. They only grow from there.
    if (g_Status.hpMax < SAT_MARIA_HP_MAX) {
        g_Status.hp = g_Status.hpMax = SAT_MARIA_HP_MAX;
    }
    if (g_Status.mpMax < SAT_MARIA_MP_MAX) {
        g_Status.mp = g_Status.mpMax = SAT_MARIA_MP_MAX;
    }
    if (g_Status.heartsMax < SAT_MARIA_HEARTS_MAX) {
        g_Status.heartsMax = SAT_MARIA_HEARTS_MAX;
    }
    // Potions set the PC heal request; the PSX players apply it the same way.
    if (g_Player.healKind) {
        g_Status.hp += g_Player.healAmount;
        func_800FE8F0();
        CreateHPNumMove(g_Player.healAmount, 1);
        if (g_Status.hp > g_Status.hpMax) {
            g_Status.hp = g_Status.hpMax;
        }
        g_Player.healKind = 0;
    }
    if (SatMariaGrab()) {
        return;
    }
    SatMariaPcToEntity();
    if (!s->unk0) {
        s->unk0 = CreateSpriteObject(0, 0, NULL, 1);
    }
    s->palette = SAT_MARIA_PC_PAL;
    s->animSet = 0x8010;
    g_SaturnMariaCurrentEntity = s;
    SatMariaMain(g_Player.grabState);
    SatMariaEntityToPc();
#if defined(SAT_MARIA_PC_GFX_AVAILABLE) && SAT_MARIA_PC_GFX_AVAILABLE
    SatMariaGhostsToPc();
#endif
}

u32* SatMariaSimulatedPad(void) { return &g_Player.padSim; }
/* Host 0x32C is Saturn unk32C[0], which maria_saturn_c.c never uses. */
s32* SatMariaPcDemoTimer(void) { return &g_Player.demo_timer; }

void SatMariaSetPcDeathStatus(u32 status) {
    // Saturn PlayerState stores status at a different offset. The stage
    // reads DEAD and the game engine reads the death animation end bit.
    const u32 deathFlags = PLAYER_STATUS_DEAD | PLAYER_STATUS_UNK80000;
    g_Player.status = (g_Player.status & ~deathFlags) | (status & deathFlags);
}

void SatMariaHitTest(int damage, int deadly) {
    SatMariaEntity* s = SatMariaPlayer();
    SatMariaPcToEntity();
    memset(&s_SatMariaAttacker, 0, sizeof(s_SatMariaAttacker));
    s_SatMariaAttacker.posX = s->posX - 0x180000;
    s_SatMariaAttacker.velocityX = -0x10000;
    s->unkB4 = &s_SatMariaAttacker;
    if (deadly) {
        g_Status.hp = 0;
    }
    s->hitParams = DAMAGEKIND_3;
    s->hitPoints = (s16)damage;
    g_SaturnMariaCurrentEntity = s;
    SatMariaRunHitTest((u16)damage);
    SatMariaEntityToPc();
    fprintf(stderr, "[satmaria] hit test: %d damage, step %d, hp %d\n",
            damage, g_Entities[0].step, g_Status.hp);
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
/* The map painter touches 257 scanlines of 160 bytes each. */
u8 DAT_002B2000[257 * 160];
SAT_DATA(DAT_0605AEC0);
SAT_DATA(DAT_0605C6E4);
SAT_DATA(DAT_0605cd70);
SAT_DATA(DAT_060D2918);
SAT_DATA(DAT_060D2A94);
SAT_DATA(DAT_060D2B04);
s32 DMA_CpuResult(void) { return 0; }
SAT_DATA(D_060D2914);
SAT_DATA(D_609985A);
SAT_DATA(Scl_s_reg);
SAT_DATA(SpGourTbl);
SAT_DATA(d_0605DB60);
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
SAT_DATA(g_MariaCastleMapState);
/* 16.16 offsets from the player position: 0, -8 and -16 px. */
s32 g_MariaCollisionProbeYOffsets[] = {0, -8 * 0x10000, -16 * 0x10000};
/* The death effect indexes 80 rows of 64 bytes (5120), more than SAT_DATA
 * gives. The Saturn data (deathgfx.c) is a leftover; step 2 of the death
 * resets the cursor and row count before the effect clears nibbles. */
u8 g_MariaDeathEffectBuffer[80][64];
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
/* They return 0, the "nothing started" answer. */
#define SAT_STUB(name) s32 name(void) { SaturnMariaLogStub(#name); return 0; }
void DMA_CpuMemCopy2(void* dst, void* src, unsigned long cnt) {
    if (dst && src && cnt) {
        memcpy(dst, src, (size_t)cnt * 2);
    }
}
/* Saturn 0x060AA7B4 and 0x060AA948 are the C RicCheckFacing and
 * func_8015CC28 of maria_saturn_c.c (renamed by saturn_maria_pc.h). */
s32 SatMariaCheckFacing(void);
void SatMariaFunc_8015CC28(void);
s32 MariaCheckFacing(void) { return SatMariaCheckFacing(); }
void func_060AA948(void) { SatMariaFunc_8015CC28(); }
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
/* T130: func_060A59A8 decompiled in saturn/maria.c */
/* T130: func_060A5AD4 decompiled in saturn/maria.c */
/* T130: func_060A66C8 decompiled in saturn/maria.c */
/* Saturn 0x060A6A1C is the walk step: the C MariaStepWalk of maria_saturn_c.c
 * (it sits between func_060A66C8 and func_060A6A94 there). */
void MariaStepWalk(void);
void func_060A6A1C(void) { MariaStepWalk(); }
SAT_STUB(func_060A7DF4);
SAT_STUB(func_060A83C8);
SAT_STUB(func_060A841C);
/* func_060A926C is MariaSetWalk in MARIA.PRG (0x060A926C). */
void MariaSetWalk(s32 arg0);
void func_060A926C(s32 arg0) { MariaSetWalk(arg0); }
/* Animation advance. PRG animation frames stay big-endian; each pose holds
 * flags in its high bits and the frame index in its low nine bits. */
s32 func_060AA608(FrameProperty* frameProps, AnimationFrame** anims) {
    // The Saturn entity, never the PC g_CurrentEntity (a PC Entity layout).
    SatMariaEntity* e = g_SaturnMariaCurrentEntity;
    AnimationFrame* frames;
    AnimationFrame f;
    s32 ret = 0;
    u16 pose;

    if (!e->anim) {
        return -1;
    }
    frames = e->anim;
    if (e->poseTimer == -1) {
        return -1;
    }
    if (e->poseTimer == 0) {
        e->poseTimer = (s16)SaturnMariaReadU16(&frames[e->pose].duration);
    } else if (--e->poseTimer == 0) {
        e->pose++;
        f = SaturnMariaReadAnimFrame(&frames[e->pose]);
        if (f.duration == 0) {
            e->pose = f.pose;
            e->poseTimer =
                (s16)SaturnMariaReadU16(&frames[e->pose].duration);
        } else if (f.duration == 0xFFFF) {
            e->pose--;
            e->poseTimer = -1;
            ret = -1;
        } else if (f.duration == 0xFFFE) {
            /* anims is a PRG table of 4-byte big-endian offsets. */
            AnimationFrame* next =
                anims ? (AnimationFrame*)SaturnMariaPrgSlotPtr(
                            (u8*)anims + f.pose * 4)
                      : NULL;
            if (!next) {
                next = frames;
            }
            frames = next;
            e->anim = next;
            e->pose = 0;
            ret = -2;
            e->poseTimer = (s16)SaturnMariaReadU16(&next[0].duration);
        } else {
            e->poseTimer = (s16)f.duration;
        }
    }
    // The long steering pose has no purpose if the head failed to spawn.
    if ((u8*)frames == SAT_PRG(0x060C33B0) && e->pose == 7 &&
        e->poseTimer == SaturnMariaReadU16(&frames[7].duration) &&
        !SatMariaHasDragonHead()) {
        e->poseTimer = 1;
    }
    pose = SaturnMariaReadU16(&frames[e->pose].pose);
    if (frameProps) {
        const FrameProperty* props = &frameProps[pose >> 9];
        e->hitboxOffX = props->unk0;
        e->hitboxOffY = props->unk2;
        e->hitboxWidth = props->hitboxWidth;
        e->hitboxHeight = props->hitboxHeight;
    }
    e->animCurFrame = (s16)(pose & 0x1FF);
#if defined(SAT_MARIA_PC_GFX_AVAILABLE) && SAT_MARIA_PC_GFX_AVAILABLE
    if ((u32)e->animCurFrame < SAT_MARIA_FRAME_COUNT) {
        g_PlayerDraw[0].flipX = g_SatMariaFlips[e->animCurFrame] ? 2 : 0;
    }
#endif
    return ret;
}
SAT_STUB(func_060ABE94);
SAT_STUB(func_060BDAD0);
void func_060BE72C(void* ptr) { (void)ptr; SaturnMariaLogStub("func_060BE72C"); }
SAT_STUB(func_060BF180);
SAT_STUB(func_060BF3D0);
