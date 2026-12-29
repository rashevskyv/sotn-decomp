// SPDX-License-Identifier: AGPL-3.0-or-later
// Music files. music/<ID>.mp3 or music/<ID>.flac (44100 Hz, ID = the three
// hex digits of the start id of the XA track, 30F.mp3) plays in place of the
// XA music. tools/music/ost_map.py builds the folder and music/loops.txt.
// No file, or music_files = 0 in sotn.ini: the XA plays as on the PS1.
//
// A worker thread decodes the whole file to s16 stereo while it plays; psyz
// plays it through the CD input (volume, fades, mute and pause as on XA).
// Looping tracks jump from the loop end to the loop start with a 40 ms
// crossfade. The loop is the PS1 loop of g_XaMusicConfigs (TableLoop): a
// file that does not hold it is not played, the XA plays. The game's
// timers (D_8013AE90, D_8013AEF4) still run: their loop reads keep the file
// at its position. The pause stack of CdSoundCommand12 keeps the position.
// The Saturn stages and Music Hall share data/SATURN/music/SD*.ogg.
// Saturn playback is independent of the PS1 enhanced music setting.
#include <game.h>
#include <sfx.h>
#include <psyz/audio.h>
#include <psyz/cd.h>
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "music_files.h"
#include "music_hall.h"
#ifdef USE_SATURN_MARIA
#include "saturn_maria_pc.h"
#endif

// dr_libs by David Reid, public domain or MIT-0 (see README, Credits)
#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_OGG
#include "dr_flac.h"
#include "saturn_music.h"
#include <psyz/cdroom.h>

extern int g_MusicFiles; // wide.c, sotn.ini music_files
extern XaMusicConfig g_XaMusicConfigs[];
void PlaySfx(s16 id);
extern u8 g_SeqPlayingId;

#ifdef USE_SATURN_MARIA
static bool s_MariaDucking;
static s16 s_MariaVolumePercent = 100;

void Music_SetMariaDucking(bool enabled) { s_MariaDucking = enabled; }

void Music_UpdateMariaVolume(void) {
    // Also restore the music if a spell ends by changing player or state.
    if (g_PlayableCharacter != PLAYER_MARIA_SATURN ||
        !SaturnMariaStepDucksMusic(PLAYER.step)) {
        s_MariaDucking = false;
    }

    s16 target = s_MariaDucking ? 40 : 100;
    if (s_MariaVolumePercent != target) {
        s_MariaVolumePercent += s_MariaDucking ? -2 : 2;
    }
}

s16 Music_ScaleMariaVolume(s16 volume) {
    return volume * s_MariaVolumePercent / 100;
}
#endif

#define RATE 44100
#define XFADE (RATE * 40 / 1000)
#define CHUNK 4096 // frames per decode step and per publish

typedef struct {
    s32 id; // 0: free
    short* pcm;
    SaturnStream* saturn;
    bool enhanced;
    int files; // g_MusicFiles at the open
    bool hd;   // the file is in music/hd/
    const char* source; // "Saturn" or the file format, for the overlay
    size_t ready, frames;// decoded frames (under the audio lock), allocated
    size_t length;       // of the whole file: frames may end at the loop
    size_t start, loop_a, loop_b; // loops.txt; loop_b 0: no loop points
    size_t a, b;                  // as played: b 0 plays once
    int level;                    // gain in 1/256 (the XA's loudness)
    drmp3 mp3;
    drflac* flac;
    int channels;
    SDL_Thread* thread;
    SDL_AtomicInt stop;
} Track;

// playing, armed, two paused (the game's pause stack holds two)
#define N_TRACKS 4
static Track tracks[N_TRACKS];
static Track* s_LibrarianTrack;
static SDL_AudioStream* s_LibrarianAudio;
static size_t s_LibrarianPos;
static float s_LibrarianGain;
static PsyzCdRoom s_LibrarianRoom; // its own stream: muffled here in pause
int Psyz_AudioIsPaused(void); // psyz sdl3_audio.c
static struct {
    Track* track; // NULL: XA or nothing was playing
    size_t pos;
} saved[2];
static u8 missing_logged[0x41];

typedef struct {
    s16 id;
    const char* title;
    const char* ogg;
    const char* stem;
    const char* legacyWav;
    const char* hallWav;
    const char* legacyLoops;
    const char* hdTitle; // set: music_source alternative plays music/hd/<stem>
} SaturnTrackFile;

#define SATURN_FILE(trackId, name, source)                                     \
    .id = trackId, .title = name, .ogg = SATURN_OGG(source), .stem = source
static const SaturnTrackFile saturnTracks[] = {
    {SATURN_FILE(SATURN_BOSS_MUSIC, "Bloody Tears remix 2", "SD2B"),
     .legacyWav = SATURN_BOSS_LEGACY_WAV, .hallWav = SATURN_HALL_WAV(41),
     .legacyLoops = SOTN_DATA_DIR "/ST/STAGE15/music/loops.txt"},
    {SATURN_FILE(SATURN_MARIA_MUSIC, "Vampire Killer rmx 2", "SD2C"),
     .legacyWav = SATURN_MARIA_LEGACY_WAV, .hallWav = SATURN_HALL_WAV(37),
     .legacyLoops = SOTN_DATA_DIR "/SATURN/music/loops.txt"},
    {SATURN_FILE(SATURN_GARDEN_MUSIC, "Vampire Killer rmx 1", "SD25"),
     .hallWav = SATURN_HALL_WAV(36), .hdTitle = "Vampire Killer"},
    {SATURN_FILE(SATURN_REVERSE_GARDEN_MUSIC, "Beginning remix 1", "SD29"),
     .hallWav = SATURN_HALL_WAV(38)},
    {SATURN_FILE(SATURN_PRISON_A_MUSIC, "Chaconne c-moll A", "SD26")},
    {SATURN_FILE(SATURN_REVERSE_PRISON_MUSIC, "Vampire Killer rmx 2", "SD2C"),
     .hallWav = SATURN_HALL_WAV(37)},
    {SATURN_FILE(SATURN_PRISON_B_MUSIC, "Chaconne c-moll B", "SD27")},
    {SATURN_FILE(SATURN_RICHTER_MUSIC, "Bloody Tears remix 1", "SD2A"),
     .hallWav = SATURN_HALL_WAV(40)},
    {SATURN_FILE(SATURN_LIBRARIAN_MUSIC, "Master Librarian", "SD24"),
     .hallWav = SATURN_HALL_WAV(34)},
};
#undef SATURN_FILE

