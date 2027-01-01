// SPDX-License-Identifier: AGPL-3.0-or-later
#include "rno4.h"

#ifndef RNO4_C
INCLUDE_ASM("st/rno4/nonmatchings/unk_48C84", func_us_801A071C_from_bo3);

INCLUDE_ASM("st/rno4/nonmatchings/unk_48C84", func_us_801A07CC_from_bo3);

INCLUDE_ASM("st/rno4/nonmatchings/unk_48C84", func_us_801C5518_from_no4);
#else
// d_pc_data copies the tables from the disc
#define D_us_80180C68 D_us_801815E0
#define D_us_80180C64 D_us_801815DC
extern s16 D_us_801815E0[]; // water rows of func_us_801A071C
extern s16 D_us_801815DC;   // water level
extern s16 D_us_801DCF54[]; // which way the water moves
extern s16 water_tile_rects[];
extern s16 water_surface_lines[];
extern s16 water_slow_zones[];

#define func_us_801A071C func_us_801A071C_from_bo3
#include "../cavern_water_level.h"

// BO3's func_us_801A07CC with the flag set by the water itself
void func_us_801A07CC_from_bo3(Entity* self) {
    Entity* player;

    player = &PLAYER;
    D_us_801DCF54[0] = 0;
    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitInteractable);
        if (D_us_801815DC) {
            if (g_CastleFlags[SCYLLA_DEFEATED]) {
                self->step = 5;
            } else {
                self->step = 3;
            }
        } else if (g_CastleFlags[SCYLLA_DEFEATED]) {
            self->step = 6;
        }
        break;

    case 1:
        if (player->posX.i.hi >= 0x38) {
            self->ext.timer.t = 0x10;
            self->step++;
        }
        break;

    case 2:
        if (!--self->ext.timer.t) {
            self->step++;
        }
        break;

    case 3:
        if (self->ext.timer.t) {
            --self->ext.timer.t;
        } else {
            self->ext.timer.t = 3;
            if (D_us_801815DC < 0xD0) {
                D_us_801815DC++;
                D_us_801DCF54[0] = -1;
            } else {
                self->ext.timer.t = 0x80;
                self->step++;
            }
        }
        func_us_801A071C_from_bo3();
        break;

    case 4:
        if (!--self->ext.timer.t) {
            g_CastleFlags[SCYLLA_DEFEATED] = 1;
            self->step++;
        }
        break;

    case 5:
        if (self->ext.timer.t) {
            --self->ext.timer.t;
        } else {
            self->ext.timer.t = 1;
            if (D_us_801815DC > 0) {
                D_us_801815DC--;
                D_us_801DCF54[0] = 1;
            } else {
                self->step++;
            }
        }
        func_us_801A071C_from_bo3();
        break;

    case 6:
        break;
    }
}

#define func_us_801C5518 func_us_801C5518_from_no4
#include "../water_slow_zone.h"
#endif

extern u16 D_us_80181610[];

static void func_us_801C9048(s32 arg0) {
    s16 tilePos;
    s32 i;
    u16* tileLayoutPtr;

    Tilemap* tilemap;
    tilemap = &g_Tilemap;

    tilePos = 0x1E0;
    tileLayoutPtr = &(D_us_80181610[arg0 * 4]);

    for (i = 0; i < 4; ++i) {
        tilemap->fg[tilePos] = *(tileLayoutPtr++);
        tilePos += 0x50;
    }
}

extern s16 D_us_801815DC;

void func_us_801C909C(Entity* self) {
    s16 screen_pos;
    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitCommon);
        self->animSet = ANIMSET_OVL(1);
        self->animCurFrame = 0x25;
        if (D_us_801815DC) {
            func_us_801C9048(1);
            self->step = 0x4;
            break;
        }
        func_us_801C9048(0);
        self->posY.i.hi -= 0x40;
        break;

    case 1:
        if (D_us_801815DC) {
            self->step += 1;
            self->velocityY = FIX(4.0);
        }

        break;

    case 2:
        self->posX.i.hi -= 8;
        GetPlayerCollisionWith(self, 0x10, 0x20, 9);
        self->posX.i.hi += 8;
        MoveEntity();
        screen_pos = self->posY.i.hi + g_Tilemap.scrollY.i.hi;
        if (screen_pos >= 0x80) {
            g_api.PlaySfxVolPan(SFX_EXPLODE_B, 0x7F, -6);
            func_us_801C9048(1);
            self->velocityY = FIX(-1.0);
            self->step += 1;
        }
        break;

    case 3:
        self->velocityY += FIX(0.125);
        MoveEntity();
        screen_pos = self->posY.i.hi + g_Tilemap.scrollY.i.hi;
        if (screen_pos >= 0x80) {
            self->posY.i.hi = 0x80 - g_Tilemap.scrollY.i.hi;
            self->step = 6;
        }
        break;

    case 4:
        if (!D_us_801815DC) {
            self->step += 1;
            self->velocityY = FIX(-1.0);
        }
        break;

    case 5:
        self->posX.i.hi -= 8;
        GetPlayerCollisionWith(self, 0x10, 0x20, 0xB);
        self->posX.i.hi += 8;
        MoveEntity();
        screen_pos = self->posY.i.hi + g_Tilemap.scrollY.i.hi;
        if (screen_pos < 0x41) {
            func_us_801C9048(0);
            self->step += 1;
        }
        break;

    case 6:
        break;
    }
}
