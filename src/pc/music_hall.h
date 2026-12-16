// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SOTN_MUSIC_HALL_H
#define SOTN_MUSIC_HALL_H

#ifdef PLATFORM_PSYZ
#include <stdbool.h>
#include <stddef.h>
#include "music_bar.h"

// The music overlay line without its state word: "30D [MP3] Marble Gallery",
// of the Music Hall track, else of the game's music. false: nothing plays.
bool MusicHall_OverlayText(char* out, size_t size);
// Where that track is, for the bar. false: not known, no bar.
bool MusicHall_Progress(MusicProgress* out);
// The game's music only (music.c)
bool Music_Progress(MusicProgress* out);
// The disc XA music by the game's own timers (dra/sound.c), in vsyncs
bool CdSound_XaProgress(int id, int* pos, int* loopStart, int* len);

typedef enum MusicHallSource {
    MUSIC_HALL_UNAVAILABLE,
    MUSIC_HALL_SATURN,
    MUSIC_HALL_PS1,
} MusicHallSource;

typedef struct MusicHallTrack {
    int number;
    const char* japanese;
    const char* english;
    const char* file;
    double saturnSeconds;
    int ps1Id;
    const char* ukrainian;
    const char* spanish;
} MusicHallTrack;

// Track numbers run from 1 to TrackCount, including unavailable entries.
int MusicHall_TrackCount(void);
const MusicHallTrack* MusicHall_GetTrack(int number);
MusicHallSource MusicHall_GetSource(int number);
double MusicHall_Length(int number);

// Call Update each frame in the Music Hall. Call Stop before leaving it.
// Play/Next/Previous return false when no track could be selected.
bool MusicHall_Play(int number);
void MusicHall_Pause(bool paused);
// StopTrack ends the track only: the title music stays suspended until Stop.
void MusicHall_StopTrack(void);
void MusicHall_Shutdown(void);
void MusicHall_Stop(void);
bool MusicHall_Next(void);
bool MusicHall_Previous(void);
void MusicHall_SetRepeat(bool repeat);
int MusicHall_Current(void);    // 0 when stopped
double MusicHall_Elapsed(void); // seconds in the current track
void MusicHall_Update(void);

// Pass the result of mounting the PS1 XA disc during port initialization.
void MusicHall_SetPs1Available(bool mounted);
#endif
#endif
