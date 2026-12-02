// SPDX-License-Identifier: AGPL-3.0-or-later
#include "haptic.h"
#include <assert.h>

static HapticValue output[2];
static int sends;

void HapticBackend_Init(void) {}
void HapticBackend_Shutdown(void) {}

void HapticBackend_Send(const HapticValue values[2]) {
    output[0] = values[0];
    output[1] = values[1];
    sends++;
}

static void CheckAmp(float actual, float expected) {
    const float error = actual - expected;
    assert(error > -0.0001f && error < 0.0001f);
}

int main(void) {
    // At 60 Hz, 100 ms is six samples, followed by a zero.
    Haptic_Init();
    Haptic_Pulse(HAPTIC_BOTH, 0.75f, 100);
    for (int i = 6; i >= 0; i--) {
        Haptic_Frame();
        CheckAmp(output[0].amp, 0.75f * i / 6);
        CheckAmp(output[1].amp, 0.75f * i / 6);
        assert(output[0].freq_low == 160 && output[1].freq_high == 320);
    }
    assert(sends == 7);
    Haptic_Frame();
    assert(sends == 7);

    // Percent applies to both pulse and continuous amplitudes.
    g_RumbleStrength = 50;
    Haptic_Set(HAPTIC_LEFT, 0.4f, 180, 300);
    Haptic_Pulse(HAPTIC_RIGHT, 2.0f, 1);
    Haptic_Frame();
    CheckAmp(output[0].amp, 0.2f);
    CheckAmp(output[1].amp, 0.5f);
    assert(output[0].freq_low == 180 && output[0].freq_high == 300);
    Haptic_Frame();
    CheckAmp(output[0].amp, 0.2f);
    CheckAmp(output[1].amp, 0.0f);

    Haptic_Pulse(HAPTIC_LEFT, 1.0f, 150);
    Haptic_Frame();
    CheckAmp(output[0].amp, 0.5f);
    Haptic_Stop();
    CheckAmp(output[0].amp, 0.0f);
    Haptic_Frame();
    assert(sends == 11);

    Haptic_Pulse(HAPTIC_BOTH, 1.0f, 150);
    Haptic_Frame();
    g_RumbleEnabled = 0;
    Haptic_Frame();
    CheckAmp(output[0].amp, 0.0f);
    CheckAmp(output[1].amp, 0.0f);
    Haptic_Pulse(HAPTIC_BOTH, 1.0f, 150);
    Haptic_Frame();
    Haptic_Shutdown();
    Haptic_Init();
    Haptic_Frame();
    assert(sends == 13);
    // The diagnostic drives one side at a time even during a damage pulse.
    g_RumbleEnabled = 1;
    Haptic_Init();
    Haptic_Pulse(HAPTIC_BOTH, 1.0f, 100);
    Haptic_TestFrame(HAPTIC_LEFT);
    Haptic_Frame();
    CheckAmp(output[0].amp, 0.5f);
    CheckAmp(output[1].amp, 0.0f);
    Haptic_TestFrame(HAPTIC_RIGHT);
    Haptic_Frame();
    CheckAmp(output[0].amp, 0.0f);
    CheckAmp(output[1].amp, 0.5f);
    Haptic_Frame();
    CheckAmp(output[0].amp, 0.5f * 4 / 6);
    CheckAmp(output[1].amp, 0.5f * 4 / 6);
    Haptic_Shutdown();
    assert(sends == 17);
    return 0;
}
