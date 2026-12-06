// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dra.h"
#include <assert.h>
#include <enemies.h>
#include <items.h>

int g_SaturnBalance;
Equipment g_EquipDefs[217 + NUM_SATURN_HAND_ITEMS];
EnemyDef g_EnemyDefs[400];
s8 D_800B0188[12 * 4];

PlayerStatus g_Status;
s32 g_ExpNext[] = {0, 0, 100, 200, 300};

u32 CheckAndDoLevelUp(void);

static void CheckTables(bool saturn) {
    static const u8 items[] = {
        104, 105, 106, 108, 110, 111, 112, 113, 115, 116, 117,
        118, 122, 123, 124, 125, 126, 139, 140, 141, 168,
    };
    static const u8 hitboxes[] = {4, 6, 8, 10, 11};
    static const s8 reach[][5] = {
        {18, 12, 18, 19, 21},
        {23, 17, 28, 30, 30},
    };
    g_SaturnBalance = saturn;
    SaturnBalance_Apply();
    for (size_t i = 0; i < LEN(items); i++) {
        assert(g_EquipDefs[items[i]].enemyInvincibilityFrames ==
               (saturn ? 21 : 14));
    }
    assert(g_EquipDefs[ITEM_JEWEL_SWORD].enemyInvincibilityFrames == 0);
    assert(g_EquipDefs[ITEM_TERMINUS_EST].unk14 == (saturn ? 5 : 2));
    assert(g_EquipDefs[ITEM_MOURNEBLADE].unk14 == (saturn ? 6 : 2));
    assert(g_EquipDefs[ITEM_GREAT_SWORD].lockDuration == (saturn ? 16 : 18));
    for (size_t i = 0; i < LEN(hitboxes); i++) {
        assert(D_800B0188[4 * hitboxes[i]] == reach[saturn][i]);
    }
    assert(g_EnemyDefs[ENEMY_RICHTER].attack == (saturn ? 45 : 25));
    assert(g_EnemyDefs[ENEMY_FIRE_WARG].rareItemDropRate == (saturn ? 8 : 4));
    assert(g_EnemyDefs[ENEMY_SPEAR_GUARD].flags ==
           (saturn ? 0x9A00D410 : 0xAA00D410));
}

static void CheckLevelUp(bool saturn, s32 mp) {
    g_SaturnBalance = saturn;
    g_Status.level = 1;
    g_Status.exp = 200;
    g_Status.mpMax = 20;
    g_Status.mp = mp;

    assert(CheckAndDoLevelUp() == 1);
    assert(g_Status.level == 3);
    assert(g_Status.mpMax >= 28 && g_Status.mpMax <= 30);
    assert(g_Status.mp == (saturn && mp == 20 ? g_Status.mpMax : mp));
}

int main(void) {
    CheckTables(false);
    CheckTables(true);
    CheckTables(false);
    CheckLevelUp(false, 20);
    CheckLevelUp(true, 20);
    CheckLevelUp(true, 19);
    return 0;
}
