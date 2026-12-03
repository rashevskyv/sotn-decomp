// SPDX-License-Identifier: AGPL-3.0-or-later
#include <assert.h>
#include "saturn_maria_fidelity.h"

int main(void) {
    assert(!SatMariaAttackPlaying(0, 10));
    for (unsigned attack = 0x40; attack <= 0x41; attack++) {
        assert(SatMariaAttackPlaying(attack, 10));
        assert(SatMariaAttackPlaying(attack, 1));
        assert(SatMariaAttackPlaying(attack, 0));
        assert(!SatMariaAttackPlaying(attack, -1));
    }
    assert(!SatMariaAttackPlaying(0x42, 10));

    assert(SatMariaKickUsesCrouch(1, 0, 1, 1));
    assert(SatMariaKickUsesCrouch(1, 0, 0, 1));
    assert(!SatMariaKickUsesCrouch(1, 1, 1, 1));
    assert(SatMariaKickUsesCrouch(0, 0, 1, 1));
    assert(!SatMariaKickUsesCrouch(0, 0, 0, 1));
    assert(!SatMariaKickUsesCrouch(0, 0, 1, 0));

    for (unsigned tick = 0; tick < 16; tick++) {
        assert(SatMariaMpColourIndex(tick, 0) == 15);
        assert(SatMariaMpColourIndex(tick, 1) ==
               SatMariaMpColourIndex(31 - tick, 1));
    }
    assert(SatMariaMpColourIndex(0, 1) == 14);
    assert(SatMariaMpColourIndex(15, 1) == 1);
    assert(SatMariaDisplayColour(0) == 0);
    assert(SatMariaDisplayColour(0x8000) == 0x8000);
    assert(SatMariaDisplayColour(0xFFFF) == 0xFBDE);
    assert(SatMariaDisplayColour(0xB29C) == 0xB27B);

    assert(SatMariaOwnStageMusic(0x41, 0)); // NO3
    assert(SatMariaOwnStageMusic(0x41, 0x11));
    assert(!SatMariaOwnStageMusic(0x41, 0x12)); // NO3 approach room
    assert(SatMariaOwnStageMusic(0x07, 0x12));  // NP3, any room
    assert(!SatMariaOwnStageMusic(0x27, 0));    // RNO3
    assert(!SatMariaOwnStageMusic(0x00, 0));    // NO0
    assert(!SatMariaOwnStageMusic(0x43, 0));

    // horse ride leap: 117 px high at most, on the ground after 86 frames
    {
        int32_t y = -32 << 16, vy = -0x46000, top = 0;
        int frames = 0;
        do {
            SatHorseLeapStep(&y, &vy);
            top = y < top ? y : top;
            frames++;
        } while (y < 0);
        assert(frames == 86);
        assert(top == -7688192);
    }
    assert(SatHorseFrame(SAT_HORSE_GALLOP, 0) == 9);
    assert(SatHorseFrame(SAT_HORSE_GALLOP, 19) == 13);
    assert(SatHorseFrame(SAT_HORSE_GALLOP, 20) == 9);
    assert(SatHorseFrame(SAT_HORSE_LEAP, 0) == 14);
    assert(SatHorseFrame(SAT_HORSE_LEAP, 35) == 22);
    assert(SatHorseFrame(SAT_HORSE_LEAP, 36) == 0);
    assert(SatHorseFrame(SAT_HORSE_RUN, 4) == 24);
    assert(SatHorseFrame(SAT_HORSE_RUN, 8) == 23);
    assert(SatHorseExitFrame(0) == 6 && SatHorseExitFrame(1) == 6);
    assert(SatHorseExitFrame(2) == 7 && SatHorseExitFrame(500) == 7);
    {
        unsigned n = 0, steps = 0;
        for (; steps < 64; n++) { // 192 down to 128
            steps += SatHorseDriftNow(n);
        }
        assert(n == 80);
    }
    assert(!SatHorseHoofNow(1, 0) && !SatHorseHoofNow(5, 0));
    assert(SatHorseHoofNow(2, 0) && SatHorseHoofNow(4, 64));
    assert(!SatHorseHoofNow(3, 31) && !SatHorseHoofNow(3, 33));
    return 0;
}
