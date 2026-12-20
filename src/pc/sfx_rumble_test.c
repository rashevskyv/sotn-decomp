// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sfx_rumble.h"
#include "sound_settings.h"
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
    ID_FIRE = 0x660,
    ID_PICKUP = 0x67A,
    ID_WING = 0x69B,
    ID_LEVEL_UP = 0x687,
    ID_BOSS_HURT = 0x70B,
    ID_BOSS_BIG = 0x709,
};

static const SfxRumbleOwner OTHER = SFX_RUMBLE_OTHER;
static const SfxRumbleOwner NEAR = SFX_RUMBLE_NEAR;
static const SfxRumbleOwner OWN = SFX_RUMBLE_OWN;

static HapticValue out[2];

static void Near(float actual, float expected) {
    assert(actual > expected - 0.001f && actual < expected + 0.001f);
}

// for motor values at the default min 1 %, max 7 %
static void Close(float actual, float expected) {
    assert(actual > expected - 0.00002f && actual < expected + 0.00002f);
}

// GAMMA of sfx_rumble.c: a level 0..1 to the motor at min 0, max 1
static float M(float level) { return powf(level, 1.5f); }
// the square pan law: a channel volume share to its motor share
static float Sq(float share) { return share * share; }
// two overlapping sounds: the soft sum of sfx_rumble.c (max 1)
static float Soft(float a, float b) { return a + b - a * b; }
// the distance curve of sfx_rumble.c (rumble_distance 100)
static float W(float d, float reach) {
    d = d > 24 ? d - 24 : 0;
    const float x = d / (192 * reach);
    return x < 1 ? (1 - x) * (1 - x) : 0;
}
// the far motor share of a source dx pixels to the side of the player
static float FarShare(int dx, int wideX) {
    const int pan = SoundPan_FromScreenX(SFX_SCREEN_CENTRE_X + dx, wideX);
    return pan ? Sq(SoundPan_FarGain(pan) / (float)SFX_PAN_UNITY) : 1;
}

static float Level(void) {
    float level = 0;
    for (int m = 0; m < 2; m++) {
        level = out[m].amp_low > level ? out[m].amp_low : level;
        level = out[m].amp_high > level ? out[m].amp_high : level;
    }
    return level;
}

// one sound alone, the louder motor at the default min 1 %, max 7 %
static float One(unsigned id, int sourceX, int sourceY, int playerX,
                 int playerY, SfxRumbleOwner owner) {
    SfxRumble_Clear();
    SfxRumble_OnPlay(id, 127, sourceX, sourceY, playerX, playerY, 0, owner);
    SfxRumble_Frame(out, .01f, .07f);
    return Level();
}