static const SaturnTrackFile* SaturnTrack(s32 id) {
    for (int i = 0; i < LEN(saturnTracks); i++) {
        if (saturnTracks[i].id == id) {
            return &saturnTracks[i];
        }
    }
    return NULL;
}

typedef enum { AUDIO_FLAC, AUDIO_WAV, AUDIO_OGG, AUDIO_MP3 } AudioFormat;
static const char* const enhancedExtensions[] = {"flac", "wav", "ogg", "mp3"};

static void EnhancedPath(
    char* path, size_t size, const char* stem, AudioFormat format) {
    snprintf(path, size, "music/%s.%s", stem, enhancedExtensions[format]);
}

static bool EnhancedFileExists(const char* stem) {
    char path[32];
    for (int format = 0; format < LEN(enhancedExtensions); format++) {
        EnhancedPath(path, sizeof(path), stem, format);
        if (SaturnMusic_FileExists(path)) {
            return true;
        }
    }
    return false;
}

// music_source alternative: music/hd/<ID>.flac (the Harmony of Despair
// arrangements, made by the Data Maker, loops in music/hd/loops.txt) plays in
// place of <ID>; the other tracks play as enhanced. Of the Saturn tracks only
// those with an hdTitle (SD25, Vampire Killer)
static const SaturnTrackFile* SaturnStem(const char* stem) {
    for (int i = 0; i < LEN(saturnTracks); i++) {
        if (!strcmp(saturnTracks[i].stem, stem)) {
            return &saturnTracks[i];
        }
    }
    return NULL;
}

static const char* HodStem(const char* stem, char hod[8]) {
    const SaturnTrackFile* saturn = SaturnStem(stem);
    snprintf(hod, 8, "hd/%s", stem);
    return g_MusicFiles == 2 && (!saturn || saturn->hdTitle) &&
                   EnhancedFileExists(hod)
               ? hod
               : stem;
}

static bool HodAvailable(void) {
    static const char* const stems[] = {
        "hd/301", "hd/30F", "hd/311", "hd/31D", "hd/31F", "hd/334", "hd/SD25"};
    static int have = -1;
    for (int i = 0; have < 0 && i < LEN(stems); i++) {
        if (EnhancedFileExists(stems[i])) {
            have = 1;
        }
    }
    if (have < 0) {
        have = 0;
    }
    return have;
}

int Music_NextSource(int source, int dir) {
    do {
        source = (source + (dir < 0 ? 2 : 1)) % 3;
    } while (source == 2 && !HodAvailable());
    return source;
}

bool Music_EnhancedAvailable(const char* stem) {
    char hod[8];
    return g_MusicFiles && EnhancedFileExists(HodStem(stem, hod));
}

// A thread reads what a Saturn track start needs, so that the start touches no
// file: the OGG headers, and which tracks have a file. It looks again at each
// Saturn stage entry: a file copied in or deleted during the run counts from
// the next entry on. A replaced OGG keeps its old length for the run.
static SDL_Thread* s_Warm;
static SDL_AtomicInt s_Warmed, s_WarmStop;
static SDL_AtomicInt s_SaturnEnhanced[LEN(saturnTracks)];
static SDL_AtomicInt s_SaturnOgg[LEN(saturnTracks)];
static SDL_AtomicInt s_SaturnHd[LEN(saturnTracks)]; // for any music_source

static bool SaturnHdFileExists(const SaturnTrackFile* track) {
    char hod[8];
    snprintf(hod, sizeof(hod), "hd/%s", track->stem);
    return track->hdTitle && EnhancedFileExists(hod);
}

static int SDLCALL WarmSaturn(void* unused) {
    (void)unused;
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
    // a later pass waits 1 s: the room files of the stage go first
    for (int ms = 0; SDL_GetAtomicInt(&s_Warmed) && ms < 1000; ms += 20) {
        if (SDL_GetAtomicInt(&s_WarmStop)) {
            return 0;
        }
        SDL_Delay(20);
    }
    for (int i = 0; i < LEN(saturnTracks); i++) {
        if (SDL_GetAtomicInt(&s_WarmStop)) {
            return 0;
        }
        SDL_SetAtomicInt(
            &s_SaturnEnhanced[i], EnhancedFileExists(saturnTracks[i].stem));
        SDL_SetAtomicInt(
            &s_SaturnOgg[i], SaturnMusic_FileExists(saturnTracks[i].ogg));
        SDL_SetAtomicInt(&s_SaturnHd[i], SaturnHdFileExists(&saturnTracks[i]));
        SaturnMusic_Prepare(saturnTracks[i].ogg);
    }
    SDL_SetAtomicInt(&s_Warmed, 1);
    return 0;
}

static void StartWarmSaturn(bool again) {
    if (s_Warm) {
        if (!again || SDL_GetThreadState(s_Warm) != SDL_THREAD_COMPLETE) {
            return;
        }
        SDL_WaitThread(s_Warm, NULL);
    }
    s_Warm = SDL_CreateThread(WarmSaturn, "saturn-headers", NULL);
}

static bool SaturnHasEnhanced(const SaturnTrackFile* track) {
    return g_MusicFiles &&
           (SDL_GetAtomicInt(&s_Warmed)
                ? SDL_GetAtomicInt(&s_SaturnEnhanced[track - saturnTracks])
                : EnhancedFileExists(track->stem));
}

