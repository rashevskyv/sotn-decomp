// SPDX-License-Identifier: AGPL-3.0-or-later
#include <game.h>
#include <assert.h>
#include <maria_balance.h>
#include <stdio.h>
#include "../../src/maria/maria_common.h"
#include "../../src/pc/move_stats.h"
#include "../../src/pc/saturn_maria_pc.h"
#include "../../src/pc/woodland_spell.h"

// The test supplies the host status storage used by both players.
#undef g_Status

int g_BalanceSet, g_BalanceToggles = -1;
Equipment g_EquipDefs[WOODLAND_SPELL + 1];
Accessory g_AccessoryDefs[90];
s32 g_StatBuffTimers[16];
PlayerState g_Player;
EnemyDef g_EnemyDefs[400];
s8 D_800B0188[12 * 4];
PlayerStatus g_Status;

bool PcSaturnWeapon_PrepareWoodland(void) { return true; }

long SquareRoot0(long value) {
    assert(0 && "Woodland must not use the Muramasa formula");
    return 0;
}

int main(int argc, char** argv) {
    assert(argc == 2);
    FILE* prg = fopen(argv[1], "rb");
    assert(prg);
    const size_t required = 0x060C7D04 - SAT_MARIA_BASE;
    const size_t bytes = fread(g_SaturnMariaWorkRam, 1, required, prg);
    assert(bytes == required);
    fclose(prg);

    // US crash attacks from the entity paths, ordered by Richter subweapon ID.
    const int crashDamage[] = {32, 20, 50, 80, 40, 80, 15, 20, 20, 80};

    g_Status.statsTotal[STAT_STR] = 32;
    g_Status.equipment[ACCESSORY_1_SLOT] = 1;
    g_AccessoryDefs[1].attBonus = 5;
    for (int set = BALANCE_PORT; set <= BALANCE_SATURN; set++) {
        const bool port = set == BALANCE_PORT;
        Balance_Select(set);

        MoveStats dash = SatMariaMoveStats(MOVE_BLADE_DASH);
        assert(dash.mp[0] == 0 && dash.damage[0] == (port ? 160 : 80));
        assert(SatMariaMoveVisible(MOVE_BLADE_DASH) == port);
        assert(SatMariaMoveVisible(MOVE_SLIDE_KICK));
        assert(
            SatMariaMoveStats(MOVE_SLIDE_KICK).damage[0] == (port ? 67 : 45));

        g_Status.subWeapon = PL_W_CAT;
        MoveStats cat = MarMoveStats(MOVE_CRASH);
        assert(cat.damage[0] == 32 && cat.frames == (port ? 1800 : 300));
        assert(MarMoveStats(MOVE_SUBWEAPON).damage[0] == (port ? 32 : 15));
        g_Status.subWeapon = PL_W_CARDINAL;
        MoveStats cardinal = MarMoveStats(MOVE_SUBWEAPON);
        assert(cardinal.damage[0] == 32 && cardinal.frames == 0);
        assert(MarMoveStats(MOVE_CRASH).frames == 300);
        g_Status.subWeapon = PL_W_DRAGON;
        MoveStats dragon = MarMoveStats(MOVE_CRASH);
        assert(dragon.damage[0] == (port ? 72 : 24));
        assert(dragon.frames == (port ? 700 : 300));

        assert(Balance_WoodlandActive() == (set != BALANCE_PS1));
        MoveStats woodland = WoodlandMoveStats(MOVE_WOODLAND);
        assert(woodland.mp[0] == (set == BALANCE_PS1 ? 0 : 30));
        assert(woodland.damage[0] == (set == BALANCE_PS1 ? 0 : 67));
        assert(woodland.damage[1] == woodland.damage[0] / 2);
        g_Player.status = PLAYER_STATUS_POISON;
        MoveStats poisoned = WoodlandMoveStats(MOVE_WOODLAND);
        assert(poisoned.damage[0] == woodland.damage[0] / 2);
        assert(poisoned.damage[1] == woodland.damage[0] / 4);
        g_Player.status = 0;

        MoveStats richter = RicMoveStats(MOVE_BLADE_DASH);
        assert(richter.mp[0] == 0 && richter.frames == 0 &&
               richter.damage[0] == 80);

        for (unsigned id = 0; id < LEN(crashDamage); id++) {
            g_Status.subWeapon = id;
            MoveStats crash = RicMoveStats(MOVE_CRASH);
            assert(crash.damage[0] == crashDamage[id] && crash.frames == 0);
        }

        MoveStats shot = SatMariaMoveStats(MOVE_CHARGED_SHOT);
        assert(shot.mp[0] == 10 && shot.mp[1] == 30 && shot.mp[2] == 60);
        assert(shot.damage[0] == 30 && shot.damage[1] == 40 &&
               shot.damage[2] == 45);
        assert(SatMariaMoveStats(MOVE_DRAGON).frames == 597);
        MoveStats owl = SatMariaMoveStats(MOVE_OWL_SUMMON);
        assert(owl.mp[0] == 60 && owl.damage[0] == 30 && owl.frames == 0);
        g_Status.subWeapon = 6; // Saturn Stopwatch
        MoveStats stopwatch = SatMariaMoveStats(MOVE_SUBWEAPON);
        assert(stopwatch.damage[0] == 0 && stopwatch.frames == 0);
    }
    puts("PASS move_stats");
    return 0;
}
