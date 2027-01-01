// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dra.h"
#include "dra_bss.h"
#ifdef PLATFORM_PSYZ
#include "../pc/kill_stats.h"
#endif

#define HUD_NUM_SPRITES 14
u8 g_HudSpriteX[HUD_NUM_SPRITES] = {
    90, 90, 90, 34, 2, 31, 3, 9, 15, 21, 59, 63, 67, 71,
};
u8 g_HudSpriteY[HUD_NUM_SPRITES] = {
    25, 25, 25, 22, 19, 26, 33, 33, 33, 33, 34, 34, 34, 34,
};
u8 g_HudSpriteU[HUD_NUM_SPRITES] = {
    0x00, 0x10, 0x68, 0x20, 0x00, 0x70, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};
u8 g_HudSpriteV[HUD_NUM_SPRITES] = {
    0x20, 0x20, 0x00, 0x00, 0x00, 0x00, 0x20,
    0x20, 0x20, 0x20, 0x18, 0x18, 0x18, 0x18,
};
u8 g_HudSpriteW[HUD_NUM_SPRITES] = {
    16, 16, 8, 72, 32, 8, 8, 8, 8, 8, 8, 8, 8, 8,
};
u8 g_HudSpriteH[HUD_NUM_SPRITES] = {
    16, 16, 8, 24, 32, 56, 16, 16, 16, 16, 8, 8, 8, 8,
};
u16 g_HudSpriteClut[HUD_NUM_SPRITES] = {
    0x0173, 0x0175, 0x0170, 0x0172, 0x0171, 0x0174, 0x0171,
    0x0171, 0x0171, 0x0171, 0x0196, 0x0196, 0x0196, 0x0196,
};
u16 g_HudSpriteBlend[HUD_NUM_SPRITES] = {
    DRAW_HIDE,   DRAW_HIDE,   DRAW_HIDE,   DRAW_ABSPOS, DRAW_ABSPOS,
    DRAW_ABSPOS, DRAW_ABSPOS, DRAW_ABSPOS, DRAW_ABSPOS, DRAW_ABSPOS,
    DRAW_ABSPOS, DRAW_ABSPOS, DRAW_ABSPOS, DRAW_ABSPOS,
};
u16 g_HudSubwpnSpriteClut[HUD_NUM_SPRITES] = {
    0x0175, 0x0176, 0x0175, 0x0176, 0x0175, 0x0176, 0x0175,
    0x0176, 0x0176, 0x0175, 0x0176, 0x0175, 0x0176, 0x0175,
};
u8 g_HudSubwpnSpriteU[HUD_NUM_SPRITES] = {
    0x10, 0x10, 0x00, 0x00, 0x10, 0x10, 0x20,
    0x20, 0x20, 0x20, 0x10, 0x10, 0x00, 0x00};
u8 g_HudSubwpnSpriteV[HUD_NUM_SPRITES] = {
    0x20, 0x20, 0x30, 0x30, 0x30, 0x30, 0x30,
    0x30, 0x40, 0x40, 0x40, 0x40, 0x40, 0x40};

#define CAPE_PAL_TERMINATOR -1
s32 g_CapePaletteDefs[] = {
    ITEM_NO_CAPE,        0x409, ITEM_CLOTH_CAPE,     0x412,
    ITEM_REVERSE_CLOAK,  0x40B, ITEM_ELVEN_CLOAK,    0x40E,
    ITEM_CRYSTAL_CLOAK,  0x410, ITEM_ROYAL_CLOAK,    0x40D,
    ITEM_BLOOD_CLOAK,    0x40F, ITEM_JOSEPHS_CLOAK,  0x411,
    ITEM_TWILIGHT_CLOAK, 0x40A, CAPE_PAL_TERMINATOR, 0x409,
};

void UpdateCapePalette(void) {
    s32 clut;
    s32 i;

    func_800EA538(6);

    i = 0;
    while (1) {
        if (g_Status.equipment[CAPE_SLOT] == g_CapePaletteDefs[i]) {
            break;
        }

        if (g_CapePaletteDefs[i] == CAPE_PAL_TERMINATOR) {
            break;
        }
        i += 2;
    }

    clut = g_CapePaletteDefs[i + 1];
    if (g_Status.equipment[CAPE_SLOT] == ITEM_REVERSE_CLOAK &&
        g_Settings.isCloakLiningReversed) {
        clut++;
    }

    func_800EA5E4(clut);
    if (g_Status.equipment[CAPE_SLOT] == ITEM_TWILIGHT_CLOAK) {
        func_800EA5E4(0x415);
    }
}

void RefreshCapePalette(void) {
    if (g_StageId != STAGE_ST0 && g_PlayableCharacter == PLAYER_ALUCARD) {
        UpdateCapePalette();
    }
}

void func_800FF708(s32 equipType, s32 slot) {
    s32 rnd;

    while ((rnd = rand() % 90) == 25 ||
           g_AccessoryDefs[rnd].equipType != equipType) {
        // try again
    }
    (g_Status.equipment + 2)[slot] = rnd;
}

char* g_LuckCode = "x-x!v''q";
char* g_AxeArmorCode = "axearmor";

#if TARGET == TARGET_PSP || defined(USE_PLAYER_MARIA)
extern s32 D_psp_091CDC80;
extern s32 D_psp_091CDC88;
#endif