// The engine: class -> band mix, distance and side, slots, caps, hurt mask,
// note re-pulse. The numbers follow the tuning table in sfx_rumble.c.
static void TestEngine(void) {
    assert(SfxRumble_ClassOf(ID_CLANG) == SFX_RUMBLE_CLANG);
    assert(SfxRumble_ClassOf(ID_BREAK) == SFX_RUMBLE_BREAK_SMALL);

    // distance curve: full to 24 px, (1 - x)^2 to 0 at 24 + 192 x reach;
    // the height counts half
    const SfxRumbleClass HIT = SFX_RUMBLE_HIT, BIG = SFX_RUMBLE_EXPLODE_BIG;
    Near(SfxRumble_DistanceGain(0, 0, HIT), 1.0f);
    Near(SfxRumble_DistanceGain(24, 0, HIT), 1.0f);
    Near(SfxRumble_DistanceGain(64, 0, HIT), .6267f);
    Near(SfxRumble_DistanceGain(-64, 0, HIT), .6267f);
    Near(SfxRumble_DistanceGain(0, 128, HIT), .6267f);
    Near(SfxRumble_DistanceGain(96, 0, HIT), .3906f);
    Near(SfxRumble_DistanceGain(216, 0, HIT), 0.0f);
    Near(SfxRumble_DistanceGain(128, 0, BIG), .5317f);
    Near(SfxRumble_DistanceGain(408, 0, BIG), 0.0f);
    Near(SfxRumble_DistanceGain(-1000, 0, BIG), 0.0f);

    // own sword swing: high band only, both sides; hold 2 frames, decay 3
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, OWN);
    const float swing[] = {1, 1, 1, 2.0f / 3, 1.0f / 3, 0};
    for (int i = 0; i < 6; i++) {
        SfxRumble_Frame(out, 0, 1);
        Near(out[0].amp_low, 0);
        Near(out[0].amp_high, M(.22f) * swing[i]);
        Near(out[1].amp_high, M(.22f) * swing[i]);
        assert(out[0].freq_high == 320);
        if (i == 2) { // inside the 80 ms (5 frame) gap: dropped
            SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, OWN);
        }
    }
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, OWN); // plays
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f));

    // a far enemy swish does not block the own swing of the next frame: in
    // the gap a stronger one replaces it; a weaker one in the gap is dropped
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 278, 112, 128, 112, 0, OTHER);
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_high, M(.11f) * W(150, 1));
    assert(out[1].amp_high > 0);
    Near(out[0].amp_high, 0); // hard right of the player: left silent
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, OWN);
    SfxRumble_OnPlay(ID_SWING, 127, 78, 112, 128, 112, 0, OTHER);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f));
    Near(out[1].amp_high, M(.22f));

    // a soft sum: HIT .35/.40 with CLANG .10/.50, each band with the
    // frequency of its strongest sound
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 128, 112, 128, 112, 0, OWN);
    SfxRumble_OnPlay(ID_CLANG, 127, 128, 112, 128, 112, 0, OWN);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, Soft(M(.35f), M(.10f)));
    Near(out[0].amp_high, Soft(M(.40f), M(.50f)));
    assert(out[0].freq_low == 160 && out[0].freq_high == 400);

    // an enemy hit 128 px to the left of the player: the left Joy-Con
    // full, the right one at the stereo edge gain (45 / 128), squared
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 0, 112, 128, 112, 0, OTHER);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.35f) * W(128, 1));
    Near(out[0].amp_high, M(.40f) * W(128, 1));
    Near(out[1].amp_low, M(.35f) * W(128, 1) * Sq(45 / 128.0f));
    Near(out[1].amp_high, M(.40f) * W(128, 1) * Sq(45 / 128.0f));

    // an enemy swing 64 px to the right: enemy factor 0.5
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 192, 112, 128, 112, 0, OTHER);
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_high, M(.11f) * W(64, 1));
    Near(out[0].amp_high, M(.11f) * W(64, 1) * Sq(87 / 128.0f));

    // The side is the side of the player: a sound left of the player on
    // the right half of the wide screen rumbles left.
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 180, 112, 240, 112, 64, OTHER);
    SfxRumble_Frame(out, 0, 1);
    assert(out[0].amp_high > out[1].amp_high && out[1].amp_high > 0);
    Near(out[0].amp_high, M(.40f) * W(60, 1));
    Near(out[1].amp_high, out[0].amp_high * FarShare(-60, 64));

    // a pan the sound rounds to 0 is a centred rumble
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 129, 112, 129, 112, 64, OWN);
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_high, M(.22f));
    Near(out[0].amp_high, M(.22f));

    // Own sounds follow both wide edges (own law, depth 50, OWN_PAN_POWER
    // 1): the far motor 91/128 at the edge and beyond it, never 0.
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 320, 112, 320, 112, 64, OWN);
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_high, M(.22f));
    Near(out[0].amp_high, M(.22f) * 91 / 128.0f);

    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, -100, 112, -100, 112, 64, OWN);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f));
    Near(out[1].amp_high, M(.22f) * 91 / 128.0f);

    // the volume scales the strength; off screen is silent
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 64, 128, 112, 128, 112, 0, OWN);
    SfxRumble_OnPlay(ID_CLANG, 127, 628, 112, 128, 112, 0, OTHER);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.35f * 64 / 127));
    Near(out[0].amp_high, M(.40f * 64 / 127));

    // 4 slots: a low priority sound does not push out busy ones, a higher
    // one replaces the lowest (BREAK_SMALL, prio 3)
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 13, 128, 112, 128, 112, 0, OWN);
    SfxRumble_OnPlay(ID_CLANG, 13, 128, 112, 128, 112, 0, OWN);
    SfxRumble_OnPlay(ID_BREAK, 13, 128, 112, 128, 112, 0, OWN);
    SfxRumble_OnPlay(ID_BOSS_HURT, 13, 128, 112, 128, 112, 0, OWN);
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, OWN); // prio 2
    SfxRumble_Frame(out, 0, 1);
    const float g = 13 / 127.0f;
    Near(out[0].amp_high, Soft(Soft(M(.40f * g), M(.50f * g)),
                               Soft(M(.35f * g), M(.35f * g))));
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 112, 128, 112, 0, OWN);
    SfxRumble_Frame(out, 0, 1);
    assert(out[0].amp_low > M(.70f) && out[0].amp_low < M(.80f));

    // the 2 s mean cap (on the level before GAMMA, 0.30): a boss roaring
    // without end is held well under its first strength, and no value ever
    // goes over max
    SfxRumble_Clear();
    for (int i = 0; i < 360; i++) {
        SfxRumble_OnPlay(ID_BOSS_BIG, 127, 128, 112, 128, 112, 0, OWN);
        SfxRumble_OnPlay(ID_LEVEL_UP, 127, 128, 112, 128, 112, 0, OWN);
        SfxRumble_Frame(out, 0, .5f);
        assert(Level() <= .5f);
    }
    assert(Level() > .05f && Level() < .5f * Soft(M(.65f), M(.40f)) * .6f);

    // player hit: PLAYER_HURT (.80/.60) on both sides, other SFX muted for
    // 250 ms (15 frames)
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_PICKUP, 127, 128, 112, 128, 112, 0, OWN);
    SfxRumble_OnHurt();
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.80f));
    Near(out[1].amp_high, M(.60f));
    for (int i = 1; i < 15; i++) {
        SfxRumble_OnPlay(ID_HIT, 127, 128, 112, 128, 112, 0, OWN);
        SfxRumble_Frame(out, 0, 1);
    }
    Near(Level(), 0);
    SfxRumble_OnPlay(ID_HIT, 127, 128, 112, 128, 112, 0, OWN);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.35f));

    // note re-pulse (EXPLODE_BIG): hold 8 frames, decay 17; a key-on in the
    // first 50 ms does nothing, a later one starts the envelope again
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 112, 128, 112, 0, OWN);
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

