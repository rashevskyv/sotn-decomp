// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef AUDIO_HAPTIC_DEBUG_H
#define AUDIO_HAPTIC_DEBUG_H

#include <stdbool.h>

extern int g_DebugAudioHaptic;

typedef struct {
    unsigned peak[2];
    unsigned key_ons_per_second;
    unsigned sends_per_second;
    unsigned sfx_id;
    int vol_l, vol_r;
} AudioHapticDebug;

extern AudioHapticDebug g_AudioHapticDebug;

void AudioHaptic_RecordKeyOn(unsigned id, int vol_l, int vol_r);
void AudioHaptic_SetChord(bool held);
void AudioHaptic_Frame(bool can_test);

#endif
