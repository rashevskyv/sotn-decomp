// SPDX-License-Identifier: AGPL-3.0-or-later
#include "haptic.h"
#include "ini_keys.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef PLATFORM_PSYZ
enum { LOW_HZ = 160, HIGH_HZ = 320, FRAMES_PER_SECOND = 60 };
// RUMBLE TEST: 0.5 s per side; its result line stays 5 s after the end
enum { TEST_SIDE_FRAMES = 30, NOTICE_FRAMES = 2 * TEST_SIDE_FRAMES + 300 };

int g_RumbleEnabled = INI_DEFAULT_rumble;
int g_RumbleStrength = INI_DEFAULT_rumble_strength;
int g_RumbleMin = INI_DEFAULT_rumble_min;
int g_RumbleMax = INI_DEFAULT_rumble_max;
int g_RumbleBalance = INI_DEFAULT_rumble_balance;
int g_RumbleDistance = INI_DEFAULT_rumble_distance;
int g_RumbleTexture = INI_DEFAULT_rumble_texture;
HapticDebug g_HapticDebug = {.pad_id = -1, .permitted = -1};

static struct {
    HapticValue steady;
    HapticValue sfx; // Haptic_Mix, for one frame
    float pulse_amp;
    unsigned pulse_frames;
    unsigned frames_left;
} motors[2];

static bool initialized;
static bool output_active;
static unsigned test_frames; // RUMBLE TEST frames left, left side first
int g_HwTestOpen;
static struct {
    int pattern; // -1: none
    float amp;
    unsigned frames; // since the start
} hwtest[2] = {{-1, 0, 0}, {-1, 0, 0}};

static const char* const mode_names[RUMBLE_MODES] = {"off", "damage", "sound"};

static float ClampAmp(float amp) {
    return amp > 0.0f ? (amp < 1.0f ? amp : 1.0f) : 0.0f;
}

// Maps damage pulses, steady rumble and the test to motor amplitudes:
// 0 stays 0, (0, 1] maps linearly onto [min, max]. min > max uses max.
// The SFX layer maps itself (SfxRumble_Frame) to scale by distance and pan.
static float MapAmp(float amp) {
    if (!(amp > 0.0f)) {
        return 0.0f;
    }
    const float hi = ClampAmp(g_RumbleMax / 100.0f);
    float lo = ClampAmp(g_RumbleMin / 100.0f);
    lo = lo < hi ? lo : hi;
    return lo + ClampAmp(amp) * (hi - lo);
}

int Haptic_BalancePercent(HapticSide side) {
    const int attenuation = side == HAPTIC_LEFT ? g_RumbleBalance
                                                : -g_RumbleBalance;
    return attenuation > 0 ? 100 - attenuation : 100;
}

static float MaxAmp(const HapticValue* value) {
    return value->amp_low > value->amp_high ? value->amp_low : value->amp_high;
}

const char* Haptic_ModeName(int mode) {
    return mode >= 0 && mode < RUMBLE_MODES ? mode_names[mode] : "?";
}

static bool Enabled(void) {
    return initialized && g_RumbleEnabled && g_RumbleStrength > 0;
}

HapticValue Haptic_ForMotor(
    const HapticValue values[2], HapticSide side, bool single, bool testing) {
    // A lone or unreported motor relays both sides in normal play. The
    // diagnostic needs a known side, so an unreported motor stays silent.
    if (!testing && (single || !side)) {
        const int lo = values[1].amp_low > values[0].amp_low;
        const int hi = values[1].amp_high > values[0].amp_high;
        return (HapticValue){values[lo].amp_low, values[lo].freq_low,
                             values[hi].amp_high, values[hi].freq_high};
    }
    if (side == HAPTIC_LEFT || side == HAPTIC_RIGHT) {
        return values[side == HAPTIC_RIGHT];
    }
    return (HapticValue){0, LOW_HZ, 0, HIGH_HZ};
}

static void Send(const HapticValue values[2]) {
    g_HapticDebug.amp[0] = MaxAmp(&values[0]);
    g_HapticDebug.amp[1] = MaxAmp(&values[1]);
#if defined(__SWITCH__) || defined(_WIN32)
    HapticBackend_Send(values);
#else
    (void)values;
#endif
}

// Init also with rumble off: the menu can switch it on later, and the
// RUMBLE TEST runs with it off. Enabled() gates the damage pulses.
void Haptic_Init(void) {
    if (initialized) {
        return;
    }
    initialized = true;
#ifdef __SWITCH__
    HapticBackend_Init();
#endif
}