// original name: status_work_init
void InitStatsAndGear(bool isDeathTakingItems) {
    s32 prologueBonusState;
    s32 dracDefeatTime;
// opposite of each version's signed/unsigned char definition.
// a mystery to be solved.
#if TARGET == TARGET_PSP
    s8* fileName;
#else
    u8* fileName;
#endif
    s32 equipId;
    s32 i;

    if (D_8003C730 != 0) {
        make_all();
        UpdateCapePalette();
        return;
    }
    if (isDeathTakingItems == true) {
        if (g_Status.equipment[LEFT_HAND_SLOT] == ITEM_ALUCARD_SWORD) {
            g_Status.equipment[LEFT_HAND_SLOT] = ITEM_EMPTY_HAND;
        } else if (g_Status.equipment[RIGHT_HAND_SLOT] == ITEM_ALUCARD_SWORD) {
            g_Status.equipment[RIGHT_HAND_SLOT] = ITEM_EMPTY_HAND;
        } else if (g_Status.equipHandCount[ITEM_ALUCARD_SWORD]) {
            g_Status.equipHandCount[ITEM_ALUCARD_SWORD]--;
        }

        if (g_Status.equipment[LEFT_HAND_SLOT] == ITEM_ALUCARD_SHIELD) {
            g_Status.equipment[LEFT_HAND_SLOT] = ITEM_EMPTY_HAND;
        } else if (g_Status.equipment[RIGHT_HAND_SLOT] == ITEM_ALUCARD_SHIELD) {
            g_Status.equipment[RIGHT_HAND_SLOT] = ITEM_EMPTY_HAND;
        } else if (g_Status.equipHandCount[ITEM_ALUCARD_SHIELD]) {
            g_Status.equipHandCount[ITEM_ALUCARD_SHIELD]--;
        }

        if (g_Status.equipment[HEAD_SLOT] == ITEM_DRAGON_HELM) {
            g_Status.equipment[HEAD_SLOT] = ITEM_EMPTY_HEAD;
        } else if (g_Status.equipBodyCount[ITEM_DRAGON_HELM]) {
            g_Status.equipBodyCount[ITEM_DRAGON_HELM]--;
        }

        if (g_Status.equipment[ARMOR_SLOT] == ITEM_ALUCARD_MAIL) {
            g_Status.equipment[ARMOR_SLOT] = ITEM_NO_ARMOR;
        } else if (g_Status.equipBodyCount[ITEM_ALUCARD_MAIL]) {
            g_Status.equipBodyCount[ITEM_ALUCARD_MAIL]--;
        }

        if (g_Status.equipment[CAPE_SLOT] == ITEM_TWILIGHT_CLOAK) {
            g_Status.equipment[CAPE_SLOT] = ITEM_NO_CAPE;
            UpdateCapePalette();
        } else if (g_Status.equipBodyCount[ITEM_TWILIGHT_CLOAK]) {
            g_Status.equipBodyCount[ITEM_TWILIGHT_CLOAK]--;
        }

        if (g_Status.equipment[ACCESSORY_1_SLOT] == ITEM_NECKLACE_OF_J) {
            g_Status.equipment[ACCESSORY_1_SLOT] = ITEM_NO_ACCESSORY;
        } else if (g_Status.equipment[ACCESSORY_2_SLOT] == ITEM_NECKLACE_OF_J) {
            g_Status.equipment[ACCESSORY_2_SLOT] = ITEM_NO_ACCESSORY;
        } else if (g_Status.equipBodyCount[ITEM_NECKLACE_OF_J]) {
            g_Status.equipBodyCount[ITEM_NECKLACE_OF_J]--;
        }
        make_all();
        return;
    }

    // I think this zeros out all the rooms to mark as unvisited
    for (i = 0; i < 2048; i++) {
        g_CastleMap[i] = 0;
    }
    g_RoomCount = 0;

    g_Status.D_80097BF8 = 0;
    for (i = 0; i < 4; i++) {
        g_Status.statsEquip[i] = 0;
    }

    g_Status.exp = 0;
    g_Status.level = 1;
    g_Status.killCount = 0;

    for (i = 0; i < NUM_FAMILIARS; i++) {
        g_Status.statsFamiliars[i].level = 1;
        g_Status.statsFamiliars[i].exp = 0;
        g_Status.statsFamiliars[i].unk8 = 0;
    }

    for (i = 0; i < 169; i++) {
        g_Status.equipHandCount[i] = 0;
        g_Status.equipHandOrder[i] = i;
    }
#ifdef PLATFORM_PSYZ
    for (i = 0; i < NUM_SATURN_HAND_ITEMS; i++) {
        g_Status.equipHandCount[ITEM_ASTRAL_DAGGER + i] = 0;
        g_Status.equipHandOrder[NUM_HAND_ITEMS + i] = ITEM_ASTRAL_DAGGER + i;
    }
    g_QuickItem = 0; // the Pocket goes with the stock counts
    MapHints_NewPlaythrough(); // the explored map is new too
    KillStats_Reset();
#endif

    for (i = 0; i < 90; i++) {
        g_Status.equipBodyCount[i] = 0;
        g_Status.equipBodyOrder[i] = i;
    }

    g_Status.equipHandCount[ITEM_EMPTY_HAND] = 1;
    g_Status.equipBodyCount[ITEM_EMPTY_HEAD] = 1;
    g_Status.equipBodyCount[ITEM_NO_ARMOR] = 1;
    g_Status.equipBodyCount[ITEM_NO_CAPE] = 1;
    g_Status.equipBodyCount[ITEM_NO_ACCESSORY] = 1;

    for (i = 0; i < LEN(g_Status.spells); i++) {
        g_Status.spells[i] = 0;
    }
    g_Status.spellsLearnt = 0;

    // If playing as Richter, either in the Prologue or Richter Mode
    if ((g_StageId == STAGE_ST0) || (g_PlayableCharacter != PLAYER_ALUCARD)) {

        for (i = 0; i < LEN(g_Status.relics); i++) {
            g_Status.relics[i] = RELIC_FLAG_FOUND;
        }

        // These relics are special for Richter
        g_Status.relics[RELIC_CUBE_OF_ZOE] |= 2;
        g_Status.relics[RELIC_SPIRIT_ORB] |= 2;
        g_Status.relics[RELIC_FAERIE_SCROLL] |= 2;
        g_Status.relics[RELIC_JEWEL_OF_OPEN] |= 2;

        // Zero out all time attack records
        for (i = 0; i < 32; i++) {
            g_Settings.timeAttackRecords[i] = 0;
        }
        g_Settings.D_8003CB00 = 0;
        g_Settings.D_8003CB04 = 0;

        g_Status.subWeapon = 0;

        // If this function is called outside the start of the game,
        // Richter gets a random subweapon.
        if ((g_StageId != STAGE_ST0) && (g_StageId != STAGE_NO3)) {
            g_Status.subWeapon = (rand() % 9) + 1;
        }

        // Richter's stats table
        g_Status.hp = 50;
        g_Status.hpMax = 50;
#ifdef PLATFORM_PSYZ
        // From sotn-ultimate (renanbianchi), src/dra/5F60C.c: Richter starts with 50 -> 100 HP outside the prologue.
        if (Balance_UsesSaturn(BALANCE_RICHTER_HP) && g_PlayableCharacter == PLAYER_RICHTER &&
            g_StageId != STAGE_ST0) {
            g_Status.hp = g_Status.hpMax = 100;
        }
#endif
        g_Status.hearts = 30;
        g_Status.heartsMax = 99;
        g_Status.mpMax = 20;
        g_Status.mp = g_Status.mpMax;
#ifdef USE_SATURN_MARIA
        // Saturn Maria: GAME.PRG InitStatsAndGear (src/saturn/game_2a.c:147,
        // the g_PlayableCharacter == 2 branch; the prologue keeps Richter's)
        if (g_PlayableCharacter == PLAYER_MARIA_SATURN && g_StageId != STAGE_ST0) {
            g_Status.hp = g_Status.hpMax = SAT_MARIA_HP_MAX;
            g_Status.hearts = 99;
            g_Status.heartsMax = SAT_MARIA_HEARTS_MAX;
            g_Status.mp = g_Status.mpMax = SAT_MARIA_MP_MAX;
        }
#endif
        g_Status.statsBase[STAT_STR] = 10;
        g_Status.statsBase[STAT_CON] = 10;
        g_Status.statsBase[STAT_INT] = 10;
        g_Status.statsBase[STAT_LCK] = 10;
        g_Status.gold = 0;
#if TARGET == TARGET_PSP || defined(USE_PLAYER_MARIA)
        g_Status.D_80097C40 = 0;
#endif
        g_Status.equipment[LEFT_HAND_SLOT] = ITEM_EMPTY_HAND;
        g_Status.equipment[RIGHT_HAND_SLOT] = ITEM_EMPTY_HAND;
        g_Status.equipment[HEAD_SLOT] = ITEM_EMPTY_HEAD;
        g_Status.equipment[ARMOR_SLOT] = ITEM_NO_ARMOR;
        g_Status.equipment[CAPE_SLOT] = ITEM_NO_CAPE;
        g_Status.equipment[ACCESSORY_1_SLOT] = ITEM_NO_ACCESSORY;
        g_Status.equipment[ACCESSORY_2_SLOT] = ITEM_NO_ACCESSORY;

        // Eliminate the time attacks that Richter can't do
        if (g_StageId == STAGE_NO3) {
            TimeAttackController(
                TIMEATTACK_EVENT_FIRST_MARIA_MEET, TIMEATTACK_SET_RECORD);
            TimeAttackController(
                TIMEATTACK_EVENT_SUCCUBUS_DEFEAT, TIMEATTACK_SET_RECORD);
            TimeAttackController(TIMEATTACK_EVENT_MINOTAUR_WEREWOLF_DEFEAT,
                                 TIMEATTACK_SET_RECORD);
            TimeAttackController(
                TIMEATTACK_EVENT_SAVE_RICHTER, TIMEATTACK_SET_RECORD);
            TimeAttackController(
                TIMEATTACK_EVENT_DEATH_DEFEAT, TIMEATTACK_SET_RECORD);
        }
        g_Status.timerHours = 0;
        g_Status.timerMinutes = 0;
        g_Status.timerSeconds = 0;
        g_Status.timerFrames = 0;
#ifdef CLOCK_BUGFIX
        g_TimerCopyFrames = g_TimerCopySeconds = g_TimerCopyMinutes =
            g_TimerCopyHours = 0;
#endif
        make_all();
        return;
    }
    // Now we are just looking at non-Richter play.
    if (g_StageId == STAGE_NO3) {
        g_Status.statsBase[STAT_STR] = 6;
        g_Status.statsBase[STAT_CON] = 6;
        g_Status.statsBase[STAT_INT] = 6;
        g_Status.statsBase[STAT_LCK] = 6;
        g_Status.gold = 0;
        for (i = 0; i < LEN(g_Status.relics); i++) {
            g_Status.relics[i] = RELIC_FLAG_DISABLE;
        }

        // If we died in prologue and needed Maria's rescue
        if (D_801397FC != 0) {
            AddToInventory(ITEM_POTION, EQUIP_HAND);
            prologueBonusState = 3;
            // If no damage was taken as Richter, bonus to each stat
        } else if (g_Status.hp == g_Status.hpMax) {
            g_Status.statsBase[STAT_STR]++;
            g_Status.statsBase[STAT_CON]++;
            g_Status.statsBase[STAT_INT]++;
            g_Status.statsBase[STAT_LCK]++;
            prologueBonusState = 0;
            // If Richter finished over half HP, bonus to strength
        } else if (g_Status.hp >= g_Status.hpMax / 2) {
            g_Status.statsBase[STAT_STR]++;
            prologueBonusState = 1;
            // If under half HP, bonus to constitution
        } else {
            g_Status.statsBase[STAT_CON]++;
            prologueBonusState = 2;
        }

        // If we ran out of hearts and didn't die, give heart refresh
        if ((g_Status.hearts == 0) && (prologueBonusState < 3)) {
            AddToInventory(ITEM_HEART_REFRESH, EQUIP_HAND);
        }

        // Set initial max HP to 70, unless we took no damage, then 75.
        g_Status.hpMax = 70;
        if (prologueBonusState == 0) {
            g_Status.hpMax += 5;
        }
        g_Status.hearts = 10;
        g_Status.heartsMax = 50;
        g_Status.mpMax = 20;

        // If we had more than 40 hearts in prologue, give neutron bomb
        if (D_80139008 > 40) {
            AddToInventory(ITEM_NEUTRON_BOMB, EQUIP_HAND);
            g_Status.statsBase[STAT_INT]++;
        } else {
            g_Status.statsBase[STAT_STR]++;
        }

        // If we finished with the cross subweapon
        if (g_Status.subWeapon == 4) {
            //...and didn't die in prologue
            if (prologueBonusState < 3) {
                g_Status.heartsMax += 5;
                g_Status.mpMax += 5;
            }
            // If we finished with the holy water subweapon
        } else if (g_Status.subWeapon == 3) {
            //...and finished with over half HP
            if (prologueBonusState < 2) {
                g_Status.heartsMax += 5;
                g_Status.statsBase[STAT_INT]++;
            }
        } else {
            // If we didn't pick up a subweapon in prologue
            switch (prologueBonusState) {
            // Took no damage
            case 0:
                g_Status.statsBase[STAT_LCK] += 5;
                g_Status.statsBase[STAT_INT]++;
                g_Status.statsBase[STAT_CON]++;
            // Over half health
            case 1:
                g_Status.hpMax += 5;
            // Survived
            case 2:
                g_Status.statsBase[STAT_STR]++;
                break;
            }
        }
        dracDefeatTime = TimeAttackController(
            TIMEATTACK_EVENT_DRACULA_DEFEAT, TIMEATTACK_GET_RECORD);
        // If you defeated him in less than 101 seconds
        if (dracDefeatTime <= 100) {
            g_Status.hpMax += 5;
            g_Status.mpMax += 5;
            g_Status.heartsMax += 5;
            g_Status.statsBase[STAT_STR] += 5;
            g_Status.statsBase[STAT_CON] += 5;
            g_Status.statsBase[STAT_INT] += 5;
            g_Status.statsBase[STAT_LCK] += 5;
        } else if (dracDefeatTime <= 200) {
            g_Status.statsBase[STAT_LCK] += 2;
        } else if (dracDefeatTime <= 300) {
            g_Status.statsBase[STAT_LCK]++;
            // Strange - if you wait over 1000 you get a bonus CON
        } else if (dracDefeatTime >= 1000) {
            g_Status.statsBase[STAT_CON]++;
        }

        g_Status.hp = g_Status.hpMax;
        g_Status.mp = g_Status.mpMax;
        g_Status.subWeapon = 0;
        g_Status.equipment[LEFT_HAND_SLOT] = ITEM_ALUCARD_SWORD;
        g_Status.equipment[RIGHT_HAND_SLOT] = ITEM_ALUCARD_SHIELD;
        g_Status.equipment[HEAD_SLOT] = ITEM_DRAGON_HELM;
        g_Status.equipment[ARMOR_SLOT] = ITEM_ALUCARD_MAIL;
        g_Status.equipment[CAPE_SLOT] = ITEM_TWILIGHT_CLOAK;
        g_Status.equipment[ACCESSORY_1_SLOT] = ITEM_NECKLACE_OF_J;
        g_Status.equipment[ACCESSORY_2_SLOT] = ITEM_NO_ACCESSORY;

        // Luck mode code check! This is X-X!V''Q
        fileName = (s8*)g_LuckCode;
        for (i = 0; i < 8; i++) {
            if (g_Status.saveName[i] != *fileName++) {
                break;
            }
        }
        if (i == 8) {
            // Being after the prologue bonuses, this erases them.
            g_Status.statsBase[STAT_STR] = 1;
            g_Status.statsBase[STAT_CON] = 0;
            g_Status.statsBase[STAT_INT] = 0;
            g_Status.statsBase[STAT_LCK] = 99;
            g_Status.hpMax = 25;
            g_Status.hearts = 5;
            g_Status.heartsMax = 5;
            g_Status.mpMax = 1;
            g_Status.hp = g_Status.hpMax;
            g_Status.mp = g_Status.mpMax;
            g_Status.equipment[ACCESSORY_2_SLOT] = ITEM_LAPIS_LAZULI;
        }

        if (g_GameClearFlag) {
            fileName = (s8*)g_AxeArmorCode;
            for (i = 0; i < 8; i++) {
                if (g_Status.saveName[i] != *fileName++) {
                    break;
                }
            }
            if (i == 8) {
                AddToInventory(ITEM_AXE_LORD_ARMOR, EQUIP_ARMOR);
            }
        }
    } else {
        // This Else block is for this function if called outside
        // the "Entrance (first visit)" overlay. Applies to demo mode.
        for (i = 0; i < LEN(g_Settings.timeAttackRecords); i++) {
            g_Settings.timeAttackRecords[i] = 0;
        }
        g_Status.statsBase[STAT_STR] = 6;
        g_Status.statsBase[STAT_CON] = 6;
        g_Status.statsBase[STAT_INT] = 6;
        g_Status.statsBase[STAT_LCK] = 6;
#if VERSION == VER_USPROTO
        g_Status.hpMax = g_Status.hp = 200;
        g_Status.hearts = 50;
        g_Status.heartsMax = 80;
        g_Status.mpMax = 30;
        g_Status.mp = g_Status.mpMax;
        g_Status.gold = 0;
        for (i = 0; i < LEN(g_Status.relics); i++) {
            g_Status.relics[i] = 0;
        }
#else
        g_Status.hp = g_Status.hpMax = 70;
        g_Status.hearts = 10;
        g_Status.heartsMax = 50;
        g_Status.mpMax = 20;
        g_Status.mp = g_Status.mpMax;
        g_Status.hearts = 1234;
        g_Status.heartsMax = 2000;
        g_Status.gold = 500000;
        g_Status.exp = 11000;
#if VERSION >= VER_US && TARGET != TARGET_PSP
        g_Status.level = 20;
#endif
#if VERSION >= VER_JP11
        if (g_StageId & STAGE_INVERTEDCASTLE_FLAG) {
            g_Status.exp = 110000;
        }
#else
        if (g_StageId & STAGE_INVERTEDCASTLE_FLAG) {
            g_Status.exp = 40000;
        }
#endif
        for (i = 0; i < LEN(g_Status.relics); i++) {
            g_Status.relics[i] = RELIC_FLAG_FOUND | RELIC_FLAG_ACTIVE;
            if (g_RelicDefs[i].unk0C != 0) {
                g_Status.relics[i] = RELIC_FLAG_FOUND;
            }
        }

        // In Demo mode, Alucard gets 50 of everything holdable
        for (i = 0; i < 169; i++) {
            g_Status.equipHandCount[i] = 50;
        }
        // And 1 of everything wearable
        for (i = 0; i < 90; i++) {
            g_Status.equipBodyCount[i] = 1;
        }
#endif

#if VERSION >= VER_USPROTO && TARGET != TARGET_PSP
        g_Status.equipment[LEFT_HAND_SLOT] = ITEM_SHORT_SWORD;
        g_Status.equipment[RIGHT_HAND_SLOT] = ITEM_LEATHER_SHIELD;
        g_Status.equipment[HEAD_SLOT] = ITEM_EMPTY_HEAD;
        g_Status.equipment[ARMOR_SLOT] = ITEM_HIDE_CUIRASS;
        g_Status.equipment[CAPE_SLOT] = ITEM_NO_CAPE;
        g_Status.equipment[ACCESSORY_1_SLOT] = ITEM_NO_ACCESSORY;
        g_Status.equipment[ACCESSORY_2_SLOT] = ITEM_NO_ACCESSORY;
        g_Status.timerHours = 0;
        g_Status.timerMinutes = 0;
        g_Status.timerSeconds = 0;
        g_Status.timerFrames = 0;
#if VERSION >= VER_EU
        g_TimerCopyFrames = g_TimerCopySeconds = g_TimerCopyMinutes =
            g_TimerCopyHours = 0;
#endif
        g_Status.subWeapon = 0;
        g_Status.relics[RELIC_CUBE_OF_ZOE] = 3;
        g_Status.relics[RELIC_SPIRIT_ORB] = 3;
        g_Status.relics[RELIC_FAERIE_SCROLL] = 3;
        g_Status.relics[RELIC_SOUL_OF_BAT] = 3;
        g_Status.relics[RELIC_FIRE_OF_BAT] = 3;
        g_Status.relics[RELIC_SOUL_OF_WOLF] = 3;
        g_Status.relics[RELIC_POWER_OF_WOLF] = 3;
        g_Status.relics[RELIC_SKILL_OF_WOLF] = 3;
        g_Status.relics[RELIC_FORM_OF_MIST] = 3;
        g_Status.relics[RELIC_GRAVITY_BOOTS] = 3;
        g_Status.relics[RELIC_LEAP_STONE] = 3;

        AddToInventory(ITEM_FIREBRAND, EQUIP_HAND);
        AddToInventory(ITEM_THUNDERBRAND, EQUIP_HAND);
        AddToInventory(ITEM_ICEBRAND, EQUIP_HAND);
        AddToInventory(ITEM_CLAYMORE, EQUIP_HAND);
        AddToInventory(ITEM_MACE, EQUIP_HAND);
        AddToInventory(ITEM_KATANA, EQUIP_HAND);
        AddToInventory(ITEM_KNIGHT_SHIELD, EQUIP_HAND);
        AddToInventory(ITEM_IRON_SHIELD, EQUIP_HAND);
        AddToInventory(ITEM_BASILARD, EQUIP_HAND);
        AddToInventory(ITEM_RAPIER, EQUIP_HAND);
        AddToInventory(ITEM_KNUCKLE_DUSTER, EQUIP_HAND);
        AddToInventory(ITEM_CUTLASS, EQUIP_HAND);

        AddToInventory(ITEM_CLOTH_TUNIC, EQUIP_ARMOR);
        AddToInventory(ITEM_BRONZE_CUIRASS, EQUIP_ARMOR);
        AddToInventory(ITEM_IRON_CUIRASS, EQUIP_ARMOR);
        AddToInventory(ITEM_STEEL_CUIRASS, EQUIP_ARMOR);
        AddToInventory(ITEM_SILVER_PLATE, EQUIP_ARMOR);
        AddToInventory(ITEM_GOLD_PLATE, EQUIP_ARMOR);
        AddToInventory(ITEM_FIRE_MAIL, EQUIP_ARMOR);
        AddToInventory(ITEM_MIRROR_CUIRASS, EQUIP_ARMOR);

        AddToInventory(ITEM_VELVET_HAT, EQUIP_HEAD);
        AddToInventory(ITEM_LEATHER_HAT, EQUIP_HEAD);
        AddToInventory(ITEM_STEEL_HELM, EQUIP_HEAD);

        AddToInventory(ITEM_CLOTH_CAPE, EQUIP_CAPE);
        AddToInventory(ITEM_ELVEN_CLOAK, EQUIP_CAPE);
        AddToInventory(ITEM_ROYAL_CLOAK, EQUIP_CAPE);
        AddToInventory(ITEM_REVERSE_CLOAK, EQUIP_CAPE);

        AddToInventory(ITEM_MEDAL, EQUIP_ACCESSORY);
        AddToInventory(ITEM_GAUNTLET, EQUIP_ACCESSORY);

        for (i = 0; i < 80; i++) {
            AddToInventory(ITEM_POTION, EQUIP_HAND);
        }

        for (i = 0; i < 10; i++) {
            AddToInventory(ITEM_MAGIC_MISSILE, EQUIP_HAND);
            AddToInventory(ITEM_TURKEY, EQUIP_HAND);
            AddToInventory(ITEM_POT_ROAST, EQUIP_HAND);
            AddToInventory(ITEM_ANTIVENOM, EQUIP_HAND);
            AddToInventory(ITEM_BOOMERANG, EQUIP_HAND);
            AddToInventory(ITEM_JAVELIN, EQUIP_HAND);
            AddToInventory(ITEM_PENTAGRAM, EQUIP_HAND);
        }
#else
        g_Status.timerHours = 0;
        g_Status.timerMinutes = 0;
        g_Status.timerSeconds = 0;
        g_Status.timerFrames = 0;
#if TARGET == TARGET_PSP
        g_TimerCopyFrames = g_TimerCopySeconds = g_TimerCopyMinutes =
            g_TimerCopyHours = 0;
#endif
        g_Status.subWeapon = SUBWPN_STOPWATCH;

        if (rand() & 3) {
            g_Status.subWeapon = (rand() % 9) + 1;
        }

        do {
        loop_check_equip_id_1:
            equipId = rand() % 169;
            if (equipId == 216) {
                goto loop_check_equip_id_1;
            }
        } while (g_EquipDefs[equipId].itemCategory > 4);

        g_Status.equipment[LEFT_HAND_SLOT] = equipId;
        do {
        loop_check_equip_id_2:
            equipId = rand() % 169;
            if (equipId == 216) {
                goto loop_check_equip_id_2;
            }
        } while (g_EquipDefs[equipId].itemCategory == 5);

        g_Status.equipment[RIGHT_HAND_SLOT] = equipId;
        func_800FF708(0, 0);
        func_800FF708(1, 1);
        func_800FF708(2, 2);
        func_800FF708(3, 3);
        func_800FF708(3, 4);
#endif
    }

    make_all();
}

