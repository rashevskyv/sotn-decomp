// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SOTN_SATURN_MUSIC_H
#define SOTN_SATURN_MUSIC_H

#include <stdbool.h>
#include <stddef.h>

#define SATURN_OGG(stem) SOTN_DATA_DIR "/SATURN/music/" stem ".ogg"
#define SATURN_HALL_WAV(no) SOTN_DATA_DIR "/SATURN/music_hall/" #no ".wav"
#define SATURN_MARIA_LEGACY_WAV SOTN_DATA_DIR "/SATURN/music/537.wav"
#define SATURN_BOSS_LEGACY_WAV SOTN_DATA_DIR "/ST/STAGE15/music/535.wav"

typedef struct SaturnStream {
    short* pcm;
    size_t frames, ready, loopStart;
    bool vorbis;
} SaturnStream;

bool SaturnMusic_FileExists(const char* path);
size_t SaturnMusic_OggFrames(const char* path);
SaturnStream* SaturnMusic_Open(const char* ogg, const char* wav);
void SaturnMusic_Join(SaturnStream* stream);
void SaturnMusic_Close(SaturnStream* stream);
// frees the closed streams; wait: all of them (exit), else the ended ones
void SaturnMusic_Reap(bool wait);
// any thread: reads the header of an OGG file ahead of SaturnMusic_Open
void SaturnMusic_Prepare(const char* ogg);

// The room files of a Saturn stage (<dir>/native_room<n>_layer<0-2>.
// {chars,pal,map}.bin), read ahead by a thread: 20 ms of card reads left the
// first frame of every room. max: the buffer size of chars, pal, map.
typedef int (*SaturnReadFn)(
    const char* path, void* dst, int offset, size_t max);
// first: the room read first (where the player most likely arrives)
void SaturnRooms_Load(const char* dir, int rooms, int first,
                      const size_t max[3], SaturnReadFn read);
void SaturnRooms_Free(void); // stage unload and exit; waits one read at most
// as FileReadToBuf of that file, from memory when the thread has the room
int SaturnRooms_Read(int room, int layer, int file, void* dst, size_t max);

typedef struct {
    const short* pcm;
    const size_t* ready;
    size_t frames;
    void* track;
    const char* source; // the file format, for the music overlay
} EnhancedPreview;
// What the game plays now: 0 nothing, else the track id. *source is "PS1",
// "Saturn" or the file format; *title is a Saturn title or NULL.
int Music_Now(const char** source, const char** title);
bool Music_EnhancedAvailable(const char* stem);
// the next music_source value of the menu: 0 original, 1 enhanced, 2 alternative
int Music_NextSource(int source, int dir);
EnhancedPreview Music_OpenEnhancedPreview(const char* stem, int id);
void Music_CloseEnhancedPreview(EnhancedPreview* preview);
void Music_JoinEnhancedPreview(EnhancedPreview* preview);
#endif
