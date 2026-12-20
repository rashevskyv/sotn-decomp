// SPDX-License-Identifier: AGPL-3.0-or-later
// music_volume, sfx_volume and audio_balance: the gain maths
#include <assert.h>
#include <math.h>
#include <psyz/audio.h>
#include <stdlib.h>
#include "room_music.h"

int main(void) {
    // volume in percent, clamped to 0..100
    assert(Psyz_AudioPercent(1000, 100) == 1000);
    assert(Psyz_AudioPercent(1000, 50) == 500);
    assert(Psyz_AudioPercent(-1000, 30) == -300);
    assert(Psyz_AudioPercent(1000, 0) == 0);
    assert(Psyz_AudioPercent(1000, 150) == 1000);
    assert(Psyz_AudioPercent(1000, -5) == 0);
    assert(Psyz_AudioPercent(2000000, 100) == 2000000); // the SPU sum: no wrap

    // the CD target: music_volume times the place volume, sfx for a one-shot
    assert(RoomMusic_CdVolume(256, false, 100, 0) == 256);
    assert(RoomMusic_CdVolume(256, false, 50, 100) == 128);
    assert(RoomMusic_CdVolume(153, false, 0, 100) == 0); // music off
    assert(RoomMusic_CdVolume(256, true, 0, 70) == 179); // a voice line stays
    assert(RoomMusic_CdVolume(256, false, 200, 100) == 256);

    // balance: +6 * |b| / 50 dB on the favoured side, 0 dB on the other
    for (int b = -50; b <= 50; b += 5) {
        int l, r;
        Psyz_AudioBalanceGains(b, &l, &r);
        const int want =
            (int)lround(4096.0 * pow(10.0, 6.0 * abs(b) / 50.0 / 20.0));
        assert((b < 0 ? l : r) == want);
        assert((b < 0 ? r : l) == 4096);
    }
    {
        int l, r;
        Psyz_AudioBalanceGains(99, &l, &r); // out of range: +6 dB at most
        assert(l == 4096 && r == 8173);
        Psyz_AudioBalanceGains(7, &l, &r); // between steps: the lower one
        assert(l == 4096 && r == 4389);
    }

    // S16: only the favoured side changes, loud samples clamp, never wrap
    short s[6] = {1000, 1000, 30000, 30000, -30000, -30000};
    Psyz_AudioBalanceS16(s, 3, 0);
    assert(s[0] == 1000 && s[1] == 1000 && s[2] == 30000);
    Psyz_AudioBalanceS16(s, 3, 50);
    assert(s[0] == 1000 && s[1] == 1995);
    assert(s[2] == 30000 && s[3] == 32767);
    assert(s[4] == -30000 && s[5] == -32768);
    Psyz_AudioBalanceS16(s, 3, -50);
    assert(s[0] == 1995 && s[1] == 1995 && s[2] == 32767);
    assert(s[4] == -32768);

    // F32: the same, clamped to -1..1
    float f[4] = {0.25f, 0.25f, 0.9f, -0.9f};
    Psyz_AudioBalanceF32(f, 2, 50);
    assert(f[0] == 0.25f && fabsf(f[1] - 0.25f * 8173 / 4096) < 1e-6f);
    assert(f[2] == 0.9f && f[3] == -1.0f);
    Psyz_AudioBalanceF32(f, 2, -25);
    assert(fabsf(f[0] - 0.25f * 5786 / 4096) < 1e-6f && f[2] == 1.0f);
    return 0;
}
