// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SFX_RUMBLE_H
#define SFX_RUMBLE_H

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
} SfxRumbleClass;

// PS1 SFX ids and Saturn stage ids (using the PS1 stand-ins).
// Do not use for SaturnSfx_PlayMaria: her bank reuses PS1 ids 0x700..0x72F.
SfxRumbleClass SfxRumble_ClassOf(unsigned id);

#endif
