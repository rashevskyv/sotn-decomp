// SPDX-License-Identifier: AGPL-3.0-or-later
#include <assert.h>
#include <psyz/audio.h>

int Psyz_AudioSwapLR; // defined in psyz sdl3_audio.c

int main(void) {
    short s[6] = {1, 2, 3, 4, -5, 32767};
    float f[4] = {0.5f, -0.25f, 1.0f, 0.0f};
    Psyz_AudioSwapLRS16(s, 3);
    assert(s[0] == 2 && s[1] == 1 && s[2] == 4 && s[3] == 3);
    assert(s[4] == 32767 && s[5] == -5);
    Psyz_AudioSwapLRS16(s, 3); // twice is the identity
    assert(s[0] == 1 && s[5] == 32767);
    Psyz_AudioSwapLRF32(f, 2);
    assert(f[0] == -0.25f && f[1] == 0.5f && f[2] == 0.0f && f[3] == 1.0f);
    Psyz_AudioSwapLRS16(s, 0); // no frames: untouched
    assert(s[0] == 1);
    return 0;
}
