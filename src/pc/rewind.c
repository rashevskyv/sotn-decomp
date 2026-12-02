// SPDX-License-Identifier: AGPL-3.0-or-later
// State rewind (C98). The last 30 seconds of play are kept as one keyframe
// per second plus the buttons of every frame. To go back, a keyframe is
// restored and the normal game loop runs the logged buttons up to the wanted
// frame, with no drawing, no present and no vsync wait.
//
// A keyframe is a raw copy of the game memory, taken in the vsync callback:
//  - the writable data of the objects linked between rewind_lo.c and
//    rewind_hi.c (stubs.c and the game core: DRA, Richter, Maria), less the
//    buffers every frame rebuilds;
//  - the .data and .bss of the open overlays (stage, servant, weapons), from
//    the psyz registry of statically linked modules;
//  - the seed of rand().
// Overlays are linked into the program, so every pointer in the copy stays
// valid while the same overlays are open: an overlay load drops all
// keyframes. Each keyframe stores only the 1 KB blocks that differ from the
// copy taken when the ring started.
//
// Not kept: VRAM, the SPU and the music position (psyz), the variables of the
// sound code that follow them (SOUND_VARS), and the settings of the port menu
// (the ring restarts when the menu closes). So the sound does not go back, and
// game code that waits for the sound code (func_80131F68 in the CD corridors)
// may take a few frames more or less after a rewind.
#include <game.h>
#include <psyz/video.h>
#include <psyz/audio.h>
#include "pc.h"
#include "dra.h"
#include "dra_bss.h"
#include "rewind.h"
#include <scratchpad.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__SANITIZE_ADDRESS__)
#undef SOTN_REWIND // a copy over the redzones of the globals stops ASan
#endif

#ifndef SOTN_REWIND
void Rewind_Init(int testSeconds) {
    if (testSeconds) {
        fprintf(stderr, "[rewind] not in this build (needs static modules)\n");
    }
}
void Rewind_OnFrame(void) {}
void Rewind_OnLoad(const void* slot, const char* name) {}
int Rewind_Busy(void) { return 0; }
int Rewind_Hold(void) { return 0; }
u16 Rewind_Pad(u16 pressed) { return pressed; }
int Rewind_NoSave(void) { return 0; }
int Rewind_TestFailed(void) { return 1; }
#else

#include "../../tools/psyz/psyz/src/vita/vita_module.h"
extern const PsyzVitaOverlay* const g_PsyzVitaOverlays[];
extern char g_RewindDataLo[], g_RewindDataHi[], g_RewindBssLo[],
    g_RewindBssHi[];
extern bool g_IsQuitRequested;
unsigned PortMenu_GamepadButtons(void); // src/pc/port_menu.c
// src/dra/sound.c
extern s32 xa_read_vsync;
extern u8 s_ChimeData[0x178 /* SEQ_DAI_SEQ_LEN */], s_ChimeNotes[24];
extern u8 s_ChimeStatus;
extern u16 s_ChimePos;
extern u64 s_ChimeTime, s_ChimeDue;
extern s16 g_SfxStrongPan[MAX_SND_COUNT];
extern int s_SfxLogOn;
int Psyz_AudioIsPaused(void);
unsigned Replay_CaptureState(void* out);
bool Replay_StatesMatch(const void* expected, const void* actual, unsigned frame);
#define REPLAY_STATE_MAX 5248

#define KEY_FRAMES 60 // one keyframe per second
#define MAX_KEYS 31   // 30 seconds back
#define LOG_LEN ((MAX_KEYS + 1) * KEY_FRAMES)
#define BLOCK 1024
// 25 seconds of play took 2.3 MB of keyframes: 12 MB holds 30 seconds of a
// busy stage. Halved while malloc fails (Switch 1)
#define ARENA_MAX (12u << 20)
#define ARENA_MIN (2u << 20)
#define HOLD_REPEAT 20 // frames between two steps while the key is held

