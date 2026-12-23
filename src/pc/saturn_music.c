// SPDX-License-Identifier: AGPL-3.0-or-later
#include "saturn_music.h"

#include <SDL3/SDL.h>
#include <psyz/audio.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

enum { RATE = 44100, CHUNK = 4096, MAX_FRAMES = 10 * 60 * RATE };

typedef struct VorbisStream {
    SaturnStream stream;
    SDL_Thread* thread;
    SDL_AtomicInt stop, done;
    struct VorbisStream* next; // in s_Closed
    char path[];
} VorbisStream;

// closed streams whose decode thread may still run (game thread only)
static VorbisStream* s_Closed;

// What a start needs from the header of an OGG file (SaturnMusic_Prepare)
static struct {
    char path[256];
    size_t frames, loopStart;
} s_Info[16];
static SDL_SpinLock s_InfoLock;

bool SaturnMusic_FileExists(const char* path) {
    FILE* file = path ? fopen(path, "rb") : NULL;
    if (!file) {
        return false;
    }
    fclose(file);
    return true;
}

static int SDLCALL Decode(void* arg) {
    VorbisStream* vorbis = arg;
    SaturnStream* stream = &vorbis->stream;
    size_t pos = 0;

    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
    // NULL (the file went since its header was read): silence
    stb_vorbis* decoder = stb_vorbis_open_filename(vorbis->path, NULL, NULL);
    while (pos < stream->frames && !SDL_GetAtomicInt(&vorbis->stop)) {
        size_t remaining = stream->frames - pos;
        int frames = remaining < CHUNK ? (int)remaining : CHUNK;
        short* output = stream->pcm + 2 * pos;
        int got = decoder ? stb_vorbis_get_samples_short_interleaved(
                                decoder, 2, output, frames * 2)
                          : 0;
        if (got < frames) {
            memset(output + 2 * got, 0, (frames - got) * 2 * sizeof(short));
        }
        pos += frames;
        Psyz_AudioLock();
        stream->ready = pos;
        Psyz_AudioUnlock();
        // Yield between chunks. The audio callback only copies published PCM.
        SDL_Delay(1);
    }
    if (decoder) {
        stb_vorbis_close(decoder);
    }
    SDL_SetAtomicInt(&vorbis->done, 1);
    return 0;
}

size_t SaturnMusic_OggFrames(const char* path) {
    stb_vorbis* decoder = stb_vorbis_open_filename(path, NULL, NULL);
    if (!decoder) {
        return 0;
    }
    stb_vorbis_info info = stb_vorbis_get_info(decoder);
    size_t frames = info.channels == 2 && info.sample_rate == RATE
                        ? stb_vorbis_stream_length_in_samples(decoder)
                        : 0;
    stb_vorbis_close(decoder);
    return frames;
}

// false: not an OGG file that plays
static bool ReadInfo(const char* path, size_t* frames, size_t* loopStart) {
    bool known = false;
    // never spin: the header thread may hold the lock while preempted
    const bool locked = SDL_TryLockSpinlock(&s_InfoLock);
    for (int i = 0; locked && i < SDL_arraysize(s_Info) && !known; i++) {
        known = !strcmp(s_Info[i].path, path);
        if (known) {
            *frames = s_Info[i].frames;
            *loopStart = s_Info[i].loopStart;
        }
    }
    if (locked) {
        SDL_UnlockSpinlock(&s_InfoLock);
    }
    if (known) {
        return true;
    }

    stb_vorbis* decoder = stb_vorbis_open_filename(path, NULL, NULL);
    if (!decoder) {
        return false;
    }
    stb_vorbis_info info = stb_vorbis_get_info(decoder);
    *frames = stb_vorbis_stream_length_in_samples(decoder);
    *loopStart = 0;
    if (info.channels != 2 || info.sample_rate != RATE || *frames == 0 ||
        *frames > MAX_FRAMES) {
        stb_vorbis_close(decoder);
        return false;
    }
    stb_vorbis_comment tags = stb_vorbis_get_comment(decoder);
    for (int i = 0; i < tags.comment_list_length; i++) {
        const char* value = tags.comment_list[i];
        if (strncmp(value, "LOOPSTART=", 10) == 0) {
            char* end;
            unsigned long loop = strtoul(value + 10, &end, 10);
            if (!*end && loop < *frames) {
                *loopStart = loop;
            }
        }
    }
    stb_vorbis_close(decoder);
    return true;
}

