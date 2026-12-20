// SPDX-License-Identifier: AGPL-3.0-or-later
// C224: the area music in save rooms, teleport chambers, pause and the map,
// and the room reverb
// (src/pc/room_music.c)
#ifndef ROOM_MUSIC_H
#define ROOM_MUSIC_H

#include <stdbool.h>

// the door he came through, from his x in the one-screen save room after the
// room load: -1 left, 1 right
static inline int RoomMusic_EntrySide(int player_x) {
    return (player_x & 0xFF) < 0x80 ? -1 : 1;
}

// sotn.ini, the L3+R3 menu: the music volume in percent by the place, the
// switches, and the room reverb in percent
typedef struct {
    int menu, map, save, teleport; // volume, percent
    int teleport_music, muffle;    // on or off
    int reverb;                    // percent
} RoomMix;
extern RoomMix g_RoomMix; // sound_settings.c
extern int g_MusicVolume; // sound_settings.c: sotn.ini music_volume, percent

// the targets of psyz/cdroom.h: volume, muffle and reverb 0..256, pan -127..127
typedef struct {
    int volume, muffle, pan, reverb;
} RoomSound;

static inline int RoomMusic_Min(int a, int b) { return a < b ? a : b; }

// The START pause and status menu are a pause. The L3+R3 port menu is not: the
// room under it (save room, chamber, map, play) keeps its own mix.
static inline bool RoomMusic_IsPause(bool port_menu, bool engine_menu) {
    (void)port_menu;
    return engine_menu;
}

// save: in a save room with its music on; teleport: in a teleport chamber;
// room: in either, with or without music (the reverb is for the effects too).
// Where two places hold (pause on top of a save room) the quieter one wins.
// The full map muffles half. Only a room has a side: that of its door.
static inline RoomSound RoomMusic_Mix(const RoomMix* set, bool pause, bool map,
                                      bool save, bool teleport, bool room,
                                      int side, bool mono) {
    int volume = 100;
    if (pause) {
        volume = RoomMusic_Min(volume, set->menu);
    }
    if (map) {
        volume = RoomMusic_Min(volume, set->map);
    }
    if (save) {
        volume = RoomMusic_Min(volume, set->save);
    }
    if (teleport) {
        volume =
            RoomMusic_Min(volume, set->teleport_music ? set->teleport : 0);
    }
    RoomSound out;
    out.volume = volume * 256 / 100;
    out.muffle = !set->muffle                  ? 0
                 : save || teleport || pause ? 256
                 : map                       ? 128
                                             : 0;
    out.pan = (save || teleport) && !pause && !mono ? side * 127 : 0;
    out.reverb = room ? set->reverb * 256 / 100 : 0;
    return out;
}

// The CD input target: the place volume times music_volume. A voice line on
// the CD input is no music: sfx_volume scales it.
static inline int RoomMusic_CdVolume(
    int volume, bool voice, int music, int sfx) {
    int percent = voice ? sfx : music;
    percent = percent < 0 ? 0 : percent > 100 ? 100 : percent;
    return volume * percent / 100;
}

// skip_cd_rooms (SkipCdRoom, 5087C.c): on PS1 the music fades out in the CD
// corridor; the skip went to the stage load at once and its MuteSound cut the
// music. Now the game waits at the door: the music fades out, a short silence,
// then the load; the new track fades in from its start. Frames at 60 fps.
// psyz moves the CD target by full scale in 0.37 s at most (CDROOM_ONE): a
// fade under 23 frames sounds as 23 frames.
#define ROOM_MUSIC_SKIP_FADE_OUT 24 // 0.4 s; the picture stands still
#define ROOM_MUSIC_SKIP_SILENCE 20  // 1/3 s after it; still at the door
#define ROOM_MUSIC_SKIP_FADE_IN 30  // 0.5 s from the start of the new track

// the game waits at the door for frame `leave` (from 0) of the skip
static inline bool RoomMusic_SkipWaits(int leave) {
    return leave >= 0 &&
           leave < ROOM_MUSIC_SKIP_FADE_OUT + ROOM_MUSIC_SKIP_SILENCE;
}

// the music gain of a skip, 0..256. leave: frames at the door, -1: no skip;
// arrive: frames since the new track started, -1: not yet
static inline int RoomMusic_SkipGain(int leave, int arrive) {
    if (leave < 0) {
        return 256;
    }
    if (arrive < 0) {
        return leave < ROOM_MUSIC_SKIP_FADE_OUT
                   ? 256 * (ROOM_MUSIC_SKIP_FADE_OUT - leave) /
                         ROOM_MUSIC_SKIP_FADE_OUT
                   : 0;
    }
    return arrive < ROOM_MUSIC_SKIP_FADE_IN
               ? 256 * arrive / ROOM_MUSIC_SKIP_FADE_IN
               : 256;
}

// the sides on which the room (left..right on the map row y) has the neighbour
// n: 1 left, 2 right. A teleport chamber has one, its loading corridor behind
// the door; the corridor itself has two.
static inline int RoomMusic_Neighbour(int left, int right, int y, int n_left,
                                      int n_top, int n_right, int n_bottom) {
    if (y < n_top || y > n_bottom) {
        return 0;
    }
    return (n_right == left - 1 ? 1 : 0) | (n_left == right + 1 ? 2 : 0);
}

// -1: the door is on the left, 1: on the right, 0: not a chamber
static inline int RoomMusic_DoorSide(int neighbours) {
    return neighbours == 1 ? -1 : neighbours == 2 ? 1 : 0;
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
void RoomMusic_SkipStart(void);    // SkipCdRoom takes a CD corridor
bool RoomMusic_SkipWait(void);     // Play_PrepareNextStage: true, wait
bool RoomMusic_SkipAtDoor(void);   // the room still shows, as in play
void RoomMusic_Update(void);       // once a frame: the sound targets
void RoomMusic_FrozenTick(void);   // the port menu: the music commands only

#endif