// ---- the state of rand() --------------------------------------------------
// These two take the place of the psyz ones (tools/psyz/decomp/src/libc2/
// rand.c, the same numbers): the seed of psyz is static and cannot be read.
typedef unsigned Rng;
static unsigned s_seed;
int rand(void) {
    s_seed = s_seed * 0x41C64E6D + 0x3039;
    return (s_seed >> 16) & 0x7FFF;
}
void srand(unsigned seed) { s_seed = seed; }
static void RngGet(Rng* r) { *r = s_seed; }
static void RngSet(const Rng* r) { s_seed = *r; }

// ---- the memory of a keyframe ---------------------------------------------
typedef struct {
    u8* p;
    u32 len;
    u32 at;           // offset in s_base
    const char* name; // for the test report: name sect+offset from origin
    const char* sect;
    u8* origin;
} Seg;
static Seg s_core[256];
static int s_ncore;
static Seg s_segs[264];
static int s_nsegs;
static u32 s_total;

static struct {
    const void* slot;
    const PsyzVitaOverlay* ovl;
} s_ovl[4];
static bool s_loaded; // an overlay changed: the keyframes are void

static u8* s_base; // the segments when the ring started
static u32 s_baseCap;
static u8* s_dirty; // SaveKey: one flag per block of every segment
static int s_quiet; // frames with no keyframe after a card write
extern u32 g_QuickItem; // src/pc/quick_item.c
static u8* s_arena;
static u32 s_arenaCap, s_arenaPos;

typedef struct {
    u16 seg;
    u16 n;
    u32 off;
} Blk; // then n bytes

typedef struct {
    u32 frame;
    u32 pos, size; // in s_arena
    Rng rng;
} Key;
static Key s_keys[MAX_KEYS];
static int s_key0, s_nkeys;
#define KEY(i) (&s_keys[(s_key0 + (i)) % MAX_KEYS])

static u16 s_pads[LOG_LEN]; // the buttons of pad 1 the game saw, per frame
static u32 s_frame;         // frames since the ring started
static bool s_release;      // after a rewind: no buttons until its keys are up

static enum { REC, SEEK, HOLD } s_mode;
static u32 s_cur, s_target;
static u32 s_from;         // the frame where the key went down
static bool s_resume;      // this seek ends in play, not in a hold
static bool s_wasPaused;   // audio, before the first step back
static int s_holdTicks;
static PsyzVsyncMode s_vsync;

// ---- --rewind-test ----------------------------------------------------------
static u32 s_testFrames;
static bool s_testDone;
static int s_trial, s_badTrials, s_trialDrift;
static u8* s_endImage;
static u64* s_refHash;
static u8* s_refState;

// Take a + len out of the core
static void Cut(void* a, u32 len, const char* name) {
    u8* b = (u8*)a + len;
    for (int i = 0; i < s_ncore; i++) {
        u8* lo = s_core[i].p;
        u8* hi = lo + s_core[i].len;
        if ((u8*)a >= lo && b <= hi && s_ncore < LEN(s_core)) {
            s_core[i].len = (u8*)a - lo;
            s_core[s_ncore] = s_core[i];
            s_core[s_ncore].p = b;
            s_core[s_ncore++].len = hi - b;
            return;
        }
    }
    fprintf(stderr, "[rewind] %s is not in the core\n", name);
}
#define CUT(v) Cut((void*)&(v), sizeof(v), #v);