static PlayerHud g_PlayerHud;

#ifdef USE_SATURN_MARIA
// one more: the hundreds digit of the hearts (Saturn Maria has up to 999)
#define RIC_HUD_NUM_SPRITES 11
#elif TARGET == TARGET_PSP || defined(USE_PLAYER_MARIA)
#define RIC_HUD_NUM_SPRITES 10
#else
#define RIC_HUD_NUM_SPRITES 9
#endif

// Saturn Maria: the Saturn HUD art (src/pc/hud_saturn.c) over this chain
#if defined(PLATFORM_PSYZ) && defined(USE_SATURN_MARIA)
s32 HudSat_Extra(void);
s32 HudSat_Draw(Primitive* prim, s32 pauseStep);
void HudSat_Reload(void);
#define HUD_SAT_EXTRA HudSat_Extra()
#else
#define HUD_SAT_EXTRA 0
#endif

#ifdef PLATFORM_PSYZ
void Hud_GetPrims(s32* index1, s32* index2) {
    *index1 = g_PlayerHud.primIndex1;
    // only the Richter HUD (DrawRichterHud) has the second chain
    *index2 = (g_StageId == STAGE_ST0 || g_PlayableCharacter != PLAYER_ALUCARD)
                  ? g_PlayerHud.primIndex2
                  : -1;
}
#endif

void DrawRichterHud(void) {
    s32 i;
    Primitive* prim;

    D_801397FC = 0;
    D_80139008 = 0;
    g_PlayerHud.unk28 = 0;
    D_8003C744 = 0;
    g_PlayerHud.unk0C = 400;
    g_PlayerHud.unk10 = 400;
    g_PlayerHud.unk14 = 48;
    g_PlayerHud.unk18 = 0;
    g_PlayerHud.unk1C = g_PlayerHud.unk20 =
        g_PlayerHud.unk0C * 100 / g_PlayerHud.unk10;
    g_PlayerHud.unk24 = 0;
    g_PlayerHud.primIndex1 =
        AllocPrimitivesReverse(PRIM_GT4, RIC_HUD_NUM_SPRITES + HUD_SAT_EXTRA);
#ifdef PLATFORM_PSYZ
    if (g_PlayerHud.primIndex1 < 0) {
        g_PlayerHud.primIndex2 = -1;
        return;
    }
#endif
    prim = &g_PrimBuf[g_PlayerHud.primIndex1];

    SetTexturedPrimRect(prim, 2, 22, 32, 96, 0, 0);
    prim->tpage = 0x1B;
    prim->clut = 0x101;
    prim->priority = 0x1EF;
    prim->drawMode = DRAW_ABSPOS;
    prim = prim->next;

    SetTexturedPrimRect(prim, g_PlayerHud.unk14 + 216, 22, 32, 96, 32, 0);
    prim->tpage = 0x1B;
    prim->clut = 0x100;
    prim->priority = 0x1EF;
    prim->drawMode = DRAW_ABSPOS;
    prim = prim->next;

    SetTexturedPrimRect(prim, 4, 112, 9, 3, 64, 89);
    prim->tpage = 0x1B;
    prim->clut = 0x105;
    prim->priority = 0x1F0;
    prim->drawMode = DRAW_ABSPOS;
    prim = prim->next;

    SetTexturedPrimRect(prim, g_PlayerHud.unk14 + 228, 112, 9, 3, 64, 89);
    prim->tpage = 0x1B;
    prim->clut = 0x103;
    prim->priority = 0x1F0;
    prim->drawMode = DRAW_ABSPOS;
    prim->p1 = 0;
    prim->p2 = 6;
    prim = prim->next;

    SetTexturedPrimRect(prim, g_PlayerHud.unk14 + 236, 112, 9, 3, 64, 89);
    prim->tpage = 0x1B;
    prim->clut = 0x103;
    prim->priority = 0x1F0;
    prim->drawMode = DRAW_ABSPOS;
    prim = prim->next;

    SetTexturedPrimRect(prim, 14, 27, 8, 8, 0, 96);
    prim->tpage = 0x1B;
    prim->clut = 0x103;
    prim->priority = 0x1F0;
    prim->drawMode = DRAW_ABSPOS;
    prim = prim->next;

    SetTexturedPrimRect(prim, 22, 27, 8, 8, 0, 96);
    prim->tpage = 0x1B;
    prim->clut = 0x103;
    prim->priority = 0x1F0;
    prim->drawMode = DRAW_ABSPOS;
    prim = prim->next;

    SetTexturedPrimRect(prim, 18, 38, 8, 8, 0, 0);
    prim->tpage = 0x1B;
    prim->clut = 0x102;
    prim->priority = 0x1F0;
    prim->drawMode = DRAW_ABSPOS;
    prim = prim->next;

    // Extra HUD sprite on PSP: Maria's second subweapon icon
#if TARGET == TARGET_PSP || defined(USE_PLAYER_MARIA)
    SetTexturedPrimRect(prim, 18, 38, 8, 8, 0, 0);
    prim->tpage = 0x1B;
    prim->clut = 0x102;
    prim->priority = 0x1F0;
    prim->drawMode = DRAW_ABSPOS;
    prim = prim->next;
#endif

    SetTexturedPrimRect(prim, 33, 20, 64, 24, 64, 40);
    prim->tpage = 0x1B;
    prim->clut = 0x103;
    prim->priority = 0x1EF;
    prim->drawMode = DRAW_ABSPOS;

#ifdef USE_SATURN_MARIA
    // the hundreds digit, left of the tens one; DrawRichterHudSubweapon
    // shows it from 100 hearts on
    prim = prim->next;
    SetTexturedPrimRect(prim, 6, 27, 8, 8, 0, 96);
    prim->tpage = 0x1B;
    prim->clut = 0x103;
    prim->priority = 0x1F0;
    prim->drawMode = DRAW_HIDE;
#endif

    g_PlayerHud.primIndex2 = AllocPrimitivesReverse(PRIM_GT4, 16);
#ifdef PLATFORM_PSYZ
    if (g_PlayerHud.primIndex2 < 0) {
        FreePrimitives(g_PlayerHud.primIndex1);
        g_PlayerHud.primIndex1 = -1;
        return;
    }
#endif
    for (prim = &g_PrimBuf[g_PlayerHud.primIndex2], i = 0; prim != 0; i++,
        prim = prim->next) {
        SetTexturedPrimRect(prim, 216 + i * 2, 22, 2, 96, 32 + i * 2, 0);
        func_801072DC(prim);
        prim->tpage = 0x1B;
        prim->clut = 0x100;
        prim->priority = 0x1EE;
        prim->drawMode = DRAW_HIDE;
        prim->p1 = (rand() & 0x3F) + 1;
        prim->p2 = 0;
    }
}

RicSubwpnIconParams g_ricSubwpnIcons[] = {
    {0x009, 0x00F, 0x018, 0x010, 0x0A8, 0x0C0, 0x01E, 0x17F},
    {0x009, 0x007, 0x018, 0x018, 0x080, 0x0C0, 0x01E, 0x17F},
    {0x00C, 0x00D, 0x010, 0x010, 0x028, 0x070, 0x01B, 0x102},
    {0x008, 0x00C, 0x018, 0x018, 0x038, 0x068, 0x01B, 0x102},
    {0x00C, 0x007, 0x010, 0x018, 0x098, 0x0D8, 0x01E, 0x17F},
    {0x00C, 0x007, 0x010, 0x018, 0x098, 0x0C0, 0x01E, 0x17F},
    {0x00F, 0x013, 0x008, 0x008, 0x0C0, 0x0D0, 0x01E, 0x163},
    {0x008, 0x00D, 0x018, 0x010, 0x0A8, 0x0D0, 0x01E, 0x17F},
    {0x008, 0x006, 0x018, 0x018, 0x080, 0x0D8, 0x01E, 0x17F}};

#if TARGET == TARGET_PSP || defined(USE_PLAYER_MARIA)
// Maria's subweapon icons, indexed by g_Status.subWeapon
RicSubwpnIconParams D_psp_09147418[] = {
    {0x00C, 0x009, 0x010, 0x017, 0x098, 0x0D8, 0x01E, 0x17F},
    {0x00C, 0x007, 0x00F, 0x017, 0x0D0, 0x0C0, 0x01E, 0x17F},
    {0x005, 0x009, 0x01F, 0x017, 0x0E0, 0x0B0, 0x01E, 0x17F},
    {0x005, 0x009, 0x01F, 0x017, 0x0E0, 0x0C8, 0x01E, 0x17F},
    {0x004, 0x000, 0x01F, 0x01F, 0x0E0, 0x0E0, 0x01E, 0x17F}};
#endif

#if TARGET == TARGET_PSP || defined(USE_PLAYER_MARIA)

