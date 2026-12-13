// SPDX-License-Identifier: AGPL-3.0-or-later
// C224: the area music in save rooms and in pause (src/pc/room_music.c)
#ifndef ROOM_MUSIC_H
#define ROOM_MUSIC_H

#include <stdbool.h>

#define SAVE_POINT_X 0x80 // screen x of the save statue

// the side of the save point as seen from the player: -127 left, 127 right
static inline int RoomMusic_Pan(int player_x, bool mono) {
    int pan = SAVE_POINT_X - player_x;
    if (mono) {
        return 0;
    }
    return pan > 127 ? 127 : pan < -127 ? -127 : pan;
}

bool RoomMusic_InSaveRoom(void);   // src/dra/5087C.c
bool RoomMusic_XaIsOneShot(void);  // a voice line or a jingle: it pauses
void RoomMusic_KeepStageMusic(void); // on the entry of a save room
void RoomMusic_Update(void);       // once a frame: room effect on or off
void RoomMusic_FrozenTick(void);   // the port menu: the music commands only

#endif
