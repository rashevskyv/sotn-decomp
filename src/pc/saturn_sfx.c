// SPDX-License-Identifier: AGPL-3.0-or-later
// Saturn-only sounds of the Saturn stages 15 (Underground Garden) and 16
// (Cursed Prison). The stage code plays the Saturn ids (0x8F6..0x916, past
// the PS1 table). tools/saturn/saturn_audio.py renders them from the owner's
// disc into data/ST/<STAGE>/sfx/<ID>.wav, 44100 Hz s16 stereo. A WAV plays on
// a second SDL3 audio device, mixed by SDL beside the psyz SPU stream. No
// WAV: the PS1 stand-in below plays through the PS1 sound engine.
#include <game.h>
#include <sfx.h>
#include <SDL3/SDL.h>
#include <psyz/audio.h>
#include <psyz/cdroom.h>
#include <stdio.h>
#include <stdlib.h>
#include "pc.h"
#include "sound_settings.h"
#include "audio_haptic_debug.h"
#include "saturn_maria_fidelity.h"

#define FIRST 0x8F6 // the first id past the PS1 table (SFX_LAST 0x8F5)
#define LAST 0x916  // the Saturn PlaySfx accepts 0x600..0x916
#define N_IDS (LAST - FIRST + 1)
#define N_VOICES 8

extern u16 g_SfxVolumeMultiplier; // dra: the game's sfx fade, 0x7F = full
extern u8 D_801390A8;             // dra: the applied SPU sound mode

// Saturn id -> PS1 stand-in (the sound the stage played before)
static const struct {
    s16 id, ps1;
} s_StandIns[] = {
    {0x8F7, SFX_EXPLODE_FAST_B},         // boss bomb
    {0x8F8, SFX_SKELETON_DEATH_C},       // boss death
    {0x8FA, SFX_SCRAPE_B},               // tree face falls
    {0x8FB, SFX_BLOODY_ZOMBIE_SPLATTER}, // tree face bursts
    {0x8FC, SFX_BLOODY_ZOMBIE_SPLATTER}, // tree hurt
    {0x8FD, SFX_STONE_ROSE_DEATH},       // tree death
    {0x8FE, SFX_WEAPON_SWISH_C},         // gargoyle claw
    {0x8FF, SFX_WALL_DEBRIS_B},          // gargoyle debris
    {0x900, SFX_MAGIC_WEAPON_APPEAR_B},  // Specter vanishes
    {0x901, SFX_MAGIC_NOISE_SWEEP},      // Specter cry
    {0x903, SFX_FIRE_SHOT},              // Will-o'-Wisp burst
    {0x90B, SFX_VENUS_WEED_DEATH},       // Man-eater bursts
    {0x90C, SFX_SCRAPE_B},               // Man-eater opens
    {0x90D, SFX_WEAPON_STAB_B},          // Man-eater snaps
    {0x90E, SFX_SKELETON_DEATH_B},       // Gardener dies
    {0x90F, SFX_WEAPON_SWISH_A},         // Gardener shears
    {0x911, SFX_MERMAN_DEATH},           // Leaper dies
    {0x912, SFX_WATER_SPLASH_JUMP},      // Leaper jumps out
    {0x913, SFX_WATER_SPLASH_MOVE},      // Leaper falls in
};

typedef struct {
    u8 tried;   // 1: looked for the file
    Uint8* pcm; // NULL: no file
    Uint32 len;
} Wav;

static Wav s_Wavs[2][N_IDS]; // stage 15, stage 16
static SDL_AudioDeviceID s_Device;
static SDL_AudioStream* s_Voices[N_VOICES];
static bool s_DeviceFailed;
static bool s_Looked; // for WAVs at the start

// what a voice still has to play. The audio thread scales it as it goes: the
// longest sound is 700 KB, too long a copy for a game frame. Guarded by the
// lock of the voice's stream.
static struct VoiceState {
    const short* pcm; // of a Wav, never freed
    Uint32 at, n;     // samples
    int left, right;  // 1/(0x7F*0x7F)
    bool mono;
} s_State[N_VOICES];

