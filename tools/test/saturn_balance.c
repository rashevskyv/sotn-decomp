// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dra.h"
#include "../../src/pc/woodland_spell.h"
#include <assert.h>
#include <enemies.h>
#include <items.h>
#include <maria_balance.h>

int g_BalanceSet, g_BalanceToggles;
Equipment g_EquipDefs[WOODLAND_SPELL + 1];
s32 D_8013AEE4;
static bool woodlandAssets;

bool PcSaturnWeapon_PrepareWoodland(void) { return woodlandAssets; }

void CheckWeaponCombo(void);
EnemyDef g_EnemyDefs[400];
Accessory g_AccessoryDefs[90];
s32 g_StatBuffTimers[16];
s8 D_800B0188[12 * 4];

PlayerStatus g_Status;
s32 g_ExpNext[] = {0, 0, 100, 200, 300};

u32 CheckAndDoLevelUp(void);
s32 CalcAttack(u32 equipId, u32 otherEquipId);

long SquareRoot0(long value) {
    assert(value == 0);
    return 0;
}

// One expected Saturn flag per preset, in Port / PS1 / Saturn order.
static const struct {
    BalanceRule rule;
    bool tunable;
    bool saturn[BALANCE_CUSTOM];
} cases[] = {
    {BALANCE_SWORD_IFRAMES, true, {true, false, true}},
    {BALANCE_TERMINUS_EST, true, {false, false, true}},
    {BALANCE_MOURNEBLADE, true, {false, false, true}},
    {BALANCE_GREAT_SWORD, true, {true, false, true}},
    {BALANCE_BARE_HAND, true, {false, false, true}},
    {BALANCE_KNUCKLES, false, {true, false, true}},
    {BALANCE_HOLY_ROD, true, {true, false, true}},
    {BALANCE_STAR_FLAIL, true, {false, false, true}},
    {BALANCE_RUNESWORD, true, {false, false, true}},
    {BALANCE_BAT_PENTAGRAM, true, {false, false, true}},
    {BALANCE_BASILARD, true, {true, false, true}},
    {BALANCE_NUNCHAKU, true, {false, false, true}},
    {BALANCE_JEWEL_SWORD, false, {true, false, true}},
    {BALANCE_RICHTER_ATTACK, false, {true, false, true}},
    {BALANCE_FIRE_WARG_DROP, false, {true, false, true}},
    {BALANCE_SPEAR_GUARD, false, {false, false, true}},
    {BALANCE_CROUCH_BACKDASH, true, {false, false, true}},
    {BALANCE_WING_SMASH, true, {false, false, true}},
    {BALANCE_FULL_MP, false, {true, false, true}},
    {BALANCE_RICHTER_HP, false, {true, false, true}},
    {BALANCE_TIME_STOP, false, {false, false, true}},
    {BALANCE_WOODLAND_SPELL, false, {true, false, true}},
};

static void CheckMariaBalance(BalanceSet set) {
    const MariaBalance* maria = Balance_Maria();
    bool port = set == BALANCE_PORT;

    // A zero attack override reads the original value from the generated table.
    assert(maria->slideKickAttack == (port ? 30 : 0));
    assert(maria->highJumpInvincibility == (port ? 16 : 0));
    assert(maria->bladeDashInvincibility == (port ? 16 : 0));
    assert(maria->bladeDashAttack == (port ? 30 : 0));
    assert(maria->bladeDashWithSubweapon == port);
    assert(maria->bladeDashDoubleTap == port);
    assert(maria->owlAttack == (port ? 24 : 12));
    assert(maria->owlHitCooldown == (port ? 24 : 40));
    assert(maria->dollHitCooldown == (port ? 8 : 16));
    assert(maria->cardinalCrashHitCooldown == (port ? 6 : 28));
    assert(maria->catAttack == (port ? 32 : 15));
    assert(maria->catHitCooldown == (port ? 8 : 16));
    assert(maria->catCrashLimit == (port ? 1800 : 300));
    assert(maria->catCrashHitCooldown == (port ? 8 : 16));
    assert(maria->dragonCrashAttack == (port ? 72 : 24));
    assert(maria->dragonCrashHitCooldown == (port ? 30 : 40));
    assert(maria->turtleFollowsFacing == port);
    assert(maria->turtleShieldLimit == (port ? 1800 : 180));
    assert(maria->turtleCrashHitCooldown == (port ? 16 : 32));
    assert(maria->jumpKickScalesDamage == port);
    assert(maria->jumpKickOffY == (port ? 25 : 21));
    assert(maria->jumpKickHeight == (port ? 8 : 5));
    assert(maria->dragonCrashLimit == (port ? 700 : 300));
    assert(45 * maria->saturnSlideKickNumerator / 2 == (port ? 67 : 45));
    assert(maria->saturnHighJumpInvincibility == (port ? 16 : 4));
    assert(maria->saturnBladeDashEnabled == (port ? 1 : 0));
    assert(80 * maria->saturnBladeDashNumerator / 2 == (port ? 160 : 80));
}

