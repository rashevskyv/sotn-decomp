// SPDX-License-Identifier: AGPL-3.0-or-later
#include "haptic.h"
#include "ini_keys.h"
#include "sfx_rumble.h"
#include <assert.h>
#include <math.h>

static HapticValue output[2];
static int sends;
static int clicks[4];
int g_DebugAudioHaptic;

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

static void TestSfxDistance(void) {
    g_RumbleEnabled = RUMBLE_SOUND;
    g_RumbleMin = INI_DEFAULT_rumble_min;
    g_RumbleMax = INI_DEFAULT_rumble_max;
    g_RumbleStrength = INI_DEFAULT_rumble_strength;
    g_RumbleBalance = -20;
    // EXPLODE_BIG (reach 2) above the player: centred, the height counts
    // half, so 2 x d up is d to the side
    const int distances[] = {0, 64, 128, 256};
    const float fade[] = {1, .8025f, .5317f, 0};
    const float peak = .01f + .06f * powf(.70f, 1.5f);
    for (int i = 0; i < 4; i++) {
        HapticValue sfx[2];
        SfxRumble_Clear();
        SfxRumble_OnPlay(0x655, 127, 128, 112 - 2 * distances[i], 128, 112, 128,
                         SFX_RUMBLE_OTHER);
        SfxRumble_Frame(sfx, g_RumbleMin / 100.0f, g_RumbleMax / 100.0f);
        Haptic_Mix(sfx);
        Haptic_Frame();
        // the low band is the dominant one; 256 px gives 0.0071, under
        // HAPTIC_FLOOR: both motors 0
        const float left = output[0].amp_low;
        assert(fabsf(left - peak * fade[i]) < .00002f);
        CheckBand(output[1].amp_low, left * .80f);
    }
    Haptic_Stop();
}

// A band under HAPTIC_FLOOR after strength and balance is sent as 0.
static void TestFloor(void) {
    g_RumbleEnabled = RUMBLE_SOUND;
    g_RumbleMin = 0;
    g_RumbleMax = 100;
    g_RumbleStrength = 100;
    g_RumbleBalance = 0;
    const HapticValue sfx[2] = {
        {.0074f, 160, .0076f, 320}, {.0076f, 160, .0074f, 320}};
    Haptic_Mix(sfx);
    Haptic_Frame();
    CheckBand(output[0].amp_low, 0);
    CheckBand(output[0].amp_high, .0076f);
    CheckBand(output[1].amp_low, .0076f);
    CheckBand(output[1].amp_high, 0);
    g_RumbleStrength = 50; // the floor is after strength: .0074 and .0076
    const HapticValue both[2] = {
        {.0148f, 160, .0148f, 320}, {.0152f, 160, .0152f, 320}};
    Haptic_Mix(both);
    Haptic_Frame();
    CheckAmp(output[0], 0);
    CheckAmp(output[1], .0076f);
    Haptic_Stop();
}

// NO1 room 11 (two cells, 512 px) at 16:9 (wideX 85): the camera scrolls
// only 85..171, so near either door the player leaves the screen centre
// (screen X -77..333). An own swing must reach both Joy-Cons everywhere,
// mirrored. With the strong law the far motor fell under HAPTIC_FLOOR more
// than about 177 px from the centre and went still.
static void TestOwnWallZone(void) {
    g_RumbleEnabled = RUMBLE_SOUND;
    g_RumbleMin = INI_DEFAULT_rumble_min;
    g_RumbleMax = INI_DEFAULT_rumble_max;
    g_RumbleStrength = INI_DEFAULT_rumble_strength;
    g_RumbleBalance = INI_DEFAULT_rumble_balance;
    for (int worldX = 8; worldX <= 256; worldX += 8) {
        HapticValue at[2][2];
        for (int k = 0; k < 2; k++) {
            const int x = k ? 512 - worldX : worldX;
            const int scroll = x - 128 < 85 ? 85 : x - 128 > 171 ? 171 : x - 128;
            HapticValue sfx[2];
            SfxRumble_Clear();
            SfxRumble_OnPlay(0x60C, 127, x - scroll, 112, x - scroll, 112, 85,
                             SFX_RUMBLE_OWN); // SWING
            SfxRumble_Frame(sfx, g_RumbleMin / 100.0f, g_RumbleMax / 100.0f);
            Haptic_Mix(sfx);
            Haptic_Frame();
            at[k][0] = output[0];
            at[k][1] = output[1];
        }
        for (int m = 0; m < 2; m++) {
            assert(at[0][m].amp_high > 0);
            CheckBand(at[0][m].amp_high, at[1][1 - m].amp_high);
        }
    }
    Haptic_Stop();
}

// A band on a tick: 0 (under HAPTIC_FLOOR) or floor..max. Returns it > 0.
static bool TickBand(float amp, float max) {
    assert(amp == 0.0f || (amp >= HAPTIC_FLOOR && amp <= max + 1e-6f));
    return amp > 0.0f;
}