// guards tried, pcm and len of each Wav against the preload thread; never held
// during a card read. Set once a Wav is tried, they stay.
static SDL_Mutex* s_WavLock;
static SDL_Thread* s_Preload;
static SDL_AtomicInt s_Preloading, s_Quit;

static const char* StageDir(int stage) { return stage ? "STAGE16" : "STAGE15"; }

// 0: stage 15, 1: stage 16, -1: not a Saturn stage with sounds
static int SaturnStage(void) {
    return (int)g_StageId == STAGE_ID_SATURN_15 ? 0
           : (int)g_StageId == STAGE_ID_SATURN_16
               ? 1
               : -1;
}

static s16 StandIn(s16 id) {
    int i;
    for (i = 0; i < LEN(s_StandIns); i++) {
        if (s_StandIns[i].id == id) {
            return s_StandIns[i].ps1;
        }
    }
    return 0; // no stand-in: nothing plays
}

// the room reverb of save and teleport rooms on the sounds of this device too
static void SDLCALL RoomReverb(
    void* userdata, const SDL_AudioSpec* spec, float* buffer, int bytes) {
    static PsyzRoomReverb reverb; // audio thread
    const float sfx = Psyz_AudioPercent(1000, Psyz_AudioSfxVolume) / 1000.0f;
    (void)userdata;
    for (int i = 0; sfx != 1.0f && i < bytes / (int)sizeof(float); i++) {
        buffer[i] *= sfx; // sfx_volume, before the reverb: it stays in step
    }
    Psyz_RoomReverbF32(
        &reverb, buffer, bytes / (int)(sizeof(float) * spec->channels),
        spec->channels);
    if (spec->channels == 2) {
        if (Psyz_AudioSwapLR) {
            Psyz_AudioSwapLRF32(buffer, bytes / (int)(sizeof(float) * 2));
        }
        Psyz_AudioBalanceF32(
            buffer, bytes / (int)(sizeof(float) * 2), Psyz_AudioBalance);
    }
}

static void SDLCALL Feed(
    void* userdata, SDL_AudioStream* stream, int more, int total) {
    struct VoiceState* v = userdata;
    short buf[1024];
    (void)total;
    while (more > 0 && v->at + 1 < v->n) {
        int i, n = MIN(v->n - v->at, LEN(buf)) & ~1;
        const short* src = v->pcm + v->at;
        for (i = 0; i < n; i += 2) {
            if (v->mono) {
                int sample = ((int)src[i] + src[i + 1]) / 2;
                buf[i] = buf[i + 1] = sample * v->left / (0x7F * 0x7F);
            } else {
                buf[i] = src[i] * v->left / (0x7F * 0x7F);
                buf[i + 1] = src[i + 1] * v->right / (0x7F * 0x7F);
            }
        }
        SDL_PutAudioStreamData(stream, buf, n * 2);
        v->at += n;
        more -= n * 2;
    }
}

static bool OpenDevice(void) {
    SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, 44100};
    int i;

    if (s_Device || s_DeviceFailed) {
        return s_Device != 0;
    }
    PerfLog_SubBegin(PERF_SUB_SATSFX);
    s_Device = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
    if (s_Device) {
        SDL_SetAudioPostmixCallback(s_Device, RoomReverb, NULL);
    }
    for (i = 0; s_Device && i < N_VOICES; i++) {
        s_Voices[i] = SDL_CreateAudioStream(&spec, NULL);
        if (!s_Voices[i] ||
            !SDL_SetAudioStreamGetCallback(s_Voices[i], Feed, &s_State[i]) ||
            !SDL_BindAudioStream(s_Device, s_Voices[i])) {
            SDL_CloseAudioDevice(s_Device); // also unbinds the streams
            s_Device = 0;
        }
    }
    if (!s_Device) {
        s_DeviceFailed = true;
        fprintf(stderr, "[satsfx] no audio device: %s; PS1 stand-ins play\n",
                SDL_GetError());
    }
    PerfLog_SubEnd(PERF_SUB_SATSFX);
    return s_Device != 0;
}

static bool s_Waiting; // a room wanted a load while another one ran
void SaturnSfx_OnRoom(void);