// The sound code of DRA (src/dra/sound.c) follows the SPU voices, the CD and
// the vsync clock. psyz owns those and they do not go back, so the variables
// of the sound code stay as they are too: the music that plays stays the
// music the game knows. This is every variable of src/dra/bss.c that only
// sound.c uses, and the ones it shares with the port.
#define SOUND_VARS(X) \
    X(D_80138454) X(g_CurrentXaConfigId) X(D_8013845C) X(g_KeyOffChannels) \
    X(g_CdCommandResult) X(D_80138F7C) X(D_80138F80) X(g_SeqPointers) \
    X(g_SfxRingBufferReadPos) X(D_80138FB4) X(g_VolL) X(D_80138FBC) \
    X(g_sfxRingBufferWritePos) X(g_VolR) X(g_CurSfxDistance20_21) \
    X(D_80139014) X(g_SfxScriptModeCopy) X(g_MuteCd) \
    X(g_SfxScriptDistanceCopy) X(g_QueuedXaBgmId) X(g_SeqVolume1) \
    X(D_801390A0) X(g_CurSfxVol20_21) X(D_801390A8) X(g_SeqIsPlaying) \
    X(D_801390C8) X(D_801390CC) X(D_801390D8) X(g_SfxRingBuffer) \
    X(g_SfxStrongPan) \
    X(g_CurSfxDistance12_19) X(g_CdCommandStatus) \
    X(g_CdSoundCommandQueuePos) X(g_CurSfxVol12_19) X(D_80139800) \
    X(g_CurSfxId22_23) X(D_8013980C) X(g_SeqPlayingId) X(g_XaMusicVolume) \
    X(g_CdSoundCommandQueue) X(g_SoundCommandRingBufferReadPos) \
    X(g_XaVolumeMultiplier) X(g_SoundCommandRingBufferWritePos) \
    X(D_80139A74) X(g_XaFadeCounter) X(g_CdSoundCommandStep) X(g_volumeL) \
    X(g_CurSfxDistance22_23) X(g_ReverbDepth) X(g_CurSfxVol22_23) \
    X(D_8013AEE8) X(g_SoundInitialized) X(g_SeqVolume2) \
    X(g_SoundCommandRingBuffer) X(D_8013B5F4) X(D_8013B618) X(D_8013B61C) \
    X(D_8013B640) X(g_SeqAccessNum) X(g_CurSfxId20_21) X(g_CdVolume) \
    X(D_8013B680) X(g_CdSoundCommand16) X(D_8013B688) X(D_8013B690) \
    X(D_8013B694) X(g_volumeR) X(D_8013B69C) X(g_KeyStatus) \
    X(g_PlayingXaBgmId) X(g_SfxVolumeMultiplier) \
    X(g_CurrentSfxScriptSfxId) X(D_8013AE90) X(g_SfxScriptUnk6) \
    X(D_8013AED4) X(D_8013AEDC) X(D_8013AEF4) X(g_SfxScriptMode) \
    X(g_SfxScriptDistance) X(g_SfxScriptVolume) X(g_CurrentSfxScript) \
    X(g_CurrentSfxScriptSfxId2) X(g_CurrentSfxId12_19) X(D_8013B65C) \
    X(g_SfxScriptTimer) X(g_CurrentSfxScriptSfxIdCopy) X(xa_read_vsync) \
    X(s_ChimeData) X(s_ChimeNotes) X(s_ChimeStatus) X(s_ChimePos) \
    X(s_ChimeTime) X(s_ChimeDue) SFXLOG(X)
#ifdef USE_PLAYER_MARIA
#define SFXLOG(X) X(s_SfxLogOn)
#else
#define SFXLOG(X)
#endif

static void Also(void* p, u32 len, const char* name) {
    if (s_ncore < LEN(s_core)) {
        s_core[s_ncore++] = (Seg){p, len, 0, name, "port", p};
    }
}

static void AddSeg(
    u8* p, u32 len, const char* name, const char* sect, u8* origin) {
    if (len && s_nsegs < LEN(s_segs)) {
        s_segs[s_nsegs++] = (Seg){p, len, s_total, name, sect, origin};
        s_total += len;
    }
}

static void BuildSegs(void) {
    s_nsegs = 0;
    s_total = 0;
    for (int i = 0; i < s_ncore; i++) {
        const Seg* g = &s_core[i];
        AddSeg(g->p, g->len, g->name, g->sect, g->origin);
    }
    for (int i = 0; i < LEN(s_ovl); i++) {
        const PsyzVitaOverlay* o = s_ovl[i].ovl;
        if (o) {
            AddSeg((u8*)o->data, o->data_len, o->name, "data", (u8*)o->data);
            AddSeg((u8*)o->bss, o->bss_len, o->name, "bss", (u8*)o->bss);
        }
    }
}

