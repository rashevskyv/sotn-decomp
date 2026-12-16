// SPDX-License-Identifier: AGPL-3.0-or-later
#include "music_hall.h"
#include "saturn_music.h"

#include "game.h"
#include "sfx.h"
#include <SDL3/SDL.h>
#include <libcd.h>
#include <libsnd.h>
#include <psyz/audio.h>
#include <psyz/cd.h>
#include <stdio.h>
#include <string.h>

#define RATE 44100U
#define FRAMES_PER_VSYNC (RATE / 60)
#define CD_PREGAP 150
#define CD_SECTORS_PER_SECOND 75
#define XA_SECTORS_PER_SECOND (2 * CD_SECTORS_PER_SECOND)

#define MUSIC_HALL_TRACK_LOCALIZED(number, pcm, jp, en, seconds, xa, uk, es)   \
    {number, jp, en, SATURN_OGG(pcm), seconds, xa, uk, es},
#define MUSIC_HALL_TRACK(number, pcm, jp, en, seconds, xa)                     \
    MUSIC_HALL_TRACK_LOCALIZED(number, pcm, jp, en, seconds, xa, NULL, NULL)
static const MusicHallTrack tracks[] = {
#include "../../tools/datamaker/music_hall_tracks.inc"
};
#undef MUSIC_HALL_TRACK
#undef MUSIC_HALL_TRACK_LOCALIZED

extern XaMusicConfig g_XaMusicConfigs[];
extern s16 g_PlayingXaBgmId;
extern s32 g_CurCdPos;
extern s16 g_CdVolume;
extern u8 g_MuteCd;
void PlaySfx(s16 id);
bool CdSoundCommandQueueEmpty(void);
bool func_80133950(void);
void SetCdVolume(s8 serial, s16 left, s16 right);
void MakeCdLoc(u32 address, CdlLOC* location);

static bool s_Ps1Available;
static bool s_Paused, s_Reading, s_Repeat, s_OwnsCd, s_RestoreTitle;
static const MusicHallTrack* s_Track;
static SaturnStream* s_Stream;
static EnhancedPreview s_Enhanced;
static unsigned s_Position, s_XaStart;
static bool s_XaLoopPart;
static s16 s_TitleVolume;

int MusicHall_TrackCount(void) { return LEN(tracks); }

const MusicHallTrack* MusicHall_GetTrack(int number) {
    return number > 0 && number <= LEN(tracks) ? &tracks[number - 1] : NULL;
}

static const XaMusicConfig* Ps1Config(const MusicHallTrack* track) {
    return s_Ps1Available && track->ps1Id
               ? &g_XaMusicConfigs[track->ps1Id - 0x300]
               : NULL;
}

void MusicHall_SetPs1Available(bool mounted) {
    u_char leadOut = 0;
    u_char result[4] = {0};
    // A cue can parse even when its XA file is missing.
    s_Ps1Available =
        mounted && CdControl(CdlGetTD, &leadOut, result) == 1 &&
        (btoi(result[1]) * 60 + btoi(result[2])) * CD_SECTORS_PER_SECOND >
            CD_PREGAP;
}

static const char* LegacyHallPath(char* path, size_t size, int number) {
    snprintf(path, size, SOTN_DATA_DIR "/SATURN/music_hall/%d.wav", number);
    if (!SaturnMusic_FileExists(path)) {
        if (number == 37) {
            return SATURN_MARIA_LEGACY_WAV;
        }
        if (number == 41) {
            return SATURN_BOSS_LEGACY_WAV;
        }
    }
    return path;
}

static void EnhancedStem(const MusicHallTrack* track, char* stem, size_t size) {
    if (track->ps1Id) {
        snprintf(stem, size, "%03X", track->ps1Id);
    } else {
        snprintf(stem, size, "%.4s", strrchr(track->file, '/') + 1);
    }
}

bool MusicHall_OverlayText(char* out, size_t size) {
    char id[8];
    const char* source;
    const char* title = NULL;
    if (s_Track) {
        EnhancedStem(s_Track, id, sizeof(id));
        source = s_Stream         ? "Saturn"
                 : s_Enhanced.pcm ? s_Enhanced.source
                                  : "PS1";
        title = s_Track->english;
    } else {
        int now = Music_Now(&source, &title);
        if (!now) {
            return false;
        }
        snprintf(id, sizeof(id), "%03X", now);
        for (int i = 0; !title && i < LEN(tracks); i++) {
            if (tracks[i].ps1Id == now) {
                title = tracks[i].english;
            }
        }
    }
    snprintf(out, size, "%s [%s]%s%s", id, source, title ? " " : "",
             title ? title : "");
    return true;
}

