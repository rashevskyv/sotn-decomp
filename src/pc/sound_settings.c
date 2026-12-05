// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sound_settings.h"
#include "ini_keys.h"
#include <stdlib.h>

int g_SoundMode = INI_DEFAULT_sound_mode;
int g_StereoPan = INI_DEFAULT_stereo_pan;

bool SoundMode_IsMono(int mode, bool savedMono) {
    return mode == SOUND_MODE_MONO || (mode == SOUND_MODE_SAVE && savedMono);
}

int SoundPan_FromScreenX(int x, int wideX) {
    // Pan in sixteenths: 8 at either screen edge, 9 for full pan off screen.
    const int edge = 8 * 16;
    const int full = 9 * 16;
    const int edgeGain = 45; // libsnd squares 45/128, about -18 dB
    int offset = x - SFX_SCREEN_CENTRE_X;
    int magnitude = abs(offset) * edge / (SFX_SCREEN_CENTRE_X + wideX);
    int attenuation, pan;

    if (magnitude <= edge) {
        attenuation = (SFX_PAN_UNITY - edgeGain) * magnitude / edge;
    } else if (magnitude < full) {
        attenuation = SFX_PAN_UNITY - edgeGain +
                      edgeGain * (magnitude - edge) / (full - edge);
    } else {
        attenuation = SFX_PAN_UNITY;
    }
    if (!attenuation) {
        return 0;
    }

    // Keep the strong gains outside the legacy -8..8 pan range so they can
    // travel through the same sound script and voice distance variables.
    pan = SFX_PAN_LEGACY_MAX + attenuation;
    return offset < 0 ? -pan : pan;
}

int SoundPan_FarGain(int pan) {
    return SFX_PAN_UNITY + SFX_PAN_LEGACY_MAX - abs(pan);
}
