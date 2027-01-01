// SPDX-License-Identifier: AGPL-3.0-or-later
// State rewind (C98). Up to 30 seconds of play are kept as one keyframe
// per second plus the buttons of every frame. To go back, a keyframe is
// restored and the normal game loop runs the logged buttons up to the wanted
// frame, drawing to VRAM with no vsync wait. Only the last two replayed
// frames present.
//
// A keyframe is captured between completed game frames:
//  - the writable data of the objects linked between rewind_lo.c and
//    rewind_hi.c (stubs.c and the game core: DRA, Richter, Maria), less the
//    buffers every frame rebuilds;
//  - the .data and .bss of the open overlays (stage, servant, weapons), from
//    the psyz registry of statically linked modules;
//  - the seed of rand(), VRAM and the active GPU environments.
// Overlays are linked into the program, so every pointer in the copy stays
// valid while the same overlays are open: an overlay load drops all
// keyframes. Each keyframe stores only the 1 KB blocks that differ from the
// copy taken when the ring started.
//
// Not kept: card I/O, the SPU and the music position (psyz), the variables of the
// sound code that follow them (SOUND_VARS), and the settings of the port menu
// (the ring restarts when the menu closes). So the sound does not go back, and
// game code that waits for the sound code (func_80131F68 in the CD corridors)
// may take a few frames more or less after a rewind.
#include <game.h>
#include <psyz/video.h>
#include <psyz/audio.h>
#include <psyz/gpu.h>
#include "pc.h"
#include "dra.h"
#include "dra_bss.h"
#include "rewind.h"
#include "ini_keys.h"
#include <scratchpad.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__SANITIZE_ADDRESS__)
// The copies run over the redzones of the globals, which ASan poisons: use
// loops it does not check (the tree-loop pass would turn them into memcpy).
#define RW_RAW                                                                 \
    __attribute__((no_sanitize_address,                                        \
                   optimize("no-tree-loop-distribute-patterns")))
RW_RAW static void* RwCopy(void* d, const void* s, size_t n) {
    unsigned char* a = d;
    const unsigned char* b = s;
    while (n--) {
        *a++ = *b++;
    }
    return d;
}
RW_RAW static int RwCompare(const void* x, const void* y, size_t n) {
    const unsigned char* a = x;
    const unsigned char* b = y;
    for (; n; n--, a++, b++) {
        if (*a != *b) {
            return *a < *b ? -1 : 1;
        }
    }
    return 0;
}
#define memcpy RwCopy
#define memcmp RwCompare
#endif

#ifndef SOTN_REWIND
void Rewind_Init(int testSeconds) {
    if (testSeconds) {
        fprintf(stderr, "[rewind] not in this build (needs static modules)\n");
    }
}
int Rewind_OnFrame(void) { return 0; }
void Rewind_OnLoad(const void* slot, const char* name) {}
int Rewind_Busy(void) { return 0; }
int Rewind_Hold(void) { return 0; }
u16 Rewind_Pad(u16 pressed) { return pressed; }
int Rewind_NoSave(void) { return 0; }
int Rewind_TestFailed(void) { return 1; }
#else

#include "../../tools/psyz/psyz/src/vita/vita_module.h"
#include "simple_spells.h"
#include "kill_stats.h"
extern const PsyzVitaOverlay* const g_PsyzVitaOverlays[];
extern char g_RewindDataLo[], g_RewindDataHi[], g_RewindBssLo[],
    g_RewindBssHi[];
