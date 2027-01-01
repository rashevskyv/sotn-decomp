// SPDX-License-Identifier: AGPL-3.0-or-later
// Kill counts: the table against the librarian's list, counting, and the
// save (saturn_items.c). tools/test/run.py t_kill_stats.
#include <game.h>
#include <enemies.h>
#include <assert.h>
#include <stdio.h>
#include "pc.h"
#include "kill_stats.h"

u8 g_CastleFlags[0x300];
u32 g_QuickItem;
u8 g_Playthrough[8];
PlayerStatus g_Status;
bool QuickItem_Eligible(u32 id) { return false; }
bool Saturn_Installed(void) { return false; }

static void Kill(int enemyId, int split) {
    static Entity e;
    e.enemyId = enemyId;
    e.ext.flyingZombie.unk81 = split;
    KillStats_Count(&e);
}

int main(void) {
    static u8 card[0x2000];
    PlayerStatusPs1 ps1;
    PlayerStatus out;
    u16 list[KILL_PS1 + 1];
    FILE* f = fopen("src/st/lib/e_shop.c", "rb");
    static char src[1 << 20];
    char* p;
    int i, n = 0;

    // every entry of D_us_80180E90 maps back to itself
    assert(f);
    src[fread(src, 1, sizeof(src) - 1, f)] = 0;
    fclose(f);
    p = strstr(src, "D_us_80180E90[] = {");
    assert(p);
    for (p = strchr(p, '{') + 1; *p != '}'; p++) {
        if (p[0] == '0' && p[1] == 'x') {
            assert(n <= KILL_PS1);
            list[n++] = strtol(p, &p, 16);
            p--;
        }
    }
    assert(n == KILL_PS1);
    for (i = 0; i < n; i++) {
        if (KillStats_Entry(list[i]) != i) {
            printf("entry %d id 0x%X -> %d\n", i, list[i],
                   KillStats_Entry(list[i]));
            return 1;
        }
    }
    // then the Saturn-only ones; 403 (a projectile) and 408 (no room): none
    for (i = KILL_PS1; i < KILL_ENTRIES; i++) {
        assert(KillStats_Entry(KillStats_SaturnId(i)) == i);
    }
    assert(KillStats_Entry(400) == KILL_PS1 &&
           KillStats_Entry(425) == KILL_ENTRIES - 1);
    assert(KillStats_Entry(403) == -1 && KillStats_Entry(408) == -1 &&
           KillStats_Entry(-1) == -1);
    assert(KillStats_SaturnId(KILL_PS1 - 1) == -1 &&
           KillStats_SaturnId(KILL_ENTRIES) == -1);

    assert(KillStats_Last() == -1);
    Kill(list[5], 0);
    Kill(list[5], 0);
    Kill(list[145], 0);
    Kill(list[5], 0);
    Kill(403, 0); // no entry: the last one stays
    assert(KillStats_Last() == 5 && KillStats_Kills(5) == 3 &&
           KillStats_Kills(145) == 1 && KillStats_Kills(146) == 0);
    // a boss without FLAG_UNK_1000
    Kill(ENEMY_DOPPLEGANGER10, 0);
    assert(KillStats_Last() == KillStats_Entry(ENEMY_DOPPLEGANGER10));
    // not a kill of their entry
    Kill(ENEMY_BLOOD_SKELETON, 0);
    Kill(ENEMY_GRANFALOON_SHELL, 0);
    Kill(ENEMY_FLYING_ZOMBIE_1, 1);
    Kill(ENEMY_FLYING_ZOMBIE_2, 0);
    assert(KillStats_Last() == KillStats_Entry(ENEMY_DOPPLEGANGER10));
    i = KillStats_Entry(ENEMY_FLYING_ZOMBIE_2);
    assert(KillStats_Kills(i) == 0);
    Kill(ENEMY_FLYING_ZOMBIE_2, 1);
    assert(KillStats_Kills(i) == 1 && KillStats_Last() == i);
    Kill(list[5], 0);
    Kill(list[5], 0);
    assert(KillStats_Kills(5) == 5);
    KillStats_Reset();
    Kill(list[5], 0);
    Kill(list[5], 0);
    Kill(list[145], 0);
    Kill(list[5], 0);

    g_CastleFlags[ENEMY_LIST_190 + 1] = 4;
    assert(KillStats_Met(10) && !KillStats_Met(9) && !KillStats_RareFound(10));

    Kill(418, 0);
    Kill(425, 0);
    Kill(list[5], 0);
    g_KillStats[5]--; // 3 again, and the last one
    Status_ToPs1(&ps1, &g_Status, card + sizeof(SaveData));
    KillStats_Reset();
    Status_FromPs1(&out, &ps1, card + sizeof(SaveData));
    assert(KillStats_Kills(5) == 3 && KillStats_Kills(145) == 1 &&
           KillStats_Last() == 5);
    assert(KillStats_Kills(KillStats_Entry(418)) == 1 &&
           KillStats_Kills(KILL_ENTRIES - 1) == 1);
    Status_FromPs1(&out, &ps1, NULL); // a PS1 save
    assert(KillStats_Kills(5) == 0 && KillStats_Last() == -1);
    Kill(list[5], 0);
    memset(card, 0, sizeof(card)); // a save from before the counts
    Status_FromPs1(&out, &ps1, card + sizeof(SaveData));
    assert(KillStats_Kills(5) == 0 && KillStats_Last() == -1);
    puts("kill_stats_test ok");
    return 0;
}