static bool SaturnHasHd(const SaturnTrackFile* track) {
    return g_MusicFiles == 2 &&
           (SDL_GetAtomicInt(&s_Warmed)
                ? SDL_GetAtomicInt(&s_SaturnHd[track - saturnTracks])
                : SaturnHdFileExists(track));
}

static bool SaturnHasOgg(const SaturnTrackFile* track) {
    return SDL_GetAtomicInt(&s_Warmed)
               ? SDL_GetAtomicInt(&s_SaturnOgg[track - saturnTracks])
               : SaturnMusic_FileExists(track->ogg);
}

bool Music_SelectSaturn(s16 id, s16 fallback) {
    const SaturnTrackFile* track = SaturnTrack(id);
    StartWarmSaturn(true);
    if (!track || fallback < 0x300 || fallback >= SATURN_MUSIC_END - 1 ||
        (!SaturnHasOgg(track) && !SaturnHasHd(track) &&
         !SaturnHasEnhanced(track) && !SaturnMusic_FileExists(track->ogg) &&
         !SaturnMusic_FileExists(track->legacyWav) &&
         !SaturnMusic_FileExists(track->hallWav))) {
        return false;
    }
    g_XaMusicConfigs[id - 0x300] = g_XaMusicConfigs[fallback - 0x300];
    g_XaMusicConfigs[id + 1 - 0x300] = g_XaMusicConfigs[fallback + 1 - 0x300];
    return true;
}

static bool s_InPrison, s_NextPrisonB, s_CardArrival;
static s16 s_PrisonTrack = SATURN_PRISON_A_MUSIC;
static s16 s_LegacyName;

void Music_SaturnStageEntry(bool prison, bool library, bool libraryCard) {
    if (prison && !s_InPrison) {
        s_PrisonTrack =
            s_NextPrisonB ? SATURN_PRISON_B_MUSIC : SATURN_PRISON_A_MUSIC;
        s_NextPrisonB = !s_NextPrisonB;
    }
    s_InPrison = prison;
    s_CardArrival = library && (libraryCard || s_CardArrival);
}

s16 Music_PrisonTrack(void) { return s_PrisonTrack; }
bool Music_LibraryCardArrival(void) { return s_CardArrival; }
void Music_SetLegacySaturnName(s16 track) { s_LegacyName = track; }

// The overlay uses this name for Saturn and the file stem for enhanced PS1.
static s32 s_NowId;
static char s_NowStem[8];
static const char* s_NowName = "";
static const char* s_NowSource = "PS1";
static bool s_NowHd;
extern s16 g_PlayingXaBgmId;
// t: the file track that plays, NULL: the XA
static void SetNow(s32 id, const Track* t) {
    const bool file = t != NULL;
    s_NowSource = t ? t->source : "PS1";
    const SaturnTrackFile* track =
        SaturnTrack(id == SATURN_LEGACY_STAGE_MUSIC ? s_LegacyName : id);
    s_NowId = id;
    s_NowHd = t && t->hd;
    if (track && (file || id == SATURN_LEGACY_STAGE_MUSIC)) {
        s_NowName = s_NowHd && track->hdTitle ? track->hdTitle : track->title;
    } else if (file) {
        snprintf(s_NowStem, sizeof(s_NowStem), "%03X", id);
        s_NowName = s_NowStem;
    } else {
        s_NowName = "";
    }
}
const char* Music_NowFile(s32* id) {
    if (s_LibrarianTrack) {
        *id = SATURN_LIBRARIAN_MUSIC;
        return SaturnTrack(*id)->title;
    }
    *id = s_NowId;
    return s_NowName;
}

int Music_Now(const char** source, const char** title) {
    s32 id = s_NowId;
    *source = s_NowSource;
    *title = NULL;
    if (s_LibrarianTrack) {
        id = SATURN_LIBRARIAN_MUSIC;
        *source = s_LibrarianTrack->source;
    } else if (g_SeqPlayingId == (MU_SEQ_LIBRARIAN & 0xFF)) {
        // no file: the librarian theme is the game's sequence
        *source = "SEQ";
        *title = SaturnTrack(SATURN_LIBRARIAN_MUSIC)->title;
        return MU_SEQ_LIBRARIAN;
    } else if (!g_PlayingXaBgmId && !Music_Playing()) {
        return 0; // silence: s_NowId still holds the last track
    } else if (id == SATURN_LEGACY_STAGE_MUSIC) {
        // XA sectors, but of the Saturn audio.cue (stage_saturn.c)
        id = s_LegacyName;
        *source = "Saturn";
    }
    // a Saturn id without its file plays a PS1 fallback: not its title
    const SaturnTrackFile* track = SaturnTrack(id);
    if (track && strcmp(*source, "PS1")) {
        *title = s_NowHd && track->hdTitle ? track->hdTitle : track->title;
    }
    return id;
}

static int SDLCALL Decode(void* arg) {
    Track* t = arg;
    short buf[CHUNK * 2];
    while (t->ready < t->frames && !SDL_GetAtomicInt(&t->stop)) {
        size_t want = t->frames - t->ready, got, i;
        short* dst = t->pcm + t->ready * 2;
        if (want > CHUNK) {
            want = CHUNK;
        }
        if (t->channels == 2) {
            got = t->flac ? drflac_read_pcm_frames_s16(t->flac, want, dst)
                          : drmp3_read_pcm_frames_s16(&t->mp3, want, dst);
        } else {
            got = t->flac ? drflac_read_pcm_frames_s16(t->flac, want, buf)
                          : drmp3_read_pcm_frames_s16(&t->mp3, want, buf);
            for (i = 0; i < got; i++) {
                dst[i * 2] = dst[i * 2 + 1] = buf[i];
            }
        }
        if (!got) {
            // shorter than its header said: the rest is silence
            got = t->frames - t->ready;
            memset(dst, 0, got * 4);
        }
        if (t->level != 256) {
            for (i = 0; i < got * 2; i++) {
                int v = dst[i] * t->level / 256;
                dst[i] = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
            }
        }
        Psyz_AudioLock();
        t->ready += got;
        Psyz_AudioUnlock();
    }
    if (t->flac) {
        drflac_close(t->flac);
        t->flac = NULL;
    } else {
        drmp3_uninit(&t->mp3);
    }
    return 0;
}