#if TARGET == TARGET_PSP
// Appears that the data might have just been an array of s32.
// But that's much harder to read. This macro takes the pointer
// and index, and treats it as if it was S32 for the sake of indexing.
// For pointer p and index i, returns &p[i]
#define PTR_CVT(p, i) &(((s32*)p)[(i) * (sizeof(*p) / sizeof(s32*))])
#define F2U(x) (x)
#else
// PC: a pointer is 8 bytes on 64-bit, so index the table itself
#define PTR_CVT(p, i) (&(p)[i])
// a negative float to u32: MIPS wraps it, AArch64 makes it 0
#define F2U(x) ((s32)(x))
float func_psp_089260AC(float); // sin (pl_maria.c)
float func_psp_089260D0(float); // cos
#endif

Primitive* func_psp_090E4828(Primitive* prim) {
    RicSubwpnIconParams* ptr;

    if (g_Status.subWeapon == 0) {
        prim->drawMode = DRAW_HIDE;
    } else {
        if (g_PlayableCharacter == PLAYER_MARIA) {
            ptr = (RicSubwpnIconParams*)PTR_CVT(
                D_psp_09147418, g_Status.subWeapon);
        } else {
            ptr = (RicSubwpnIconParams*)PTR_CVT(
                g_ricSubwpnIcons, g_Status.subWeapon - 1);
        }
        SetTexturedPrimRect(
            prim, ptr->x + 2, ptr->y + 22, ptr->w, ptr->h, ptr->u, ptr->v);
        prim->tpage = ptr->tpage;
        prim->clut = ptr->clut;
        prim->drawMode = DRAW_ABSPOS;
        if (prim->clut == 0x17F) {
            prim->drawMode |= (DRAW_TPAGE | DRAW_TRANSP);
        }
    }
    prim = prim->next;
    prim->drawMode = DRAW_HIDE;
    return prim;
}

void func_psp_090E4968(Primitive* prim, s32 idx, s32 xOffset, s32 yOffset,
                       float xScale, float yScale, s32 arg6) {
    s32 x;
    s32 y;
    s32 w;
    s32 h;
    RicSubwpnIconParams* data;

#ifdef PLATFORM_PSYZ
    // MarInit copies g_Status.subWeapon into the HUD slot before MariaMain
    // (pl_maria.c) wraps a new game's random 5..9 (InitStatsAndGear) onto
    // her 1..4: the same wrap here keeps the read inside the 5 icons
    if ((u32)idx >= LEN(D_psp_09147418)) {
        idx = idx > 0 ? (idx - 1) % 4 + 1 : 0;
    }
#endif
    data = (RicSubwpnIconParams*)PTR_CVT(D_psp_09147418, idx);
    x = (data->x + 2 + xOffset) + (data->w * (1.0f - xScale));
    y = (data->y + 22 + yOffset) + (data->h * (1.0f - yScale));
    w = data->w * xScale;
    h = data->h * yScale;
    prim->x0 = x;
    prim->y0 = y;
    prim->x1 = x + w;
    prim->y1 = y;
    prim->x2 = x;
    prim->y2 = y + h;
    prim->x3 = x + w;
    prim->y3 = y + h;
    prim->u0 = data->u;
    prim->v0 = data->v;
    prim->u1 = data->u + data->w;
    prim->v1 = data->v;
    prim->u2 = data->u;
    prim->v2 = data->v + data->h;
    prim->u3 = data->u + data->w;
    prim->v3 = data->v + data->h;
    func_80107250(prim, arg6 & 0xFF);
    prim->tpage = data->tpage;
    prim->clut = data->clut;
    prim->drawMode = DRAW_ABSPOS | DRAW_COLORS;
    if (prim->clut == 0x17F) {
        prim->drawMode |= (DRAW_TPAGE | DRAW_TRANSP);
    }
}

s32 D_psp_091474B8 = -1;

void func_psp_090E4C18(void) {
    if (D_psp_091474B8 < 0) {
        D_psp_091474B8 = 0;
        D_psp_091CDC80 = g_Status.subWeapon;
        D_psp_091CDC88 = g_Status.D_80097C40;
    }
}

s32 func_psp_090E4C58(void) { return D_psp_091474B8; }

void func_psp_090E4C68(void) {
    D_psp_091CDC80 = g_Status.subWeapon;
    D_psp_091CDC88 = g_Status.D_80097C40;
}

void func_psp_090E4C90(void) {
    if (D_psp_091474B8 < 0) {
        D_psp_091CDC88 = g_Status.D_80097C40;
    } else {
        D_psp_091CDC80 = g_Status.D_80097C40;
    }
}

Primitive* func_psp_090E4CD0(Primitive* prim) {
    float sp2C;
    float sp28;
    float sp24;
    float sp20;
    float sp1C;
    float sp18;
    float sp14;
    float sp10;

    s32 temp_s2;
    u32 temp_s1;
    u32 temp_s0;

    if (D_psp_091474B8 >= 0) {
        sp14 = func_psp_089260AC((3.1415925f * D_psp_091474B8) / 10.0f);
        sp10 = func_psp_089260D0((3.1415925f * D_psp_091474B8) / 10.0f);

        sp2C = 5.0f + (-5.0f * sp10);
        sp28 = -(6.0f * sp14);
        sp24 = 0.9f + (0.099999994f * sp10);

        sp20 = 5.0f - (-5.0f * sp10);
        sp1C = 6.0f * sp14;
        sp18 = 0.9f - (0.099999994f * sp10);

        temp_s1 = F2U(-127.0f + (63.5f * sp10));

        temp_s0 = F2U(-127.0f - (63.5f * sp10));

        D_psp_091474B8++;
        if (D_psp_091474B8 >= 10) {
            D_psp_091474B8 = -1;
            temp_s2 = D_psp_091CDC80;
            D_psp_091CDC80 = D_psp_091CDC88;
            D_psp_091CDC88 = temp_s2;
        }
    }
    if (D_psp_091474B8 < 0) {
        sp2C = 0.0f;
        sp28 = 0.0f;
        sp24 = 1.0f;
        temp_s1 = 0xFF;
        sp20 = 10.0f;
        sp1C = 0.0f;
        sp18 = 0.8f;
        temp_s0 = 0x80;
    }
    func_psp_090E4968(
        prim, D_psp_091CDC80, (int)sp2C, (int)sp28, sp24, sp24, temp_s1);
    prim = prim->next;
    func_psp_090E4968(
        prim, D_psp_091CDC88, (int)sp20, (int)sp1C, sp18, sp18, temp_s0);
    return prim;
}
#endif

void DrawRichterHudSubweapon(void) {
    s32 i;
    s32 temp_s4;
    s32 temp_a0;
    s32 temp_s2;
    Primitive* altPrim;
    Primitive* prim;
    RicSubwpnIconParams* ptr;
    s32 temp_subWeapon;
#ifdef USE_SATURN_MARIA
    Primitive* hundreds;
#endif

#ifdef PLATFORM_PSYZ
    if (g_PlayerHud.primIndex1 < 0 || g_PlayerHud.primIndex2 < 0) {
        return;
    }
#endif
    if (D_8003C744 == 5) {
        prim = &g_PrimBuf[g_PlayerHud.primIndex1];
        while (prim != NULL) {
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }
        prim = &g_PrimBuf[g_PlayerHud.primIndex2];
        while (prim != NULL) {
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }
        return;
    }
    if ((D_8003C744 == 1) && (g_PlayerHud.unk28 == 0)) {
        g_PlayerHud.unk10 = g_Entities[80].hitPoints;
        g_PlayerHud.unk0C = g_PlayerHud.unk10;
        // Not really sure what the point of this is.
        g_PlayerHud.unk1C = (g_PlayerHud.unk0C * 100) / g_PlayerHud.unk10;
        g_PlayerHud.unk20 = 100;
        g_PlayerHud.unk28 = 1;
        D_80139008 = g_Status.hearts;
    }
    if ((D_8003C744 == 2) && (g_PlayerHud.unk28 == 1)) {
        g_PlayerHud.unk10 = g_Entities[85].hitPoints;
        g_PlayerHud.unk0C = g_PlayerHud.unk10;
        g_PlayerHud.unk28 = 2;
    }
    if (g_PlayerHud.unk28 != 100) {
        if (D_8003C744 == 1) {
            g_PlayerHud.unk0C = g_Entities[80].hitPoints;
        }
        if (D_8003C744 == 2 || D_8003C744 == 3) {
            g_PlayerHud.unk0C = g_Entities[85].hitPoints;
        }
        if (g_PlayerHud.unk0C < 0) {
            g_PlayerHud.unk0C = 0;
        }
    }
    if (g_PlayerHud.displayHP < g_Status.hp) {
        g_PlayerHud.displayHP++;
        D_801397FC = 1;
    }
    if (g_PlayerHud.displayHP > g_Status.hp) {
        g_PlayerHud.displayHP--;
    }
    if (D_8003C744 == 1) {
        if (g_PlayerHud.unk1C <
            ((g_PlayerHud.unk0C * 100) / g_PlayerHud.unk10)) {
            g_PlayerHud.unk1C++;
        }
        if (g_PlayerHud.unk1C >
            ((g_PlayerHud.unk0C * 100) / g_PlayerHud.unk10)) {
            g_PlayerHud.unk1C--;
        }
    }
    if (D_8003C744 == 2 || D_8003C744 == 3) {
        if (g_PlayerHud.unk1C != 0) {
            g_PlayerHud.unk1C--;
        }
        if (g_PlayerHud.unk20 <
            ((g_PlayerHud.unk0C * 100) / g_PlayerHud.unk10)) {
            g_PlayerHud.unk20++;
        }
        if (g_PlayerHud.unk20 >
            ((g_PlayerHud.unk0C * 100) / g_PlayerHud.unk10)) {
            g_PlayerHud.unk20--;
        }
    }
    if ((D_8003C744 != 0) && (g_PlayerHud.unk14 != 0)) {
        g_PlayerHud.unk14--;
    }
    prim = &g_PrimBuf[g_PlayerHud.primIndex1];
    prim = prim->next;
    SetPrimRect(prim, g_PlayerHud.unk14 + 0xD8, 0x16, 0x20, 0x60);
    if ((D_8003C744 == 3) && (g_PlayerHud.unk20 == 0) &&
        ((g_PlayerHud.unk24 == 0) || (g_PlayerHud.unk24 >= 0x33U))) {
        prim->drawMode = DRAW_HIDE;
        // The i variable is not used, but is set up in the for-loop.
        for (altPrim = &g_PrimBuf[g_PlayerHud.primIndex2], i = 0;
             altPrim != NULL; i++, altPrim = altPrim->next) {
            if (altPrim->p2) {
                continue;
            }
            altPrim->drawMode = DRAW_ABSPOS | DRAW_COLORS;
            if (altPrim->p1) {
                altPrim->p1--;
                continue;
            }
            temp_a0 = rand() & 1;
            altPrim->y0 += temp_a0;
            altPrim->y1 += temp_a0;
            temp_a0 = (rand() & 3) + 1;
            altPrim->y2 += temp_a0;
            altPrim->y3 += temp_a0;
            altPrim->drawMode = DRAW_ABSPOS | DRAW_COLORS;
            if (altPrim->r2 >= 3) {
                temp_s2 = altPrim->r2 - 3;
                func_801071CC(altPrim, temp_s2, 2);
                func_801071CC(altPrim, temp_s2, 3);
            }
            if (altPrim->y2 >= 0x100) {
                altPrim->drawMode =
                    DRAW_ABSPOS | DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;
                if (altPrim->r0) {
                    temp_s2 = altPrim->r0--;
                    func_801071CC(altPrim, temp_s2, 0);
                    func_801071CC(altPrim, temp_s2, 1);
                }
                if (altPrim->y2 >= 0x180) {
                    altPrim->drawMode =
                        DRAW_ABSPOS | DRAW_UNK_40 | DRAW_TPAGE2 | DRAW_TPAGE |
                        DRAW_COLORS | DRAW_TRANSP;
                }
            }
            if (altPrim->y2 >= 0x200) {
                altPrim->drawMode = DRAW_HIDE;
                altPrim->p2 = 1;
            }
        }
    }

    prim = prim->next;
    temp_s4 = (g_PlayerHud.displayHP * 0x5B) / g_Status.hpMax;
    prim->y0 = prim->y1 = prim->y2 - temp_s4;
    prim = prim->next;
    SetPrimRect(prim, g_PlayerHud.unk14 + 0xE4, 0x70, 9, 3);
    temp_s4 = (g_PlayerHud.unk1C * 0x5B) / 100;
    if (temp_s4 < 0) {
        temp_s4 = 0;
    }
    prim->y0 = prim->y1 = prim->y2 - temp_s4;
    if (!(prim->p2--)) {
        prim->p1++;
        if (prim->p1 == 9) {
            prim->p1 = 0;
        }
        if (D_8003C744 == 2) {
            prim->p2 = 1;
        } else {
            prim->p2 = 4;
        }
        prim->clut = prim->p1 + 0x103;
    }
    temp_s2 = prim->clut;
    prim = prim->next;
    SetPrimRect(prim, g_PlayerHud.unk14 + 0xEC, 0x70, 9, 3);
    temp_s4 = (g_PlayerHud.unk20 * 0x5B) / 100;
    if (temp_s4 > 0x5B) {
        temp_s4 = 0x5B;
    }
    prim->y0 = prim->y1 = prim->y2 - temp_s4;
    prim->clut = temp_s2;
    prim = prim->next;

    prim->u0 = (g_Status.hearts / 10) * 8;
    prim->v0 = 0x60;
    prim->u1 = ((g_Status.hearts / 10) * 8) + 8;
    prim->v1 = 0x60;
    prim->u2 = (g_Status.hearts / 10) * 8;
    prim->v2 = 0x68;
    prim->u3 = ((g_Status.hearts / 10) * 8) + 8;
    prim->v3 = 0x68;
    // Perhaps flashes the heart numbers when you have enough for a crash
    if (g_Player.status & PLAYER_STATUS_UNK200000) {
        if (g_Timer & 2) {
            prim->clut = 0x103;
        } else {
            prim->clut = 0x100;
        }
    } else {
        prim->clut = 0x103;
    }
    altPrim = prim;
    prim = prim->next;
    prim->u0 = (g_Status.hearts % 10) * 8;
    prim->v0 = 0x60;
    prim->u1 = ((g_Status.hearts % 10) * 8) + 8;
    prim->v1 = 0x60;
    prim->u2 = (g_Status.hearts % 10) * 8;
    prim->v2 = 0x68;
    prim->u3 = ((g_Status.hearts % 10) * 8) + 8;
    prim->v3 = 0x68;

    prim->clut = altPrim->clut;
    prim->drawMode = altPrim->drawMode;
#ifdef USE_SATURN_MARIA
    // 100 hearts and more: the tens digit wraps, the hundreds prim (the last
    // of the chain, DrawRichterHud) shows the rest
    if (g_Status.hearts >= 100) {
        altPrim->u0 = altPrim->u2 = ((g_Status.hearts / 10) % 10) * 8;
        altPrim->u1 = altPrim->u3 = altPrim->u0 + 8;
    }
    hundreds = prim->next->next->next->next;
    hundreds->u0 = hundreds->u2 = (g_Status.hearts / 100 % 10) * 8;
    hundreds->u1 = hundreds->u3 = hundreds->u0 + 8;
    hundreds->clut = altPrim->clut;
    hundreds->drawMode = g_Status.hearts >= 100 ? altPrim->drawMode : DRAW_HIDE;
    // Saturn Maria's MP comes back 1 every 16 frames while the game runs
    // (GAME.PRG UpdateCompactStatusHud 0x06076A04, src/saturn/game_2a.c:951)
    if (g_PlayableCharacter == PLAYER_MARIA_SATURN && !g_PlayerHud.unk24 &&
        !(g_Status.D_80097BF8 & 1)) {
        if (!(g_Timer & 0xF)) {
            g_Status.mp++;
        }
        if (g_Status.mp > g_Status.mpMax) {
            g_Status.mp = g_Status.mpMax;
        }
    }
#endif
    prim = prim->next;

#if TARGET == TARGET_PSP || defined(USE_PLAYER_MARIA)

    if (g_PlayableCharacter == PLAYER_MARIA) {
        prim = func_psp_090E4CD0(prim);
    } else {
        prim = func_psp_090E4828(prim);
    }

#else
    // With no Maria, notice that this is just like func_psp_090E4828
    temp_subWeapon = g_Status.subWeapon;
    if (temp_subWeapon == 0) {
        prim->drawMode = DRAW_HIDE;
    } else {
        // Change from "0 is no subweapon" to "0 is first subweapon"
        temp_subWeapon--;
        ptr = &g_ricSubwpnIcons[temp_subWeapon];
        SetTexturedPrimRect(
            prim, ptr->x + 2, ptr->y + 22, ptr->w, ptr->h, ptr->u, ptr->v);
        prim->tpage = ptr->tpage;
        prim->clut = ptr->clut;
        prim->drawMode = DRAW_ABSPOS;
        if (prim->clut == 0x17F) {
            prim->drawMode |= (DRAW_TPAGE | DRAW_TRANSP);
        }
    }

#endif

    prim = prim->next;

    if (g_PlayerHud.unk24 == 0) {
        return;
    }
    // This acts like a switch, but does not appear to match if you try one.
    // Checking != 0 is redundant due to the prior if-block.
    if (g_PlayerHud.unk24 != 0 && g_PlayerHud.unk24 < 9) {
        prim->clut = g_PlayerHud.unk24 + 0x102;
        g_PlayerHud.unk24++;
    } else if (g_PlayerHud.unk24 == 9) {
        SetTexturedPrimRect(prim, 0x21, 0x18, 0x40, 0x10, 0x40, 0);
        prim->clut = 0x103;
        g_PlayerHud.unk24++;
    } else if (g_PlayerHud.unk24 == 10) {
        SetTexturedPrimRect(prim, 0x21, 0x1C, 0x40, 8, 0x40, 0x10);
        g_PlayerHud.unk24++;
    } else if (g_PlayerHud.unk24 == 11) {
        SetTexturedPrimRect(prim, 0x21, 0x18, 0x40, 0x10, 0x40, 0x18);
        g_PlayerHud.unk24++;
    } else if (g_PlayerHud.unk24 == 12) {
        SetTexturedPrimRect(prim, 0x21, 0x14, 0x40, 0x18, 0x40, 0x40);
        prim->clut = 0x112;
        g_PlayerHud.unk24++;
    } else if (13 <= g_PlayerHud.unk24 && g_PlayerHud.unk24 <= 20) {
        prim->clut = 0x112 - (g_PlayerHud.unk24 - 13);
        g_PlayerHud.unk24++;
    } else if (g_PlayerHud.unk24 == 21) {
    } else if (51 <= g_PlayerHud.unk24 && g_PlayerHud.unk24 <= 58) {
        prim->clut = g_PlayerHud.unk24 + 0xD8;
        g_PlayerHud.unk24++;
    } else if (g_PlayerHud.unk24 == 59) {
        SetTexturedPrimRect(prim, 0x21, 0x18, 0x40, 0x10, 0x40, 0x18);
        prim->clut = 0x103;
        g_PlayerHud.unk24++;
    } else if (g_PlayerHud.unk24 == 60) {
        SetTexturedPrimRect(prim, 0x21, 0x1C, 0x40, 8, 0x40, 0x10);
        g_PlayerHud.unk24++;
    } else if (g_PlayerHud.unk24 == 61) {
        SetTexturedPrimRect(prim, 0x21, 0x18, 0x40, 0x10, 0x40, 0);
        g_PlayerHud.unk24++;
    } else if (g_PlayerHud.unk24 == 62) {
        SetTexturedPrimRect(prim, 0x21, 0x14, 0x40, 0x18, 0x40, 0x28);
        prim->clut = 0x10A;
        g_PlayerHud.unk24++;
    } else if (63 <= g_PlayerHud.unk24 && g_PlayerHud.unk24 <= 70) {
        prim->clut = 0x10A - (g_PlayerHud.unk24 - 63);
        g_PlayerHud.unk24++;
    } else if (g_PlayerHud.unk24 == 71) {
        g_PlayerHud.unk24 = 0;
    }
}

