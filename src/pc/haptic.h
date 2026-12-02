// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef HAPTIC_H
#define HAPTIC_H

#include <stdbool.h>

typedef enum {
    HAPTIC_LEFT = 1,
    HAPTIC_RIGHT = 2,
    HAPTIC_BOTH = HAPTIC_LEFT | HAPTIC_RIGHT,
} HapticSide;

#ifdef PLATFORM_PSYZ
extern int g_RumbleEnabled;
extern int g_RumbleStrength;

typedef struct {
    float amp[2];
    unsigned init_result, send_result, permit_result;
    unsigned handles, style, send_count;
    int pad_id;
    int testing;
    int permitted; // -1 until the Switch system setting has been read
    unsigned notice_frames; // > 0: the RUMBLE TEST result line shows
} HapticDebug;

extern HapticDebug g_HapticDebug;

void Haptic_Init(void);
void Haptic_Shutdown(void);
// Set a continuous value. An amplitude of zero clears it.
void Haptic_Set(HapticSide side, float amp, float freq_low, float freq_high);
// Start a pulse at 160/320 Hz, with a linear decay over game frames.
void Haptic_Pulse(HapticSide side, float amp, unsigned ms);
// Once per frame, before the cheats refill HP: a drop gives a pulse.
void Haptic_OnHp(int hp);
// The diagnostic: left motor 0.5 s, then right motor 0.5 s. It runs even
// with rumble off, in menus and with the panel off.
void Haptic_StartTest(void);
bool Haptic_TestRunning(void);
// The click of each test side. Not in haptic.c, so the host test links.
void Haptic_TestClick(HapticSide side);
void Haptic_Frame(void);
void Haptic_Stop(void);

// Platform backend. Values are ordered left, right.
typedef struct {
    float amp;
    float freq_low;
    float freq_high;
} HapticValue;

void HapticBackend_Send(const HapticValue values[2]);
#ifdef __SWITCH__
void HapticBackend_Init(void);
void HapticBackend_Shutdown(void);
#endif
#else
static inline void Haptic_Init(void) {}
static inline void Haptic_Shutdown(void) {}
static inline void Haptic_Set(
    HapticSide side, float amp, float freq_low, float freq_high) {
    (void)side;
    (void)amp;
    (void)freq_low;
    (void)freq_high;
}
static inline void Haptic_Pulse(HapticSide side, float amp, unsigned ms) {
    (void)side;
    (void)amp;
    (void)ms;
}
static inline void Haptic_OnHp(int hp) { (void)hp; }
static inline void Haptic_StartTest(void) {}
static inline bool Haptic_TestRunning(void) { return false; }
static inline void Haptic_Frame(void) {}
static inline void Haptic_Stop(void) {}
#endif
#endif