static void Free(Track* t) {
    if (t->saturn) {
        SaturnMusic_Close(t->saturn);
    } else {
        SDL_SetAtomicInt(&t->stop, 1);
        if (t->thread) {
            SDL_WaitThread(t->thread, NULL);
        }
        free(t->pcm);
    }
    memset(t, 0, sizeof(*t));
}

// At exit (main.c PortShutdown): ends the decode threads. The PCM stays, as
// the audio callback may still read it until SDL closes the device.
static void Join(Track* t) {
    if (t->saturn) {
        SaturnMusic_Join(t->saturn);
    } else if (t->thread) {
        SDL_SetAtomicInt(&t->stop, 1);
        SDL_WaitThread(t->thread, NULL);
        t->thread = NULL;
        fprintf(stderr, "[exit] music thread %03X joined\n", t->id);
    }
}

void Music_Shutdown(void) {
    Music_StopLibrarian();
    int i;
    for (i = 0; i < N_TRACKS; i++) {
        Join(&tracks[i]);
    }
    SaturnMusic_Reap(true);
    SaturnRooms_Free();
    SDL_SetAtomicInt(&s_WarmStop, 1);
    SDL_WaitThread(s_Warm, NULL);
    s_Warm = NULL;
}

// the Music Hall's track, at exit as Music_Shutdown
void Music_JoinEnhancedPreview(EnhancedPreview* preview) {
    if (preview->track) {
        Join(preview->track);
    }
}

// frees the tracks that psyz does not read and the pause stack does not hold
static void Collect(void) {
    int i;
    for (i = 0; i < N_TRACKS; i++) {
        Track* t = &tracks[i];
        if (t->id && t != s_LibrarianTrack && !Psyz_CdMusicUses(t->pcm) &&
            saved[0].track != t && saved[1].track != t) {
            Free(t);
        }
    }
}

// music/loops.txt: "ID start loop_start loop_end [level]", frames at 44100 Hz
// and the gain in 1/256 (ost_map.py matches the soundtrack to the XA level)
static void Loops(Track* t, const char* path) {
    char line[96];
    unsigned id, s, a, b, l;
    int n;
    FILE* f = fopen(path, "r");
    if (!f) {
        return;
    }
    while (fgets(line, sizeof(line), f)) {
        n = sscanf(line, "%x %u %u %u %u", &id, &s, &a, &b, &l);
        if (n >= 4 && (s32)id == t->id) {
            t->start = s;
            t->loop_a = a;
            t->loop_b = b;
            t->level = n == 5 && l > 0 && l <= 1024 ? (int)l : 256;
        }
    }
    fclose(f);
}

static bool OpenSaturn(Track* t) {
    const SaturnTrackFile* track = SaturnTrack(t->id);
    const char* path = track->ogg;
    SaturnStream* stream = SaturnMusic_Open(path, NULL);
    if (!stream) {
        path = track->legacyWav;
        stream = SaturnMusic_Open(NULL, path);
    }
    if (!stream) {
        path = track->hallWav;
        stream = SaturnMusic_Open(NULL, path);
    }
    if (!stream) {
        return false;
    }
    t->saturn = stream;
    t->source = "Saturn";
    t->pcm = stream->pcm;
    t->frames = t->length = stream->frames;
    t->level = 256;
    if (stream->vorbis) {
        t->loop_a = stream->loopStart;
        t->loop_b = stream->frames;
    } else if (path == track->legacyWav && track->legacyLoops) {
        Loops(t, track->legacyLoops);
        if (t->loop_b > t->frames || t->loop_a >= t->loop_b) {
            t->loop_a = t->loop_b = 0;
        }
    }
    fprintf(stderr, "[music] %03X: %s, file %s, %.1f s\n", t->id, track->title,
            path, (double)t->frames / RATE);
    return true;
}

static const size_t* TrackReady(const Track* t) {
    return t->saturn ? &t->saturn->ready : &t->ready;
}

// The PS1 loop (func_80133FCC, CdSoundCommand6): a mode 1 track plays its
// intro (config id, unk228 vsyncs), then its loop part (config id + 1) over
// and over from the loop sector. A loops.txt loop must be as long as that
// loop part, and a loop back to the start point is right only when the intro
// is as long as the loop part (the intro is the loop part: 319, 325, 332).
// Else the loop is start + intro to start + intro + loop part of the file;
// false when the file is shorter (the soundtrack edit lacks the loop part).
// closes a file that Open does not play
static Track* Drop(Track* t) {
    if (t->saturn) {
        SaturnMusic_Close(t->saturn);
    } else {
        free(t->pcm);
        if (t->flac) {
            drflac_close(t->flac);
        } else {
            drmp3_uninit(&t->mp3);
        }
    }
    memset(t, 0, sizeof(*t));
    return NULL;
}

#define VSYNC_FRAMES (RATE / 60)
#define LOOP_SLACK RATE // 1 s; the measured loops are within 0.02 s but 307
static bool TableLoop(Track* t) {
    const XaMusicConfig* c = &g_XaMusicConfigs[t->id - 0x300];
    long intro = (long)c[0].unk228 * VSYNC_FRAMES;
    long loop = (long)c[1].unk228 * VSYNC_FRAMES;

    if (c[0].unk230 != 1) {
        return true; // one-shot (2): no loop
    }
    if (t->loop_b && labs((long)(t->loop_b - t->loop_a) - loop) <= LOOP_SLACK &&
        (t->loop_a > t->start || labs(intro - loop) <= LOOP_SLACK)) {
        return true;
    }
    if (!missing_logged[t->id - 0x300]) {
        fprintf(stderr,
                "[music] %03X: loops.txt %.2f-%.2f s is not the PS1 loop "
                "(intro %.2f s, loop %.2f s)\n",
                t->id, (double)t->loop_a / RATE, (double)t->loop_b / RATE,
                (double)intro / RATE, (double)loop / RATE);
    }
    t->loop_a = t->start + intro;
    t->loop_b = t->loop_a + loop;
    return t->loop_b <= t->frames;
}

