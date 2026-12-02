// SPDX-License-Identifier: AGPL-3.0-or-later
#include "audio_haptic_debug.h"
#include "ini_keys.h"
#include "haptic.h"
#include "sfx.h"

s32 PlaySfxVolPan(s16 sfxId, u16 sfxVol, s16 sfxPan);

// Read at boot (ini table default) and switched by the port menu.
int g_DebugAudioHaptic = INI_DEFAULT_debug_audio_haptic;
AudioHapticDebug g_AudioHapticDebug;

static int hit[2];
static int hold_age[2];
static bool chord_held;

// Key-on events carry the SFX volumes, so the meters show SFX only.
void AudioHaptic_RecordKeyOn(unsigned id, int vol_l, int vol_r) {
    (void)id;
    if (!g_DebugAudioHaptic) {
        return;
    }
    const int vol[2] = {vol_l, vol_r};
    for (int c = 0; c < 2; c++) {
        int v = vol[c];
        v = v < 0 ? 0 : v > SFX_LEVEL_FULL ? SFX_LEVEL_FULL : v;
        hit[c] = hit[c] > v ? hit[c] : v;
    }
}

void AudioHaptic_RecordSfx(unsigned id, int kind, int x) {
    if (g_DebugAudioHaptic) {
        SfxMarks_Add(&g_AudioHapticDebug.marks, id, kind, x);
    }
}

// L+R+X while the panel is on starts the RUMBLE TEST (haptic.c)
void AudioHaptic_SetChord(bool held) {
    if (held && !chord_held && !Haptic_TestRunning()) {
        Haptic_StartTest();
    }
    chord_held = held;
}

void Haptic_TestClick(HapticSide side) {
    PlaySfxVolPan(SFX_UI_CONFIRM, 0x7F, side == HAPTIC_LEFT ? -8 : 8);
}

void AudioHaptic_Frame(void) {
    AudioHapticDebug* a = &g_AudioHapticDebug;
    if (!g_DebugAudioHaptic) {
        return;
    }
    for (int c = 0; c < 2; c++) {
        const int d = SfxPanel_Decay(a->level[c]);
        a->level[c] = d > hit[c] ? d : hit[c];
        hit[c] = 0;
        if (a->level[c] >= a->hold[c]) {
            a->hold[c] = a->level[c];
            hold_age[c] = 0;
        } else if (++hold_age[c] > SFX_HOLD_FRAMES) {
            a->hold[c] = a->level[c];
        }
    }
    SfxMarks_Age(&a->marks);
}
