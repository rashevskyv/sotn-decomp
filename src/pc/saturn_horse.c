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
// At the leap the Saturn spawns entity 17 with params 22: the riderless
// horse rears up (frames 6-7) where she left it and the camera leaves it
// behind (SatHorseExitFrame). Sounds: hoof beats 0x5DB every 32 frames
// (SatHorseHoofNow) and the neigh 0x5DC at the leap (0x060DC654). They are
// voice clips 1 and 2 of group 0x22 (0.BIN table 0x0603AA1C) in SD/SDD2.PCM,
// which the start command 0xF000080F opens; saturn_audio.py writes them as
// data/SATURN/sfx/5DB.wav and 5DC.wav. No file: the ride is silent.
// At the end of the room she runs on into NO3 room 0, as Alucard does: the
// gate run in (STAGE_0X 0x060DC87C, NO3's EntityCastleDoorTransition) and
// the castle door (0x060E3170) have no check of the player. Then the first
// visit of Alucard: the dark hall with Wargs (room 2), where the lights
// come on with the stage music (EntityBackgroundLightning params 1).
#include <stdio.h>
#include <string.h>
#include "dra.h"
#include "pc.h"
#include "saturn_maria_fidelity.h"
#include "saturn_maria_pc.h"

#define HORSE_FILE SOTN_DATA_DIR "/SATURN/HORSE.BIN"
#define HORSE_FRAMES 18 // 9-24, then 6-7 (the riderless horse)
#define HORSE_LAYERS 3
#define HORSE_CLUT 0x115 // owl, turtle, dragon: no spell during the ride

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
    u16 n;      // step 3 frames
    u16 ht;     // the riderless horse: frames since the leap, 0 = none
    s16 hx, hy; // its world x and screen y
} s;

int SatHorseHere(void) { return Io_FileExists(HORSE_FILE); }

static int Load(void) {
    int i, j, n = FileReadToBuf(HORSE_FILE, s_Data, 0, sizeof(s_Data));
    u32 end = 4 + sizeof(s_Clut) + HORSE_FRAMES * HORSE_LAYERS * 16;
    const HorseLayer* l;

    if (n < (int)end || memcmp(s_Data, "HRS2", 4)) {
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

// no ride (a bad HORSE.BIN): the new game starts in NP3, as without the file
static void EndRide(Entity* self) {
    g_CastleFlags[PROLOGUE_COMPLETE] = 1;
    g_Player.padSim = 0;
    g_Player.demo_timer = 0;
    D_8006C374 = PC_TELEPORT_NEWGAME_NP3;
    g_GameStep = Play_PrepareNextStage;
    self->step = 0x80;
    fprintf(stderr, "[horse] ride ends: NP3\n");
}

// one layer of a sprite frame at (x, y); frame 0 or an unused layer hides it.
// Layers of one palette share a VRAM slot: frames 14-24 (Maria alone) use
// no horse palette, so the riderless horse has the slot of palette 2.
static void DrawLayer(Primitive* prim, int frame, int i, int x, int y,
                      int priority) {
    const HorseLayer* l =
        &s_Layers[(frame >= 9 ? frame - 9 : frame - 6 + 16) * HORSE_LAYERS + i];
    RECT rect;

    if (!frame || !l->used) {
        prim->drawMode = DRAW_HIDE;
        return;
    }
    rect = (RECT){s_Vram[l->clut][0], s_Vram[l->clut][1], l->w / 4, l->h};
    LoadImage(&rect, (u_long*)(s_Data + l->offset));
    prim->tpage = 0x18;
    prim->clut = HORSE_CLUT + l->clut;
    prim->u0 = prim->u2 = (rect.x & 0x3F) * 4;
    prim->u1 = prim->u3 = prim->u0 + l->w;
    prim->v0 = prim->v1 = rect.y & 0xFF;
    prim->v2 = prim->v3 = prim->v0 + l->h;
    prim->x0 = prim->x2 = x + l->x;
    prim->x1 = prim->x3 = prim->x0 + l->w;
    prim->y0 = prim->y1 = y + l->y;
    prim->y2 = prim->y3 = prim->y0 + l->h;
    prim->priority = priority;
    prim->drawMode = DRAW_DEFAULT;
}

static void Draw(Entity* self, int frame) {
    Primitive* prim = &g_PrimBuf[self->primIndex];
    RECT rect;
    int i;

    for (i = 0; i < HORSE_LAYERS; i++) {
        rect = (RECT){0x50 + i * 16, 0xF1, 16, 1};
        LoadImage(&rect, (u_long*)s_Clut[i]);
    }
    for (i = 0; i < HORSE_LAYERS; i++, prim = prim->next) {
        DrawLayer(prim, frame, i, PLAYER.posX.i.hi,
                  PLAYER.posY.i.hi + (s.y >> 16), PLAYER.zPriority + i);
    }
    // the riderless horse: one layer, behind Maria
    DrawLayer(prim, s.ht ? SatHorseExitFrame(s.ht - 1) : 0, 0,
              s.hx - g_Tilemap.scrollX.i.hi, s.hy, PLAYER.zPriority - 1);
    if (s.ht && s.ht < 0xFFFF) {
        s.ht++;
    }
}

// EntityPushAlucard for Saturn Maria (src/st/no3/e_outdoor_ents.c). The
// stage has run InitializeEntity: step 1 on the first call.
void SatHorseUpdate(Entity* self) {
    Tilemap* tilemap = &g_Tilemap;
    Entity* player = &PLAYER;
    int frame, i, step;

    if (self->step == 0x80) {
        return;
    }
    if (!self->step_s) {
        self->step_s = 1;
        memset(&s, 0, sizeof(s));
        i = Load() ? g_api.AllocPrimitives(PRIM_GT4, HORSE_LAYERS + 1) : -1;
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
    step = self->step;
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
            if (SatHorseDriftNow(s.n++)) {
                g_unkGraphicsStruct.unk14--;
            }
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
        player->posX.val += FIX(4.5);
        if (tilemap->scrollX.i.hi > 0xF80) {
            // entity 17 params 22: the riderless horse, on the ground
            s.hx = player->posX.i.hi + tilemap->scrollX.i.hi;
            s.hy = player->posY.i.hi;
            s.ht = 1;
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
    if (step == 4 && self->step == 5) { // the leap: the neigh
        fprintf(stderr, "[horse] neigh 5DC at timer %u\n", g_Timer);
        SaturnSfx_PlayMaria(0x5DC);
    } else if (SatHorseHoofNow(step, g_Timer)) {
        fprintf(stderr, "[horse] hooves 5DB at timer %u step %d\n", g_Timer,
                step);
        SaturnSfx_PlayMaria(0x5DB);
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
    // she runs out of the room into room 0, as Alucard does
}