static void CheckTables(unsigned saturn) {
    static const u8 items[] = {
        104, 105, 106, 108, 110, 111, 112, 113, 115, 116, 117,
        118, 122, 123, 124, 125, 126, 139, 140, 141, 168,
    };
    static const u8 hitboxes[] = {4, 6, 8, 10, 11};
    static const s8 reach[][5] = {
        {18, 12, 18, 19, 21},
        {23, 17, 28, 30, 30},
    };
    for (size_t i = 0; i < LEN(items); i++) {
        assert(g_EquipDefs[items[i]].enemyInvincibilityFrames ==
               ((saturn & BALANCE_SWORD_IFRAMES) ? 21 : 14));
    }
    assert(g_EquipDefs[ITEM_JEWEL_SWORD].enemyInvincibilityFrames == 0);
    assert(g_EquipDefs[ITEM_TERMINUS_EST].unk14 ==
           ((saturn & BALANCE_TERMINUS_EST) ? 5 : 2));
    assert(g_EquipDefs[ITEM_MOURNEBLADE].unk14 ==
           ((saturn & BALANCE_MOURNEBLADE) ? 6 : 2));
    assert(g_EquipDefs[ITEM_GREAT_SWORD].lockDuration ==
           ((saturn & BALANCE_GREAT_SWORD) ? 16 : 18));
    for (size_t i = 0; i < LEN(hitboxes); i++) {
        assert(D_800B0188[4 * hitboxes[i]] ==
               reach[!!(saturn & BALANCE_BARE_HAND)][i]);
    }
    assert(g_EnemyDefs[ENEMY_RICHTER].attack ==
           ((saturn & BALANCE_RICHTER_ATTACK) ? 45 : 25));
    assert(g_EnemyDefs[ENEMY_FIRE_WARG].rareItemDropRate ==
           ((saturn & BALANCE_FIRE_WARG_DROP) ? 8 : 4));
    assert(g_EnemyDefs[ENEMY_SPEAR_GUARD].flags ==
           ((saturn & BALANCE_SPEAR_GUARD) ? 0x9A00D410 : 0xAA00D410));
}

static void CheckPspTables(bool port) {
#define CHECK_ENEMY(row, field, ps1, psp)                                       \
    assert(g_EnemyDefs[row].field == (port ? psp : ps1))
    CHECK_ENEMY(148, hitPoints, 200, 100);
    CHECK_ENEMY(113, hitPoints, 5, 20);
    CHECK_ENEMY(113, defense, 100, 20);
    CHECK_ENEMY(113, attackElement, 0x101, 0x21);
    CHECK_ENEMY(37, exp, 600, 300);
    CHECK_ENEMY(104, exp, 111, 777);
    CHECK_ENEMY(392, exp, 1000, 400);
    CHECK_ENEMY(393, exp, 1000, 400);
    CHECK_ENEMY(85, rareItemId, 0xC6, 0x85);
    CHECK_ENEMY(85, uncommonItemId, 0x85, 0x12B);
    CHECK_ENEMY(85, rareItemDropRate, 8, 16);
    CHECK_ENEMY(158, rareItemDropRate, 4, 8);
    CHECK_ENEMY(158, uncommonItemDropRate, 8, 16);
    CHECK_ENEMY(6, weaknesses, 0, 0x20);
    CHECK_ENEMY(162, strengths, 0, 0x20);
    CHECK_ENEMY(31, flags, 0x08603410, 0x08601410);
    CHECK_ENEMY(32, flags, 0x09402410, 0x09400410);
    CHECK_ENEMY(33, flags, 0x8D202000, 0x8D200000);
    CHECK_ENEMY(126, flags, 0x88003410, 0xA8003410);
    CHECK_ENEMY(280, flags, 0x0A003410, 0x08003410);
    CHECK_ENEMY(389, flags, 0x0A403410, 0x08403410);
    CHECK_ENEMY(159, level, 13, 0);
    CHECK_ENEMY(159, exp, 100, 0);
    CHECK_ENEMY(159, rareItemId, 0x11F, 0);
    CHECK_ENEMY(159, uncommonItemId, 0x110, 0);
    CHECK_ENEMY(159, rareItemDropRate, 8, 0);
    CHECK_ENEMY(159, uncommonItemDropRate, 16, 0);
    CHECK_ENEMY(119, attackElement, 0x21, 0x41);
    CHECK_ENEMY(189, attackElement, 0x21, 0x41);
    CHECK_ENEMY(306, attackElement, 0x41, 0x101);
#undef CHECK_ENEMY
    assert(g_EquipDefs[175].attack == (port ? 26 : 15));
}

static void CheckLevelUp(BalanceSet set, s32 mp) {
    Balance_Select(set);
    g_Status.level = 1;
    g_Status.exp = 200;
    g_Status.mpMax = 20;
    g_Status.mp = mp;

    assert(CheckAndDoLevelUp() == 1);
    assert(g_Status.level == 3);
    assert(g_Status.mpMax >= 28 && g_Status.mpMax <= 30);
    assert(
        g_Status.mp == (set != BALANCE_PS1 && mp == 20 ? g_Status.mpMax : mp));
}

