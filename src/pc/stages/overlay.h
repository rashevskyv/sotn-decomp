// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef PC_OVERLAY_H
#define PC_OVERLAY_H

#include <game.h>
#include <servant.h>
#include <weapon.h>

bool LoadStageOverlay(const char* name, Overlay* o);
bool LoadServantOverlay(const char* name, ServantDesc* o);
bool LoadWeaponOverlay(const char* name, unsigned handId, Weapon* o);

// The retail NP3 and RNO3 give the save room by the shaft (map 3,42 and its
// inverted copy 60,21) the loading room's foreground entity. A save room loads
// the save room's pictures to the same VRAM (g_SaveRoomGfx, g_LoadRoomGfx), so
// that piece draws as grey bars and green garbage. Give the room the entities
// of another save room of the stage. Rooms are found by their top left cell.
static inline void UseSaveRoomEntities(
    RoomHeader* rooms, s32 left, s32 top, s32 fromLeft, s32 fromTop) {
    RoomHeader *room, *to = NULL, *from = NULL;

    for (room = rooms; room->left != 0x40; room++) {
        if (room->left == left && room->top == top) {
            to = room;
        }
        if (room->left == fromLeft && room->top == fromTop) {
            from = room;
        }
    }
    if (to && from) {
        to->load.objLayoutId = from->load.objLayoutId;
    }
}

#endif
