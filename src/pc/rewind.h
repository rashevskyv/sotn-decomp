// SPDX-License-Identifier: AGPL-3.0-or-later
// State rewind (src/pc/rewind.c)
#ifndef REWIND_H
#define REWIND_H

// testSeconds > 0: --rewind-test, the drift test of that many seconds
void Rewind_Init(int testSeconds);
// Before game logic. A nonzero result holds the rendered frame.
int Rewind_OnFrame(void);
// an overlay was opened or closed: the kept seconds are gone. slot names the
// overlay place (stage, servant, weapon hand), name is NULL after a failure
void Rewind_OnLoad(const void* slot, const char* name);
// logged pads drive the game, or the restored frame is held
int Rewind_Busy(void);
// 1: no game logic this frame, the restored frame stays on screen
int Rewind_Hold(void);
// ReadPads, pad 1: logs the buttons the game sees, or gives the logged ones
unsigned short Rewind_Pad(unsigned short pressed);
// A card mutation during rewind is refused. Live writes split replay history.
int Rewind_NoSave(void);
int Rewind_TestFailed(void);

#endif
