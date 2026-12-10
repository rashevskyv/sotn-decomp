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

typedef struct {
    SaturnStream stream;
    SDL_Thread* thread;
    SDL_AtomicInt stop;
    stb_vorbis* decoder;
} VorbisStream;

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

    while (pos < stream->frames && !SDL_GetAtomicInt(&vorbis->stop)) {
        size_t remaining = stream->frames - pos;
        int frames = remaining < CHUNK ? (int)remaining : CHUNK;
        short* output = stream->pcm + 2 * pos;
        int got = stb_vorbis_get_samples_short_interleaved(
            vorbis->decoder, 2, output, frames * 2);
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
    stb_vorbis_close(vorbis->decoder);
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

static SaturnStream* OpenVorbis(const char* path) {
    stb_vorbis* decoder = stb_vorbis_open_filename(path, NULL, NULL);
    if (!decoder) {
        return NULL;
    }
    stb_vorbis_info info = stb_vorbis_get_info(decoder);
    size_t frames = stb_vorbis_stream_length_in_samples(decoder);
    if (info.channels != 2 || info.sample_rate != RATE || frames == 0 ||
        frames > MAX_FRAMES) {
        stb_vorbis_close(decoder);
        return NULL;
    }
    VorbisStream* vorbis = SDL_calloc(1, sizeof(*vorbis));
    if (!vorbis) {
        stb_vorbis_close(decoder);
        return NULL;
    }
    SaturnStream* stream = &vorbis->stream;
    stream->frames = frames;
    stream->vorbis = true;
    vorbis->decoder = decoder;

    stb_vorbis_comment tags = stb_vorbis_get_comment(decoder);
    for (int i = 0; i < tags.comment_list_length; i++) {
        const char* value = tags.comment_list[i];
        if (strncmp(value, "LOOPSTART=", 10) == 0) {
            char* end;
            unsigned long loop = strtoul(value + 10, &end, 10);
            if (!*end && loop < frames) {
                stream->loopStart = loop;
            }
        }
    }
    stream->pcm = SDL_malloc(frames * 2 * sizeof(short));
    if (stream->pcm) {
        vorbis->thread = SDL_CreateThread(Decode, "saturn-music", vorbis);
    }
    if (!vorbis->thread) {
        stb_vorbis_close(decoder);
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

void SaturnMusic_Close(SaturnStream* stream) {
    if (stream) {
        SaturnMusic_Join(stream);
        SDL_free(stream->pcm);
        SDL_free(stream);
    }
}
