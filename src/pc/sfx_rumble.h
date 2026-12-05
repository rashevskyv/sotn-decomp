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

// Player X affects distance gain. Source screen X and wide margin set the side.
// Own sounds skip distance gain. Use the screen centre when no source is known.
void SfxRumble_OnPlay(
    unsigned id, int vol, int sourceX, int playerX, int wideX, bool own);
// A key-on of SFX id (sequenced sounds re-pulse, see the table)
void SfxRumble_OnNote(unsigned id);
// The player lost HP: the PLAYER_HURT row, the other slots muted a while.
void SfxRumble_OnHurt(void);
// Once per game frame in play: the SFX rumble of this frame (left, right).
void SfxRumble_Frame(HapticValue out[2]);
// Out of play (menus, movies): drop all slots.
void SfxRumble_Clear(void);
// The distance curve alone, for the host test: 0..1 for |dx| in pixels.
float SfxRumble_DistanceGain(int dx);

#endif
