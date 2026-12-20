// SPDX-License-Identifier: AGPL-3.0-or-later
// SFX rumble: each sound effect the game asks for gives a short HD rumble
// of its class (sfx_rumble_table.h), scaled by the distance of its source
// from the player and panned like the sound (its key-on channel volumes,
// square law). The player's own sounds pan by the player's place on the
// screen instead. Once its SPU voices sound, the rumble follows them each
// frame: their envelope and volume scale it, their live channel volumes pan
// it, and it stops when they go silent. Pure C: the host test
// sfx_rumble_test.c runs it without the game.
#include "sfx_rumble.h"
#include "sound_settings.h"
#include <math.h>
#include <stdint.h>
#include <string.h>
#ifdef PLATFORM_PSYZ
#include <stdio.h>
extern int g_DebugAudioHaptic; // audio_haptic_debug.c
#endif

// not types.h: on the host it clashes with stdbool.h and size_t
typedef uint8_t u8;
typedef uint16_t u16;
#include "sfx_rumble_table.h"

// ======================= TUNING TABLE (one place) =======================
// Per class: peak amplitude 0..1 and frequency (Hz) of the low band (heavy:
// stomps, explosions, bosses) and of the high band (light: swings, clangs,
// pickups); hold = full strength (ms), then a linear decay (ms); gap = the
// shortest time between two rumbles of the class (ms), a repeat is dropped;
// prio = who keeps a slot when all 4 are busy; enemy = factor for a sound of
// an enemy or the stage (1 = same as the player's own sound, 0 = none);
// notes = each key-on of a sequenced sound pulses again (stutter booms);
// tail = the share of the peak that stays while the voice of a long sound
// still plays after hold + decay (loops, roars, long spells; 0 = the rumble
// ends with its decay). Keep it low: a loop must be gentle, not a buzz.
typedef struct {
    float low, low_hz, high, high_hz;
    u16 hold_ms, decay_ms, gap_ms;
    u8 prio;
    float enemy;
    bool notes;
    float tail;
} Profile;

// clang-format off
static const Profile s_Profiles[SFX_RUMBLE_CLASSES] = {
    //                           low  Hz   high  Hz  hold dcy  gap pr enemy notes tail
    [SFX_RUMBLE_SWING]         = {.00, 160, .22, 320,  25,  35,  80, 2, .50, 0, .00},
    [SFX_RUMBLE_HIT]           = {.35, 160, .40, 320,  35,  50,  50, 5, 1.0, 0, .00},
    [SFX_RUMBLE_CLANG]         = {.10, 160, .50, 400,  20,  40,  60, 5, 1.0, 0, .00},
    [SFX_RUMBLE_BREAK_SMALL]   = {.15, 160, .35, 320,  30,  60,  60, 3, 1.0, 0, .00},
    [SFX_RUMBLE_EXPLODE_SMALL] = {.40, 140, .25, 320,  60, 120,  80, 4, 1.0, 0, .00},
    [SFX_RUMBLE_EXPLODE_BIG]   = {.70, 110, .35, 280, 120, 280, 100, 7, 1.0, 1, .30},
    [SFX_RUMBLE_FIRE]          = {.25, 130, .15, 250,  80, 150, 120, 3, 1.0, 0, .50},
    [SFX_RUMBLE_ELECTRIC]      = {.15, 160, .45, 500,  90,  90, 100, 4, 1.0, 1, .40},
    [SFX_RUMBLE_STOMP_SOFT]    = {.18, 120, .00, 320,  25,  40, 100, 1, .30, 0, .00},
    [SFX_RUMBLE_STOMP_HARD]    = {.55, 100, .15, 320,  50,  90, 100, 5, .60, 0, .00},
    [SFX_RUMBLE_DOOR]          = {.35, 110, .10, 320,  80, 160, 200, 4, 1.0, 0, .40},
    [SFX_RUMBLE_RUBBLE]        = {.45, 120, .30, 300, 100, 250, 120, 5, 1.0, 0, .30},
    [SFX_RUMBLE_MAGIC]         = {.20, 180, .30, 360, 100, 200, 150, 3, 1.0, 0, .50},
    [SFX_RUMBLE_WING]          = {.12, 100, .00, 320,  40,  60, 150, 1, 1.0, 0, .00},
    [SFX_RUMBLE_PICKUP]        = {.00, 160, .18, 400,  15,  25, 100, 1, 1.0, 0, .00},
    [SFX_RUMBLE_LEVEL_UP]      = {.40, 160, .40, 320, 150, 400, 500, 6, 1.0, 0, .00},
    [SFX_RUMBLE_BOSS_BIG]      = {.65,  90, .25, 250, 300, 600, 300, 8, 1.0, 0, .30},
    [SFX_RUMBLE_BOSS_HURT]     = {.55, 140, .35, 320,  60, 100, 100, 6, 1.0, 0, .00},
    // not an SFX: the HP drop (sotn.c). It layers over the plain damage
    // pulse of haptic.c (0.75 both bands, 150 ms) and wins where stronger.
    [SFX_RUMBLE_PLAYER_HURT]   = {.80, 150, .60, 320,  90, 110,   0, 9, 1.0, 0, .00},
};
// clang-format on