void Haptic_Stop(void) {
    g_HapticDebug.testing = 0;
    if (output_active) {
        const HapticValue silent[2] = {
            {0, LOW_HZ, 0, HIGH_HZ}, {0, LOW_HZ, 0, HIGH_HZ}};
        Send(silent);
        output_active = false;
    }
    memset(motors, 0, sizeof(motors));
    test_frames = 0;
    hwtest[0].pattern = hwtest[1].pattern = -1;
}

void Haptic_Shutdown(void) {
    if (!initialized) {
        return;
    }
    Haptic_Stop();
#ifdef __SWITCH__
    HapticBackend_Shutdown();
#endif
    initialized = false;
}

void Haptic_Set(HapticSide side, float amp, float freq_low, float freq_high) {
    if (!Enabled()) {
        return;
    }
    const HapticValue value = {
        ClampAmp(amp), freq_low > 0 ? freq_low : LOW_HZ, ClampAmp(amp),
        freq_high > 0 ? freq_high : HIGH_HZ};
    for (int i = 0; i < 2; i++) {
        if (side & (1 << i)) {
            motors[i].steady = value;
        }
    }
}

void Haptic_Mix(const HapticValue values[2]) {
    if (!Enabled()) {
        return;
    }
    for (int i = 0; i < 2; i++) {
        motors[i].sfx = values[i];
        motors[i].sfx.amp_low = ClampAmp(values[i].amp_low);
        motors[i].sfx.amp_high = ClampAmp(values[i].amp_high);
    }
}

void Haptic_Pulse(HapticSide side, float amp, unsigned ms) {
    if (!Enabled() || !ms || !(amp > 0.0f)) {
        return;
    }
    const unsigned frames = ((uint64_t)ms * FRAMES_PER_SECOND + 999) / 1000;
    for (int i = 0; i < 2; i++) {
        if (side & (1 << i)) {
            motors[i].pulse_amp = ClampAmp(amp);
            motors[i].pulse_frames = frames;
            motors[i].frames_left = frames;
        }
    }
}

// One hook for every platform, called before Cheat_OnFrame: HP refill
// restores HP later in the same frame, so the drop is seen here first.
bool Haptic_OnHp(int hp) {
    static int last_hp = -1;
    static unsigned logged;
    const bool hit = last_hp > 0 && hp < last_hp;
    if (hit) {
        Haptic_Pulse(HAPTIC_BOTH, 0.75f, 150);
        if (logged < 8) { // the first 8 per run
            logged++;
            fprintf(stderr, "[haptic] hp %d -> %d: pulse %s\n", last_hp, hp,
                    Enabled() ? "sent" : "skipped, rumble off");
        }
    }
    last_hp = hp;
    return hit;
}

void Haptic_StartTest(void) {
    if (!initialized) {
        fprintf(stderr, "[haptic] test: not started, no init\n");
        return;
    }
    fprintf(stderr, "[haptic] test start: rumble %s strength %d\n",
            Haptic_ModeName(g_RumbleEnabled), g_RumbleStrength);
    test_frames = 2 * TEST_SIDE_FRAMES;
    g_HapticDebug.notice_frames = NOTICE_FRAMES;
    Haptic_TestClick(HAPTIC_LEFT);
}

// the hardware test page counts as a test: sotn.c does not stop it in menus
bool Haptic_TestRunning(void) { return test_frames != 0 || g_HwTestOpen; }

float Haptic_HwTestLevel(int level) {
    // the lowest Joy-Con step, a light and a strong hum
    static const float amp[HWTEST_LEVELS] = {0.0078f, 0.05f, 0.25f};
    return amp[level < 0 ? 0 : level >= HWTEST_LEVELS ? HWTEST_LEVELS - 1
                                                      : level];
}

unsigned Haptic_HwTestLength(int pattern) {
    static const unsigned ms[HWTEST_PATTERNS] = {1000, 1000, 420, 1500};
    return pattern >= 0 && pattern < HWTEST_PATTERNS ? ms[pattern] : 0;
}

HapticValue Haptic_HwTestValue(int pattern, float amp, unsigned ms) {
    HapticValue v = {0, LOW_HZ, 0, HIGH_HZ};
    const float lo = Haptic_HwTestLevel(0), hi = Haptic_HwTestLevel(2);
    if (ms >= Haptic_HwTestLength(pattern)) {
        return v;
    }
    switch (pattern) {
    case HWTEST_LOW:
        v.amp_low = amp;
        break;
    case HWTEST_HIGH:
        v.amp_high = amp;
        break;
    case HWTEST_TAPS: // 3 taps of 60 ms, 120 ms apart, both bands
        v.amp_low = v.amp_high = ms % 180 < 60 ? amp : 0.0f;
        break;
    case HWTEST_RAMP: // the lowest step up to the top level, whatever amp
        v.amp_low = v.amp_high =
            lo + (hi - lo) * ms / Haptic_HwTestLength(HWTEST_RAMP);
        break;
    }
    return v;
}