MusicHallSource MusicHall_GetSource(int number) {
    const MusicHallTrack* track = MusicHall_GetTrack(number);
    char legacy[256];
    if (!track) {
        return MUSIC_HALL_UNAVAILABLE;
    }
    char stem[8];
    EnhancedStem(track, stem, sizeof(stem));
    if (Music_EnhancedAvailable(stem)) {
        return track->ps1Id ? MUSIC_HALL_PS1 : MUSIC_HALL_SATURN;
    }
    if (Ps1Config(track)) {
        return MUSIC_HALL_PS1;
    }
    return ((!track->ps1Id && SaturnMusic_FileExists(track->file)) ||
            SaturnMusic_FileExists(
                LegacyHallPath(legacy, sizeof(legacy), number)))
               ? MUSIC_HALL_SATURN
               : MUSIC_HALL_UNAVAILABLE;
}

static unsigned XaFrames(const XaMusicConfig* config) {
    return config->unk228 * FRAMES_PER_VSYNC;
}

static unsigned Ps1Frames(const XaMusicConfig* config) {
    return XaFrames(config) + (config->unk230 == 1 ? XaFrames(config + 1) : 0);
}

double MusicHall_Length(int number) {
    if (s_Track && s_Track->number == number && s_Enhanced.pcm) {
        return s_Enhanced.frames / (double)RATE;
    }
    switch (MusicHall_GetSource(number)) {
    case MUSIC_HALL_SATURN:
        return MusicHall_GetTrack(number)->saturnSeconds;
    case MUSIC_HALL_PS1: {
        const MusicHallTrack* track = MusicHall_GetTrack(number);
        const XaMusicConfig* config = Ps1Config(track);
        return config ? Ps1Frames(config) / (double)RATE : track->saturnSeconds;
    }
    default:
        return 0;
    }
}

static const short* PreviewPcm(void) {
    return s_Stream ? s_Stream->pcm : s_Enhanced.pcm;
}

static size_t PreviewFrames(void) {
    return s_Stream ? s_Stream->frames : s_Enhanced.frames;
}

static unsigned Position(void) {
    if (!s_Reading) {
        return s_Position;
    }
    if (PreviewPcm()) {
        long pos = Psyz_CdMusicPos(PreviewPcm());
        return pos >= 0 ? (unsigned)pos : s_Position;
    }
    return s_Position + (Psyz_SpuTicks() - s_XaStart);
}

bool MusicHall_Progress(MusicProgress* out) {
    if (!s_Track) {
        return Music_Progress(out);
    }
    *out = (MusicProgress){.pos = Position() / (double)RATE};
    if (PreviewPcm()) { // the preview plays the file once
        out->len = PreviewFrames() / (double)RATE;
    } else {
        const XaMusicConfig* config = Ps1Config(s_Track);
        if (!config) {
            return false;
        }
        out->len = Ps1Frames(config) / (double)RATE;
        if (config->unk230 == 1) {
            out->loop_a = XaFrames(config) / (double)RATE;
            out->loop_b = out->len;
        }
    }
    return out->len > 0;
}

int MusicHall_Current(void) { return s_Track ? s_Track->number : 0; }

double MusicHall_Elapsed(void) { return Position() / (double)RATE; }

// CD Stop makes psyz release both its playing and armed pointers.
static void ReleaseRead(void) {
    if (s_OwnsCd) {
        CdStop();
    }
    SaturnMusic_Close(s_Stream);
    s_Stream = NULL;
    Music_CloseEnhancedPreview(&s_Enhanced);
    s_Reading = false;
    s_Position = 0;
}

bool MusicHall_Play(int number) {
    const MusicHallTrack* track = MusicHall_GetTrack(number);
    SaturnStream* stream = NULL;
    if (!track) {
        return false;
    }
    char stem[8];
    EnhancedStem(track, stem, sizeof(stem));
    EnhancedPreview enhanced = Music_OpenEnhancedPreview(stem, track->ps1Id);
    if (!enhanced.pcm && !Ps1Config(track)) {
        char legacy[256];
        stream =
            SaturnMusic_Open(track->ps1Id ? NULL : track->file,
                             LegacyHallPath(legacy, sizeof(legacy), number));
        if (!stream) {
            return false;
        }
    }
    ReleaseRead();
    s_Track = track;
    s_Stream = stream;
    s_Enhanced = enhanced;
    s_Paused = false;
    return true;
}

void MusicHall_Pause(bool paused) {
    if (!s_Track || s_Paused == paused) {
        return;
    }
    if (paused && s_Reading) {
        CdPause();
        s_Position = Position();
        s_Reading = false;
    }
    s_Paused = paused;
}

// Keeps s_OwnsCd and s_RestoreTitle, so the next Play does not save the title
// music again. A save still in the game's queue is left to finish.
void MusicHall_StopTrack(void) {
    ReleaseRead();
    s_Track = NULL;
    s_Paused = false;
}

