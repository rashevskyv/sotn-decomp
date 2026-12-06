// SPDX-License-Identifier: AGPL-3.0-or-later
#include <game.h>
#include <enemies.h>
#include <items.h>

extern Equipment g_EquipDefs[];
extern EnemyDef g_EnemyDefs[];
extern s8 D_800B0188[];

void SaturnBalance_Apply(void) {
    // From sotn-ultimate (renanbianchi), mods/sotn-ultimate/tools/gen_saturn_balance.py: equipment values.
    // Enemy invincibility after a hit with these weapons: 14 -> 21.
    static const u8 weapons[] = {
        ITEM_SWORD_OF_HADOR, ITEM_LUMINUS, ITEM_HARPER, ITEM_GRAM,
        ITEM_MORMEGIL, ITEM_FIREBRAND, ITEM_THUNDERBRAND, ITEM_ICEBRAND,
        ITEM_HOLY_SWORD, ITEM_TERMINUS_EST, ITEM_MARSIL, ITEM_DARK_BLADE,
        ITEM_MOURNEBLADE, ITEM_ALUCARD_SWORD, ITEM_MABLUNG_SWORD,
        ITEM_BADELAIRE, ITEM_SWORD_FAMILIAR, ITEM_OSAFUNE_KATANA,
        ITEM_MASAMUNE, ITEM_MURAMASA, ITEM_ALUCART_SWORD,
    };
    bool saturn = g_SaturnBalance != 0;
    for (size_t i = 0; i < LEN(weapons); i++) {
        g_EquipDefs[weapons[i]].enemyInvincibilityFrames = saturn ? 21 : 14;
    }
    // Terminus Est and Mourneblade slash types: 2 -> 5 and 2 -> 6.
    g_EquipDefs[ITEM_TERMINUS_EST].unk14 = saturn ? 5 : 2;
    g_EquipDefs[ITEM_MOURNEBLADE].unk14 = saturn ? 6 : 2;
    // Great Sword attack lock: 18 -> 16.
    g_EquipDefs[ITEM_GREAT_SWORD].lockDuration = saturn ? 16 : 18;

    // From sotn-ultimate (renanbianchi), mods/sotn-ultimate/src/menu/game_handlers_mod_balance.h: bare-hand hitbox reach.
    // Punch hitbox X offsets 4/6/8/10/11: 18/12/18/19/21 -> 23/17/28/30/30.
    D_800B0188[4 * 4] = saturn ? 23 : 18;
    D_800B0188[6 * 4] = saturn ? 17 : 12;
    D_800B0188[8 * 4] = saturn ? 28 : 18;
    D_800B0188[10 * 4] = saturn ? 30 : 19;
    D_800B0188[11 * 4] = saturn ? 30 : 21;

    // From sotn-ultimate (renanbianchi), mods/sotn-ultimate/tools/gen_saturn_balance.py: enemy values.
    // Boss Richter's attack: 25 -> 45.
    g_EnemyDefs[ENEMY_RICHTER].attack = saturn ? 45 : 25;
    // Fire Warg's rare drop rate: 4 -> 8.
    g_EnemyDefs[ENEMY_FIRE_WARG].rareItemDropRate = saturn ? 8 : 4;
    // Spear Guard's flags: 0xAA00D410 -> 0x9A00D410.
    g_EnemyDefs[ENEMY_SPEAR_GUARD].flags = saturn ? 0x9A00D410 : 0xAA00D410;
}