// a fake SPU: ENVX and the squared channel volume registers per voice
static int s_Env[24], s_VolL[24], s_VolR[24];
static void ReadVoice(int voice, int* env, int* volL, int* volR) {
    *env = s_Env[voice];
    *volL = s_VolL[voice];
    *volR = s_VolR[voice];
}

// The default ini (min 1 %, max 7 %), player at (128, 112), the source at
// the same height: the louder motor by distance.
static void TestMappedDistance(void) {
    const float hit = .01f + .06f * M(.40f), big = .01f + .06f * M(.70f);
    Close(hit, .02518f);
    Close(big, .04514f);
    Close(One(ID_HIT, 128, 112, 128, 112, OTHER), .02518f);
    Close(One(ID_HIT, 152, 112, 128, 112, OTHER), .02518f);
    Close(One(ID_HIT, 192, 112, 128, 112, OTHER), .02518f * .6267f);
    Close(One(ID_HIT, 192, 112, 128, 112, OTHER), .01578f);
    Close(One(ID_HIT, 224, 112, 128, 112, OTHER), .00984f);
    Near(One(ID_HIT, 344, 112, 128, 112, OTHER), 0);
    assert(One(ID_HIT, 344, 112, 128, 112, OTHER) == 0);
    assert(One(ID_HIT, 128 - 300, 112, 128, 112, OTHER) == 0);
    Close(One(ID_EXPLODE_BIG, 256, 112, 128, 112, OTHER), .02400f);
    assert(One(ID_EXPLODE_BIG, 536, 112, 128, 112, OTHER) == 0);
    // 128 px above counts as 64 px to the side
    Close(One(ID_HIT, 128, -16, 128, 112, OTHER), .01578f);
    // own sounds and sounds with no source: no distance
    Close(One(ID_SWING, 128, 112, 128, 112, OWN), .01619f);
    Close(One(ID_SWING, 600, 112, 128, 112, OWN), .01619f);
    Close(One(ID_SWING, 128, 112, 300, 112, OWN), .01619f);
    Close(One(ID_HIT, 128, 112, 0, 112, NEAR), .02518f);
    // rumble_distance: 0 = no fade, 200 = twice as fast
    SfxRumble_SetDistance(0);
    Close(One(ID_HIT, 428, 112, 128, 112, OTHER), .02518f);
    SfxRumble_SetDistance(200);
    const float fast = One(ID_HIT, 200, 112, 128, 112, OTHER);
    SfxRumble_SetDistance(100);
    Close(fast, One(ID_HIT, 248, 112, 128, 112, OTHER));
    Close(fast, .00630f);

    // never rises with the distance, reaches 0
    float last = 1;
    for (int d = 0; d <= 256; d += 8) {
        const float now = One(ID_HIT, 128 + d, 112, 128, 112, OTHER);
        assert(now <= last + 1e-7f);
        last = now;
    }
    assert(last == 0);

    // min 0: the curve alone
    Near(One(ID_EXPLODE_BIG, 128, 16, 128, 16, OTHER), big);
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 16, -112, 16, 128, OTHER);
    SfxRumble_Frame(out, 0, .07f);
    Near(Level(), .07f * M(.70f) * W(240, 2));

    // Overlapping bands add up softly in units of max; the stronger sound
    // sets the frequency (here the boom: .59 x .16 over the wing's .04)
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_WING, 127, 128, 112, 128, 112, 128, OWN);
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, -128, 112, 128, 112, 128, OTHER);
    SfxRumble_Frame(out, 0, .07f);
    Near(out[0].amp_low, .07f * Soft(M(.12f), M(.70f) * W(256, 2)));
    assert(out[0].freq_low == 110);

    // An enemy sound at 0 px is never stronger than the own same sound.
    const unsigned ids[] = {ID_SWING, ID_HIT, ID_CLANG, ID_EXPLODE_BIG,
                            ID_PICKUP, ID_WING};
    for (int i = 0; i < 6; i++) {
        const float own = One(ids[i], 128, 112, 128, 112, OWN);
        assert(One(ids[i], 128, 112, 128, 112, OTHER) <= own + 1e-6f);
    }

    // The own swing still plays in the gap after a near enemy swing.
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, OTHER);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f * .5f));
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, OWN);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f));

    // A long sound follows the distance: FIRE at the player reaches its
    // tail (.5) while its voice plays; the player walks 64 px away.
    SfxRumble_SetVoiceRead(ReadVoice);
    SfxRumble_Clear();
    SfxRumble_SetListener(1000, 500);
    SfxRumble_OnPlay(ID_FIRE, 127, 128, 112, 128, 112, 0, OTHER);
    SfxRumble_OnKeyOn(ID_FIRE, 3, 100, 100);
    s_Env[3] = 0x7FFF;
    s_VolL[3] = s_VolR[3] = 0x3FFF;
    for (int i = 0; i < 20; i++) {
        SfxRumble_Frame(out, .01f, .07f);
    }
    const float tail = (.01f + .06f * M(.25f)) * .5f;
    Close(Level(), tail);
    SfxRumble_SetListener(1064, 500);
    SfxRumble_Frame(out, .01f, .07f);
    Close(Level(), tail * .6267f);
    assert(out[0].amp_low > out[1].amp_low); // the fire is left now
    // a new play of the id (a new rumble) also moves the tail of the old
    // one to the new spot: both at full distance gain, summed softly
    SfxRumble_OnPlay(ID_FIRE, 127, 128, 112, 128, 112, 0, OTHER);
    SfxRumble_Frame(out, .01f, .07f);
    const float fire = .01f + .06f * M(.25f);
    Close(Level(), .07f * (1 - (1 - fire / .07f) * (1 - tail / .07f)));
    Near(out[0].amp_low, out[1].amp_low);
    s_Env[3] = 0;
    SfxRumble_SetVoiceRead(NULL);
    SfxRumble_SetListener(0, 0);
    SfxRumble_Clear();
}

