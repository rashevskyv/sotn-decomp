// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef HAPTIC_H
#define HAPTIC_H

#include <stdbool.h>

typedef enum {
    HAPTIC_LEFT = 1,
    HAPTIC_RIGHT = 2,
    HAPTIC_BOTH = HAPTIC_LEFT | HAPTIC_RIGHT,
} HapticSide;

// The ini key rumble: sound = the damage pulse plus SFX rumble (sfx_rumble.c)
enum { RUMBLE_OFF, RUMBLE_DAMAGE, RUMBLE_SOUND, RUMBLE_MODES };

// One motor (left or right Joy-Con): HD rumble has two bands, each with its
// own amplitude and frequency. Heavy things use the low band, light the high.
typedef struct {
    float amp_low;
    float freq_low;
    float amp_high;
    float freq_high;
} HapticValue;

// A band under this after strength and balance is sent as 0: just under the
// lowest amplitude step of a Joy-Con (0.0078), so a weak far rumble ends
// instead of buzzing at that step.
#define HAPTIC_FLOOR 0.0075f

#ifdef PLATFORM_PSYZ
extern int g_RumbleEnabled;
extern int g_RumbleStrength;
extern int g_RumbleMin; // percent: the weakest vibration sent
extern int g_RumbleMax; // percent: the strongest vibration
extern int g_RumbleBalance; // negative favours left, positive favours right
extern int g_RumbleDistance; // percent: how fast SFX rumble fades with distance
extern int g_RumbleTexture;  // SFX rumble: 1 = fine ticks, 0 = steady hum

int Haptic_BalancePercent(HapticSide side);

typedef struct {
    float amp[2];
    unsigned init_result, send_result, permit_result;
    unsigned handles, style, send_count;
    int pad_id;
    int testing;
    int permitted; // -1 until the Switch system setting has been read
    unsigned notice_frames; // > 0: the RUMBLE TEST result line shows
    // Switch: the last values of each vibration handle as sent to libnx,
    // after the left/right routing, and the side of that handle (0: none)
    HapticValue sent[2];
    int sent_side[2];
} HapticDebug;

extern HapticDebug g_HapticDebug;

// The hardware test page (port_menu.c, docs/HWTEST.md). While g_HwTestOpen
// is set, Haptic_Frame sends only the test patterns, raw, to the backend:
// no game rumble, no strength, balance, min, max or HAPTIC_FLOOR.
enum { HWTEST_LOW, HWTEST_HIGH, HWTEST_TAPS, HWTEST_RAMP, HWTEST_PATTERNS };
enum { HWTEST_LEVELS = 3 };
extern int g_HwTestOpen;
float Haptic_HwTestLevel(int level);       // 0.0078, 0.05, 0.25
unsigned Haptic_HwTestLength(int pattern); // ms
// The value of a pattern ms after its start; zero amplitudes after its end
HapticValue Haptic_HwTestValue(int pattern, float amp, unsigned ms);
// Start a pattern on one or both sides; a pattern of -1 stops them
void Haptic_HwTestStart(HapticSide side, int pattern, float amp);
int Haptic_HwTestPattern(HapticSide side); // the running pattern, -1: none

const char* Haptic_ModeName(int mode); // "off", "damage", "sound"
void Haptic_Init(void);
void Haptic_Shutdown(void);
// Set a continuous value. An amplitude of zero clears it.
void Haptic_Set(HapticSide side, float amp, float freq_low, float freq_high);
// Start a pulse at 160/320 Hz, with a linear decay over game frames.
void Haptic_Pulse(HapticSide side, float amp, unsigned ms);
// Once per frame, before the cheats refill HP: a drop gives a pulse and
// returns true.
bool Haptic_OnHp(int hp);
// The diagnostic: left motor 0.5 s, then right motor 0.5 s. It runs even
// with rumble off, in menus and with the panel off.
void Haptic_StartTest(void);
bool Haptic_TestRunning(void);
// The click of each test side. Not in haptic.c, so the host test links.
void Haptic_TestClick(HapticSide side);
// The mapped SFX motor values (left, right), mixed per band with damage
// at the next Haptic_Frame. It lasts one frame.
void Haptic_Mix(const HapticValue values[2]);
void Haptic_Frame(void);
void Haptic_Stop(void);

// Route a left/right pair to one motor. Side 0 means unreported.
HapticValue Haptic_ForMotor(
    const HapticValue values[2], HapticSide side, bool single, bool testing);

// Platform backend. Values are ordered left, right.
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
static inline bool Haptic_OnHp(int hp) {
    (void)hp;
    return false;
}
static inline void Haptic_StartTest(void) {}
static inline bool Haptic_TestRunning(void) { return false; }
static inline void Haptic_Mix(const HapticValue values[2]) { (void)values; }
static inline void Haptic_Frame(void) {}
static inline void Haptic_Stop(void) {}
#endif
#endif