// At exit (main.c PortShutdown): the decode threads end; the PCM stays for
// the audio callback, as in Music_Shutdown
void MusicHall_Shutdown(void) {
    if (s_Stream) {
        SaturnMusic_Join(s_Stream);
    }
    Music_JoinEnhancedPreview(&s_Enhanced);
}

void MusicHall_Stop(void) {
    MusicHall_StopTrack();
    if (s_OwnsCd) {
        SsSetSerialAttr(SS_SERIAL_A, SS_MIX, SS_SOFF);
        g_CdVolume = s_TitleVolume;
        s_OwnsCd = false;
    }
    if (s_RestoreTitle) {
        PlaySfx(SET_XA_PLAYBACK);
        s_RestoreTitle = false;
    }
}

static bool Step(int direction) {
    int count = MusicHall_TrackCount();
    int start = MusicHall_Current();
    if (!start) {
        start = direction > 0 ? count : 1;
    }
    for (int n = 1; n <= count; n++) {
        int next = 1 + (start - 1 + count + n * direction) % count;
        if (MusicHall_GetSource(next) && MusicHall_Play(next)) {
            return true;
        }
    }
    return false;
}

bool MusicHall_Next(void) { return Step(1); }
bool MusicHall_Previous(void) { return Step(-1); }
void MusicHall_SetRepeat(bool repeat) { s_Repeat = repeat; }

static void StartRead(const XaMusicConfig* config) {
    u_char mode = CdlModeSpeed | CdlModeRT | CdlModeSF;
    CdlLOC location;
    u32 sector = CD_PREGAP;
    s_XaLoopPart = false;

    CdControl(CdlSetmode, &mode, NULL);
    if (PreviewPcm()) {
        const size_t* ready = s_Stream ? &s_Stream->ready : s_Enhanced.ready;
        Psyz_CdSetMusic(
            PreviewPcm(), ready, PreviewFrames(), s_Position, 0, 0, 0);
        g_CdVolume = 100;
    } else {
        unsigned offset = s_Position;
        if (config->unk230 == 1 && offset >= XaFrames(config)) {
            offset -= XaFrames(config);
            config++;
            s_XaLoopPart = true;
        }
        u_char filter[] = {config->filter_file, config->filter_channel_id % 16};
        CdControl(CdlSetfilter, filter, NULL);
        Psyz_CdSetMusic(NULL, NULL, 0, 0, 0, 0, 0);
        Psyz_CdSetPcmOverride(NULL);
        // Resume at the next matching XA sector. The filter skips the
        // interleaved sectors belonging to the other songs.
        sector += g_CurCdPos + config->cd_addr + config->filter_channel_id +
                  (u32)((uint64_t)offset * XA_SECTORS_PER_SECOND / RATE);
        g_CdVolume = config->volume;
    }
    MakeCdLoc(sector, &location);
    CdControl(CdlSetloc, (u_char*)&location, NULL);
    CdControl(CdlReadN, NULL, NULL);
    s_XaStart = Psyz_SpuTicks();
    SetCdVolume(0, g_MuteCd ? 0 : g_CdVolume, g_MuteCd ? 0 : g_CdVolume);
    SsSetSerialAttr(SS_SERIAL_A, SS_MIX, SS_SON);
    s_Reading = true;
}

void MusicHall_Update(void) {
    if (!s_Track || s_Paused) {
        return;
    }
    const XaMusicConfig* config = PreviewPcm() ? NULL : Ps1Config(s_Track);
    if (!PreviewPcm() && !config) {
        MusicHall_StopTrack();
        return;
    }
    if (!s_OwnsCd) {
        if (!CdSoundCommandQueueEmpty() || !func_80133950()) {
            return;
        }
        if (!s_RestoreTitle && g_PlayingXaBgmId) {
            s_RestoreTitle = true;
            s_TitleVolume = g_CdVolume;
            PlaySfx(SET_UNK_10); // save the game's XA/PCM position
            return;
        }
        if (!s_RestoreTitle) {
            s_TitleVolume = g_CdVolume;
        }
        s_OwnsCd = true;
    }
    unsigned position = Position();
    unsigned end = PreviewPcm() ? (unsigned)PreviewFrames() : Ps1Frames(config);
    if (position >= end) {
        if (!s_Repeat) {
            MusicHall_StopTrack();
            return;
        }
        s_Position = 0;
        s_Reading = false;
    } else if (config && config->unk230 == 1 && !s_XaLoopPart &&
               position >= XaFrames(config)) {
        s_Position = XaFrames(config);
        s_Reading = false;
    }
    if (!s_Reading) {
        StartRead(config);
    }
}
