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
    return 0;
}
