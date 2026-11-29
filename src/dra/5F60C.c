// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dra.h"
#include "dra_bss.h"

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
#ifdef USE_PLAYER_MARIA
    if (!isDeathTakingItems) {
        Maria_ResetStash(); // pl_maria.c; Death keeps it
    }
#endif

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
        g_Status.hearts = 30;
        g_Status.heartsMax = 99;
        g_Status.mpMax = 20;
        g_Status.mp = g_Status.mpMax;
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

#if TARGET == TARGET_PSP || defined(USE_PLAYER_MARIA)
#define RIC_HUD_NUM_SPRITES 10
#else
#define RIC_HUD_NUM_SPRITES 9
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
        AllocPrimitivesReverse(PRIM_GT4, RIC_HUD_NUM_SPRITES);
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
        if (g_PlayableCharacter == PLAYER_MARIA
#ifdef USE_SATURN_MARIA
            || g_PlayableCharacter == PLAYER_MARIA_SATURN
#endif
        ) {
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
    prim = prim->next;

#if TARGET == TARGET_PSP || defined(USE_PLAYER_MARIA)

    if (g_PlayableCharacter == PLAYER_MARIA
#ifdef USE_SATURN_MARIA
        || g_PlayableCharacter == PLAYER_MARIA_SATURN
#endif
    ) {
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
// slot before the rest (0x1F0), so the sub-weapon icon (chain index 0) draws
// over them.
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
// the sub-weapon icon by g_Status.subWeapon: top-left x, y and size, scaled
// from 16x16 (owner layout, HUD editor v20, 2026-11-29: y = editor y + HUD_DY)
static const u8 g_HudSubRect[10][3] = {
    {9, 30, 16}, {8, 30, 16}, {7, 29, 17}, {7, 29, 17}, {8, 31, 15},
    {8, 30, 16}, {6, 28, 20}, {3, 23, 26}, {8, 30, 14}, {8, 30, 15},
};
// the third-hand item: 16x16 right of the frame
#define HUD_THIRD_HAND_X 90
#define HUD_THIRD_HAND_Y (23 + HUD_DY)
// its count: hearts digits (big, q=3, step 7, clut 0x196), NO "x" (owner),
// top-left of the digits at icon + (8, 6)
#define HUD_THIRD_HAND_NX (HUD_THIRD_HAND_X + 8)
#define HUD_THIRD_HAND_NY (HUD_THIRD_HAND_Y + 6)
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

// Called right after F_GAME is loaded to VRAM (src/pc/sim_pc.c), so the
// source pixels are always the original ones. Richter's HUD uses tpage
// 0x1B, so F_GAME2 is safe to patch too.
void Hud_PatchVram(void) {
    static u16 vram[32 * 48], orig[32 * 48];
    static u16 heart[2 * 6];
    static const u8 track2[5] = {6, 7, 8, 9, 11};
    RECT r = {960, 256, 32, 48}; // tpage 0x1F u 0..127, v 0..47
    RECT rh = {960 + HUD_HEART_U / 4, 256 + HUD_HEART_V, 2, 6};
    static u16 hpBar[13 * 8];
    RECT rb = {960 + HUD_HPBAR_U / 4, 256 + HUD_HPBAR_V, 13, 8};
    s32 i, u, v, c;

    g_HudFlaskKey = 0; // the tileset load wiped the flask: draw it again
    g_HudHpClut = 0;
    DrawSync(0);
    StoreImage(&r, (u_long*)vram);
    DrawSync(0);
    for (i = 0; i < LEN(vram); i++) {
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
    // big digits (u 0x20.., v 0x20..0x2F): outline 9 -> 1, fill 14 -> 5 and
    // 15 -> 6, so 0x196 draws them white with a black outline as 0x171 in
    // the mockup, and the 0x193 flicker draws them green (also without the
    // HD files; tools/hud_digits.py does the same before its hash)
    for (v = 0x20; v < 0x30; v++) {
        for (u = 0x20; u < 0x70; u++) {
            c = HUD_PIX(orig, u, v);
            Hud_SetPix(vram, u, v, c == 9 ? 1 : c == 14 ? 5 : c == 15 ? 6 : c);
        }
    }
    LoadImage(&r, (u_long*)vram);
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

// A number in 4 prims. q = scale in quarters (4 = 1x), step = digit step at
// 1x, align: -1 = x is the left edge, 0 = the centre, 1 = the right edge.
static void Hud_Number(Primitive** p, s32 value, s32 x, s32 y, s32 align,
                       bool big, s32 q, s32 step, u16 clut) {
    s32 nd, div, k, w4, h, x8;

    for (nd = 1, div = 10; nd < 4 && value >= div; nd++, div *= 10) {
    }
    if (value >= div) {
        value = div - 1;
    }
    h = big ? 16 : 8;
    w4 = ((nd - 1) * step + 8) * q;
    // in eighths of a pixel, so a centred odd w4 (3 quarters, 2 digits at
    // q=3) is exact: left = x - w * q / 8, each edge rounded once
    x8 = x * 8 - (align > 0 ? w4 * 2 : align == 0 ? w4 : 0);
    for (k = 0; k < 4; k++) {
        if (k >= nd) {
            p[k]->drawMode = DRAW_HIDE;
            continue;
        }
        div /= 10;
        Hud_Quad(p[k], (x8 + k * step * q * 2 + 4) >> 3, y,
                 (x8 + (k * step + 8) * q * 2 + 4) >> 3, y + (h * q + 2) / 4,
                 0x20 + (value / div) % 10 * 8, big ? 0x20 : 0x18, 8, h);
        p[k]->clut = clut;
        p[k]->drawMode = DRAW_ABSPOS;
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
// c * t %, and c + (255 - c) * t %, rounded
#define HUD_DARK(c, t) (((c) * (t) + 50) / 100)
#define HUD_LIGHT(c, t) ((c) + ((255 - (c)) * (t) + 50) / 100)
#define HUD_RGB(r, g, b) (0x8000 | (r) >> 3 | (g) >> 3 << 5 | (b) >> 3 << 10)

// the 7 liquid shades of the colour c: q = a b d e f g h
static void Hud_Liquid(u16* q, s32 r, s32 g, s32 b) {
    q[0] = HUD_RGB(r, g, b);
    q[1] = HUD_RGB(HUD_DARK(r, 55), HUD_DARK(g, 55), HUD_DARK(b, 55));
    q[2] = HUD_RGB(HUD_LIGHT(r, 75), HUD_LIGHT(g, 75), HUD_LIGHT(b, 75));
    q[3] = HUD_RGB(HUD_LIGHT(r, 40), HUD_LIGHT(g, 40), HUD_LIGHT(b, 40));
    q[4] = HUD_RGB(HUD_DARK(r, 82), HUD_DARK(g, 82), HUD_DARK(b, 82));
    q[5] = HUD_RGB(8, 8, 8);
    q[6] = HUD_RGB(HUD_DARK(r, 30), HUD_DARK(g, 30), HUD_DARK(b, 30));
}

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

// The disc of the hearts liquid (owner layout, HUD editor v20, 2026-11-29):
// radius 9.5 around screen (15.5, 38), 280 pixels; bit x of row y of the
// picture box. Its gleam: a 1 px arc at radius 7.1 from -82 to -8 degrees
// (0 = up, clockwise) and a dot at 8 degrees, white at 55 %.
static const u32 g_HudDisc[HUD_FLASK_H] = {
    0x0,      0x0,      0x0,      0x1000,   0x1ff00,  0x3ff80,
    0x7ffc0,  0xfffe0,  0x1ffff0, 0x1ffff0, 0x3ffff8, 0x3ffff8,
    0x3ffff8, 0x3ffff8, 0x3ffff8, 0x3ffff8, 0x1ffff0, 0x1ffff0,
    0xfffe0,  0x7ffc0,  0x3ff80,  0x1ff00,  0x1000,
};
static const u32 g_HudGleam[HUD_FLASK_H] = {
    0, 0, 0, 0, 0, 0x2000, 0xf00, 0x180, 0xc0, 0x40, 0x60, 0x20,
};
// The liquid moves (owner, 2026-11-29). Depth unit: 1 px = 512. The surface
// carries three waves, larger while the liquid sloshes (the tilt follows the
// console on a spring, Hud_Arc). A slosh runs up the wall, leaves a wet film
// on the rim that drains and drips, and throws drops from the high side.
// Bubbles rise from the bottom and pop into drops at the surface; a fast
// drop that falls back may bounce once. A shaken console (Port_PadShake)
// whips the liquid: foam on top, more bubbles and drops, swirls inside. The
// colour flows to a new one with swirls, a thin layer lets more light through
// (paler), new hearts make it glow. sotn.ini hud_liquid_motion = 0 stops it.
#define HUD_WAVE_AMP 420 // about 0.8 px
#define HUD_WAVE_K 100   // phase per half pixel (4096 a turn): ~1 wave a disc
#define HUD_WAVE_SPEED 60 // phase a frame: a wave in ~1.1 s
#define HUD_WAVE2_AMP 220
#define HUD_WAVE2_K 230
#define HUD_WAVE2_SPEED (-45)
#define HUD_WAVE3_AMP 110 // small fast ripples
#define HUD_WAVE3_K 420
#define HUD_WAVE3_SPEED 130
#define HUD_SLOSH 300 // the waves grow by |tilt speed| x this / 4096, to 2x
#define HUD_BUBBLES 3      // bubbles of calm liquid
#define HUD_BUBBLES_MAX 12 // bubbles of shaken liquid
#define HUD_FOAM_PX 50     // the foam of full shaking: pixels over the liquid
#define HUD_SHAKE 1        // shake energy per 1/16 m/s2 of the accelerometer
#define HUD_THIN 35        // an almost empty disc: the colour this % paler
#define HUD_GLOW 45        // new hearts: the colour this % lighter, fading
#define HUD_BUBBLE_SPEED 4 // the slowest rise in 1/16 px a frame (to +5)
#define HUD_DROPS 8
#define HUD_CLIMB 7 // the run up the wall: |tilt speed| x this ~ depth at the rim
#define HUD_WET 24  // frames the rim stays wet after the liquid left it
#define HUD_DROP_G 3 // drop gravity: 1/16 px a frame, each frame
#define HUD_IN_DISC(x, y)                                                      \
    ((x) >= 0 && (x) < HUD_FLASK_W && (y) >= 0 && (y) < HUD_FLASK_H &&         \
     g_HudDisc[y] >> (x) & 1)
// depth of the pixel x, y under the surface line (larger = deeper)
#define HUD_DEPTH(x, y) (((y) * 2 - 25) * 256 - tilt * ((x) * 2 - 24) + w[x])
#define HUD_FULL(x, y) ((x) >= 0 && (x) < HUD_FLASK_W && (y) >= 0 &&           \
                        (y) < HUD_FLASK_H && fill[y] >> (x) & 1)

// Paints the disc picture: n liquid pixels of 280, tilt = slope x 256, vel =
// its speed, t = the frame, sweep = the stock sub-weapon sparkle phase (1..14,
// 0 = none). Colours: 1 empty glass, 2 gleam on glass, 3 gleam on liquid, 4
// and 12 the sweep on glass, 5..11 the liquid shades of Hud_Liquid, 13 foam,
// 14 the deep liquid.
static void Hud_Paint(u16* img, s32 n, s32 tilt, s32 vel, s32 t, s32 sweep,
                      s32 foam, s32 mix, s32 motion) {
    static u8 edge[HUD_FLASK_H][HUD_FLASK_W]; // 1..3 px from the rim, 0 deeper
    static s16 bub[HUD_BUBBLES_MAX][3];       // x, y in 1/16 px, speed
    static s16 drop[HUD_DROPS][4]; // x, y in 1/16 px, their speeds; x < 0 none
    static u8 wet[HUD_FLASK_H][HUD_FLASK_W]; // frames a rim pixel stays wet
    static u32 seed = 1;
    u8 c[HUD_FLASK_H][HUD_FLASK_W];
    u32 fill[HUD_FLASK_H];
    s32 w[HUD_FLASK_W], top[HUD_FLASK_W];
    s32 x, y, k, s, r, lo, hi, mid, thr, ox, oy, d, nf;
#define HUD_RAND() (seed = seed * 1103515245 + 12345, (s32)(seed >> 16 & 0x7FFF))

    if (!edge[13][12]) {
        for (y = 0; y < HUD_FLASK_H; y++) {
            for (x = 0; x < HUD_FLASK_W; x++) {
                for (k = 1; HUD_IN_DISC(x, y) && k < 4; k++) {
                    if (!HUD_IN_DISC(x - k, y) || !HUD_IN_DISC(x + k, y) ||
                        !HUD_IN_DISC(x, y - k) || !HUD_IN_DISC(x, y + k)) {
                        edge[y][x] = k;
                        break;
                    }
                }
            }
        }
        edge[13][12] = 4; // the centre: marks the table made
        for (k = 0; k < HUD_DROPS; k++) {
            drop[k][0] = -1;
        }
    }
    s = 4096 + MIN((vel < 0 ? -vel : vel) * HUD_SLOSH + foam, 8192);
    for (x = 0; x < HUD_FLASK_W; x++) {
        k = x * 2 - 24;
        w[x] = n >= 280 || !motion ? 0
                        : ((rsin(t * HUD_WAVE_SPEED + k * HUD_WAVE_K) *
                                HUD_WAVE_AMP +
                            rsin(t * HUD_WAVE2_SPEED + k * HUD_WAVE2_K) *
                                HUD_WAVE2_AMP +
                            rsin(t * HUD_WAVE3_SPEED + k * HUD_WAVE3_K) *
                                HUD_WAVE3_AMP) >>
                           12) * s >>
                              12;
        if (n < 280) {
            w[x] -= vel * HUD_CLIMB * k * k * k / 324; // up the wall
        }
    }
    // the cut: the deepest n pixels are liquid (all pixels tied at the cut)
    // the foam stands on top of the liquid
    nf = n && n < 280 ? MIN(280, n + foam * HUD_FOAM_PX / 4096) : n;
    lo = -16384;
    hi = 16384;
    while (lo < hi) {
        mid = (lo + hi + 1) >> 1;
        for (k = 0, y = 0; y < HUD_FLASK_H; y++) {
            for (x = 0; x < HUD_FLASK_W; x++) {
                k += HUD_IN_DISC(x, y) && HUD_DEPTH(x, y) >= mid;
            }
        }
        if (k >= nf) {
            lo = mid;
        } else {
            hi = mid - 1;
        }
    }
    thr = n ? lo : 0x3FFFFFFF; // no liquid
    for (y = 0; y < HUD_FLASK_H; y++) {
        fill[y] = 0;
        for (x = 0; x < HUD_FLASK_W; x++) {
            if (HUD_IN_DISC(x, y) && HUD_DEPTH(x, y) >= thr) {
                fill[y] |= 1 << x;
            }
        }
    }
    // the top of the liquid in each column; HUD_FLASK_H = none
    for (x = 0; x < HUD_FLASK_W; x++) {
        for (top[x] = 0; top[x] < HUD_FLASK_H && !HUD_FULL(x, top[x]);
             top[x]++) {
        }
    }
    // the rim stays wet a while after the liquid; a dry spot may drip
    for (y = 0; y < HUD_FLASK_H; y++) {
        for (x = 0; x < HUD_FLASK_W; x++) {
            if (!motion) {
                wet[y][x] = 0;
            }
            if (edge[y][x] != 1 || !motion) {
                continue;
            }
            if (HUD_FULL(x, y)) {
                wet[y][x] = HUD_WET;
            } else if (wet[y][x] && !--wet[y][x] && HUD_RAND() % 3 == 0) {
                for (r = 0; r < HUD_DROPS; r++) {
                    if (drop[r][0] < 0) {
                        drop[r][0] = x << 4 | 8;
                        drop[r][1] = y << 4 | 8;
                        drop[r][2] = x < 12 ? 2 : -2;
                        drop[r][3] = 2;
                        break;
                    }
                }
            }
        }
    }
    for (y = 0; y < HUD_FLASK_H; y++) {
        for (x = 0; x < HUD_FLASK_W; x++) {
            c[y][x] = 0;
            if (!HUD_IN_DISC(x, y)) {
                continue;
            }
            s = x * 2 + y * 2 - 49 - (sweep * 60 / 15 - 30); // to the sweep band
            s = sweep && s >= -2 && s <= 2 ? 2 : sweep && s >= -5 && s <= 5;
            // rows under the surface; -1 = no surface (full, or the rim)
            r = HUD_IN_DISC(x, top[x] - 1) ? y - top[x] : -1;
            if (HUD_FULL(x, y)) {
                k = 5; // the main colour
                if (foam > 256 && r <= foam / 1024) {
                    d = (u32)((x * 73 + y * 151 + (t >> 1) * 37) *
                              2654435761u) >> 29;
                    k = d < 3 ? 13 : d < 6 ? 8 : 7; // foam
                } else if (r == 0) {
                    k = (x > 0 && top[x] < top[x - 1]) ||
                                (x + 1 < HUD_FLASK_W && top[x] < top[x + 1])
                            ? 13 // foam on a crest
                            : 7; // the surface line
                } else if (r == 1) {
                    k = (x * 3 + t / 4) % 7 < 4 ? 8 : 5; // a broken light band
                } else if (r == 2 && (x * 5 + t / 3) % 11 == 0) {
                    k = 8;
                } else if (x > 12 && edge[y][x] && edge[y][x] <= 2) {
                    k = edge[y][x] == 1 && y > 12 ? 11 : 6; // right: shade
                } else if (x < 12 && edge[y][x] == 1) {
                    k = 9;
                } else if (y >= 20 || (y == 19 && (x + y) % 2)) {
                    k = 14; // the deep liquid
                } else if (y >= 17 || (y == 16 && (x + y) % 2)) {
                    k = 9;
                } else if (x < 12 && edge[y][x] >= 2 && (x + 2 * y) % 5 == 0 &&
                           r > 2) {
                    k = 8; // left: light dots
                }
                if (mix > 256 && (k == 5 || k == 9 || k == 14)) { // swirls
                    d = rsin(x * 300 + y * 170 + t * 50 +
                             (rsin(y * 260 - t * 35) >> 2));
                    k = d > 4096 - mix / 4   ? 8
                        : d < mix / 4 - 4096 ? 14
                                             : k;
                }
                k = g_HudGleam[y] >> x & 1 ? 3 : s ? 9 - s : k;
            } else {
                k = g_HudGleam[y] >> x & 1 ? 2
                    : s == 2                 ? 4
                    : s                      ? 12
                    : wet[y][x] > 6          ? 6 // the film on the rim
                    : wet[y][x]              ? 11
                                             : 1;
            }
            c[y][x] = k;
        }
    }
    d = HUD_BUBBLES + foam * (HUD_BUBBLES_MAX - HUD_BUBBLES) / 4096;
    for (k = 0; motion && k < d; k++) {
        if (!bub[k][1]) {
            s = HUD_RAND();
            bub[k][0] = 8 + s % 9;
            bub[k][1] = (22 + s % 24) << 4; // below the disc: a delay
            bub[k][2] = HUD_BUBBLE_SPEED + s % 6;
        }
        bub[k][1] -= bub[k][2] + foam / 1024;
        y = bub[k][1] >> 4;
        if (y >= HUD_FLASK_H) {
            continue;
        }
        s = rsin(t * 70 + k * 1400);
        x = bub[k][0] + (s > 1365) - (s < -1365);
        if (y < 0 || !HUD_FULL(x, y) || HUD_DEPTH(x, y) - thr < 512) {
            bub[k][1] = 0;
            for (r = 0; HUD_FULL(x, y) && r < HUD_DROPS; r++) {
                if (drop[r][0] < 0) { // it pops: a drop jumps up
                    drop[r][0] = x << 4 | 8;
                    drop[r][1] = (top[x] - 1) << 4 | 8;
                    drop[r][2] = HUD_RAND() % 9 - 4;
                    drop[r][3] = -(10 + HUD_RAND() % 10);
                    break;
                }
            }
            continue;
        }
        c[y][x] = 7; // the highlight colour
    }
    // a slosh throws a drop from the highest point of the surface
    if ((vel < -5 || vel > 5) && !(t & 3) && n < 280) {
        for (x = 0, y = 0; y < HUD_FLASK_W; y++) {
            if (HUD_IN_DISC(y, top[y] - 1) && top[y] < top[x]) {
                x = y;
            }
        }
        for (r = 0, k = 2; k && top[x] < HUD_FLASK_H && r < HUD_DROPS; r++) {
            if (drop[r][0] < 0) { // off the wall, back to the middle
                drop[r][0] = x << 4 | 8;
                drop[r][1] = (top[x] - 1) << 4 | 8;
                drop[r][2] = (x < 12 ? 1 : -1) * (4 + HUD_RAND() % 9);
                drop[r][3] = -(14 + HUD_RAND() % 12);
                k--;
            }
        }
    }
    // shaken: drops jump from the surface
    if (motion && foam > 1500 && n < 280 && HUD_RAND() % 4 == 0) {
        x = 4 + HUD_RAND() % 18;
        for (r = 0; top[x] < HUD_FLASK_H && HUD_IN_DISC(x, top[x] - 1) &&
                    r < HUD_DROPS;
             r++) {
            if (drop[r][0] < 0) {
                drop[r][0] = x << 4 | 8;
                drop[r][1] = (top[x] - 1) << 4 | 8;
                drop[r][2] = HUD_RAND() % 9 - 4;
                drop[r][3] = -(8 + HUD_RAND() % 14);
                break;
            }
        }
    }
    for (r = 0; motion && r < HUD_DROPS; r++) {
        if (drop[r][0] < 0) {
            continue;
        }
        ox = drop[r][0] >> 4;
        oy = drop[r][1] >> 4;
        drop[r][3] += HUD_DROP_G;
        drop[r][0] += drop[r][2];
        drop[r][1] += drop[r][3];
        x = drop[r][0] >> 4;
        y = drop[r][1] >> 4;
        if (drop[r][0] < 0 || drop[r][1] < 0 || !HUD_IN_DISC(x, y)) {
            if (HUD_IN_DISC(ox, oy) && !HUD_FULL(ox, oy) &&
                wet[oy][ox] < HUD_WET / 2) {
                wet[oy][ox] = HUD_WET / 2; // on the glass: it runs down
            }
            drop[r][0] = -1;
            continue;
        }
        if (HUD_FULL(x, y) && drop[r][3] > 0) {
            if (drop[r][3] > 10 && HUD_RAND() % 2 && top[x] > 0) {
                drop[r][3] = -drop[r][3] / 3; // it bounces once
                drop[r][1] = (top[x] - 1) << 4 | 8;
                continue;
            }
            drop[r][0] = -1; // back in the liquid
            continue;
        }
        if (!HUD_FULL(x, y)) {
            c[y][x] = 13;
        }
    }
#undef HUD_RAND
    for (k = 0; k < 7 * HUD_FLASK_H; k++) {
        img[k] = 0;
    }
    for (y = 0; y < HUD_FLASK_H; y++) {
        for (x = 0; x < HUD_FLASK_W; x++) {
            img[y * 7 + x / 4] |= c[y][x] << (x % 4 * 4);
        }
    }
}

static void Hud_Arc(Primitive* p, s32 cost, s32 sweep) {
    // normal yellow, full green, one use or less red, two uses orange
    static const u8 rgb[4][3] = {
        {215, 198, 9}, {0, 224, 64}, {240, 32, 32}, {255, 136, 0}};
    static const u8 glass[3] = {8, 16, 40}; // the empty disc: the orb glass
    static u16 img[7 * HUD_FLASK_H], pal[16];
    static s32 tilt, vel; // slope x 256 and its speed: a damped spring
    static s32 foam;      // the shake energy, 0..4096
    static s32 cur[3];    // the shown colour x 16: it flows to the new one
    static s32 glow, last = -1; // the glow of new hearts; the last hearts
    RECT ri = {960 + HUD_FLASK_U / 4, 256 + HUD_FLASK_V, 7, HUD_FLASK_H};
    RECT rc = {HUD_FLASK_CLUT_X, HUD_FLASK_CLUT_Y, 16, 1};
    s32 h, m, n, c, x, y, d, col[3];
    u32 key;

    h = g_Status.hearts;
    m = g_Status.heartsMax;
    h = m > 0 ? CLAMP(h, 0, m) : 0;
    n = m > 0 ? (h * 560 + m) / (m * 2) : 0; // pixels of 280, rounded
    if (h && !n) {
        n = 1;
    }
    c = 0;
    if (m > 0 && h == m) {
        c = 1;
    } else if (g_Status.subWeapon && cost > 0) {
        c = h < cost * 2 ? 2 : h < cost * 3 ? 3 : 0;
    }
    if (g_HudLiquidSim) {
        vel = vel * 7 / 8 + (Port_PadTilt() - tilt) / 8;
        tilt = CLAMP(tilt + vel, -384, 384);
        foam += Port_PadShake() * HUD_SHAKE;
        foam = CLAMP(foam - foam / 48, 0, 4096);
        glow = h > last && last >= 0 ? HUD_GLOW : glow * 9 / 10;
    } else {
        tilt = vel = foam = glow = 0;
    }
    // the colour: paler in a thin layer; it flows there, not jumps
    for (d = x = 0; x < 3; x++) {
        y = HUD_LIGHT(rgb[c][x], HUD_THIN * (280 - n) / 280) * 16;
        if (!g_HudLiquidSim || last < 0) {
            cur[x] = y;
        }
        cur[x] += (y - cur[x]) / 12 ? (y - cur[x]) / 12
                                    : (y > cur[x]) - (y < cur[x]);
        d += y > cur[x] ? y - cur[x] : cur[x] - y;
        col[x] = HUD_LIGHT(cur[x] >> 4, glow);
    }
    last = h;
    Hud_Paint(img, n, tilt, vel, g_HudLiquidSim ? g_GameTimer & 0xFFFFF : 0,
              sweep, foam, MIN(4096, foam + d * 2), g_HudLiquidSim);
    LoadImage(&ri, (u_long*)img);
    key = 1u << 31 | col[0] << 16 | col[1] << 8 | col[2];
    if (g_HudFlaskKey != key) {
        g_HudFlaskKey = key;
        for (x = 0; x < 16; x++) {
            pal[x] = 0;
        }
        pal[1] = HUD_RGB(glass[0], glass[1], glass[2]);
        pal[2] = HUD_RGB(HUD_LIGHT(glass[0], 55), HUD_LIGHT(glass[1], 55),
                         HUD_LIGHT(glass[2], 55));
        pal[3] = HUD_RGB(HUD_LIGHT(col[0], 55), HUD_LIGHT(col[1], 55),
                         HUD_LIGHT(col[2], 55));
        pal[4] = HUD_RGB(HUD_LIGHT(glass[0], 75), HUD_LIGHT(glass[1], 75),
                         HUD_LIGHT(glass[2], 75));
        pal[12] = HUD_RGB(HUD_LIGHT(glass[0], 40), HUD_LIGHT(glass[1], 40),
                          HUD_LIGHT(glass[2], 40));
        Hud_Liquid(&pal[5], col[0], col[1], col[2]); // 5..11
        pal[13] = HUD_RGB(HUD_LIGHT(col[0], 90), HUD_LIGHT(col[1], 90),
                          HUD_LIGHT(col[2], 90)); // foam
        pal[14] = HUD_RGB(HUD_DARK(col[0], 68), HUD_DARK(col[1], 68),
                          HUD_DARK(col[2], 68)); // the deep liquid
        LoadImage(&rc, (u_long*)pal);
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

// The sub-weapon icon without its small disc (owner, HUD editor "nd"). The
// stock code loads the icon to tpage 0x1F u 0, v 0x20 every frame; this loads
// it again with the disc colours of CLUT 0x173 cleared: the two fill colours,
// and the dark rim except where it outlines the item.
static void Hud_SubIcon(void) {
    static u16 icon[4 * 16];
    static s32 shown = -1;
    RECT r = {0x3C0, 0x120, 4, 16};
    u16 clut[16];
    u8* src;
    s32 i, x, y, c, disc, rim;

    if (!g_Status.subWeapon || g_Status.subWeapon >= LEN(g_HudSubRect)) {
        return;
    }
    if (shown != g_Status.subWeapon) {
        RECT rc = {
            (g_ClutIds[0x173] & 0x3F) << 4, g_ClutIds[0x173] >> 6, 16, 1};

        shown = g_Status.subWeapon;
        DrawSync(0);
        StoreImage(&rc, (u_long*)clut);
        DrawSync(0);
        disc = rim = 0; // bit c: colour c is a disc fill or the disc rim
        for (i = 1; i < 16; i++) {
            c = clut[i] & 0x7FFF;
            if (c == (4 << 5 | 2 << 10) || c == (6 << 5 | 3 << 10)) {
                disc |= 1 << i; // RGB 0,32,16 and 0,48,24
            } else if (c == (3 << 5 | 3 << 10)) {
                rim |= 1 << i; // RGB 0,24,24
            }
        }
        src = D_800C52F8[shown] + 4; // 16x16, 4 bits a pixel
#define HUD_ICON(x, y)                                                         \
    ((x) < 0 || (x) > 15 || (y) < 0 || (y) > 15                                \
         ? 0                                                                   \
         : src[(y) * 8 + (x) / 2] >> ((x) % 2 * 4) & 15)
#define HUD_ITEM(x, y) (HUD_ICON(x, y) && !((disc | rim) >> HUD_ICON(x, y) & 1))
        for (i = 0; i < LEN(icon); i++) {
            icon[i] = 0;
        }
        for (y = 0; y < 16; y++) {
            for (x = 0; x < 16; x++) {
                c = HUD_ICON(x, y);
                if (disc >> c & 1 ||
                    (rim >> c & 1 && !HUD_ITEM(x - 1, y) &&
                     !HUD_ITEM(x + 1, y) && !HUD_ITEM(x, y - 1) &&
                     !HUD_ITEM(x, y + 1))) {
                    c = 0;
                }
                icon[y * 4 + x / 4] |= c << (x % 4 * 4);
            }
        }
#undef HUD_ITEM
#undef HUD_ICON
    }
    LoadImage(&r, (u_long*)icon);
}

static void Hud_Layout(void) {
    Primitive* p[HUD_ALL];
    Primitive* prim;
    SubweaponDef subwpn;
    s32 i, k, sweep;
    u16 clut;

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
    // the sub-weapon icon without its small disc, at its own place and size
    // (owner, 2026-11-29). The sparkle of that disc sweeps the liquid disc
    // instead (Hud_Arc), and the gleam dot of the small disc is not drawn.
    k = g_Status.subWeapon < LEN(g_HudSubRect) ? g_Status.subWeapon : 0;
    Hud_SubIcon();
    p[0]->x0 = p[0]->x2 = g_HudSubRect[k][0];
    p[0]->x1 = p[0]->x3 = g_HudSubRect[k][0] + g_HudSubRect[k][2];
    p[0]->y0 = p[0]->y1 = g_HudSubRect[k][1];
    p[0]->y2 = p[0]->y3 = g_HudSubRect[k][1] + g_HudSubRect[k][2];
    sweep = g_Status.subWeapon ? p[1]->p1 : 0; // 1..14 (DrawHudSubweapon)
    p[1]->drawMode = p[2]->drawMode = DRAW_HIDE;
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
    // numbers: data/textures/common has the stock digits made bigger for
    // them (tools/hud_digits.py): even pixels at 3/4 and 5/4 scale
    Hud_Number(&p[HUD_HP_DIGITS], g_PlayerHud.displayHP, 43, 17 + HUD_DY, 1,
               false, 5, 4, 0x196);
    // HP below 30 % yellow, below 10 % red (owner, 2026-11-24)
    i = g_PlayerHud.displayHP * 10 < g_Status.hpMax       ? 2
        : g_PlayerHud.displayHP * 10 < g_Status.hpMax * 3 ? 1
                                                          : 0;
    for (k = 0; i && k < 4; k++) {
        prim = p[HUD_HP_DIGITS + k];
        if (prim->drawMode == DRAW_HIDE) {
            continue;
        }
        prim->r0 = prim->r1 = prim->r2 = prim->r3 = 128;
        prim->g0 = prim->g1 = prim->g2 = prim->g3 = i == 2 ? 32 : 112;
        prim->b0 = prim->b1 = prim->b2 = prim->b3 = i == 2 ? 24 : 0;
        prim->drawMode = DRAW_ABSPOS | DRAW_COLORS;
    }
    Hud_Number(
        &p[HUD_MP_DIGITS], g_Status.mp, 43, 41 + HUD_DY, 1, false, 5, 4, 0x196);
    // hearts: normal colour, steady green (0x193) at the maximum (owner,
    // 2026-11-25). Stock flickers green while the sub-weapon is usable.
    // Big digits at 3/4, step 7, centred on x 16 (the flask), top y 39.
    clut = g_Status.hearts == g_Status.heartsMax ? 0x193 : 0x196;
    // 3 digits touched the MP digits: 2 px left (owner, 2026-11-26)
    Hud_Number(&p[HUD_HEART_DIGITS], g_Status.hearts,
               g_Status.hearts > 99 ? 14 : 16, 39 + HUD_DY, 0, true, 3, 7,
               clut);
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
               HUD_THIRD_HAND_NX, HUD_THIRD_HAND_NY, -1, true, 3, 7, 0x196);
    for (k = 0; !i && k < 4; k++) {
        p[HUD_THIRD_DIGITS + k]->drawMode = DRAW_HIDE;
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

    if (g_StageId == STAGE_ST0 || g_PlayableCharacter != PLAYER_ALUCARD) {
        DrawRichterHudSubweapon();
        return;
    }
#ifdef PLATFORM_PSYZ
    QuickItem_Draw();
    if (g_PlayerHud.primIndex1 < 0) {
        return;
    }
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
    // the full strip: the HP and MP bars both cut it to their length
    LoadTPage((u_long*)(D_800C52F8[10] + 4), 0, 0, 0x3DC, 0x100, 8, 50);
#else
    LoadTPage(
        (u_long*)(D_800C52F8[10] + 4), 0, 0, 0x3DC, 0x100, 8, mpFillSteps);
#endif
    // Use one clut if MP is full, otherwise a different one
#ifdef PLATFORM_PSYZ
    // the mockup colours always (owner, 2026-11-24)
    prim->clut = 0x174;
    if (0) {
#else
    if (mpFillSteps == 50) {
#endif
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
    Hud_Layout();
#else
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
#endif
}