// rumble_texture 1: one tick frame, then 2 still frames (TICK_PERIOD_FRAMES
// 3, TICK_ON_FRAMES 1 of sfx_rumble.c), at the defaults min 1 %, max 7 %.
// Sounds that start on a still frame join the ticks: the gaps stay.
static void TestSfxTicks(void) {
    g_RumbleEnabled = RUMBLE_SOUND;
    g_RumbleMin = INI_DEFAULT_rumble_min;
    g_RumbleMax = INI_DEFAULT_rumble_max;
    g_RumbleStrength = INI_DEFAULT_rumble_strength;
    g_RumbleBalance = INI_DEFAULT_rumble_balance;
    const float max = g_RumbleMax / 100.0f;
    SfxRumble_SetTexture(1);
    SfxRumble_Clear();
    Haptic_Stop();
    int ticks = 0;
    for (int f = 0; f < 60; f++) {
        if (f == 0) { // EXPLODE_BIG, 400 ms: hold 8 frames, decay 17
            SfxRumble_OnPlay(0x655, 127, 128, 112, 128, 112, 0, SFX_RUMBLE_OWN);
        } else if (f == 1 || f == 2) { // HIT and SWING on still frames
            SfxRumble_OnPlay(f == 1 ? 0x678 : 0x60C, 127, 128, 112, 128, 112, 0,
                             SFX_RUMBLE_OWN);
        } else if (f == 40) { // after silence: ticks at once
            SfxRumble_OnPlay(0x678, 127, 128, 112, 128, 112, 0, SFX_RUMBLE_OWN);
        }
        HapticValue sfx[2];
        SfxRumble_Frame(sfx, g_RumbleMin / 100.0f, max);
        Haptic_Mix(sfx);
        Haptic_Frame();
        const bool on = (f < 40 ? f : f - 40) % 3 == 0;
        bool felt = false;
        for (int m = 0; m < 2; m++) {
            if (on) {
                felt |= TickBand(output[m].amp_low, max);
                felt |= TickBand(output[m].amp_high, max);
            } else {
                CheckAmp(output[m], 0.0f);
            }
        }
        ticks += felt;
        if (f == 0 || f == 3 || f == 6 || f == 40) { // full: both Joy-Cons
            assert(output[0].amp_low >= HAPTIC_FLOOR);
            assert(output[1].amp_low >= HAPTIC_FLOOR);
        }
    }
    assert(ticks >= 7);
    // the first tick of an own swing reaches both Joy-Cons near the walls
    TestOwnWallZone();
    // rumble_texture 0: the old steady hum, the frame after is not still
    SfxRumble_SetTexture(0);
    SfxRumble_Clear();
    SfxRumble_OnPlay(0x655, 127, 128, 112, 128, 112, 0, SFX_RUMBLE_OWN);
    for (int f = 0; f < 2; f++) {
        HapticValue sfx[2];
        SfxRumble_Frame(sfx, g_RumbleMin / 100.0f, max);
        Haptic_Mix(sfx);
        Haptic_Frame();
        assert(output[0].amp_low >= HAPTIC_FLOOR);
    }
    Haptic_Stop();
}

int main(void) {
    SfxRumble_SetTexture(0); // the exact hum numbers below
    // The HID handle list can have the right motor first.
    const HapticValue channels[2] = {{0.7f, 160, 0.2f, 320},
                                     {0.4f, 120, 0.5f, 400}};
    HapticValue first = Haptic_ForMotor(channels, HAPTIC_RIGHT, false, true);
    HapticValue second = Haptic_ForMotor(channels, HAPTIC_LEFT, false, true);
    CheckBand(first.amp_low, 0.4f);
    CheckBand(first.amp_high, 0.5f);
    CheckBand(second.amp_low, 0.7f);
    CheckBand(second.amp_high, 0.2f);
    assert(first.freq_high == 400 && second.freq_high == 320);
    first = Haptic_ForMotor(channels, HAPTIC_RIGHT, true, false);
    CheckBand(first.amp_low, 0.7f);
    CheckBand(first.amp_high, 0.5f);
    CheckAmp(Haptic_ForMotor(channels, 0, true, true), 0.0f);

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
    g_RumbleMin = 0;
    g_RumbleMax = 100;
    g_RumbleBalance = -20;
    Haptic_OnHp(100);
    assert(Haptic_OnHp(90));
    Haptic_Frame();
    CheckAmp(output[0], 0.75f);
    CheckAmp(output[1], 0.60f);
    Haptic_Stop();

    // The same left/right scalars go to gameplay and the diagnostic.
    Haptic_StartTest();
    for (int i = 0; i < 60; i++) {
        Haptic_Frame();
        CheckAmp(output[0], i < 30 ? 1.0f : 0.0f);
        CheckAmp(output[1], i < 30 ? 0.0f : 0.8f);
    }
    Haptic_Stop();

    g_RumbleBalance = 30;
    const HapticValue same[2] = {{0.5f, 160, 0.5f, 320},
                                  {0.5f, 160, 0.5f, 320}};
    Haptic_Mix(same);
    Haptic_Frame();
    CheckAmp(output[0], 0.35f);
    CheckAmp(output[1], 0.50f);
    TestSfxDistance();
    TestFloor();
    TestOwnWallZone();
    TestSfxTicks();
    Haptic_Shutdown();
    return 0;
}
