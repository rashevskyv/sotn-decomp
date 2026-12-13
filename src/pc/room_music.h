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

// a CD command in the queue (n entries) that has not ended yet
static inline bool RoomMusic_InQueue(const short* queue, int n, int cmd) {
    for (int i = 0; i < n; i++) {
        if (queue[i] == cmd) {
            return true;
        }
    }
    return false;
}

// the start of XA id `want` is the last thing the CD queue will do
static inline bool RoomMusic_StartQueued(
    const short* queue, int n, int start_cmd, int queued, int want) {
    return n > 0 && queue[n - 1] == start_cmd && queued == want;
}

bool RoomMusic_InSaveRoom(void);   // src/dra/5087C.c
bool RoomMusic_XaIsOneShot(void);  // a voice line or a jingle: it pauses
bool RoomMusic_VoiceHeld(void);    // one plays now, or waits for its start
void RoomMusic_KeepStageMusic(void); // on the entry of a save room
void RoomMusic_Update(void);       // once a frame: room effect on or off
void RoomMusic_FrozenTick(void);   // the port menu: the music commands only

#endif
