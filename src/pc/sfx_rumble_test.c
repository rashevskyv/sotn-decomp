// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sfx_rumble.h"
#undef NDEBUG
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>

enum {
    ID_SWING = 0x60C,
    ID_HIT = 0x678,
    ID_CLANG = 0x60D,
    ID_BREAK = 0x634,
    ID_EXPLODE_BIG = 0x655,
    ID_PICKUP = 0x67A,
    ID_WING = 0x69B,
    ID_LEVEL_UP = 0x687,
    ID_BOSS_HURT = 0x70B,
    ID_BOSS_BIG = 0x709,
};

static HapticValue out[2];

static void Near(float actual, float expected) {
    assert(actual > expected - 0.001f && actual < expected + 0.001f);
}

// GAMMA of sfx_rumble.c: a level 0..1 to the motor at max 1
static float M(float level) { return powf(level, 1.5f); }
// the square pan law: a channel volume share to its motor share
static float Sq(float share) { return share * share; }
// two overlapping sounds: the soft sum of sfx_rumble.c
static float Soft(float a, float b) { return a + b - a * b; }

static float Level(void) {
    float level = 0;
    for (int m = 0; m < 2; m++) {
        level = out[m].amp_low > level ? out[m].amp_low : level;
        level = out[m].amp_high > level ? out[m].amp_high : level;
    }
    return level;
}

