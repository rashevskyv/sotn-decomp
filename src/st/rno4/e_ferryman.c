// SPDX-License-Identifier: AGPL-3.0-or-later
#include "rno4.h"

void RNO4_Unused801C8768(void) {}

void RNO4_Unused801C8770(void) {}

#ifndef RNO4_C
INCLUDE_ASM("st/rno4/nonmatchings/e_ferryman", EntityBoatElevatorChains);
#else
// RNO4 addresses of the shared tables; d_pc_data copies them from the disc
#define arr_indexes D_us_80181508
#define D_us_801816D4 D_us_80181528
#define D_us_801816DC D_us_80181530
#define D_us_801816F4 D_us_80181548
extern u16 arr_indexes[];
extern u8 D_us_801816D4[2][4];
extern s16 D_us_801816DC[];
extern s16 D_us_801816F4[];
#include "../boat_elevator_chains.h"
#endif

void RNO4_Unused801C8BD4(void) {}

void RNO4_Unused801C8BDC(void) {}

#ifndef RNO4_C
INCLUDE_ASM("st/rno4/nonmatchings/e_ferryman", LoadFerrymanGateTiles);
#else
extern u16 D_us_801815C0[7][2];

// NO4's, at the mirrored place of the map
void LoadFerrymanGateTiles(void) {
    u16* tileLayoutPtr;
    Tilemap* tileMap;
    s32 i;
    s16 offset;

    tileMap = &g_Tilemap;
    offset = 0xF89;
    tileLayoutPtr = *D_us_801815C0;

    for (i = 0; i < LEN(D_us_801815C0); i++) {
        tileMap->fg[offset] = *tileLayoutPtr++;
        offset++;
        tileMap->fg[offset] = *tileLayoutPtr++;
        offset += 0xCF;
    }
}
#endif

void func_us_801C8C54(Entity* self) {
    LoadFerrymanGateTiles();
    DestroyEntity(self);
}