// original name: status_pause
bool StatusPause(s32 arg0) {
    if (arg0 == 0) {
        if (g_PlayerHud.unk24 == 0) {
            g_PlayerHud.unk24 = 1;
            return true;
        }
        return false;
    } else if (arg0 == 1) {
        if (g_PlayerHud.unk24 == 0x15) {
            g_PlayerHud.unk24 = 0x33;
            return true;
        }
        return false;
    }
    return true;
}

#ifdef PLATFORM_PSYZ
// Alucard HUD, the owner's layout of 2026-11-25 (HUD editor): the frame holds
// two bars (red HP on top, blue MP below), small HP and MP numbers above and
// below the frame. The left orb holds the sub-weapon icon; the hearts gauge
// is a liquid in the orb glass behind it (owner, 2026-11-28), with a heart
// icon and the big hearts number under it. The Pocket (third hand) icon and its count sit right of the frame.
// Hud_PatchVram makes the art.
// The chain draws in order, and psyz keeps an HD number only when no later
// primitive overlaps it (sdl3_gl.c Hd_OverHide): the bar and icons come
// first, the numbers last. The orb and the flask are at priority 0x1EF, one
// slot before the rest (0x1F0), so the sub-weapon (chain 0..2) draws over
// them.
#define HUD_ORB 4
#define HUD_HP_BAR 6
#define HUD_HEART 7
#define HUD_THIRD_HAND 8    // the Pocket icon
// the hearts gauge: ONE textured prim, the flask picture (HUD_FLASK_*)
#define HUD_ARC 9 // the liquid picture
#define HUD_THIRD_DIGITS (HUD_ARC + 1)       // 4 prims, its count
#define HUD_HP_DIGITS (HUD_THIRD_DIGITS + 4) // 4 prims
#define HUD_HEART_DIGITS (HUD_HP_DIGITS + 4) // 4 prims
#define HUD_MP_DIGITS (HUD_HEART_DIGITS + 4) // 4 prims
#define HUD_ALL (HUD_MP_DIGITS + 4)
// the Pocket icon: slot 0x1C of the icon page (0x1D..0x1F are the Pocket food
// and the toast, 0x10..0x17 the Equip menu)
#define HUD_THIRD_SLOT 0x1C
// the whole HUD 3 px lower than the mockup: rows 0..19 of the screen are
// clipped, and the HP number starts at row 17 in the mockup
#define HUD_DY 3
// the third-hand item: 16x16 right of the frame
#define HUD_THIRD_HAND_X 90
#define HUD_THIRD_HAND_Y (23 + HUD_DY)
// its count: hearts digits, NO "x" (owner), top-left of the digits at icon +
// (8, 7)
#define HUD_THIRD_HAND_NX (HUD_THIRD_HAND_X + 8)
#define HUD_THIRD_HAND_NY (HUD_THIRD_HAND_Y + 7)
// free 8x6 spot in tpage 0x1F for the heart icon (moved out of the frame)
#define HUD_HEART_U 0xF0
#define HUD_HEART_V 0xF0
// free 52x8 spot in tpage 0x1F for the red HP bar strip
#define HUD_HPBAR_U 0xA0
#define HUD_HPBAR_V 0xE8
// The flask picture (HUD_FLASK_W x HUD_FLASK_H, 4 bits a pixel) and its 16
// colours, in free VRAM of tpage 0x1F. Free: both F_GAME.BIN and F_GAME2.BIN
// hold only zeros at u 160..255, v 232..255 (the HP strip, the heart and the
// flask are the only users), and no loader of the game writes there.
#define HUD_FLASK_U 212 // 7 words: x 1013..1019, past the HP strip (u < 212)
#define HUD_FLASK_V 232 // 23 rows: y 488..510, above the CLUT row
#define HUD_FLASK_W 26
#define HUD_FLASK_H 23
#define HUD_FLASK_CLUT_X 1008 // u 192..255 of the last row (v 255, y 511)
#define HUD_FLASK_CLUT_Y 511
#define HUD_FLASK_CLUT 0x3FD // a g_ClutIds slot (0x3FE, 0x3FF: lang.c)
static u32 g_HudFlaskKey; // what the VRAM holds (level, tilt, colour); 0 = nothing
static u32 g_HudFlaskImgKey; // the still flask picture in VRAM; 0 = unknown
// The status CLUT of the HP bar (Hud_HpClut): u 128..191 of the last row (v
// 255, y 511): zero in both F_GAME files, as the other rows from 254 down;
// g_ClutIds slot 0x3FC is unused.
#define HUD_HP_CLUT_X 992
#define HUD_HP_CLUT_Y 511
#define HUD_HP_CLUT 0x3FC
static u8 g_HudHpClut; // the status the VRAM CLUT holds; 0 = nothing

#define HUD_PIX(b, u, v) (((b)[(v) * 32 + (u) / 4] >> ((u) % 4 * 4)) & 15)
static void Hud_SetPix(u16* b, s32 u, s32 v, s32 c) {
    u16* hw = &b[v * 32 + u / 4];
    *hw = (*hw & ~(15 << (u % 4 * 4))) | (c << (u % 4 * 4));
}

// tpage 0x1F u 0..127, v 0..47 as F_GAME has it (hud_style = classic) and as
// Hud_PatchVram patches it
static u16 g_HudArt[32 * 48], g_HudArtOrig[32 * 48];
static u8 g_HudArtOrigLoaded; // VRAM holds g_HudArtOrig
static u8 g_HudLaidOut;       // Hud_Layout moved the prims of DrawHud