// The owner's case (LIB room 9): a skull knock to the right of the player.
static void TestSkullPan(void) {
    enum { ID_SKULL = 0x6A5 }; // SFX_SKULL_KNOCK_A: a small bounce
    assert(SfxRumble_ClassOf(ID_SKULL) == SFX_RUMBLE_BREAK_SMALL);

    // at the player: both motors equal; the key-on volumes of a sound with
    // a source do not move it
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SKULL, 127, 128, 112, 128, 112, 0, OTHER);
    SfxRumble_OnKeyOn(ID_SKULL, 0, 0, 80);
    SfxRumble_Frame(out, 0, 1);
    assert(out[0].amp_high > 0);
    Near(out[0].amp_high, out[1].amp_high);

    // moving right: the right motor fades with distance, the left one
    // fades faster (pan), both reach 0 off screen
    float last[2] = {1, 1};
    for (int x = 128 + 32; x <= 128 + 384; x += 32) {
        SfxRumble_Clear();
        SfxRumble_OnPlay(ID_SKULL, 127, x, 112, 128, 112, 0, OTHER);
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
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SKULL, 127, 160, 112, 128, 112, 0, OTHER);
    SfxRumble_Frame(out, 0, .07f);
    const float knock = Level();
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 160, 112, 128, 112, 0, OTHER);
    SfxRumble_Frame(out, 0, .07f);
    assert(knock < Level() * .4f);

    // the default ini (min 1 %, max 7 %): a small own sound still rumbles,
    // a skull 100 px right pans (left a quarter of right, under the haptic
    // floor, so the left Joy-Con is still), off screen is 0
    Close(One(ID_SWING, 128, 112, 128, 112, OWN), .01619f);
    One(ID_SKULL, 228, 112, 128, 112, OTHER);
    Close(out[1].amp_high, (.01f + .06f * M(.35f)) * W(100, 1));
    Near(out[0].amp_high, out[1].amp_high * Sq(64 / 128.0f));
    assert(out[1].amp_high > HAPTIC_FLOOR && out[0].amp_high < HAPTIC_FLOOR);
    Near(One(ID_SKULL, 528, 112, 128, 112, OTHER), 0);

    // the side is relative to the player: a source 100 px right gives the
    // same motors at any player screen X, also in the wide view
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 228, 112, 128, 112, 64, OTHER);
    SfxRumble_Frame(out, 0, 1);
    const HapticValue mid[2] = {out[0], out[1]};
    const int xs[] = {-60, 0, 64, 200, 300};
    for (int i = 0; i < 5; i++) {
        SfxRumble_Clear();
        SfxRumble_OnPlay(ID_HIT, 127, xs[i] + 100, 90, xs[i], 90, 64, OTHER);
        SfxRumble_Frame(out, 0, 1);
        Near(out[0].amp_high, mid[0].amp_high);
        Near(out[1].amp_high, mid[1].amp_high);
        Near(out[0].amp_high, out[1].amp_high * FarShare(100, 64));
    }
    // the player at screen x 64 and the source there: centred
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 64, 112, 64, 112, 0, OTHER);
    SfxRumble_Frame(out, 0, 1);
    assert(out[0].amp_high > 0);
    Near(out[0].amp_high, out[1].amp_high);
    // hard right (9/8 of the half width): the left motor 0
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 128 + 144, 112, 128, 112, 0, OTHER);
    SfxRumble_Frame(out, 0, 1);
    assert(out[1].amp_high > 0 && out[0].amp_high == 0);
}

