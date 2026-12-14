// SPDX-License-Identifier: AGPL-3.0-or-later
// C224: the area music in save rooms, in pause and on the map
// (src/pc/room_music.c)
#ifndef ROOM_MUSIC_H
#define ROOM_MUSIC_H

#include <stdbool.h>

// the door he came through, from his x in the one-screen save room after the
// room load: -1 left, 1 right
static inline int RoomMusic_EntrySide(int player_x) {
    return (player_x & 0xFF) < 0x80 ? -1 : 1;
}

// the room effect, 0..256 (CDROOM_FULL): a save room and pause have all of
// it, the full map half; the map adds nothing in a save room
static inline int RoomMusic_Level(bool save, bool pause, bool map) {
    return save || pause ? 256 : map ? 128 : 0;
}

// -127 left, 127 right: only a save room has a side
static inline int RoomMusic_Pan(bool save, bool pause, bool mono, int side) {
    return save && !pause && !mono ? side * 127 : 0;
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
// a port reload of this room keeps a save room as it sounds now
void RoomMusic_BeforeReload(void);
bool RoomMusic_TakeReload(void);   // true: do not stop the music
void RoomMusic_Update(void);       // once a frame: room effect on or off
void RoomMusic_FrozenTick(void);   // the port menu: the music commands only

#endif