#ifdef __GNUC__
__attribute__((optimize("O2"))) // the test hashes 5 MB every frame
#endif
static u64 Hash(void) {
    u64 h = 1469598103934665603ull, w;
    Rng rng;
    for (int s = 0; s < s_nsegs; s++) {
        const u8* p = s_segs[s].p;
        u32 n = s_segs[s].len, i;
        for (i = 0; i + 8 <= n; i += 8) {
            memcpy(&w, p + i, 8);
            h = (h ^ w) * 1099511628211ull;
            h ^= h >> 29;
        }
        for (; i < n; i++) {
            h = (h ^ p[i]) * 1099511628211ull;
        }
    }
    memset(&rng, 0, sizeof(rng));
    RngGet(&rng);
    for (u32 i = 0; i < sizeof(rng); i++) {
        h = (h ^ ((u8*)&rng)[i]) * 1099511628211ull;
    }
    return h;
}

static void Reset(void) {
    s_nkeys = 0;
    s_key0 = 0;
    s_arenaPos = 0;
}

static void DropOldest(void) {
    s_key0 = (s_key0 + 1) % MAX_KEYS;
    s_nkeys--;
}

static void SaveKey(void) {
    u32 size = sizeof(Blk); // the end mark: no keyframe has size 0
    u8* dirty = s_dirty;    // one compare of the state per keyframe
    for (int s = 0; s < s_nsegs; s++) {
        const Seg* g = &s_segs[s];
        for (u32 off = 0; off < g->len; off += BLOCK) {
            u32 n = MIN(BLOCK, g->len - off);
            if ((*dirty++ = memcmp(g->p + off, s_base + g->at + off, n) != 0)) {
                size += sizeof(Blk) + n;
            }
        }
    }
    if (size > s_arenaCap) {
        Reset(); // this stage changes more than the arena holds
        return;
    }
    if (s_nkeys == MAX_KEYS) {
        DropOldest();
    }
    // the arena is a ring: the oldest keyframes are the ones ahead
    if (s_arenaPos + size > s_arenaCap) {
        while (s_nkeys && KEY(0)->pos >= s_arenaPos) {
            DropOldest();
        }
        s_arenaPos = 0;
    }
    while (s_nkeys && KEY(0)->pos >= s_arenaPos &&
           KEY(0)->pos < s_arenaPos + size) {
        DropOldest();
    }
    Key* k = KEY(s_nkeys++);
    k->frame = s_frame;
    k->pos = s_arenaPos;
    k->size = size;
    memset(&k->rng, 0, sizeof(k->rng));
    RngGet(&k->rng);
    u8* out = s_arena + s_arenaPos;
    dirty = s_dirty;
    for (int s = 0; s < s_nsegs; s++) {
        const Seg* g = &s_segs[s];
        for (u32 off = 0; off < g->len; off += BLOCK) {
            u32 n = MIN(BLOCK, g->len - off);
            if (*dirty++) {
                Blk b = {s, n, off};
                memcpy(out, &b, sizeof(b));
                memcpy(out + sizeof(b), g->p + off, n);
                out += sizeof(b) + n;
            }
        }
    }
    s_arenaPos += size;
}

static void Restore(const Key* k) {
    for (int s = 0; s < s_nsegs; s++) {
        memcpy(s_segs[s].p, s_base + s_segs[s].at, s_segs[s].len);
    }
    const u8* p = s_arena + k->pos;
    const u8* end = p + k->size - sizeof(Blk);
    while (p < end) {
        Blk b;
        memcpy(&b, p, sizeof(b));
        memcpy(s_segs[b.seg].p + b.off, p + sizeof(b), b.n);
        p += sizeof(b) + b.n;
    }
    RngSet(&k->rng);
}

