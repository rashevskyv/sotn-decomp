// SPDX-License-Identifier: AGPL-3.0-or-later
// C224: the door side, the mix of the settings, the music stage and the reverb
// (psyz cdroom.h). Run by tools/test/run.py.
#undef NDEBUG
#include "room_music.h"
#include "../../tools/psyz/psyz/include/psyz/cdroom.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static PsyzCdRoom room;

// peak of each side over the second half second of a square wave
static void Run(int volume, int muffle, int pan, int period, int amp,
                int* peak_l, int* peak_r) {
    *peak_l = *peak_r = 0;
    for (int i = 0; i < 44100; i++) {
        const int in = (i / (period / 2)) & 1 ? -amp : amp;
        int l = in, r = in;
        cdroom_music(&room.music, volume, muffle, pan, &l, &r);
        assert(l >= -32768 && l <= 32767 && r >= -32768 && r <= 32767);
        if (i >= 22050) {
            *peak_l = abs(l) > *peak_l ? abs(l) : *peak_l;
            *peak_r = abs(r) > *peak_r ? abs(r) : *peak_r;
        }
    }
}

int main(void) {
    int l, r, low, high;
    // the side is the door he came through, also in a room far in the area
    assert(RoomMusic_EntrySide(0x08) == -1 && RoomMusic_EntrySide(0xF8) == 1);
    assert(RoomMusic_EntrySide(0x1208) == -1);

    // a teleport chamber: the side of its one neighbour (WRP cells)
    int n = RoomMusic_Neighbour(40, 40, 12, 39, 12, 39, 12);
    n |= RoomMusic_Neighbour(40, 40, 12, 38, 12, 38, 12); // its teleport row
    n |= RoomMusic_Neighbour(40, 40, 12, 41, 13, 41, 13); // another map row
    assert(RoomMusic_DoorSide(n) == -1);
    assert(RoomMusic_DoorSide(
               RoomMusic_Neighbour(59, 59, 17, 60, 17, 60, 17)) == 1);
    n = RoomMusic_Neighbour(39, 39, 12, 38, 12, 38, 12) |
        RoomMusic_Neighbour(39, 39, 12, 40, 12, 40, 12);
    assert(RoomMusic_DoorSide(n) == 0); // the corridor is not a chamber

    // the mix, with the default settings
    const RoomMix set = {60, 80, 60, 60, 1, 1, 40};
    RoomSound s = RoomMusic_Mix(&set, 0, 0, 0, 0, 0, 1, 0); // walking
    assert(s.volume == CDROOM_FULL && !s.muffle && !s.pan && !s.reverb);
    s = RoomMusic_Mix(&set, 1, 0, 0, 0, 0, 1, 0); // pause
    assert(s.volume == 153 && s.muffle == 256 && !s.pan && !s.reverb);
    s = RoomMusic_Mix(&set, 0, 1, 0, 0, 0, 1, 0); // map
    assert(s.volume == 204 && s.muffle == 128 && !s.pan && !s.reverb);
    s = RoomMusic_Mix(&set, 0, 0, 1, 0, 1, -1, 0); // save room
    assert(s.volume == 153 && s.muffle == 256 && s.pan == -127 &&
           s.reverb == 102);
    s = RoomMusic_Mix(&set, 0, 0, 0, 1, 1, 1, 0); // teleport chamber
    assert(s.volume == 153 && s.muffle == 256 && s.pan == 127 &&
           s.reverb == 102);
    assert(RoomMusic_Mix(&set, 0, 0, 0, 1, 1, 1, 1).pan == 0); // mono
    // a save room after a load: no music side, the effects have the room
    s = RoomMusic_Mix(&set, 0, 0, 0, 0, 1, 1, 0);
    assert(s.volume == CDROOM_FULL && !s.muffle && !s.pan && s.reverb == 102);
    // two places: the quieter wins; teleport music off beats all
    const RoomMix other = {30, 80, 60, 60, 0, 0, 0};
    assert(RoomMusic_Mix(&other, 1, 0, 1, 0, 1, 1, 0).volume == 30 * 256 / 100);
    s = RoomMusic_Mix(&other, 0, 0, 0, 1, 1, 1, 0);
    assert(s.volume == 0 && !s.muffle && !s.reverb);

    // music at rest: bit exact
    l = 12345, r = -23456;
    cdroom_music(&room.music, CDROOM_FULL, 0, 0, &l, &r);
    assert(l == 12345 && r == -23456);

    // the fade starts at the input, one small step a frame
    l = r = 10000;
    cdroom_music(&room.music, 0, 0, 0, &l, &r);
    assert(abs(l - 10000) < 5);
    Run(CDROOM_FULL / 2, 0, 0, 100, 10000, &l, &r);
    assert(l == 5000 && r == 5000); // volume only: no filter

    // muffled: high notes much more than low notes
    Run(CDROOM_FULL, CDROOM_FULL, 0, 400, 16000, &low, &r); // 110 Hz
    Run(CDROOM_FULL, CDROOM_FULL, 0, 8, 16000, &high, &r);  // 5.5 kHz
    assert(low > 12000 && low <= 16000);
    assert(high < low / 4);

    // the far side is quieter: left is channel 0 of the SPU output
    Run(CDROOM_FULL, 0, 127, 400, 16000, &l, &r);
    assert(l < r / 3);
    Run(CDROOM_FULL, 0, -127, 400, 16000, &l, &r); // moves across in 0.74 s
    Run(CDROOM_FULL, 0, -127, 400, 16000, &l, &r);
    assert(r < l / 3);

    // a panned source folds to mono: a far-side instrument keeps the side
    int peak_l = 0, peak_r = 0;
    for (int i = 0; i < 22050; i++) {
        l = 0, r = (i / 200) & 1 ? -16000 : 16000;
        cdroom_music(&room.music, CDROOM_FULL, 0, -127, &l, &r);
        peak_l = abs(l) > peak_l ? abs(l) : peak_l;
        peak_r = abs(r) > peak_r ? abs(r) : peak_r;
    }
    assert(peak_l > 1000 && peak_r < peak_l / 2);

    // back to rest: bit exact again
    Run(CDROOM_FULL, 0, 0, 400, 32767, &l, &r);
    l = 111, r = -222;
    cdroom_music(&room.music, CDROOM_FULL, 0, 0, &l, &r);
    assert(l == 111 && r == -222);

    // the reverb: off, the sum is the dry sound
    static PsyzRoomReverb rv;
    l = 12345, r = -23456;
    cdroom_reverb(&rv, 0, 0, l, r, &l, &r);
    assert(l == 12345 && r == -23456 && !rv.n);
    // on: the wet part comes in with no jump
    for (int i = 0; i < CDROOM_ONE; i++) {
        l = r = 0;
        cdroom_reverb(&rv, 102, 0, 0, 0, &l, &r);
        assert(!l && !r);
    }
    assert(rv.amount == 102 * 64);
    // an effect passes dry at full level (the first echo is 25 ms later) and
    // leaves a tail
    int tail = 0;
    for (int i = 0; i < 8000; i++) {
        const int click = i < 100 ? 20000 : 0;
        l = click, r = click;
        cdroom_reverb(&rv, 102, 0, click, click, &l, &r);
        assert(i >= 1100 || (l == click && r == click));
        tail += i > 1100 && (l || r);
    }
    assert(tail > 1000);
    // mono: one wet part on both sides, also from a one-sided sound
    for (int i = 0; i < 4000; i++) {
        l = r = 0;
        cdroom_reverb(&rv, 102, 1, i < 100 ? 20000 : 0, 0, &l, &r);
        assert(l == r);
    }
    // off: the wet part fades in steps and the tail is dropped
    const int was = rv.amount;
    l = r = 0;
    cdroom_reverb(&rv, 0, 0, 0, 0, &l, &r);
    assert(rv.amount == was - 1);
    for (int i = 0; i < CDROOM_ONE; i++) {
        cdroom_reverb(&rv, 0, 0, 30000, 30000, &l, &r);
    }
    assert(!rv.amount && !rv.n && !rv.comb[0][0][100]);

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
