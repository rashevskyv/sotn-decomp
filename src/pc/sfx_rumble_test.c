// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sfx_rumble.h"
#undef NDEBUG
#include <assert.h>
#include <limits.h>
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
        Near(out[0].amp_high, swing[i]);
        Near(out[1].amp_high, swing[i]);
        assert(out[0].freq_high == 320);
        if (i == 2) { // inside the 80 ms (5 frame) gap: dropped
            SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, true);
        }
    }
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, true); // after the gap: plays
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, .22f);

    // a far enemy swish does not block the own swing of the next frame: in
    // the gap a stronger one replaces it; a weaker one in the gap is dropped
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 378, 112, 128, 112, 0, false);
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_high, .22f * .075f);
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, true);
    SfxRumble_OnPlay(ID_SWING, 127, -122, 112, 128, 112, 0, false);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, .22f);
    Near(out[1].amp_high, .22f);

    // max, not sum: HIT .35/.40 with CLANG .10/.50 gives .35/.50, each band
    // with the frequency of its winner
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 128, 112, 128, 112, 0, true);
    SfxRumble_OnPlay(ID_CLANG, 127, 128, 112, 128, 112, 0, true);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, .35f);
    Near(out[0].amp_high, .50f);
    assert(out[0].freq_low == 160 && out[0].freq_high == 400);

    // an enemy hit 128 px to the left: distance 0.5; the left Joy-Con full,
    // the right one at the stereo edge gain (45 / 128)
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 0, 112, 128, 112, 0, false);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, .35f * .5f);
    Near(out[0].amp_high, .40f * .5f);
    Near(out[1].amp_low, .35f * .5f * 45 / 128);
    Near(out[1].amp_high, .40f * .5f * 45 / 128);

    // an enemy swing 64 px to the right: enemy factor 0.5, distance 0.75
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 192, 112, 128, 112, 0, false);
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_high, .22f * .375f);
    Near(out[0].amp_high, .22f * .375f * 87 / 128);

    // The sound is to the left of the player but on the right half of the
    // wide screen. The player affects attenuation only.
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 180, 112, 240, 112, 64, false);
    SfxRumble_Frame(out, 0, 1);
    assert(out[1].amp_high > out[0].amp_high && out[0].amp_high > 0);
    Near(out[1].amp_high, .40f * (1 - 60.0f / 256));

    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 127, 128, 112, 224, 112, 64, false);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, .40f * (1 - 96.0f / 256));
    Near(out[1].amp_high, out[0].amp_high);

    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 129, 112, 129, 112, 64, true);
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_high, .22f);
    Near(out[0].amp_high, .22f * 127 / 128);

    // Own sounds follow both wide edges, keeping a far motor off screen.
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 320, 112, 320, 112, 64, true);
    SfxRumble_Frame(out, 0, 1);
    Near(out[1].amp_high, .22f);
    Near(out[0].amp_high, .22f * 45 / 128);

    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, -100, 112, -100, 112, 64, true);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, .22f);
    Near(out[1].amp_high, .22f * .30f);

    // the quieter of volume and distance counts; off screen is silent
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 64, 128, 112, 128, 112, 0, true);
    SfxRumble_OnPlay(ID_CLANG, 127, 628, 112, 128, 112, 0, false);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, .35f * 64 / 127);
    Near(out[0].amp_high, .40f * 64 / 127);

    // 4 slots: a low priority sound does not push out busy ones, a higher
    // one replaces the lowest (BREAK_SMALL, prio 3)
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_HIT, 13, 128, 112, 128, 112, 0, true);
    SfxRumble_OnPlay(ID_CLANG, 13, 128, 112, 128, 112, 0, true);
    SfxRumble_OnPlay(ID_BREAK, 13, 128, 112, 128, 112, 0, true);
    SfxRumble_OnPlay(ID_BOSS_HURT, 13, 128, 112, 128, 112, 0, true);
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, true); // prio 2: dropped
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, .50f * 13 / 127);
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 112, 128, 112, 0, true); // prio 7
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, .70f);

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
    Near(out[0].amp_low, .80f);
    Near(out[1].amp_high, .60f);
    for (int i = 1; i < 15; i++) {
        SfxRumble_OnPlay(ID_HIT, 127, 128, 112, 128, 112, 0, true);
        SfxRumble_Frame(out, 0, 1);
    }
    Near(Level(), 0);
    SfxRumble_OnPlay(ID_HIT, 127, 128, 112, 128, 112, 0, true);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, .35f);

    // note re-pulse (EXPLODE_BIG): hold 8 frames, decay 17; a key-on in the
    // first 50 ms does nothing, a later one starts the envelope again
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 112, 128, 112, 0, true);
    SfxRumble_OnNote(ID_EXPLODE_BIG);
    for (int i = 0; i < 12; i++) {
        SfxRumble_Frame(out, 0, 1);
    }
    assert(out[0].amp_low < .70f);
    SfxRumble_OnNote(ID_HIT); // not a sequenced class
    SfxRumble_OnNote(ID_EXPLODE_BIG);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_low, .70f);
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
    Near(near, .01f + .06f * .70f);

    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 16, -112, 16, 128, false);
    SfxRumble_Frame(out, .01f, .07f);
    const float horizontal = Level();
    assert(horizontal >= .01f && horizontal < near / 3);

    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 16, 128, 256, 128, false);
    SfxRumble_Frame(out, .01f, .07f);
    Near(Level(), horizontal);

    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 16, -16, 208, 128, false);
    SfxRumble_Frame(out, .01f, .07f);
    Near(Level(), horizontal);

    // A visible source beyond one screen still has a floor in a wide view.
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_SWING, 127, 320, 112, -128, 112, 128, false);
    SfxRumble_Frame(out, .01f, .07f);
    Near(out[1].amp_high, .01f);
    assert(out[1].amp_high > out[0].amp_high);

    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, 16, -256, 16, 128, false);
    SfxRumble_Frame(out, .01f, .07f);
    assert(Level() >= .01f);
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, 128, -272, 128, 112, 128, false);
    SfxRumble_Frame(out, .01f, .07f);
    Near(Level(), 0);

    // Compare overlapping bands in motor units after their distance mapping.
    SfxRumble_Clear();
    SfxRumble_OnPlay(ID_WING, 127, 128, 112, 128, 112, 128, true);
    SfxRumble_OnPlay(ID_EXPLODE_BIG, 127, -128, 112, 128, 112, 128, false);
    SfxRumble_Frame(out, .01f, .07f);
    Near(out[0].amp_low, .01f + .06f * .12f);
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
    Near(out[0].amp_high, .22f * .5f);
    SfxRumble_OnPlay(ID_SWING, 127, 128, 112, 128, 112, 0, true);
    SfxRumble_Frame(out, 0, 1);
    Near(out[0].amp_high, .22f);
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
    return 0;
}