static void TestCompare(u32 frame);
static void TestTrialEnd(void);

static void End(void) {
    Psyz_VideoSetVsyncMode(s_vsync);
    Psyz_VideoSkipPresent(0);
    s_mode = REC;
    if (s_testFrames) {
        TestTrialEnd();
    } else if (s_resume) {
        s_release = true;
        fprintf(stderr, "[rewind] went back %u frames\n", s_from - s_frame);
        if (!s_wasPaused) {
            Psyz_AudioUnpause();
        }
    } else {
        s_mode = HOLD;
        s_holdTicks = 0;
    }
}

// Restore keyframe k, then let the game loop replay the pads up to frame t
static void Begin(const Key* k, u32 t) {
    Restore(k);
    s_cur = k->frame;
    s_target = s_frame = t;
    if (s_testFrames) {
        TestCompare(s_cur);
    }
    if (s_mode != SEEK) {
        s_vsync = Psyz_VideoGetVsyncMode();
        Psyz_VideoSetVsyncMode(PSYZ_VSYNC_LIMITLESS);
    }
    // the last good frame stays on the screen, and a step is fast
    Psyz_VideoSkipPresent(1);
    s_mode = SEEK;
    if (s_cur == s_target) {
        End();
    } else {
        // nothing to draw this frame (g_CurrentOT of the main loop)
        ClearOTag(g_CurrentBuffer->ot, OTSIZE);
    }
}

static void Seek(u32 t, bool resume) {
    if (t < KEY(0)->frame) {
        t = KEY(0)->frame;
    }
    while (KEY(s_nkeys - 1)->frame > t) {
        s_nkeys--; // the frames after t are another future now
    }
    const Key* k = KEY(s_nkeys - 1);
    s_arenaPos = k->pos + k->size;
    s_resume = resume;
    Begin(k, t);
}

static void SeekStep(void) {
    if (s_loaded) { // a load or a save in a replay: the replay went wrong
        fprintf(stderr, "[rewind] load or save while replaying, stopped\n");
        s_resume = true;
        s_testFrames = 0;
        End();
        return;
    }
    s_cur++;
    if (s_testFrames) {
        TestCompare(s_cur);
    }
    if (s_cur == s_target) {
        End();
    } else {
        ClearOTag(g_CurrentBuffer->ot, OTSIZE);
    }
}

// The rewind keys: L + R3 (the left shoulder and a click of the right stick)
// on any gamepad, F9 on a keyboard. Bits 9 and 8 are
// SDL_GAMEPAD_BUTTON_LEFT_SHOULDER and SDL_GAMEPAD_BUTTON_RIGHT_STICK.
#define COMBO_PAD ((1u << 9) | (1u << 8))
static int KeyHeld(void) {
#if defined(_WIN32) || defined(__linux__)
    const bool* SDL_GetKeyboardState(int* numkeys);
    if (SDL_GetKeyboardState(NULL)[66 /* SDL_SCANCODE_F9 */]) {
        return 1;
    }
#endif
    return (PortMenu_GamepadButtons() & COMBO_PAD) == COMBO_PAD;
}

// Called from ReadPads with the buttons of pad 1, after the port menu. The
// log holds what the game saw, so a replay needs no gamepad, stick or key.
u16 Rewind_Pad(u16 pressed) {
    if (!s_arena) {
        return pressed;
    }
    if (s_mode == SEEK) {
        return s_pads[s_cur % LOG_LEN];
    }
    if (s_mode == HOLD) {
        return 0;
    }
    if (s_release) {
        // the keys of the rewind are still down: they are not for the game
        if (KeyHeld() || (PortMenu_GamepadButtons() & COMBO_PAD)) {
            pressed = 0;
        } else {
            s_release = false;
        }
    }
    s_pads[s_frame % LOG_LEN] = pressed;
    return pressed;
}