// The engine: class -> band mix, distance and side, slots, caps, hurt mask,
// note re-pulse. The numbers follow the tuning table in sfx_rumble.c.
static void TestEngine(void) {
    assert(SfxRumble_ClassOf(ID_CLANG) == SFX_RUMBLE_CLANG);
    assert(SfxRumble_ClassOf(ID_BREAK) == SFX_RUMBLE_BREAK_SMALL);

    // distance curve: full at 0, 0.5 at 128 px, floor 0.15 from about 218
    // to 256 px, then a fade to 0 at 384 px (off screen)
    Near(SfxRumble_DistanceGain(0, 0), 1.0f);
    Near(SfxRumble_DistanceGain(128, 0), 0.5f);
    Near(SfxRumble_DistanceGain(-128, 0), 0.5f);
    Near(SfxRumble_DistanceGain(230, 0), 0.15f);
    Near(SfxRumble_DistanceGain(256, 0), 0.15f);
    Near(SfxRumble_DistanceGain(320, 0), 0.075f);
    Near(SfxRumble_DistanceGain(384, 0), 0.0f);
    Near(SfxRumble_DistanceGain(-1000, 0), 0.0f);

    // own sword swing: high band only, both sides; hold 2 frames, decay 3
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, true);
    const float swing[] = {.22f, .22f, .22f, .22f * 2 / 3, .22f / 3, 0};
    for (int i = 0; i < 6; i++) {
        SfxRumble_Frame(out, 0, 1);
        Near(out[0].amp_low, 0);
        Near(out[0].amp_high, M(swing[i]));
        Near(out[1].amp_high, M(swing[i]));
        assert(out[0].freq_high == 320);
        if (i == 2) { // inside the 80 ms (5 frame) gap: dropped
            SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, true);
        }
    }
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, true); // after the gap: plays
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f));

    // a far enemy swish does not block the own swing of the next frame: in
    // the gap a stronger one replaces it; a weaker one in the gap is dropped
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 378, 112, 128, 112, 0, false);
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_high, M(.22f * .075f));
    Near(out[0].amp_high, 0); // off screen right: hard pan, left silent
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, true);
    SfxRumble_OnPlay(ID_SWING, 127, -122, 112, 128, 112, 0, false);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f));
    Near(out[1].amp_high, M(.22f));

    // a soft sum: HIT .35/.40 with CLANG .10/.50, each band with the
    // frequency of its strongest sound
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 128, 112, 128, 112, 0, true);
    SfxRumble_OnPlay(ID_CLANG, 127, 128, 112, 128, 112, 0, true);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(Soft(.35f, .10f)));
    Near(out[0].amp_high, M(Soft(.40f, .50f)));
    assert(out[0].freq_low == 160 && out[0].freq_high == 400);

    // an enemy hit 128 px to the left: distance 0.5; the left Joy-Con full,
    // the right one at the stereo edge gain (45 / 128), squared like libsnd
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 0, 112, 128, 112, 0, false);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.35f * .5f));
    Near(out[0].amp_high, M(.40f * .5f));
    Near(out[1].amp_low, M(.35f * .5f) * Sq(45 / 128.0f));
    Near(out[1].amp_high, M(.40f * .5f) * Sq(45 / 128.0f));

    // an enemy swing 64 px to the right: enemy factor 0.5, distance 0.75
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 192, 112, 128, 112, 0, false);
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_high, M(.22f * .375f));
    Near(out[0].amp_high, M(.22f * .375f) * Sq(87 / 128.0f));

    // The sound is to the left of the player but on the right half of the
    // wide screen. The player affects attenuation only.
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 180, 112, 240, 112, 64, false);
    SfxRumble_Frame(out, 0, 1);
    assert(out[1].amp_high > out[0].amp_high && out[0].amp_high > 0);
    Near(out[1].amp_high, M(.40f * (1 - 60.0f / 256)));

    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 128, 112, 224, 112, 64, false);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.40f * (1 - 96.0f / 256)));
    Near(out[1].amp_high, out[0].amp_high);

    // a pan the sound rounds to 0 is a centred rumble
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 129, 112, 129, 112, 64, true);
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_high, M(.22f));
    Near(out[0].amp_high, M(.22f));

    // Own sounds follow both wide edges; off screen the far motor is 0.
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 320, 112, 320, 112, 64, true);
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_high, M(.22f));
    Near(out[0].amp_high, M(.22f) * Sq(45 / 128.0f));

    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, -100, 112, -100, 112, 64, true);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f));
    Near(out[1].amp_high, 0);

    // the quieter of volume and distance counts; off screen is silent
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 64, 128, 112, 128, 112, 0, true);
    SfxRumble_OnPlay(ID_CLANG, 127, 628, 112, 128, 112, 0, false);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.35f * 64 / 127));
    Near(out[0].amp_high, M(.40f * 64 / 127));

    // 4 slots: a low priority sound does not push out busy ones, a higher
    // one replaces the lowest (BREAK_SMALL, prio 3)
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 13, 128, 112, 128, 112, 0, true);
    SfxRumble_OnPlay(ID_CLANG, 13, 128, 112, 128, 112, 0, true);
    SfxRumble_OnPlay(ID_BREAK, 13, 128, 112, 128, 112, 0, true);
    SfxRumble_OnPlay(ID_BOSS_HURT, 13, 128, 112, 128, 112, 0, true);
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, true); // prio 2: dropped
    SfxRumble_Frame(out, 0, 1);
    const float g = 13 / 127.0f;
    Near(out[0].amp_high,
         M(Soft(Soft(.40f * g, .50f * g), Soft(.35f * g, .35f * g))));
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 112, 128, 112, 0, true); // prio 7
    SfxRumble_Frame(out, 0, 1);
    assert(out[0].amp_low > M(.70f) && out[0].amp_low < M(.80f));

    // the 2 s mean cap: a boss roaring without end settles at 0.30, and no
    // value ever goes over the hard cap 0.9
    SfxRumble_Clear();
    for (int i = 0; i < 360; i++) {
        SfxRumble_OnPlay(ID_BOSS_BIG, 127, 128, 112, 128, 112, 0, true);
        SfxRumble_OnPlay(ID_LEVEL_UP, 127, 128, 112, 128, 112, 0, true);
        SfxRumble_Frame(out, 0, 1);
        assert(Level() <= 0.9f);
    }
    assert(Level() > 0.2f && Level() <= 0.301f);

    // player hit: PLAYER_HURT (.80/.60) on both sides, other SFX muted for
    // 250 ms (15 frames)
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_PICKUP, 127, 128, 112, 128, 112, 0, true);
    SfxRumble_OnHurt();
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.80f));
    Near(out[1].amp_high, M(.60f));
    for (int i = 1; i < 15; i++) {
        SfxRumble_OnPlay(ID_HIT, 127, 128, 112, 128, 112, 0, true);
        SfxRumble_Frame(out, 0, 1);
    }
    Near(Level(), 0);
    SfxRumble_OnPlay(ID_HIT, 127, 128, 112, 128, 112, 0, true);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.35f));

    // note re-pulse (EXPLODE_BIG): hold 8 frames, decay 17; a key-on in the
    // first 50 ms does nothing, a later one starts the envelope again
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 112, 128, 112, 0, true);
    SfxRumble_OnKeyOn(ID_EXPLODE_BIG, 0, 100, 100);
    for (int i = 0; i < 12; i++) {
        SfxRumble_Frame(out, 0, 1);
    }
    assert(out[0].amp_low < M(.70f));
    SfxRumble_OnKeyOn(ID_HIT, 2, 100, 100); // not a sequenced class
    SfxRumble_OnKeyOn(ID_EXPLODE_BIG, 0, 100, 100);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.70f));
    SfxRumble_Clear();
    SfxRumble_Frame(out, 0, 1);
    Near(Level(), 0);
}