// The first open took 230 ms on the Switch 2 (0.8.283 perf log: a 233.9 ms
// frame at the first Saturn sound of the session), so it opens at the start of
// the game when there are WAVs to play. Called each frame (sotn.c): the psyz
// audio starts some way into the boot.
void SaturnSfx_Open(void) {
    static const char* const dirs[] = {
        SOTN_DATA_DIR "/ST/STAGE15/sfx", SOTN_DATA_DIR "/ST/STAGE16/sfx",
        SOTN_DATA_DIR "/SATURN/sfx", SOTN_DATA_DIR "/PSP/maria_boss"};
    int i;
    if (s_Waiting && !SDL_GetAtomicInt(&s_Preloading)) {
        s_Waiting = false;
        SaturnSfx_OnRoom();
    }
    if (s_Looked || !SDL_WasInit(SDL_INIT_AUDIO)) {
        return;
    }
    s_Looked = true;
    for (i = 0; i < LEN(dirs); i++) {
        if (SDL_GetPathInfo(dirs[i], NULL)) {
            if (OpenDevice()) {
                fprintf(stderr, "[satsfx] audio device open\n");
            }
            return;
        }
    }
}

// the Switch reopens the audio device after sleep: no stream may hold it open
void SaturnSfx_Close(void) {
    int i;
    for (i = 0; i < N_VOICES; i++) {
        SDL_DestroyAudioStream(s_Voices[i]);
        s_Voices[i] = NULL;
        s_State[i].n = s_State[i].at = 0;
    }
    if (s_Device) {
        SDL_CloseAudioDevice(s_Device);
        s_Device = 0;
    }
    s_Looked = false; // the next frame opens it again
}

static bool Tried(Wav* w) {
    SDL_LockMutex(s_WavLock);
    bool tried = w->tried;
    SDL_UnlockMutex(s_WavLock);
    return tried;
}

// the first load of a Wav wins, a second copy is freed. pcm NULL: no file.
static void Publish(Wav* w, Uint8* pcm, Uint32 len) {
    SDL_LockMutex(s_WavLock);
    if (w->tried) {
        SDL_free(pcm);
    } else {
        w->pcm = pcm;
        w->len = len;
        w->tried = 1;
    }
    SDL_UnlockMutex(s_WavLock);
}

static bool GoodSpec(const SDL_AudioSpec* spec) {
    return spec->format == SDL_AUDIO_S16 && spec->channels == 2 &&
           spec->freq == 44100;
}

static Wav* Load(int stage, s16 id) {
    Wav* w = &s_Wavs[stage][id - FIRST];
    char path[256];
    SDL_AudioSpec spec;
    Uint8* pcm = NULL;
    Uint32 len = 0;

    if (Tried(w)) {
        return w;
    }
    snprintf(path, sizeof(path), SOTN_DATA_DIR "/ST/%s/sfx/%03X.wav",
             StageDir(stage), id);
    PerfLog_SubBegin(PERF_SUB_SATSFX);
    bool loaded = SDL_LoadWAV(path, &spec, &pcm, &len);
    PerfLog_SubEnd(PERF_SUB_SATSFX);
    if (!loaded) {
        pcm = NULL;
        fprintf(stderr, "[satsfx] %s %03X: no file %s, PS1 stand-in %03X\n",
                StageDir(stage), id, path, StandIn(id));
    } else if (!GoodSpec(&spec)) {
        fprintf(stderr, "[satsfx] %s: not 44100 Hz s16 stereo, PS1 stand-in\n",
                path);
        SDL_free(pcm);
        pcm = NULL;
    }
    Publish(w, pcm, len);
    return w;
}

// one voice: a free one, else the one nearest to its end
static int Voice(void) {
    int i, best = 0, least = 0x7FFFFFFF;
    for (i = 0; i < N_VOICES; i++) {
        SDL_LockAudioStream(s_Voices[i]);
        int queued = SDL_GetAudioStreamQueued(s_Voices[i]) +
                     (int)(s_State[i].n - s_State[i].at) * 2;
        SDL_UnlockAudioStream(s_Voices[i]);
        if (queued < least) {
            least = queued;
            best = i;
        }
    }
    return best;
}

