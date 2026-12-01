// SPDX-License-Identifier: AGPL-3.0-or-later
// State rewind (src/pc/rewind.c)
#ifndef REWIND_H
#define REWIND_H

// testSeconds > 0: --rewind-test, the drift test of that many seconds
void Rewind_Init(int testSeconds);
// every vsync, after Replay_OnFrame
void Rewind_OnFrame(void);
// an overlay was opened or closed: the kept seconds are gone. slot names the
// overlay place (stage, servant, weapon hand), name is NULL after a failure
void Rewind_OnLoad(const void* slot, const char* name);
// logged pads drive the game, or the restored frame is held
int Rewind_Busy(void);
// 1: no game logic this frame, the restored frame stays on screen
int Rewind_Hold(void);
// ReadPads, pad 1: logs the buttons the game sees, or gives the logged ones
unsigned short Rewind_Pad(unsigned short pressed);
// a memory card write is about to happen: 1 = refuse it (never while
// rewinding). The kept seconds are dropped, so no replay repeats a write
int Rewind_NoSave(void);
int Rewind_TestFailed(void);

#endif
