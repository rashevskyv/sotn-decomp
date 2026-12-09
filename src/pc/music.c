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
// The Saturn boss track SATURN_BOSS_MUSIC plays data/ST/STAGE15/music/535.wav
// (tools/saturn/saturn_audio.py) the same way, also with music_files = 0.
// So does Saturn Maria's entrance track SATURN_MARIA_MUSIC,
// data/SATURN/music/537.wav.
#include <game.h>
#include <psyz/audio.h>
#include <psyz/cd.h>
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef USE_SATURN_MARIA
#include "saturn_maria_pc.h"
#endif

// dr_libs by David Reid, public domain or MIT-0 (see README, Credits)
#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_OGG
#include "dr_flac.h"

extern int g_MusicFiles; // wide.c, sotn.ini music_files
extern XaMusicConfig g_XaMusicConfigs[];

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
    size_t ready, frames; // decoded frames (under the audio lock), allocated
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
static struct {
    Track* track; // NULL: XA or nothing was playing
    size_t pos;
} saved[2];
static u8 missing_logged[0x41];

// what the debug overlay shows: the id of the last track started and the file
// stem of the music file that plays it ("" : the XA). Set on the main thread
// in Music_Start and Music_Resume only; the decode thread never touches them.
static s32 s_NowId;
static char s_NowName[8];
extern s16 g_PlayingXaBgmId; // dra/bss.c
static void SetNow(s32 id, bool file) {
    s_NowId = id;
    if (file) {
        snprintf(s_NowName, sizeof(s_NowName), "%03X", id);
    } else {
        s_NowName[0] = 0;
    }
}
const char* Music_NowFile(s32* id) {
    *id = s_NowId;
    return s_NowName;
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
    SDL_SetAtomicInt(&t->stop, 1);
    SDL_WaitThread(t->thread, NULL);
    free(t->pcm);
    memset(t, 0, sizeof(*t));
}

// At exit (main.c PortShutdown): ends the decode threads. The PCM stays, as
// the audio callback may still read it until SDL closes the device.
void Music_Shutdown(void) {
    int i;
    for (i = 0; i < N_TRACKS; i++) {
        if (tracks[i].thread) {
            SDL_SetAtomicInt(&tracks[i].stop, 1);
            SDL_WaitThread(tracks[i].thread, NULL);
            tracks[i].thread = NULL;
            fprintf(stderr, "[exit] music thread %03X joined\n", tracks[i].id);
        }
    }
}