static unsigned Le32(const unsigned char* p) {
    return (unsigned)p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 |
           (unsigned)p[3] << 24;
}

static unsigned VorbisNominalBitrate(const char* path) {
    FILE* file = fopen(path, "rb");
    unsigned char page[27], packet[24];
    unsigned bitrate = 0;
    if (!file) {
        return 0;
    }
    if (fread(page, 1, sizeof(page), file) == sizeof(page) &&
        !memcmp(page, "OggS", 4) && fseek(file, page[26], SEEK_CUR) == 0 &&
        fread(packet, 1, sizeof(packet), file) == sizeof(packet) &&
        packet[0] == 1 && !memcmp(packet + 1, "vorbis", 6)) {
        unsigned nominal = Le32(packet + 20);
        if (nominal <= 1000000) {
            bitrate = (nominal + 500) / 1000;
        }
    }
    fclose(file);
    return bitrate;
}

static unsigned WavScore(const char* path) {
    FILE* file = fopen(path, "rb");
    unsigned char riff[12], header[8], format[12];
    unsigned score = 0;
    if (!file) {
        return 0;
    }
    if (fread(riff, 1, sizeof(riff), file) == sizeof(riff) &&
        !memcmp(riff, "RIFF", 4) && !memcmp(riff + 8, "WAVE", 4)) {
        while (fread(header, 1, sizeof(header), file) == sizeof(header)) {
            unsigned bytes = Le32(header + 4);
            if (!memcmp(header, "fmt ", 4) && bytes >= sizeof(format) &&
                fread(format, 1, sizeof(format), file) == sizeof(format)) {
                unsigned tag = format[0] | format[1] << 8;
                score = tag == 1 || tag == 3 || tag == 0xFFFE
                            ? 5000
                            : Le32(format + 8) / 125;
                break;
            }
            if (bytes >= 0x7FFFFFFF ||
                fseek(file, bytes + (bytes & 1), SEEK_CUR)) {
                break;
            }
        }
    }
    fclose(file);
    return score;
}

static unsigned EnhancedBitrate(const char* path, AudioFormat format) {
    SDL_PathInfo file;
    if (!SDL_GetPathInfo(path, &file) || file.type != SDL_PATHTYPE_FILE) {
        return 0;
    }
    if (format == AUDIO_FLAC) {
        return 5001;
    }
    if (format == AUDIO_WAV) {
        return WavScore(path);
    }
    size_t frames;
    Uint64 bytes = file.size;
    if (format == AUDIO_OGG) {
        frames = SaturnMusic_OggFrames(path);
        if (frames) {
            unsigned nominal = VorbisNominalBitrate(path);
            if (nominal) {
                return nominal;
            }
        }
    } else {
        drmp3 mp3;
        if (!drmp3_init_file(&mp3, path, NULL)) {
            return 0;
        }
        if (mp3.sampleRate == RATE && mp3.isCBR) {
            unsigned bitrate = drmp3_hdr_bitrate_kbps(mp3.decoder.header);
            drmp3_uninit(&mp3);
            return bitrate;
        }
        frames = mp3.sampleRate == RATE ? drmp3_get_pcm_frame_count(&mp3) : 0;
        if (mp3.streamLength <= file.size &&
            mp3.streamLength > mp3.streamStartOffset) {
            bytes = mp3.streamLength - mp3.streamStartOffset;
        }
        drmp3_uninit(&mp3);
    }
    if (!frames) {
        return 0;
    }
    // Compare in whole kb/s, keeping Vorbis before MP3 on ties.
    return (unsigned)(bytes * 8.0 * RATE / frames / 1000 + 0.5);
}

static Track* OpenEnhancedFile(
    Track* t, const char* path, AudioFormat format, bool ps1Loop) {
    unsigned rate = RATE;
    drmp3_uint64 frames;
    s32 id = t->id;
    Uint64 t0 = SDL_GetTicksNS();

    if (format == AUDIO_FLAC) {
        t->flac = drflac_open_file(path, NULL);
        if (!t->flac) {
            return Drop(t);
        }
        rate = t->flac->sampleRate;
        t->channels = t->flac->channels;
        frames = t->flac->totalPCMFrameCount;
    } else if (format == AUDIO_MP3) {
        if (!drmp3_init_file(&t->mp3, path, NULL)) {
            return Drop(t);
        }
        rate = t->mp3.sampleRate;
        t->channels = t->mp3.channels;
        frames = drmp3_get_pcm_frame_count(&t->mp3);
    } else {
        t->saturn = SaturnMusic_Open(format == AUDIO_OGG ? path : NULL,
                                     format == AUDIO_WAV ? path : NULL);
        if (!t->saturn) {
            return Drop(t);
        }
        t->channels = 2;
        frames = t->saturn->frames;
        t->pcm = t->saturn->pcm;
        if (t->saturn->loopStart) {
            t->loop_a = t->saturn->loopStart;
            t->loop_b = frames;
        }
    }
    // at most 10 minutes, as saturn_music.c: a bad header asks for gigabytes
    if (rate != RATE || t->channels < 1 || t->channels > 2 || frames < RATE ||
        frames > 10 * 60 * RATE) {
        return Drop(t);
    }
    t->frames = t->length = frames;
    t->level = 256;
    Loops(t, strncmp(path, "music/hd/", 9) ? "music/loops.txt"
                                              : "music/hd/loops.txt");
    if (t->start >= t->frames) {
        t->start = 0;
    }
    if (t->loop_b > t->frames || t->loop_a >= t->loop_b) {
        t->loop_a = t->loop_b = 0;
    }
    if (t->loop_b && t->start >= t->loop_b) { // the file may end at loop_b
        t->start = 0;
    }
    if (ps1Loop && !TableLoop(t)) {
        if (!missing_logged[id - 0x300]) {
            fprintf(
                stderr,
                "[music] %03X: %s is %.2f s, the PS1 loop ends at %.2f s: "
                "the XA plays\n",
                id, path, (double)t->frames / RATE, (double)t->loop_b / RATE);
        }
        return Drop(t);
    }
    if (ps1Loop && t->loop_b) {
        t->frames = t->loop_b; // psyz never reads past the loop end
    }
    if (!t->saturn) {
        t->pcm = malloc(t->frames * 4);
        t->thread = t->pcm ? SDL_CreateThread(Decode, "music", t) : NULL;
        if (!t->thread) {
            return Drop(t);
        }
    }
    fprintf(stderr,
            "[music] %03X: file %s, %.1f s, %s, level %d/256, opened in "
            "%.1f ms\n",
            id, path, (double)t->frames / RATE,
            t->loop_b ? "loop points" : "no loop points", t->level,
            (SDL_GetTicksNS() - t0) / 1e6);
    void PerfLog_Music(double ms); // perf_log.c: the open blocks the frame
    PerfLog_Music((SDL_GetTicksNS() - t0) / 1e6);
    t->enhanced = true;
    t->hd = !strncmp(path, "music/hd/", 9);
    static const char* const formats[] = {"FLAC", "WAV", "OGG", "MP3"};
    t->source = formats[format];
    return t;
}