// The player's own sounds pan by the player's screen X (the own law of the
// sound, own_pan_depth 50, OWN_PAN_POWER 1), not by the source or the
// key-on volumes. The game passes the player's X as the source of own
// sounds; here the source differs to show that playerX sets the side.
static void TestOwnScreenPan(void) {
    // player at the left edge
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 255, 112, 0, 112, 0, OWN);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f));
    Near(out[1].amp_high, M(.22f) * 91 / 128.0f);

    // the wide view (85 px margin): at screen x 64, 32 and 0 the far motor
    // keeps 91, 88 and 83 %
    const int xs[] = {64, 32, 0};
    const float far[] = {.914f, .875f, .828f};
    for (int i = 0; i < 3; i++) {
        SfxRumble_Clear();
        SfxRumble_OnPlay(ID_SWING, 127, xs[i], 112, xs[i], 112, 85, OWN);
        SfxRumble_Frame(out, 0, 1);
        assert(fabsf(out[1].amp_high / out[0].amp_high - far[i]) < .01f);
    }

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
    Near(out[0].amp_high, M(.22f) * 92 / 128.0f);
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 320, 112, 64, OWN);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f) * 91 / 128.0f);

    // an enemy sound at the player: the key-on pan does not move it
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, OTHER);
    SfxRumble_OnKeyOn(ID_SWING, 0, 127, 0);
    SfxRumble_Frame(out, 0, 1);
    assert(out[0].amp_high > 0);
    Near(out[1].amp_high, out[0].amp_high);

    // a sound with no source (centre), player at the left edge: centred,
    // full strength, and its key-on pan still moves it
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 0, 112, 0, NEAR);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, M(.22f));
    Near(out[1].amp_high, M(.22f));
    SfxRumble_OnKeyOn(ID_SWING, 0, 127, 0);
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_high, 0);
}