// frees the tracks that psyz does not read and the pause stack does not hold
static void Collect(void) {
    int i;
    for (i = 0; i < N_TRACKS; i++) {
        Track* t = &tracks[i];
        if (t->id && !Psyz_CdMusicUses(t->pcm) && saved[0].track != t &&
            saved[1].track != t) {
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

// the Saturn tracks (tools/saturn/saturn_audio.py): one WAV, read whole
static bool SaturnTrack(s32 id) {
    return id == SATURN_BOSS_MUSIC || id == SATURN_MARIA_MUSIC;
}

static bool OpenSaturn(Track* t) {
    const char* dir = t->id == SATURN_MARIA_MUSIC
                          ? SOTN_DATA_DIR "/SATURN/music"
                          : SOTN_DATA_DIR "/ST/STAGE15/music";
    char path[256], loops[256];
    SDL_AudioSpec spec;
    Uint8* wav;
    Uint32 len;

    snprintf(path, sizeof(path), "%s/%03X.wav", dir, t->id);
    if (!SDL_LoadWAV(path, &spec, &wav, &len)) {
        return false;
    }
    t->pcm = spec.format == SDL_AUDIO_S16 && spec.channels == 2 &&
                     spec.freq == RATE && len >= RATE * 4
                 ? malloc(len)
                 : NULL;
    if (t->pcm) {
        memcpy(t->pcm, wav, len);
        t->frames = t->ready = len / 4;
        t->level = 256;
        snprintf(loops, sizeof(loops), "%s/loops.txt", dir);
        Loops(t, loops);
        if (t->loop_b > t->frames || t->loop_a >= t->loop_b) {
            t->loop_a = t->loop_b = 0;
        }
        fprintf(stderr, "[music] %03X: file %s, %.1f s, %s\n", t->id, path,
                (double)t->frames / RATE,
                t->loop_b ? "loop points" : "no loop points");
    } else {
        fprintf(stderr, "[music] %03X: %s: not 44100 Hz s16 stereo\n", t->id,
                path);
    }
    SDL_free(wav);
    return t->pcm != NULL;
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
    free(t->pcm);
    if (t->flac) {
        drflac_close(t->flac);
    } else {
        drmp3_uninit(&t->mp3);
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

static Track* Open(s32 id) {
    char path[32];
    unsigned rate = 0;
    drmp3_uint64 n = 0;
    Track* t = NULL;
    int i;
    Uint64 t0 = SDL_GetTicksNS();

    for (i = 0; i < N_TRACKS && !t; i++) {
        t = tracks[i].id ? NULL : &tracks[i];
    }
    if (!t) {
        return NULL; // all held: the XA plays
    }
    t->id = id;
    if (SaturnTrack(id)) {
        if (OpenSaturn(t)) {
            return t;
        }
        memset(t, 0, sizeof(*t));
        return NULL;
    }
    snprintf(path, sizeof(path), "music/%03X.flac", id);
    t->flac = drflac_open_file(path, NULL);
    if (t->flac) {
        rate = t->flac->sampleRate;
        t->channels = t->flac->channels;
        n = t->flac->totalPCMFrameCount;
    } else {
        snprintf(path, sizeof(path), "music/%03X.mp3", id);
        if (!drmp3_init_file(&t->mp3, path, NULL)) {
            t->id = 0;
            return NULL;
        }
        rate = t->mp3.sampleRate;
        t->channels = t->mp3.channels;
        n = drmp3_get_pcm_frame_count(&t->mp3); // the LAME header: no scan
    }
    if (rate != RATE || t->channels < 1 || t->channels > 2 || n < RATE) {
        fprintf(stderr, "[music] %03X: %s: %u Hz, %d channels, %u frames: "
                        "not 44100 Hz mono or stereo, the XA plays\n",
                id, path, rate, t->channels, (unsigned)n);
        return Drop(t);
    }
    t->frames = (size_t)n;
    t->level = 256;
    Loops(t, "music/loops.txt");
    if (t->start >= t->frames) {
        t->start = 0;
    }
    if (t->loop_b > t->frames || t->loop_a >= t->loop_b) {
        t->loop_a = t->loop_b = 0;
    }
    if (!TableLoop(t)) {
        if (!missing_logged[id - 0x300]) {
            fprintf(stderr,
                    "[music] %03X: %s is %.2f s, the PS1 loop ends at %.2f s: "
                    "the XA plays\n",
                    id, path, (double)t->frames / RATE,
                    (double)t->loop_b / RATE);
        }
        return Drop(t);
    }
    if (t->loop_b) {
        t->frames = t->loop_b; // psyz never reads past the loop end
    }
    t->pcm = malloc(t->frames * 4);
    t->thread = t->pcm ? SDL_CreateThread(Decode, "music", t) : NULL;
    if (!t->thread) {
        fprintf(stderr, "[music] %03X: no memory or thread, the XA plays\n",
                id);
        return Drop(t);
    }
    fprintf(stderr,
            "[music] %03X: file %s, %.1f s, %s, level %d/256, opened in "
            "%.1f ms\n",
            id, path, (double)t->frames / RATE,
            t->loop_b ? "loop points" : "no loop points", t->level,
            (SDL_GetTicksNS() - t0) / 1e6);
    return t;
}

// the next read plays the XA (drops a file that no read took)
static void Disarm(void) { Psyz_CdSetMusic(NULL, NULL, 0, 0, 0, 0, 0); }

// CdSoundCommand4, before its CdlReadN. mode: the XA mode (2 plays once).
// Arms the file for that read and returns its length in vsyncs from the
// start point; 0: no file, the XA plays.
s32 Music_Start(s32 id, s32 mode) {
    Track* t = NULL;
    int i;

    Disarm();
    SetNow(id, false);
    if (id < 0x340) {
        // CdSoundCommand4 empties the pause stack for these ids
        saved[0].track = saved[1].track = NULL;
    }
    // the Saturn tracks have no disc music to keep: music_files 0 too
    if (!SaturnTrack(id) &&
        (!g_MusicFiles || id < 0x300 || id > 0x340)) {
        return 0;
    }
    Collect();
    for (i = 0; i < N_TRACKS && !t; i++) {
        t = tracks[i].id == id ? &tracks[i] : NULL; // still held: no decode
    }
    if (!t) {
        t = Open(id);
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
    Psyz_CdSetMusic(t->pcm, &t->ready, t->frames, t->start, t->a, t->b, XFADE);
    SetNow(id, true);
    fprintf(stderr, "[music] %03X start at audio frame %u, mode %d: %s\n", id,
            Psyz_SpuTicks(), mode, t->b ? "loops" : "plays once");
    return (s32)((t->frames - t->start + 734) / 735);
}

// 1 when some music/<ID>.flac or .mp3 of the disc tracks (0x300-0x340) is
// there; looked up once per run
bool Music_FilesAvailable(void) {
    static int have = -1;
    char path[32];
    FILE* f;
    int id;
    for (id = 0x300; have < 0 && id <= 0x340; id++) {
        snprintf(path, sizeof(path), "music/%03X.flac", id);
        f = fopen(path, "rb");
        if (!f) {
            snprintf(path, sizeof(path), "music/%03X.mp3", id);
            f = fopen(path, "rb");
        }
        if (f) {
            fclose(f);
            have = 1;
        }
    }
    if (have < 0) {
        have = 0;
    }
    return have;
}

static int s_Switched;
void Music_Switched(void) { s_Switched = 1; }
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

// CdSoundCommand6: the loop read keeps the file at its position. 1: a file
// plays, 0: the XA plays.
s32 Music_Loop(void) {
    if (!Music_Playing()) {
        Disarm();
        return 0;
    }
    Psyz_CdKeepMusic();
    return 1;
}

// each frame (func_801361F8): one log line when the playing file jumps back
void Music_LogLoop(void) {
    static const Track* last;
    static long last_pos;
    const Track* t = NULL;
    long pos = -1;
    int i;
    for (i = 0; i < N_TRACKS && pos < 0; i++) {
        t = &tracks[i];
        pos = t->id ? Psyz_CdMusicPos(t->pcm) : -1;
    }
    if (pos >= 0 && t == last && pos < last_pos) {
        fprintf(stderr,
                "[music] %03X loop: %.3f s -> %.3f s (loop %.3f-%.3f s, "
                "start %.3f s)\n",
                t->id, (double)last_pos / RATE, (double)pos / RATE,
                (double)t->a / RATE, (double)t->b / RATE,
                (double)t->start / RATE);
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
        SetNow(g_PlayingXaBgmId ? g_PlayingXaBgmId + 0x300 : 0, false);
        return 0;
    }
    t = saved[slot].track; // kept: the game repeats this step while busy
    Psyz_CdSetMusic(t->pcm, &t->ready, t->frames, saved[slot].pos, t->a, t->b,
                    XFADE);
    SetNow(t->id, true);
    fprintf(stderr, "[music] %03X resumed at %.3f s (slot %d)\n", t->id,
            (double)saved[slot].pos / RATE, slot);
    return 1;
}
