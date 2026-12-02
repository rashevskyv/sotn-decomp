// SPDX-License-Identifier: AGPL-3.0-or-later
#include "haptic.h"
#include <assert.h>

static HapticValue output[2];
static int sends;
static int clicks[4];

void HapticBackend_Init(void) {}
void HapticBackend_Shutdown(void) {}
void Haptic_TestClick(HapticSide side) { clicks[side]++; }

void HapticBackend_Send(const HapticValue values[2]) {
    output[0] = values[0];
    output[1] = values[1];
    sends++;
}

static void CheckBand(float actual, float expected) {
    const float error = actual - expected;
    assert(error > -0.0001f && error < 0.0001f);
}

// pulses, steady values and the test drive both bands the same
static void CheckAmp(HapticValue value, float expected) {
    CheckBand(value.amp_low, expected);
    CheckBand(value.amp_high, expected);
}

int main(void) {
    g_RumbleMin = 0; // identity mapping for the checks below
    g_RumbleMax = 100;
    // At 60 Hz, 100 ms is six samples, followed by a zero.
    Haptic_Init();
    Haptic_Pulse(HAPTIC_BOTH, 0.75f, 100);
    for (int i = 6; i >= 0; i--) {
        Haptic_Frame();
        CheckAmp(output[0], 0.75f * i / 6);
        CheckAmp(output[1], 0.75f * i / 6);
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
    CheckAmp(output[0], 0.2f);
    CheckAmp(output[1], 0.5f);
    assert(output[0].freq_low == 180 && output[0].freq_high == 300);
    Haptic_Frame();
    CheckAmp(output[0], 0.2f);
    CheckAmp(output[1], 0.0f);

    Haptic_Pulse(HAPTIC_LEFT, 1.0f, 150);
    Haptic_Frame();
    CheckAmp(output[0], 0.5f);
    Haptic_Stop();
    CheckAmp(output[0], 0.0f);
    Haptic_Frame();
    assert(sends == 11);

    Haptic_Pulse(HAPTIC_BOTH, 1.0f, 150);
    Haptic_Frame();
    g_RumbleEnabled = 0;
    Haptic_Frame();
    CheckAmp(output[0], 0.0f);
    CheckAmp(output[1], 0.0f);
    Haptic_Pulse(HAPTIC_BOTH, 1.0f, 150);
    Haptic_Frame();
    Haptic_Shutdown();
    Haptic_Init();
    Haptic_Frame();
    assert(sends == 13);

    // The test runs with rumble off: 30 frames left, 30 frames right, one
    // click per side, then silence once. Damage pulses stay off.
    Haptic_StartTest();
    assert(Haptic_TestRunning() && clicks[HAPTIC_LEFT] == 1);
    assert(g_HapticDebug.notice_frames == 360);
    Haptic_Pulse(HAPTIC_BOTH, 1.0f, 100);
    for (int i = 0; i < 60; i++) {
        Haptic_Frame();
        assert(g_HapticDebug.testing);
        CheckAmp(output[0], i < 30 ? 0.5f : 0.0f);
        CheckAmp(output[1], i < 30 ? 0.0f : 0.5f);
        assert(clicks[HAPTIC_RIGHT] == (i >= 29));
    }
    assert(!Haptic_TestRunning() && sends == 73);
    Haptic_Frame();
    CheckAmp(output[0], 0.0f);
    CheckAmp(output[1], 0.0f);
    assert(sends == 74 && !g_HapticDebug.testing);
    assert(g_HapticDebug.notice_frames == 360 - 61);

    // The test overrides a damage pulse, which goes on after it.
    g_RumbleEnabled = 1;
    Haptic_StartTest();
    Haptic_Pulse(HAPTIC_BOTH, 1.0f, 1000);
    Haptic_Frame();
    CheckAmp(output[0], 0.5f);
    CheckAmp(output[1], 0.0f);
    // a hard stop (focus lost) ends the test
    Haptic_Stop();
    assert(!Haptic_TestRunning());
    CheckAmp(output[0], 0.0f);
    assert(sends == 76);

    // HP hook: a hit then a refill in the same frame (cheat_refill runs
    // after the hook) gives one pulse; the refill gives none.
    Haptic_OnHp(100);
    Haptic_Frame();
    assert(sends == 76);
    Haptic_OnHp(90); // the hit; Cheat_OnFrame refills to 100 after this
    Haptic_Frame();
    CheckAmp(output[0], 0.375f);
    CheckAmp(output[1], 0.375f);
    Haptic_OnHp(100); // refilled: no second pulse, the first decays
    Haptic_Frame();
    CheckAmp(output[0], 0.375f * 8 / 9);
    for (int i = 0; i < 8; i++) {
        Haptic_OnHp(100);
        Haptic_Frame();
    }
    CheckAmp(output[0], 0.0f);
    const int quiet = sends;
    Haptic_OnHp(100);
    Haptic_Frame();
    assert(sends == quiet);

    // The SFX layer: per side and band, with its own frequency, one frame.
    // A high-band-only value (a sword swing) is not silence.
    const HapticValue sfx[2] = {{0.4f, 110, 0, 320}, {0, 160, 0.6f, 400}};
    Haptic_Mix(sfx);
    Haptic_Frame();
    assert(sends == quiet + 1);
    CheckBand(output[0].amp_low, 0.2f);
    CheckBand(output[0].amp_high, 0.0f);
    CheckBand(output[1].amp_low, 0.0f);
    CheckBand(output[1].amp_high, 0.3f);
    assert(output[0].freq_low == 110 && output[1].freq_high == 400);
    Haptic_Frame();
    CheckAmp(output[0], 0.0f);
    CheckAmp(output[1], 0.0f);
    assert(sends == quiet + 2);
    // the damage pulse wins a band where it is stronger
    Haptic_Pulse(HAPTIC_BOTH, 1.0f, 100);
    Haptic_Mix(sfx);
    Haptic_Frame();
    CheckAmp(output[0], 0.5f);
    assert(output[0].freq_low == 160);
    // rumble off: the layer is ignored
    g_RumbleEnabled = 0;
    Haptic_Mix(sfx);
    Haptic_Frame();
    CheckAmp(output[1], 0.0f);
    // The min..max mapping: 0 stays 0, (0, 1] goes onto [min, max], then
    // the strength multiplies. The test (amp 1) gives max.
    g_RumbleEnabled = 1;
    g_RumbleStrength = 100;
    g_RumbleMin = 10;
    g_RumbleMax = 60;
    Haptic_Set(HAPTIC_LEFT, 0.0f, 0, 0);
    Haptic_Frame();
    CheckAmp(output[0], 0.0f);
    Haptic_Set(HAPTIC_LEFT, 1.0f, 0, 0);
    Haptic_Frame();
    CheckAmp(output[0], 0.6f);
    Haptic_Set(HAPTIC_LEFT, 0.5f, 0, 0);
    Haptic_Frame();
    CheckAmp(output[0], 0.35f);
    Haptic_Set(HAPTIC_LEFT, 0.01f, 0, 0);
    Haptic_Frame();
    CheckAmp(output[0], 0.105f);
    g_RumbleStrength = 50; // the master multiplies the mapped value
    Haptic_Frame();
    CheckAmp(output[0], 0.0525f);
    g_RumbleStrength = 100;
    g_RumbleMin = 80; // min > max: max for both
    Haptic_Set(HAPTIC_LEFT, 0.5f, 0, 0);
    Haptic_Frame();
    CheckAmp(output[0], 0.6f);
    Haptic_Set(HAPTIC_LEFT, 0.0f, 0, 0);
    Haptic_StartTest();
    Haptic_Frame();
    CheckAmp(output[0], 0.6f);
    Haptic_Stop();
    Haptic_Shutdown();
    return 0;
}
