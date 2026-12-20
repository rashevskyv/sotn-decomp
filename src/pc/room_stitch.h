// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef ROOM_STITCH_H
#define ROOM_STITCH_H
#include <game.h>

extern int g_RoomStitchUsed;
extern int g_RoomStitch; // sotn.ini room_stitch, 0 = off

// after a stage overlay load: merge every pair of side-by-side rooms that
// passes the checks (room_stitch.c)
void RoomStitch_HookOverlay(const char* name, Overlay* o);
// the layers of a tile layer index: the merged ones of a stitched room
const RoomDef* RoomStitch_TileLayer(s32 index);
// InitRoomEntities (st/create_entity.h): the lists of a stitched room
void RoomStitch_Layouts(u16** h, u16** v);
// a teleport arrival in room (index): the x to add in a stitched room
s32 RoomStitch_ArrivalDx(s32 room, s32 inverted);
// a room load (def: its row): the second graphics bank of a stitched room
void RoomStitch_RoomGfx(const RoomLoadDef* def);
// the pause menu's close: that bank again
void RoomStitch_MenuGfx(void);

#endif