// Called right after F_GAME is loaded to VRAM (src/pc/sim_pc.c), so the
// source pixels are always the original ones. Richter's HUD uses tpage
// 0x1B, so F_GAME2 is safe to patch too.
void Hud_PatchVram(void) {
    u16* vram = g_HudArt;
    u16* orig = g_HudArtOrig;
    static u16 damage[32 * 9];
    static u16 heart[2 * 6];
    static const u8 track2[5] = {6, 7, 8, 9, 11};
    RECT r = {960, 256, 32, 48}; // tpage 0x1F u 0..127, v 0..47
    RECT rd = {640, 320, 32, 9}; // the damage numbers at u 0x20..0x6F
    RECT rh = {960 + HUD_HEART_U / 4, 256 + HUD_HEART_V, 2, 6};
    static u16 hpBar[13 * 8];
    RECT rb = {960 + HUD_HPBAR_U / 4, 256 + HUD_HPBAR_V, 13, 8};
    s32 i, u, v, c;

    g_HudFlaskKey = 0; // the tileset load wiped the flask: draw it again
    g_HudFlaskImgKey = 0;
    g_HudHpClut = 0;
#ifdef USE_SATURN_MARIA
    HudSat_Reload();
#endif
    DrawSync(0);
    StoreImage(&r, (u_long*)vram);
    DrawSync(0);
    for (i = 0; i < LEN(g_HudArt); i++) {
        orig[i] = vram[i];
    }
    // heart icon: frame rows 12..17, cols 16..23 (u 0x30..0x37)
    for (v = 0; v < 6; v++) {
        heart[v * 2] = orig[(12 + v) * 32 + 0x30 / 4];
        heart[v * 2 + 1] = orig[(12 + v) * 32 + 0x30 / 4 + 1];
    }
    LoadImage(&rh, (u_long*)heart);
    // frame (u 0x20): second bar track in rows 11..17 from the first one,
    // with its orange end cap
    for (u = 0x20; u < 0x20 + 51; u++) {
        if (u < 0x20 + 45) {
            Hud_SetPix(vram, u, 11, HUD_PIX(orig, u, 6));
            Hud_SetPix(vram, u, 12, HUD_PIX(orig, u, 5));
        }
        for (v = 0; v < 5; v++) {
            Hud_SetPix(vram, u, 13 + v, HUD_PIX(orig, u, track2[v]));
        }
    }
    // orb (u 0): blank centre without the "HP" label and marks
    for (v = 6; v < 26; v++) {
        for (u = 5; u < 26; u++) {
            c = HUD_PIX(orig, u, v);
            if (c == 0xA || c == 1) {
                Hud_SetPix(vram, u, v, 9);
            }
        }
    }
    // hearts digits (u 0x20.., v 0x20..0x27): the shapes of the damage
    // numbers (owner, 2026-12-25) in the white of 0x196: outline 2 -> 1, fill
    // 4 -> 6 and 5 -> 15. That font holds 1..9, 0 and its 0 is a row shorter:
    // one row of it draws twice. tools/hud_digits.py does the same before its
    // hash.
    StoreImage(&rd, (u_long*)damage);
    DrawSync(0);
    for (v = 0; v < 8; v++) {
        for (u = 0; u < 0x50; u++) {
            i = u < 8 && v < 3 ? v + 2 : v + 1;
            c = HUD_PIX(damage, 0x20 + (u + 0x48) % 0x50, i);
            Hud_SetPix(vram, 0x20 + u, 0x20 + v,
                       c == 2 ? 1 : c == 4 ? 6 : c == 5 ? 15 : 0);
        }
    }
    LoadImage(&r, (u_long*)vram);
    g_HudArtOrigLoaded = 0;
    // HP bar: the bar strip turned flat (50x8 at u/v HUD_HPBAR_U/V), its
    // blue colours moved to the free 0x174 entries that Hud_PatchClut makes red
    for (i = 0; i < LEN(hpBar); i++) {
        hpBar[i] = 0;
    }
    for (u = 0; u < 50; u++) {
        for (v = 0; v < 8; v++) {
            // screen row v of the turned strip = strip column 7 - v
            c = D_800C52F8[10][4 + u * 4 + (7 - v) / 2] >> ((7 - v) % 2 * 4) &
                15;
            c = c == 3 ? 8 : c == 4 ? 10 : c == 5 ? 11 : c == 7 ? 12
                : c == 15 ? 13 : c;
            hpBar[v * 13 + u / 4] |= c << (u % 4 * 4);
        }
    }
    LoadImage(&rb, (u_long*)hpBar);
    DrawSync(0);
}

// Palette 0x174 (the bar strip) uses entries 2..7 and 15. Entries 8 and
// 10..13 get the red HP colours of the mockup (owner, 2026-11-24).
void Hud_PatchClut(u16* clut) {
    static const u16 red[5] = {0x0C09, 0x0011, 0x153E, 0x085A, 0x5B3F};
    u16* pal = &clut[(0x174 - 0x100) * 16];
    s32 i;

    if (pal[5] != 0x79A0) { // not the Alucard bar palette (F_GAME2)
        return;
    }
    pal[8] = red[0];
    for (i = 1; i < 5; i++) {
        pal[9 + i] = red[i];
    }
}

static void Hud_Quad(
    Primitive* p, s32 x0, s32 y0, s32 x1, s32 y1, s32 u, s32 v, s32 w, s32 h) {
    p->x0 = p->x2 = x0;
    p->x1 = p->x3 = x1;
    p->y0 = p->y1 = y0;
    p->y2 = p->y3 = y1;
    p->u0 = p->u2 = u;
    p->u1 = p->u3 = u + w;
    p->v0 = p->v1 = v;
    p->v2 = p->v3 = v + h;
}

// The bar strip (u 0x70, loaded full) is drawn turned: its rows run along x
// from the left, so the fill shows rows 0..len-1.
static void Hud_Bar(Primitive* p, s32 x, s32 y, s32 len, u16 mode) {
    len = CLAMP(len, 0, 50);
    p->x0 = p->x1 = x;
    p->x2 = p->x3 = x + len;
    p->y0 = p->y2 = y + 8;
    p->y1 = p->y3 = y;
    p->u0 = p->u2 = 0x70;
    p->u1 = p->u3 = 0x78;
    p->v0 = p->v1 = 0;
    p->v2 = p->v3 = len;
    p->drawMode = len ? mode : DRAW_HIDE;
}

#ifdef FIX_UB
#include <psyz/video.h>
// The digits draw at 5 quarters of a game pixel. At the integer window scale
// those texels come out 1 or 2 device pixels wide, so the digits look garbled.
// Without the HD digits they draw at 1x instead, one device block per texel.
// The HD digits keep 5/4 (the HD pack is made for it).
#define HUD_DIGITS_HD_RECT 968, 280, 20, 16, 4
static s32 Hud_DigitQ(void) {
    int tw, th;
    return Psyz_HdTexSize(HUD_DIGITS_HD_RECT, &tw, &th) ? 5 : 4;
}
#else
#define Hud_DigitQ() 5
#endif

// A number in 4 prims, a digit each 4 texels (they share the outline). align:
// -1 = x is the left edge, 0 = the centre, 1 = the right edge. font: 0 = the
// HP and MP digits, 1 = the hearts digits.
static void Hud_Number(
    Primitive** p, s32 value, s32 x, s32 y, s32 align, s32 font) {
    s32 q = Hud_DigitQ(); // the scale in quarters
    s32 nd, div, k, w4, x8;

    for (nd = 1, div = 10; nd < 4 && value >= div; nd++, div *= 10) {
    }
    if (value >= div) {
        value = div - 1;
    }
    w4 = ((nd - 1) * 4 + 8) * q;
    // in eighths of a pixel, so a centred odd w4 is exact: each edge is
    // rounded once
    x8 = x * 8 - (align > 0 ? w4 * 2 : align == 0 ? w4 : 0);
    for (k = 0; k < 4; k++) {
        if (k >= nd) {
            p[k]->drawMode = DRAW_HIDE;
            continue;
        }
        div /= 10;
        Hud_Quad(p[k], (x8 + k * 4 * q * 2 + 4) >> 3, y,
                 (x8 + (k * 4 + 8) * q * 2 + 4) >> 3, y + 8 * q / 4,
                 0x20 + (value / div) % 10 * 8, 0x18 + font * 8, 8, 8);
        p[k]->clut = 0x196;
        p[k]->drawMode = DRAW_ABSPOS;
    }
}

// the colour of a number that Hud_Number laid out in this frame
static void Hud_Tint(Primitive** p, u8 r, u8 g, u8 b) {
    Primitive* prim;
    s32 k;

    for (k = 0; k < 4; k++) {
        prim = p[k];
        if (prim->drawMode == DRAW_HIDE) {
            continue;
        }
        prim->r0 = prim->r1 = prim->r2 = prim->r3 = r;
        prim->g0 = prim->g1 = prim->g2 = prim->g3 = g;
        prim->b0 = prim->b1 = prim->b2 = prim->b3 = b;
        prim->drawMode = DRAW_ABSPOS | DRAW_COLORS;
    }
}

// Hearts gauge: the liquid in a disc over the left orb glass, behind the
// sub-weapon icon (owner, 2026-11-28; the disc 2026-11-29). Its area is
// hearts / max; its surface stays level when the console tilts (the
// accelerometer, Port_PadTilt) and waves a little. It is drawn on the CPU
// every frame into a 26x23 4bpp picture in free VRAM with its own 16-colour
// CLUT, one textured prim.
#define HUD_FLASK_CX 16
#define HUD_FLASK_CY (35 + HUD_DY)
#include "hud_liquid.h" // the liquid: colours, disc, Hud_LiquidFrame

// The HP bar CLUT: 0x174 while the player has no status. With one, a copy of
// 0x174 whose liquid entries take the status colour (RGB, as MENU_TINT in
// menu.c: stone 0x606060, poison 0x30FF30, curse 0x7020FF; same priority).
// Roles in the strip (original entry -> entry the strip draws): a main
// 5 -> 11, b dark 4 -> 10, d highlight 15 -> 13, e light 6 -> 6,
// f 7 -> 12, g outline 2 -> 2 (kept), h darkest 3 -> 8.
static u16 Hud_HpClut(void) {
    static const u8 tint[3][3] = {{96, 96, 96}, {48, 255, 48}, {112, 32, 255}};
    static u16 pal[16];
    u16 q[7];
    s32 st;

    st = g_Player.status & PLAYER_STATUS_STONE    ? 1
         : g_Player.status & PLAYER_STATUS_POISON ? 2
         : g_Player.status & PLAYER_STATUS_CURSE  ? 3
                                                  : 0;
    if (!st) {
        return 0x174;
    }
    if (st != g_HudHpClut) {
        RECT rs = {(g_ClutIds[0x174] & 0x3F) << 4, g_ClutIds[0x174] >> 6, 16, 1};
        RECT rd = {HUD_HP_CLUT_X, HUD_HP_CLUT_Y, 16, 1};

        g_HudHpClut = st;
        DrawSync(0);
        StoreImage(&rs, (u_long*)pal);
        DrawSync(0);
        Hud_Liquid(q, tint[st - 1][0], tint[st - 1][1], tint[st - 1][2]);
        pal[11] = q[0];
        pal[10] = q[1];
        pal[13] = q[2];
        pal[6] = q[3];
        pal[12] = q[4];
        pal[8] = q[6];
        LoadImage(&rd, (u_long*)pal);
    }
    g_ClutIds[HUD_HP_CLUT] = GetClut(HUD_HP_CLUT_X, HUD_HP_CLUT_Y);
    return HUD_HP_CLUT;
}

// The level shown moves to the real one: it pours in, drains faster. Pixels
// of 280 a frame (a full disc: 140 and 56 frames).
#define HUD_POUR 2
#define HUD_EMPTY 5

static void Hud_Arc(Primitive* p, s32 cost, s32 sweep) {
    static u16 img[7 * HUD_FLASK_H], pal[16];
    RECT ri = {960 + HUD_FLASK_U / 4, 256 + HUD_FLASK_V, 7, HUD_FLASK_H};
    RECT rc = {HUD_FLASK_CLUT_X, HUD_FLASK_CLUT_Y, 16, 1};
    s32 h, m, n, c, x, y, pad;
    u32 key, still;
    static s32 shown, room;
    static u32 drawn;
    s32 here;

    h = g_Status.hearts;
    m = g_Status.heartsMax;
    h = m > 0 ? CLAMP(h, 0, m) : 0;
    n = m > 0 ? (h * 560 + m) / (m * 2) : 0; // pixels of 280, rounded
    if (h && !n) {
        n = 1;
    }
    // after a load (the flask is wiped, or the HUD was away) or in a new room:
    // the real level
    here = g_StageId << 16 | g_Tilemap.left << 8 | g_Tilemap.top;
    if (!g_HudFlaskKey || here != room || g_GameTimer - drawn > 8) {
        shown = n;
    } else {
        shown += CLAMP(n - shown, -HUD_EMPTY, HUD_POUR);
    }
    room = here;
    drawn = g_GameTimer;
    c = 0;
    if (m > 0 && h == m && shown == n) { // full: once the level is there
        c = 1;
    } else if (g_Status.subWeapon && cost > 0) {
        c = h < cost * 2 ? 2 : h < cost * 3 ? 3 : 0;
    }
    n = shown;
    // motion off: the picture depends on n, c and sweep only (T194)
    still = 0x80000000u | n | c << 9 | sweep << 11;
    if (g_HudLiquidSim || g_HudFlaskImgKey != still || !g_HudFlaskKey) {
        pad = g_HudLiquidSim ? Port_PadTilt() : 0; // first: it reads the shake
        key = Hud_LiquidFrame(img, pal, h, n, c, pad,
                              g_HudLiquidSim ? Port_PadShake() : 0,
                              g_GameTimer & 0xFFFFF, sweep, g_HudLiquidSim);
        if (g_HudLiquidSim || g_HudFlaskImgKey != still) {
            LoadImage(&ri, (u_long*)img);
            g_HudFlaskImgKey = g_HudLiquidSim ? 0 : still;
        }
        if (g_HudFlaskKey != key) {
            g_HudFlaskKey = key;
            LoadImage(&rc, (u_long*)pal);
        }
    }
    g_ClutIds[HUD_FLASK_CLUT] = GetClut(HUD_FLASK_CLUT_X, HUD_FLASK_CLUT_Y);
    x = HUD_FLASK_CX - 13;
    y = HUD_FLASK_CY - 13;
    Hud_Quad(p, x, y, x + HUD_FLASK_W, y + HUD_FLASK_H, HUD_FLASK_U,
             HUD_FLASK_V, HUD_FLASK_W, HUD_FLASK_H);
    p->tpage = 0x1F;
    p->clut = HUD_FLASK_CLUT;
    p->priority = 0x1EF; // with the orb: under the sub-weapon icon
    p->drawMode = DRAW_ABSPOS;
}

