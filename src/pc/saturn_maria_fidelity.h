// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SATURN_MARIA_FIDELITY_H
#define SATURN_MARIA_FIDELITY_H

#include <stdint.h>

static inline int SatMariaAttackPlaying(unsigned step, int poseTimer) {
    return (step == 0x40 || step == 0x41) && poseTimer >= 0;
}

static inline int SatMariaKickUsesCrouch(
    int crouching, int rising, int downHeld, int grounded) {
    return crouching ? !rising : downHeld && grounded;
}

static inline unsigned SatMariaMpColourIndex(unsigned tick, int full) {
    unsigned index;

    if (!full) {
        return 15;
    }
    index = (tick & 16 ? tick : ~tick) & 15;
    return index < 13 ? index + 1 : 14;
}

/* Saturn expands RGB555 with << 3. PsyZ maps 31 to 255, so use the nearest
 * PSX level for each Saturn channel. Keep bit 15 and transparent index 0. */
static inline uint16_t SatMariaDisplayColour(uint16_t colour) {
    uint16_t out = colour;
    unsigned shift;

    for (shift = 0; shift < 15; shift += 5) {
        if (((colour >> shift) & 31) >= 19) {
            out -= 1u << shift;
        }
    }
    return out;
}

/* Saturn func_060727DC (src/saturn/game.c): Maria (character 2) plays music
 * 0x12C (SD2C.PCM) in the castle entrance, NO3 (0x41) except its approach
 * room (tile layout 0x12), and NP3 (0x07). Elsewhere the stage track. */
static inline int SatMariaOwnStageMusic(unsigned stage, unsigned tileLayout) {
    return (stage == 0x41 && tileLayout != 0x12) || stage == 0x07;
}

#endif