extern bool g_IsQuitRequested;
unsigned PortMenu_GamepadButtons(void); // src/pc/port_menu.c
// src/dra/sound.c
extern s32 xa_read_vsync;
extern u8 s_ChimeData[0x1EB3 /* SEQ_LIB_SEQ_LEN */], s_ChimeStatus;
extern u8 s_ChimeChan[16][4];
extern u16 s_ChimeNotes[24], s_ChimeLen, s_ChimeLoop, s_ChimePos;
extern u16 s_ChimeVoice[24][4];
extern u32 s_ChimeTempo;
extern u64 s_ChimeTime, s_ChimeDue;
extern s16 g_SfxStrongPan[MAX_SND_COUNT];
extern int s_SfxLogOn;
extern u8 s_XaLooped, s_XaLoopedSaved[8];
int Psyz_AudioIsPaused(void);
unsigned Replay_CaptureState(void* out);
bool Replay_StatesMatch(const void* expected, const void* actual, unsigned frame);
bool SavePoint_IsBusy(void);
#define REPLAY_STATE_MAX 5248

#define KEY_FRAMES 60 // one keyframe per second
#define MAX_KEYS 31   // 30 seconds back
#define LOG_LEN ((MAX_KEYS + 1) * KEY_FRAMES)
#define BLOCK 1024
// 25 seconds of play took 2.3 MB of keyframes: 12 MB holds 30 seconds of a
// busy stage. Halved while malloc fails (Switch 1)
#define ARENA_MAX (12u << 20)
#define ARENA_MIN (2u << 20)
#define HOLD_REPEAT 2 // vblanks between visible rewind steps
#define HOLD_STEP 6
// frames replayed after a restore: two hidden, then two presented (Begin)
#define REPLAY_MIN 4
#define VRAM_WIDTH 1024
#define VRAM_HEIGHT 512
#define VRAM_BYTES (VRAM_WIDTH * VRAM_HEIGHT * sizeof(u16))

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
static Seg s_segs[265];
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
static bool s_cardGap; // resume history with a new key after card I/O
static RECT s_vramRect = {0, 0, VRAM_WIDTH, VRAM_HEIGHT};
static u8* s_vram;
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
    DRAWENV draw;
    DISPENV disp;
    bool cardGap; // replay must start here or later to reach this side
} Key;
static Key s_keys[MAX_KEYS];
static int s_key0, s_nkeys;
// Use the free tail of the arena for one interval during a held rewind.
static Key s_preview[KEY_FRAMES / HOLD_STEP];
static int s_npreview;
static u32 s_previewFrom, s_previewPos, s_previewEnd;
#define KEY(i) (&s_keys[(s_key0 + (i)) % MAX_KEYS])

static u16 s_pads[LOG_LEN]; // the buttons of pad 1 the game saw, per frame
static u32 s_frame;         // frames since the ring started
static bool s_release;      // after a rewind: no buttons until its keys are up

static enum { REC, SEEK, HOLD } s_mode;
static u32 s_cur, s_target;
static u32 s_from;         // the frame where the key went down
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
    X(s_ChimeChan) X(s_ChimeLen) X(s_ChimeLoop) X(s_ChimeTempo)             \
    X(s_ChimeTime) X(s_ChimeDue) X(s_ChimeVoice) X(s_XaLooped)              \
    X(s_XaLoopedSaved) SFXLOG(X)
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
    AddSeg(s_vram, VRAM_BYTES, "GPU", "VRAM", s_vram);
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
        if (p == s_vram) {
            continue; // VRAM is checked once at the end of each trial
        }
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
    s_cardGap = false;
}

static void DropOldest(void) {
    s_key0 = (s_key0 + 1) % MAX_KEYS;
    s_nkeys--;
}

static void ReadVram(u8* out) {
    DrawSync(0);
    StoreImage(&s_vramRect, (u_long*)out);
    DrawSync(0);
}

static u32 KeySize(void) {
    u32 size = sizeof(Blk); // the end mark: no keyframe has size 0
    u8* dirty = s_dirty;
    for (int s = 0; s < s_nsegs; s++) {
        const Seg* g = &s_segs[s];
        for (u32 off = 0; off < g->len; off += BLOCK) {
            u32 n = MIN(BLOCK, g->len - off);
            if ((*dirty++ = memcmp(g->p + off, s_base + g->at + off, n) != 0)) {
                size += sizeof(Blk) + n;
            }
        }
    }
    return size;
}