static Track* OpenEnhanced(Track* t, const char* stem, bool ps1Loop) {
    unsigned scores[LEN(enhancedExtensions)];
    char path[32];
    s32 id = t->id;
    for (int format = 0; format < LEN(enhancedExtensions); format++) {
        EnhancedPath(path, sizeof(path), stem, format);
        scores[format] = EnhancedBitrate(path, format);
        if (format <= AUDIO_WAV && scores[format] >= 5000) {
            t->id = id;
            if (OpenEnhancedFile(t, path, format, ps1Loop)) {
                return t;
            }
            scores[format] = 0;
        }
    }
    for (;;) {
        int best = -1;
        for (int format = 0; format < LEN(enhancedExtensions); format++) {
            if (scores[format] && (best < 0 || scores[format] > scores[best])) {
                best = format;
            }
        }
        if (best < 0) {
            return Drop(t);
        }
        t->id = id;
        EnhancedPath(path, sizeof(path), stem, best);
        if (OpenEnhancedFile(t, path, best, ps1Loop)) {
            return t;
        }
        scores[best] = 0;
    }
}

static Track* Open(s32 id) {
    Track* t = NULL;
    int i;

    for (i = 0; i < N_TRACKS && !t; i++) {
        t = tracks[i].id ? NULL : &tracks[i];
    }
    if (!t) {
        return NULL; // all held: the XA plays
    }
    t->id = id;
    const SaturnTrackFile* saturn = SaturnTrack(id);
    if (saturn) {
        char hod[8];
        snprintf(hod, sizeof(hod), "hd/%s", saturn->stem);
        if (SaturnHasHd(saturn) && OpenEnhanced(t, hod, false)) {
            return t;
        }
        t->id = id;
        if (SaturnHasEnhanced(saturn) && OpenEnhanced(t, saturn->stem, false)) {
            return t;
        }
        t->id = id;
        if (OpenSaturn(t)) {
            return t;
        }
        memset(t, 0, sizeof(*t));
        return NULL;
    }
    char stem[8], hod[8];
    snprintf(stem, sizeof(stem), "%03X", id);
    const char* use = HodStem(stem, hod);
    // the arrangements have their own loops, not the PS1 ones
    if (use != stem && OpenEnhanced(t, use, false)) {
        return t;
    }
    t->id = id; // a bad file in music/hd/: as enhanced
    return OpenEnhanced(t, stem, true);
}

// The librarian theme takes the place of a sequence, so the game's XA
// commands can start and stop speech without changing its playback position.
static void SDLCALL LibrarianAudio(
    void* userdata, SDL_AudioStream* audio, int additional, int total) {
    (void)total;
    const Track* track = userdata;
    const size_t sampleBytes = 2 * sizeof(short);
    const size_t end = track->loop_b ? track->loop_b : track->frames;
    // the game's audio pauses (port menu, rewind, window in the background):
    // silence, and the position waits
    if (additional <= 0 || Psyz_AudioIsPaused()) {
        return;
    }

    Psyz_AudioLock();
    size_t ready = *TrackReady(track);
    Psyz_AudioUnlock();
    if (ready > end) {
        ready = end;
    }
    for (size_t frames = additional / sampleBytes;
         frames && s_LibrarianPos < ready;) {
        size_t available = ready - s_LibrarianPos;
        size_t count = frames < available ? frames : available;
        short chunk[2 * 512];
        count = count < 512 ? count : 512;
        memcpy(chunk, track->pcm + 2 * s_LibrarianPos, count * sampleBytes);
        Psyz_CdRoomProcess(&s_LibrarianRoom, chunk, (int)count);
        if (Psyz_AudioSwapLR) {
            Psyz_AudioSwapLRS16(chunk, (int)count);
        }
        Psyz_AudioBalanceS16(chunk, (int)count, Psyz_AudioBalance);
        if (!SDL_PutAudioStreamData(audio, chunk, count * sampleBytes)) {
            return;
        }
        s_LibrarianPos += count;
        frames -= count;
        if (s_LibrarianPos == end) {
            s_LibrarianPos = track->loop_a;
        }
    }
}

