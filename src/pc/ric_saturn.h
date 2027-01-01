// SPDX-License-Identifier: AGPL-3.0-or-later
// Saturn Richter, the blue coat (RICHTER2): PS1 Richter's moves, other art,
// read from the player's Saturn files (src/pc/ric_saturn.c).
#ifndef RIC_SATURN_H
#define RIC_SATURN_H

extern int g_RicSaturn;     // the coat is what is drawn now
extern int g_RicSaturnSave; // what the save says (kept without the files)

int RicSaturnHere(void); // the three Saturn files are installed
// on: RIC_SATURN_LIVE(). After RIC.BIN, on InitPlayerRic, on F_GAME2's buffer.
void RicSaturn_Sheet(int on);
void RicSaturn_Frames(int on);
void RicSaturn_Game2(int on, void* file, int len);

#define RIC_SATURN_LIVE()                                                     \
    (g_RicSaturn && g_PlayableCharacter == PLAYER_RICHTER &&                  \
     g_DemoMode == Demo_None)

#endif
