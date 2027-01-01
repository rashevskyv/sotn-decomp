// SPDX-License-Identifier: AGPL-3.0-or-later
// Kills of each bestiary entry: the game keeps the total only.
#include <game.h>
#include <enemies.h>
#include "kill_stats.h"
#include "../st/enemy_lookup.h"

u32 g_KillStats[KILL_ENTRIES];
s32 g_KillLast;
u32 g_BestiaryBought;

void KillStats_Reset(void) {
    memset(g_KillStats, 0, sizeof(g_KillStats));
    g_KillLast = 0;
    g_BestiaryBought = 0;
}

static const u16 saturn_ids[KILL_SATURN] = {
    400, 401, 402, 404, 405, 406, 413, 414, 415,
    416, 417, 418, 420, 421, 423, 424, 425};

int KillStats_SaturnId(int entry) {
    return (u32)(entry - KILL_PS1) < KILL_SATURN ? saturn_ids[entry - KILL_PS1]
                                                 : -1;
}

int KillStats_Entry(int enemyId) {
    int i;

    for (i = 0; i < KILL_SATURN; i++) {
        if (saturn_ids[i] == enemyId) {
            return KILL_PS1 + i;
        }
    }
    if ((u32)enemyId >= LEN(g_testCollEnemyLookup)) {
        return -1;
    }
    return g_testCollEnemyLookup[enemyId] - 1;
}

void KillStats_Count(const Entity* enemy) {
    int e = KillStats_Entry(enemy->enemyId);
    switch (enemy->enemyId) {
    case ENEMY_BLOOD_SKELETON:   // it rises again: never killed
    case ENEMY_GRANFALOON_SHELL: // many pieces: the core is the kill
    case ENEMY_FLYING_ZOMBIE_1:  // the torso half of one zombie
        return;
    case ENEMY_FLYING_ZOMBIE_2: // the legs: the first hit splits the zombie
        if (!enemy->ext.flyingZombie.unk81) {
            return;
        }
        break;
    }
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
