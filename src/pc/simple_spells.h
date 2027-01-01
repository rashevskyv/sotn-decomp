// SPDX-License-Identifier: AGPL-3.0-or-later
// Easy spells (easy_spells) and the Pocket button (src/pc/simple_spells.c).
#ifndef SIMPLE_SPELLS_H
#define SIMPLE_SPELLS_H
#include <game.h>

enum { EASY_SPELLS_OFF, EASY_SPELLS_LEARNED, EASY_SPELLS_ALL };

extern int g_EasySpells;

// Not settings: what the input filter keeps between frames. src/pc/rewind.c
// puts it back with the game.
typedef struct {
    u32 frame;  // g_Timer of the last filtered frame
    u32 room;   // the stage and room of that frame
    u16 prev;   // the buttons really down on that frame
    u16 hidden; // buttons the game does not see until they are let go
    u16 cast;   // second buttons pressed on this frame
    u8 armed;   // the release of the Pocket button uses the item
    u8 item;    // use the Pocket item on this frame
} SimpleSpells;
extern SimpleSpells g_Simple;

// Right after padTapped is made. sim: the frame plays padSim, not the pad.
void SimpleSpells_Pad(bool sim);       // Alucard
void SimpleSpells_PadHunter(bool sim); // Richter and PSP Maria
void SimpleSpells_Cast(void);          // after the stock special moves
// Richter and PSP Maria: 1 Blade Dash, 2 High Jump, 0 none
int SimpleSpells_Move(bool dashOk, bool jumpOk);
bool SimpleSpells_Cancel(void); // after a rewind; true: an item was due

// The short combos, for the Magic page, the settings list and the panels:
// two button marks (the order of g_ChButtons) under the live button config.
void SimpleSpells_Marks(SpellIds spell, u8 marks[2]); // Alucard
// Richter and PSP Maria, move as SimpleSpells_Move. false: no free trigger
bool SimpleSpells_HunterMarks(int move, u8 marks[2]);

#endif