// Write the blocks selected by KeySize.
static void WriteKey(Key* k, u32 frame, u32 pos, u32 size, bool cardGap) {
    k->frame = frame;
    k->pos = pos;
    k->size = size;
    GetDrawEnv(&k->draw);
    GetDispEnv(&k->disp);
    k->cardGap = cardGap;
    memset(&k->rng, 0, sizeof(k->rng));
    RngGet(&k->rng);
    u8* out = s_arena + pos;
    const u8* dirty = s_dirty;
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
}

static void SaveKey(bool cardGap) {
    u32 size = KeySize();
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
    WriteKey(KEY(s_nkeys++), s_frame, s_arenaPos, size, cardGap);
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
    DISPENV disp = k->disp;
    DRAWENV draw = k->draw;
    PutDispEnv(&disp);
    // Native canvases clip a transfer touching the active draw area.
    // Place the draw area outside both framebuffers for the VRAM upload.
    const u32 corner = ((VRAM_HEIGHT - 1u) << 10) | (VRAM_WIDTH - 1u);
    Psyz_GpuWriteGP0(0xE3000000u | corner);
    Psyz_GpuWriteGP0(0xE4000000u | corner);
    LoadImage(&s_vramRect, (u_long*)s_vram);
    draw.isbg = 0;
    PutDrawEnv(&draw);
    DrawSync(0);
}

static void TestCompare(u32 frame);
static void TestTrialEnd(void);