// The rumble follows the voices of its sound each frame.
static void TestFollowVoice(void) {
    SfxRumble_SetVoiceRead(ReadVoice);

    // no key-on (a Saturn sound, a dropped one): the class envelope
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 128, 112, 128, 112, 0, OWN);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.35f));

    // a decaying envelope: the rumble decays with it; the voice stops: the
    // rumble ends in the same frame (EXPLODE_BIG holds 8 frames)
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 112, 128, 112, 0, OWN);
    SfxRumble_OnKeyOn(ID_EXPLODE_BIG, 5, 100, 100);
    s_Env[5] = 0x7FFF; // still the old sound: the key-on frame is skipped
    s_VolL[5] = s_VolR[5] = 0x3000;
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.70f));
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.70f));
    s_Env[5] = 0x4000;
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.70f) * 0x4000 / 0x7FFF);
    Near(out[1].amp_low, out[0].amp_low); // own: the screen pan stays
    s_Env[5] = 0x2000;
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.70f) * 0x2000 / 0x7FFF);
    s_Env[5] = 0;
    SfxRumble_Frame(out, 0, 1);
    Near(Level(), 0);

    // a long enemy sound at the player: after hold + decay (25 frames) it
    // stays at its tail (0.3) while the voice plays; the live channel
    // volumes do not pan it (its side is the side of the player)
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 112, 128, 112, 0, OTHER);
    SfxRumble_OnKeyOn(ID_EXPLODE_BIG, 7, 100, 100);
    s_Env[7] = 0x7FFF;
    s_VolL[7] = s_VolR[7] = 0x3FFF;
    for (int i = 0; i < 40; i++) {
        SfxRumble_Frame(out, 0, 1);
    }
    Near(out[0].amp_low, M(.70f) * .30f);
    Near(out[1].amp_low, out[0].amp_low);
    s_VolR[7] = 0x1000;
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.70f) * .30f);
    Near(out[1].amp_low, out[0].amp_low);
    // the game lowers its volume: the rumble follows
    s_VolL[7] = 0x0800;
    s_VolR[7] = 0x2000;
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_low, M(.70f) * .30f * 0x2000 / 0x3FFF);
    Near(out[0].amp_low, out[1].amp_low);
    // key-off: the release fades it, silence ends it at once
    s_Env[7] = 0x2000;
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_low, M(.70f) * .30f * 0x2000 / 0x3FFF * 0x2000 / 0x7FFF);
    s_Env[7] = 0;
    SfxRumble_Frame(out, 0, 1);
    Near(Level(), 0);
    s_Env[7] = 0x7FFF; // the slot is gone, it does not come back
    SfxRumble_Frame(out, 0, 1);
    Near(Level(), 0);

    // a long sound with no source: the live channel volumes pan it
    // (squared registers: the plain ratio)
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 112, 128, 112, 0, NEAR);
    SfxRumble_OnKeyOn(ID_EXPLODE_BIG, 7, 100, 100);
    s_VolL[7] = s_VolR[7] = 0x3FFF;
    for (int i = 0; i < 40; i++) {
        SfxRumble_Frame(out, 0, 1);
    }
    s_VolR[7] = 0x1000;
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, M(.70f) * .30f);
    Near(out[1].amp_low, out[0].amp_low * 0x1000 / 0x3FFF);
    s_VolL[7] = 0x1000;
    s_VolR[7] = 0x3FFF;
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_low, M(.70f) * .30f);
    Near(out[0].amp_low, out[1].amp_low * 0x1000 / 0x3FFF);

    // another sound takes the voice of a long one: its rumble ends
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 112, 128, 112, 0, OTHER);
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
    SfxRumble_OnPlay(ID_HIT, 127, 128, 112, 128, 112, 0, OWN);
    SfxRumble_OnKeyOn(ID_HIT, 7, 100, 100);
    for (int i = 0; i < 7; i++) {
        SfxRumble_Frame(out, 0, 1);
    }
    Near(Level(), 0);

    SfxRumble_SetVoiceRead(NULL);
    SfxRumble_Clear();
}

