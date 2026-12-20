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

    // Own sounds: mirrored X gives mirrored L/R, the near side is always
    // full (the pan only names the far side), and the far gain never falls
    // below the edge gain, also off screen. Depth 0 is centred, 100 is the
    // strong law. Other sounds keep the strong law (checked above).
    const int wides[] = {0, 64, 85};
    for (int i = 0; i < 3; i++) {
        const int wideX = wides[i];
        const int halfWidth = 128 + wideX;
        for (int depth = 0; depth <= 100; depth++) {
            int edge = SoundPan_OwnFromScreenX(128 + halfWidth, wideX, depth);
            int edgeGain = edge ? SoundPan_FarGain(edge) : 128;
            int prevGain = 128;
            for (int d = 0; d <= 400; d++) {
                int right = SoundPan_OwnFromScreenX(128 + d, wideX, depth);
                int left = SoundPan_OwnFromScreenX(128 - d, wideX, depth);
                int gain = right ? SoundPan_FarGain(right) : 128;
                assert(left == -right && right >= 0);
                assert(!right || SoundPan_IsStrong(right));
                assert(gain <= prevGain);
                prevGain = gain;
                if (depth == 0) {
                    assert(right == 0);
                } else if (depth == 100) {
                    assert(right == SoundPan_FromScreenX(128 + d, wideX));
                } else {
                    assert(gain >= edgeGain);
                }
            }
        }
        // the default reaches about -6 dB after the libsnd square
        assert(SoundPan_FarGain(SoundPan_OwnFromScreenX(
                   128 + halfWidth, wideX, 50)) == 91);
        assert(SoundPan_FarGain(SoundPan_OwnFromScreenX(
                   128 + 2 * halfWidth, wideX, 50)) == 91);
    }
    return 0;
}
