// SPDX-License-Identifier: AGPL-3.0-or-later
// Kills of each bestiary entry: the game keeps the total only.
#include <game.h>
#include "kill_stats.h"
#include "../st/enemy_lookup.h"

u32 g_KillStats[KILL_ENTRIES];
s32 g_KillLast;

void KillStats_Reset(void) {
    memset(g_KillStats, 0, sizeof(g_KillStats));
    g_KillLast = 0;
}

int KillStats_Entry(int enemyId) {
    if ((u32)enemyId >= LEN(g_testCollEnemyLookup)) {
        return -1;
    }
    return g_testCollEnemyLookup[enemyId] - 1;
}

void KillStats_Count(int enemyId) {
    int e = KillStats_Entry(enemyId);
    if (e >= 0 && e < KILL_ENTRIES) {
        g_KillStats[e]++;
        g_KillLast = e + 1;
    }
}

u32 KillStats_Kills(int entry) {
    return (u32)entry < KILL_ENTRIES ? g_KillStats[entry] : 0;
}

int KillStats_Last(void) {
    // the save can hold anything
    return (u32)(g_KillLast - 1) < KILL_ENTRIES ? g_KillLast - 1 : -1;
}

static bool Bit(int flags, int entry) {
    return (u32)entry < KILL_ENTRIES &&
           (g_CastleFlags[flags + (entry >> 3)] >> (entry & 7) & 1);
}

bool KillStats_Met(int entry) { return Bit(ENEMY_LIST_190, entry); }

bool KillStats_RareFound(int entry) {
    return Bit(ENEMY_LIST_RAREDROP_1B0, entry);
}
