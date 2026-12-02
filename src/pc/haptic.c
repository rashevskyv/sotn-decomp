// SPDX-License-Identifier: AGPL-3.0-or-later
#include "haptic.h"
#include "ini_keys.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#ifdef PLATFORM_PSYZ
enum { LOW_HZ = 160, HIGH_HZ = 320, FRAMES_PER_SECOND = 60 };

int g_RumbleEnabled = INI_DEFAULT_rumble;
int g_RumbleStrength = INI_DEFAULT_rumble_strength;
HapticDebug g_HapticDebug = {.pad_id = -1, .permitted = -1};

static struct {
    HapticValue steady;
    float pulse_amp;
    unsigned pulse_frames;
    unsigned frames_left;
} motors[2];

static bool initialized;
static bool output_active;
static HapticSide test_side;

static float ClampAmp(float amp) {
    return amp > 0.0f ? (amp < 1.0f ? amp : 1.0f) : 0.0f;
}

static bool Enabled(void) {
    return initialized && g_RumbleEnabled && g_RumbleStrength > 0;
}

static void Send(const HapticValue values[2]) {
    g_HapticDebug.amp[0] = values[0].amp;
    g_HapticDebug.amp[1] = values[1].amp;
#if defined(__SWITCH__) || defined(_WIN32)
    HapticBackend_Send(values);
#else
    (void)values;
#endif
}

void Haptic_Init(void) {
    if (initialized || !g_RumbleEnabled || g_RumbleStrength <= 0) {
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
            {0, LOW_HZ, HIGH_HZ}, {0, LOW_HZ, HIGH_HZ}};
        Send(silent);
        output_active = false;
    }
    memset(motors, 0, sizeof(motors));
    test_side = 0;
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
    const HapticValue value = {ClampAmp(amp), freq_low > 0 ? freq_low : LOW_HZ,
                               freq_high > 0 ? freq_high : HIGH_HZ};
    for (int i = 0; i < 2; i++) {
        if (side & (1 << i)) {
            motors[i].steady = value;
        }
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

void Haptic_TestFrame(HapticSide side) { test_side = side; }

void Haptic_Frame(void) {
    if (!Enabled()) {
        Haptic_Stop();
        return;
    }

    HapticValue values[2];
    for (int i = 0; i < 2; i++) {
        HapticValue value = {0, LOW_HZ, HIGH_HZ};
        if (motors[i].steady.amp > 0.0f) {
            value = motors[i].steady;
        }
        if (motors[i].frames_left) {
            float amp = motors[i].pulse_amp * motors[i].frames_left /
                        motors[i].pulse_frames;
            if (amp > value.amp) {
                value = (HapticValue){amp, LOW_HZ, HIGH_HZ};
            }
            motors[i].frames_left--;
        }
        if (test_side) {
            value = (HapticValue){(test_side & (1 << i)) != 0, LOW_HZ, HIGH_HZ};
        }
        value.amp *= ClampAmp(g_RumbleStrength / 100.0f);
        values[i] = value;
    }

    g_HapticDebug.testing = test_side != 0;
    test_side = 0;
    bool active = values[0].amp > 0.0f || values[1].amp > 0.0f;
    if (active || output_active) {
        Send(values);
    }
    output_active = active;
}
#endif
