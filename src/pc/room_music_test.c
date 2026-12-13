// SPDX-License-Identifier: AGPL-3.0-or-later
// C224: the values of the save point pan and of the room filter (psyz
// cdroom.h). Run by tools/test/run.py.
#undef NDEBUG
#include "room_music.h"
#include "../../tools/psyz/psyz/include/psyz/cdroom.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static PsyzCdRoom room;

// peak of each side over the second half second of a square wave
static void Run(int on, int pan, int period, int amp, int* peak_l,
                int* peak_r) {
    *peak_l = *peak_r = 0;
    for (int i = 0; i < 44100; i++) {
        const int in = (i / (period / 2)) & 1 ? -amp : amp;
        int l = in, r = in;
        cdroom_step(&room, on, pan, &l, &r);
        assert(l >= -32768 && l <= 32767 && r >= -32768 && r <= 32767);
        if (i >= 22050) {
            *peak_l = abs(l) > *peak_l ? abs(l) : *peak_l;
            *peak_r = abs(r) > *peak_r ? abs(r) : *peak_r;
        }
    }
}

int main(void) {
    int l, r, low, high;
    // the save point is on the right of a player on the left of the screen
    assert(RoomMusic_Pan(SAVE_POINT_X, false) == 0);
    assert(RoomMusic_Pan(0x20, false) == 0x60);
    assert(RoomMusic_Pan(0xE0, false) == -0x60);
    assert(RoomMusic_Pan(-500, false) == 127);
    assert(RoomMusic_Pan(900, false) == -127);
    assert(RoomMusic_Pan(0x20, true) == 0);

    // off: bit exact
    l = 12345, r = -23456;
    cdroom_step(&room, 0, 127, &l, &r);
    assert(l == 12345 && r == -23456);

    // the fade in starts at the input and takes CDROOM_ONE frames
    l = r = 10000;
    cdroom_step(&room, 1, 0, &l, &r);
    assert(abs(l - 10000) < 5 && room.amount == 1);
    Run(1, 0, 100, 10000, &l, &r);
    assert(room.amount == CDROOM_ONE);

    // muffled: quieter, and high notes much more than low notes
    Run(1, 0, 400, 16000, &low, &r); // 110 Hz
    assert(low == r || abs(low - r) < low / 4);
    Run(1, 0, 8, 16000, &high, &r); // 5.5 kHz
    assert(low > 4000 && low < 16000);
    assert(high < low / 4);

    // the far side is quieter
    Run(1, 127, 400, 16000, &l, &r);
    assert(l < r / 2);
    Run(1, -127, 400, 16000, &l, &r); // the pan moves across in 0.74 s
    Run(1, -127, 400, 16000, &l, &r);
    assert(r < l / 2);

    // full scale does not wrap (asserted in Run)
    Run(1, 0, 400, 32767, &l, &r);

    // the fade out ends bit exact and drops the reverb tail
    Run(0, 0, 100, 10000, &l, &r);
    assert(room.amount == 0 && room.n == 0);
    l = 111, r = -222;
    cdroom_step(&room, 0, 0, &l, &r);
    assert(l == 111 && r == -222);

    // the CD queue: {fade, start} of the queued track is a pending start,
    // {start, fade} is not
    const short queue[] = {2, 4};
    assert(RoomMusic_InQueue(queue, 2, 4) && !RoomMusic_InQueue(queue, 1, 4));
    assert(RoomMusic_StartQueued(queue, 2, 4, 0x20, 0x20));
    assert(!RoomMusic_StartQueued(queue, 2, 4, 0x20, 0x21));
    assert(!RoomMusic_StartQueued(queue, 2, 2, 0x20, 0x20));
    assert(!RoomMusic_StartQueued(queue, 0, 4, 0x20, 0x20));

    // the hold fade: one step a sample down to 0, and back up to full
    int ramp = 0, gain = 0;
    for (int i = 0; i < CDROOM_HOLD_RAMP; i++) {
        gain = cdroom_hold_gain(1, &ramp);
        assert(gain == CDROOM_HOLD_RAMP - 1 - i);
    }
    assert(cdroom_hold_gain(1, &ramp) == 0);
    assert(cdroom_hold_gain(0, &ramp) == 1);
    for (int i = 0; i < 100; i++) {
        gain = cdroom_hold_gain(0, &ramp);
    }
    assert(gain == CDROOM_HOLD_RAMP && ramp == 0);
    puts("room_music_test OK");
    return 0;
}