// A step goes to the keyframe before this frame: a restore with no replay, so
// it costs no time and the screen is never blank.
static u32 PrevKey(void) {
    return s_frame ? (s_frame - 1) / KEY_FRAMES * KEY_FRAMES : 0;
}

static void HoldStep(void) {
    if (!KeyHeld()) {
        // again from the keyframe: the held frames changed timers and rand()
        Seek(s_frame, true);
    } else if (++s_holdTicks % HOLD_REPEAT == 0) {
        Seek(PrevKey(), false);
    }
}

#ifdef __linux__
// Test aid: list the writable memory of the program outside a keyframe that
// changed while the test recorded. Each line is a candidate for state that a
// rewind does not put back; tools/pc/rewind_syms.py names them.
extern char __data_start[], _end[];
static u8* s_image;
static void TestImage(void) {
    u32 len = _end - __data_start, lines = 0;
    if (!s_image) {
        if ((s_image = malloc(len))) {
            memcpy(s_image, __data_start, len);
        }
        return;
    }
    for (u32 i = 0; i < len && lines < 4000; i += 64) {
        u8* p = (u8*)__data_start + i;
        bool kept = false;
        for (int s = 0; s < s_nsegs; s++) {
            kept |= p + 64 > s_segs[s].p && p < s_segs[s].p + s_segs[s].len;
        }
        if (!kept && memcmp(p, s_image + i, MIN(64, len - i))) {
            fprintf(stderr, "[rewind]   differs: image all+0x%X\n", i);
            lines++;
        }
    }
}
#else
static void TestImage(void) {}
#endif

static void TestRecord(void) {
    if (s_frame > s_testFrames) {
        return;
    }
    if (s_frame == 0 || s_frame == s_testFrames) {
        TestImage();
    }
    s_refHash[s_frame] = Hash();
    Replay_CaptureState(s_refState + s_frame * REPLAY_STATE_MAX);
    if (s_frame == s_testFrames) {
        u8* out = s_endImage;
        for (int s = 0; s < s_nsegs; s++) {
            memcpy(out + s_segs[s].at, s_segs[s].p, s_segs[s].len);
        }
        fprintf(stderr, "[rewind] test: %u frames recorded, %d keyframes, "
                        "%u KB of state, %u KB of keyframes\n",
                s_frame, s_nkeys, s_total >> 10, s_arenaPos >> 10);
        s_trial = 0;
        s_trialDrift = -1;
        Begin(KEY(0), s_testFrames);
    }
}

static void TestCompare(u32 frame) {
    u8 state[REPLAY_STATE_MAX];
    if (s_trialDrift >= 0) {
        return;
    }
    Replay_CaptureState(state);
    if (!Replay_StatesMatch(
            s_refState + frame * REPLAY_STATE_MAX, state, frame) ||
        Hash() != s_refHash[frame]) {
        s_trialDrift = frame;
    }
}

static void TestTrialEnd(void) {
    const Key* k = KEY(s_trial);
    u32 bad = 0, runs = 0;
    for (int s = 0; s < s_nsegs; s++) {
        const Seg* g = &s_segs[s];
        const u8* ref = s_endImage + g->at;
        for (u32 i = 0; i < g->len; i++) {
            if (g->p[i] != ref[i]) {
                if ((!i || g->p[i - 1] == ref[i - 1]) && runs++ < 24) {
                    fprintf(stderr, "[rewind]   differs: %s %s+0x%X\n", g->name,
                            g->sect, (u32)(g->p + i - g->origin));
                }
                bad++;
            }
        }
    }
    fprintf(stderr, "[rewind] test: keyframe %d (frame %u, %u KB) -> frame %u:"
                    " %s", s_trial, k->frame, k->size >> 10, s_testFrames,
            s_trialDrift < 0 && !bad ? "no drift\n" : "DRIFT");
    if (s_trialDrift >= 0 || bad) {
        fprintf(stderr, ", first at frame %d, %u bytes differ at the end\n",
                s_trialDrift, bad);
        s_badTrials++;
    }
    if (++s_trial < s_nkeys) {
        s_trialDrift = -1;
        Begin(KEY(s_trial), s_testFrames);
        return;
    }
    fprintf(stderr, "[rewind] test %s: %d keyframes, %u frames, %d with drift\n",
            s_badTrials ? "FAILED" : "passed", s_nkeys, s_testFrames,
            s_badTrials);
    s_testDone = true;
    g_IsQuitRequested = true;
}

