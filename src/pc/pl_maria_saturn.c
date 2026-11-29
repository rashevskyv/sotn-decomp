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

/* A 16-byte big-endian combat record of MARIA.PRG. */
static void SatMariaSetCombat(Entity* e, u32 addr) {
    const u8* r = SAT_PRG(addr);
    s32 attack = SaturnMariaReadS16(r);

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
    e->enemyId = 1; // slots below 32 use 1 (func_maria_8015F9F0)
}

/* Kick hitbox (blueprint 80). It follows Maria while her kick runs
 * (step_s 0x41) and is live for the PRG pose window of its kind. */
static void SatMariaKickUpdate(Entity* self) {
    SatMariaEntity* pl = SatMariaPlayer();
    s32 kind = self->params & 3;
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
            SatMariaSetCombat(self, 0x060C21AC + kind * 16);
            self->step++;
        }
    } else if (pl->pose > SaturnMariaReadU16(window + 2)) {
        DestroyEntity(self);
    }
}

/* Dove (blueprint 79): held at Maria's hand, then thrown. The PRG sprite
 * is not drawn on PC: it is an invisible hitbox for now. */
static void SatMariaDoveOffset(Entity* self, SatMariaEntity* pl, s32 i) {
    const s8* off = (const s8*)SAT_PRG(0x060C7AA8);
    s32 dx = off[i * 2] << 16;

    self->posX.val = pl->facingLeft ? pl->posX - dx : pl->posX + dx;
    self->posY.val = pl->posY + (off[i * 2 + 1] << 16) + pl->velocityY;
}

static void SatMariaDoveUpdate(Entity* self) {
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
        SatMariaSetCombat(self, 0x060C7A98);
        self->step++;
        /* fallthrough */
    case 1:
        self->facingLeft = pl->facingLeft;
        if (anim != SAT_PRG(0x060C3760) && anim != SAT_PRG(0x060C30B0) &&
            anim != SAT_PRG(0x060C30EC) && anim != SAT_PRG(0x060C3114)) {
            self->step++;
            return;
        }
        SatMariaDoveOffset(self, pl, v + 4);
        if (pl->pose > 3) {
            self->step++;
        }
        return;
    case 2:
        PlaySfx(0x728);
        if (v == 3) {
            self->velocityX = self->facingLeft ? -0x27991 : 0x27991;
            self->velocityY = 0x27991;
        } else {
            self->velocityX = self->facingLeft ? -0x38000 : 0x38000;
            self->velocityY = 0;
        }
        SatMariaDoveOffset(self, pl, v);
        self->step++;
        return;
    case 3:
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
        return;
    }
}

/* Saturn RicCreateEntFactoryFromEntity (saturn_maria_pc.h). Only the
 * attack blueprints are ported; the others log once and get a dummy. */
Entity* SatMariaCreateEntFactory(Entity* source, u32 factoryParams, s32 arg2) {
    static SatMariaEntity s_Dummy;
    static u8 s_Logged[0x100];
    u32 bp = factoryParams & 0xFFF;
    Entity* e;

    (void)source;
    (void)arg2;
    if (bp != 79 && bp != 80) {
        if (bp < LEN(s_Logged) && !s_Logged[bp]) {
            s_Logged[bp] = 1;
            fprintf(stderr, "[satmaria] stub blueprint %u\n", bp);
        }
        memset(&s_Dummy, 0, sizeof(s_Dummy));
        return (Entity*)&s_Dummy;
    }
    for (e = &g_Entities[0x12]; e < &g_Entities[0x20]; e++) {
        if (!e->entityId) {
            break;
        }
    }
    if (e == &g_Entities[0x20]) {
        return NULL;
    }
    DestroyEntity(e);
    e->entityId = SAT_MARIA_ATTACK_ID;
    e->pfnUpdate = bp == 79 ? SatMariaDoveUpdate : SatMariaKickUpdate;
    e->params = (factoryParams >> 16) & 3;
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
static void SatMariaLoadClut(void) {
    RECT rect = {0x40, 0xF1, 16, 1};
    LoadImage(&rect, (u_long*)s_SatMariaClut);
}

static void SatMariaInstallGfx(void) {
    PlayerDraw* draw;
    Entity* e;
    int i;

    for (i = 0; i < SAT_MARIA_IMAGE_COUNT; i++) {
        g_PlOvlSpritesheet[256 + i] = (u8*)g_SatMariaSpriteSheet[i];
    }
    for (i = 0; i < LEN(s_SatMariaFrameSlots); i++) {
        s_SatMariaFrameSlots[i] = i < SAT_MARIA_FRAME_COUNT
                                      ? g_SatMariaFrames[i]
                                      : g_SatMariaFrames[1];
    }
    g_api.o.spriteBanks[0x10] = (SpriteParts**)s_SatMariaFrameSlots;
    for (i = 0; i < 16; i++) {
        s_SatMariaClut[i] = g_SatMariaPalette[i];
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
    p->palette = s->palette;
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
    Entity* p = &g_Entities[0];
    DamageParam damage = {0};

    if (g_Player.grabState != s_LastState) {
        s_LastState = g_Player.grabState;
        s_StateFrames = 0;
    }
    switch (g_Player.grabState) {
    case GRAB_NONE:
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
        SatMariaClearHitTimer();
        p->hitParams = DAMAGEKIND_3;
        p->hitPoints = g_Player.grabDamage;
        return 0;
    }
    // ponytail: a grabber that dies or leaves without a reset would hold
    // her forever; free her after 10 s without a grab state change.
    if (++s_StateFrames > SAT_MARIA_GRAB_TIMEOUT) {
        g_Player.grabState = GRAB_NONE;
        return 0;
    }
    // The Saturn update is skipped, so drop contacts as its end would.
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
}

u32* SatMariaSimulatedPad(void) { return &g_Player.padSim; }
/* Host 0x32C is Saturn unk32C[0], which maria_saturn_c.c never uses. */
s32* SatMariaPcDemoTimer(void) { return &g_Player.demo_timer; }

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
SAT_STUB(func_060BABE0);
SAT_STUB(func_060BDAD0);
void func_060BE72C(void* ptr) { (void)ptr; SaturnMariaLogStub("func_060BE72C"); }
SAT_STUB(func_060BF180);
SAT_STUB(func_060BF3D0);
