// SPDX-License-Identifier: AGPL-3.0-or-later
// Saturn Maria's horse ride: a new game of Saturn Maria starts in the NO3
// approach room, as on the Saturn. STAGE_0X.PRG 0x060DC040 runs
// EntityPushAlucard (0x060DC070) for Alucard and the horse ride 0x060DC300
// for Richter and Maria. The ride is EntityPushAlucard with the Saturn's
// 320 px scale (speeds and thresholds x 1.25): here the PS1 values. Maria
// is hidden; a sprite object shows her on the horse (frames 9-13), her leap
// off it at the castle gate (14-22) and her run (23-24). The graphics come
// from the owner's disc: tools/saturn/entities/no3_horse.py writes
// data/SATURN/HORSE.BIN at build time. No file: the new game starts in NP3.
// Not ported: the gallop and neigh sounds (Saturn 0x5DB, 0x5DC: ids below
// the 0x600 table that tools/saturn/saturn_audio.py renders) and entity 17,
// which the ride spawns at the leap with params 22.
// At the end of the room the game goes on in NP3 at the gate, where a new
// game of Richter and Maria starts (PC_TELEPORT_NEWGAME_NP3).
#include <stdio.h>
#include <string.h>
#include "dra.h"
#include "pc.h"
#include "saturn_maria_fidelity.h"

#define HORSE_FILE SOTN_DATA_DIR "/SATURN/HORSE.BIN"
#define HORSE_FRAMES 16
#define HORSE_LAYERS 3
#define HORSE_CLUT 0x115 // owl, turtle, dragon: no spell during the ride

int g_SatHorseRide; // charsel: this new game starts with the ride

typedef struct {
    u8 clut, used;
    s16 x, y;
    u16 w, h, pad;
    u32 offset;
} HorseLayer;

static u8 s_Data[40 * 1024];
static u16 s_Clut[HORSE_LAYERS][16];
static const HorseLayer* s_Layers;
// the VRAM of the hidden player (slot 0), the ghost 3 and ghost 1 slots
// (src/dra/4B758.c D_800A21B8): one per palette, all in tpage 0x18
static const u16 s_Vram[HORSE_LAYERS][2] = {
    {0x201, 0x101}, {0x201, 0x181}, {0x221, 0x101}};

static struct {
    s32 speed;
    s32 y, vy; // the leap: offset from Maria, 16.16
    u16 anim, t;
} s;

int SatHorseHere(void) { return Io_FileExists(HORSE_FILE); }

static int Load(void) {
    int i, j, n = FileReadToBuf(HORSE_FILE, s_Data, 0, sizeof(s_Data));
    u32 end = 4 + sizeof(s_Clut) + HORSE_FRAMES * HORSE_LAYERS * 16;
    const HorseLayer* l;

    if (n < (int)end || memcmp(s_Data, "HRS1", 4)) {
        return 0;
    }
    memcpy(s_Clut, s_Data + 4, sizeof(s_Clut));
    for (i = 0; i < HORSE_LAYERS; i++) {
        for (j = 0; j < 16; j++) {
            s_Clut[i][j] = SatMariaDisplayColour(s_Clut[i][j]);
        }
    }
    s_Layers = (const HorseLayer*)(s_Data + 4 + sizeof(s_Clut));
    for (i = 0; i < HORSE_FRAMES * HORSE_LAYERS; i++) {
        l = &s_Layers[i];
        // the u1 of a prim is a u8: the cape slot starts at u 132
        if (l->used &&
            (l->clut >= HORSE_LAYERS || l->w > (l->clut == 2 ? 120 : 124) ||
             l->h > 126 || l->offset > (u32)n ||
             (u32)(l->w / 2 * l->h) > (u32)n - l->offset)) {
            return 0;
        }
    }
    return 1;
}

// the stage change to NP3; the castle entrance from then on
static void EndRide(Entity* self) {
    g_CastleFlags[PROLOGUE_COMPLETE] = 1;
    g_Player.padSim = 0;
    g_Player.demo_timer = 0;
    D_8006C374 = PC_TELEPORT_NEWGAME_NP3;
    g_GameStep = Play_PrepareNextStage;
    self->step = 0x80;
    fprintf(stderr, "[horse] ride ends: NP3\n");
}