// The sub-weapon exactly as it lies on the floor (owner, 2026-12-16): the
// pickup of EntityPrizeDrop (DRA bank 3, in VRAM in every stage) at 1:1, with
// its own CLUTs, outline and flame. Poses by g_Status.subWeapon, the ones of
// e_collect.h g_SubweaponAnimPrizeDrop: 8 poses of 5 frames, at most 3 parts.
// The item (not its flame, the texels from v 240 on) is centred on the flask;
// it moves down when the flame would leave the clip (screen rows from 20).
// Owner tuning of 2026-12-17, second pass (the page
// research\hud_icon_page): offset in game pixels from the default place
// above, scale %; "position" = top-left of the item:
//  1 Dagger        (0,-1)  100  position (4,29)
//  2 Axe           (0,0)   100  position (4,26)
//  3 Holy Water    (0,0)   100  position (8,26)
//  4 Cross         (0,0)   100  position (4,33)
//  5 Bible         (-1,-5)  90  position (8,27)
//  6 Stopwatch     (0,0)   100  position (8,26)
//  7 Rebound Stone (-1,1)  100  position (7,31)
//  8 Vibhuti       (-2,0)   95  position (3,34)
//  9 Agunea        (0,-3)   80  position (7,27)
// As the page (geo): size = round(item size * scale), top-left =
// round(item centre - size / 2) + offset. Each quad edge keeps its distance
// from the item top-left times the scale, so the parts and the halo stay
// joined; the texels stay 1:1 (nearest neighbour).
static const s8 g_HudSubTune[10][3] = {
    {0, 0, 100}, {0, -1, 100}, {0, 0, 100}, {0, 0, 100}, {0, 0, 100},
    {-1, -5, 90}, {0, 0, 100}, {-1, 1, 100}, {-2, 0, 95}, {0, -3, 80}};

// v scaled by sc % about c, rounded half away from c
static s32 Hud_SubScale(s32 v, s32 c, s32 sc) {
    v = (v - c) * sc;
    return c + (v >= 0 ? (v + 50) / 100 : -((50 - v) / 100));
}

static void Hud_SubWeapon(Primitive** p) {
    static const u8 poses[10] = {
        0, 0x42, 0x3A, 0x32, 0x2A, 0x52, 0x4A, 0x5A, 0x62, 0x6A};
    s32 base, i, n, h, x, y, x0, x1, y0, y1, top;
    s32 ix, iy, sx, sy, sc, ax, ay, bx, by;
    // count, then per part: flags, x, y, w, h, clut, tileset, u0, v0, u1, v1
    const s16* part;

    for (i = 0; i < 3; i++) {
        p[i]->drawMode = DRAW_HIDE;
    }
    if (!g_Status.subWeapon || g_Status.subWeapon >= LEN(poses)) {
        return;
    }
    base = poses[g_Status.subWeapon];
    x0 = y0 = 127;
    x1 = y1 = -128;
    top = 0;
    for (i = 0; i < 8; i++) {
        part = D_800A3B70[ANIMSET_DRA(3)][base + i];
        for (n = *part++; n; n--, part += 11) {
            top = MIN(top, part[2]);
            if (part[8] < 240) {
                x0 = MIN(x0, part[1]);
                x1 = MAX(x1, part[1] + part[3]);
                y0 = MIN(y0, part[2]);
                y1 = MAX(y1, part[2] + part[4]);
            }
        }
    }
    x = HUD_FLASK_CX - (x0 + x1) / 2;
    y = MAX(HUD_FLASK_CY - (y0 + y1) / 2, 20 - top);
    sc = g_HudSubTune[g_Status.subWeapon][2];
    ix = x + x0; // the item top-left at the default place
    iy = y + y0;
    // sx, sy: move of the item top-left (the page rounds half up)
    sx = ((2 * ix + x1 - x0 - ((x1 - x0) * sc + 50) / 100 + 1) >> 1) - ix +
         g_HudSubTune[g_Status.subWeapon][0];
    sy = ((2 * iy + y1 - y0 - ((y1 - y0) * sc + 50) / 100 + 1) >> 1) - iy +
         g_HudSubTune[g_Status.subWeapon][1];
    part = D_800A3B70[ANIMSET_DRA(3)][base + g_GameTimer / 5 % 8];
    n = *part++;
    // on the floor part 0 is on top; in the chain the later prim is
    for (i = n - 1; i >= 0; i--, part += 11) {
        h = part[4] - !!(part[0] & 8); // as RenderEntities trims it
        ax = x + part[1];
        ay = y + part[2];
        bx = ax + part[3];
        by = ay + h;
        Hud_Quad(p[i], Hud_SubScale(ax, ix, sc) + sx,
                 Hud_SubScale(ay, iy, sc) + sy, Hud_SubScale(bx, ix, sc) + sx,
                 Hud_SubScale(by, iy, sc) + sy, part[7], part[8], part[3], h);
        p[i]->tpage = part[6] >> 2;
        p[i]->clut = part[5];
        p[i]->priority = 0x1F0; // the range Wide_HudShift moves
        p[i]->drawMode = DRAW_ABSPOS;
    }
}

static void Hud_Layout(void) {
    Primitive* p[HUD_ALL];
    Primitive* prim;
    SubweaponDef subwpn;
    s32 i, k, sweep;

    for (i = 0, prim = &g_PrimBuf[g_PlayerHud.primIndex1];
         prim != NULL && i < HUD_ALL; i++, prim = prim->next) {
        p[i] = prim;
    }
    if (i < HUD_ALL) {
        return;
    }
    // the frame and the orb
    for (i = 3; i < 5; i++) {
        p[i]->y0 = p[i]->y1 = g_HudSpriteY[i] + HUD_DY;
        p[i]->y2 = p[i]->y3 = p[i]->y0 + g_HudSpriteH[i];
    }
    // the sparkle of the icon's small disc sweeps the liquid disc (Hud_Arc);
    // the disc and its gleam dot are not drawn
    sweep = g_Status.subWeapon ? p[1]->p1 : 0; // 1..14 (DrawHudSubweapon)
    Hud_SubWeapon(p);
    p[HUD_ORB]->priority = 0x1EF; // with the flask: under the sub-weapon icon
    // HP bar: the red copy of the strip, drawn flat (mockup colours)
    prim = p[HUD_HP_BAR];
    prim->clut = Hud_HpClut(); // the status colour while the player has one
    k = CLAMP(g_PlayerHud.displayHP * 50 / MAX(1, g_Status.hpMax), 0, 50);
    Hud_Quad(prim, 31, 26 + HUD_DY, 31 + k, 34 + HUD_DY, HUD_HPBAR_U,
             HUD_HPBAR_V, k, 8);
    prim->drawMode = k ? DRAW_ABSPOS : DRAW_HIDE;
    Hud_Bar(p[5], 31, 33 + HUD_DY, g_Status.mp * 50 / MAX(1, g_Status.mpMax),
            DRAW_ABSPOS);
    // numbers: data/textures/common has the digits made bigger for them
    // (tools/hud_digits.py): even pixels at 5/4 scale, over the screen filter
    // (HideHdPictures in src/pc/sotn.c)
    Hud_Number(
        &p[HUD_HP_DIGITS], g_PlayerHud.displayHP, 43, 17 + HUD_DY, 1, 0);
    // HP below 30 % yellow, below 10 % red (owner, 2026-11-24)
    if (g_PlayerHud.displayHP * 10 < g_Status.hpMax) {
        Hud_Tint(&p[HUD_HP_DIGITS], 128, 32, 24);
    } else if (g_PlayerHud.displayHP * 10 < g_Status.hpMax * 3) {
        Hud_Tint(&p[HUD_HP_DIGITS], 128, 112, 0);
    }
    Hud_Number(&p[HUD_MP_DIGITS], g_Status.mp, 43, 41 + HUD_DY, 1, 0);
    // hearts: normal colour, steady green at the maximum (owner, 2026-11-25).
    // Stock flickers green while the sub-weapon is usable. Centred on the
    // flask; 3 digits 1 px left, so they do not touch the MP digits (owner,
    // 2026-11-26)
    Hud_Number(&p[HUD_HEART_DIGITS], g_Status.hearts,
               g_Status.hearts > 99 ? 15 : 16, 40 + HUD_DY, 0, 1);
    if (g_Status.hearts == g_Status.heartsMax) {
        Hud_Tint(&p[HUD_HEART_DIGITS], 0, 136, 0);
    }
    // the flask needs the heart cost of the sub-weapon (Heart Broach applied)
    func_800FE3C4(&subwpn, 0, false);
    Hud_Arc(p[HUD_ARC], subwpn.heartCost, sweep);
    // heart icon "x" at 3/4 (8x6 -> 6x5) at 1,43 under the flask (owner,
    // 2026-11-25)
    prim = p[HUD_HEART];
    Hud_Quad(prim, 1, 43 + HUD_DY, 1 + (8 * 3 + 2) / 4,
             43 + HUD_DY + (6 * 3 + 2) / 4, HUD_HEART_U, HUD_HEART_V, 8, 6);
    prim->clut = 0x172;
    prim->drawMode = DRAW_ABSPOS;
    // the Pocket: its icon right of the frame and its count (hearts digits,
    // no "x"), in prims before the HD numbers. Empty Pocket: nothing drawn.
    prim = p[HUD_THIRD_HAND];
    i = g_QuickEnabled ? g_QuickItem : 0;
    if (i) {
        LoadEquipIcon(g_EquipDefs[i].icon, g_EquipDefs[i].iconPalette,
                      HUD_THIRD_SLOT);
        Hud_Quad(prim, HUD_THIRD_HAND_X, HUD_THIRD_HAND_Y,
                 HUD_THIRD_HAND_X + 16, HUD_THIRD_HAND_Y + 16,
                 (HUD_THIRD_SLOT & 7) * 16, ((HUD_THIRD_SLOT & 0xF8) * 2) | 0x80,
                 16, 16);
        prim->tpage = 0x1A;
        prim->clut = 0x1D0 + HUD_THIRD_SLOT;
        prim->drawMode = DRAW_ABSPOS;
    } else {
        prim->drawMode = DRAW_HIDE;
    }
    Hud_Number(&p[HUD_THIRD_DIGITS], g_Status.equipHandCount[i] + 1,
               HUD_THIRD_HAND_NX, HUD_THIRD_HAND_NY, -1, 1);
    for (k = 0; !i && k < 4; k++) {
        p[HUD_THIRD_DIGITS + k]->drawMode = DRAW_HIDE;
    }
}

// The art and the prims of the chosen hud_style, so the menu switches it at
// once. The improved prims need no setup: Hud_Layout places them every frame.
void DrawHud(void);
static void Hud_SetStyle(s32 classic) {
    RECT r = {960, 256, 32, 48};

    if (classic != g_HudArtOrigLoaded) {
        LoadImage(&r, (u_long*)(classic ? g_HudArtOrig : g_HudArt));
        DrawSync(0);
        g_HudArtOrigLoaded = classic;
    }
    if (classic && g_HudLaidOut) { // back to the stock prims
        FreePrimitives(g_PlayerHud.primIndex1);
        DrawHud();
    }
}
#endif

// original name: status_disp_init
void DrawHud(void) {
    Primitive* prim;
    s32 i;

    D_8013B5E8 = 0;
    g_PlayerHud.displayHP = g_Status.hp;
    g_PlayerHud.g_HealingMailTimer = 0;

    if ((g_StageId == STAGE_ST0) || (g_PlayableCharacter != PLAYER_ALUCARD)) {
        DrawRichterHud();
        return;
    }

#ifdef PLATFORM_PSYZ
    g_HudLaidOut = 0;
    g_PlayerHud.primIndex1 = AllocPrimitivesReverse(PRIM_GT4, HUD_ALL);
    if (g_PlayerHud.primIndex1 < 0) {
        return;
    }
#else
    g_PlayerHud.primIndex1 = AllocPrimitivesReverse(PRIM_GT4, HUD_NUM_SPRITES);
#endif
    prim = &g_PrimBuf[g_PlayerHud.primIndex1];

    for (i = 0; prim != NULL; i++, prim = prim->next) {
#ifdef PLATFORM_PSYZ
        if (i >= HUD_NUM_SPRITES) { // placed by Hud_Layout every frame
            prim->tpage = 0x1F;
            prim->priority = 0x1F0;
            prim->drawMode = DRAW_HIDE;
            continue;
        }
#endif
        SetTexturedPrimRect(
            prim, g_HudSpriteX[i], g_HudSpriteY[i], g_HudSpriteW[i],
            g_HudSpriteH[i], g_HudSpriteU[i], g_HudSpriteV[i]);
        prim->tpage = 0x1F;
        prim->clut = g_HudSpriteClut[i];
        prim->priority = 0x1F0;
        prim->drawMode = g_HudSpriteBlend[i];

        if (i == 5) {
            SetPrimRect(prim, g_HudSpriteX[i], g_HudSpriteY[i], g_HudSpriteH[i],
                        g_HudSpriteW[i]);
            prim->y0 = prim->y2;
            prim->x1 = prim->x0;
            prim->x2 = prim->x3;
            prim->y3 = prim->y1;
        }

        if (i == 1) {
            prim->p1 = 0;
            prim->p2 = (rand() & 0xFF) + 8;
            prim->p3 = (7 & rand()) + 1;
        }
    }
}

