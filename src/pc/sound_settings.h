// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SOUND_SETTINGS_H
#define SOUND_SETTINGS_H

#include <stdbool.h>

enum { SOUND_MODE_STEREO, SOUND_MODE_MONO, SOUND_MODE_SAVE, SOUND_MODE_COUNT };
enum { STEREO_PAN_STRONG, STEREO_PAN_PS1, STEREO_PAN_COUNT };
enum {
    SFX_SCREEN_CENTRE_X = 128,
    SFX_PAN_LEGACY_MAX = 8,
    SFX_PAN_UNITY = 128,
};

extern int g_SoundMode;
extern int g_StereoPan;
extern int g_OwnPanDepth;

bool SoundMode_IsMono(int mode, bool savedMono);
int SoundPan_FromScreenX(int x, int wideX);
int SoundPan_FarGain(int pan);
int SoundPan_OwnFromScreenX(int x, int wideX, int depth);

static inline bool SoundPan_IsStrong(int pan) {
    return pan < -SFX_PAN_LEGACY_MAX || pan > SFX_PAN_LEGACY_MAX;
}

extern bool g_SfxSourceValid;
extern short g_SfxSourceX, g_SfxSourceY;

void SoundPan_PlayPositional(
    short id, unsigned short volume, short x, short y);

#endif
