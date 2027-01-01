// SPDX-License-Identifier: AGPL-3.0-or-later
// Easy spells (easy_spells) and the Pocket button (src/pc/simple_spells.c).
#ifndef SIMPLE_SPELLS_H
#define SIMPLE_SPELLS_H
#include <game.h>

enum { EASY_SPELLS_OFF, EASY_SPELLS_LEARNED, EASY_SPELLS_ALL };

extern int g_EasySpells;
extern int g_EasyButton; // the held button: 0..7 as g_Settings.buttonConfig

// Not settings: what the input filter keeps between frames. src/pc/rewind.c
// puts it back with the game.
typedef struct {
    u32 frame;  // g_Timer of the last filtered frame
    u32 room;   // the stage and room of that frame
    u16 prev;   // the buttons really down on that frame
    u16 hidden; // buttons the game does not see until they are let go
    u16 cast;   // second buttons pressed on this frame
    u8 armed;   // the release of the held button does its item or own action
    u8 item;    // use the Pocket item on this frame
    // a tap on the second screen, done by the next frame
    u32 ask_frame; // g_Timer of the tap
    u32 done;      // g_Timer of the last frame that did what was asked
    u8 ask;        // SimpleSpells_Ask: ASK_*, 0 none
    u8 ask_id;     // the spell or the item
    u8 use;        // use this item of the bag on this frame
    u8 tap;        // cast holds a tap, not a button
} SimpleSpells;
extern SimpleSpells g_Simple;

// Right after padTapped is made. sim: the frame plays padSim, not the pad.
void SimpleSpells_Pad(bool sim);       // Alucard
void SimpleSpells_PadHunter(bool sim); // Richter and PSP Maria
void SimpleSpells_Cast(void);          // after the stock special moves
// Richter and PSP Maria: 1 Blade Dash, 2 High Jump, 0 none
int SimpleSpells_Move(bool dashOk, bool jumpOk);
bool SimpleSpells_Cancel(void); // after a rewind; true: an item was due
// The rows of the Magic page, as g_Status.spells: the learned ones, then what
// easy spells cast without that. Returns the count; the save is not touched.
int SimpleSpells_List(u8 list[NUM_SPELLS]);

// The taps of the second screen.
enum { ASK_CAST = 1, ASK_USE, ASK_PUT };
enum {
    CAST_OK,
    CAST_NOT_NOW,
    CAST_NOT_LEARNED,
    CAST_AS_BAT,
    CAST_AS_WOLF,
    CAST_OWN_FORM,
    CAST_NO_MP,
};
int SimpleSpells_Castable(int spell); // by SpellIds: CAST_*
// ASK_CAST a spell, ASK_USE an item of the bag, ASK_PUT an item into the
// Pocket (0 empties it). CAST_OK: stored, done sets g_Simple.done next frame.
int SimpleSpells_Ask(int kind, int id);

// The short combos, for the Magic page, the settings list and the panels:
// two button marks (the order of g_ChButtons) under the live button config.
void SimpleSpells_Marks(SpellIds spell, u8 marks[2]); // Alucard
// the held button and the one that uses the Pocket item with it
void SimpleSpells_ItemMarks(u8 marks[2]);
void SimpleSpells_HighJumpMarks(u8 marks[2]); // Alucard
bool SimpleSpells_UsesR3(void);
// Richter and PSP Maria, move as SimpleSpells_Move. false: no free trigger
bool SimpleSpells_HunterMarks(int move, u8 marks[2]);

#endif
