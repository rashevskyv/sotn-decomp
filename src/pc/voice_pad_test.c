// SPDX-License-Identifier: AGPL-3.0-or-later
// Cutscene_PadFilter (src/pc/voice.c): with dialogue_skip on, Cross and
// Start belong to the dialogue only while it shows. A script that waits
// outside a text box with no text ahead (the Librarian's room and shop),
// or parked on a flag before its first box (ST0 before Dracula speaks),
// leaves them to the game.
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
    // the Librarian's idle wait and his shop (assets/st/lib/cutscene_data)
    static const u8 parked[] = {CSOP_WAIT_FOR_FLAG,  0,
                                CSOP_PLAY_SOUND,     0,
                                0,                   CSOP_SCRIPT_UNKNOWN_11,
                                CSOP_SCRIPT_SWITCH};
    static const u8 shop[] = {CSOP_SCRIPT_UNKNOWN_11, CSOP_WAIT_FOR_FLAG_RESET,
                              8,  CSOP_SCRIPT_UNKNOWN_23, CSOP_WAIT_FOR_FLAG,
                              13, CSOP_SCRIPT_UNKNOWN_21, CSOP_SCRIPT_UNKNOWN_15};
    // between two boxes: the voice of the last one ends, then text
    static const u8 between[] = {CSOP_SCRIPT_UNKNOWN_11, CSOP_PLAY_SOUND, 0, 0,
                                 CSOP_WAIT_FOR_SOUND,    'A',
                                 CSOP_END_CUTSCENE};
    static const u8 box[] = {'H', 'i', CSOP_WAIT_FOR_FLAG, 1,
                             CSOP_NEXT_DIALOG, CSOP_END_CUTSCENE};
    // ST0: the script waits for Richter at the throne, text after it
    // (assets/st/st0/cutscene_script_psx.yaml)
    static const u8 st0[] = {CSOP_WAIT_FOR_FLAG, 0, CSOP_PLAY_SOUND, 0, 0x81,
                             'D', 'i', 'e', CSOP_END_CUTSCENE};
    Entity e = {0}, dracula = {0};
    e.step = 1;
    e.flags = FLAG_HAS_PRIMS;
    dracula.step = 1;
    dracula.flags = FLAG_HAS_PRIMS;

    // ST0 room 0 before the dialogue: Cross jumps, Start pauses (C168)
    assert(Tap(&dracula, st0, PAD_CROSS) == PAD_CROSS);
    assert(Tap(&dracula, st0, PAD_CROSS) == PAD_CROSS);
    assert(Tap(&dracula, st0, PAD_START) == PAD_START);

    // the Librarian's room: no box, the script waits on flag 0
    assert(Tap(&e, parked, PAD_CROSS) == PAD_CROSS);
    assert(Tap(&e, parked, PAD_START) == PAD_START);
    // the shop menu: A gives Cross there
    assert(Tap(&e, shop, PAD_CROSS) == PAD_CROSS);
    // between boxes: the dialogue keeps Start (no pause)
    assert(Tap(&e, between, PAD_START) == 0);
    g_Timer += 3;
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