void Rewind_OnFrame(void) {
    if (!s_arena || s_testDone) {
        return;
    }
    if (s_mode == SEEK) {
        SeekStep();
        return;
    }
    if (s_mode == HOLD) {
        HoldStep();
        return;
    }
    // Only plain play is kept. The port menu changes settings that are not in
    // a keyframe, so the ring restarts when it closes. The CD state of psyz
    // and a card write that waits for its event are not in a keyframe either
    if (s_quiet > 0) {
        s_quiet--;
        s_loaded = true;
    }
    if (s_loaded || g_GameState != Game_Play || g_GameStep != Play_Default ||
        g_IsMoviePlaying || g_IsUsingCd || PortMenu_IsOpen()) {
        s_loaded = false;
        Reset();
        return;
    }
    if (!s_nkeys) {
        BuildSegs();
        if (s_total > s_baseCap) {
            return;
        }
        for (int s = 0; s < s_nsegs; s++) {
            memcpy(s_base + s_segs[s].at, s_segs[s].p, s_segs[s].len);
        }
        s_frame = 0;
    } else {
        s_frame++;
    }
    if (s_frame % KEY_FRAMES == 0) {
        SaveKey();
    }
    if (s_testFrames) {
        if (s_nkeys) {
            TestRecord();
        }
    } else if (s_nkeys && KeyHeld()) {
        s_from = s_frame;
        s_wasPaused = Psyz_AudioIsPaused();
        Psyz_AudioPause();
        Replay_Reset(); // a recording cannot follow a jump back
        Seek(PrevKey(), false);
    }
}

void Rewind_OnLoad(const void* slot, const char* name) {
    const PsyzVitaOverlay* found = NULL;
    for (int i = 0; name && g_PsyzVitaOverlays[i]; i++) {
        if (!strcmp(g_PsyzVitaOverlays[i]->name, name)) {
            found = g_PsyzVitaOverlays[i];
        }
    }
    if (name && !found) {
        fprintf(stderr, "[rewind] overlay '%s' is not in the registry\n", name);
    }
    for (int i = 0; i < LEN(s_ovl); i++) {
        if (s_ovl[i].slot == slot || !s_ovl[i].slot) {
            s_ovl[i].slot = slot;
            s_ovl[i].ovl = found;
            break;
        }
    }
    s_loaded = true;
}

int Rewind_Busy(void) { return s_mode != REC; }

int Rewind_Hold(void) { return s_mode == HOLD; }

int Rewind_NoSave(void) {
    s_loaded = true;
    s_quiet = 120; // the game still waits for the event of this write
    return s_mode != REC;
}

int Rewind_TestFailed(void) { return !s_testDone || s_badTrials; }

static bool In(const Seg* g, const void* p) {
    return (u8*)p >= g->p && (u8*)p < g->p + g->len;
}