bool Music_StartLibrarian(void) {
    if (s_LibrarianTrack) {
        return true;
    }
    Collect();
    Track* track = Open(SATURN_LIBRARIAN_MUSIC);
    if (!track) {
        return false;
    }
    const SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, RATE};
    s_LibrarianPos = track->start;
    s_LibrarianAudio = SDL_OpenAudioDeviceStream(
        SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, LibrarianAudio, track);
    s_LibrarianTrack = track;
    s_LibrarianGain = 0.75f;
    if (!s_LibrarianAudio || !SDL_SetAudioStreamGain(s_LibrarianAudio, 0.75f) ||
        !SDL_ResumeAudioStreamDevice(s_LibrarianAudio)) {
        Music_StopLibrarian();
        return false;
    }
    return true;
}

void Music_StopLibrarian(void) {
    if (s_LibrarianTrack) {
        if (s_LibrarianAudio) {
            SDL_DestroyAudioStream(s_LibrarianAudio);
            s_LibrarianAudio = NULL;
        }
        Free(s_LibrarianTrack);
        s_LibrarianTrack = NULL;
    }
}

// master: the game's master volume (g_volumeL, 0-127), as on the sequence
void Music_DuckLibrarian(bool voice, int master) {
    float gain = (voice ? 0.30f : 0.75f) * master / 127;
    if (s_LibrarianAudio && gain != s_LibrarianGain) {
        SDL_SetAudioStreamGain(s_LibrarianAudio, gain);
        s_LibrarianGain = gain;
    }
}

EnhancedPreview Music_OpenEnhancedPreview(const char* stem, int id) {
    EnhancedPreview preview = {0};
    char hod[8];
    if (!Music_EnhancedAvailable(stem)) {
        return preview;
    }
    Track* track = calloc(1, sizeof(*track));
    if (!track) {
        return preview;
    }
    const char* use = HodStem(stem, hod);
    const SaturnTrackFile* saturn = SaturnStem(stem);
    // hd/loops.txt names a Saturn track by its id (the level of the file)
    track->id = saturn && use != stem ? saturn->id : id;
    if (!OpenEnhanced(track, use, false)) {
        free(track);
        return preview;
    }
    return (EnhancedPreview){
        track->pcm, TrackReady(track), track->frames, track, track->source};
}

void Music_CloseEnhancedPreview(EnhancedPreview* preview) {
    if (preview->track) {
        Free(preview->track);
        free(preview->track);
        *preview = (EnhancedPreview){0};
    }
}

// the next read plays the XA (drops a file that no read took)
static void Disarm(void) { Psyz_CdSetMusic(NULL, NULL, 0, 0, 0, 0, 0); }

// CdSoundCommand4, before its CdlReadN. mode: the XA mode (2 plays once).
// Arms the file for that read and returns its length in vsyncs from the
// start point; 0: no file, the XA plays.
s32 Music_Start(s32 id, s32 mode) {
    Track* t = NULL;
    int i;

    StartWarmSaturn(false);
    Disarm();
    SetNow(id, NULL);
    if (id < 0x340) {
        // CdSoundCommand4 empties the pause stack for these ids
        saved[0].track = saved[1].track = NULL;
    }
    // the Saturn tracks have no disc music to keep: music_files 0 too
    if (!SaturnTrack(id) && (!g_MusicFiles || id < 0x300 || id > 0x340)) {
        static bool logged;
        if (!g_MusicFiles && !logged && id >= 0x300 && id <= 0x340 &&
            MusicFiles_Count() > 0) {
            logged = true;
            fprintf(stderr, "[music] music_source original: files in music/ "
                            "are not used\n");
        }
        return 0;
    }
    Collect();
    const SaturnTrackFile* saturn = SaturnTrack(id);
    const bool hd = saturn && SaturnHasHd(saturn);
    bool enhanced = !saturn || hd || SaturnHasEnhanced(saturn);
    for (i = 0; i < N_TRACKS && !t; i++) {
        if (&tracks[i] != s_LibrarianTrack && tracks[i].id == id &&
            tracks[i].enhanced == enhanced &&
            (saturn ? tracks[i].hd == hd : tracks[i].files == g_MusicFiles)) {
            t = &tracks[i];
        }
    }
    if (!t && (t = Open(id))) {
        t->files = g_MusicFiles;
    }
    if (!t) {
        if (SaturnTrack(id)) {
            fprintf(stderr, "[music] %03X: no file, the XA plays\n", id);
        } else if (!missing_logged[id - 0x300]) {
            missing_logged[id - 0x300] = 1;
            fprintf(stderr, "[music] %03X: no file, the XA plays\n", id);
        }
        return 0;
    }
    t->a = t->loop_a;
    t->b = t->loop_b;
    if (mode == 2) {
        t->a = t->b = 0; // one-shot
    } else if (!t->b) {
        t->b = t->frames; // no loop points: the whole file
    }
    if (t->b && t->a <= t->start && t->b > t->start + 2 * XFADE) {
        // the loop goes back to the start point: psyz fades into the frames
        // before loop_a, so loop_a = start + XFADE fades into the start, not
        // into the lead-in silence of the file
        t->a = t->start + XFADE;
    }
    Psyz_CdSetMusic(
        t->pcm, TrackReady(t), t->frames, t->start, t->a, t->b, XFADE);
    SetNow(id, t);
    fprintf(stderr, "[music] %03X start at audio frame %u, mode %d: %s\n", id,
            Psyz_SpuTicks(), mode, t->b ? "loops" : "plays once");
    return (s32)((t->frames - t->start + 734) / 735);
}

// 1 when some music/<ID>.flac or .mp3 of the disc tracks (0x300-0x340) is
// there; looked up once per run
bool Music_FilesAvailable(void) {
    static int have = -1;
    char stem[8];
    for (int id = 0x300; have < 0 && id <= 0x340; id++) {
        snprintf(stem, sizeof(stem), "%03X", id);
        if (EnhancedFileExists(stem)) {
            have = 1;
        }
    }
    for (int i = 0; have < 0 && i < LEN(saturnTracks); i++) {
        if (EnhancedFileExists(saturnTracks[i].stem)) {
            have = 1;
        }
    }
    if (have < 0) {
        have = HodAvailable();
    }
    return have;
}