void Haptic_HwTestStart(HapticSide side, int pattern, float amp) {
    for (int i = 0; i < 2; i++) {
        if (side & (1 << i)) {
            hwtest[i].pattern = pattern;
            hwtest[i].amp = ClampAmp(amp);
            hwtest[i].frames = 0;
        }
    }
}

int Haptic_HwTestPattern(HapticSide side) {
    return hwtest[side == HAPTIC_RIGHT].pattern;
}

// The page's patterns, raw, one frame. Game values stay unsent.
static void HwTestFrame(void) {
    HapticValue values[2];
    for (int i = 0; i < 2; i++) {
        const unsigned ms = hwtest[i].frames * 1000 / FRAMES_PER_SECOND;
        values[i] = Haptic_HwTestValue(hwtest[i].pattern, hwtest[i].amp, ms);
        if (ms >= Haptic_HwTestLength(hwtest[i].pattern)) {
            hwtest[i].pattern = -1;
        } else {
            hwtest[i].frames++;
        }
    }
    // the test needs known sides (Haptic_ForMotor) and runs with the system
    // vibration setting off too (switch_nx.c)
    g_HapticDebug.testing = 1;
    const bool active = MaxAmp(&values[0]) > 0.0f || MaxAmp(&values[1]) > 0.0f;
    if (active || output_active) {
        Send(values);
    }
    output_active = active;
}

void Haptic_Frame(void) {
    if (g_HapticDebug.notice_frames) {
        g_HapticDebug.notice_frames--;
    }
    if (g_HwTestOpen) {
        HwTestFrame();
        return;
    }
    HapticSide test_side = 0;
    if (test_frames) {
        test_side = test_frames > TEST_SIDE_FRAMES ? HAPTIC_LEFT : HAPTIC_RIGHT;
        if (--test_frames == TEST_SIDE_FRAMES) {
            Haptic_TestClick(HAPTIC_RIGHT);
        }
    }
    // the test is an explicit request: it runs with rumble off too
    if (!Enabled() && !test_side) {
        Haptic_Stop();
        return;
    }

    HapticValue values[2];
    for (int i = 0; i < 2; i++) {
        HapticValue value = {0, LOW_HZ, 0, HIGH_HZ};
        if (MaxAmp(&motors[i].steady) > 0.0f) {
            value = motors[i].steady;
        }
        if (motors[i].frames_left) {
            float amp = motors[i].pulse_amp * motors[i].frames_left /
                        motors[i].pulse_frames;
            if (amp > MaxAmp(&value)) {
                value = (HapticValue){amp, LOW_HZ, amp, HIGH_HZ};
            }
            motors[i].frames_left--;
        }
        value.amp_low = MapAmp(value.amp_low);
        value.amp_high = MapAmp(value.amp_high);
        // The SFX layer is already mapped to motor amplitudes.
        const HapticValue* sfx = &motors[i].sfx;
        if (sfx->amp_low > value.amp_low) {
            value.amp_low = sfx->amp_low;
            value.freq_low = sfx->freq_low;
        }
        if (sfx->amp_high > value.amp_high) {
            value.amp_high = sfx->amp_high;
            value.freq_high = sfx->freq_high;
        }
        motors[i].sfx = (HapticValue){0};
        if (test_side) {
            const float on = MapAmp((test_side & (1 << i)) != 0);
            value = (HapticValue){on, LOW_HZ, on, HIGH_HZ};
        }
        const float strength = ClampAmp(g_RumbleStrength / 100.0f) *
                               (Haptic_BalancePercent(1 << i) / 100.0f);
        value.amp_low *= strength;
        value.amp_high *= strength;
        if (value.amp_low < HAPTIC_FLOOR) {
            value.amp_low = 0.0f;
        }
        if (value.amp_high < HAPTIC_FLOOR) {
            value.amp_high = 0.0f;
        }
        values[i] = value;
    }

    g_HapticDebug.testing = test_side != 0;
    bool active = MaxAmp(&values[0]) > 0.0f || MaxAmp(&values[1]) > 0.0f;
    if (active || output_active) {
        Send(values);
    }
    output_active = active;
    if (test_side && !test_frames) { // after the last test send
        fprintf(stderr,
                "[haptic] test end: init %08X handles %u pad %d style %02X "
                "send %08X sends %u sys %d/%08X\n",
                g_HapticDebug.init_result, g_HapticDebug.handles,
                g_HapticDebug.pad_id, g_HapticDebug.style,
                g_HapticDebug.send_result, g_HapticDebug.send_count,
                g_HapticDebug.permitted, g_HapticDebug.permit_result);
    }
}
#endif