static void TestMappedDistance(void) {
    // Hold the source at screen centre so all differences come from distance.
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 16, 128, 16, 128, false);
    SfxRumble_Frame(out, .01f, .07f);
    const float near = Level();
    Near(near, .01f + .06f * M(.70f));

    // min 0: no lift, the curve alone
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 16, -112, 16, 128, false);
    SfxRumble_Frame(out, 0, .07f);
    const float horizontal = Level();
    assert(horizontal > 0 && horizontal < near / 3);

    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 16, 128, 256, 128, false);
    SfxRumble_Frame(out, 0, .07f);
    Near(Level(), horizontal);

    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 16, -16, 208, 128, false);
    SfxRumble_Frame(out, 0, .07f);
    Near(Level(), horizontal);

    // the rumble_min lift fades with the distance (0.15 here)
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 16, -112, 16, 128, false);
    SfxRumble_Frame(out, .01f, .07f);
    Near(Level(), .01f * .15f + .06f * M(.70f * .15f));

    // no floor: a source beyond one screen fades out, also when visible
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 320, 112, -128, 112, 128, false);
    SfxRumble_Frame(out, 0, .07f);
    Near(Level(), 0);
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, -272, 128, 112, 128, false);
    SfxRumble_Frame(out, 0, .07f);
    Near(Level(), 0);

    // Overlapping bands add up softly; the stronger sound sets the frequency.
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_WING, 127, 128, 112, 128, 112, 128, true);
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, -128, 112, 128, 112, 128, false);
    SfxRumble_Frame(out, 0, .07f);
    Near(out[0].amp_low, .07f * M(Soft(.12f, .70f * .15f)));
    assert(out[0].freq_low == 100);

    // An enemy sound at 0 px is never stronger than the own same sound.
    const unsigned ids[] = {ID_SWING, ID_HIT, ID_CLANG, ID_EXPLODE_BIG,
                            ID_PICKUP, ID_WING};
    for (int i = 0; i < 6; i++) {
        SfxRumble_Clear();
        SfxRumble_OnPlay(ids[i], 127, 128, 112, 128, 112, 128, true);
        SfxRumble_Frame(out, .01f, .07f);
        const float own = Level();
        SfxRumble_Clear();
        SfxRumble_OnPlay(ids[i], 127, 128, 112, 128, 112, 128, false);
        SfxRumble_Frame(out, .01f, .07f);
        assert(Level() <= own + 1e-6f);
    }

    // The own swing still plays in the gap after a near enemy swing.
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, false);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f * .5f));
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, true);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f));
}

