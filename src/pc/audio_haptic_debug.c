// SPDX-License-Identifier: AGPL-3.0-or-later
#include "audio_haptic_debug.h"
#include "ini_keys.h"
#include "haptic.h"
#include "sfx.h"
#include <SDL3/SDL_timer.h>
#include <psyz/spu.h>
#include <stdatomic.h>

s32 PlaySfxVolPan(s16 sfxId, u16 sfxVol, s16 sfxPan);

// Config is read before Psyz starts its audio thread.
int g_DebugAudioHaptic = INI_DEFAULT_debug_audio_haptic;
AudioHapticDebug g_AudioHapticDebug;

static _Atomic unsigned stereo_peak;
_Static_assert(sizeof(unsigned) == 4 && ATOMIC_INT_LOCK_FREE == 2,
               "audio peaks need lock-free 32-bit atomics");

static unsigned key_ons;
static bool chord_held, test_requested;
static Uint64 test_start;
enum { TEST_IDLE, TEST_LEFT, TEST_RIGHT };
static int test_phase;

// The SDL audio callback pulls the finished S16 stereo mix. Keep both
// channels in one atomic so the game thread can take and reset one pair.
void __real_Psyz_SpuPullSamples(short* out, int frames);
void __wrap_Psyz_SpuPullSamples(short* out, int frames) {
    __real_Psyz_SpuPullSamples(out, frames);
    if (!g_DebugAudioHaptic) {
        return;
    }

    unsigned left = 0, right = 0;
    for (int i = 0; i < frames; i++, out += 2) {
        int l = out[0], r = out[1];
        unsigned abs_l = l < 0 ? -l : l;
        unsigned abs_r = r < 0 ? -r : r;
        left = left > abs_l ? left : abs_l;
        right = right > abs_r ? right : abs_r;
    }
    unsigned previous = atomic_load_explicit(&stereo_peak, memory_order_relaxed);
    unsigned next;
    do {
        unsigned prev_l = previous >> 16, prev_r = previous & 0xFFFF;
        next = ((left > prev_l ? left : prev_l) << 16) |
               (right > prev_r ? right : prev_r);
    } while (!atomic_compare_exchange_weak_explicit(
        &stereo_peak, &previous, next, memory_order_relaxed,
        memory_order_relaxed));
}

void AudioHaptic_RecordKeyOn(unsigned id, int vol_l, int vol_r) {
    if (g_DebugAudioHaptic) {
        key_ons++;
        g_AudioHapticDebug.sfx_id = id;
        g_AudioHapticDebug.vol_l = vol_l;
        g_AudioHapticDebug.vol_r = vol_r;
    }
}

void AudioHaptic_SetChord(bool held) {
    test_requested |= held && !chord_held;
    chord_held = held;
}

void AudioHaptic_Frame(bool can_test) {
    if (!g_DebugAudioHaptic) {
        return;
    }

    const Uint64 now = SDL_GetTicks();
    unsigned packed =
        atomic_exchange_explicit(&stereo_peak, 0, memory_order_relaxed);
    g_AudioHapticDebug.peak[0] = packed >> 16;
    g_AudioHapticDebug.peak[1] = packed & 0xFFFF;

    // Ten 100 ms buckets keep the counts current during a short pulse.
    static struct {
        Uint64 tick;
        unsigned key_ons, sends;
    } rate[10];
    static unsigned last_send_count;
    const Uint64 tick = now / 100;
    const unsigned slot = tick % 10;
    if (rate[slot].tick != tick) {
        rate[slot].tick = tick;
        rate[slot].key_ons = rate[slot].sends = 0;
    }
    rate[slot].key_ons += key_ons;
    rate[slot].sends += g_HapticDebug.send_count - last_send_count;
    key_ons = 0;
    last_send_count = g_HapticDebug.send_count;
    g_AudioHapticDebug.key_ons_per_second = 0;
    g_AudioHapticDebug.sends_per_second = 0;
    for (unsigned i = 0; i < 10; i++) {
        if (tick - rate[i].tick < 10) {
            g_AudioHapticDebug.key_ons_per_second += rate[i].key_ons;
            g_AudioHapticDebug.sends_per_second += rate[i].sends;
        }
    }

    if (!can_test) {
        test_phase = TEST_IDLE;
    } else if (test_requested && test_phase == TEST_IDLE) {
        test_start = now;
        test_phase = TEST_LEFT;
        PlaySfxVolPan(SFX_UI_CONFIRM, 0x7F, -8);
    }
    test_requested = false;

    if (test_phase != TEST_IDLE && now - test_start >= 1000) {
        test_phase = TEST_IDLE;
    } else if (test_phase == TEST_LEFT && now - test_start >= 500) {
        test_phase = TEST_RIGHT;
        PlaySfxVolPan(SFX_UI_CONFIRM, 0x7F, 8);
    }
    if (test_phase != TEST_IDLE) {
        Haptic_TestFrame(test_phase == TEST_LEFT ? HAPTIC_LEFT : HAPTIC_RIGHT);
    }
}
