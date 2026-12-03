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

/* The horse ride, STAGE_0X.PRG 0x060DC300 (src/pc/saturn_horse.c). Steps
 * 5-6, the leap: the sprite starts 32 px above Maria with vy -0x46000;
 * each frame vy += 0x1C00, y += vy, and y stops at the ground (0). */
static inline void SatHorseLeapStep(int32_t* y, int32_t* vy) {
    *vy += 0x1C00;
    *y += *vy;
    if (*y > 0) {
        *y = 0;
    }
}

/* Sprite frame t frames into an animation, 4 frames per pose: 0x060F5F94
 * gallop 9-13 (loop), 0x060F5FA0 leap 14-22 (then 0: ended), 0x060F5FB4
 * run 23-24 (loop). */
enum { SAT_HORSE_GALLOP, SAT_HORSE_LEAP, SAT_HORSE_RUN };
static inline int SatHorseFrame(int anim, unsigned t) {
    switch (anim) {
    case SAT_HORSE_GALLOP:
        return 9 + t / 4 % 5;
    case SAT_HORSE_LEAP:
        return t / 4 < 9 ? 14 + (int)(t / 4) : 0;
    default:
        return 23 + t / 4 % 2;
    }
}

/* The riderless horse at the leap: entity 17 params 22 (0x060DEFBC, record
 * 0x060F69AC) plays 0x060F673C {2 ticks frame 6, 2 ticks frame 7, 0xFF00
 * hold}: it rears up on frame 7 and stays where she left it, so the
 * camera leaves it behind at the left edge. */
static inline int SatHorseExitFrame(unsigned t) { return t < 2 ? 6 : 7; }

/* Step 3 of the ride: the Saturn moves Maria's screen x from 240 to 160
 * (Saturn px) 1 px a frame, 80 frames; the PSX values (192 to 128) take as
 * long with 4 steps in 5 frames (0.8 px); the 81st frame goes on. */
static inline int SatHorseDriftNow(unsigned n) { return n % 5 != 0; }

/* Hoof beats: STAGE_0X 0x060DC80A plays 0x5DB (Richter 0x5D9) when the
 * ride is in step 2, 3 or 4 (not the leap frame) and g_Timer & 31 is 0. */
static inline int SatHorseHoofNow(unsigned step, unsigned timer) {
    return step >= 2 && step <= 4 && !(timer & 31);
}

#endif