// Distance (screen pixels from the player): full at 0, falls linearly to
// FAR_FLOOR at FAR_PX (about one 4:3 screen), then fades to 0 over
// OFF_FADE_PX more (off screen).
#define FAR_PX 256
#define FAR_FLOOR 0.15f
#define OFF_FADE_PX 128
// Pan: each motor gets (its channel volume / the louder one)^PAN_POWER of the
// sound's key-on volumes. 2 = the square law of libsnd (sound_settings.c), so
// the rumble pans like the sound heard; 0 = no pan. No floor: a hard-panned
// sound leaves the far motor at 0.
#define PAN_POWER 2.0f
// The same for the player's own sounds, from the channel volumes the strong
// stereo pan gives the player's screen X: centre equal, edge far motor
// (45/128)^OWN_PAN_POWER. 1 would be a gentler pan.
#define OWN_PAN_POWER 2.0f
// Strength curve, per band, for the louder motor: rumble_min x distance +
// (rumble_max - rumble_min) x level^GAMMA (level 0..1 = class peak x
// volume x distance x envelope). GAMMA > 1 makes small or far events much
// weaker and keeps big near ones strong. The other motor gets its pan
// share of that value, so it fades to 0.
#define GAMMA 1.5f
// Anti-buzz: the mean of the last MEAN_FRAMES frames stays under MEAN_CAP,
// no value goes over HARD_CAP; after a player hit the SFX wait HURT_MASK_MS.
#define MEAN_FRAMES 120
#define MEAN_CAP 0.30f
#define HARD_CAP 0.90f
#define HURT_MASK_MS 250
// A re-pulse needs this much age: the key-ons of one sound in one frame give
// one pulse. SLOTS = rumbles at the same time.
#define NOTE_MIN_MS 50
#define SLOTS 4
// SPU hardware voices a slot can follow (SfxRumble_OnKeyOn); they are read
// once per frame, with the haptic send (one packet per frame)
#define VOICES 24
// ========================================================================

#define MS_TO_FRAMES(ms) (((unsigned)(ms) * 60 + 999) / 1000)
#define NEVER 0xFFFF

typedef struct {
    unsigned id;
    SfxRumbleClass cls;
    unsigned age, hold, decay; // frames; live while age < hold + decay
    float peak, gain;          // gain = volume x distance x enemy factor
    float distance;            // 1 for own sounds: scales the rumble_min lift
    float amp[2][2];           // [left, right][low, high], at full strength
    bool own;                  // screen pan: no key-on or live pan
    // the followed voices: bit n = SPU voice n; fresh = keyed on since the
    // last frame (its registers may still hold the old sound); heard = one
    // sounded, so the rumble follows them; sounding = one sounds now
    uint32_t voices;
    bool fresh, heard, sounding;
    float loudest, follow; // their top level so far; now / top (0..1)
} Slot;

static Slot s_Slots[SLOTS];
static SfxRumbleVoiceRead s_Read;
static unsigned s_Since[SFX_RUMBLE_CLASSES]; // frames since the last pulse
static float s_LastPeak[SFX_RUMBLE_CLASSES]; // the peak of that pulse
static unsigned s_Mask;                      // frames left of the hurt mask
static float s_Ring[MEAN_FRAMES], s_RingSum;
static unsigned s_RingPos;
static bool s_Ready;

static const char* const s_Names[SFX_RUMBLE_CLASSES] = {
    "NONE",          "SWING",       "HIT",      "CLANG",     "BREAK_SMALL",
    "EXPLODE_SMALL", "EXPLODE_BIG", "FIRE",     "ELECTRIC",  "STOMP_SOFT",
    "STOMP_HARD",    "DOOR",        "RUBBLE",   "MAGIC",     "WING",
    "PICKUP",        "LEVEL_UP",    "BOSS_BIG", "BOSS_HURT", "PLAYER_HURT",
};

SfxRumbleClass SfxRumble_ClassOf(unsigned id) {
    if (id < SFX_RUMBLE_FIRST || id > SFX_RUMBLE_LAST) {
        return SFX_RUMBLE_NONE;
    }
    return s_SfxRumbleClasses[id - SFX_RUMBLE_FIRST];
}

