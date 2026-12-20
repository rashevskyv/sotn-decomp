// SPDX-License-Identifier: AGPL-3.0-or-later
// The sound and vibration test page: the psyz signal generator
// (Psyz_AudioTestRender) and the haptic pattern table (haptic.c).
#include "haptic.h"
#include <assert.h>
#include <math.h>
#include <psyz/audio.h>
#include <stdio.h>
#include <stdlib.h>

void HapticBackend_Init(void) {}
void HapticBackend_Shutdown(void) {}
void HapticBackend_Send(const HapticValue values[2]) { (void)values; }
void Haptic_TestClick(HapticSide side) { (void)side; }

enum { RATE = 44100, CHUNK = 2048 };

// One signal through chunks of the callback size, over a game mix.
static void CheckSignal(int channel, int signal, int db, int ms) {
    PsyzAudioTest t;
    const int len = ms * RATE / 1000, tail = PSYZ_TEST_TAIL_MS * RATE / 1000;
    const int total = len + tail + CHUNK;
    short* buf = malloc(sizeof(short) * 2 * total);
    for (int i = 0; i < 2 * total; i++) {
        buf[i] = 1234; // the game mix: every frame of the test overwrites it
    }
    Psyz_AudioTestStart(&t, channel, signal, db, ms, RATE);
    int done = 0;
    while (Psyz_AudioTestActive(&t)) {
        Psyz_AudioTestRender(&t, buf + 2 * done, CHUNK);
        done += CHUNK;
    }
    assert(done >= len + tail && done < len + tail + CHUNK);
    const float want = 32767.0f * powf(10.0f, db / 20.0f);
    int peak = 0;
    for (int i = 0; i < done; i++) {
        const int on = buf[2 * i + channel], off = buf[2 * i + 1 - channel];
        assert(off == 0); // the other channel: exact silence
        if (i >= len) {
            assert(on == 0); // the tail mutes both
        }
        peak = abs(on) > peak ? abs(on) : peak;
    }
    assert(buf[2 * done] == 1234); // nothing past the last chunk
    // the noise peak is random, the sines reach the level
    const float low = signal == PSYZ_TEST_NOISE ? 0.9f : 0.995f;
    assert(peak <= (int)(want + 1.0f) && peak >= (int)(want * low));
    free(buf);
}

static void CheckSine(int signal, float hz) {
    PsyzAudioTest t;
    short buf[2 * 4410];
    Psyz_AudioTestStart(&t, 0, signal, -12, 100, RATE);
    Psyz_AudioTestRender(&t, buf, 4410); // 0.1 s
    int rises = 0;
    for (int i = 1; i < 4410; i++) {
        rises += buf[2 * (i - 1)] < 0 && buf[2 * i] >= 0;
    }
    assert(abs(rises - (int)(hz / 10)) <= 1);
}

static void CheckClose(float a, float b) { assert(fabsf(a - b) < 0.0001f); }

static void CheckPatterns(void) {
    const float level[3] = {0.0078f, 0.05f, 0.25f};
    for (int l = 0; l < HWTEST_LEVELS; l++) {
        const float a = Haptic_HwTestLevel(l);
        CheckClose(a, level[l]);
        HapticValue v = Haptic_HwTestValue(HWTEST_LOW, a, 0);
        CheckClose(v.amp_low, a);
        CheckClose(v.amp_high, 0);
        assert(v.freq_low == 160 && v.freq_high == 320);
        v = Haptic_HwTestValue(HWTEST_HIGH, a, 999);
        CheckClose(v.amp_low, 0);
        CheckClose(v.amp_high, a);
        v = Haptic_HwTestValue(HWTEST_HIGH, a, 1000); // the end
        CheckClose(v.amp_low + v.amp_high, 0);
        // taps: 0..60, 180..240, 360..420 ms on, both bands
        const unsigned on[] = {0, 59, 180, 239, 360, 419};
        const unsigned off[] = {60, 179, 240, 359, 420, 600};
        for (int i = 0; i < 6; i++) {
            v = Haptic_HwTestValue(HWTEST_TAPS, a, on[i]);
            CheckClose(v.amp_low, a);
            CheckClose(v.amp_high, a);
            v = Haptic_HwTestValue(HWTEST_TAPS, a, off[i]);
            CheckClose(v.amp_low + v.amp_high, 0);
        }
        // the ramp ignores the level: the lowest step up to the top
        v = Haptic_HwTestValue(HWTEST_RAMP, a, 0);
        CheckClose(v.amp_low, 0.0078f);
        v = Haptic_HwTestValue(HWTEST_RAMP, a, 750);
        CheckClose(v.amp_high, (0.0078f + 0.25f) / 2);
        v = Haptic_HwTestValue(HWTEST_RAMP, a, 1500);
        CheckClose(v.amp_low, 0);
    }
    assert(Haptic_HwTestLength(-1) == 0);
    HapticValue v = Haptic_HwTestValue(-1, 0.25f, 0); // no pattern: silent
    CheckClose(v.amp_low + v.amp_high, 0);
    // a side runs alone; Haptic_Stop ends it
    Haptic_HwTestStart(HAPTIC_RIGHT, HWTEST_TAPS, 0.05f);
    assert(Haptic_HwTestPattern(HAPTIC_RIGHT) == HWTEST_TAPS);
    assert(Haptic_HwTestPattern(HAPTIC_LEFT) == -1);
    Haptic_Stop();
    assert(Haptic_HwTestPattern(HAPTIC_RIGHT) == -1);
}

int main(void) {
    static const int db[3] = {-24, -12, -3};
    for (int ch = 0; ch < 2; ch++) {
        for (int l = 0; l < 3; l++) {
            CheckSignal(ch, PSYZ_TEST_TONE_1K, db[l], 500);
            CheckSignal(ch, PSYZ_TEST_TONE_100, db[l], 500);
            CheckSignal(ch, PSYZ_TEST_NOISE, db[l], 500);
            CheckSignal(ch, PSYZ_TEST_SWEEP, db[l], 1000);
        }
    }
    CheckSine(PSYZ_TEST_TONE_1K, 1000);
    CheckSine(PSYZ_TEST_TONE_100, 100);
    PsyzAudioTest t;
    Psyz_AudioTestStart(&t, 1, PSYZ_TEST_NOISE, -12, 0, RATE); // a stop
    assert(!Psyz_AudioTestActive(&t));
    CheckPatterns();
    printf("hwtest ok\n");
    return 0;
}