void SaturnMusic_Prepare(const char* path) {
    size_t frames, loopStart;
    if (strlen(path) >= sizeof(s_Info[0].path) ||
        !ReadInfo(path, &frames, &loopStart)) {
        return;
    }
    SDL_LockSpinlock(&s_InfoLock);
    for (int i = 0; i < SDL_arraysize(s_Info); i++) {
        if (!s_Info[i].path[0] || !strcmp(s_Info[i].path, path)) {
            strcpy(s_Info[i].path, path);
            s_Info[i].frames = frames;
            s_Info[i].loopStart = loopStart;
            break;
        }
    }
    SDL_UnlockSpinlock(&s_InfoLock);
}

// A prepared file is not touched here: the decode thread opens it.
static SaturnStream* OpenVorbis(const char* path) {
    size_t frames, loopStart;
    if (!ReadInfo(path, &frames, &loopStart)) {
        return NULL;
    }
    VorbisStream* vorbis = SDL_calloc(1, sizeof(*vorbis) + strlen(path) + 1);
    if (!vorbis) {
        return NULL;
    }
    strcpy(vorbis->path, path);
    SaturnStream* stream = &vorbis->stream;
    stream->frames = frames;
    stream->loopStart = loopStart;
    stream->vorbis = true;
    stream->pcm = SDL_malloc(frames * 2 * sizeof(short));
    if (stream->pcm) {
        vorbis->thread = SDL_CreateThread(Decode, "saturn-music", vorbis);
    }
    if (!vorbis->thread) {
        SaturnMusic_Close(stream);
        return NULL;
    }
    return stream;
}

SaturnStream* SaturnMusic_Open(const char* ogg, const char* wav) {
    SaturnStream* stream = ogg ? OpenVorbis(ogg) : NULL;
    if (stream || !wav) {
        return stream;
    }

    SDL_AudioSpec spec;
    Uint8* pcm;
    Uint32 bytes;
    if (!SDL_LoadWAV(wav, &spec, &pcm, &bytes)) {
        return NULL;
    }
    const SDL_AudioSpec stereo = {
        .format = SDL_AUDIO_S16, .channels = 2, .freq = RATE};
    if (spec.freq != RATE || spec.format != SDL_AUDIO_S16 ||
        spec.channels != 2) {
        Uint8* converted = NULL;
        int convertedBytes = 0;
        bool ok = bytes <= SDL_MAX_SINT32 &&
                  SDL_ConvertAudioSamples(
                      &spec, pcm, bytes, &stereo, &converted, &convertedBytes);
        SDL_free(pcm);
        if (!ok) {
            return NULL;
        }
        pcm = converted;
        bytes = convertedBytes;
    }
    if (bytes >= 4 && bytes % 4 == 0) {
        stream = SDL_calloc(1, sizeof(*stream));
        if (stream) {
            stream->pcm = (short*)pcm;
            stream->ready = stream->frames = bytes / 4;
            return stream;
        }
    }
    SDL_free(pcm);
    return NULL;
}

void SaturnMusic_Join(SaturnStream* stream) {
    VorbisStream* vorbis = stream->vorbis ? (VorbisStream*)stream : NULL;
    if (vorbis && vorbis->thread) {
        SDL_SetAtomicInt(&vorbis->stop, 1);
        SDL_WaitThread(vorbis->thread, NULL);
        vorbis->thread = NULL;
    }
}

void SaturnMusic_Reap(bool wait) {
    for (VorbisStream** link = &s_Closed; *link;) {
        VorbisStream* vorbis = *link;
        if (!wait && !SDL_GetAtomicInt(&vorbis->done)) {
            link = &vorbis->next;
            continue;
        }
        *link = vorbis->next;
        SDL_WaitThread(vorbis->thread, NULL);
        SDL_free(vorbis->stream.pcm);
        SDL_free(vorbis);
    }
}

// No wait here: a running decode thread gets the stop flag, and Reap frees
// its stream when it has ended.
void SaturnMusic_Close(SaturnStream* stream) {
    VorbisStream* vorbis =
        stream && stream->vorbis ? (VorbisStream*)stream : NULL;
    if (vorbis && vorbis->thread) {
        SDL_SetAtomicInt(&vorbis->stop, 1);
        vorbis->next = s_Closed;
        s_Closed = vorbis;
    } else if (stream) {
        SDL_free(stream->pcm);
        SDL_free(stream);
    }
    SaturnMusic_Reap(false);
}

