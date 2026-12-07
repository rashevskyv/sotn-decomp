// SPDX-License-Identifier: AGPL-3.0-or-later
#ifdef PLATFORM_PSYZ
#include <game.h>
#include <enemies.h>
#include <items.h>
#include <maria_balance.h>

extern Equipment g_EquipDefs[];
extern EnemyDef g_EnemyDefs[];
extern s8 D_800B0188[];

// Each bit selects the Saturn value for one block B row.
#define TUNABLE_RULES                                                          \
    (BALANCE_SWORD_IFRAMES | BALANCE_TERMINUS_EST | BALANCE_MOURNEBLADE |      \
     BALANCE_GREAT_SWORD | BALANCE_BARE_HAND | BALANCE_HOLY_ROD |              \
     BALANCE_STAR_FLAIL | BALANCE_RUNESWORD | BALANCE_BAT_PENTAGRAM |          \
     BALANCE_BASILARD | BALANCE_NUNCHAKU | BALANCE_CROUCH_BACKDASH |           \
     BALANCE_WING_SMASH)

static const unsigned set_rules[BALANCE_CUSTOM] = {
    [BALANCE_PORT] =
        BALANCE_SWORD_IFRAMES | BALANCE_GREAT_SWORD | BALANCE_KNUCKLES |
        BALANCE_HOLY_ROD | BALANCE_BASILARD | BALANCE_JEWEL_SWORD |
        BALANCE_RICHTER_ATTACK | BALANCE_FIRE_WARG_DROP | BALANCE_FULL_MP |
        BALANCE_RICHTER_HP,
    [BALANCE_PS1] = 0,
    [BALANCE_SATURN] =
        TUNABLE_RULES | BALANCE_KNUCKLES | BALANCE_JEWEL_SWORD |
        BALANCE_RICHTER_ATTACK | BALANCE_FIRE_WARG_DROP | BALANCE_SPEAR_GUARD |
        BALANCE_FULL_MP | BALANCE_RICHTER_HP | BALANCE_TIME_STOP,
};

const MariaBalance* Balance_Maria(void) {
    static const MariaBalance original = {
        .highJumpInvincibility = 0,
        .bladeDashInvincibility = 0,
        .bladeDashWithSubweapon = 0,
        .owlAttack = 12,
        .owlHitCooldown = 40,
        .dollHitCooldown = 16,
        .cardinalCrashHitCooldown = 28,
        .catAttack = 15,
        .catHitCooldown = 16,
        .catCrashLimit = 301,
        .catCrashHitCooldown = 16,
        .dragonCrashAttack = 24,
        .dragonCrashHitCooldown = 40,
        .turtleFollowsFacing = 0,
        .turtleShieldLimit = 180,
        .turtleCrashHitCooldown = 32,
        .jumpKickScalesDamage = 0,
        .jumpKickOffY = 21,
        .jumpKickHeight = 5,
        .dragonCrashLimit = 300,
        .saturnSlideKickNumerator = 2,
        .saturnHighJumpInvincibility = 4,
    };
    static const MariaBalance port = {
        .slideKickAttack = 30,            // D1: generated 20 -> 30.
        .highJumpInvincibility = 16,      // D2: 0 -> 16 frames.
        .bladeDashInvincibility = 16,     // D3: 0 -> 16 frames.
        .bladeDashAttack = 30,            // D4: generated 15 -> 30.
        .bladeDashWithSubweapon = 1,      // D5: blocked -> allowed.
        .owlAttack = 24,                  // D6: 12 -> 24.
        .owlHitCooldown = 24,             // D7: 40 -> 24 frames.
        .dollHitCooldown = 8,             // D8: 16 -> 8 frames.
        .cardinalCrashHitCooldown = 6,    // D9: 28 -> 6 frames.
        .catAttack = 32,                  // D10: attack 15 -> 32, cooldown 16 -> 8.
        .catHitCooldown = 8,
        .catCrashLimit = 1800,            // D11: timer > 300 -> timer >= 1800.
        .catCrashHitCooldown = 8,         // D12: 16 -> 8 frames.
        .dragonCrashAttack = 72,          // D13: attack 24 -> 72, cooldown 40 -> 30.
        .dragonCrashHitCooldown = 30,
        .turtleFollowsFacing = 1,         // D14: on spawn -> each frame.
        .turtleShieldLimit = 1800,        // D15: 180 -> 1800 frames.
        .turtleCrashHitCooldown = 16,     // D16: 32 -> 16 frames.
        .jumpKickScalesDamage = 1,        // D17: flat 30 -> 30/60 by castle.
        .jumpKickOffY = 25,               // D18: offset 21 -> 25, height 5 -> 8.
        .jumpKickHeight = 8,
        .dragonCrashLimit = 700,          // H1: timer > 300 -> timer > 700.
        .saturnSlideKickNumerator = 3,    // E1: 2/2 -> 3/2 of PRG attack (45 -> 67).
        .saturnHighJumpInvincibility = 16, // E2: 4 -> 16 frames.
    };
    return g_BalanceSet == BALANCE_PORT ? &port : &original;
}