static int s_Switched;
void Music_Switched(void) {
    // the librarian theme (file or sequence) restarts alone: the stage track
    // must not replace it. PlaySeq takes the new source, else the sequence.
    if (s_LibrarianTrack || g_SeqPlayingId == (MU_SEQ_LIBRARIAN & 0xFF)) {
        Music_StopLibrarian();
        PlaySfx(MU_SEQ_LIBRARIAN);
        return;
    }
    s_Switched = 1;
}
int Music_TakeSwitch(void) {
    int r = s_Switched;
    s_Switched = 0;
    return r;
}

// wall clock for the start-latency logs (the clock of psyz's logs)
double Music_WallMs(void) { return SDL_GetTicksNS() / 1e6; }

// 1 while a music file plays (or is armed)
bool Music_Playing(void) {
    int i;
    for (i = 0; i < N_TRACKS; i++) {
        if (tracks[i].id && Psyz_CdMusicUses(tracks[i].pcm)) {
            return true;
        }
    }
    return false;
}

// pos, loop a..b (b 0: none) and len in frames of the file, from start
static bool Progress(MusicProgress* out, size_t pos, size_t start, size_t a,
                     size_t b, size_t len) {
    if (len <= start) {
        return false;
    }
    *out = (MusicProgress){
        .pos = (pos > start ? pos - start : 0) / (double)RATE,
        .loop_a = b && a > start ? (a - start) / (double)RATE : 0,
        .loop_b = b > start ? (b - start) / (double)RATE : 0,
        .len = (len - start) / (double)RATE,
    };
    return true;
}

bool Music_Progress(MusicProgress* out) {
    const Track* t = s_LibrarianTrack;
    if (t) {
        SDL_LockAudioStream(s_LibrarianAudio); // the callback moves it
        const size_t pos = s_LibrarianPos;
        SDL_UnlockAudioStream(s_LibrarianAudio);
        return Progress(out, pos, t->start, t->loop_a,
                        t->loop_b ? t->loop_b : t->frames, t->length);
    }
    for (int i = 0; i < N_TRACKS; i++) {
        t = &tracks[i];
        const long pos = t->id ? Psyz_CdMusicPos(t->pcm) : -1;
        if (pos >= 0) {
            return Progress(
                out, (size_t)pos, t->start, t->a, t->b, t->length);
        }
    }
    const char* source;
    const char* title;
    const int id = Music_Now(&source, &title);
    int pos, a, len;
    // only the PS1 XA has a known timeline: not the Saturn XA, not SEQ
    if (!id || strcmp(source, "PS1") ||
        !CdSound_XaProgress(id, &pos, &a, &len)) {
        return false;
    }
    *out = (MusicProgress){.pos = pos / 60.0, .len = len / 60.0};
    if (a) {
        out->loop_a = a / 60.0;
        out->loop_b = out->len;
    }
    return true;
}

// CdSoundCommand6: the loop read keeps the file at its position. 1: a file
// plays, 0: the XA plays.
s32 Music_Loop(void) {
    if (!Music_Playing()) {
        Disarm();
        s_NowSource = "PS1";
        return 0;
    }
    Psyz_CdKeepMusic();
    return 1;
}

// each frame (func_801361F8): one log line when the playing file jumps back
void Music_LogLoop(void) {
    static const Track* last;
    static long last_pos;
    SaturnMusic_Reap(false);
    const Track* t = NULL;
    long pos = -1;
    int i;
    for (i = 0; i < N_TRACKS && pos < 0; i++) {
        t = &tracks[i];
        pos = t->id ? Psyz_CdMusicPos(t->pcm) : -1;
    }
    if (pos >= 0 && t == last && pos < last_pos) {
        fprintf(
            stderr,
            "[music] %03X loop: %.3f s -> %.3f s (loop %.3f-%.3f s, "
            "start %.3f s)\n",
            t->id, (double)last_pos / RATE, (double)pos / RATE,
            (double)t->a / RATE, (double)t->b / RATE, (double)t->start / RATE);
    }
    last = pos >= 0 ? t : NULL;
    last_pos = pos;
}

// CdSoundCommand12, after CdlPause: slot = the game's pause stack entry
void Music_Save(s32 slot) {
    int i;
    if (slot < 0 || slot > 1) {
        return;
    }
    saved[slot].track = NULL;
    for (i = 0; i < N_TRACKS; i++) {
        long pos = tracks[i].id ? Psyz_CdMusicPos(tracks[i].pcm) : -1;
        if (pos >= 0) {
            saved[slot].track = &tracks[i];
            saved[slot].pos = (size_t)pos;
            fprintf(stderr, "[music] %03X paused at %.3f s (slot %d)\n",
                    tracks[i].id, (double)pos / RATE, slot);
        }
    }
}

// CdSoundStartXaPlayback, before its CdlReadN: 1 = the paused file resumes
// at its position, 0 = the XA resumes by sector
s32 Music_Resume(s32 slot) {
    Track* t;
    if (slot < 0 || slot > 1 || !saved[slot].track) {
        Disarm();
        // the XA resumes: the game has put its id back (CdSoundStartXaPlayback)
        SetNow(g_PlayingXaBgmId ? g_PlayingXaBgmId + 0x300 : 0, NULL);
        return 0;
    }
    t = saved[slot].track; // kept: the game repeats this step while busy
    Psyz_CdSetMusic(
        t->pcm, TrackReady(t), t->frames, saved[slot].pos, t->a, t->b, XFADE);
    SetNow(t->id, t);
    fprintf(stderr, "[music] %03X resumed at %.3f s (slot %d)\n", t->id,
            (double)saved[slot].pos / RATE, slot);
    return 1;
}