// vol 0..0x7F, with legacy or strong pan from the sound engine
static void PlayPcm(Wav* w, s32 vol, s32 pan) {
    // ponytail: unity gain, not matched to the loudness of the PS1 SPU mix;
    // scale it here if the Saturn sounds stand out
    int gain = vol * g_SfxVolumeMultiplier; // 1/(0x7F*0x7F)
    bool mono = D_801390A8 == MONO_SOUND;
    int farGain;
    if (SoundPan_IsStrong(pan)) {
        int far = SoundPan_FarGain(pan);
        farGain = gain * far * far / (SFX_PAN_UNITY * SFX_PAN_UNITY);
    } else {
        farGain = gain * (SFX_PAN_LEGACY_MAX - abs(pan)) / SFX_PAN_LEGACY_MAX;
    }
    int left = pan > 0 ? farGain : gain;
    int right = pan < 0 ? farGain : gain;
    AudioHaptic_RecordKeyOn(
        0, (mono ? gain : left) / 0x7F, (mono ? gain : right) / 0x7F);
    int v = Voice();
    SDL_LockAudioStream(s_Voices[v]);
    SDL_ClearAudioStream(s_Voices[v]);
    s_State[v] = (struct VoiceState){
        (const short*)w->pcm, 0, w->len / 2, mono ? gain : left, right, mono};
    SDL_UnlockAudioStream(s_Voices[v]);
}

static void Play(Wav* w, s32 vol, s32 pan) {
    PerfLog_SubBegin(PERF_SUB_SATPLAY);
    PlayPcm(w, vol, pan);
    PerfLog_SubEnd(PERF_SUB_SATPLAY);
}

static void EntranceMusic(s16* id) {
    if (!g_LastRoom.active || g_LastRoom.stage != (int)g_StageId) {
        return;
    }
    unsigned layout = g_api.o.rooms[g_LastRoom.room].load.tileLayoutId;
    if (!SatMariaOwnStageMusic(g_StageId, layout)) {
        return;
    }
    s16 track;
    if (g_PlayableCharacter == PLAYER_RICHTER) {
        track = SATURN_RICHTER_MUSIC;
#ifdef USE_SATURN_MARIA
    } else if (g_PlayableCharacter == PLAYER_MARIA_SATURN) {
        track = SATURN_MARIA_MUSIC;
#endif
    } else {
        return;
    }
    if (Music_SelectSaturn(track, *id)) {
        *id = track;
    }
}

// Saturn Maria: the bank 1 ids 0x700..0x72F are her SD_MARI.CRT sounds;
// saturn_audio.py renders them into data/SATURN/sfx/<ID>.wav. The PS1
// sounds with these ids belong to stage monsters, so no WAV plays nothing.
// Also her horse ride's voice clips 0x5DB (hooves) and 0x5DC (neigh),
// src/pc/saturn_horse.c.
#define MARIA_FIRST 0x700
#define MARIA_LAST 0x72F
#define HORSE_FIRST 0x5DB
#define HORSE_LAST 0x5DC
static Wav s_MariaWavs[MARIA_LAST - MARIA_FIRST + 1];
static Wav s_HorseWavs[HORSE_LAST - HORSE_FIRST + 1];

// w with its WAV loaded once from path, or NULL: no file or a wrong format
static Wav* LoadWav(Wav* w, const char* path) {
    SDL_AudioSpec spec;

    if (!Tried(w)) {
        Uint8* pcm = NULL;
        Uint32 len = 0;
        PerfLog_SubBegin(PERF_SUB_SATSFX);
        bool loaded = SDL_LoadWAV(path, &spec, &pcm, &len);
        PerfLog_SubEnd(PERF_SUB_SATSFX);
        if (!loaded) {
            pcm = NULL;
            fprintf(stderr, "[satsfx] no file %s, no sound\n", path);
        } else if (!GoodSpec(&spec)) {
            fprintf(stderr, "[satsfx] %s: not 44100 Hz s16 stereo\n", path);
            SDL_free(pcm);
            pcm = NULL;
        }
        Publish(w, pcm, len);
    }
    return w->pcm ? w : NULL;
}

