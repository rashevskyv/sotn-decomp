// SPDX-License-Identifier: AGPL-3.0-or-later
// Kills of each bestiary entry and the last monster killed (kill_stats.c). An
// entry is the index of the librarian's Enemy list (D_us_80180E90).
#ifndef KILL_STATS_H
#define KILL_STATS_H
#include <game.h>

#define KILL_PS1 146 // the PS1 list's entries
// then the Saturn-only enemies that have a record, a name and a room here, in
// the order of their ids (on the Saturn each has its own entry too,
// src/saturn/game/cfgrw4.c). 408 (Maria) has no room in the port.
#define KILL_SATURN 17
#define KILL_ENTRIES (KILL_PS1 + KILL_SATURN)

// saved after SaveData (saturn_items.c), rolled back by rewind.c
extern u32 g_KillStats[KILL_ENTRIES];
extern s32 g_KillLast; // entry + 1 of the last monster killed, 0: none; saved too
// the librarian's one-time purchase (bestiary.h), kept with the counts
extern u32 g_BestiaryBought;

void KillStats_Reset(void);
// collision.h: an entity lost its last HP. Not the rule of g_Status.killCount:
// every monster of the list counts, once for each one killed.
void KillStats_Count(const Entity* enemy);

// for the panels
int KillStats_Entry(int enemyId); // -1: not in the bestiary
// the record id of a Saturn-only entry (entry >= KILL_PS1)
int KillStats_SaturnId(int entry);
u32 KillStats_Kills(int entry);
int KillStats_Last(void);         // the last killed entry, -1: none yet
bool KillStats_Met(int entry);    // the librarian knows its name
bool KillStats_RareFound(int entry);

#endif