const char* SfxRumble_ClassName(SfxRumbleClass cls) {
    return (unsigned)cls < SFX_RUMBLE_CLASSES ? s_Names[cls] : "?";
}

void SfxRumble_Clear(void) {
    memset(s_Slots, 0, sizeof(s_Slots));
    memset(s_Ring, 0, sizeof(s_Ring));
    s_RingSum = 0;
    s_RingPos = 0;
    s_Mask = 0;
    for (int i = 0; i < SFX_RUMBLE_CLASSES; i++) {
        s_Since[i] = NEVER;
    }
    s_Ready = true;
}

float SfxRumble_DistanceGain(float dx, float dy) {
    const float d = sqrtf(dx * dx + dy * dy);
    if (d <= FAR_PX) {
        const float gain = 1.0f - d / FAR_PX;
        return gain > FAR_FLOOR ? gain : FAR_FLOOR;
    }
    if (d >= FAR_PX + OFF_FADE_PX) {
        return 0.0f;
    }
    return FAR_FLOOR * (1.0f - (d - FAR_PX) / OFF_FADE_PX);
}

// a long sound lives on while its voice plays (classes with a tail)
static bool Live(const Slot* slot) {
    return slot->age < slot->hold + slot->decay ||
           (slot->sounding && s_Profiles[slot->cls].tail > 0.0f);
}

// A free slot, else the one with the lowest priority (the oldest of equals)
// if it is not above prio. NULL: all busy with more important rumble.
static Slot* PickSlot(unsigned prio) {
    Slot* pick = NULL;
    for (int i = 0; i < SLOTS; i++) {
        Slot* slot = &s_Slots[i];
        if (!Live(slot)) {
            return slot;
        }
        const unsigned p = s_Profiles[slot->cls].prio;
        if (p <= prio &&
            (!pick || p < s_Profiles[pick->cls].prio ||
             (p == s_Profiles[pick->cls].prio && slot->age > pick->age))) {
            pick = slot;
        }
    }
    return pick;
}

// The motor amplitudes from the left and right channel volumes of the sound
// (any scale): the louder side gets the full gain, the other one its share
// to the power (PAN_POWER for linear volumes, 1 for squared registers).
static void SetSides(Slot* slot, float volL, float volR, float power) {
    const Profile* p = &s_Profiles[slot->cls];
    const float louder = volL > volR ? volL : volR;
    const float vol[2] = {volL, volR};
    for (int m = 0; m < 2; m++) {
        const float side = louder > 0.0f && vol[m] > 0.0f
                               ? powf(vol[m] / louder, power)
                               : 0.0f;
        slot->amp[m][0] = p->low * slot->gain * side;
        slot->amp[m][1] = p->high * slot->gain * side;
    }
}

// reuse: take the live slot of the class first (a stronger repeat in its gap)
static bool Start(unsigned id, SfxRumbleClass cls, float gain, float distance,
                  float volL, float volR, bool own, bool reuse) {
    const Profile* p = &s_Profiles[cls];
    Slot* slot = NULL;
    for (int i = 0; reuse && i < SLOTS && !slot; i++) {
        if (Live(&s_Slots[i]) && s_Slots[i].cls == cls) {
            slot = &s_Slots[i];
        }
    }
    if (!slot && !(slot = PickSlot(p->prio))) {
        return false;
    }
    slot->id = id;
    slot->cls = cls;
    slot->age = 0;
    slot->hold = MS_TO_FRAMES(p->hold_ms);
    slot->decay = MS_TO_FRAMES(p->decay_ms);
    slot->peak = (p->low > p->high ? p->low : p->high) * gain;
    slot->gain = gain;
    slot->distance = distance;
    slot->own = own;
    slot->voices = 0;
    slot->fresh = slot->heard = slot->sounding = false;
    slot->loudest = 0.0f;
    slot->follow = 1.0f;
    SetSides(slot, volL, volR, own ? OWN_PAN_POWER : PAN_POWER);
    s_Since[cls] = 0;
    return true;
}