bool Balance_UsesSaturn(BalanceRule rule) {
    unsigned rules = set_rules[g_BalanceSet];
    if (g_BalanceToggles >= 0) {
        rules = (rules & ~TUNABLE_RULES) | (g_BalanceToggles & TUNABLE_RULES);
    }
    return (rules & rule) != 0;
}

BalanceSet Balance_DisplayedSet(void) {
    return g_BalanceToggles < 0 ? g_BalanceSet : BALANCE_CUSTOM;
}

void Balance_Select(BalanceSet set) {
    g_BalanceSet = set;
    g_BalanceToggles = -1;
    Balance_Apply();
}

void Balance_Toggle(BalanceRule rule) {
    if ((rule & TUNABLE_RULES) == 0) {
        return;
    }
    if (g_BalanceToggles < 0) {
        g_BalanceToggles = set_rules[g_BalanceSet] & TUNABLE_RULES;
    }
    g_BalanceToggles ^= rule & TUNABLE_RULES;
    Balance_Apply();
}

// From sotn-ultimate (renanbianchi), src/dra/menu.c: sum the two equipped gems.
// Jewel Sword attack bonus per gem: PS1 0, Saturn 1/3/6/10/16/23/32.
int Balance_JewelBonus(unsigned accessory) {
    static const u8 bonus[] = {1, 3, 6, 10, 16, 23, 32};
    unsigned gem = accessory - ITEM_ZIRCON;
    return gem < LEN(bonus) && Balance_UsesSaturn(BALANCE_JEWEL_SWORD)
               ? bonus[gem]
               : 0;
}

void Balance_Apply(void) {
    // From sotn-ultimate (renanbianchi),
    // mods/sotn-ultimate/tools/gen_saturn_balance.py: equipment values. Enemy
    // invincibility after a hit with these weapons: 14 -> 21.
    static const u8 weapons[] = {
        ITEM_SWORD_OF_HADOR, ITEM_LUMINUS,        ITEM_HARPER,
        ITEM_GRAM,           ITEM_MORMEGIL,       ITEM_FIREBRAND,
        ITEM_THUNDERBRAND,   ITEM_ICEBRAND,       ITEM_HOLY_SWORD,
        ITEM_TERMINUS_EST,   ITEM_MARSIL,         ITEM_DARK_BLADE,
        ITEM_MOURNEBLADE,    ITEM_ALUCARD_SWORD,  ITEM_MABLUNG_SWORD,
        ITEM_BADELAIRE,      ITEM_SWORD_FAMILIAR, ITEM_OSAFUNE_KATANA,
        ITEM_MASAMUNE,       ITEM_MURAMASA,       ITEM_ALUCART_SWORD,
    };
    bool swordIframes = Balance_UsesSaturn(BALANCE_SWORD_IFRAMES);
    bool bareHand = Balance_UsesSaturn(BALANCE_BARE_HAND);
    for (size_t i = 0; i < LEN(weapons); i++) {
        g_EquipDefs[weapons[i]].enemyInvincibilityFrames =
            swordIframes ? 21 : 14;
    }
    // Terminus Est and Mourneblade slash types: 2 -> 5 and 2 -> 6.
    g_EquipDefs[ITEM_TERMINUS_EST].unk14 =
        Balance_UsesSaturn(BALANCE_TERMINUS_EST) ? 5 : 2;
    g_EquipDefs[ITEM_MOURNEBLADE].unk14 =
        Balance_UsesSaturn(BALANCE_MOURNEBLADE) ? 6 : 2;
    // Great Sword attack lock: 18 -> 16.
    g_EquipDefs[ITEM_GREAT_SWORD].lockDuration =
        Balance_UsesSaturn(BALANCE_GREAT_SWORD) ? 16 : 18;

    // From sotn-ultimate (renanbianchi),
    // mods/sotn-ultimate/src/menu/game_handlers_mod_balance.h: bare-hand hitbox
    // reach. Punch hitbox X offsets 4/6/8/10/11: 18/12/18/19/21 ->
    // 23/17/28/30/30.
    D_800B0188[4 * 4] = bareHand ? 23 : 18;
    D_800B0188[6 * 4] = bareHand ? 17 : 12;
    D_800B0188[8 * 4] = bareHand ? 28 : 18;
    D_800B0188[10 * 4] = bareHand ? 30 : 19;
    D_800B0188[11 * 4] = bareHand ? 30 : 21;

    // From sotn-ultimate (renanbianchi),
    // mods/sotn-ultimate/tools/gen_saturn_balance.py: enemy values. Boss
    // Richter's attack: 25 -> 45.
    g_EnemyDefs[ENEMY_RICHTER].attack =
        Balance_UsesSaturn(BALANCE_RICHTER_ATTACK) ? 45 : 25;
    // Fire Warg's rare drop rate: 4 -> 8.
    g_EnemyDefs[ENEMY_FIRE_WARG].rareItemDropRate =
        Balance_UsesSaturn(BALANCE_FIRE_WARG_DROP) ? 8 : 4;
    // Spear Guard's flags: 0xAA00D410 -> 0x9A00D410.
    g_EnemyDefs[ENEMY_SPEAR_GUARD].flags =
        Balance_UsesSaturn(BALANCE_SPEAR_GUARD) ? 0x9A00D410 : 0xAA00D410;
}
#endif