// The owner's case (LIB room 9): a skull knock to the right of the player.
static void TestSkullPan(void) {
    enum { ID_SKULL = 0x6A5 }; // SFX_SKULL_KNOCK_A: a small bounce
    assert(SfxRumble_ClassOf(ID_SKULL) == SFX_RUMBLE_BREAK_SMALL);

    // centred: both motors equal
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SKULL, 127, 128, 112, 128, 112, 0, false);
    SfxRumble_Frame(out, 0, 1);
    assert(out[0].amp_high > 0);
    Near(out[0].amp_high, out[1].amp_high);

    // the key-on volumes decide the pan: right twice as loud gives the
    // left motor a quarter of the level (square law), hard right gives 0
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SKULL, 127, 128, 112, 128, 112, 0, false);
    SfxRumble_OnKeyOn(ID_SKULL, 0, 40, 80);
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_high, M(.35f));
    Near(out[0].amp_high, M(.35f) * .25f);
    SfxRumble_OnKeyOn(ID_SKULL, 0, 0, 80);
    SfxRumble_Frame(out, 0, 1);
    assert(out[1].amp_high > 0);
    Near(out[0].amp_high, 0);

    // moving right: the right motor fades with distance, the left one
    // fades faster (pan), both reach 0 off screen
    float last[2] = {1, 1};
    for (int x = 128 + 32; x <= 128 + 384; x += 32) {
        SfxRumble_Clear();
        SfxRumble_OnPlay(ID_SKULL, 127, x, 112, 128, 112, 0, false);
        SfxRumble_Frame(out, 0, 1);
        assert((out[1].amp_high <= last[1] &&
                out[0].amp_high < out[1].amp_high) ||
               out[1].amp_high == 0);
        assert(out[0].amp_high < last[0] || out[0].amp_high == 0);
        assert(out[0].amp_high / out[1].amp_high <= last[0] / last[1] ||
               out[1].amp_high == 0); // the left share falls too
        last[0] = out[0].amp_high;
        last[1] = out[1].amp_high;
    }
    Near(last[0], 0);
    Near(last[1], 0);

    // a small knock is much weaker than a big explosion at the same spot
    // (it was 0.77 of it with the old linear map and CLANG row)
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SKULL, 127, 160, 112, 128, 112, 0, false);
    SfxRumble_Frame(out, 0, .07f);
    const float knock = Level();
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 160, 112, 128, 112, 0, false);
    SfxRumble_Frame(out, 0, .07f);
    assert(knock < Level() * .4f);

    // the default ini (min 1 %, max 7 %): a small own sound still rumbles,
    // a skull 100 px right pans (left a quarter of right), off screen is 0
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, true);
    SfxRumble_Frame(out, .01f, .07f);
    assert(Level() >= .01f);
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SKULL, 127, 228, 112, 128, 112, 0, false);
    SfxRumble_Frame(out, .01f, .07f);
    assert(out[1].amp_high > 0 && out[0].amp_high > 0);
    Near(out[0].amp_high, out[1].amp_high * Sq(64 / 128.0f));
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SKULL, 127, 528, 112, 128, 112, 0, false);
    SfxRumble_Frame(out, .01f, .07f);
    Near(Level(), 0);
}

// The player's own sounds pan by the player's screen X (strong stereo pan
// law), not by the source or the key-on volumes. Other sounds are unchanged.
// The game passes the player's X as the source of own sounds; here the
// source differs to show that playerX sets the side.
static void TestOwnScreenPan(void) {
    const SfxRumbleOwner OWN = SFX_RUMBLE_OWN;
    // player at the left edge
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 255, 112, 0, 112, 0, OWN);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f));
    Near(out[1].amp_high, M(.22f) * Sq(45 / 128.0f));

    // centre: equal; a hard-panned key-on (a PS1 hand pan) does not move it
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 0, 112, 128, 112, 0, OWN);
    SfxRumble_OnKeyOn(ID_SWING, 0, 127, 0);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f));
    Near(out[1].amp_high, M(.22f));

    // right edge, also with a 16:9 margin (edge at 256 + 64)
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 255, 112, 0, OWN);
    SfxRumble_OnKeyOn(ID_SWING, 0, 127, 0);
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_high, M(.22f));
    Near(out[0].amp_high, M(.22f) * Sq(46 / 128.0f));
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 320, 112, 64, OWN);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f) * Sq(45 / 128.0f));

    // an enemy sound at the same spot: the key-on pan still wins
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, SFX_RUMBLE_OTHER);
    SfxRumble_OnKeyOn(ID_SWING, 0, 127, 0);
    SfxRumble_Frame(out, 0, 1);
    assert(out[0].amp_high > 0);
    Near(out[1].amp_high, 0);

    // a sound with no source (centre), player at the left edge: centred,
    // full strength, and its key-on pan still moves it
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 0, 112, 0, SFX_RUMBLE_NEAR);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f));
    Near(out[1].amp_high, M(.22f));
    SfxRumble_OnKeyOn(ID_SWING, 0, 127, 0);
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_high, 0);
}