// The room files of the loaded Saturn stage (saturn_music.h). Here and not in
// stage_saturn.c: a stage module has no SDL headers, and its .bss is zeroed
// at each load and put back by rewind.
enum { LAYERS = 3, KINDS = 3, ROOM_FILES = LAYERS * KINDS };

typedef struct {
    void* data;
    int length;
} RoomFile;

static struct {
    SDL_Thread* thread;
    SDL_AtomicInt stop;
    SaturnReadFn read;
    char dir[200];
    size_t max[KINDS];
    int rooms, first;
    SDL_AtomicInt* ready; // one per room
    RoomFile* files;      // ROOM_FILES per room
} s_Rooms;

static void RoomPath(char* path, size_t size, int room, int layer, int file) {
    static const char* const names[] = {"chars", "pal", "map"};
    snprintf(path, size, "%s/native_room%d_layer%d.%s.bin", s_Rooms.dir, room,
             layer, names[file]);
}

static int SDLCALL LoadRooms(void* unused) {
    (void)unused;
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
    for (int n = 0; n < s_Rooms.rooms; n++) {
        const int room = (s_Rooms.first + n) % s_Rooms.rooms;
        bool complete = true;
        for (int i = 0; i < ROOM_FILES; i++) {
            RoomFile* f = &s_Rooms.files[room * ROOM_FILES + i];
            const size_t max = s_Rooms.max[i % KINDS];
            char path[256];
            if (SDL_GetAtomicInt(&s_Rooms.stop)) {
                return 0;
            }
            RoomPath(path, sizeof(path), room, i / KINDS, i % KINDS);
            f->data = SDL_malloc(max);
            f->length = f->data ? s_Rooms.read(path, f->data, 0, max) : -1;
            if (f->length <= 0) {
                complete = false;
            } else {
                void* fit = SDL_realloc(f->data, f->length);
                f->data = fit ? fit : f->data;
            }
        }
        // a room with a missing file stays unready: read as without a cache
        if (complete) {
            SDL_SetAtomicInt(&s_Rooms.ready[room], 1);
        }
    }
    return 0;
}

void SaturnRooms_Free(void) {
    SDL_SetAtomicInt(&s_Rooms.stop, 1);
    SDL_WaitThread(s_Rooms.thread, NULL);
    s_Rooms.thread = NULL;
    for (int i = 0; s_Rooms.files && i < s_Rooms.rooms * ROOM_FILES; i++) {
        SDL_free(s_Rooms.files[i].data);
    }
    SDL_free(s_Rooms.files);
    SDL_free(s_Rooms.ready);
    s_Rooms.files = NULL;
    s_Rooms.ready = NULL;
    s_Rooms.rooms = 0;
}

void SaturnRooms_Load(const char* dir, int rooms, int first,
                      const size_t max[3], SaturnReadFn read) {
    SaturnRooms_Free();
    SDL_SetAtomicInt(&s_Rooms.stop, 0);
    SDL_strlcpy(s_Rooms.dir, dir, sizeof(s_Rooms.dir));
    memcpy(s_Rooms.max, max, sizeof(s_Rooms.max));
    s_Rooms.read = read;
    s_Rooms.files = SDL_calloc(rooms * ROOM_FILES, sizeof(*s_Rooms.files));
    s_Rooms.ready = SDL_calloc(rooms, sizeof(*s_Rooms.ready));
    if (!s_Rooms.files || !s_Rooms.ready) {
        SaturnRooms_Free();
        return;
    }
    s_Rooms.rooms = rooms;
    s_Rooms.first = SDL_max(first, 0);
    // no thread: no room gets ready, the files are read as before
    s_Rooms.thread = SDL_CreateThread(LoadRooms, "saturn-rooms", NULL);
}

int SaturnRooms_Read(int room, int layer, int file, void* dst, size_t max) {
    char path[256];
    if (room < s_Rooms.rooms && SDL_GetAtomicInt(&s_Rooms.ready[room])) {
        const RoomFile* f =
            &s_Rooms.files[room * ROOM_FILES + layer * KINDS + file];
        memcpy(dst, f->data, f->length);
        return f->length;
    }
    RoomPath(path, sizeof(path), room, layer, file);
    return s_Rooms.read(path, dst, 0, max);
}