bool SaturnSfx_PlayMaria(s16 id) {
    Wav* w;
    char path[256];

    if (id >= HORSE_FIRST && id <= HORSE_LAST) {
        w = &s_HorseWavs[id - HORSE_FIRST];
    } else if (id >= MARIA_FIRST && id <= MARIA_LAST) {
        w = &s_MariaWavs[id - MARIA_FIRST];
    } else {
        return false;
    }
    if (!OpenDevice()) {
        return false;
    }
    snprintf(path, sizeof(path), SOTN_DATA_DIR "/SATURN/sfx/%03X.wav", id);
    if (!LoadWav(w, path)) {
        return false;
    }
    Play(w, 0x7F, 0);
    fprintf(stderr, "[satsfx] Maria %03X: file SATURN/sfx/%03X.wav\n", id, id);
    return true;
}

// The PSP Maria boss (src/st/cen/e_maria_pc.c): her shout id 0x8E6..0x8F5.
// The PSP's: data/PSP/maria_boss/<ID>.wav (tools/maria-sfx boss-wav). With
// the Japanese boss voice (Voice_BossJp) her Saturn shout of the same words,
// data/SATURN/sfx/maria_boss/<Saturn ID>.wav (saturn_audio.py), else the PSP's.
#define BOSS_FIRST 0x8E6
#define BOSS_COUNT 16
static const s16 s_BossSaturn[BOSS_COUNT] = {
    0x8B7, 0x8B8, 0x8B9, 0x8BA, 0x8BB, 0x8BC, 0x8BD, 0x8C4, // ha.. Genbu
    0x8C3, 0x8C1, 0x8C2, 0x8BF, 0x8C8, 0x8C5, 0x8C7, 0x8CA, // Byakko.. death
};
static Wav s_BossWavs[2][BOSS_COUNT]; // PSP, Saturn

enum { PRE_STAGE15 = 1, PRE_STAGE16 = 2, PRE_MARIA = 4, PRE_BOSS = 8 };

static int s_PreFiles; // the preload thread only, for its log line
static unsigned s_PreBytes;

// ahead of the first use, on the preload thread. A missing or wrong file is
// left to the game thread: it says so when the sound is asked for.
static void PreloadOne(Wav* w, const char* fmt, int id) {
    char path[256];
    SDL_AudioSpec spec;
    Uint8* pcm;
    Uint32 len;
    if (SDL_GetAtomicInt(&s_Quit) || Tried(w)) {
        return;
    }
    snprintf(path, sizeof(path), fmt, id);
    if (!SDL_LoadWAV(path, &spec, &pcm, &len)) {
        return;
    }
    if (GoodSpec(&spec)) {
        Publish(w, pcm, len);
        s_PreFiles++;
        s_PreBytes += len;
    } else {
        SDL_free(pcm);
    }
}

static int SDLCALL PreloadThread(void* userdata) {
    const int what = (int)(intptr_t)userdata;
    const Uint64 t0 = SDL_GetTicks();
    int i;
    s_PreFiles = 0;
    s_PreBytes = 0;
    for (i = 0; i < N_IDS; i++) {
        if (what & PRE_STAGE15) {
            PreloadOne(&s_Wavs[0][i], SOTN_DATA_DIR "/ST/STAGE15/sfx/%03X.wav",
                       FIRST + i);
        }
        if (what & PRE_STAGE16) {
            PreloadOne(&s_Wavs[1][i], SOTN_DATA_DIR "/ST/STAGE16/sfx/%03X.wav",
                       FIRST + i);
        }
    }
    for (i = 0; what & PRE_MARIA && i < LEN(s_MariaWavs); i++) {
        PreloadOne(&s_MariaWavs[i], SOTN_DATA_DIR "/SATURN/sfx/%03X.wav",
                   MARIA_FIRST + i);
    }
    for (i = 0; what & PRE_MARIA && i < LEN(s_HorseWavs); i++) {
        PreloadOne(&s_HorseWavs[i], SOTN_DATA_DIR "/SATURN/sfx/%03X.wav",
                   HORSE_FIRST + i);
    }
    for (i = 0; what & PRE_BOSS && i < BOSS_COUNT; i++) {
        PreloadOne(&s_BossWavs[0][i], SOTN_DATA_DIR "/PSP/maria_boss/%03X.wav",
                   BOSS_FIRST + i);
    }
    fprintf(stderr, "[satsfx] preload %d: %d files, %u KB, %d ms\n", what,
            s_PreFiles, s_PreBytes >> 10, (int)(SDL_GetTicks() - t0));
    SDL_SetAtomicInt(&s_Preloading, 0);
    return 0;
}