// a fake SPU: ENVX and the squared channel volume registers per voice
static int s_Env[24], s_VolL[24], s_VolR[24];
static void ReadVoice(int voice, int* env, int* volL, int* volR) {
    *env = s_Env[voice];
    *volL = s_VolL[voice];
    *volR = s_VolR[voice];
}

// The rumble follows the voices of its sound each frame.
static void TestFollowVoice(void) {
    SfxRumble_SetVoiceRead(ReadVoice);

    // no key-on (a Saturn sound, a dropped one): the class envelope
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 128, 112, 128, 112, 0, true);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.35f));

    // a decaying envelope: the rumble decays with it; the voice stops: the
    // rumble ends in the same frame (EXPLODE_BIG holds 8 frames)
    SfxRumble_Clear();
    SfxRumble_OnPlay(
        ID_EXPLODE_BIG, 127, 128, 112, 128, 112, 0, SFX_RUMBLE_OWN);
    SfxRumble_OnKeyOn(ID_EXPLODE_BIG, 5, 100, 100);
    s_Env[5] = 0x7FFF; // still the old sound: the key-on frame is skipped
    s_VolL[5] = s_VolR[5] = 0x3000;
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.70f));
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.70f));
    s_Env[5] = 0x4000;
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.70f * 0x4000 / 0x7FFF));
    Near(out[1].amp_low, out[0].amp_low); // own: the screen pan stays
    s_Env[5] = 0x2000;
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.70f * 0x2000 / 0x7FFF));
    s_Env[5] = 0;
    SfxRumble_Frame(out, 0, 1);
    Near(Level(), 0);

    // a long enemy sound at the player: after hold + decay (25 frames) it
    // stays at its tail (0.3) while the voice plays; the live channel
    // volumes pan it (squared registers: the plain ratio)
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 112, 128, 112, 0, false);
    SfxRumble_OnKeyOn(ID_EXPLODE_BIG, 7, 100, 100);
    s_Env[7] = 0x7FFF;
    s_VolL[7] = s_VolR[7] = 0x3FFF;
    for (int i = 0; i < 40; i++) {
        SfxRumble_Frame(out, 0, 1);
    }
    Near(out[0].amp_low, M(.70f * .30f));
    Near(out[1].amp_low, out[0].amp_low);
    s_VolR[7] = 0x1000;
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.70f * .30f));
    Near(out[1].amp_low, out[0].amp_low * 0x1000 / 0x3FFF);
    s_VolL[7] = 0x1000;
    s_VolR[7] = 0x3FFF;
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_low, M(.70f * .30f));
    Near(out[0].amp_low, out[1].amp_low * 0x1000 / 0x3FFF);
    // the game lowers its volume: the rumble follows
    s_VolL[7] = 0x0800;
    s_VolR[7] = 0x2000;
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_low, M(.70f * .30f * 0x2000 / 0x3FFF));
    // key-off: the release fades it, silence ends it at once
    s_Env[7] = 0x2000;
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_low, M(.70f * .30f * 0x2000 / 0x3FFF * 0x2000 / 0x7FFF));
    s_Env[7] = 0;
    SfxRumble_Frame(out, 0, 1);
    Near(Level(), 0);
    s_Env[7] = 0x7FFF; // the slot is gone, it does not come back
    SfxRumble_Frame(out, 0, 1);
    Near(Level(), 0);

    // another sound takes the voice of a long one: its rumble ends
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 112, 128, 112, 0, false);
    SfxRumble_OnKeyOn(ID_EXPLODE_BIG, 7, 100, 100);
    for (int i = 0; i < 40; i++) {
        SfxRumble_Frame(out, 0, 1);
    }
    assert(Level() > 0);
    SfxRumble_OnKeyOn(ID_HIT, 7, 100, 100);
    SfxRumble_Frame(out, 0, 1);
    Near(Level(), 0);

    // a short class (no tail) ends with its decay even if the voice plays
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 128, 112, 128, 112, 0, true);
    SfxRumble_OnKeyOn(ID_HIT, 7, 100, 100);
    for (int i = 0; i < 7; i++) {
        SfxRumble_Frame(out, 0, 1);
    }
    Near(Level(), 0);

    SfxRumble_SetVoiceRead(NULL);
    SfxRumble_Clear();
}