static void End(void) {
    Psyz_VideoSetVsyncMode(s_vsync);
    Psyz_VideoSkipPresent(0);
    if (s_testFrames) {
        s_mode = REC;
        TestTrialEnd();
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
    // Draw every replayed frame, including render-to-texture operations,
    // but keep the last presented frame visible until the target is ready.
    // The last two frames (both framebuffers) present at their own VSync,
    // as they did when recorded: the present can sync a canvas back to VRAM
    // (a layout or resolution change), so the end VRAM depends on it. The
    // VSync of a frame comes before its draw and shows the other buffer, so
    // the VSync of replayed frame j shows what frame j-2 drew: the first two
    // replayed frames stay hidden, or the raw restored VRAM would show (Seek
    // keeps REPLAY_MIN).
    Psyz_VideoSkipPresent(s_cur + 2 < s_target);
    s_mode = SEEK;
    if (s_cur == s_target) {
        End();
    }
}

static bool Seek(void) {
    u32 t = s_frame > HOLD_STEP ? s_frame - HOLD_STEP : 0;
    int i = s_nkeys - 1;
    u32 limit = 0xFFFFFFFFu;
    // Rebuild both native framebuffers before presenting. A restored 15-bit
    // VRAM image alone lacks the wide/HD pixels of their host canvases.
    while (i > 0 && KEY(i)->frame + REPLAY_MIN > t) {
        if (KEY(i)->cardGap) {
            // The last pre-save frame may have already sampled the input
            // that starts the save on the following frame.
            limit = MIN(limit, KEY(i)->frame > 1 ? KEY(i)->frame - 2 : 0);
            t = MIN(t, limit);
        }
        i--;
    }
    if (t < KEY(0)->frame + REPLAY_MIN) {
        if (KEY(0)->frame + REPLAY_MIN > limit) {
            return false; // raising t would replay into the save
        }
        t = KEY(0)->frame + REPLAY_MIN;
    }
    if (t >= s_frame) {
        return false;
    }
    const Key* k = KEY(i);
    s_nkeys = i + 1; // discard the old future
    s_arenaPos = k->pos + k->size;
    if (s_mode == REC || s_previewFrom != k->frame) {
        s_npreview = 0;
        s_previewFrom = k->frame;
        s_previewPos = s_arenaPos;
        s_previewEnd = KEY(0)->pos >= s_previewPos ? KEY(0)->pos : s_arenaCap;
    }
    for (int j = 0; j < s_npreview; j++) {
        if (s_preview[j].frame + REPLAY_MIN == t) {
            k = &s_preview[j];
            break;
        }
    }
    Begin(k, t);
    return true;
}

static void SeekStep(void) {
    if (s_loaded) {
        fprintf(stderr, "[rewind] overlay changed while replaying, stopped\n");
        Psyz_VideoSetVsyncMode(s_vsync);
        Psyz_VideoSkipPresent(0);
        if (s_testFrames) {
            s_badTrials++;
            s_testDone = true;
            g_IsQuitRequested = true;
        } else if (!s_wasPaused) {
            Psyz_AudioUnpause();
        }
        s_mode = REC;
        return;
    }
    s_cur++;
    if (s_testFrames) {
        TestCompare(s_cur);
    } else if (s_target - s_cur > REPLAY_MIN &&
               (s_target - s_cur - REPLAY_MIN) % HOLD_STEP == 0 &&
               s_cur >= s_previewFrom + 2 && s_npreview < LEN(s_preview) &&
               s_previewPos < s_previewEnd) {
        // Cache states REPLAY_MIN draws before future visible steps. The
        // output canvas is rebuilt at full resolution from each cached state.
        ReadVram(s_vram);
        u32 size = KeySize();
        if (size <= s_previewEnd - s_previewPos) {
            WriteKey(&s_preview[s_npreview++], s_cur, s_previewPos, size, false);
            s_previewPos += size;
        } else {
            s_previewPos = s_previewEnd;
        }
    }
    if (s_cur + 2 == s_target) {
        Psyz_VideoSkipPresent(0); // the last two frames present (see Begin)
    }
    if (s_cur == s_target) {
        End();
    }
}

// The rewind keys: L + R3 (the left shoulder and a click of the right stick)
// on any gamepad, F9 on a keyboard. While easy spells use R3, the pad keys
// start it after HOLD_R3 frames: a tap is Sword Brothers. Bits 9 and 8 are
// SDL_GAMEPAD_BUTTON_LEFT_SHOULDER and SDL_GAMEPAD_BUTTON_RIGHT_STICK.
#define COMBO_PAD ((1u << 9) | (1u << 8))
#define HOLD_R3 30
static int KeyHeld(void) {
#if defined(_WIN32) || defined(__linux__)
    const bool* SDL_GetKeyboardState(int* numkeys);
    if (SDL_GetKeyboardState(NULL)[66 /* SDL_SCANCODE_F9 */]) {
        return 1;
    }
#endif
    return (PortMenu_GamepadButtons() & COMBO_PAD) == COMBO_PAD;
}

// once a frame of play: the keys that start a rewind
static int StartHeld(void) {
    static int held;
    if (!KeyHeld()) {
        held = 0;
        return 0;
    }
    // s_release: a rewind just ended and the game gets no buttons until the
    // keys are up, so the next press cannot be a cast
    return ++held > (SimpleSpells_UsesR3() && !s_release &&
                             (PortMenu_GamepadButtons() & COMBO_PAD) == COMBO_PAD
                         ? HOLD_R3
                         : 0);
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

static void HoldStep(void) {
    if (!KeyHeld()) {
        Psyz_VideoSkipPresent(0);
        s_mode = REC;
        s_release = true;
        // the past may hold the Pocket button down; letting go of it now
        // must not use the item
        if (SimpleSpells_Cancel()) {
            s_cardGap = true; // a replay must not run across this change
        }
        fprintf(stderr, "[rewind] went back %u frames\n", s_from - s_frame);
        if (!s_wasPaused) {
            Psyz_AudioUnpause();
        }
        return;
    }
    Psyz_VideoSkipPresent(1);
    if (++s_holdTicks % HOLD_REPEAT == 0) {
        Seek();
    }
}

#if defined(__linux__) && !defined(__ANDROID__) // lld has no __data_start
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
        ReadVram(s_vram);
        for (int s = 0; s < s_nsegs; s++) {
            memcpy(s_endImage + s_segs[s].at, s_segs[s].p, s_segs[s].len);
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
    ReadVram(s_vram);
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

int Rewind_OnFrame(void) {
    if (!s_arena || s_testDone) {
        return 0;
    }
    if (s_mode == SEEK) {
        SeekStep();
        return Rewind_Hold();
    }
    if (s_mode == HOLD) {
        HoldStep();
        return Rewind_Hold();
    }
    if (s_loaded || g_GameState != Game_Play || g_GameStep != Play_Default ||
        g_IsMoviePlaying || g_IsUsingCd || PortMenu_IsOpen()) {
        s_loaded = false;
        Reset();
        return 0;
    }
    // The card filesystem and its asynchronous events are live. Keep the
    // history on both sides of the save, with no replay into its I/O.
    if (SavePoint_IsBusy()) {
        s_cardGap = true;
        return 0;
    }
    if (!s_nkeys) {
        BuildSegs();
        if (s_total > s_baseCap) {
            return 0;
        }
        ReadVram(s_vram);
        for (int s = 0; s < s_nsegs; s++) {
            memcpy(s_base + s_segs[s].at, s_segs[s].p, s_segs[s].len);
        }
        s_frame = 0;
    } else {
        s_frame++;
    }
    if (s_cardGap || s_frame % KEY_FRAMES == 0) {
        if (s_nkeys) {
            ReadVram(s_vram);
        }
        SaveKey(s_cardGap && s_nkeys);
        s_cardGap = false;
    }
    if (s_testFrames) {
        if (s_nkeys) {
            TestRecord();
        }
    } else if (StartHeld() && s_nkeys) {
        s_from = s_frame;
        if (Seek()) {
            s_wasPaused = Psyz_AudioIsPaused();
            Psyz_AudioPause();
            Replay_Reset(); // a recording cannot follow a jump back
        }
    }
    return 0;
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
    if (s_mode != REC) {
        return 1;
    }
    s_cardGap = true;
    return 0;
}

int Rewind_TestFailed(void) { return !s_testDone || s_badTrials; }

static bool In(const Seg* g, const void* p) {
    return (u8*)p >= g->p && (u8*)p < g->p + g->len;
}

void Rewind_Init(int testSeconds) {
    u32 top[LEN(s_ovl)] = {0}, core = 0;
    if (!g_Rewind && testSeconds <= 0) {
        fprintf(stderr, "[rewind] off: rewind = 0\n");
        return;
    }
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
    Also(&g_Simple, sizeof(g_Simple), "g_Simple");
    Also(g_KillStats, sizeof(g_KillStats), "g_KillStats");
    Also(&g_KillLast, sizeof(g_KillLast), "g_KillLast");
    Also(&g_BestiaryBought, sizeof(g_BestiaryBought), "g_BestiaryBought");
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
    s_baseCap = core + top[0] + top[1] + top[2] + top[3] + VRAM_BYTES;
    s_vram = malloc(VRAM_BYTES);
    s_base = malloc(s_baseCap);
    s_dirty = malloc(s_baseCap / BLOCK + LEN(s_segs)); // a part block per seg
    for (s_arenaCap = ARENA_MAX;
         s_vram && s_base && s_dirty && s_arenaCap >= ARENA_MIN;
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
        free(s_dirty);
        free(s_vram);
        free(s_endImage);
        free(s_refHash);
        free(s_refState);
        return;
    }
    fprintf(stderr, "[rewind] on: core %u KB, state up to %u KB, keyframes "
                    "%u MB\n", core >> 10, s_baseCap >> 10, s_arenaCap >> 20);
}
#endif