// atexit: no thread of ours runs when the program unloads
static void PreloadStop(void) {
    SDL_SetAtomicInt(&s_Quit, 1);
    SDL_WaitThread(s_Preload, NULL);
    s_Preload = NULL;
}

void SaturnSfx_Shutdown(void) { PreloadStop(); } // main.c PortShutdown

// each room entry (port_menu.c PortMenu_OnRoom): load the sounds of a new
// stage or character. While a load runs, SaturnSfx_Open asks again each frame.
void SaturnSfx_OnRoom(void) {
    static int asked;
    const int stage = SaturnStage();
    int want = stage == 0 ? PRE_STAGE15 : stage == 1 ? PRE_STAGE16 : 0;
#ifdef USE_SATURN_MARIA
    if (g_PlayableCharacter == PLAYER_MARIA_SATURN) {
        want |= PRE_MARIA;
    }
#endif
    if (g_StageId == STAGE_CEN) {
        want |= PRE_BOSS;
    }
    if (want) {
        OpenDevice(); // here if the start had no audio
    }
    want &= ~asked;
    if (!want || SDL_GetAtomicInt(&s_Quit)) {
        return;
    }
    if (SDL_GetAtomicInt(&s_Preloading)) {
        s_Waiting = true;
        return;
    }
    if (!s_WavLock) {
        s_WavLock = SDL_CreateMutex();
        if (!s_WavLock) {
            return;
        }
        atexit(PreloadStop);
    }
    SDL_WaitThread(s_Preload, NULL); // the last one has ended
    SDL_SetAtomicInt(&s_Preloading, 1);
    s_Preload =
        SDL_CreateThread(PreloadThread, "satsfx", (void*)(intptr_t)want);
    if (s_Preload) {
        asked |= want;
    } else {
        SDL_SetAtomicInt(&s_Preloading, 0);
    }
}

bool SaturnSfx_PlayMariaBoss(s16 id) {
    int i = id - BOSS_FIRST;
    char path[256];
    Wav* w = NULL;

    if (i < 0 || i >= BOSS_COUNT || !OpenDevice()) {
        return false;
    }
    if (Voice_BossJp()) {
        snprintf(path, sizeof(path),
                 SOTN_DATA_DIR "/SATURN/sfx/maria_boss/%03X.wav",
                 s_BossSaturn[i]);
        w = LoadWav(&s_BossWavs[1][i], path);
    }
    if (!w) {
        snprintf(
            path, sizeof(path), SOTN_DATA_DIR "/PSP/maria_boss/%03X.wav", id);
        w = LoadWav(&s_BossWavs[0][i], path);
    }
    if (!w) {
        return false;
    }
    Play(w, 0x7F, 0);
    fprintf(stderr, "[satsfx] Maria boss %03X: %s\n", id, path);
    return true;
}

bool SaturnSfx_Play(s16* id, s32 vol, s32 pan) {
    int stage;
    Wav* w;

    if (*id == SATURN_BOSS_MUSIC) {
        if (SaturnStage() != 0 ||
            !Music_SelectSaturn(SATURN_BOSS_MUSIC, (s16)g_StageMusicId)) {
            *id = (s16)g_StageMusicId;
        }
        return false;
    }
    if (*id == MU_DRACULAS_CASTLE) {
        EntranceMusic(id);
        return false;
    }
    if (*id < FIRST || *id > LAST) {
        return false; // a PS1 id: the PS1 engine plays it
    }
    stage = SaturnStage();
    w = stage >= 0 && OpenDevice() ? Load(stage, *id) : NULL;
    if (!w || !w->pcm) {
        *id = StandIn(*id);
        return *id == 0;
    }
    Play(w, vol, pan);
    fprintf(stderr,
            "[satsfx] %s %03X: file ST/%s/sfx/%03X.wav, vol %d pan %d\n",
            StageDir(stage), *id, StageDir(stage), *id, vol, pan);
    return true;
}