static void Draw(Entity* self, int frame) {
    Primitive* prim = &g_PrimBuf[self->primIndex];
    const HorseLayer* l;
    RECT rect;
    int i;

    for (i = 0; i < HORSE_LAYERS; i++) {
        rect = (RECT){0x50 + i * 16, 0xF1, 16, 1};
        LoadImage(&rect, (u_long*)s_Clut[i]);
    }
    for (i = 0; i < HORSE_LAYERS; i++, prim = prim->next) {
        l = &s_Layers[(frame - 9) * HORSE_LAYERS + i];
        if (!frame || !l->used) {
            prim->drawMode = DRAW_HIDE;
            continue;
        }
        rect = (RECT){s_Vram[l->clut][0], s_Vram[l->clut][1], l->w / 4, l->h};
        LoadImage(&rect, (u_long*)(s_Data + l->offset));
        prim->tpage = 0x18;
        prim->clut = HORSE_CLUT + l->clut;
        prim->u0 = prim->u2 = (rect.x & 0x3F) * 4;
        prim->u1 = prim->u3 = prim->u0 + l->w;
        prim->v0 = prim->v1 = rect.y & 0xFF;
        prim->v2 = prim->v3 = prim->v0 + l->h;
        prim->x0 = prim->x2 = PLAYER.posX.i.hi + l->x;
        prim->x1 = prim->x3 = prim->x0 + l->w;
        prim->y0 = prim->y1 = PLAYER.posY.i.hi + (s.y >> 16) + l->y;
        prim->y2 = prim->y3 = prim->y0 + l->h;
        prim->priority = PLAYER.zPriority + i;
        prim->drawMode = DRAW_DEFAULT;
    }
}

// EntityPushAlucard for Saturn Maria (src/st/no3/e_outdoor_ents.c). The
// stage has run InitializeEntity: step 1 on the first call.
void SatHorseUpdate(Entity* self) {
    Tilemap* tilemap = &g_Tilemap;
    Entity* player = &PLAYER;
    int frame, i;

    if (self->step == 0x80) {
        return;
    }
    if (!self->step_s) {
        self->step_s = 1;
        memset(&s, 0, sizeof(s));
        i = Load() ? g_api.AllocPrimitives(PRIM_GT4, HORSE_LAYERS) : -1;
        if (i < 0) {
            fprintf(stderr, "[horse] no ride: %s missing or bad\n", HORSE_FILE);
            EndRide(self);
            return;
        }
        self->primIndex = i;
        self->flags |= FLAG_HAS_PRIMS;
        g_Player.padSim = 0;
        g_Player.demo_timer = 255;
        player->posX.i.hi = 0;
        g_unkGraphicsStruct.unk14 = 0;
        g_PauseAllowed = false;
        fprintf(stderr, "[horse] ride starts\n");
    }
    switch (self->step) {
    case 1:
        player->posX.val += FIX(6);
        if (tilemap->scrollX.i.hi > 0x800) {
            g_Player.padSim = PAD_RIGHT;
            self->step++;
        }
        break;
    case 2:
        player->posX.val += FIX(8.5);
        g_unkGraphicsStruct.unk14 += 4;
        if (g_unkGraphicsStruct.unk14 == 192) {
            self->step++;
            s.speed = FIX(4.5);
        }
        break;
    case 3:
        if (g_unkGraphicsStruct.unk14 > 128) {
            g_unkGraphicsStruct.unk14--;
            s.speed = FIX(3.5);
        } else {
            s.speed = FIX(4.5);
        }
        player->posX.val += s.speed;
        if (s.speed == FIX(4.5)) {
            self->step++;
        }
        break;
    case 4:
        // the Saturn plays the neigh here and spawns entity 17
        player->posX.val += FIX(4.5);
        if (tilemap->scrollX.i.hi > 0xF80) {
            s.y = -32 << 16;
            s.vy = -0x46000;
            s.anim = SAT_HORSE_LEAP;
            s.t = 0;
            self->step++;
            fprintf(stderr, "[horse] leap at x %d\n",
                    player->posX.i.hi + tilemap->scrollX.i.hi);
        }
        break;
    default: // 5: the leap, 6: the run
        SatHorseLeapStep(&s.y, &s.vy);
        g_Player.padSim = PAD_RIGHT;
        player->posX.val += FIX(4.5);
        break;
    }
    g_Player.demo_timer = 1;
    frame = SatHorseFrame(s.anim, s.t++);
    if (!frame) { // the leap has ended
        s.anim = SAT_HORSE_RUN;
        s.t = 0;
        self->step = 6;
        frame = SatHorseFrame(s.anim, s.t++);
    }
    // Maria and her ghosts stay hidden: the sprite object shows her
    player->animCurFrame = 0;
    for (i = 1; i <= 3; i++) {
        g_Entities[i].animCurFrame = 0;
    }
    Draw(self, frame);
    if (player->posX.i.hi + tilemap->scrollX.i.hi >=
        (s32)(tilemap->hSize << 8) - 24) {
        EndRide(self);
    }
}