// rumble_texture 1, a tap train (SKULL_KNOCK_A: taps at 0, 9, 17): its taps
// do not wait for the voice level (silent between two knocks), but a sound
// cut by another one (its voice keyed on for a new sound) taps no more.
static void TestTapTrainVoice(void) {
    float at[20];
    SfxRumble_SetTexture(1);
    SfxRumble_SetVoiceRead(ReadVoice);
    for (int cut = 0; cut < 2; cut++) {
        SfxRumble_Clear();
        SfxRumble_OnPlay(0x6A5, 127, 128, 112, 128, 112, 0, OWN);
        SfxRumble_OnKeyOn(0x6A5, 4, 100, 100);
        s_VolL[4] = s_VolR[4] = 0x3000;
        for (int f = 0; f < 20; f++) {
            s_Env[4] = f < 3 ? 0x7FFF : 0; // the first knock dies out
            if (cut && f == 5) {
                SfxRumble_OnKeyOn(ID_HIT, 4, 100, 100); // another sound
            }
            SfxRumble_Frame(out, .01f, .07f);
            at[f] = Level();
        }
        assert(at[0] > 0 && at[1] == 0);
        assert((at[9] > 0 && at[17] > 0) == !cut);
    }
    SfxRumble_SetVoiceRead(NULL);
    SfxRumble_SetTexture(0);
    SfxRumble_Clear();
}

// The texture table (tools/sfx_rumble_textures.txt): a row under 10 for each
// rumble sound, 0 for the others; a Saturn stand-in takes the byte of its
// PS1 id. Rows: 1 TAP_LOW, 2 TAP_HIGH, 3 DEEP, 7 FINE (sfx_rumble.c).
// Ringing impacts are taps; ids kept off taps (TAPS in
// tools/dev/sfx_rumble_textures.py) keep their row.
static void TestTextureTable(void) {
    for (unsigned id = 0x600; id <= 0x916; id++) {
        const unsigned byte = SfxRumble_TextureOf(id);
        assert((SfxRumble_ClassOf(id) == SFX_RUMBLE_NONE) == (byte == 0));
        assert((byte & 15) < 10);
    }
    assert(SfxRumble_TextureOf(0x8F7) == SfxRumble_TextureOf(0x653));
    assert(SfxRumble_TextureOf(0x8F7) != 0);
    assert((SfxRumble_TextureOf(0x655) & 15) == 3);
    assert((SfxRumble_TextureOf(0x64B) & 15) == 1);
    assert((SfxRumble_TextureOf(0x6A9) & 15) == 2); // GOLD_PICKUP: taps
    assert((SfxRumble_TextureOf(0x60D) & 15) == 2); // METAL_CLANG_A: a tap
    assert((SfxRumble_TextureOf(0x689) & 15) == 7); // a scrape stays FINE
    assert((SfxRumble_TextureOf(0x6A5) & 15) == 2); // SKULL_KNOCK_A: taps
    assert(SfxRumble_TextureOf(0) == 0 && SfxRumble_TextureOf(0x917) == 0);
}

int main(void) {
    unsigned counts[SFX_RUMBLE_CLASSES] = {0};
    SfxRumble_SetTexture(0); // the envelope model: the steady hum

    assert(SfxRumble_ClassOf(0x60C) == SFX_RUMBLE_SWING);
    assert(SfxRumble_ClassOf(0x678) == SFX_RUMBLE_HIT);
    assert(SfxRumble_ClassOf(0x705) == SFX_RUMBLE_HIT);
    assert(SfxRumble_ClassOf(0x634) == SFX_RUMBLE_BREAK_SMALL);
    assert(SfxRumble_ClassOf(0x655) == SFX_RUMBLE_EXPLODE_BIG);
    assert(SfxRumble_ClassOf(0x660) == SFX_RUMBLE_FIRE);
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
    TestTextureTable();
    TestTapTrainVoice();
    return 0;
}