void SfxRumble_OnPlay(
    unsigned id, int vol, int sourceX, int sourceY, int playerX, int playerY,
    int wideX, SfxRumbleOwner owner) {
    const SfxRumbleClass cls = SfxRumble_ClassOf(id);
    const Profile* p = &s_Profiles[cls];
    if (!s_Ready) {
        SfxRumble_Clear();
    }
    if (cls == SFX_RUMBLE_NONE || s_Mask) {
        return;
    }
    // the volume the game asked for; stage code already lowers it with the
    // distance (PlaySfxPositional), so the smaller of the two counts
    float gain = vol < 0 ? 0.0f : vol > 127 ? 1.0f : vol / 127.0f;
    float distance = 1.0f;
    const float peak = p->low > p->high ? p->low : p->high;
    const bool own = owner == SFX_RUMBLE_OWN;
    if (owner == SFX_RUMBLE_OTHER) {
        distance = SfxRumble_DistanceGain(
            (float)sourceX - playerX, (float)sourceY - playerY);
        gain = (gain < distance ? gain : distance) * p->enemy;
    }
    // An enemy sound at 0 px is the own sound times the enemy factor.
    const float level = gain * peak;
    // The channel volumes the strong stereo pan gives this spot on the
    // screen (SetStrongSfxVolumes in sound.c). Own sounds keep them, from the
    // player's screen X. For other sounds the key-on of the sound replaces
    // them with the real ones (SfxRumble_OnKeyOn): PS1 pan, mono, hand pan.
    const int panX = own ? playerX : sourceX;
    const int pan = SoundPan_FromScreenX(panX, wideX);
    const float far = SoundPan_FarGain(pan) / (float)SFX_PAN_UNITY;
    const float volL = pan > 0 ? far : 1.0f, volR = pan < 0 ? far : 1.0f;
    // inside the gap of the class only a stronger one (a near or own sound
    // after a far one) plays, in the slot of the weaker one
    const bool in_gap = s_Since[cls] < MS_TO_FRAMES(p->gap_ms);
    if (!(level > 0.0f) || (in_gap && level <= s_LastPeak[cls]) ||
        !Start(id, cls, gain, distance, volL, volR, own, in_gap)) {
        return;
    }
    s_LastPeak[cls] = level;
#ifdef PLATFORM_PSYZ
    if (g_DebugAudioHaptic) {
        fprintf(stderr,
                "[haptic] sfx %03X %s x %d pan %d %s dist %.2f gain %.2f "
                "vol L %.2f R %.2f\n",
                id, s_Names[cls], panX, pan,
                (const char* const[]){"src", "near", "own"}[owner], distance,
                gain, volL, volR);
    }
#endif
}

void SfxRumble_OnKeyOn(unsigned id, int voice, int volL, int volR) {
    const SfxRumbleClass cls = SfxRumble_ClassOf(id);
    const uint32_t bit = voice >= 0 && voice < VOICES ? 1u << voice : 0;
    for (int i = 0; i < SLOTS; i++) {
        s_Slots[i].voices &= ~bit; // the voice now plays this sound
    }
    for (int i = 0; i < SLOTS; i++) {
        Slot* slot = &s_Slots[i];
        if (!Live(slot) || slot->id != id) {
            continue;
        }
        slot->voices |= bit;
        slot->fresh = true;
        slot->follow = 1.0f; // a new note sounds until the voice is read
        // only the left/right ratio: the size of the key-on volume holds the
        // bank volume of the sound, the class row sets the strength
        if (!slot->own) {
            SetSides(slot, (float)volL, (float)volR, PAN_POWER);
        }
        if (s_Profiles[cls].notes && slot->age >= MS_TO_FRAMES(NOTE_MIN_MS)) {
            slot->age = 0;
        }
    }
}

void SfxRumble_SetVoiceRead(SfxRumbleVoiceRead read) { s_Read = read; }

// Reads the voices of a slot: their level (envelope x the louder channel
// volume) against the top level so far scales the rumble, their channel
// volumes pan it (not own sounds). Before any voice sounded (a key-on not
// yet in the SPU, a sound with no voice) the class envelope stays alone.
static void Follow(Slot* slot) {
    if (!s_Read || !slot->voices) {
        if (slot->heard) { // its voices play other sounds now: it ended
            slot->sounding = false;
            slot->follow = 0.0f;
        }
        return;
    }
    if (slot->fresh) { // the registers may still hold the old sound
        slot->fresh = false;
        return;
    }
    float level = 0.0f, vol[2] = {0.0f, 0.0f};
    for (int v = 0; v < VOICES; v++) {
        int env = 0, volL = 0, volR = 0;
        if (!(slot->voices >> v & 1)) {
            continue;
        }
        s_Read(v, &env, &volL, &volR);
        if (env <= 0) {
            continue;
        }
        const float e = env / 32767.0f;
        const float side[2] = {
            volL > 0 ? e * volL : 0.0f, volR > 0 ? e * volR : 0.0f};
        for (int m = 0; m < 2; m++) {
            vol[m] = side[m] > vol[m] ? side[m] : vol[m];
            level = side[m] > level ? side[m] : level;
        }
    }
    slot->heard |= level > 0.0f;
    if (!slot->heard) {
        return;
    }
    slot->sounding = level > 0.0f;
    slot->loudest = level > slot->loudest ? level : slot->loudest;
    slot->follow = slot->loudest > 0.0f ? level / slot->loudest : 0.0f;
    if (!slot->own && slot->sounding) {
        SetSides(slot, vol[0], vol[1], 1.0f); // registers are squared
    }
}