int main(void) {
    unsigned counts[SFX_RUMBLE_CLASSES] = {0};

    assert(SfxRumble_ClassOf(0x60C) == SFX_RUMBLE_SWING);
    assert(SfxRumble_ClassOf(0x678) == SFX_RUMBLE_HIT);
    assert(SfxRumble_ClassOf(0x705) == SFX_RUMBLE_HIT);
    assert(SfxRumble_ClassOf(0x634) == SFX_RUMBLE_BREAK_SMALL);
    assert(SfxRumble_ClassOf(0x655) == SFX_RUMBLE_EXPLODE_BIG);
    assert(SfxRumble_ClassOf(0x647) == SFX_RUMBLE_STOMP_HARD);
    assert(SfxRumble_ClassOf(0x642) == SFX_RUMBLE_DOOR);
    assert(SfxRumble_ClassOf(0x67A) == SFX_RUMBLE_PICKUP);
    assert(SfxRumble_ClassOf(0x687) == SFX_RUMBLE_LEVEL_UP);
    assert(SfxRumble_ClassOf(0x70B) == SFX_RUMBLE_BOSS_HURT);
    assert(SfxRumble_ClassOf(0x633) == SFX_RUMBLE_NONE);
    assert(SfxRumble_ClassOf(0x6E7) == SFX_RUMBLE_NONE);
    assert(SfxRumble_ClassOf(0x797) == SFX_RUMBLE_NONE);
    assert(SfxRumble_ClassOf(0x30F) == SFX_RUMBLE_NONE);

    assert(SfxRumble_ClassOf(0x67E) == SFX_RUMBLE_BREAK_SMALL);
    assert(SfxRumble_ClassOf(0x69B) == SFX_RUMBLE_WING);
    assert(SfxRumble_ClassOf(0x6E3) == SFX_RUMBLE_EXPLODE_SMALL);
    assert(SfxRumble_ClassOf(0x8F7) == SfxRumble_ClassOf(0x653));
    assert(SfxRumble_ClassOf(0x8FE) == SFX_RUMBLE_SWING);
    assert(SfxRumble_ClassOf(0x8F6) == SFX_RUMBLE_NONE);
    assert(SfxRumble_ClassOf(0x916) == SFX_RUMBLE_NONE);
    assert(SfxRumble_ClassOf(0x917) == SFX_RUMBLE_NONE);
    assert(SfxRumble_ClassOf(UINT_MAX) == SFX_RUMBLE_NONE);

    for (unsigned id = 0x600; id <= 0x916; id++) {
        SfxRumbleClass cls = SfxRumble_ClassOf(id);
        assert((unsigned)cls < sizeof(counts) / sizeof(counts[0]));
        counts[cls]++;
    }
    for (unsigned cls = 0; cls < sizeof(counts) / sizeof(counts[0]); cls++) {
        printf(
            "%s%s=%u", cls ? " " : "", SfxRumble_ClassName(cls), counts[cls]);
    }
    puts("");
    TestEngine();
    TestMappedDistance();
    TestSkullPan();
    TestOwnScreenPan();
    TestFollowVoice();
    return 0;
}
