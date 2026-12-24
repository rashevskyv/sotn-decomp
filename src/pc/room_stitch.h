// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef ROOM_STITCH_H
#define ROOM_STITCH_H
#include <game.h>

extern int g_RoomStitchUsed;
// sotn.ini room_stitch: 0 off, 1 the pairs of the list (the built-in ones
// and stitch_pairs.json next to sotn.ini), 2 the scan: the pairs with a room
// one screen wide whose picture goes on in the other room
extern int g_RoomStitch;
// room_stitch = 2 pairs come from a scan: raise this when the scan or a row of
// edge_fill_table.h changes, the replay fingerprint (replay.c) hashes it
#define ROOM_STITCH_AUTO_VERSION 2

// after a stage overlay load (name: the loaded module, "no0" or "no0_sat"):
// merge the listed or the scanned pairs of side-by-side rooms that pass the
// checks (room_stitch.c)
void RoomStitch_HookOverlay(const char* name, Overlay* o);
// the layers of a tile layer index: the merged ones of a stitched room
const RoomDef* RoomStitch_TileLayer(s32 index);
// InitRoomEntities (st/create_entity.h): the lists of a stitched room
void RoomStitch_Layouts(u16** h, u16** v);
// the pair list and the merge algorithm version, for the replay fingerprint
u32 RoomStitch_Fingerprint(void);
// a teleport arrival in room (index): the x to add in a stitched room
s32 RoomStitch_ArrivalDx(s32 room, s32 inverted);
// a room load (def: its row): the second graphics bank of a stitched room
void RoomStitch_RoomGfx(const RoomLoadDef* def);
// the pause menu's close: that bank again
void RoomStitch_MenuGfx(void);

#endif