void DrawHudSubweapon() {
    SubweaponDef subwpn;
    RECT rect;
    Primitive* prim;

    s32 statXPos;
    s32 hpdiff;
    s32 mpFillSteps;
    s32 digitSpacing;
    u32 clut;
    u32 leading_zeros;
#ifdef PLATFORM_PSYZ
    s32 classic; // sotn.ini hud_style: the stock HUD, else Hud_Layout
#endif

    if (g_StageId == STAGE_ST0 || g_PlayableCharacter != PLAYER_ALUCARD) {
        DrawRichterHudSubweapon();
#if defined(PLATFORM_PSYZ) && defined(USE_SATURN_MARIA)
        // after the stock pass, so the pause plaque timer (unk24) still runs
        if (g_PlayerHud.primIndex1 >= 0 && D_8003C744 != 5) {
            HudSat_Draw(
                &g_PrimBuf[g_PlayerHud.primIndex1], g_PlayerHud.unk24);
        }
#endif
        return;
    }
#ifdef PLATFORM_PSYZ
#ifdef QUICK_TEST
    QuickItem_TestHook();
#endif
    if (g_PlayerHud.primIndex1 < 0) {
        return;
    }
    classic = !g_HudStyle;
    Hud_SetStyle(classic);
    if (classic) // else the port draws the floor pickup (Hud_SubWeapon)
#endif
    func_800EB4F8(D_800C52F8[g_Status.subWeapon], 0, 0x3C0, 0x120);
    prim = &g_PrimBuf[g_PlayerHud.primIndex1];
    if (g_Status.subWeapon != 0) {
        prim->drawMode = DRAW_ABSPOS | DRAW_TPAGE2 | DRAW_TPAGE | DRAW_TRANSP;
        prim = prim->next;
        prim->p2--;
        if (!prim->p2) {
            prim->p1 += 1;
            if (prim->p1 == 0xF) {
                prim->p1 = 0;
                prim->p2 = (rand() & 0xFF) + 8;
                prim->p3--;
                if (prim->p3) {
                    prim->p1 = 1;
                    prim->p2 = 1;
                } else {
                    prim->p3 = (rand() & 7) + 1;
                }
            } else {
                prim->p2 = 1;
                prim->clut = g_HudSubwpnSpriteClut[prim->p1 - 1];
                prim->u0 = g_HudSubwpnSpriteU[prim->p1 - 1];
                prim->v0 = g_HudSubwpnSpriteV[prim->p1 - 1];
                prim->u1 = g_HudSubwpnSpriteU[prim->p1 - 1] + 16;
                prim->v1 = g_HudSubwpnSpriteV[prim->p1 - 1];
                prim->u2 = g_HudSubwpnSpriteU[prim->p1 - 1];
                prim->v2 = g_HudSubwpnSpriteV[prim->p1 - 1] + 16;
                prim->u3 = g_HudSubwpnSpriteU[prim->p1 - 1] + 16;
                prim->v3 = g_HudSubwpnSpriteV[prim->p1 - 1] + 16;
            }
        }
        if (prim->p1) {
            prim->drawMode = DRAW_ABSPOS;
        } else {
            prim->drawMode = DRAW_HIDE;
        }
        prim = prim->next;
        prim->drawMode = DRAW_ABSPOS;
    } else {
        prim->drawMode = DRAW_HIDE;
        prim = prim->next;
        prim->drawMode = DRAW_HIDE;
        prim = prim->next;
        prim->drawMode = DRAW_HIDE;
    }

    // Want to use prim = prim->next->next->next but that uses wrong register
    prim = prim->next;
    prim = prim->next;
    prim = prim->next;
    rect.x = 988;
    rect.y = 256;
    rect.w = 2;
    rect.h = 56;

    ClearImage(&rect, 0, 0, 0);
    if (!(g_Status.D_80097BF8 & 1)) {
        if (!(g_GameTimer & 0x3F)) {
            g_Status.mp++;
        }
        if ((CheckEquipmentItemCount(ITEM_MYSTIC_PENDANT, EQUIP_ACCESSORY) !=
             0) &&
            (g_GameTimer & 0x3F) == 0x1F) {
            g_Status.mp++;
        }
        if (g_Status.mp > g_Status.mpMax) {
            g_Status.mp = g_Status.mpMax;
        }
    }

    if ((CheckEquipmentItemCount(ITEM_HEALING_MAIL, EQUIP_ARMOR)) &&
        (g_Player.status & PLAYER_STATUS_UNK4000000) &&
        !(g_Player.status & PLAYER_STATUS_TRANSFORM)) {
        g_PlayerHud.g_HealingMailTimer++;
        if (g_PlayerHud.g_HealingMailTimer >= 128) {
            g_Player.healKind = 2;
            g_Player.healAmount = 1;
            g_PlayerHud.g_HealingMailTimer = 0;
        }
    } else {
        g_PlayerHud.g_HealingMailTimer = 0;
    }

    // Why in the world would this call be in the HUD code? This codebase is
    // awful.
    DecrementStatBuffTimers();

    // Represents MP fill level in fraction of 50 (2% each)
    mpFillSteps = (g_Status.mp * 50) / g_Status.mpMax;
#ifdef PLATFORM_PSYZ
    // improved: the full strip, the HP and MP bars both cut it to their length
    LoadTPage((u_long*)(D_800C52F8[10] + 4), 0, 0, 0x3DC, 0x100, 8,
              classic ? mpFillSteps : 50);
#else
    LoadTPage(
        (u_long*)(D_800C52F8[10] + 4), 0, 0, 0x3DC, 0x100, 8, mpFillSteps);
#endif
    // Use one clut if MP is full, otherwise a different one
#ifdef PLATFORM_PSYZ
    // improved: the mockup colours always (owner, 2026-11-24)
    if (!classic) {
        prim->clut = 0x174;
    } else
#endif
    if (mpFillSteps == 50) {
        prim->clut = PAL_CC_MAGIC_HUD_EFFECT;
    } else {
        prim->clut = 0x174;
    }

    if (D_8013B5E8 == 0) {
        hpdiff = g_Status.hp - g_PlayerHud.displayHP;
        if (hpdiff > 0) {
            if (hpdiff > 10) {
                g_PlayerHud.displayHP += hpdiff / 10;
            } else {
                g_PlayerHud.displayHP++;
            }
        }
        if (hpdiff < 0) {
            if (hpdiff < -10) {
                g_PlayerHud.displayHP += hpdiff / 10;
            } else {
                g_PlayerHud.displayHP--;
            }
        }
    } else {
        D_8013B5E8--;
    }
    if (g_PlayerHud.displayHP == g_Status.hpMax) {
        func_800EA5E4(2); // Likely related to HP showing bold when full
    } else if (g_PlayerHud.displayHP <= g_Status.hpMax >> 2) {
        func_800EA5E4(3); // Show yellow if under 1/4 health
    } else {
        func_800EA5E4(1); // Normal health display
    }

#ifdef PLATFORM_PSYZ
    if (!classic) {
        Hud_Layout();
        g_HudLaidOut = 1;
        return;
    }
#endif
    if (g_PlayerHud.displayHP > 999) {
        leading_zeros = 0;
        digitSpacing = 6;
        statXPos = 3;
    } else if (g_PlayerHud.displayHP > 99) {
        leading_zeros = 1;
        digitSpacing = 6;
        statXPos = 6 - digitSpacing;
    } else {
        digitSpacing = 7;
        statXPos = 8 - digitSpacing * 2;
        if (g_PlayerHud.displayHP > 9) {
            leading_zeros = 2;
        } else {
            leading_zeros = 3;
        }
    }
    // Thousands digit of HP
    prim = prim->next;
    prim->u0 = ((g_PlayerHud.displayHP / 1000) * 8) + 0x20;
    prim->u2 = prim->u0;
    prim->u1 = prim->u0 + 8;
    prim->u3 = prim->u1;
    prim->x0 = prim->x2 = statXPos;
    prim->x1 = prim->x3 = prim->x0 + 8;
    prim->drawMode = DRAW_ABSPOS;

    if (leading_zeros != 0) {
        leading_zeros--;
        prim->drawMode = DRAW_HIDE;
    }
    // Hundreds digit of HP
    prim = prim->next;
    prim->u0 = (((g_PlayerHud.displayHP / 100) % 10) * 8) + 0x20;
    prim->u2 = prim->u0;
    prim->u1 = prim->u0 + 8;
    prim->u3 = prim->u1;
    prim->x0 = prim->x2 = statXPos + digitSpacing;
    prim->x1 = prim->x3 = prim->x0 + 8;
    prim->drawMode = DRAW_ABSPOS;
    if (leading_zeros != 0) {
        leading_zeros--;
        prim->drawMode = DRAW_HIDE;
    }
    // Tens digit of HP
    prim = prim->next;
    prim->u0 = (((g_PlayerHud.displayHP / 10) % 10) * 8) + 0x20;
    prim->u2 = prim->u0;
    prim->u1 = prim->u0 + 8;
    prim->u3 = prim->u1;
    prim->x0 = prim->x2 = statXPos + (digitSpacing * 2);
    prim->x1 = prim->x3 = prim->x0 + 8;
    prim->drawMode = DRAW_ABSPOS;

    if (leading_zeros != 0) {
        leading_zeros--;
        prim->drawMode = DRAW_HIDE;
    }
    // Ones digit of HP
    prim = prim->next;
    prim->u0 = ((g_PlayerHud.displayHP % 10) * 8) + 0x20;
    prim->u2 = prim->u0;
    prim->u1 = prim->u0 + 8;
    prim->u3 = prim->u1;
    prim->x0 = prim->x2 = statXPos + (digitSpacing * 3);
    prim->x1 = prim->x3 = prim->x0 + 8;

    if (g_Status.hearts > 999) {
        leading_zeros = 0;
        statXPos = 0x3B;
    } else if (g_Status.hearts > 99) {
        leading_zeros = 1;
        statXPos = 0x37;
    } else {
        statXPos = 0x33;
        if (g_Status.hearts > 9) {
            leading_zeros = 2;
        } else {
            leading_zeros = 3;
        }
    }

    if (func_800FE3C4(&subwpn, 0, false)) {
        // Enable flickering with g_Timer
        if (g_Timer & 2) {
            clut = 0x196;
        } else {
            clut = 0x193;
        }
    } else {
        clut = 0x196;
    }

    // Thousands digit of hearts
    prim = prim->next;
    prim->u0 = ((g_Status.hearts / 1000) * 8) + 0x20;
    prim->u2 = prim->u0;
    prim->u1 = prim->u0 + 8;
    prim->u3 = prim->u1;
    prim->x0 = prim->x2 = statXPos;
    prim->x1 = prim->x3 = prim->x0 + 8;
    prim->drawMode = DRAW_ABSPOS;
    prim->clut = clut;
    if (leading_zeros != 0) {
        leading_zeros--;
        prim->drawMode = DRAW_HIDE;
    }
    // Hundreds digit of hearts
    prim = prim->next;
    prim->u0 = (((g_Status.hearts / 100) % 10) * 8) + 0x20;
    prim->u2 = prim->u0;
    prim->u1 = prim->u0 + 8;
    prim->u3 = prim->u1;
    prim->x0 = prim->x2 = statXPos + 4;
    prim->x1 = prim->x3 = prim->x0 + 8;
    prim->drawMode = DRAW_ABSPOS;
    prim->clut = clut;
    if (leading_zeros != 0) {
        leading_zeros--;
        prim->drawMode = DRAW_HIDE;
    }
    // Tens digit of hearts
    prim = prim->next;
    prim->u0 = (((g_Status.hearts / 10) % 10) * 8) + 0x20;
    prim->u2 = prim->u0;
    prim->u1 = prim->u0 + 8;
    prim->u3 = prim->u1;
    prim->x0 = prim->x2 = statXPos + 8;
    prim->x1 = prim->x3 = prim->x0 + 8;
    prim->drawMode = DRAW_ABSPOS;
    prim->clut = clut;
    if (leading_zeros != 0) {
        leading_zeros--;
        prim->drawMode = DRAW_HIDE;
    }
    // Ones digit of hearts
    prim = prim->next;
    prim->u0 = ((g_Status.hearts % 10) * 8) + 0x20;
    prim->u2 = prim->u0;
    prim->u1 = prim->u0 + 8;
    prim->u3 = prim->u1;
    prim->x0 = prim->x2 = statXPos + 12;
    prim->x1 = prim->x3 = prim->x0 + 8;
    prim->clut = clut;
}
