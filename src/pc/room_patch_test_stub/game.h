// SPDX-License-Identifier: AGPL-3.0-or-later
// The little of <game.h> that room_patch.c needs, for room_patch_test.c.
#ifndef ROOM_PATCH_TEST_STUB_GAME_H
#define ROOM_PATCH_TEST_STUB_GAME_H
#include <stdbool.h>
#include <stdint.h>
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;

typedef struct {
    u16* fg;
    int hSize, vSize; // in blocks of 16 tiles
} Tilemap;
typedef struct {
    u16* layout;
    int w, h;
} BgLayer;

extern int g_RoomPatchBuiltin;
extern s32 g_StageId;
extern BgLayer g_BgLayers[1];
extern Tilemap g_Tilemap;
#endif