void SfxRumble_OnHurt(void) {
    SfxRumble_Clear();
    s_Mask = MS_TO_FRAMES(HURT_MASK_MS);
    Start(0, SFX_RUMBLE_PLAYER_HURT, 1.0f, 1.0f, 1.0f, 1.0f, true, false);
}

void SfxRumble_Frame(HapticValue out[2], float lo, float hi) {
    if (!s_Ready) {
        SfxRumble_Clear();
    }
    float env[SLOTS] = {0};
    float level = 0.0f;
    for (int i = 0; i < SLOTS; i++) {
        Slot* slot = &s_Slots[i];
        if (!Live(slot)) {
            continue;
        }
        Follow(slot);
        if (!Live(slot)) { // the voice of a long sound stopped: at once
            continue;
        }
        // the class envelope; a long sound keeps its tail while it plays;
        // the voices scale it (0 when they went silent)
        const unsigned end = slot->hold + slot->decay;
        const float tail = s_Profiles[slot->cls].tail;
        float shape = 0.0f;
        if (slot->age < slot->hold) {
            shape = 1.0f;
        } else if (slot->age < end) {
            shape = (float)(end - slot->age) / slot->decay;
        }
        if (slot->sounding && shape < tail) {
            shape = tail;
        }
        env[i] = shape * slot->follow;
        const float peak = slot->peak * env[i];
        level = peak > level ? peak : level;
    }

    s_RingSum += level - s_Ring[s_RingPos];
    s_Ring[s_RingPos] = level;
    s_RingPos = (s_RingPos + 1) % MEAN_FRAMES;
    const float mean = s_RingSum / MEAN_FRAMES;
    const float scale = mean > MEAN_CAP ? MEAN_CAP / mean : 1.0f;
    // Same clamp as MapAmp in haptic.c: 0..1, min > max uses max.
    hi = hi > 0.0f ? (hi < 1.0f ? hi : 1.0f) : 0.0f;
    lo = lo > 0.0f ? (lo < hi ? lo : hi) : 0.0f;
    // [motor][band]: overlapping sounds add up, softly limited under 1
    float sum[2][2] = {{0}}, top[2][2] = {{0}}, lift[2] = {0};
    float hz[2][2] = {{160, 320}, {160, 320}};
    for (int i = 0; i < SLOTS; i++) {
        if (!env[i]) {
            continue;
        }
        const Slot* slot = &s_Slots[i];
        const Profile* p = &s_Profiles[slot->cls];
        const float slot_hz[2] = {p->low_hz, p->high_hz};
        for (int b = 0; b < 2; b++) {
            for (int m = 0; m < 2; m++) {
                const float a = slot->amp[m][b] * env[i] * scale;
                sum[m][b] += a - sum[m][b] * a;
                if (a > top[m][b]) { // the strongest sound sets the frequency
                    top[m][b] = a;
                    hz[m][b] = slot_hz[b];
                }
            }
            if ((slot->amp[0][b] > 0.0f || slot->amp[1][b] > 0.0f) &&
                slot->distance > lift[b]) {
                lift[b] = slot->distance;
            }
        }
    }
    for (int b = 0; b < 2; b++) {
        const float louder = sum[0][b] > sum[1][b] ? sum[0][b] : sum[1][b];
        const float a = louder < HARD_CAP ? louder : HARD_CAP;
        const float motor =
            a > 0.0f ? lo * lift[b] + (hi - lo) * powf(a, GAMMA) : 0.0f;
        for (int m = 0; m < 2; m++) {
            sum[m][b] = a > 0.0f ? motor * sum[m][b] / louder : 0.0f;
        }
    }
    for (int m = 0; m < 2; m++) {
        out[m] = (HapticValue){sum[m][0], hz[m][0], sum[m][1], hz[m][1]};
    }

    for (int i = 0; i < SLOTS; i++) {
        if (Live(&s_Slots[i])) {
            s_Slots[i].age++;
        }
    }
    for (int i = 0; i < SFX_RUMBLE_CLASSES; i++) {
        if (s_Since[i] < NEVER) {
            s_Since[i]++;
        }
    }
    if (s_Mask) {
        s_Mask--;
    }
}
