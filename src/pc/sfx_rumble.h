// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SFX_RUMBLE_H
#define SFX_RUMBLE_H

#include "haptic.h"
#include <stdbool.h>

typedef enum {
    SFX_RUMBLE_NONE,
    SFX_RUMBLE_SWING,
    SFX_RUMBLE_HIT,
    SFX_RUMBLE_CLANG,
    SFX_RUMBLE_BREAK_SMALL,
    SFX_RUMBLE_EXPLODE_SMALL,
    SFX_RUMBLE_EXPLODE_BIG,
    SFX_RUMBLE_FIRE,
    SFX_RUMBLE_ELECTRIC,
    SFX_RUMBLE_STOMP_SOFT,
    SFX_RUMBLE_STOMP_HARD,
    SFX_RUMBLE_DOOR,
    SFX_RUMBLE_RUBBLE,
    SFX_RUMBLE_MAGIC,
    SFX_RUMBLE_WING,
    SFX_RUMBLE_PICKUP,
    SFX_RUMBLE_LEVEL_UP,
    SFX_RUMBLE_BOSS_BIG,
    SFX_RUMBLE_BOSS_HURT,
    SFX_RUMBLE_PLAYER_HURT, // reserved for the player HP hook
    SFX_RUMBLE_CLASSES,
} SfxRumbleClass;

// PS1 SFX ids and Saturn stage ids (using the PS1 stand-ins).
// Do not use for SaturnSfx_PlayMaria: her bank reuses PS1 ids 0x700..0x72F.
SfxRumbleClass SfxRumble_ClassOf(unsigned id);
const char* SfxRumble_ClassName(SfxRumbleClass cls);

typedef enum {
    SFX_RUMBLE_OTHER, // distance gain, pan like the sound
    SFX_RUMBLE_NEAR,  // no source: no distance gain, pan like the sound
    SFX_RUMBLE_OWN,   // the player's: no distance gain, pan by playerX
} SfxRumbleOwner;

// Relative X/Y set the distance. Source screen X and wide margin set the side.
// Use the screen centre when no source is known. Own sounds pan by the
// player's screen X, not by the source or the key-on volumes.
void SfxRumble_OnPlay(
    unsigned id, int vol, int sourceX, int sourceY, int playerX, int playerY,
    int wideX, SfxRumbleOwner owner);
// A key-on of SFX id on SPU voice with its final channel volumes: the live
// rumble of the id takes their left/right ratio (not own sounds), follows
// the voice from then on (SfxRumble_SetVoiceRead), and sequenced sounds
// re-pulse.
void SfxRumble_OnKeyOn(unsigned id, int voice, int volL, int volR);
// Reads the live state of an SPU voice: envelope level (ENVX, 0..0x7FFF, 0 =
// silent) and channel volume registers (squared, 0..0x3FFF). NULL (default):
// the rumble keeps its class envelope and the key-on pan.
typedef void (*SfxRumbleVoiceRead)(int voice, int* env, int* volL, int* volR);
void SfxRumble_SetVoiceRead(SfxRumbleVoiceRead read);
// The player lost HP: the PLAYER_HURT row, the other slots muted a while.
void SfxRumble_OnHurt(void);
// The left/right SFX mix as motor amplitudes, min and max 0..1 (see GAMMA).
void SfxRumble_Frame(HapticValue out[2], float lo, float hi);
// Out of play (menus, movies): drop all slots.
void SfxRumble_Clear(void);
// The distance curve alone, for the host test: 0..1 for offsets in pixels.
float SfxRumble_DistanceGain(float dx, float dy);

#endif
