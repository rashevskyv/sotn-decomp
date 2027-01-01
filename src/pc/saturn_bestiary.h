// SPDX-License-Identifier: AGPL-3.0-or-later
// The Saturn-only enemies' bestiary entries (kill_stats.h: from KILL_PS1 on):
// their records and pictures, generated from the Saturn disc at build time.
// Only in builds with ENABLE_SATURN_STAGES.
#ifndef SATURN_BESTIARY_H
#define SATURN_BESTIARY_H
#include <game.h>

// fills g_EnemyDefs[id] (400 on): outside the Saturn stages they are empty
void SaturnBestiary_Record(int id);
// 96x112 15-bit pixels, a raw 0 is clear; NULL: not a Saturn-only entry
const u16* SaturnBestiary_Picture(int entry);

#endif
