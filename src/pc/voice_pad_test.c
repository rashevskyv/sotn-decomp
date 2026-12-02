// SPDX-License-Identifier: AGPL-3.0-or-later
// Cutscene_PadFilter (src/pc/voice.c): with dialogue_skip on, Cross and
// Start belong to the dialogue only while it shows. A script parked on a
// cutscene flag outside a text box (the Librarian's room and shop) leaves
// them to the game.
#include <assert.h>
#include <game.h>
#include <cutscene.h>

u32 g_Timer = 100;
Stages g_StageId;
GameState g_GameState;
int g_DialogSkip = 1;
int VSync(int mode) { return 0; }
s32 Cutscene_VoiceClip(s32* start) { return 0; }

// one frame of the cutscene entity at script, then a tap of bits; the
// bits the game gets
static u32 Tap(Entity* e, const u8* script, u32 bits) {
    Pad pad = {0}, up = {0};
    Cutscene_TrySkip(e, script, false);
    g_Timer++;
    pad.pressed = pad.tapped = bits;
    Cutscene_PadFilter(&pad);
    Cutscene_PadFilter(&up);
    return pad.tapped;
}

int main(void) {
    static const u8 parked[] = {CSOP_WAIT_FOR_FLAG, 0};
    static const u8 box[] = {'H', 'i', CSOP_WAIT_FOR_FLAG, 1,
                             CSOP_NEXT_DIALOG};
    Entity e = {0};
    e.step = 1;
    e.flags = FLAG_HAS_PRIMS;

    // the Librarian's room: no box, the script waits on flag 0
    assert(Tap(&e, parked, PAD_CROSS) == PAD_CROSS);
    assert(Tap(&e, parked, PAD_START) == PAD_START);
    // a box typing: the dialogue takes them
    assert(Tap(&e, box + 1, PAD_CROSS) == 0);
    assert(Tap(&e, box + 1, PAD_START) == 0);
    // a flag wait inside a typed box is still the dialogue
    Cutscene_CharTimer(2, box + 1);
    assert(Tap(&e, box + 2, PAD_CROSS) == 0);
    // after the box, parked again: the game's (the filter holds 2 frames)
    g_Timer += 3;
    assert(Tap(&e, parked, PAD_CROSS) == PAD_CROSS);
    return 0;
}
