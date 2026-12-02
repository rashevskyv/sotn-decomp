// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef AUDIO_HAPTIC_DEBUG_H
#define AUDIO_HAPTIC_DEBUG_H

#include "sfx_panel.h"
#include <stdbool.h>

extern int g_DebugAudioHaptic;

// SFX only, written on the game thread only.
typedef struct {
    int level[2], hold[2];
    SfxMarks marks;
} AudioHapticDebug;

extern AudioHapticDebug g_AudioHapticDebug;

void AudioHaptic_RecordKeyOn(unsigned id, int vol_l, int vol_r);
void AudioHaptic_RecordSfx(unsigned id, int kind, int x);
void AudioHaptic_SetChord(bool held);
void AudioHaptic_Frame(void);

#endif
