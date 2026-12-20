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
// The rumble texture of the sound's sample (tools/sfx_rumble_textures.txt):
// low nibble = texture row, high nibble = burst in steps of 4 frames, 0 =
// the row of the class (no sample, or not an SFX id).
unsigned SfxRumble_TextureOf(unsigned id);

typedef enum {
    SFX_RUMBLE_OTHER, // distance gain, pan by the side of the player
    SFX_RUMBLE_NEAR,  // no source: no distance gain, pan like the sound
    SFX_RUMBLE_OWN,   // the player's: no distance gain, pan by playerX
} SfxRumbleOwner;

// Source minus player (screen pixels) sets the distance and, for other
// sounds, the side. The source stays at its place in the world: listener +
// (source - player), so call SfxRumble_SetListener first. Use the screen
// centre when no source is known. Own sounds pan by the player's screen X;
// sounds with no source pan like the sound (key-on and voice volumes).
void SfxRumble_OnPlay(
    unsigned id, int vol, int sourceX, int sourceY, int playerX, int playerY,
    int wideX, SfxRumbleOwner owner);
// The player in world pixels (screen position + scroll). Each frame before
// SfxRumble_Frame and before each SfxRumble_OnPlay: the distance and side
// of the live sounds with a source follow it.
void SfxRumble_SetListener(int worldX, int worldY);
// The ini key rumble_distance: percent, 0 = no fade, 200 = twice as fast.
void SfxRumble_SetDistance(int percent);
// The ini key rumble_texture: 1 = ticks from the sound's own texture row
// (default), 0 = the steady hum. A change drops the live rumbles.
void SfxRumble_SetTexture(int ticks);
// A key-on of SFX id on SPU voice with its final channel volumes: the live
// rumble of the id takes their left/right ratio (sounds with no source
// only), follows the voice from then on (SfxRumble_SetVoiceRead), and
// sequenced sounds re-pulse.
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
float SfxRumble_DistanceGain(float dx, float dy, SfxRumbleClass cls);

#endif
