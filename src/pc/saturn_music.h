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
EnhancedPreview Music_OpenEnhancedPreview(const char* stem, int id);
void Music_CloseEnhancedPreview(EnhancedPreview* preview);
void Music_JoinEnhancedPreview(EnhancedPreview* preview);
#endif