void Rewind_Init(int testSeconds) {
    u32 top[LEN(s_ovl)] = {0}, core = 0;
    s_core[0] = (Seg){(u8*)g_RewindDataLo, g_RewindDataHi - g_RewindDataLo, 0,
                      "core", "data", (u8*)g_RewindDataLo};
    s_core[1] = (Seg){(u8*)g_RewindBssLo, g_RewindBssHi - g_RewindBssLo, 0,
                      "core", "bss", (u8*)g_RewindBssLo};
    s_ncore = 2;
    // the linker must have kept the order of the objects
    if (g_RewindDataHi <= g_RewindDataLo || g_RewindBssHi <= g_RewindBssLo ||
        s_core[0].len > (64u << 20) || s_core[1].len > (64u << 20) ||
        !In(&s_core[1], g_Entities) || !In(&s_core[1], &g_Status) ||
        !In(&s_core[1], g_PrimBuf) || !In(&s_core[1], &g_randomNext) ||
        !In(&s_core[0], D_800AC958)) {
        fprintf(stderr, "[rewind] off: the game data is not one range\n");
        return;
    }
    // rebuilt by every frame, or loaded once: not state
    for (int i = 0; i < 2; i++) {
        Cut(g_GpuBuffers[i].env, sizeof(GpuBuffer) - offsetof(GpuBuffer, env),
            "g_GpuBuffers");
    }
    CUT(D_8013B6A0) // VAB files
    CUT(D_8017D350)
    CUT(D_8018B4E0)
    CUT(D_801A9C80)
    SOUND_VARS(CUT)
    // the externs of these have no length. The first is four variables of
    // bss.c in a row: g_SeqTable, D_80138784, g_CurCdPos, g_CdParam
    Cut(g_SeqTable, g_CdParam + 2 - g_SeqTable, "g_SeqTable");
    Cut(g_SfxScriptVolumeCopy, NUM_CH * sizeof(u16), "g_SfxScriptVolumeCopy");
    Cut(g_CurrentSfxScriptCopy, NUM_CH * sizeof(s8*),
        "g_CurrentSfxScriptCopy");
    Cut(g_SfxScriptTimerCopy, NUM_CH * sizeof(s16), "g_SfxScriptTimerCopy");
    // game state that lives in the port files
    Also(&g_LastRoom, sizeof(g_LastRoom), "g_LastRoom");
    Also(&g_QuickItem, sizeof(g_QuickItem), "g_QuickItem"); // the Pocket
    Also(g_Scratchpad, sizeof(g_Scratchpad), "g_Scratchpad");
    Also(g_DemoRecordingBuffer, sizeof(g_DemoRecordingBuffer),
         "g_DemoRecordingBuffer");
    for (int i = 0; i < s_ncore; i++) {
        core += s_core[i].len;
    }
    // room for the core and the four largest overlays
    for (int i = 0; g_PsyzVitaOverlays[i]; i++) {
        u32 n = g_PsyzVitaOverlays[i]->data_len + g_PsyzVitaOverlays[i]->bss_len;
        for (int j = 0; j < LEN(top); j++) {
            if (n > top[j]) {
                u32 t = top[j];
                top[j] = n;
                n = t;
            }
        }
    }
    s_baseCap = core + top[0] + top[1] + top[2] + top[3];
    s_base = malloc(s_baseCap);
    s_dirty = malloc(s_baseCap / BLOCK + LEN(s_segs)); // a part block per seg
    for (s_arenaCap = ARENA_MAX; s_base && s_dirty && s_arenaCap >= ARENA_MIN;
         s_arenaCap /= 2) {
        if ((s_arena = malloc(s_arenaCap))) {
            break;
        }
    }
    if (testSeconds > 0 && s_arena) {
        s_testFrames = MIN(testSeconds, MAX_KEYS - 1) * KEY_FRAMES;
        s_endImage = malloc(s_baseCap);
        s_refHash = malloc((s_testFrames + 1) * sizeof(*s_refHash));
        s_refState = malloc((s_testFrames + 1) * REPLAY_STATE_MAX);
        if (!s_endImage || !s_refHash || !s_refState) {
            free(s_arena);
            s_arena = NULL;
        }
    }
    if (!s_arena) {
        fprintf(stderr, "[rewind] off: no memory\n");
        free(s_base);
        return;
    }
    fprintf(stderr, "[rewind] on: core %u KB, state up to %u KB, keyframes "
                    "%u MB\n", core >> 10, s_baseCap >> 10, s_arenaCap >> 20);
}
#endif