static void CheckWoodland(void) {
    g_EquipDefs[ITEM_LEATHER_SHIELD].comboSub = 2;
    g_EquipDefs[0xCB].comboSub = 2; // PS1 Leather Shield spell
    static const unsigned weapons[] = {ITEM_MABLUNG_SWORD, ITEM_SHIELD_ROD};
    for (int assets = 0; assets <= 1; assets++) {
        woodlandAssets = assets;
        const BalanceSet sets[] = {BALANCE_PORT, BALANCE_SATURN, BALANCE_PS1};
        for (int i = 0; i < LEN(sets); i++) {
            Balance_Select(sets[i]);
            const bool active = assets && sets[i] != BALANCE_PS1;
            assert(Balance_WoodlandActive() == active);
            assert(g_EquipDefs[ITEM_WOODLAND_SHIELD].comboSub ==
                   (active ? 0x4000 : 2));
            assert(g_EquipDefs[WOODLAND_SPELL].weaponId == (active ? 61 : 0));
            assert(g_EquipDefs[WOODLAND_SPELL].mpUsage == (active ? 30 : 0));
            for (int j = 0; j < LEN(weapons); j++) {
                assert(g_EquipDefs[weapons[j]].comboMain ==
                       (active ? 0x7FFE : 0x3FFE));
                for (int hand = 0; hand < 2; hand++) {
                    g_Status.equipment[hand] = ITEM_WOODLAND_SHIELD;
                    g_Status.equipment[1 - hand] = weapons[j];
                    CheckWeaponCombo();
                    assert(
                        (u32)D_8013AEE4 ==
                        ((active ? WOODLAND_SPELL : 0xCB) | ((u32)hand << 31)));
                }
            }
        }
    }
    g_Status.equipment[0] = g_Status.equipment[1] = 0;
}

int main(void) {
    CheckWoodland();
    static const int gems[] = {1, 3, 6, 10, 16, 23, 32};

    g_EquipDefs[ITEM_JEWEL_SWORD].attack = 10;
    g_EquipDefs[ITEM_GREAT_SWORD].attack = 10;
    g_Status.equipment[ACCESSORY_1_SLOT] = ITEM_TURQUOISE;
    g_Status.equipment[ACCESSORY_2_SLOT] = ITEM_DIAMOND;
    for (BalanceSet set = BALANCE_PORT; set < BALANCE_CUSTOM; set++) {
        Balance_Select(set);
        assert(Balance_DisplayedSet() == set);
        unsigned expected = 0;
        for (size_t i = 0; i < LEN(cases); i++) {
            if (cases[i].saturn[set]) {
                expected |= cases[i].rule;
            }
            assert(Balance_UsesSaturn(cases[i].rule) == cases[i].saturn[set]);
        }
        CheckTables(expected);
        CheckPspTables(set == BALANCE_PORT);
        for (size_t i = 0; i < LEN(gems); i++) {
            assert(Balance_JewelBonus(ITEM_ZIRCON + i) ==
                   (set == BALANCE_PS1 ? 0 : gems[i]));
        }
        assert(Balance_JewelBonus(ITEM_ZIRCON - 1) == 0);
        assert(Balance_JewelBonus(ITEM_DIAMOND + 1) == 0);
        assert(
            CalcAttack(ITEM_JEWEL_SWORD, 0) == (set == BALANCE_PS1 ? 10 : 48));
        assert(CalcAttack(ITEM_GREAT_SWORD, 0) == 10);

        for (size_t i = 0; i < LEN(cases); i++) {
            Balance_Toggle(cases[i].rule);
            assert(Balance_DisplayedSet() ==
                   (cases[i].tunable ? BALANCE_CUSTOM : set));
            unsigned toggled =
                expected ^ (cases[i].tunable ? cases[i].rule : 0);
            for (size_t j = 0; j < LEN(cases); j++) {
                assert(Balance_UsesSaturn(cases[j].rule) ==
                       ((toggled & cases[j].rule) != 0));
            }
            CheckTables(toggled);
            CheckPspTables(set == BALANCE_PORT);
            Balance_Select(set);
            assert(Balance_DisplayedSet() == set);
            CheckTables(expected);
        }
        // Start from PSP values before checking each transition back to PS1.
        Balance_Select(BALANCE_PORT);
        CheckPspTables(true);
        Balance_Select(set);
        CheckPspTables(set == BALANCE_PORT);
        CheckLevelUp(set, 20);
        CheckLevelUp(set, 19);
    }
    const BalanceSet mariaSets[] = {
        BALANCE_PS1, BALANCE_PORT, BALANCE_PS1, BALANCE_SATURN,
        BALANCE_PORT, BALANCE_SATURN,
    };
    for (size_t i = 0; i < LEN(mariaSets); i++) {
        Balance_Select(mariaSets[i]);
        CheckMariaBalance(mariaSets[i]);
        Balance_Toggle(BALANCE_WING_SMASH);
        assert(Balance_DisplayedSet() == BALANCE_CUSTOM);
        CheckMariaBalance(mariaSets[i]);
    }
    return 0;
}
