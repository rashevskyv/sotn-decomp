// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sound_settings.h"
#include <assert.h>

int main(void) {
    assert(!SoundMode_IsMono(SOUND_MODE_STEREO, false));
    assert(!SoundMode_IsMono(SOUND_MODE_STEREO, true));
    assert(SoundMode_IsMono(SOUND_MODE_MONO, false));
    assert(SoundMode_IsMono(SOUND_MODE_MONO, true));
    assert(!SoundMode_IsMono(SOUND_MODE_SAVE, false));
    assert(SoundMode_IsMono(SOUND_MODE_SAVE, true));

    // Both edges use the same gain in a 256- and a 384-pixel view.
    for (int wideX = 0; wideX <= 64; wideX += 64) {
        int halfWidth = 128 + wideX;
        int rightEdge = 128 + halfWidth;
        int edgePan = SoundPan_FromScreenX(rightEdge, wideX);
        assert(SoundPan_FromScreenX(128, wideX) == 0);
        assert(SoundPan_FromScreenX(-wideX, wideX) == -edgePan);
        assert(SoundPan_IsStrong(edgePan) && edgePan > 0);
        assert(SoundPan_FarGain(edgePan) == 45);
        assert(SoundPan_FarGain(SoundPan_FromScreenX(rightEdge - 1, wideX)) >= 45);
        assert(SoundPan_FarGain(SoundPan_FromScreenX(rightEdge + 2, wideX)) < 45);
        assert(SoundPan_FarGain(
                   SoundPan_FromScreenX(rightEdge + halfWidth / 8, wideX)) == 0);
    }
    return 0;
}
