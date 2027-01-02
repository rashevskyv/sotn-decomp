// SPDX-License-Identifier: AGPL-3.0-or-later
#include "dra.h"
#include "dra_bss.h"
#include "menu.h"
#include "servant.h" // for InitializeMode enum
#ifdef PLATFORM_PSYZ
#include "../pc/bestiary.h"
#include "../pc/elements.h"
#include "../pc/pc.h"
#include "../pc/equip_sort.h"
#include "../pc/ini_keys.h"
#include "../pc/wide.h"
#include "../pc/woodland_spell.h"
#include "../pc/room_music.h"
#include "../pc/room_stitch.h"
#include "../pc/simple_spells.h"
#include "../pc/button_cfg.h"
#endif

#if REGION != REGION_JP
#define ShowText(str, y) func_800F99B8(str, y, false);
#elif TARGET != TARGET_PSP
#define ShowText(str, y) func_800F98AC(str, y);
#endif

u16* func_80106A28(u32 arg0, u16 kind);

// BSS
static s32 D_801375CC;
static s32 D_801375D0;
static s32 D_801375D4;
static s32* D_801375D8;
static s32 D_801375DC;
static s32 D_801375E0[NUM_FAMILIARS + 1];
static s32 g_IsCloakLiningUnlocked;
static s32 g_IsCloakColorUnlocked;
static s32 D_80137608;
static s32 g_IsSelectingEquipment;
static s32 g_EquipmentCursor;
static s32 D_80137614;
static s32 g_EquipOrderType;
static MenuContext g_Menus[NUM_MENU];
static s32 D_801377FC[NUM_MENU + 2];
static s32 D_80137844[2];
#if IS_VER_INTL
static s32 D_8013784C;
#endif
static s16 g_RelicMenuFadeTimer;
STATIC_PAD_BSS(2);
static s32 g_TimeAttackEntryTimes[NUM_TIMEATTACK_EVENTS];
static s32 c_strTimeAttackEntry[NUM_TIMEATTACK_EVENTS];
static s32 g_NewAttackRightHand;
static s32 g_NewAttackLeftHand;
static s32 g_NewDefenseEquip;
static s32 g_NewPlayerStatsTotal[4];
static s32 D_80137948;
static s8* D_8013794C; // Pointer to texture pattern
static s32 D_80137950;
static s32 D_80137954;
static s32 prevMusicId;
static s32 g_ServantPrevious;
#ifdef PLATFORM_PSYZ
static bool s_MenuPausedXa; // the menu saved and paused the XA
#endif

#ifdef PLATFORM_PSYZ
// 0 or 0xRRGGBB: MenuDrawImg tints the cells it draws (texel * colour / 0x80)
static u32 g_MenuTint;
#define MENU_TINT(rgb) (g_MenuTint = (rgb))
// The stat bonus sign: the diagonal arrow cells 0xE3 (up) and 0xE5 (down), as
// in the right panel of the equip screen, or the
// stock + and - when the atlas is off (no language pack)
#define STAT_SIGN(up)                                                          \
    (LANG_MENU_FONT_ON() ? ((up) ? 0xE3 : 0xE5)              \
                         : ((up) ? CH('+') : CH('-')))
// The status page in the layout of the PSP version: STPOS(ps1, psp)
#define STPOS(ps1, psp) (psp)
#define STAT_SIGN_DX 51
// The framebuffer stays 384 wide. The 4:3 rule presents columns [32, 352).
static bool s_CompactPause;
static u32 s_MenuOpenT; // g_Timer when the pause menu opened: marquee frame 0
#define MENU_X(wide, compact) (s_CompactPause ? (compact) : (wide))
// The marquee frame of a long name: only the name under the cursor moves; it
// starts from its beginning when the cursor comes to it and slides after 1 s,
// not the 4 s of Wide_MarqueeOff (owner, C106). site: one per list drawn at
// once, key: the item (id or name) under the cursor there.
enum {
    MQ_EQUIP_ROW,
    MQ_EQUIP_LIST,
    MQ_RELIC,
    MQ_POCKET,
    MQ_BESTIARY,
    MQ_SITES,
};
#define MQ_CURSOR_SKIP 180 // 240 - 60 frames of the 4 s start
static u32 CursorMarqueeT(s32 site, intptr_t key, bool cursor) {
    static intptr_t keys[MQ_SITES];
    static u32 t0[MQ_SITES], seen[MQ_SITES];
    if (!cursor) {
        return 0; // still: the start of the name
    }
    if (keys[site] != key || g_Timer - seen[site] > 1) {
        keys[site] = key;
        t0[site] = g_Timer;
    }
    seen[site] = g_Timer;
    return g_Timer - t0[site] + MQ_CURSOR_SKIP;
}
#define PAUSE_LEFT 32
#define PAUSE_RIGHT 352
// The cloak colour rows have their own window right of the settings list (the
// uk labels reach x 184), over the preview window (g_MenuInit); stock x 168
#define CLOAK_WIN_X 194
#define CLOAK_DRAW_X MENU_X(CLOAK_WIN_X, 200)
#define CLOAK_WIN_W 144
#else
#define MENU_TINT(rgb)
#define STAT_SIGN(up) ((up) ? CH('+') : CH('-'))
#define STPOS(ps1, psp) (ps1)
#define STAT_SIGN_DX 52
#define MENU_X(wide, compact) (wide)
#endif

extern s32 g_PrevEquippedWeapons[2];

#ifdef PLATFORM_PSYZ
// The Pocket of the Equip screen (the third hand) (src/pc/quick_item.c). Its
// list holds the foods, medicines and the Library card you own (D_801375D8,
// g_QuickListN) and "Empty hand". g_QuickMode: func_800FD6C4 counts that list.
#define QUICK_SLOT NUM_ITEM_SLOTS
#define EQUIP_ROWS (NUM_ITEM_SLOTS + !!g_QuickEnabled) // quick_item = 0: no row
// The Pocket is not a row of the list: the overview draws it top right, next
// to the two hands (name under its label). Right moves the cursor to it, Left
// back to the row it came from; Up and Down stay on the stock rows.
// The Equip windows are 384 wide while the Pocket is on (the frame is 384, so
// the menu keeps its scale at 1920x1080): its block starts after the stock
// hand count "(NN)" (x 224..256). The count is right-aligned at the window
// edge (units digit at x 375, "99" ends at 383); a longer name scrolls.
#define POCKET_X MENU_X(256, 238)
#define POCKET_COUNT_X MENU_X(375, 340)
// px between a name and the count (a glyph has 1 px of its own); 7, so the
// field is 8 * k px (src/pc/quick_item.c Marquee_Over)
#define POCKET_GAP 7
#define EQUIP_WIN_W MENU_X(384, 312)
#define EQ_TEXT_Y(r) (30 + (r) * 13)
#define EQ_ICON_Y(r) (0x1A + (r) * 13)
#define EQ_CURSOR_Y(r) ((r) * 13 + 0x1C)
// the stat compare (MenuStatChangesDraw) uses the area of the Pocket block
#define POCKET_SHOWN() \
    (g_QuickEnabled && \
     (g_Menus[MENU_DG_EQUIP_SELECTOR].unk1C || !D_80137948))
#define IS_QUICK_SLOT() (g_MenuNavigation.cursorEquip == QUICK_SLOT)
s32 g_QuickMode, g_QuickListN;
s32 g_HandListN = NUM_HAND_ORDER;
s32 g_BodyListN;
int g_EquipPadGate;
int g_ButtonScreen;          // the button settings are open: no menu_confirm
static ButtonCfg s_Btn;      // their draft; g_Settings keeps a complete config
u16 PortMenu_SouthPad(void); // port_menu.c
int PortMenu_IsOpen(void);
static EqsView s_EquipSort;
static bool s_SortPick;
static s32 s_SortBack;
#define PAD_MENU_SORT_MODE PAD_CIRCLE
enum {
    EQS_W_CATEGORY = 496, // the 11 consecutive hand category headers
    EQS_W_BELOW = EQS_W_CATEGORY + ITEM_END,
    EQS_W_MANUAL,
    EQS_W_TYPE,
    EQS_W_NAME,
};

static int* EquipSortSetting(void) {
    return D_801375CC == EQUIP_HAND ? &g_EquipSortHand : &g_EquipSortBody;
}

// 1: the list sort reversed (R3), one for the hand list, one for the body
// lists; port INI keys, not in the save
static int* EquipSortReverse(void) {
    return D_801375CC == EQUIP_HAND ? &g_EquipSortHandRev : &g_EquipSortBodyRev;
}

// the EQS_ mode of the list shown (the body INI choices omit Type)
static int EquipSortMode(void) {
    int mode = *EquipSortSetting();
    return mode + (D_801375CC != EQUIP_HAND && mode != EQS_MANUAL);
}

static s32* EquipSortCursor(bool hand) {
    return hand ? &g_MenuNavigation.cursorHandEquipType
                : &g_MenuNavigation.cursorEquipType[D_801375D4];
}

static const char* EquipSortWord(int word, const char* en) {
    const char* uk = Lang_Port(word);
    return uk ? uk : en;
}
static s32 s_QuickNav, s_QuickFrom;
#else
#define EQUIP_ROWS NUM_ITEM_SLOTS
#define EQ_TEXT_Y(r) (30 + (r) * 13)
#define EQ_ICON_Y(r) (0x1A + (r) * 13)
#define EQ_CURSOR_Y(r) ((r) * 13 + 0x1C)
#endif

const char* D_800A2D48[] = {
#if REGION != REGION_JP
    "？？？？？",
    "Button set−up",
    "Select front／back of reversible cloak",
    "Custom cloak settings",
    "Window color settings",
    "Sound settings",
    "Time from game start",
#elif TARGET != TARGET_PSP
    "？？？？？",
    "ボタン割当変更",
    "リバーシブルマントの表\裏の選択",
    "オーダーメイドのカラーの設定",
    "ウィンドウカラーの設定",
    "サウンドの設定",
    "ゲームスタートからの経過時間",
#endif
};

#ifndef SOTN_STR
// Similar to `_S`, a second lookup table is used for some menus based on BIOS
// fonts in a custom table. This is only relevant to the strings below.
// e.g. "\x02\x03\x04\xFF" -> _S2("ＤＥＦ")
#define _S2(x) (x)

// Like `_S2`, but uses a lookup table unique to the HD version of the game
#define _S2_HD(x) (x)
#endif

#if REGION != REGION_JP
static const char* D_800A2D64 = "ＡＴＤＥＦ";

static const char* D_800A2D68[] = {
#ifndef PLATFORM_PSYZ
    _S2("ＡＴＴ"),
    _S2("ＤＥＦ"),
#else // TODO cheap fix as func_800F66BC does not support unicode
    "\x00\x01\x01\xFF",
    "\x02\x03\x04\xFF",
#endif
};
#ifdef PLATFORM_PSYZ
// src/pc/lang.c: the status page labels of another language
void Lang_SetStatusLabels(const char* glyphs, const char* att, const char* def) {
    D_800A2D64 = glyphs;
    D_800A2D68[0] = att;
    D_800A2D68[1] = def;
}
#endif
#elif TARGET != TARGET_PSP
static const char* D_800A2D10 = "装備技システム短剣必殺使攻撃力防";

static const char* D_800A2D14 = "御魔導器拳こ一覧棒両手食物爆弾盾";

static const char* D_800A2D18 = "投射薬ん右左武兜鎧マントその他い";

static const char* D_800A2D68[] = {
    _S2_HD("攻撃力"),     //
    _S2_HD("防御力"),     // D_800A83AC
    _S2_HD("必殺技一覧"), // D_800A2D24
    _S2_HD("装備"),       // g_MenuStr[93]
    _S2_HD("必殺技"),     // g_MenuStr[96]
    _S2_HD("魔導器"),     // g_MenuStr[92]
    _S2_HD("システム"),   // g_MenuStr[94]
    _S2_HD("短剣"),       // g_MenuStr[99]
    _S2_HD("剣"),         //
    _S2_HD("投剣"),       //
    _S2_HD("拳"),         //
    _S2_HD("こん棒"),     //
    _S2_HD("両手剣"),     //
    _S2_HD("食物"),       //
    _S2_HD("爆弾"),       //
    _S2_HD("投射"),       //
    _S2_HD("盾"),         //
    _S2_HD("薬"),         //
    _S2_HD("右手武器"),   //
    _S2_HD("左手武器"),   //
    _S2_HD("兜"),         //
    _S2_HD("鎧"),         //
    _S2_HD("マント"),     //
    _S2_HD("その他"),     //
    _S2_HD("その他"),     //
    _S2_HD("使い魔"),     // g_MenuStr[95]
    _S2_HD("使い魔一覧"), // D_800A2D84
};
#endif

#ifdef PLATFORM_PSYZ
// port: the Pocket is the 8th button row; without it the 8th button is the
// stock leftover
#define BUTTON_ROWS (g_QuickEnabled ? 8 : 7)
#else
#define BUTTON_ROWS 7
#endif

#ifdef PLATFORM_PSYZ
// port: with a 999 stat cheat the stat pages show 999, with no bonus
#define SHOWN_BASE(i) (CHEAT_STAT(i) ? 999 : g_Status.statsBase[i])
#define SHOWN_BONUS(i) (CHEAT_STAT(i) ? 0 : g_Status.statsEquip[i])
#else
#define SHOWN_BASE(i) g_Status.statsBase[i]
#define SHOWN_BONUS(i) g_Status.statsEquip[i]
#endif

bool CheckIfAllButtonsAreAssigned(void) {
    s32 buf[BUTTON_COUNT];
    s32 i;
    s32 bitMask_Assigned;
    s32* buttonConfig;

    for (i = 0; i < BUTTON_COUNT; i++) {
        buf[i] = 0;
    }

    for (i = 0; i < BUTTON_ROWS; i++) {
        buf[g_Settings.buttonConfig[i]] = 1;
    }

    for (i = 0; i < BUTTON_COUNT; i++) {
        if (buf[i] == 0) {
#if TARGET != TARGET_PSP
#ifdef PLATFORM_PSYZ
            // port: with the Pocket row the 8th slot is the player choice;
            // a clash must not move it, the check below refuses instead
            if (BUTTON_ROWS == 7)
#endif
                g_Settings.buttonConfig[7] = i;
#endif
            break;
        }
    }

    for (i = 0; i < BUTTON_COUNT; i++) {
        g_Settings.buttonMask[i] = g_ButtonMask[g_Settings.buttonConfig[i]];
    }

    bitMask_Assigned = 0;
    buttonConfig = g_Settings.buttonConfig;
    for (i = 0; i < BUTTON_COUNT; i++) {
        bitMask_Assigned |= 1 << *buttonConfig++;
    }

    return bitMask_Assigned == 0xFF;
}

#ifdef PLATFORM_PSYZ
// port: the draft goes to the settings when no action is without a button
static bool ButtonCfgCommit(void) {
    s32 i;

    if (!ButtonCfg_Complete(&s_Btn, BUTTON_ROWS)) {
        return false;
    }
    for (i = 0; i < BUTTON_COUNT; i++) {
        if (s_Btn.cfg[i] >= 0) {
            g_Settings.buttonConfig[i] = s_Btn.cfg[i];
        }
    }
    return CheckIfAllButtonsAreAssigned(); // the 8th slot and the masks
}
#endif

bool IsAlucart(void) {
    if (CheckEquipmentItemCount(ITEM_ALUCART_SWORD, EQUIP_HAND) &&
        CheckEquipmentItemCount(ITEM_ALUCART_SHIELD, EQUIP_HAND) &&
        CheckEquipmentItemCount(ITEM_ALUCART_MAIL, EQUIP_ARMOR))
        return true;
    return false;
}

void UpdateEquipStatBonuses(void) {
    s32* statsPtr;
    s32 correctStonesEquipped;
    s32 hourOfDay;
    s32 i, j;
    s32 statBonus;

    statsPtr = g_Status.statsEquip;
    for (i = 0; i < 4; i++) {
        *statsPtr++ = 0;
    }

    // Iterate through each Item Slot
    for (i = 0; i < 5; i++) {
        // Iterate through the 4 stats (STR, CON, INT, LCK)
        for (j = 0; j < 4; j++) {
            statBonus = g_AccessoryDefs[g_Status.equipment[HEAD_SLOT + i]]
                            .statsBonus[j];
            if (statBonus > 128) {
                statBonus -= 256;
            }
            g_Status.statsEquip[j] += statBonus;
        }
    }
    hourOfDay = g_Status.timerHours % 24;

    // Hours of sunstone effectiveness
    if (6 <= hourOfDay && hourOfDay < 18) {
        // Sunstone check
        correctStonesEquipped =
            CheckEquipmentItemCount(ITEM_SUNSTONE, EQUIP_ACCESSORY);
        statsPtr = g_Status.statsEquip;
        for (i = 0; i < 4; i++) {
            *statsPtr++ += correctStonesEquipped * 5;
        }
    } else {
        // Moonstone check
        correctStonesEquipped =
            CheckEquipmentItemCount(ITEM_MOONSTONE, EQUIP_ACCESSORY);
        statsPtr = g_Status.statsEquip;
        for (i = 0; i < 4; i++) {
            *statsPtr++ += correctStonesEquipped * 5;
        }
    }

    if (g_StatBuffTimers[SBT_STR]) {
        g_Status.statsEquip[STAT_STR] += 20;
    }
    if (g_StatBuffTimers[SBT_INT]) {
        g_Status.statsEquip[STAT_INT] += 20;
    }
    if (g_StatBuffTimers[SBT_LCK]) {
        g_Status.statsEquip[STAT_LCK] += 20;
    }
    if (g_Status.relics[RELIC_RIB_OF_VLAD] & RELIC_FLAG_ACTIVE) {
        g_Status.statsEquip[STAT_CON] += 10;
    }
    if (g_Status.relics[RELIC_EYE_OF_VLAD] & RELIC_FLAG_ACTIVE) {
        g_Status.statsEquip[STAT_LCK] += 10;
    }
    if (g_Status.relics[RELIC_TOOTH_OF_VLAD] & RELIC_FLAG_ACTIVE) {
        g_Status.statsEquip[STAT_STR] += 10;
    }
    if (g_Status.relics[RELIC_RING_OF_VLAD] & RELIC_FLAG_ACTIVE) {
        g_Status.statsEquip[STAT_INT] += 10;
    }
    if (IsAlucart()) {
        g_Status.statsEquip[STAT_LCK] += 30;
    }

    for (i = 0; i < 4; i++) {
        if (g_Status.statsEquip[i] > 99) {
            g_Status.statsEquip[i] = 99;
        }
        g_Status.statsTotal[i] = g_Status.statsBase[i] + g_Status.statsEquip[i];
    }

    g_Status.statsTotal[1] = g_Status.statsBase[1] + g_Status.statsEquip[1] * 8;
    g_Status.statsTotal[2] = g_Status.statsBase[2] + g_Status.statsEquip[2] * 4;
    for (i = 0; i < 4; i++) {
        if (g_Status.statsTotal[i] < 0) {
            g_Status.statsTotal[i] = 0;
        }
    }
#ifdef PLATFORM_PSYZ
    for (i = 0; i < 4; i++) { // port: the 999 stat cheats (src/pc/cheats.c)
        if (CHEAT_STAT(i)) {
            g_Status.statsTotal[i] = 999;
        }
    }
#endif
}

s32 CalcAttack(u32 equipId, u32 otherEquipId) {
    s32 i;
    s16 equipmentAttackBonus;
    s16 totalAttack;
    s16 strengthStat;

    if (g_EquipDefs[equipId].itemCategory == ITEM_FOOD ||
        g_EquipDefs[equipId].itemCategory == ITEM_MEDICINE) {
        return 0;
    }
    if (g_EquipDefs[equipId].itemCategory == ITEM_SHIELD &&
        g_EquipDefs[equipId].attack == 1) {
        return 0;
    }

    if (equipId == ITEM_ALUCARD_SHIELD) {
        return 0;
    }

    equipmentAttackBonus = 0;

    for (i = 0; i < 5; i++) {
        equipmentAttackBonus +=
            g_AccessoryDefs[g_Status.equipment[2 + i]].attBonus;
    }

    totalAttack = g_EquipDefs[equipId].attack;
    strengthStat = g_Status.statsTotal[0];

    if (totalAttack <= strengthStat) {
        totalAttack += strengthStat;
    } else {
        totalAttack += strengthStat / 2;
    }

    totalAttack += equipmentAttackBonus;

    if (equipId == ITEM_BADELAIRE) {
        totalAttack += g_Status.timerHours;
    }
    if (equipId == ITEM_MURAMASA) {
        totalAttack += SquareRoot0(g_Status.D_80097C40);
    }
    if (equipId == ITEM_SHIELD_ROD &&
        g_EquipDefs[otherEquipId].itemCategory == ITEM_SHIELD) {
        totalAttack += 5;
    }
    if (equipId == ITEM_SWORD_FAMILIAR) {
        totalAttack += g_Status.statsFamiliars[FAM_STATS_SWORD].level;
    }
#ifdef PLATFORM_PSYZ
    if (equipId == ITEM_JEWEL_SWORD) {
        totalAttack += Balance_JewelBonus(g_Status.equipment[ACCESSORY_1_SLOT]);
        totalAttack += Balance_JewelBonus(g_Status.equipment[ACCESSORY_2_SLOT]);
    }
#endif
    if (g_StatBuffTimers[SBT_ATK]) {
        totalAttack += 20;
    }
    if (totalAttack < 0) {
        totalAttack = 0;
    }
    if (totalAttack > 999) {
        totalAttack = 999;
    }
    return totalAttack;
}

void make_att(void) {
    s32 i;

    for (i = 0; i < 2; i++) {
        u32 equipId = g_Status.equipment[i];
        u32 otherEquipId = g_Status.equipment[1 - i];
        g_Status.attackHands[i] = CalcAttack(equipId, otherEquipId);
    }
}

void CalcDefense(void) {
    Accessory* acc;
    s32 thisHandItem;
    s32 i;
    s16 totalDefense;

    totalDefense = 0;
    g_Status.elementsWeakTo = 0;
    g_Status.elementsResist = 0;
    g_Status.elementsImmune = 0;
    g_Status.elementsAbsorb = 0;

    // Iterate over player's hands, hand 0 and hand 1.
    for (i = 0; i < 2; i++) {
        thisHandItem = g_Status.equipment[i];
        totalDefense += g_EquipDefs[thisHandItem].defense;
        // If this hand is shield rod and other hand is a shield, defense bonus
        // of 2.
        if (thisHandItem == ITEM_SHIELD_ROD &&
            g_EquipDefs[g_Status.equipment[1 - i]].itemCategory ==
                ITEM_SHIELD) {
            totalDefense += 2;
        }
    }
    // Iterate over accessories worn by player
    for (i = 0; i < 5; i++) {
        acc = &g_AccessoryDefs[g_Status.equipment[i + 2]];
        totalDefense += acc->defBonus;
        g_Status.elementsWeakTo |= acc->weakToElements;
        g_Status.elementsResist |= acc->resistElements;
        g_Status.elementsImmune |= acc->immuneElements;
        g_Status.elementsAbsorb |= acc->absorbElements;
    }

    if (CheckEquipmentItemCount(ITEM_MEDUSA_SHIELD, EQUIP_HAND) != 0) {
        g_Status.elementsImmune |= ELEMENT_STONE;
    }
    if (CheckEquipmentItemCount(ITEM_FIRE_SHIELD, EQUIP_HAND) != 0) {
        g_Status.elementsImmune |= ELEMENT_FIRE;
    }
    if (g_Status.relics[RELIC_HEART_OF_VLAD] & RELIC_FLAG_ACTIVE) {
        g_Status.elementsImmune |= ELEMENT_CURSE;
    }
    if (g_StatBuffTimers[SBT_RESISTFIRE]) {
        g_Status.elementsResist |= ELEMENT_FIRE;
    }
    if (g_StatBuffTimers[SBT_RESISTICE]) {
        g_Status.elementsResist |= ELEMENT_ICE;
    }
    if (g_StatBuffTimers[SBT_RESISTTHUNDER]) {
        g_Status.elementsResist |= ELEMENT_THUNDER;
    }
    if (g_StatBuffTimers[SBT_RESISTCURSE]) {
        g_Status.elementsResist |= ELEMENT_CURSE;
    }
    if (g_StatBuffTimers[SBT_RESISTHOLY]) {
        g_Status.elementsResist |= ELEMENT_HOLY;
    }
    if (g_StatBuffTimers[SBT_RESISTSTONE]) {
#if VERSION >= VER_JP11
        g_Status.elementsImmune |= ELEMENT_STONE;
#else
        g_Status.elementsResist |= ELEMENT_STONE;
#endif
    }
    if (g_StatBuffTimers[SBT_RESISTDARK]) {
        g_Status.elementsResist |= ELEMENT_DARK;
    }

    totalDefense += SquareRoot0(g_Status.statsTotal[STAT_CON]) - 2;

    if (CheckEquipmentItemCount(ITEM_WALK_ARMOR, EQUIP_ARMOR) != 0) {
        totalDefense += g_RoomCount / 60;
    }

    if (g_StatBuffTimers[SBT_DEF]) {
        totalDefense += 20;
    }
    if (totalDefense < 0) {
        totalDefense = 0;
    }
    if (totalDefense > 999) {
        totalDefense = 999;
    }
    g_Status.defenseEquip = totalDefense;
}

void make_all(void) {
    UpdateEquipStatBonuses();
    make_att();
    CalcDefense();
}

void func_800F53D4(s32 tpage, s32 otIdx) {
    OT_TYPE* ot = g_CurrentBuffer->ot;
    DR_MODE* drawMode = &g_CurrentBuffer->drawModes[g_GpuUsage.drawModes];

    if (D_80137614 != 0) {
        SetDrawMode(drawMode, 0, 0, tpage, &g_Vram.D_800ACD80);
        AddPrim(&ot[otIdx], drawMode);
        g_GpuUsage.drawModes++;
    }
}

u8 func_800F548C(u8 y) {
    if (y & 0x100) {
        return func_800F548C(y & 0xFF);
    }
    if (y & 0x80) {
        return func_800F548C((y & 0x7F) + 3);
    }
    return y * 16;
}

static u32 IsOutsideDrawArea(s32 x0, s32 x1, s32 y0, s32 y1, MenuContext* ctx) {
    if (ctx->unk1.x >= x1) {
        return true;
    }
    if (ctx->unk1.y >= y1) {
        return true;
    }
    if (ctx->unk1.x + ctx->unk1.w <= x0) {
        return true;
    }
    if (ctx->unk1.y + ctx->unk1.h <= y0) {
        return true;
    }
    return false;
}

bool ScissorPolyG4(POLY_G4* poly, MenuContext* ctx) {
    s32 diff;

    if (IsOutsideDrawArea(poly->x0, poly->x1, poly->y0, poly->y2, ctx))
        return true;

    if (ctx->unk1.x > poly->x0) {
        diff = ctx->unk1.x - poly->x0;
        poly->x0 += diff;
        poly->x2 += diff;
    }

    if (ctx->unk1.y > poly->y0) {
        diff = ctx->unk1.y - poly->y0;
        poly->y0 += diff;
        poly->y1 += diff;
    }

    if (ctx->unk1.x + ctx->unk1.w < poly->x1) {
        diff = poly->x1 - (ctx->unk1.x + ctx->unk1.w);
        poly->x1 -= diff;
        poly->x3 -= diff;
    }

    if (ctx->unk1.y + ctx->unk1.h < poly->y2) {
        diff = poly->y2 - (ctx->unk1.y + ctx->unk1.h);
        poly->y2 -= diff;
        poly->y3 -= diff;
    }

    return false;
}

bool ScissorPolyGT4(POLY_GT4* poly, MenuContext* ctx) {
    s32 diff;

    if (IsOutsideDrawArea(poly->x0, poly->x1, poly->y0, poly->y2, ctx))
        return true;

    if (ctx->unk1.x > poly->x0) {
        diff = ctx->unk1.x - poly->x0;
        poly->x0 += diff;
        poly->x2 += diff;
        poly->u0 += diff;
        poly->u2 += diff;
    }

    if (ctx->unk1.y > poly->y0) {
        diff = ctx->unk1.y - poly->y0;
        poly->y0 += diff;
        poly->y1 += diff;
        poly->v0 += diff;
        poly->v1 += diff;
    }

    if (ctx->unk1.x + ctx->unk1.w < poly->x1) {
        diff = poly->x1 - (ctx->unk1.x + ctx->unk1.w);
        poly->x1 -= diff;
        poly->x3 -= diff;
        poly->u1 -= diff;
        poly->u3 -= diff;
    }

    if (ctx->unk1.y + ctx->unk1.h < poly->y2) {
        diff = poly->y2 - (ctx->unk1.y + ctx->unk1.h);
        poly->y2 -= diff;
        poly->y3 -= diff;
        poly->v2 -= diff;
        poly->v3 -= diff;
    }

    return false;
}

bool ScissorSprite(SPRT* sprite, MenuContext* ctx) {
    s32 diff;

    if (IsOutsideDrawArea(sprite->x0, sprite->x0 + sprite->w, sprite->y0,
                          sprite->y0 + sprite->h, ctx))
        return true;

    if (ctx->unk1.x > sprite->x0) {
        diff = ctx->unk1.x - sprite->x0;
        sprite->x0 += diff;
        sprite->u0 += diff;
        sprite->w -= diff;
    }

    if (ctx->unk1.y > sprite->y0) {
        diff = ctx->unk1.y - sprite->y0;
        sprite->y0 += diff;
        sprite->v0 += diff;
        sprite->h -= diff;
    }

    if (ctx->unk1.x + ctx->unk1.w < sprite->x0 + sprite->w) {
        diff = (sprite->x0 + sprite->w) - (ctx->unk1.x + ctx->unk1.w);
        sprite->w -= diff;
    }

    if (ctx->unk1.y + ctx->unk1.h < sprite->y0 + sprite->h) {
        diff = (sprite->y0 + sprite->h) - (ctx->unk1.y + ctx->unk1.h);
        sprite->h -= diff;
    }

    return false;
}

void MenuDrawImg(MenuContext* ctx, s32 x, s32 y, s32 w, u32 h, s32 u, s32 v,
                 s32 clut, s32 tpage, bool disableTexShade, s32 c) {
    s32 otIdx;
    SPRT* sp;
    OT_TYPE* ot;

#ifdef PLATFORM_PSYZ
    // a full page over a closing one: drop the rest rather than overrun
    if (g_GpuUsage.sp >= MAX_SPRT_COUNT) {
        return;
    }
#endif
    ot = g_CurrentBuffer->ot;
    sp = &g_CurrentBuffer->sprite[g_GpuUsage.sp];
#if IS_VER_INTL
    if (D_8013784C == 1) {
        clut = 0x15E;
    }
    if (D_8013784C == 2) {
        clut = 0x15D;
    }
    if (ctx != NULL) {
        otIdx = ctx->otIdx + 2;
    } else {
        otIdx = 0x1FF;
    }
#else
    if (ctx == NULL) {
        otIdx = 0x1FF;
    } else {
        otIdx = ctx->otIdx + 2;
    }
#endif
    SetSemiTrans(sp, 0);
    SetShadeTex(sp, disableTexShade);
    sp->x0 = x;
    sp->y0 = y;
    sp->w = w;
    sp->h = h;
    sp->u0 = u;
    sp->v0 = v;
    if (ctx == NULL || !ScissorSprite(sp, ctx)) {
        sp->r0 = c;
        sp->g0 = c;
        sp->b0 = c;
#ifdef PLATFORM_PSYZ
        if (g_MenuTint) {
            SetShadeTex(sp, 0);
            sp->r0 = g_MenuTint >> 16;
            sp->g0 = g_MenuTint >> 8;
            sp->b0 = g_MenuTint;
        }
#endif
        sp->clut = g_ClutIds[clut];
        AddPrim(&ot[otIdx], sp);
        g_GpuUsage.sp++;
        func_800F53D4(tpage, otIdx);
    }
}

void func_800F5A90(void) {
    MenuDrawImg(NULL, 96, 96, 64, 64, 0, 0, 0, 0x114, 1, 0);
}

void func_800F5AE4(MenuContext* ctx) {
    s32 i, x;

    for (i = 0, x = MENU_X(72, 59); i < 3; i++, x += 128)
        MenuDrawImg(ctx, x, 201, 128, 16, (i & 1) << 7, func_800F548C(2), 0x1A1,
                    (i / 2) + 6, 1, 0);
}

void MenuDrawSprite(
    MenuContext* ctx, s32 x, s32 y, s32 width, s32 height, s32 u, s32 v,
    s32 clut, s32 tpage, s32 isAlpha, s32 colorIntensity, s32 fade) {
    OT_TYPE* ot = g_CurrentBuffer->ot;
    s32 otIdx = ctx->otIdx + 2;
    POLY_GT4* poly = &g_CurrentBuffer->polyGT4[g_GpuUsage.gt4];
    u32 polyColorIntensity;
    s32 temp;

    if (ctx == &g_Menus[MENU_DG_BG]) {
        otIdx--;
    }

    setSemiTrans(poly, 0);
    setShadeTex(poly, isAlpha);
    SetTexturedPrimRect((Primitive*)poly, x, y, width, height, u, v);

    if (!ScissorPolyGT4(poly, ctx)) {
        poly->tpage = tpage;
        poly->clut = g_ClutIds[clut];
        func_80107250(poly, colorIntensity);
        if (fade == 1) {
            polyColorIntensity = (poly->y2 - poly->y0) * 4;
            func_801071CC(poly, polyColorIntensity, 0);
            func_801071CC(poly, polyColorIntensity, 1);
        }
        if (fade == 2) {
            temp = poly->x0;
            poly->x0 = poly->x2 = poly->x1;
            poly->x1 = poly->x3 = temp;
        }
        AddPrim(&ot[otIdx], poly);
        g_GpuUsage.gt4++;
        func_800F53D4(tpage, otIdx);
    }
}

// NOTE: used to draw the menu cursor
void MenuDrawRect(MenuContext* ctx, s32 posX, s32 posY, s32 width, s32 height,
                  s32 r, s32 g, s32 b) {
    OT_TYPE* ot = g_CurrentBuffer->ot;
    POLY_G4* poly = &g_CurrentBuffer->polyG4[g_GpuUsage.g4];
    s32 otIdx = ctx->otIdx + 1;

    setSemiTrans(poly, 0);
    setShadeTex(poly, 0);

    poly->x0 = posX;
    poly->y0 = posY;
    poly->x1 = posX + width;
    poly->y1 = posY;
    poly->x2 = posX;
    poly->y2 = posY + height;
    poly->x3 = posX + width;
    poly->y3 = posY + height;

    if (!ScissorPolyG4(poly, ctx)) {
        poly->r0 = poly->r1 = poly->r2 = poly->r3 = r;
        poly->g0 = poly->g1 = poly->g2 = poly->g3 = g;
        poly->b0 = poly->b1 = poly->b2 = poly->b3 = b;
        AddPrim(&ot[otIdx], poly);
        g_GpuUsage.g4++;
        func_800F53D4(0, otIdx);
    }
}

void func_800F5E68(MenuContext* ctx, s32 cursorIdx, s32 x, s32 y, s32 w, s32 h,
                   s32 yGap, s32 bColorMode) {
    s32 r;

    if (bColorMode) {
        if (g_Timer & 0x20) {
            r = 0x60 + (g_Timer & 0x1F);
        } else {
            r = 0x7F - (g_Timer & 0x1F);
        }
    } else {
        r = 0x80;
    }
    MenuDrawRect(ctx, x, y + (cursorIdx * (h + yGap)), w, h, r, 0, 0);
}

#ifdef PLATFORM_PSYZ
// The relic window and the info bar under it are 416 wide, centred on
// the 384 frame (x -16..400: the menu has the 16:9 canvas, Wide_OnFrame).
// Left column names are up to 132 px (texels 0..131), right ones 120
// (132..251, func_800F99B8), in both languages.
// uk: «Карта носатого демона» (RELIC_LONG) is 172, so it takes its texture
// row alone and «Серце Влада» (RELIC_LONG + 1) goes to the free row 11 of
// page 6 (y 0x88).
#define RELIC_LONG 24
#define RELIC_LONG_W 0xB0
#define RELIC_SPARE_Y 0x88
#define RELIC_WIN_X (-16)
#define RELIC_WIN_W 416
#define RELIC_X0 MENU_X(RELIC_WIN_X, 36)
#define RELIC_WIDTH MENU_X(RELIC_WIN_W, 312)
#define RELIC_SWITCH_LIT                                                       \
    (g_RelicToggle == RELIC_TOGGLE_MODERN && (*relic & RELIC_FLAG_ACTIVE))
#define RELIC_COL MENU_X(224, 156)
#define RELIC_U 0x84
#define RELIC_W(i)                                                             \
    (g_Lang && (i) == RELIC_LONG ? RELIC_LONG_W                                \
     : !((i) & 1)                ? 0x84                                        \
                                 : 0x78)
// the info bar as wide as the relic window while the relic page is up
static s32 s_RelicInk, s_RelicNameWidth[NUM_RELICS];
extern MenuContextInit g_MenuInit[NUM_MENU];
static const MenuContextInit s_CompactWindows[NUM_MENU] = {
    [MENU_DG_MAIN] = {36, 146, 90, 77, 0x40},
    [MENU_DG_BG] = {PAUSE_LEFT, 0, PAUSE_RIGHT - PAUSE_LEFT, 240, 0x10},
    [MENU_DG_EQUIP_OVERVIEW] = {36, 24, 312, 97, 0x20},
    [MENU_DG_EQUIP_SELECTOR] = {36, 120, 312, 74, 0x20},
    [MENU_DG_INFO_BAR] = {36, 193, 312, 31, 0x40},
    [MENU_DG_RELICS] = {36, 24, 312, 170, 0x20},
    [MENU_DG_SPELLS] = {36, 24, 312, 170, 0x20},
    [MENU_DG_SETTINGS] = {36, 24, 312, 170, 0x20},
    [MENU_DG_CLOAK_COLOR] = {200, 120, 144, 64, 0x30},
    [MENU_DG_CFG_BUTTONS] = {196, 44, 152, 128, 0x30},
    [MENU_DG_CLOAK_LINING] = {200, 44, 70, 32, 0x30},
    [MENU_DG_CFG_SOUND] = {198, 112, 57, 32, 0x30},
    [MENU_DG_WINDOW_COLORS] = {198, 76, 124, 40, 0x30},
    [MENU_DG_TIME_ATTACK] = {36, 32, 312, 153, 0x30},
    [MENU_DG_EQUIP_SORT] = {270, 32, 77, 183, 0x50},
    [MENU_DG_FAMILIARS] = {36, 24, 312, 200, 0x18},
};
#define MENU_INIT MENU_X(g_MenuInit, s_CompactWindows)
int g_RelicPage; // read by Wide_OnFrame: the relic page needs 416 columns, so the scale fits them
static void RelicInfoBar(int wide) {
    MenuContext* bar = &g_Menus[MENU_DG_INFO_BAR];
    g_RelicPage = wide;
    bar->cursorX = bar->unk1.x =
        wide ? RELIC_X0 : MENU_INIT[MENU_DG_INFO_BAR].cursorX;
    bar->cursorW = bar->unk1.w =
        wide ? RELIC_WIDTH : MENU_INIT[MENU_DG_INFO_BAR].cursorW;
}
// the item name of the Pocket: the field before the count, a marquee when long
// and the cursor is on the Pocket row
static void PocketName(const char* name, MenuContext* ctx) {
    s32 cnt = g_Status.equipHandCount[g_QuickItem] + 1;
    // the count is drawn for a consumable only (not for the empty hand)
    s32 digits = !g_EquipDefs[g_QuickItem].isConsumable
                     ? 0
                     : 1 + (cnt > 9) + (cnt > 99);
    s32 w = POCKET_COUNT_X + 8 - 8 * digits - POCKET_GAP - POCKET_X - 16;
    Marquee_Str(name, POCKET_X + 16, EQ_TEXT_Y(1), w, ctx,
                CursorMarqueeT(MQ_POCKET, g_QuickItem, IS_QUICK_SLOT()));
}
// the Equip windows: 400 wide with the Pocket, the stock width otherwise
static void EquipWide(int on) {
    static const u8 id[] = {MENU_DG_EQUIP_OVERVIEW, MENU_DG_EQUIP_SELECTOR,
                            MENU_DG_INFO_BAR};
    int i;
    for (i = 0; i < 3; i++) {
        g_Menus[id[i]].cursorW = g_Menus[id[i]].unk1.w =
            on ? EQUIP_WIN_W : MENU_INIT[id[i]].cursorW;
    }
}
// the label of the Pocket (uk: Кишеня)
static const char* PocketLabel(void) {
    const char* t = Lang_Port(380);
    return t ? t : _S("Pocket");
}
static const char* EasySpellsLabel(void) {
    const char* t = Lang_Port(942);
    return t ? t : _S("Easy spells");
}
// defined below; clang refuses a use before the first declaration
void func_800FAD34(const char* str, u8 count, u16 equipIcon, u16 palette);
void func_800FAEC4(s32* cursor, u8 count, const char* str, u16 icon, u16 pal);
void func_800FAF44(bool isAccessory);
// the list step of the Pocket: as MENU_STEP_EQUIP_HAND, on its own list
// and cursor. 1: L2 or R2 moved the row, 2: the item under the cursor changed.
static s32 QuickHandStep(bool init) {
    s32 id, i;
    s32 ret;

    if (init) {
        for (i = 0; i < g_QuickListN; i++) {
            if (g_Status.equipHandOrder[D_801375D8[i]] == g_QuickItem) {
                s_QuickNav = i;
                break;
            }
        }
        if (s_QuickNav >= g_QuickListN) {
            s_QuickNav = 0;
        }
        id = g_Status.equipHandOrder[D_801375D8[s_QuickNav]];
        func_800FAEC4(&s_QuickNav, g_Status.equipHandCount[id],
                      g_EquipDefs[id].description, g_EquipDefs[id].icon,
                      g_EquipDefs[id].iconPalette);
        func_800FAF44(false);
    }
    ret = func_800FB23C(&s_QuickNav, g_Status.equipHandOrder,
                        g_Status.equipHandCount, &g_QuickItem);
    D_80137948 = 0; // no stat changes: a food does not change any
    if (ret == 2) {
        id = g_Status.equipHandOrder[D_801375D8[s_QuickNav]];
        func_800FAD34(g_EquipDefs[id].description,
                      g_Status.equipHandCount[id], g_EquipDefs[id].icon,
                      g_EquipDefs[id].iconPalette);
    }
    return ret;
}
// the relic under the cursor (jp_cards = off skips relics 23 and 24)
#if SKIP_JP_RELICS
#define RELIC_CUR                                                              \
    (g_MenuNavigation.cursorRelic +                                            \
     (JP_RELICS_HIDDEN && g_MenuNavigation.cursorRelic >= 23 ? 2 : 0))
#else
#define RELIC_CUR g_MenuNavigation.cursorRelic
#endif
#else
#define RELIC_CUR g_MenuNavigation.cursorRelic
#define RELIC_X0 0
#define RELIC_SWITCH_LIT 0
#define RELIC_COL 0xB0
#define RELIC_U 0x78
#define RELIC_W(i) 0x78
#define MENU_INIT g_MenuInit
#endif
#ifdef PLATFORM_PSYZ
static void DrawCompactRelicName(MenuContext* ctx, s32 i, s32 x, s32 y) {
    s32 u = (i & 1) * RELIC_U;
    s32 v = func_800F548C(i / 4 + 0x80);
    s32 tpage = 6;
    const s32 field = 108;
    s32 over = s_RelicNameWidth[i] - field;
    if (g_Lang && i == RELIC_LONG + 1) {
        u = 0;
        v = func_800F548C(RELIC_SPARE_Y);
    } else if (i & 2) {
        v = func_800F548C(i / 4 + 3);
        tpage = 7;
    }
    if (over > 0) {
        u += Wide_MarqueeOff(
            over, CursorMarqueeT(MQ_RELIC, i, i == RELIC_CUR));
    }
    MenuDrawSprite(ctx, x, y, field, 0x10, u, v, 0x1A1, tpage, 1, 0, 0);
}
#endif

void DrawRelicsMenu(MenuContext* ctx) {
    s32 ctx_h;
    s32 switchFadeLevel;
    s32 i;
    s32 spriteX;
    s32 spriteY;
    s32 var_s3;
    s32 u_OnOff;
    u8* relic;

    ctx_h = ctx->h;
    relic = g_Status.relics;
#if VERSION >= VER_US
    for (i = 0, var_s3 = 0; i < 30; i++, var_s3++, relic++) {
#if SKIP_JP_RELICS
        // Skips rendering of the JP-exclusive familiars (sprite and nosedevil)
        if (JP_RELICS_HIDDEN && i == 23) {
            i += 2;
            relic += 2;
        }
#endif

// Declare this as the var to use for the two comparisons later
#define INDEXER var_s3
#else
    for (i = 0; i < 30; i++, relic++) {
#define INDEXER i
#endif
        spriteX = RELIC_X0 + (i & 1) * RELIC_COL;
        spriteY = (INDEXER / 2) * 0x13 + 0x22 + ctx_h;
        if (*relic & RELIC_FLAG_FOUND) {
            if (spriteY < 0) {
                continue;
            }
            if (spriteY > 0xC0) {
                continue;
            }
#ifdef PLATFORM_PSYZ
            if (s_CompactPause) {
                DrawCompactRelicName(ctx, i, spriteX + 47, spriteY);
            } else if (g_Lang && i == RELIC_LONG + 1) {
                MenuDrawSprite(ctx, spriteX + 0x38, spriteY, RELIC_W(i), 0x10,
                               0, func_800F548C(RELIC_SPARE_Y), 0x1A1, 6, 1, 0,
                               0);
            } else
#endif
                if ((i & 2) == 0) {
                MenuDrawSprite(ctx, spriteX + 0x38, spriteY, RELIC_W(i), 0x10,
                               (i & 1) * RELIC_U, func_800F548C(i / 4 + 0x80),
                               0x1A1, 6, 1, 0, 0);
            } else {
                MenuDrawSprite(ctx, spriteX + 0x38, spriteY, RELIC_W(i), 0x10,
                               (i & 1) * RELIC_U, func_800F548C(i / 4 + 3),
                               0x1A1, 7, 1, 0, 0);
            }
        }
        // Determine the U value for the texture to use for the switch
        if (*relic & RELIC_FLAG_ACTIVE) {
            u_OnOff = 0;
        } else {
            u_OnOff = 0x30;
        }
        switchFadeLevel = 0;
#ifdef PLATFORM_PSYZ
        // an ON switch that has no focus keeps its full brightness (the peak
        // of the pulse of the focused one); an OFF one stays dimmed
        // (the modern switch only: the stock one keeps the PS1 look)
        if (RELIC_SWITCH_LIT) {
            switchFadeLevel = 6;
        }
#endif
        if (INDEXER == g_MenuNavigation.cursorRelic) {
            // This routine handles the fade in/fade out of the ON/OFF switch
            // when hovering
            if (++g_RelicMenuFadeTimer >= 0x48) {
                g_RelicMenuFadeTimer = 0;
            }
            if (g_RelicMenuFadeTimer < 0x24) {
                // Fade up
                switchFadeLevel = g_RelicMenuFadeTimer / 6;
            } else {
                // Fade down
                switchFadeLevel = 6 - (g_RelicMenuFadeTimer - 0x24) / 6;
            }
        }
        MenuDrawSprite(
            ctx, spriteX + MENU_X(8, 4), spriteY, 0x2F, 0xF, u_OnOff, 0x70,
            switchFadeLevel + 0x1C8, 0x1F,
            INDEXER == g_MenuNavigation.cursorRelic || RELIC_SWITCH_LIT, 0x40,
            0);
    }
    spriteY = (g_MenuNavigation.cursorRelic / 2) * 0x13 + 0x22 + ctx_h;
    MenuDrawRect(
        ctx, RELIC_X0 + ((g_MenuNavigation.cursorRelic & 1) * RELIC_COL) + 8,
        spriteY - 1, MENU_X(RELIC_W(RELIC_CUR) + 0x30, 147), 0x12, 0x60, 0, 0);
#undef INDEXER
}

void MenuDrawAlucardPortrait(MenuContext* ctx) {
    MenuDrawSprite(
        ctx, 0x10, 0x24, 0x40, 0x40, 0, 0x80, 0x150, 0x9C, 1, 0, 0);
    MenuDrawSprite(
        ctx, 0x10, 0x64, 0x40, 0x20, 0, 0xC0, 0x150, 0x9C, 0, 0, 1);
}

// Equivalent of floor(number * .75)
// Cloak color components are 5 bit.
// Examples: 31->23, 15->11
static s32 DarkenCloakColor(s32 color) { return color * 3 / 4; }

// Creates light and dark versions of cloak colors in RGB5551 format
void ApplyJosephsCloakPalette(void) {
    const int LiningDark = 0;
    const int LiningLight = 1;
    const int ExteriorDark = 2;
    const int ExteriorLight = 3;

    g_JosephsCloakColors[LiningDark] =
        ALPHA_MASK + DarkenCloakColor(g_Settings.cloakColors[3]) +
        (DarkenCloakColor(g_Settings.cloakColors[4]) << 5) +
        (DarkenCloakColor(g_Settings.cloakColors[5]) << 10);
    g_JosephsCloakColors[LiningLight] =
        ALPHA_MASK + g_Settings.cloakColors[3] +
        (g_Settings.cloakColors[4] << 5) + (g_Settings.cloakColors[5] << 10);
    g_JosephsCloakColors[ExteriorDark] =
        ALPHA_MASK + DarkenCloakColor(g_Settings.cloakColors[0]) +
        (DarkenCloakColor(g_Settings.cloakColors[1]) << 5) +
        (DarkenCloakColor(g_Settings.cloakColors[2]) << 10);
    g_JosephsCloakColors[ExteriorLight] =
        ALPHA_MASK + g_Settings.cloakColors[0] +
        (g_Settings.cloakColors[1] << 5) + (g_Settings.cloakColors[2] << 10);
}

void MenuDrawAlucardCloakPreview(MenuContext* ctx) {
#ifdef PLATFORM_PSYZ
    const s32 dx = CLOAK_DRAW_X - 168; // port: the window is further right
#else
    const s32 dx = 0;
#endif
    MenuDrawSprite(
        ctx, 0xC0 + dx, 0x80, 0x20, 0x40, 0, 0xB0, 0x100, 7, 1, 0, 2);
    MenuDrawSprite(
        ctx, 0x100 + dx, 0x80, 0x40, 0x40, 0x80, 0xB0, 0x100, 7, 1, 0, 0);
}

void func_800F6508(MenuContext* ctx, s32 x, s32 y) {
    s32 yellow;

    if (g_Timer & 0x10) {
        yellow = 0x60 + (g_Timer & 0xF) * 2;
    } else {
        yellow = 0x7F - (g_Timer & 0xF);
    }
    MenuDrawRect(ctx, x, y, 0x70, 0xB, yellow, yellow, 0);
}

#ifdef PLATFORM_PSYZ
// An untextured quad: corners top left, top right, bottom left, bottom right;
// rgb0 on the left two, rgb1 on the right two (a bar's gradient, a triangle
// when the right two meet)
static void MenuDrawQuad(MenuContext* ctx, s32 x0, s32 y0, s32 x1, s32 y1,
                         s32 x2, s32 y2, s32 x3, s32 y3, u32 rgb0, u32 rgb1) {
    OT_TYPE* ot = g_CurrentBuffer->ot;
    POLY_G4* poly = &g_CurrentBuffer->polyG4[g_GpuUsage.g4];
    s32 otIdx = ctx->otIdx + 1;

    setSemiTrans(poly, 0);
    setShadeTex(poly, 0);
    poly->x0 = x0;
    poly->y0 = y0;
    poly->x1 = x1;
    poly->y1 = y1;
    poly->x2 = x2;
    poly->y2 = y2;
    poly->x3 = x3;
    poly->y3 = y3;
    if (!ScissorPolyG4(poly, ctx)) {
        poly->r0 = poly->r2 = rgb0 >> 16;
        poly->g0 = poly->g2 = rgb0 >> 8;
        poly->b0 = poly->b2 = rgb0;
        poly->r1 = poly->r3 = rgb1 >> 16;
        poly->g1 = poly->g3 = rgb1 >> 8;
        poly->b1 = poly->b3 = rgb1;
        AddPrim(&ot[otIdx], poly);
        g_GpuUsage.g4++;
        func_800F53D4(0, otIdx);
    }
}

void MenuDrawLine(s32 x0, s32 y0, s32 x1, s32 y1, s32 isColorStatic);
static s32 MenuStrWidth(const char* s);
static const char* CompactStat(int i);

// A window drawn inside menu dlg at x, y (w x h), as MenuDraw draws one: the
// gradient of the window colour, dark at the top, and the white border. It
// hides what the same menu draws under it (the text of the menu is above it).
static void MenuDrawPanel(s32 dlg, s32 x, s32 y, s32 w, s32 h) {
    u32 rgb[2] = {0, 0};
    s32 i, j, c;

    for (i = 0; i < 2; i++) {
        for (j = 0; j < 3; j++) {
            c = g_Settings.windowColors[j] * 8 + (i ? 0x20 : -0x20);
            rgb[i] = rgb[i] << 8 | (c < 0 ? 0 : c > 0xFF ? 0xFF : c);
        }
    }
    if (g_StageId >= STAGE_RNO0 && g_StageId < STAGE_MAD) {
        c = rgb[0];
        rgb[0] = rgb[1];
        rgb[1] = c;
    }
    // the quad as two columns: the top corners get rgb[0], the bottom rgb[1]
    MenuDrawQuad(&g_Menus[dlg], x, y, x, y + h, x + w, y, x + w, y + h, rgb[0],
                 rgb[1]);
    MenuDrawLine(x, y, x + w - 1, y, dlg + 1);
    MenuDrawLine(x, y + h - 1, x + w - 1, y + h - 1, dlg + 1);
    MenuDrawLine(x, y, x, y + h - 1, dlg + 1);
    MenuDrawLine(x + w - 1, y, x + w - 1, y + h - 1, dlg + 1);
}
#endif

// Draw main menu cursor
#ifdef PLATFORM_PSYZ
// The Start menu of the port: Equip, Spells, Relics, Familiars, Bestiary (once
// owned, bestiary.h), System. A row's action is the stock cursor number (3
// System, 4 Familiars), 5 the bestiary. Six rows are 12 px apart, five 14.
static s32 MainCount(void) { return Bestiary_Owned() ? 6 : 5; }
static s32 MainPitch(void) { return Bestiary_Owned() ? 12 : 14; }
static s32 MainAction(s32 row) {
    static const u8 action[] = {0, 1, 2, 4, 5, 3};
    return action[row + (row >= 4 && MainCount() == 5)];
}
// the setting can change under the open menu (L3+R3): the cursor stays on its
// row's action, not on its row number (only System moves)
static void MainClamp(void) {
    static s32 count;
    const s32 n = MainCount();

    if (n != count) {
        if (n == 6 && g_MenuNavigation.cursorMain == 4) {
            g_MenuNavigation.cursorMain = 5;
        } else if (n == 5 && g_MenuNavigation.cursorMain == 5) {
            g_MenuNavigation.cursorMain = 4;
        }
        count = n;
    }
    if (g_MenuNavigation.cursorMain >= n) {
        g_MenuNavigation.cursorMain = n - 1;
    }
}
#endif

void func_800F6568(MenuContext* ctx) {
    s32 height;
    s32 r;

    height = ctx->cursorH / 5;
    if (g_Timer & 0x20) {
        r = 0x40 + (g_Timer & 0x1F);
    } else {
        r = 0x5F - (g_Timer & 0x1F);
    }
#ifdef PLATFORM_PSYZ
    // the bar 2 px inside the list box, rows of MainPitch from y + 3, and a
    // yellow triangle at its left (the status page, MenuDrawStatusPage)
    // (in one OT slot the prim added last is drawn first: the triangle first)
    MainClamp();
    height = ctx->cursorY + 3 + g_MenuNavigation.cursorMain * MainPitch();
    MenuDrawQuad(ctx, ctx->cursorX + 4, height + 3, ctx->cursorX + 9,
                 height + 7, ctx->cursorX + 4, height + 12, ctx->cursorX + 9,
                 height + 7, 0xFAD85A, 0xFAD85A);
    MenuDrawRect(ctx, ctx->cursorX + 2, height, ctx->cursorW - 4, MainPitch(), r,
                 0, 0);
#else
    MenuDrawRect(ctx, ctx->cursorX,
                 ctx->cursorY + (g_MenuNavigation.cursorMain * height),
                 ctx->cursorW, height, r, 0, 0);
#endif
}

// Draw equip menu cursor
void func_800F6618(s32 menuDialogue, s32 bColorMode) {
    s32 r;
    MenuContext* context = &g_Menus[menuDialogue];

    if (bColorMode) {
        r = 0x80;
    } else {
        if (g_Timer & 0x20) {
            r = 0x40 + (g_Timer & 0x1F);
        } else {
            r = 0x5F - (g_Timer & 0x1F);
        }
    }
#ifdef PLATFORM_PSYZ
    if (IS_QUICK_SLOT()) {
        MenuDrawRect(context, POCKET_X - 4, EQ_CURSOR_Y(1),
                     context->cursorX + EQUIP_WIN_W - POCKET_X, 0xB, r, 0, 0);
        return;
    }
#endif
    MenuDrawRect(
        context, MENU_X(0x70, 140), EQ_CURSOR_Y(g_MenuNavigation.cursorEquip),
        MENU_X(0x71, 98), 0xB, r, 0, 0);
}

void func_800F66BC(
    const char* str, s32 x, s32 y, MenuContext* ctx, bool disableTexShade) {
    const int ChWidth = 12;
    const int ChHeight = 16;
    u8 ch;
    s32 unk;
    u16 temp;
    while (true) {
        ch = *str++;

        if (ch == 0xFF) {
            return;
        }
        unk = ch & 0x10;
        unk = unk != 0;
        temp = ch;
        MenuDrawImg(
            ctx, x, y, ChWidth, ChHeight, (ch & 0xF) * ChWidth,
            (temp >> 5) * ChHeight, 0x1A1, unk + 6, disableTexShade, 0x40);
        x += ChWidth;
    }
}

// uk: the cells of the serif atlas are 8x11 and 3 rows taller (lang.c)
#define MENU_FONT_TPAGE 0x1D

void MenuDrawChar(char ch, s32 x, s32 y, MenuContext* ctx) {
    if (LANG_MENU_FONT_ON()) {
        MenuDrawImg(ctx, x, y - 3, 8, 11, (ch & 0xF) * 8, ((u8)ch >> 4) * 11,
                    0x196, MENU_FONT_TPAGE, 1, 0);
        return;
    }
    MenuDrawImg(
        ctx, x, y, 8, 8, (ch & 0xF) * 8, (ch & 0xF0) >> 1, 0x196, 0x1E, 1, 0);
}

void MenuDrawStr(const char* str, s32 x, s32 y, MenuContext* ctx) {
    const s32 ChWidth = 8;
    const s32 ChHeight = 8;
    s32 temp;
    s32 xcopy;
    s32 ycopy;
    char ch;

#if IS_VER_INTL
    temp = D_8013784C;
#endif

    D_80137614 = 0;
    while (true) {
        xcopy = x;
        ycopy = y;
        ch = *str++;
#if IS_VER_INTL
        if (str[0] == 0xC0 && str[1] == 0xD2) {
            D_8013784C = 2;
            str += 2;
        } else {
            D_8013784C = temp;
        }
#endif

        if (ch == 0xFF) {
            ch = *str++;
            if (ch == 0) {
                break;
            }
            if (ch != 0xFF) {
                xcopy -= ChWidth;
                ycopy -= ChHeight;
                x -= ChWidth;
            }
        }
        MenuDrawChar(ch, xcopy, ycopy, ctx);
        x += ChWidth;
    }
    D_80137614 = 1;
    func_800F53D4(LANG_MENU_FONT_ON() ? MENU_FONT_TPAGE : 0x1E, ctx->otIdx + 2);
}

void MenuDrawInt(s32 number, s32 x, s32 y, MenuContext* ctx) {
    const s32 ChWidth = 8;
    do {
        MenuDrawChar((number % 10) + CH('0'), x, y, ctx);
        number /= 10;
        x -= ChWidth;
    } while (number != 0);
}

// Draw a number with a limit of N digits
void MenuDrawTime(s32 number, s32 x, s32 y, MenuContext* ctx, s32 digits) {
    const s32 ChWidth = 8;
    do {
        MenuDrawChar((number % 10) + CH('0'), x, y, ctx);
        number /= 10;
        x -= ChWidth;
        digits--;
    } while (digits != 0);
}

void func_800F6A48(void) {
    func_800EA538(6);
    func_800EA5E4(0x411);
}

u8 g_ChButtons[] = {SQUARE,  CIRCLE,  CROSS,   TRIANGLE,
                    CH('R'), CH('L'), CH('R'), CH('L')};
u8 g_ChButtons2[] = {CH('2'), CH('1'), CH('1'), CH('2')};

#ifdef PLATFORM_PSYZ
// port: the mark of PS button b (g_ChButtons order) in the button set of the
// port menu, from the atlas rows under the cells (src/pc/buttons.c). Returns
// its width with a 1 px gap, or 0 with no atlas: the stock marks then. The
// mark CLUT keeps its colours on a greyed line too (no grey CLUT swap).
static s32 MenuDrawButton(MenuContext* ctx, s32 b, s32 x, s32 y) {
    s32 k = g_ButtonSet * BUTTON_MARKS + b;
#if IS_VER_INTL
    s32 grey = D_8013784C;
#endif
    if (!LANG_MENU_FONT_ON()) {
        return 0;
    }
#if IS_VER_INTL
    D_8013784C = 0;
#endif
    MenuDrawImg(ctx, x, y - 3, 16, 11, (k & 7) * 16,
                BUTTON_MARKS_V + (k >> 3) * 11, BUTTON_CLUT, MENU_FONT_TPAGE,
                1, 0);
#if IS_VER_INTL
    D_8013784C = grey;
#endif
    return Buttons_Width(b) + 1;
}
#endif

#ifdef PLATFORM_PSYZ
// port: button b in the stock letters ("L2" is two cells); returns the width
static s32 MenuDrawStockButton(MenuContext* ctx, s32 b, s32 x, s32 y) {
    if (b == BUTTON_MARK_R3) { // g_ChButtons has the game's eight only
        MenuDrawChar(CH('R'), x, y, ctx);
        MenuDrawChar(CH('3'), x + 8, y, ctx);
        return 16;
    }
    MenuDrawChar(g_ChButtons[b], x, y, ctx);
    if (b < 4) {
        return 8;
    }
    MenuDrawChar(g_ChButtons2[b - 4], x + 8, y, ctx);
    return 16;
}
#endif

char g_ChRgb[] = {CH('R'), CH('G'), CH('B')};

void MenuJosephsCloakDraw(MenuContext* ctx) {
    s32 i;
    MenuContext* menu = &g_Menus[MENU_DG_SETTINGS];
#if REGION != REGION_JP
    s32 x_Start = 0xB0;
    s32 number_spacing = 0x28;
    s16 x_RGB = 0xF8;
#elif VERSION < VER_USPROTO
    s32 x_Start = 0x80;
    const s32 number_spacing = 0;
    s16 x_RGB = 0xA0;
#elif VERSION == VER_JP12
    s32 x_Start = 0x80;
    s32 number_spacing = 0;
    s16 x_RGB = 0xA0;
#endif

#if TARGET == TARGET_PSP
    g_ChRgb = GetLang(rgb_en, rgb_fr, rgb_sp, rgb_ge, rgb_it);
#endif
#ifdef PLATFORM_PSYZ
    // port: the rows in their own window (a gap after the longer label, then
    // R G B and the value as in stock), and the window under the rows
    {
        s32 w20 = MenuStrWidth(g_MenuStr[20]);
        s32 w21 = MenuStrWidth(g_MenuStr[21]);
        x_Start = CLOAK_DRAW_X + 6;
        x_RGB = x_Start + (w20 > w21 ? w20 : w21) + 8;
        number_spacing = x_RGB - x_Start - 72 + 40;
    }
#endif

    // 3 iterations, each iteration does Exterior and Lining for one letter
    for (i = 0; i < 3; i++) {
        s32 y = 40 + (i * 12);
        // Write "Exterior"
        MenuDrawStr(g_MenuStr[20], x_Start, y, menu);
        // Write R, G, or B
        MenuDrawChar(g_ChRgb[i], x_RGB, y, menu);
        // Write "Lining"
        MenuDrawStr(g_MenuStr[21], x_Start, y + 36, menu);
        // Write R, G, or B
        MenuDrawChar(g_ChRgb[i], x_RGB, y + 36, menu);
    }
    for (i = 0; i < 6; i++) {
        s32 y = 40 + (i * 12);
        MenuDrawInt(
            g_Settings.cloakColors[i], x_Start + number_spacing + 72, y, menu);
    }
    func_800F5E68(menu, g_MenuNavigation.cursorCloak, x_Start - 2, 38,
                  number_spacing + 88, 12, 0, 1);
#ifdef PLATFORM_PSYZ
    // added after the cursor: in one OT slot the prim added last is drawn
    // first, so the cursor is over the window
    MenuDrawPanel(MENU_DG_SETTINGS, CLOAK_DRAW_X, 32, CLOAK_WIN_W, 84);
#endif
    ApplyJosephsCloakPalette();
    func_800F6A48();
}

void MenuWindowColorsDraw(MenuContext* ctx) {
    s32 i;
#if REGION != REGION_JP
    s32 x = MENU_X(0xB0, 202);
#elif TARGET == TARGET_PSP
    s32 x = 0xBC;
#elif REGION == REGION_JP
    s32 x = 0x80;
#endif

#if TARGET == TARGET_PSP
    g_ChRgb = GetLang(rgb_en, rgb_fr, rgb_sp, rgb_ge, rgb_it);
#endif

    for (i = 0; i < 3; i++) {
        s32 y = 80 + i * 12;
        MenuDrawChar(g_ChRgb[i], x + 32, y, ctx);
        MenuDrawInt(g_Settings.windowColors[i], x + 72, y, ctx);
    }
    func_800F5E68(
        ctx, g_MenuNavigation.cursorWindowColors, x - 2, 78, 120, 12, 0, 1);
}

void SortTimeAttackEntries(void) {
    s32 i;
    s32 isLooping;
    s32 swapTime;
    s32 swapName;

    // All the uninitialised time attack timers needs to be set to a large
    // value, so their record can be beat.
    for (i = 0; i < NUM_TIMEATTACK_EVENTS; i++) {
        g_TimeAttackEntryTimes[i] =
            TimeAttackController(i, TIMEATTACK_GET_RECORD);
        if (g_TimeAttackEntryTimes[i] == 0) {
            g_TimeAttackEntryTimes[i] = 1000000;
        }
        c_strTimeAttackEntry[i] = i;
    }

    // Ensure the time attacks are sequentially ordered by their timer
    do {
        isLooping = false;
        for (i = 0; i < NUM_TIMEATTACK_EVENTS - 1; i++) {
            if (g_TimeAttackEntryTimes[i] > g_TimeAttackEntryTimes[i + 1]) {
                swapTime = g_TimeAttackEntryTimes[i];
                g_TimeAttackEntryTimes[i] = g_TimeAttackEntryTimes[i + 1];
                g_TimeAttackEntryTimes[i + 1] = swapTime;
                swapName = c_strTimeAttackEntry[i];
                c_strTimeAttackEntry[i] = c_strTimeAttackEntry[i + 1];
                c_strTimeAttackEntry[i + 1] = swapName;
                isLooping++;
            }
        }
    } while (isLooping);
}

void MenuTimeAttackDraw(MenuContext* ctx) {
    s32 i;
    s32 entryIdx;
    s32 seconds;
    s32 cursorX;
    s32 cursorY;

    for (i = 0; i < 12; i++) {
        entryIdx = g_MenuNavigation.cursorTimeAttack + i;
        cursorX = ctx->cursorX + 8;
        cursorY = ctx->cursorY + 8 + i * 12;
        MenuDrawInt(entryIdx + 1, cursorX + 8, cursorY, ctx);
        seconds = g_TimeAttackEntryTimes[entryIdx];
        if (seconds == 1000000) {
            MenuDrawStr(g_MenuStr[41], cursorX + 21, cursorY, ctx);
        } else {
#ifdef PLATFORM_PSYZ
            if (s_CompactPause) {
                Marquee_Str(g_MenuStr[53 + c_strTimeAttackEntry[entryIdx]],
                            cursorX + 21, cursorY, 200, ctx,
                            g_Timer - s_MenuOpenT);
            } else
#endif
                MenuDrawStr(g_MenuStr[53 + c_strTimeAttackEntry[entryIdx]],
                            cursorX + 21, cursorY, ctx);
#if REGION == REGION_JP
            cursorX -= 100;
#endif
            MenuDrawInt(
                seconds / 10000, cursorX + MENU_X(268, 241), cursorY, ctx);
            MenuDrawChar(CH(':'), cursorX + MENU_X(276, 249), cursorY, ctx);
            MenuDrawTime((seconds / 100) % 100, cursorX + MENU_X(292, 265),
                         cursorY, ctx, 2);
            MenuDrawChar(CH(':'), cursorX + MENU_X(300, 273), cursorY, ctx);
            MenuDrawTime(
                seconds % 100, cursorX + MENU_X(316, 289), cursorY, ctx, 2);
        }
    }
}

void MenuButtonConfigDraw(MenuContext* ctx) {
    s32 i;
    s32 x;
    s32 buttonId;

#if REGION != REGION_JP
#ifdef PLATFORM_PSYZ
    const s32 dx = ctx->cursorX - 148; // ButtonWinPlace
#else
    const s32 dx = 0;
#endif
    const s32 startX = 0xC0 + dx;
    const s32 W = MENU_X(0x54, 144);
    s32 cursorX = 0x98 + dx;
#define XVAR x
#elif TARGET == TARGET_PSP
    const s32 startX = 0xCC;
    const s32 W = MENU_X(0x54, 144);
    s32 cursorX = 0xA4;
#define XVAR x
#elif VERSION < VER_USPROTO
    const s32 startX = 0x80;
    const s32 W = 0x28;
    s32 cursorX = 0x80;
#define XVAR cursorX
#elif VERSION == VER_JP12
    const s32 startX = 0x80;
    const s32 W = MENU_X(0x54, 144);
    s32 cursorX = 0x80;
#define XVAR x
#endif

#ifdef PLATFORM_PSYZ
    // port: the last row is the button held for easy spells
    for (i = 0, x = startX; i <= BUTTON_ROWS; i++) {
        const bool easy = i == BUTTON_ROWS;
        MenuDrawStr(easy     ? EasySpellsLabel()
                    : i == 7 ? PocketLabel()
                             : g_MenuStr[i + 22],
                    cursorX, 0x30 + i * 16, ctx);
        buttonId = s_Btn.cfg[easy ? g_EasyButton & 7 : i];
        if (buttonId < 0) { // empty
            continue;
        }
        // one column: the marks do not move left and right
        const s32 column = 7 * 12;
        s32 markX = MENU_X(XVAR + 0x30 + column, ctx->cursorX + 132);
        if (easy) { // es in 4:3: the label reaches the column
            markX = MAX(markX, cursorX + MenuStrWidth(EasySpellsLabel()) + 4);
        }
        if (MenuDrawButton(ctx, buttonId, markX, 0x30 + i * 16)) {
            continue;
        }
#define BUTTON_COLUMN column
#else
    for (i = 0, x = startX; i < BUTTON_ROWS; i++) {
        MenuDrawStr(g_MenuStr[i + 22], cursorX, 0x30 + i * 16, ctx);
        buttonId = g_Settings.buttonConfig[i];
#define BUTTON_COLUMN (buttonId * 12)
#endif
        MenuDrawChar(g_ChButtons[buttonId],
                     MENU_X(XVAR + 0x30 + BUTTON_COLUMN, ctx->cursorX + 132),
                     0x30 + i * 16, ctx);
        if (buttonId >= 4) {
            MenuDrawChar(
                g_ChButtons2[buttonId - 4],
                MENU_X((XVAR + 8) + 0x30 + BUTTON_COLUMN, ctx->cursorX + 138),
                0x30 + i * 16, ctx);
#if TARGET == TARGET_PSP
            MenuDrawChar(
                g_ChButtons3[buttonId - 4],
                (XVAR + 16) + 0x30 + BUTTON_COLUMN, 0x30 + i * 16, ctx);
#endif
        }
    }
#undef BUTTON_COLUMN

#ifdef PLATFORM_PSYZ
    // the easy spells label is longer than the bar of the buttons
    const s32 barW = g_MenuNavigation.cursorButtons == BUTTON_ROWS
                         ? MAX(W, MenuStrWidth(EasySpellsLabel()) + 4)
                         : W;
    func_800F5E68(
        ctx, g_MenuNavigation.cursorButtons, cursorX - 2, 46, barW, 12, 4, 1);
#else
    func_800F5E68(
        ctx, g_MenuNavigation.cursorButtons, cursorX - 2, 46, W, 12, 4, 1);
#endif
}

void MenuReverseCloakDraw(MenuContext* ctx) {
#ifdef PLATFORM_PSYZ
    // port: the popup at the cloak colour window x (it covered the end of the
    // first uk label), and the bar and the popup as wide as the longer label
    const int StrX = CLOAK_DRAW_X + 4;
    s32 ImgW = MenuStrWidth(g_MenuStr[30]);
    ImgW = MenuStrWidth(g_MenuStr[31]) > ImgW ? MenuStrWidth(g_MenuStr[31])
                                               : ImgW;
    ImgW = ImgW + 4 > 64 ? ImgW + 4 : 64;
    ctx->cursorW = ImgW + 6; // the window, from x StrX - 4
#elif REGION != REGION_JP
    const int StrX = 176;
    const int ImgW = 64;
#elif TARGET == TARGET_PSP
    const int StrX = 188;
    const int ImgW = 88;
#elif REGION == REGION_JP
    const int StrX = 128;
    const int ImgW = 40;
#endif

    MenuDrawStr(g_MenuStr[30], StrX, 48, ctx);
    MenuDrawStr(g_MenuStr[31], StrX, 64, ctx);
    func_800F5E68(
        ctx, g_Settings.isCloakLiningReversed, StrX - 2, 46, ImgW, 12, 4, 1);
}

void MenuSoundConfigDraw(MenuContext* ctx) {
#if REGION != REGION_JP
    const s32 ImgW = 53;
#else
    const s32 ImgW = 37;
#endif
    s32 cursorX = ctx->cursorX;
    s32 cursorY = ctx->cursorY;

#if TARGET == TARGET_PSP
    return;
#endif

    MenuDrawStr(g_MenuStr[33], cursorX + 4, cursorY + 4, ctx);
    MenuDrawStr(g_MenuStr[34], cursorX + 4, cursorY + 20, ctx);
    func_800F5E68(
        ctx, g_Settings.isSoundMono, cursorX + 2, cursorY + 2, ImgW, 12, 4, 1);
}

#if TARGET == TARGET_PSP
void func_psp_090ED9E0(MenuContext* ctx) {
    s32 cursorX = ctx->cursorX;
    s32 cursorY = ctx->cursorY;
    MenuDrawStr(D_800A2D68[30], cursorX + 8, cursorY + 2, ctx);
    MenuDrawStr(D_800A2D68[31], cursorX + 8, cursorY + 18, ctx);
    func_800F5E68(ctx, D_psp_091CDD40, cursorX + 2, cursorY, 0x3D, 0x10, 0, 1);
}

void func_psp_090EDA78(MenuContext* ctx) {
    s32 cursorX = ctx->cursorX;
    s32 cursorY = ctx->cursorY;
    func_800F66BC(D_800A2D68[27], cursorX + 12, cursorY + 4, ctx, 1);
    if (D_8006C378 != -1) {
        D_8013784C = 0;
    } else {
        D_8013784C = 1;
    }
    func_800F66BC(
        D_800A2D68[28], cursorX + 12, cursorY + 20, ctx, D_8006C378 != -1);
    D_8013784C = 0;
    func_800F66BC(D_800A2D68[29], cursorX + 12, cursorY + 36, ctx, 1);
    func_800F5E68(ctx, g_MenuNavigation.cursorMain, cursorX + 2, cursorY, 0x58,
                  0x10, 0, 1);
}
#endif

char StatChangeArrow(u16 arg0, u16 arg1) {
    if (arg0 == arg1) {
        return 0xE4; // Right arrow
    } else if (arg0 < arg1) {
        return 0xE3; // Right-Up arrow
    } else {
        return 0xE5; // Right-Down arrow
    }
}

// port: the arrow and the new value of a stat change, blue up, red down
#define STAT_CHANGE_TINT(cur, new)                                             \
    MENU_TINT((u16)(cur) < (u16)(new)   ? TINT_BONUS_UP                       \
              : (u16)(cur) > (u16)(new) ? TINT_BONUS_DOWN                     \
                                        : 0)

void func_800F7244(void) {
    s32 i;

    g_NewAttackRightHand = g_Status.attackHands[0];
    g_NewAttackLeftHand = g_Status.attackHands[1];
    g_NewDefenseEquip = g_Status.defenseEquip;

    for (i = 0; i < 4; i++) {
        g_NewPlayerStatsTotal[i] = SHOWN_BASE(i) + SHOWN_BONUS(i);
    }
}

void MenuStatChangesDraw(void) {
    s32 xcoord;
    s32 ycoord;
    s32 i;
    MenuContext* ctx;
    char arrow;

    if (!g_Menus[MENU_DG_EQUIP_SELECTOR].unk1C && D_80137948) {
        ctx = &g_Menus[MENU_DG_EQUIP_OVERVIEW];
        // Print the destination value for the square attack item
        STAT_CHANGE_TINT(g_Status.attackHands[0], g_NewAttackRightHand);
        MenuDrawInt(g_NewAttackRightHand, MENU_X(0x154, 338), 0x50, ctx);
        // Show arrow icon for increasing, decreasing, or staying the same
        arrow = StatChangeArrow(g_Status.attackHands[0], g_NewAttackRightHand);
        MenuDrawChar(arrow, MENU_X(0x13C, 321), 0x50, ctx);

        // Same but for the circle attack item
        STAT_CHANGE_TINT(g_Status.attackHands[1], g_NewAttackLeftHand);
        MenuDrawInt(g_NewAttackLeftHand, MENU_X(0x154, 338), 0x5A, ctx);
        arrow = StatChangeArrow(g_Status.attackHands[1], g_NewAttackLeftHand);
        MenuDrawChar(arrow, MENU_X(0x13C, 321), 0x5A, ctx);
        // And repeat for defense.
        STAT_CHANGE_TINT(g_Status.defenseEquip, g_NewDefenseEquip);
        MenuDrawInt(g_NewDefenseEquip, MENU_X(0x154, 338), 0x6A, ctx);
        arrow = StatChangeArrow(g_Status.defenseEquip, g_NewDefenseEquip);
        MenuDrawChar(arrow, MENU_X(0x13C, 321), 0x6A, ctx);
        MENU_TINT(0);

        // Iterate through the 4 stats (STR CON INT LCK) doing the same.
        xcoord = MENU_X(0x108, 248);
        for (i = 0; i < 4; i++) {
            ycoord = 0x22 + i * 10;
            // Name of the stat
#ifdef PLATFORM_PSYZ
            const char* stat = MENU_X(g_MenuStr[i + 1], CompactStat(i + 2));
            MenuDrawStr(stat, xcoord, ycoord, ctx);
#else
            MenuDrawStr(g_MenuStr[i + 1], xcoord, ycoord, ctx);
#endif
            // Current value for the stat
            MenuDrawInt(SHOWN_BASE(i) + SHOWN_BONUS(i),
                        xcoord + MENU_X(0x2C, 43), ycoord, ctx);
            // Indication of change
            arrow = StatChangeArrow(
                SHOWN_BASE(i) + SHOWN_BONUS(i), g_NewPlayerStatsTotal[i]);
            STAT_CHANGE_TINT(
                SHOWN_BASE(i) + SHOWN_BONUS(i), g_NewPlayerStatsTotal[i]);
            MenuDrawChar(arrow, xcoord + MENU_X(0x34, 53), ycoord, ctx);
            // Final value for the stat
            MenuDrawInt(g_NewPlayerStatsTotal[i], xcoord + MENU_X(0x4C, 90),
                        ycoord, ctx);
            MENU_TINT(0);
        }
    }
}

#ifdef PLATFORM_PSYZ
// uk: РІВЕНЬ is a cell longer than LEVEL, so in the familiar list the level
// number after it goes half of this right (the next column starts close by)
#define LEVEL_NUM_DX (g_Lang ? 8 : 0)

void MenuDrawLine(s32 x0, s32 y0, s32 x1, s32 y1, s32 isColorStatic);

// a white box of the status page, w x h from x, y, drawn as a window border
static void MenuDrawFrame(s32 x, s32 y, s32 w, s32 h) {
    MenuDrawLine(x, y, x + w - 1, y, MENU_DG_BG + 1);
    MenuDrawLine(x, y + h - 1, x + w - 1, y + h - 1, MENU_DG_BG + 1);
    MenuDrawLine(x, y, x, y + h - 1, MENU_DG_BG + 1);
    MenuDrawLine(x + w - 1, y, x + w - 1, y + h - 1, MENU_DG_BG + 1);
}

// The px width of a menu cell string, as MenuDrawStr draws it: 0xFF 0x00
// ends it, 0xFF and a cell is a mark over the cell before it
static s32 MenuStrWidth(const char* s) {
    s32 w = 0;
    u8 ch;
    while (true) {
        ch = *s++;
        if (ch == 0xFF) {
            ch = *s++;
            if (ch == 0) {
                break;
            }
            if (ch != 0xFF) {
                continue;
            }
        }
        w += 8;
    }
    return w;
}

// The status page of the port in the layout of Aria of Sorrow (the owner's
// choice, 2026-11-16), in the BG window x 0..383 y 20..226. Coordinates are
// the cell tops (MenuDrawStr draws a cell 3 rows above its y, so y = top + 3);
// a value "ends at" x when its last cell ends there (MenuDrawInt: x - 8).
// Every box has the same gap above its first row and under its last one.
//   name (10,20); portrait frame (9,31)-(72,126); level (10,131), its
//     number ending at 76 (uk РІВЕНЬ ends at 58)
//   right panel (78,20)-(376,140), labels at 82 so a 12-cell word
//     (Constitution, Витривалість) ends a cell before a base of two digits
//     with a bonus: rows 26/38/50 HP MP hearts (values end at
//     226; bars 238..370), status; dots 65; rows 71..107 STR CON INT LCK
//     (end 226), attack (two hands), defense (end 370); dots 120; row 124
//     exp, next
//   main list (7,146)-(96,222), rows of 14 (g_MenuInit, func_800F8754)
//   records (102,146)-(376,192): rows 151/164/177, two columns
//   description (102,198)-(376,222): the line of the selected list item
#define ST_RGB_HP TINT_HP    // the HP label and bar
#define ST_RGB_MP 0x5070FF   // the MP label and bar
#define ST_RGB_GOLD TINT_GOLD // the Gold label
#define ST_RGB_DOTS 0x3C3C50 // the dotted lines
#define ST_Y(top) ((top) + 3)

// The port's own words of the status page: 0..5 ATT DEF STR CON INT LCK in
// full, 6 Map, 7..11 the line of each main list item. uk: PORT 0..11 from
// the pack; en: menu cells, made once from ASCII.
const char* PortWord(int i) {
    static const char* const en[] = {
        "Attack",
        "Defense",
        "Strength",
        "Constitution",
        "Intelligence",
        "Luck",
        "Map",
        "Set weapons, armor, accessories.",
        "Spells and their button inputs.",
        "Turn relics on or off.",
        "Buttons, cloak, windows, sound.",
        "Familiar levels and experience.",
    };
    static char cells[LEN(en)][34];
    const char* ua = Lang_Port(i);
    s32 j;

    if (ua) {
        return ua;
    }
    if (!cells[i][0]) {
        for (j = 0; en[i][j]; j++) {
            cells[i][j] = CH(en[i][j]);
        }
        cells[i][j] = 0xFF;
    }
    return cells[i];
}

// a word of the bestiary: the port's word id under uk and es, else en as cells
static const char* BestWord(int id, const char* en) {
    static char bufs[4][48];
    static int k;
    const char* word = id ? Lang_Port(id) : NULL;
    char* cells;
    s32 i;

    if (word) {
        return word;
    }
    cells = bufs[k++ & 3];
    for (i = 0; en[i] && i < 46; i++) {
        cells[i] = CH(en[i]);
    }
    cells[i] = 0xFF;
    cells[i + 1] = 0;
    return cells;
}

// A g_MenuStr word of the status page in sentence case (Level, Gold, Poison).
// uk: PORT 100 + row, which sotn_lang.py makes from the pack; en: the stock
// cells once, the first letter A..Z and the rest a..z.
static const char* CompactStat(int i) {
    static const char* const en[] = {
        _S("ATK"), _S("DEF"), _S("STR"), _S("CON"),
        _S("INT"), _S("LCK"), _S("LVL"), _S("EXP"),
    };
    const char* uk = Lang_Port(470 + i);
    return uk ? uk : en[i];
}

static const char* Label(int row) {
    static char cells[48][16];
    const u8* s = (const u8*)g_MenuStr[row];
    const char* ua = Lang_Port(100 + row);
    s32 j, c;

    if (ua) {
        return ua;
    }
    if (!cells[row][0]) {
        for (j = 0; s[j] != 0xFF && j < 15; j++) {
            c = s[j];
            if (j && c >= CH('A') && c <= CH('Z')) {
                c += CH('a') - CH('A');
            } else if (!j && c >= CH('a') && c <= CH('z')) {
                c -= CH('a') - CH('A');
            }
            cells[row][j] = c;
        }
        cells[row][j] = 0xFF;
    }
    return cells[row];
}

// rgb times k / 256 per channel
static u32 RgbScale(u32 rgb, s32 k) {
    return ((rgb >> 16 & 0xFF) * k / 256) << 16 |
           ((rgb >> 8 & 0xFF) * k / 256) << 8 | (rgb & 0xFF) * k / 256;
}

// A bar at x, y (133 x 7 with its frame): the part cur / max filled, dark
// to bright, the rest dark
static void MenuDrawBar(MenuContext* ctx, s32 x, s32 y, s32 cur, s32 max,
                        u32 rgb) {
    const s32 w = MENU_X(131, 107);
    s32 f = max > 0 ? w * cur / max : 0;

    f = cur > 0 && f < 1 ? 1 : f > w ? w : f;
    MenuDrawFrame(x, y, w + 2, 7);
    MenuDrawQuad(ctx, x + 1, y + 1, x + 1 + f, y + 1, x + 1, y + 6, x + 1 + f,
                 y + 6, RgbScale(rgb, 154), RgbScale(rgb, 154 + 102 * f / w));
    MenuDrawRect(ctx, x + 1 + f, y + 1, w - f, 5, 20, 20, 30);
}

// The dotted line from x0 to x1 at y: the dot row of the atlas (lang.c),
// 128 texels a sprite; a dim line when the atlas is off
static void MenuDrawDots(MenuContext* ctx, s32 x0, s32 x1, s32 y) {
    s32 w;

    if (!LANG_MENU_FONT_ON()) {
        MenuDrawRect(ctx, x0, y, x1 - x0 + 1, 1, 60, 60, 80);
        return;
    }
    MENU_TINT(ST_RGB_DOTS);
    for (; x0 <= x1; x0 += w) {
        w = x1 - x0 + 1 < 128 ? x1 - x0 + 1 : 128;
        MenuDrawImg(ctx, x0, y, w, 1, 0, MENU_DOTS_V, 0x196, MENU_FONT_TPAGE,
                    1, 0);
    }
    MENU_TINT(0);
}

// value / max at y: the value ends at 186, the '/' at 194, max at 226
static void MenuDrawPair(MenuContext* ctx, s32 v, s32 max, s32 y) {
    MenuDrawInt(v, MENU_X(178, 181), y, ctx);
    MenuDrawChar(CH('/'), MENU_X(186, 190), y, ctx);
    MenuDrawInt(max, MENU_X(218, 222), y, ctx);
}

static void MenuDrawStatusPage(MenuContext* ctx) {
    s32 buttonCFG;
    s32 x, y, i, h, v;

    // the portrait, 62 x 94 of the stock 64 x 96, in its frame
    MenuDrawSprite(
        ctx, MENU_X(10, 38), 32, 62, 63, 1, 0x81, 0x150, 0x9C, 1, 0, 0);
    MenuDrawSprite(
        ctx, MENU_X(10, 38), 95, 62, 31, 1, 0xC0, 0x150, 0x9C, 0, 0, 1);
    if (ctx->unk1C == 0) {
        MenuDrawFrame(MENU_X(9, 37), 31, 64, 96);
        MenuDrawFrame(MENU_X(78, 104), 20, MENU_X(299, 244), 121);
        MenuDrawFrame(MENU_X(102, 129), 146, MENU_X(275, 219), 47);
        MenuDrawFrame(MENU_X(102, 129), 198, MENU_X(275, 219), 25);
    }
    MenuDrawStr(g_MenuStr[IsAlucart() ? 42 : 0], MENU_X(10, 38), ST_Y(20), ctx);
    MenuDrawStr(Label(8), MENU_X(10, 38), ST_Y(131), ctx);
    MenuDrawInt(g_Status.level, MENU_X(68, 96), ST_Y(131), ctx);

    // HP, MP (labels in the colour of their bars), hearts; the bars; the
    // status word in the colour of the state
    MENU_TINT(ST_RGB_HP);
    MenuDrawStr(g_MenuStr[12], MENU_X(82, 108), ST_Y(26), ctx);
    MENU_TINT(ST_RGB_MP);
    MenuDrawStr(g_MenuStr[13], MENU_X(82, 108), ST_Y(38), ctx);
    MENU_TINT(0);
    MenuDrawStr(Label(14), MENU_X(82, 108), ST_Y(50), ctx);
    MenuDrawPair(ctx, g_Status.hp, g_Status.hpMax, ST_Y(26));
    MenuDrawPair(ctx, g_Status.mp, g_Status.mpMax, ST_Y(38));
    MenuDrawPair(ctx, g_Status.hearts, g_Status.heartsMax, ST_Y(50));
    MenuDrawBar(
        ctx, MENU_X(238, 235), 28, g_Status.hp, g_Status.hpMax, ST_RGB_HP);
    MenuDrawBar(
        ctx, MENU_X(238, 235), 40, g_Status.mp, g_Status.mpMax, ST_RGB_MP);
    MenuDrawStr(Label(15), MENU_X(238, 235), ST_Y(50), ctx);
    i = 37;
    if (g_Player.status & PLAYER_STATUS_CURSE) {
        i = 40;
    }
    if (g_Player.status & PLAYER_STATUS_POISON) {
        i = 38;
    }
    if (g_Player.status & PLAYER_STATUS_STONE) {
        i = 39;
    }
    if (IsAlucart()) {
        i = 45;
    }
    MENU_TINT(i == 38 ? 0x30FF30 : i == 40 ? 0x7020FF : i == 39 ? 0x606060 : 0);
    MenuDrawStr(
        Label(i), MENU_X(370, 344) - MenuStrWidth(Label(i)), ST_Y(50), ctx);
    MENU_TINT(0);
    MenuDrawDots(ctx, MENU_X(82, 108), MENU_X(372, 343), 65);

    // STR..LCK: the base, then the bonus as an arrow and a number (red up,
    // blue down) ending at 226; with no bonus the base ends there
    for (i = 0, y = ST_Y(71); i < 4; i++, y += 12) {
        MenuDrawStr(MENU_X(PortWord(i + 2), CompactStat(i + 2)),
                    MENU_X(82, 108), y, ctx);
        v = SHOWN_BONUS(i);
        MenuDrawInt(
            SHOWN_BASE(i), v ? MENU_X(194, 170) : MENU_X(218, 206), y, ctx);
        if (v != 0) {
            MENU_TINT(v > 0 ? TINT_BONUS_UP : TINT_BONUS_DOWN);
            MenuDrawChar(STAT_SIGN(v > 0), MENU_X(201, 179), y, ctx);
            MenuDrawInt(v > 0 ? v : -v, MENU_X(218, 206), y, ctx);
            MENU_TINT(0);
        }
    }
    // Attack: each hand's button mark (the set of the port menu, the live
    // mapping) ending at 338 and its attack ending at 370; Defense
    MenuDrawStr(
        MENU_X(PortWord(0), CompactStat(0)), MENU_X(238, 219), ST_Y(71), ctx);
    for (h = 0; h < 2; h++) {
        y = ST_Y(71) + h * 12;
        buttonCFG = g_Settings.buttonConfig[h];
        if (MenuDrawButton(ctx, buttonCFG,
                           MENU_X(338, 309) - Buttons_Width(buttonCFG), y)) {
        } else if (buttonCFG < 4) {
            MenuDrawChar(g_ChButtons[buttonCFG], MENU_X(330, 301), y, ctx);
        } else {
            MenuDrawChar(g_ChButtons[buttonCFG], MENU_X(322, 293), y, ctx);
            MenuDrawChar(g_ChButtons2[buttonCFG - 4], MENU_X(330, 301), y, ctx);
        }
        MenuDrawInt(g_Status.attackHands[h], MENU_X(362, 335), y, ctx);
    }
    MenuDrawStr(
        MENU_X(PortWord(1), CompactStat(1)), MENU_X(238, 219), ST_Y(95), ctx);
    MenuDrawInt(g_Status.defenseEquip, MENU_X(362, 335), ST_Y(95), ctx);
    MenuDrawDots(ctx, MENU_X(82, 108), MENU_X(372, 343), 120);
    MenuDrawStr(Label(5), MENU_X(82, 108), ST_Y(124), ctx);
    MenuDrawInt(g_Status.exp, MENU_X(218, 206), ST_Y(124), ctx);
    MENU_TINT(TINT_NEXT);
    MenuDrawStr(Label(6), MENU_X(238, 219), ST_Y(124), ctx);
    MENU_TINT(0);
    MenuDrawInt(
        g_Status.level != 99 ? g_ExpNext[g_Status.level + 1] - g_Status.exp : 0,
        MENU_X(362, 335), ST_Y(124), ctx);

    // the records: Gold, Kills, Rooms ending at 232; Time (h:mm:ss), the map
    // (rooms of 942, as the save screen: 200.6% at most), relics found
    MENU_TINT(ST_RGB_GOLD);
    MenuDrawStr(Label(7), MENU_X(110, 132), ST_Y(151), ctx);
    MENU_TINT(0);
    MenuDrawInt(g_Status.gold, MENU_X(224, 223), ST_Y(151), ctx);
    MenuDrawStr(Label(11), MENU_X(110, 132), ST_Y(164), ctx);
    MenuDrawInt(g_Status.killCount, MENU_X(224, 223), ST_Y(164), ctx);
    MenuDrawStr(Label(10), MENU_X(110, 132), ST_Y(177), ctx);
    MenuDrawInt(g_RoomCount, MENU_X(224, 223), ST_Y(177), ctx);
    y = ST_Y(151);
    MenuDrawStr(Label(9), MENU_X(246, 232), y, ctx);
    MenuDrawInt(g_Status.timerHours, MENU_X(312, 290), y, ctx);
    MenuDrawChar(CH(':'), MENU_X(320, 298), y, ctx);
    MenuDrawTime(g_Status.timerMinutes, MENU_X(336, 314), y, ctx, 2);
    MenuDrawChar(CH(':'), MENU_X(344, 322), y, ctx);
    MenuDrawTime(g_Status.timerSeconds, MENU_X(360, 338), y, ctx, 2);
    y = ST_Y(164);
    v = g_RoomCount * 1000 / 942;
    MenuDrawStr(PortWord(6), MENU_X(246, 232), y, ctx);
    MenuDrawInt(v / 10, MENU_X(336, 314), y, ctx);
    MenuDrawChar(CH('.'), MENU_X(344, 322), y, ctx);
    MenuDrawInt(v % 10, MENU_X(352, 330), y, ctx);
    MenuDrawChar(CH('%'), MENU_X(360, 338), y, ctx);
    y = ST_Y(177);
    for (i = 0, v = 0; i < NUM_RELICS; i++) {
#if SKIP_JP_RELICS
        if (JP_RELICS_HIDDEN && (i == RELIC_JP_0 || i == RELIC_JP_1)) {
            continue;
        }
#endif
        v += (g_Status.relics[i] & RELIC_FLAG_FOUND) != 0;
    }
    MenuDrawStr(g_MenuStr[94], MENU_X(246, 232), y, ctx);
    MenuDrawInt(v, MENU_X(336, 314), y, ctx);
    MenuDrawChar(CH('/'), MENU_X(344, 322), y, ctx);
    MenuDrawInt(NUM_AVAIL_RELICS, MENU_X(360, 338), y, ctx);

    // the line of the selected main list item
    const s32 action = MainAction(g_MenuNavigation.cursorMain);
    const char* description =
        action == 5 ? BestWord(P_BESTIARY_DESC,
                               "Monsters and their weaknesses.")
                    : PortWord(7 + action);
    if (s_CompactPause && MenuStrWidth(description) > 208) {
        char first[28];
        const s32 lineCells = sizeof(first) - 2;
        s32 split = lineCells;
        while (split > 0 && description[split] != 0) {
            split--;
        }
        if (split == 0) {
            split = lineCells;
        }
        memcpy(first, description, split);
        first[split] = (char)0xFF;
        first[split + 1] = 0;
        MenuDrawStr(first, 133, ST_Y(200), ctx);
        MenuDrawStr(description + split + (description[split] == 0), 133,
                    ST_Y(211), ctx);
    } else {
        MenuDrawStr(description, MENU_X(110, 133), ST_Y(205), ctx);
    }
}
#else
#define LEVEL_NUM_DX 0
#endif

void MenuDrawStats(s32 menuDialogue) {
    MenuContext* ctx;
    s32 buttonCFG;
    s32 x, y;
    s32 i;
    s32 phi_a0_5;

    ctx = &g_Menus[menuDialogue];
    make_all();
#ifdef PLATFORM_PSYZ
    if (menuDialogue == MENU_DG_BG) {
        MenuDrawStatusPage(ctx);
        return;
    }
#endif
    if (menuDialogue == MENU_DG_BG) {
        MenuDrawAlucardPortrait(ctx);
        if (IsAlucart()) {
            MenuDrawStr(g_MenuStr[42], 128, 40, ctx);
        } else {
            MenuDrawStr(g_MenuStr[0], 128, 40, ctx);
        }
        MenuDrawStr(g_MenuStr[12], 96, 56, ctx);
        MenuDrawInt(g_Status.hp, 168, 56, ctx);
        MenuDrawChar(CH('/'), 176, 56, ctx);
        MenuDrawInt(g_Status.hpMax, 208, 56, ctx);
        MenuDrawStr(g_MenuStr[13], 96, 68, ctx);
        MenuDrawInt(g_Status.mp, 168, 68, ctx);
        MenuDrawChar(CH('/'), 176, 68, ctx);
        MenuDrawInt(g_Status.mpMax, 208, 68, ctx);
        MenuDrawStr(g_MenuStr[14], 96, 80, ctx);
        MenuDrawInt(g_Status.hearts, 168, 80, ctx);
        MenuDrawChar(CH('/'), 176, 80, ctx);
        MenuDrawInt(g_Status.heartsMax, 208, 80, ctx);
        MenuDrawStr(g_MenuStr[5], 32, 176, ctx);
        MenuDrawInt(g_Status.exp, 144, 176, ctx);
        MenuDrawStr(g_MenuStr[6], 32, 188, ctx);
        MenuDrawInt(g_Status.level != 99
                        ? g_ExpNext[g_Status.level + 1] - g_Status.exp
                        : 0,
                    144, 188, ctx);
        MenuDrawStr(g_MenuStr[7], 32, 200, ctx);
        MenuDrawInt(g_Status.gold, 144, 200, ctx);
        MenuDrawStr(g_MenuStr[8], 248, 40, ctx);
        MenuDrawInt(g_Status.level, 304 + LEVEL_NUM_DX, 40, ctx);
        MenuDrawStr(g_MenuStr[15], 248, 56, ctx);
        i = 37;
        if (g_Player.status & PLAYER_STATUS_CURSE) {
            i = 40;
        }
        if (g_Player.status & PLAYER_STATUS_POISON) {
            i = 38;
        }
        if (g_Player.status & PLAYER_STATUS_STONE) {
            i = 39;
        }
        if (IsAlucart()) {
            i = 45;
        }
        MenuDrawStr(g_MenuStr[i], 260, 68, ctx);

#if TARGET == TARGET_PSP
        x = 252;
#else
        x = 240;
#endif
        MenuDrawStr(g_MenuStr[10], x, 150, ctx);
        MenuDrawInt(g_RoomCount, x + 88, 150, ctx);
        MenuDrawStr(g_MenuStr[11], x, 164, ctx);
        MenuDrawInt(g_Status.killCount, x + 88, 164, ctx);

#if TARGET == TARGET_PSP
        x = 244;
#else
        x = 208;
#endif
        MenuDrawStr(g_MenuStr[9], x, 192, ctx);
        MenuDrawInt(g_Status.timerHours, x + 56, 192, ctx);
        MenuDrawChar(CH(':'), x + 64, 192, ctx);
        MenuDrawTime(g_Status.timerMinutes, x + 80, 192, ctx, 2);
        MenuDrawChar(CH(':'), x + 88, 192, ctx);
        MenuDrawTime(g_Status.timerSeconds, x + 104, 192, ctx, 2);
    }

    if (ctx == &g_Menus[MENU_DG_BG]) {
        x = 248;
        y = 88;
    } else {
        x = MENU_X(232, 230);
        y = 80;
    }
#ifdef PLATFORM_PSYZ
    if (s_CompactPause) {
        MenuDrawStr(CompactStat(0), x, y, ctx);
    } else
#endif
        func_800F66BC(D_800A2D68[0], x, y, ctx, 1);

    buttonCFG = g_Settings.buttonConfig[0];
#ifdef PLATFORM_PSYZ
    // port: the marks end where the stock marks end, a row apart (11 high)
    if (MenuDrawButton(
            ctx, buttonCFG, x + 56 - Buttons_Width(buttonCFG), y - 1)) {
    } else
#endif
    if (buttonCFG < 4) {
        MenuDrawChar(g_ChButtons[buttonCFG], x + 44, y, ctx);
    } else {
        MenuDrawChar(g_ChButtons[buttonCFG], x + 40, y, ctx);
        MenuDrawChar(g_ChButtons2[buttonCFG - 4], x + 48, y, ctx);
    }
    MenuDrawInt(g_Status.attackHands[0], x + MENU_X(76, 68), y, ctx);

    buttonCFG = g_Settings.buttonConfig[1];
#ifdef PLATFORM_PSYZ
    if (MenuDrawButton(
            ctx, buttonCFG, x + 56 - Buttons_Width(buttonCFG), y + 11)) {
    } else
#endif
    if (buttonCFG < 4) {
        MenuDrawChar(g_ChButtons[buttonCFG], x + 44, y + 10, ctx);
    } else {
        MenuDrawChar(g_ChButtons[buttonCFG], x + 40, y + 10, ctx);
        MenuDrawChar(g_ChButtons2[buttonCFG - 4], x + 48, y + 10, ctx);
    }

    MenuDrawInt(g_Status.attackHands[1], x + MENU_X(76, 68), y + 10, ctx);
#ifdef PLATFORM_PSYZ
    if (s_CompactPause) {
        MenuDrawStr(CompactStat(1), x, y + 26, ctx);
    } else
#endif
        func_800F66BC(D_800A2D68[1], x, y + 20, ctx, 1);
    MenuDrawInt(g_Status.defenseEquip, x + MENU_X(76, 68), y + 26, ctx);
    if (ctx == &g_Menus[MENU_DG_BG]) {
        x = 32;
        y = 120;
    } else {
#if REGION != REGION_JP
#ifdef PLATFORM_PSYZ
        if (IS_QUICK_SLOT()) {
            MenuDrawStr(PocketLabel(), MENU_X(8, 40), 40, ctx);
        } else
#endif
            MenuDrawStr(g_MenuStr[g_MenuNavigation.cursorEquip + 85],
                        MENU_X(8, 40), 40, ctx);
#elif TARGET == TARGET_PSP
        func_800F66BC(
            D_800A2D68[g_MenuNavigation.cursorEquip + 0x12], 15, 40, ctx, true);
#elif REGION == REGION_JP
        func_800F66BC(
            D_800A2D68[g_MenuNavigation.cursorEquip + 0x12], 24, 40, ctx, true);
#endif
        x = MENU_X(12, 40);
        y = 70;
    }

    for (i = 0; i < 4; i++) {
#ifdef PLATFORM_PSYZ
        MenuDrawStr(
            MENU_X(g_MenuStr[i + 1], CompactStat(i + 2)), x, y + i * 12, ctx);
#else
        MenuDrawStr(g_MenuStr[i + 1], x, y + i * 12, ctx);
#endif
        MenuDrawInt(SHOWN_BASE(i), x + 44, y + i * 12, ctx);
        if (SHOWN_BONUS(i) != 0) {
            // port: the bonus is an arrow and a number, blue up, red down
            if (g_Status.statsEquip[i] > 0) {
                MENU_TINT(TINT_BONUS_UP);
                MenuDrawChar(STAT_SIGN(1), x + STAT_SIGN_DX, y + i * 12, ctx);
                phi_a0_5 = g_Status.statsEquip[i];
            } else {
                MENU_TINT(TINT_BONUS_DOWN);
                MenuDrawChar(STAT_SIGN(0), x + STAT_SIGN_DX, y + i * 12, ctx);
                phi_a0_5 = -g_Status.statsEquip[i];
            }
            MenuDrawInt(phi_a0_5, x + 68, y + i * 12, ctx);
            MENU_TINT(0);
        }
    }
}

#ifdef PLATFORM_PSYZ
// port: the spell rows: with easy spells also what they cast before you learn
// it. Filled when the page opens
static u8 s_Spells[NUM_SPELLS];
static int s_SpellsMode; // easy_spells at the last fill
#define SPELL_AT(i) s_Spells[i]

// port: one list in two parts, the known spells and three special moves that
// need no unlock, plus the High Jump of easy spells with the Gravity Boots.
// cursorSpells counts the rows you can pick: the spells, then
// the moves. The heading of the moves is a list line that the cursor skips.
#define SPELL_MOVES 3
#define SPELL_VIEW 8 // lines of 16 px that the window shows

static bool SpellJumpRow(void) {
    return g_EasySpells && g_PlayableCharacter == PLAYER_ALUCARD &&
           (g_Status.relics[RELIC_GRAVITY_BOOTS] & RELIC_FLAG_ACTIVE);
}

static int MenuSpellCount(void) {
    return D_801375DC + SPELL_MOVES + SpellJumpRow();
}

static int SpellLine(int row) {
    return row + (D_801375DC && row >= D_801375DC);
}

// from the cursor only: nothing to keep or save
static int SpellScroll(void) {
    int top = SpellLine(g_MenuNavigation.cursorSpells) - (SPELL_VIEW - 1);
    return top > 0 ? top : 0;
}

static void FillSpellList(void) {
    s_SpellsMode = g_EasySpells;
    D_801375DC = SimpleSpells_List(s_Spells);
    if (g_MenuNavigation.cursorSpells >= MenuSpellCount()) {
        g_MenuNavigation.cursorSpells = MenuSpellCount() - 1;
    }
}

// port: a Shift-JIS spell name in the menu cells
static void MenuDrawSjisName(const char* sjis, s32 x, s32 y, MenuContext* ctx) {
    char cells[SPELL_NAME_CELLS + 2];
    Lang_SjisName(sjis, cells);
    MenuDrawStr(cells, x, y, ctx);
}

// the port word, else the English cells
static const char* SpellWord(int word, const char* en) {
    const char* t = Lang_Port(word);
    return t ? t : en;
}

static void MenuDrawCentered(const char* str, s32 y, MenuContext* ctx) {
    s32 n = 0;
    while ((u8)str[n] != 0xFF) {
        n++;
    }
    MenuDrawStr(str, MENU_X(180, 192) - n * 4, y, ctx);
}

// the marks of the two attack buttons with sep between them
static void MenuDrawAttacks(MenuContext* ctx, int x, int y, int sep) {
    for (int hand = 0; hand < 2; hand++) {
        s32 b = g_Settings.buttonConfig[hand];
        s32 width = MenuDrawButton(ctx, b, x, y);
        if (!width) {
            MenuDrawChar(g_ChButtons[b], x, y, ctx);
            width = 8;
            if (b >= 4) {
                MenuDrawChar(g_ChButtons2[b - 4], x + width, y, ctx);
                width += 8;
            }
        }
        x += width;
        if (hand == 0) {
            MenuDrawChar(sep, x, y, ctx);
            x += 8;
        }
    }
}

// a short combo, "mark+mark"
static void MenuDrawCombo(MenuContext* ctx, const u8* mark, int x, int y) {
    if (LANG_MENU_FONT_ON()) {
        x += MenuDrawButton(ctx, mark[0], x, y);
        MenuDrawChar(CH('+'), x - 1, y, ctx);
        MenuDrawButton(ctx, mark[1], x + 7, y);
    } else { // en: the stock letters
        x += MenuDrawStockButton(ctx, mark[0], x, y);
        MenuDrawChar(CH('+'), x, y, ctx);
        MenuDrawStockButton(ctx, mark[1], x + 8, y);
    }
}

// the title, the two headings, the marks of hidden lines and the move rows
static void DrawSpellMoves(MenuContext* ctx, s32 comboX) {
    const char* names[SPELL_MOVES] = {
        SpellWord(733, _S("Paired weapons")),
        SpellWord(734, _S("Arc strike")),
        SpellWord(735, _S("Charge strike")),
    };
    const char* arrows[SPELL_MOVES] = {NULL, _S("↓↘→"), _S("←→")};
    const int arrowCount[SPELL_MOVES] = {0, 3, 2};
    const char* moves = SpellWord(732, _S("Special weapon moves"));
    int top = SpellScroll();
    int lines = SpellLine(MenuSpellCount() - 1) + 1;
    int line;

    MenuDrawCentered(
        D_801375DC ? SpellWord(731, _S("Magic")) : moves, 40, ctx);
    if (top > 0) {
        MenuDrawStr(_S("↑"), MENU_X(328, 320), 40, ctx);
    }
    if (top + SPELL_VIEW < lines) {
        MenuDrawStr(_S("↓"), MENU_X(338, 330), 40, ctx);
    }
    line = D_801375DC - top;
    if (D_801375DC && line >= 0 && line < SPELL_VIEW) {
        MenuDrawCentered(moves, line * 16 + 0x40, ctx);
    }
    for (int i = 0; i < SPELL_MOVES; i++) {
        int y, x = comboX;
        line = SpellLine(D_801375DC + i) - top;
        if (line < 0 || line >= SPELL_VIEW) {
            continue;
        }
        y = line * 16 + 0x40;
        MenuDrawStr(names[i], MENU_X(28, 38), y, ctx);
        if (arrows[i]) {
            MenuDrawStr(arrows[i], x, y, ctx);
            x += arrowCount[i] * 8;
            MenuDrawChar(CH('+'), x, y, ctx);
            x += 8;
        }
        MenuDrawAttacks(ctx, x, y, arrows[i] ? CH('/') : CH('+'));
    }
    line = SpellLine(D_801375DC + SPELL_MOVES) - top;
    if (SpellJumpRow() && line >= 0 && line < SPELL_VIEW) {
        u8 mark[2];
        SimpleSpells_HighJumpMarks(mark);
        MenuDrawStr(SpellWord(529, _S("High jump")), MENU_X(28, 38),
                    line * 16 + 0x40, ctx);
        MenuDrawCombo(ctx, mark, comboX, line * 16 + 0x40);
    }
}
#else
#define SPELL_AT(i) g_Status.spells[i]
#define SpellLine(row) (row)
#define SpellScroll() 0
#define MenuSpellCount() D_801375DC
#endif

#ifdef PLATFORM_PSYZ
// port: the left edge of a short combo; it ends before the MP number
static s32 ShortComboX(const u8 mark[2]) {
    if (LANG_MENU_FONT_ON()) {
        return MENU_X(334, 329) - 8 - Buttons_Width(mark[0]) -
               Buttons_Width(mark[1]);
    }
    return MENU_X(326, 321) - (mark[0] < 4 ? 8 : 16) - (mark[1] < 4 ? 8 : 16);
}
#endif

void MenuSpellsDraw(MenuContext* ctx) {
    s32 buttonCFG;
    s32 spell;
    s32 charNum;
    s32 i;
    s32 colorIntensity;
    s32 yCoord;
    const u8* comboPointer;
#if REGION != REGION_JP
    // port: the combo column starts after the longest name (en Dark
    // Metamorphosis, uk Темна метаморфоза end near x 188); MP moves with it
    s32 startXCoord = STPOS(176, 200);
#ifdef PLATFORM_PSYZ
    // port: with easy spells the short combo takes the place of "MP"; the
    // column starts right after the longest name (es, 19 cells)
    bool shortCombo = g_EasySpells != EASY_SPELLS_OFF;
    if (shortCombo) {
        startXCoord = 192;
    }
#else
    MenuDrawStr(g_MenuStr[98], 104, 40, ctx);
#endif
#elif TARGET == TARGET_PSP
    const s32 startXCoord = 180;
    func_800F66BC(D_800A2D68[2], 136, 36, ctx, 1);
#elif VERSION < VER_USPROTO
    const s32 startXCoord = 172;
    func_800F66BC(D_800A2D68[2], 136, 36, ctx, 1);
#elif VERSION == VER_JP12
    s32 startXCoord = 172;
    func_800F66BC(D_800A2D68[2], 136, 36, ctx, 1);
#endif
    for (i = 0; i < NUM_SPELLS; i++) {
        spell = SPELL_AT(i);
        if (!(spell & 0x80)) {
            continue;
        }
        spell ^= 0x80;
#ifdef PLATFORM_PSYZ
        // both attacks on shoulder buttons can make the full combo reach the
        // short one; then it names the first attack button alone
        u8 mark[2];
        s32 shortX = 0x7FFF;
        if (shortCombo) {
            SimpleSpells_Marks(spell, mark);
            shortX = ShortComboX(mark);
        }
#endif
        comboPointer = g_SpellDefs[spell].combo;
        charNum = 0;
#ifdef PLATFORM_PSYZ
        if (i < SpellScroll()) {
            continue;
        }
#endif
        yCoord = (i - SpellScroll()) * 16 + 0x40;
        // Count up how many characters are in the combo
        while (*comboPointer != 0) {
            comboPointer++;
            charNum++;
        }
        charNum--;
#if IS_VER_INTL
        // These spells start with an up-arrow colored red.
        if ((spell == SPELL_TETRA_SPIRIT) || (spell == SPELL_SWORD_BROTHERS)) {
            charNum -= 2;
        }
#endif
#ifdef PLATFORM_PSYZ
        // port: every name in the menu cells, as the move rows
        if (LANG_MENU_FONT_ON()) {
            MenuDrawSjisName(
                g_SpellDefs[spell].name, MENU_X(28, 38), yCoord, ctx);
        }
        // port: the marks of the live button config, no word "or": the two
        // attack buttons as [a]/[b]. Wing Smash (stock "?" marks) holds the
        // jump button through the arrows and lets it go: [jump]+arrows+[jump].
        if (LANG_MENU_FONT_ON()) {
            s32 x = startXCoord;
            if (spell == SPELL_WING_SMASH) {
                x += MenuDrawButton(ctx, g_Settings.buttonConfig[2], x, yCoord);
                MenuDrawChar(CH('+'), x, yCoord, ctx);
                x += 8;
            }
            MenuDrawStr(g_SpellDefs[spell].combo, x, yCoord, ctx);
            x += charNum * 8;
            MenuDrawChar(CH('+'), x, yCoord, ctx);
            x += 8;
            if (spell == SPELL_WING_SMASH) {
                MenuDrawButton(ctx, g_Settings.buttonConfig[2], x, yCoord);
            } else {
                x += MenuDrawButton(ctx, g_Settings.buttonConfig[0], x, yCoord);
                if (x + 7 + Buttons_Width(g_Settings.buttonConfig[1]) <
                    shortX) {
                    MenuDrawChar(CH('/'), x - 1, yCoord, ctx);
                    MenuDrawButton(
                        ctx, g_Settings.buttonConfig[1], x + 7, yCoord);
                }
            }
        } else
#endif
        if (spell != SPELL_WING_SMASH) {
            MenuDrawStr(g_SpellDefs[spell].combo, startXCoord, yCoord, ctx);
            MenuDrawChar(CH('+'), startXCoord + (charNum * 8), yCoord, ctx);
            buttonCFG = g_Settings.buttonConfig[0];
            charNum++;
            if (buttonCFG < 4) {
                MenuDrawChar(g_ChButtons[buttonCFG],
                             startXCoord + (charNum * 8), yCoord, ctx);
            } else {
                MenuDrawChar(g_ChButtons[buttonCFG],
                             startXCoord + (charNum * 8), yCoord, ctx);
                charNum++;
                MenuDrawChar(g_ChButtons2[buttonCFG - 4],
                             startXCoord + (charNum * 8), yCoord, ctx);
            }
#ifdef PLATFORM_PSYZ
            if (startXCoord + (charNum + 2) * 8 +
                    (g_Settings.buttonConfig[1] < 4 ? 8 : 16) <
                shortX) {
#endif
                // This writes the word "or", because spells say '{Square} or
                // {Circle}'
                // (port: a '/' in place of the word)
                charNum++;
                MenuDrawChar(STPOS(CH('o'), CH('/')),
                             startXCoord + (charNum * 8), yCoord, ctx);
#ifndef PLATFORM_PSYZ
                charNum++;
                MenuDrawChar(CH('r'), startXCoord + (charNum * 8), yCoord, ctx);
#endif
                buttonCFG = g_Settings.buttonConfig[1];
                charNum++;
                if (buttonCFG < 4) {
                    MenuDrawChar(g_ChButtons[buttonCFG],
                                 startXCoord + (charNum * 8), yCoord, ctx);
                } else {
                    MenuDrawChar(g_ChButtons[buttonCFG],
                                 startXCoord + (charNum * 8), yCoord, ctx);
                    charNum++;
                    MenuDrawChar(g_ChButtons2[buttonCFG - 4],
                                 startXCoord + (charNum * 8), yCoord, ctx);
                }
#ifdef PLATFORM_PSYZ
            }
#endif
        } else {
            MenuDrawChar(CH('?'), startXCoord, yCoord, ctx);
            MenuDrawChar(CH('+'), startXCoord + 8, yCoord, ctx);
            MenuDrawStr(
                g_SpellDefs[spell].combo, startXCoord + 16, yCoord, ctx);
            MenuDrawChar(
                CH('+'), startXCoord + 16 + (charNum * 8), yCoord, ctx);
            MenuDrawChar(
                CH('?'), startXCoord + 24 + (charNum * 8), yCoord, ctx);
        }
#ifdef PLATFORM_PSYZ
        if (shortCombo) { // ends before the MP number
            MenuDrawCombo(ctx, mark, shortX, yCoord);
        } else {
#endif
            MenuDrawStr(
                g_MenuStr[13], STPOS(292, MENU_X(320, 310)), yCoord, ctx);
#ifdef PLATFORM_PSYZ
        }
#endif
        MenuDrawInt(g_SpellDefs[spell].mpUsage, STPOS(316, MENU_X(344, 339)),
                    yCoord, ctx);
    }
    for (i = 0; i < 8; i++) {
#ifdef PLATFORM_PSYZ
        if (LANG_MENU_FONT_ON()) {
            break; // the names are cells, drawn above
        }
#endif
#ifdef PLATFORM_PSYZ
        if (i < SpellScroll()) {
            continue;
        }
#endif
        if (SPELL_AT(i) & 0x80) {
            MenuDrawImg(ctx, MENU_X(0x1C, 38), (i - SpellScroll()) * 16 + 0x3C, 0xF0, 0x10, 0,
                        func_800F548C(i + 0x80), 0x1A1, 6, true, 0);
        }
    }
#ifdef PLATFORM_PSYZ
    DrawSpellMoves(ctx, startXCoord);
#endif
#if IS_VER_INTL
    // The highlighted spell glows yellow, increasing and decreasing.
    if (g_Timer & 0x20) {
        colorIntensity = 0x60 + (g_Timer & 0x1F);
    } else {
        colorIntensity = 0x7F - (g_Timer & 0x1F);
    }
    // The colorIntensity gets passed to the MenuRect's R and G values, making
    // it a brighter or dimmer yellow.
    MenuDrawRect(
        ctx, MENU_X(26, 36),
        (SpellLine(g_MenuNavigation.cursorSpells) - SpellScroll()) * 16 + 0x3B,
        STPOS(300, MENU_X(328, 312)), 17, colorIntensity, colorIntensity, 0);
#else
    func_800F5E68(
        ctx, g_MenuNavigation.cursorSpells, 0x1A, 0x3B, 0x12C, 0x11, -1, 1);
#endif
}

#ifdef PLATFORM_PSYZ
// The US data keeps the Japanese LEVEL/EXP labels of the two familiars
// carried over from the Saturn version: draw the labels of the other rows
// (a language pack translates them). Their US names are Japanese: under en
// the build takes the PSP English names from the PSP disc (else two built-in
// copies), under uk the
// language pack swaps them.
#define FAMILIAR_JP_LABELS 0
#ifdef SOTN_PSP_FAMILIAR_NAMES
#include "psp_familiar_names.h"
#else
// Without the PSP disc: the same two English names ("Fairy", "N Demon") the
// PSP table has, 7 cells at most, so en never shows the Japanese ones.
static const char psp_familiar_names[2][10] = {
    "\x26\x41\x49\x52\x59\xFF",
    "\x2E\x00\x24\x45\x4D\x4F\x4E\xFF",
};
#endif

// A name has 7 cells before the LEVEL label. A longer one takes two lines
// (the second one beside EXP), split after its first hyphen or at its
// first space.
static void MenuDrawFamiliarName(s32 i, s32 x, s32 y, MenuContext* ctx) {
    const char* s = g_MenuStr[i + 46];
    char head[16];
    s32 n, k;

    // owner: its card is "Sprite Card, Summons Pixie", so the familiar is
    // "Pixie", not the PSP "Fairy" (too close to "Faerie")
    static const char pixie[] = {0x30, 0x49, 0x58, 0x49, 0x45, 0xFF, 0};

    if (!g_Lang && i == FAM_STATS_YOUSEI) {
        s = pixie;
    } else if (!g_Lang && i > FAM_STATS_YOUSEI) {
        s = psp_familiar_names[i - FAM_STATS_YOUSEI];
    }
    for (n = 0; s[n] != (char)0xFF; n++) {
    }
    for (k = 0; n > 7 && k < n && k < LEN(head) - 2; k++) {
        if (s[k] == 0 || s[k] == CH('-')) {
            memcpy(head, s, k + (s[k] != 0));
            head[k + (s[k] != 0)] = 0xFF;
            head[k + (s[k] != 0) + 1] = 0;
            MenuDrawStr(head, x, y, ctx);
            MenuDrawStr(s + k + 1, x, y + 16, ctx);
            return;
        }
    }
    MenuDrawStr(s, x, y, ctx);
}
// a 7-cell name (uk Напів-фея, the PSP English Saturn names) meets the label;
// 4 px apart
#define FAMILIAR_LABEL_DX 4
#else
#define FAMILIAR_JP_LABELS 1
#define FAMILIAR_LABEL_DX 0
#endif

void MenuFamiliarsDraw(MenuContext* ctx) {
    s32 i;
    s32 x, y;
    s32 strId;

#if REGION != REGION_JP
    MenuDrawStr(g_MenuStr[97], 120, 40, ctx);
#elif TARGET == TARGET_PSP
    MenuDrawStr(D_800A2D68[26], 120, 40, ctx);
#elif REGION == REGION_JP
    func_800F66BC(D_800A2D68[26], 136, 36, ctx, 1);
#endif
    for (i = 0; i < NUM_FAMILIARS; i++) {
        if (D_801375E0[i] == 0) {
            continue;
        }
        x = ((i & 1) * MENU_X(172, 156)) + MENU_X(48, 70);
        y = ((i / 2) * 40) + 68;
        if (i == FAM_STATS_NOSE_DEMON) {
            x += MENU_X(172, 156);
        }
#ifdef PLATFORM_PSYZ
        MenuDrawFamiliarName(i, x, y, ctx);
#else
        strId = i + 46;
        MenuDrawStr(g_MenuStr[strId], x, y, ctx);
#endif
        if (i < FAM_STATS_YOUSEI || !FAMILIAR_JP_LABELS) {
            strId = 8;
        } else {
            strId = 43;
        }
#ifdef PLATFORM_PSYZ
        MenuDrawStr(MENU_X(g_MenuStr[strId], CompactStat(6)),
                    x + 56 + FAMILIAR_LABEL_DX, y, ctx);
#else
        MenuDrawStr(g_MenuStr[strId], x + 56 + FAMILIAR_LABEL_DX, y, ctx);
#endif
        MenuDrawInt(g_Status.statsFamiliars[i].level,
                    x + MENU_X(112 + FAMILIAR_LABEL_DX + LEVEL_NUM_DX / 2, 109),
                    y, ctx);
        if (i < FAM_STATS_YOUSEI || !FAMILIAR_JP_LABELS) {
            strId = 5;
        } else {
            strId = 44;
        }
#ifdef PLATFORM_PSYZ
        MenuDrawStr(MENU_X(g_MenuStr[strId], CompactStat(7)),
                    x + 56 + FAMILIAR_LABEL_DX, y + 16, ctx);
#else
        MenuDrawStr(g_MenuStr[strId], x + 56 + FAMILIAR_LABEL_DX, y + 16, ctx);
#endif
        MenuDrawInt(g_Status.statsFamiliars[i].exp % 100,
                    x + MENU_X(112 + FAMILIAR_LABEL_DX + LEVEL_NUM_DX / 2, 109),
                    y + 16, ctx);
        switch (i) {
        case FAM_STATS_BAT:
            MenuDrawImg(
                ctx, MENU_X(16, 40), 64, 24, 30, 104, 129, 0x1D2, 0x1E, 1, 0);
            break;
        case FAM_STATS_GHOST:
            MenuDrawImg(
                ctx, MENU_X(176, 184), 64, 40, 30, 32, 161, 0x1D1, 0x1E, 1, 0);
            break;
        case FAM_STATS_FAERIE:
            MenuDrawImg(
                ctx, MENU_X(12, 36), 104, 32, 30, 72, 129, 0x1D4, 0x1E, 1, 0);
            break;
        case FAM_STATS_DEMON:
            MenuDrawImg(
                ctx, MENU_X(180, 190), 104, 32, 30, 0, 225, 0x1D6, 0x1E, 1, 0);
            break;
        case FAM_STATS_SWORD:
            MenuDrawImg(
                ctx, MENU_X(12, 36), 144, 32, 54, 0, 129, 0x1D0, 0x1E, 1, 0);
            break;
        case FAM_STATS_YOUSEI:
            MenuDrawImg(
                ctx, MENU_X(176, 184), 144, 40, 30, 32, 129, 0x1D3, 0x1E, 1, 0);
            break;
        case FAM_STATS_NOSE_DEMON:
            MenuDrawImg(
                ctx, MENU_X(180, 190), 184, 32, 38, 0, 185, 0x1D5, 0x1E, 1, 0);
            break;
        }
    }
}

void func_800F82F4(void) {
    RECT dstRect;

    dstRect.x = g_imgUnk8013C200->unk2;

    dstRect.x = 0x1C0;
    dstRect.y = 0xB0;
    dstRect.w = g_imgUnk8013C200->width / 4;
    dstRect.h = g_imgUnk8013C200->height;
    LoadImage(&dstRect, (u_long*)g_imgUnk8013C200->data);

    dstRect.x = g_imgUnk8013C270->unk2;

    dstRect.x = 0x1E0;
    dstRect.w = g_imgUnk8013C270->width / 4;
    dstRect.h = g_imgUnk8013C270->height;
    LoadImage(&dstRect, (u_long*)g_imgUnk8013C270->data);
}

#ifdef PLATFORM_PSYZ
// port: the settings bar from x 30 ends 2 px after the longest label (from
// x 32), at least the stock 128. uk: 19 cells, the bar ends at x 186, left
// of the cloak colour window (CLOAK_WIN_X).
static s32 SettingsBarW(void) {
    static const u8 labels[] = {16, 17, 18, 19, 35, 32, 36};
    s32 Width = 128;
    s32 i;
    for (i = 0; i < LEN(labels); i++) {
        s32 w = MenuStrWidth(g_MenuStr[labels[i]]) + 4;
        Width = w > Width ? w : Width;
    }
    return Width;
}

// port: the button popup (200 wide, stock x 148 covered the end of the uk
// label) 4 px right of the settings bar when the canvas has room (16:9:
// x 190 in uk, past the settings window at 360 into the margin). On a
// canvas without margins (4:3) it ends 2 px before the right edge and its
// opaque window covers the last 4 px of the uk bar (x 182).
int Wide_Canvas(int* x0, int* y0, int* x1, int* y1);
static void ButtonWinPlace(void) {
    MenuContext* win = &g_Menus[MENU_DG_CFG_BUTTONS];
    s32 x0, y0, x1, y1, x;
    if (!Wide_Canvas(&x0, &y0, &x1, &y1)) {
        x1 = DISP_MENU_W;
    }
    x = MENU_X(
        30 + SettingsBarW() + 4, s_CompactWindows[MENU_DG_CFG_BUTTONS].cursorX);
    x = MIN(x, x1 - win->cursorW - 2);
    win->cursorX = win->unk1.x = x;
    win->cursorH = win->unk1.h = (BUTTON_ROWS + 1) * 16; // + easy spells
}
#endif

void MenuSystemDraw(MenuContext* ctx) {
#if REGION == REGION_JP
    const int Width = 80;
#elif defined(PLATFORM_PSYZ)
    const s32 Width = SettingsBarW();
#else
    const int Width = 128;
#endif
    s32 strIdx;
    s32 y = 0x30;

    func_800F5E68(ctx, g_MenuNavigation.cursorSettings, MENU_X(30, 38), 46,
                  Width, 12, 4, g_MenuStep == MENU_STEP_SYSTEM);

    MenuDrawStr(g_MenuStr[16], MENU_X(0x20, 40), y, ctx);
    y += 0x10;

    strIdx = g_IsCloakLiningUnlocked ? 17 : 19;
    MenuDrawStr(g_MenuStr[strIdx], MENU_X(0x20, 40), y, ctx);
    y += 0x10;

    strIdx = g_IsCloakColorUnlocked ? 18 : 19;
    MenuDrawStr(g_MenuStr[strIdx], MENU_X(0x20, 40), y, ctx);
    y += 0x10;

    MenuDrawStr(g_MenuStr[35], MENU_X(0x20, 40), y, ctx);
    y += 0x10;

#if TARGET != TARGET_PSP
    MenuDrawStr(g_MenuStr[32], MENU_X(0x20, 40), y, ctx);
    y += 0x10;
#endif

#if VERSION == VER_USPROTO
    do {
        MenuDrawStr(g_MenuStr[19], MENU_X(0x20, 40), y, ctx);
    } while (0);
#else
    strIdx = g_GameClearFlag ? 36 : 19;
    MenuDrawStr(g_MenuStr[strIdx], MENU_X(0x20, 40), y, ctx);
#endif
}

#ifdef PLATFORM_PSYZ
static bool func_800F84CC(void) {
#else
void func_800F84CC(void) {
#endif
    Primitive* prim;
    s32 i;
    s32 primIndex;

    for (i = 0; i < NUM_MENU; i++) {
        D_801377FC[i] = AllocPrimitivesReverse(PRIM_G4, 1);
#ifdef PLATFORM_PSYZ
        if (D_801377FC[i] < 0) {
            goto alloc_failed;
        }
#endif
        prim = &g_PrimBuf[D_801377FC[i]];
        prim->drawMode = DRAW_HIDE;
    }

    D_801377FC[NUM_MENU + 0] = AllocPrimitivesReverse(PRIM_GT4, 1);
#ifdef PLATFORM_PSYZ
    if (D_801377FC[NUM_MENU + 0] < 0) {
        goto alloc_failed;
    }
    i++;
#endif
    prim = &g_PrimBuf[D_801377FC[NUM_MENU + 0]];
#ifdef PLATFORM_PSYZ
    // a 15x15 texel icon: square, not 42x28 (stretched 1.5 times wide)
    SetPrimRect(prim, 27, 195, 28, 28);
#else
    SetPrimRect(prim, 20, 195, 42, 28);
#endif
    prim->u0 = 113;
    prim->v0 = 177;
    prim->u1 = 127;
    prim->v1 = 177;
    prim->u2 = 113;
    prim->v2 = 191;
    prim->u3 = 127;
    prim->v3 = 191;
    prim->tpage = 0x1A;
    prim->clut = 0x1EF;
    prim->priority = 0x40;
    prim->drawMode = DRAW_MENU | DRAW_HIDE;

    D_801377FC[NUM_MENU + 1] = AllocPrimitivesReverse(PRIM_GT4, 2);
#ifdef PLATFORM_PSYZ
    if (D_801377FC[NUM_MENU + 1] < 0) {
        goto alloc_failed;
    }
#endif
    prim = &g_PrimBuf[D_801377FC[NUM_MENU + 1]];
    for (i = 0; prim; i++) {
        prim->x0 = prim->x2 = 7;
        prim->x1 = prim->x3 = prim->x0 + 16;
        prim->v0 = prim->v1 = 48;
        prim->v2 = prim->v3 = prim->v0 + 16;
        if (i == 0) {
            prim->y0 = prim->y1 = 124;
            prim->u0 = prim->u2 = 80;
        } else {
            prim->y0 = prim->y1 = 174;
            prim->u0 = prim->u2 = 96;
        }
        prim->y2 = prim->y3 = prim->y0 + 0x10;
        prim->u1 = prim->u3 = prim->u0 + 0x10;
        func_80107250(prim, 64);
        prim->tpage = 0x1A;
        prim->priority = 0x40;
        prim->drawMode = DRAW_HIDE;
        prim = prim->next;
    }
#ifdef PLATFORM_PSYZ
    return true;

alloc_failed:
    while (i > 0) {
        FreePrimitives(D_801377FC[--i]);
    }
    D_801377FC[0] = -1;
    return false;
#endif
}

void func_800F86E4(void) {
    s32 i;

#ifdef PLATFORM_PSYZ
    if (D_801377FC[0] < 0) {
        return;
    }
#endif
    for (i = 0; i < NUM_MENU; i++) {
        FreePrimitives(D_801377FC[i]);
    }

    FreePrimitives(D_801377FC[NUM_MENU + 0]);
    FreePrimitives(D_801377FC[NUM_MENU + 1]);
}

#if VERSION == VER_USPROTO
void func_800F8754(MenuContext* ctx, s32 x, s32 y) {
    MenuDrawStr(g_MenuStr[92], x + 18, y + 4, ctx);
    MenuDrawStr(g_MenuStr[93], x + 14, y + 20, ctx);
    MenuDrawStr(g_MenuStr[94], x + 14, y + 36, ctx);
    MenuDrawStr(g_MenuStr[95], x + 14, y + 52, ctx);
    MenuDrawStr(g_MenuStr[96], x + 2, y + 68, ctx);
}
#elif REGION != REGION_JP
#ifdef PLATFORM_PSYZ
// The status page: the list box (7,146)-(96,222), its rows from y + 3 (the
// cursor bar, func_800F6568); the labels (up to 9 cells) start 12 in, after
// the cursor triangle
#else
#define MAIN_X(en) (en)
#define MAIN_Y(row) (4 + (row) * 16)
#endif
#ifdef PLATFORM_PSYZ
void func_800F8754(MenuContext* ctx, s32 x, s32 y) {
    // the g_MenuStr row of each action
    static const u8 label[] = {92, 93, 94, 95, 96};
    s32 row, action, ry;

    for (row = 0; row < MainCount(); row++) {
        action = MainAction(row);
        ry = y + (Bestiary_Owned() ? 6 + row * 12 : 8 + row * 14);
        D_8013784C = (action == 1 && MenuSpellCount() == 0) ||
                     (action == 4 && D_801375E0[NUM_FAMILIARS] == 0);
        MenuDrawStr(action == 5 ? BestWord(P_BESTIARY, "Bestiary")
                                : g_MenuStr[label[action]],
                    x + 12, ry, ctx);
    }
    D_8013784C = 0;
}
#else
void func_800F8754(MenuContext* ctx, s32 x, s32 y) {
    if (MenuSpellCount() == 0) {
        D_8013784C = 1;
    }

    MenuDrawStr(g_MenuStr[93], x + MAIN_X(14), y + MAIN_Y(1), ctx);
    if (D_801375E0[NUM_FAMILIARS] == 0) {
        D_8013784C = 1;
    } else {
        D_8013784C = 0;
    }

    MenuDrawStr(g_MenuStr[96], x + MAIN_X(2), y + MAIN_Y(4), ctx);
    D_8013784C = 0;
    MenuDrawStr(g_MenuStr[92], x + MAIN_X(18), y + MAIN_Y(0), ctx);
    MenuDrawStr(g_MenuStr[94], x + MAIN_X(14), y + MAIN_Y(2), ctx);
    MenuDrawStr(g_MenuStr[95], x + MAIN_X(14), y + MAIN_Y(3), ctx);
}
#endif
#elif TARGET == TARGET_PSP
void func_800F8754(MenuContext* ctx, s32 x, s32 y) {
    D_8013784C = 0;
    MenuDrawStr(D_800A2D68[3], x + 3, y + 2, ctx);
    if (MenuSpellCount() == 0) {
        D_8013784C = 1;
    }
    MenuDrawStr(D_800A2D68[4], x + 3, y + 0x12, ctx);
    D_8013784C = 0;
    MenuDrawStr(D_800A2D68[5], x + 3, y + 0x22, ctx);
    D_8013784C = 0;
    MenuDrawStr(D_800A2D68[6], x + 3, y + 0x32, ctx);
    if (D_801375E0[NUM_FAMILIARS] == 0) {
        D_8013784C = 1;
    } else {
        D_8013784C = 0;
    }
    MenuDrawStr(D_800A2D68[25], x + 3, y + 0x42, ctx);
    D_8013784C = ~D_8006C378 == 0;
    MenuDrawStr(D_800A2D68[28], x + 3, y + 0x52, ctx);
    D_8013784C = 0;
    MenuDrawStr(D_800A2D68[29], x + 3, y + 0x62, ctx);
    D_8013784C = 0;
}
#elif REGION == REGION_JP
void func_800F8754(MenuContext* ctx, s32 x, s32 y) {
    func_800F66BC(D_800A2D68[3], x + 0xC, y, ctx, true);
    func_800F66BC(D_800A2D68[4], x + 6, y + 0x10, ctx, MenuSpellCount() != 0);
    func_800F66BC(D_800A2D68[5], x + 6, y + 0x20, ctx, true);
    func_800F66BC(D_800A2D68[6], x, y + 0x30, ctx, true);
    func_800F66BC(
        D_800A2D68[25], x + 6, y + 0x40, ctx, D_801375E0[NUM_FAMILIARS] != 0);
}
#endif

#ifdef PLATFORM_PSYZ
static void EquipSortHeader(s16 group, s32 x, s32 y, MenuContext* ctx) {
    static const char* const categories[] = {
        _S("Short Swords"), _S("Swords"), _S("Throwing Blades"), _S("Fists"),
        _S("Maces and Rods"), _S("Two-Handed"), _S("Food"), _S("Bombs"),
        _S("Throwables"), _S("Shields"), _S("Medicine"),
    };

    D_8013784C = 2;
    if (group < EQS_POSITIVE) {
        MenuDrawStr(EquipSortWord(EQS_W_CATEGORY + group, categories[group]),
                    x, y, ctx);
    } else {
        bool hand = D_801375CC == EQUIP_HAND;
        bool defense = *EquipSortSetting() == EQS_DEFENSE - !hand;
        const char* word = defense ? EquipSortWord(1, _S("DEF"))
                                   : EquipSortWord(0, _S("ATK"));
        char line[32] = {0};
        char tail[16];
        int n = 0;
        while ((u8)*word != 0xFF) {
            line[n++] = *word++;
        }
        line[n++] = CH(' ');
        if (group == EQS_NEGATIVE) {
            word = EquipSortWord(EQS_W_BELOW, _S("below 0"));
            while ((u8)*word != 0xFF) {
                line[n++] = *word++;
            }
        } else {
            s32 low = group - EQS_BUCKET;
            if (group == EQS_POSITIVE) {
                snprintf(tail, sizeof(tail), "1+");
            } else if (hand && low == 100) {
                snprintf(tail, sizeof(tail), "100+");
            } else {
                snprintf(tail, sizeof(tail), "%d-%d", low, low + 9);
            }
            for (int i = 0; tail[i]; i++) {
                line[n++] = CH(tail[i]);
            }
        }
        line[n] = (char)0xFF;
        MenuDrawStr(line, x, y, ctx);
    }
    D_8013784C = 0;
}

// the name of EQS_ mode (the sort popup's rows)
static const char* EquipSortName(int mode) {
    static const struct {
        s16 word;
        const char* en;
    } modes[] = {
        {EQS_W_MANUAL, _S("Manual")}, {EQS_W_TYPE, _S("Type")},
        {EQS_W_NAME, _S("Name")}, {0, _S("Attack")}, {1, _S("Defense")},
    };
    return EquipSortWord(modes[mode].word, modes[mode].en);
}

// The sort of the list in the empty right cell of its first row (a sorted
// list only): the Select mark, the sort's name and its arrow, up (small
// first, A first) or down (the stock cells 0xE2, 0xE6), then R3: the keys
// of EquipSortKeys. The words grey, as the group headers; the mark and the
// arrow keep their colours.
static void EquipSortIndicator(s32 x, s32 y, MenuContext* ctx) {
    static const char r3[] = {CH('R'), CH('3'), (char)0xFF, 0};
    static const char rs[] = {CH('R'), CH('S'), (char)0xFF, 0};
    int mode = EquipSortMode();
    bool down = (mode == EQS_ATTACK || mode == EQS_DEFENSE) !=
                (*EquipSortReverse() != 0);
    const char* name = EquipSortName(mode);
    s32 w = MenuDrawButton(ctx, 8, x, y); // Select; 0 without the atlas

    x += w ? w + 2 : 0;
    D_8013784C = 2;
    MenuDrawStr(name, x, y, ctx);
    x += MenuStrWidth(name);
    MenuDrawStr(g_ButtonSet == BUTTONS_PSX ? r3 : rs, x + 14, y, ctx);
    D_8013784C = 0; // the arrow cells have their own ink: the stock CLUT
    MenuDrawChar((char)(down ? 0xE6 : 0xE2), x, y, ctx);
}
#endif

void MenuEquipSortDraw(MenuContext* ctx) {
#if VERSION >= VER_USPROTO
    const s32 UnkX = 72;
#else
    const s32 UnkX = 40;
#endif
    s32 i;

#ifdef PLATFORM_PSYZ
    if (ctx->unk1C == 1 && ctx->cursorH != MENU_INIT[MENU_DG_EQUIP_SORT].cursorH) {
        return;
    }
    if (s_SortPick) {
        for (i = EQS_MANUAL; i <= EQS_DEFENSE; i++) {
            if (i == EQS_TYPE && D_801375CC != EQUIP_HAND) {
                continue;
            }
            int row = i - (D_801375CC != EQUIP_HAND && i > EQS_TYPE);
            MenuDrawStr(EquipSortName(i), ctx->cursorX + 4,
                        ctx->cursorY + 8 + row * 16, ctx);
        }
        func_800F5E68(ctx, g_EquipOrderType, ctx->cursorX + 2, ctx->cursorY + 4,
                      UnkX, 16, 0, true);
        return;
    }
#endif
    for (i = 0; i < ITEM_END; i++) {
#if REGION != REGION_JP
        MenuDrawStr(g_MenuStr[g_Settings.equipOrderTypes[i] + 99],
                    ctx->cursorX + 4, ctx->cursorY + 8 + (i * 16), ctx);
#elif TARGET == TARGET_PSP
        MenuDrawStr(D_800A2D68[g_Settings.equipOrderTypes[i] + 7],
                    ctx->cursorX + 4, ctx->cursorY + 6 + (i * 16), ctx);
#elif REGION == REGION_JP
        func_800F66BC(D_800A2D68[g_Settings.equipOrderTypes[i] + 7],
                      ctx->cursorX + 4, ctx->cursorY + 4 + (i * 16), ctx, true);
#endif
    }
    func_800F5E68(ctx, g_EquipOrderType, ctx->cursorX + 2, ctx->cursorY + 4,
                  UnkX, 16, 0, true);
}

void func_800F892C(s32 index, s32 x, s32 y, MenuContext* ctx) {
    MenuDrawImg(ctx, x, y, 16, 16, (index & 7) * 16,
                ((index & 0xF8) * 2) | 0x80, index + 0x1D0, 0x1A, 1, 0);
}

#ifdef PLATFORM_PSYZ
// port: the page tabs left of the equip list, L1 over an up arrow at y 124
// and R1 over a down arrow at y 174, in the marks of the button set (the
// stock 16x16 pictures say L1 and R1). 0 hidden, 1 shown, 2 pressed (the
// flash of the stock clut 0x181); func_800F96F4 sets them.
static s32 g_PageTab[2];

static void MenuDrawPageTabs(MenuContext* ctx) {
    s32 i, b, rgb;
    const s32 dx = MENU_X(0, 33);
    for (i = 0; i < 2; i++) {
        if (!g_PageTab[i]) {
            continue;
        }
        b = i ? 6 : 5; // R1, L1: the pad bits the list reads
        rgb = g_PageTab[i] == 2 ? 0xFFD040 : 0;
        // the mark keeps its colours; the arrow flashes
        MenuDrawButton(
            ctx, b, dx + 7 + (16 - Buttons_Width(b)) / 2, i ? 177 : 132);
        rgb = rgb ? rgb : 0xE0E0E0;
        if (i) { // down, under R1
            MenuDrawQuad(ctx, dx + 12, 185, dx + 19, 185, dx + 15, 189, dx + 16,
                         189, rgb, rgb);
        } else { // up, over L1
            MenuDrawQuad(ctx, dx + 15, 124, dx + 16, 124, dx + 12, 128, dx + 19,
                         128, rgb, rgb);
        }
    }
}
#endif

void func_800F8990(MenuContext* ctx, s32 x, s32 y) {
    const s32 Cols = 2;
    const s32 Width = MENU_X(168, 148);
    const s32 Height = 12;

    u8* equipOrder;
    u8* equipsAmount;
    s32 itemsPerPage;
    s32 nItems;
    s32 curX, curY;
    s32 i;
    s32 myX, myY;
    const char* equipName;
    s32 itemIndex;
    s32 icon;
    s32 palette;
    u8 equipId;

#if TARGET == TARGET_PSP
    DrawSync(0);
#endif

    equipOrder = GetEquipOrder(D_801375CC);
    equipsAmount = GetEquipCount(D_801375CC);
    nItems = func_800FD6C4(D_801375CC);
    curX = curY = 0;
    itemsPerPage = (ctx->cursorH / Height + 1) * Cols;
    for (i = 0; i < itemsPerPage; i++) {
        itemIndex = i + -ctx->h / Height * Cols;
        if (itemIndex >= nItems) {
            break;
        }

        myX = MENU_X(40, 39) + x + (itemIndex & 1) * Width;
        myY = 4 + y + (itemIndex / 2) * Height;
        if (g_IsSelectingEquipment && itemIndex == g_EquipmentCursor) {
            curX = myX + 1;
            curY = myY - 2;
        }

#ifdef PLATFORM_PSYZ
        if (s_EquipSort.n && s_EquipSort.kind[itemIndex] != EQS_CELL_ITEM) {
            if (s_EquipSort.kind[itemIndex] == EQS_CELL_HEADER) {
                EquipSortHeader(s_EquipSort.group[itemIndex], myX - 16, myY,
                                ctx);
            } else if (itemIndex == 1) {
                EquipSortIndicator(myX - 16, myY, ctx);
            }
            continue;
        }
#endif
        equipId = equipOrder[D_801375D8[itemIndex]];
        if (equipsAmount[equipId] == 0
#ifdef PLATFORM_PSYZ
            && !(s_EquipSort.n && itemIndex == 0)
#endif
        ) {
            continue;
        }

        equipName = GetEquipmentName(D_801375CC, equipId);
        if (D_801375CC == EQUIP_HAND) {
            icon = g_EquipDefs[equipId].icon;
            palette = g_EquipDefs[equipId].iconPalette;
        } else {
            icon = g_AccessoryDefs[equipId].icon;
            palette = g_AccessoryDefs[equipId].iconPalette;
        }

        LoadEquipIcon(icon, palette, i);
        func_800F892C(i, myX - 16, myY - 4, ctx);
#ifdef PLATFORM_PSYZ
        if (s_CompactPause) {
            Marquee_Str(equipName, myX, myY, 96, ctx,
                        CursorMarqueeT(MQ_EQUIP_LIST, equipId,
                                       g_IsSelectingEquipment &&
                                           itemIndex == g_EquipmentCursor));
        } else
#endif
            MenuDrawStr(equipName, myX, myY, ctx);

        if (D_801375CC == EQUIP_HAND && equipId != ITEM_EMPTY_HAND ||
            D_801375CC != EQUIP_HAND && equipId != ITEM_EMPTY_HEAD &&
                equipId != ITEM_NO_ARMOR && equipId != ITEM_NO_CAPE &&
                equipId != ITEM_NO_ACCESSORY) {
            MenuDrawInt(
                equipsAmount[equipId], myX + MENU_X(128, 112), myY, ctx);
        }
    }

    if (g_IsSelectingEquipment) {
        func_800F6508(ctx, curX, curY);
    }
}

void MenuDrawLine(s32 x0, s32 y0, s32 x1, s32 y1, s32 isColorStatic) {
    s32 z;
    u8 color;

    OT_TYPE* ot = g_CurrentBuffer->ot;
    LINE_G2* line = &g_CurrentBuffer->lineG2[g_GpuUsage.line];

    if (isColorStatic) {
        z = g_Menus[isColorStatic - 1].otIdx + 4;
    } else {
        z = 0x80;
    }

    SetSemiTrans(line, 0);
    SetShadeTex(line, 1);

    if (g_Timer & 0x20) {
        color = g_Timer & 0x1F;
    } else {
        color = 0x1F - (g_Timer & 0x1F);
    }
    color = (color * 4) + 0x80;

    if (isColorStatic) {
        color = 0xFF;
    }

    line->r0 = color;
    line->g0 = color;
    line->b0 = color;
    line->r1 = color;
    line->g1 = color;
    line->b1 = color;
    line->x0 = x0;
    line->y0 = y0;
    line->x1 = x1;
    line->y1 = y1;
    AddPrim(&ot[z], line);
    g_GpuUsage.line++;
}

void DrawConsumableCount(s32 itemId, s32 hand, MenuContext* ctx) {
    char buf[16];
    char* ptr;
    s32 displayCount;

    if (!g_EquipDefs[itemId].isConsumable) {
        return;
    }
#ifdef PLATFORM_PSYZ
    if (hand == QUICK_SLOT) { // the Pocket: the number only, like the list
        MenuDrawInt(g_Status.equipHandCount[itemId] + 1, POCKET_COUNT_X,
                    EQ_TEXT_Y(1), ctx);
        return;
    }
#endif
    ptr = buf;
    displayCount = g_Status.equipHandCount[itemId] + 1;
    // First character in the string is the (
    *ptr++ = CH('(');
    if (displayCount < 10) {
        // Get the character code for the count.
        *ptr++ = displayCount + CH('0');
    } else {
        if (displayCount == 100) {
            *ptr++ = CH('1');
            // Neat trick, set this to 0 so following two steps draw 00
            displayCount = 0;
        }
        *ptr++ = (displayCount / 10) + CH('0');
        *ptr++ = (displayCount % 10) + CH('0');
    }
    // Finish off with a ) and string terminator
    *ptr++ = CH(')');
#if TARGET == TARGET_PSP
    *((s8*)&(*ptr++)) = 0xFF;
#else
    *ptr++ = 0xFF;
#endif
    *ptr++ = '\0';
    // Draw it after the item name. X=224, Y = 30 + 13*hand
    MenuDrawStr(buf, MENU_X(224, 205), EQ_TEXT_Y(hand), ctx);
}

u8 D_800A2D80[] = {0x00, 0x20, 0x30, 0x40, 0x50, 0x60, 0x69, 0x70, 0x75,
                   0x78, 0x7A, 0x7C, 0x7D, 0x7E, 0x7F, 0x80,
#if VERSION == VER_JP12
                   0x80, 0x01, 0x30, 0x00, 0x80, 0x00, 0x80, 0x00
#endif
};

#ifdef PLATFORM_PSYZ
static void DrawEquippedName(
    const char* name, s32 row, bool count, MenuContext* ctx) {
    if (s_CompactPause) {
        Marquee_Str(name, 140, EQ_TEXT_Y(row),
                    count     ? 64
                    : row < 2 ? 88
                              : 80,
                    ctx,
                    CursorMarqueeT(MQ_EQUIP_ROW, (intptr_t)name,
                                   row == g_MenuNavigation.cursorEquip));
    } else {
        MenuDrawStr(name, 112, EQ_TEXT_Y(row), ctx);
    }
}
#endif

#ifdef PLATFORM_PSYZ
// ---- the bestiary page -----------------------------------------------------
// In the familiars' window, 360 wide (312 in the 4:3 crop): the known monsters at the left, the
// picture and the numbers of the one under the cursor, and under them its
// elements and drops. The data: src/pc/bestiary.c.
#define BEST_X 12
#define BEST_W 360
#define BEST_ROWS 10
#define BEST_PITCH 11
static bool s_BestPage; // the window shows the bestiary (also while it closes)
static int s_BestKnown[KILL_ENTRIES];
static s32 s_BestN, s_BestSel, s_BestTop;
static s32 s_BestPic; // the entry whose picture is in VRAM, -1: none

// The picture's VRAM belongs to the stage (relic and Saturn area banners,
// uploaded once): kept while the menu is open, put back when it closes
static u16 s_BestVram[96 * 112];
static bool s_BestVramKept;

static void BestiaryVram(bool keep) {
    RECT rect = {32, 256, 96, 112};

    if (keep == s_BestVramKept) {
        return;
    }
    if (keep) {
        StoreImage(&rect, (u_long*)s_BestVram);
    } else {
        LoadImage(&rect, (u_long*)s_BestVram);
        s_BestPic = -1;
    }
    DrawSync(0);
    s_BestVramKept = keep;
}

static void FamiliarWindow(s32 x, s32 w) {
    MenuContext* c = &g_Menus[MENU_DG_FAMILIARS];
    c->cursorX = c->unk1.x = x;
    c->cursorW = c->unk1.w = w;
}

// MONSTER.BIN's record, 96x112 in VRAM (32, 256); tried again while the
// loader is busy
static void BestiaryPicture(void) {
    s32 entry = s_BestN ? s_BestKnown[s_BestSel] : -1;

    if (entry >= 0 && entry != s_BestPic &&
        LoadMonsterLibrarianPreview(entry)) {
        s_BestPic = entry;
    }
}

static void BestiarySelect(s32 sel) {
    s_BestSel = (sel + s_BestN) % s_BestN;
    if (s_BestSel < s_BestTop) {
        s_BestTop = s_BestSel;
    }
    if (s_BestSel >= s_BestTop + BEST_ROWS) {
        s_BestTop = s_BestSel - BEST_ROWS + 1;
    }
}

static void BestiaryOpen(void) {
    s32 i, first = Bestiary_First();

    s_BestPage = true;
    s_BestPic = -1;
    s_BestN = Bestiary_Known(s_BestKnown);
    s_BestSel = s_BestTop = 0;
    for (i = 0; i < s_BestN; i++) {
        if (s_BestKnown[i] == first) {
            BestiarySelect(i);
        }
    }
    FamiliarWindow(MENU_X(BEST_X, 36), MENU_X(BEST_W, 312));
    BestiaryVram(true);
    BestiaryPicture();
}

// up and down in the list; left and right step to the next known monster too
static void BestiaryInput(void) {
    s32 d = 0;

    if (g_pads[0].repeat & (PAD_UP | PAD_LEFT)) {
        d = -1;
    } else if (g_pads[0].repeat & (PAD_DOWN | PAD_RIGHT)) {
        d = 1;
    }
    if (d && s_BestN > 1) {
        BestiarySelect(s_BestSel + d);
        PlaySfx(SFX_UI_MOVE);
    }
    BestiaryPicture();
}

// the cells a number takes left of its last one
static s32 BestiaryDigitsW(u32 v) {
    s32 w = 0;

    while (v >= 10) {
        v /= 10;
        w += 8;
    }
    return w;
}

// a stat: the number right-aligned on last (v < 0: the librarian's question
// marks), the label in what the number leaves
static void BestiaryStat(const char* label, s32 v, const char* unknown, s32 x,
                         s32 last, s32 y, MenuContext* ctx) {
    s32 left;

    if (v < 0) {
        const char* s = BestWord(0, unknown);
        left = last + 8 - MenuStrWidth(s);
        MenuDrawStr(s, left, y, ctx);
    } else {
        left = last - BestiaryDigitsW(v);
        MenuDrawInt(v, last, y, ctx);
    }
    Marquee_Str(label, x, y, left - x, ctx, g_Timer - s_MenuOpenT);
}

static void BestiaryDrawDrop(const BestiaryDrop* drop, s32 slot, s32 x, s32 y,
                             s32 w, MenuContext* ctx) {
    const char* name = Bestiary_DropName(drop);

    if (drop->hidden) {
        MenuDrawStr(BestWord(0, "????????"), x + 20, y, ctx);
        return;
    }
    if (!name) {
        return;
    }
    if (drop->hand >= 0) {
        LoadEquipIcon(g_EquipDefs[drop->hand].icon,
                      g_EquipDefs[drop->hand].iconPalette, slot);
        func_800F892C(slot, x, y - 4, ctx);
    } else if (drop->accessory >= 0) {
        LoadEquipIcon(g_AccessoryDefs[drop->accessory].icon,
                      g_AccessoryDefs[drop->accessory].iconPalette, slot);
        func_800F892C(slot, x, y - 4, ctx);
    }
    Marquee_Str(name, x + 20, y, w, ctx, g_Timer - s_MenuOpenT);
}

// a 1 px box inside the window (MenuDrawFrame's lines lie under it)
static void BestiaryBox(MenuContext* ctx, s32 x, s32 y, s32 w, s32 h) {
    MenuDrawRect(ctx, x, y, w, 1, 0x90, 0x90, 0x90);
    MenuDrawRect(ctx, x, y + h - 1, w, 1, 0x90, 0x90, 0x90);
    MenuDrawRect(ctx, x, y, 1, h, 0x90, 0x90, 0x90);
    MenuDrawRect(ctx, x + w - 1, y, 1, h, 0x90, 0x90, 0x90);
}

// the elements of mask in one row w px wide: the icon and the name of each in
// its colour; a row too long is a marquee, clipped to the field
static void BestiaryElems(u16 mask, s32 x, s32 y, s32 w, MenuContext* ctx) {
    const s32 cx = ctx->unk1.x, cw = ctx->unk1.w;
    const bool icons = LANG_MENU_FONT_ON(); // they live in its atlas
    s32 i, at = -8;

    if (!(mask & ELEMENT_ALL)) {
        Marquee_Str(Bestiary_ElementName(-1), x, y, w, ctx,
                    g_Timer - s_MenuOpenT);
        return;
    }
    for (i = 0; i < ELEM_COUNT; i++) {
        if (mask & g_ElemBit[i]) {
            at += MenuStrWidth(Bestiary_ElementName(i)) + (icons ? 17 : 8);
        }
    }
    at = x - (at > w ? Wide_MarqueeOff(at - w, g_Timer - s_MenuOpenT) : 0);
    ctx->unk1.x = x;
    ctx->unk1.w = w;
    for (i = 0; i < ELEM_COUNT; i++) {
        const char* name;

        if (!(mask & g_ElemBit[i])) {
            continue;
        }
        name = Bestiary_ElementName(i);
        MENU_TINT(Elem_Tint(g_ElemRgb[i]));
        if (icons) {
            MenuDrawImg(ctx, at, y - 1, 8, 8, i * 8, ELEM_ICONS_V, 0x196,
                        MENU_FONT_TPAGE, 1, 0);
            at += 9;
        }
        MenuDrawStr(name, at, y, ctx);
        at += MenuStrWidth(name) + 8;
    }
    MENU_TINT(0);
    ctx->unk1.x = cx;
    ctx->unk1.w = cw;
}

static void BestiaryDraw(MenuContext* ctx) {
    const s32 x = ctx->cursorX, w = ctx->cursorW;
    const bool narrow = w < BEST_W;
    const s32 right = x + w - 15;         // the last digit's cell
    const s32 lw = narrow ? 120 : 160;    // the list box
    const s32 px = x + (narrow ? 126 : 168); // the picture
    const s32 sx = px + 97;                  // the stat labels
    s32 i, y, sel, r;
    BestiaryInfo info, row;

    MenuDrawStr(BestWord(P_BESTIARY, "Bestiary"), x + 12, 28, ctx);
    if (!s_BestN) {
        MenuDrawStr(BestWord(P_BESTIARY_NONE, "No monsters yet."), x + 12, 44,
                    ctx);
        return;
    }
    sel = s_BestKnown[s_BestSel];
    for (i = 0; i < BEST_ROWS && s_BestTop + i < s_BestN; i++) {
        if (!Bestiary_Info(s_BestKnown[s_BestTop + i], &row)) {
            continue;
        }
        y = 43 + i * BEST_PITCH;
        if (row.name) {
            Marquee_Str(
                row.name, x + 10, y, lw - 20 - BestiaryDigitsW(row.kills), ctx,
                CursorMarqueeT(MQ_BESTIARY, row.entry, row.entry == sel));
        }
        MenuDrawInt(row.kills, x + lw - 8, y, ctx);
        if (row.entry == sel) {
            r = g_Timer & 0x20 ? 0x40 + (g_Timer & 0x1F)
                               : 0x5F - (g_Timer & 0x1F);
            MenuDrawRect(ctx, x + 8, y - 2, lw - 4, BEST_PITCH, r, 0, 0);
        }
    }
    if (!Bestiary_Info(sel, &info)) {
        return;
    }
    // the mock's three boxes: the list, the picture and numbers, the rest
    BestiaryBox(ctx, x + 6, 40, lw, 115);
    BestiaryBox(ctx, x + lw + 5, 40, w - lw - 11, 115);
    BestiaryBox(ctx, x + 6, 154, w - 12, 69);
    if (info.name) {
        Marquee_Str(info.name, px + 2, 28, w - (px - x) - 10, ctx, g_Timer - s_MenuOpenT);
    }
    if (s_BestPic == sel) { // 15-bit, 0 is transparent
        MenuDrawImg(ctx, px, 42, 96, 112, 32, 0, 0x196, 0x110, 1, 0x80);
    }
    // the numbers beside the picture
    y = 46;
    BestiaryStat(BestWord(P_BESTIARY_KILLED, "Killed"), info.kills, "", sx,
                 right, y, ctx);
    y += 16;
    BestiaryStat(BestWord(76, "LV"), info.level, "??", sx, right, y, ctx);
    y += 16;
    BestiaryStat(BestWord(77, "HP"), info.hp, "????", sx, right, y, ctx);
    y += 16;
    BestiaryStat(PortWord(0), info.attack, "", sx, right, y, ctx);
    y += 16;
    BestiaryStat(PortWord(1), info.defense, "", sx, right, y, ctx);
    y += 16;
    BestiaryStat(BestWord(79, "Exp"), info.exp, "", sx, right, y, ctx);

    // the elements: weak and strong always, immune and absorb when any (both:
    // one row, so that the drops' 16 px icons fit under three rows)
    {
        const u16 mask[] = {info.weak, info.strong, info.immune, info.absorb};
        static const char* const en[] = {"Weak VS.", "Strong VS.", "Immune",
                                         "Absorb"};
        static const u8 word[] = {85, 83, 84, 86};
        const bool pair = info.immune && info.absorb;
        const s32 half = (w - 20) / 2;

        y = 157;
        for (i = 0; i < 4; i++) {
            const bool shared = i >= 2 && pair;
            const s32 lx = x + 12 + (shared ? (i - 2) * half : 0);
            const char* label;
            s32 vx;

            if (i >= 2 && !mask[i]) {
                continue;
            }
            label = BestWord(word[i], en[i]);
            vx = shared ? lx + MenuStrWidth(label) + 6 : x + 108;
            // a weakness red, a resistance blue
            MENU_TINT(i ? TINT_BONUS_UP : TINT_BONUS_DOWN);
            MenuDrawStr(label, lx, y, ctx);
            MENU_TINT(0);
            BestiaryElems(
                mask[i], vx, y, shared ? lx + half - 4 - vx : w - 118, ctx);
            if (!shared || i == 3) {
                y += BEST_PITCH;
            }
        }
    }
    y += 3;
    if (!info.drop[0].code && !info.drop[1].code) {
        MenuDrawStr(BestWord(99, "No drops"), x + 12, y, ctx);
        return;
    }
    for (i = 0; i < 2; i++) { // the common drop and the rare one
        if (!info.drop[i].code) {
            continue;
        }
        MenuDrawStr(BestWord(P_BESTIARY_COMMON + i, i ? "Rare" : "Common"),
                    x + 12, y, ctx);
        BestiaryDrawDrop(&info.drop[i], 0x10 + i, x + 108, y, w - 138, ctx);
        y += 16;
    }
}
#endif

void MenuDraw(void) {
    u8 padding[32];
    s32 x, y;
    Primitive* prim;
    Accessory* acc;
    Equipment* equip;
    MenuContext* menu;
    s16 swap;
    s32 cy;
    s32 cx;
    s16 r0, g0, b0;
    s16 r1, g1, b1;
    s32 var_a1;
    s32 cursorXMovement;
    s32 equipIndex;
    s32 cw;
    s32 ch;
    s32 flag;
    s32 i, j;
    s32 new_var2;

    for (i = 0; i < NUM_MENU; i++) {
        prim = &g_PrimBuf[D_801377FC[i]];
        menu = &g_Menus[i];
        if (menu->unk1C == 2) {
            prim->drawMode = DRAW_HIDE;
            continue;
        }
        cx = menu->cursorX;
        cy = menu->cursorY;
        cw = menu->cursorW;
        ch = menu->cursorH;
        var_a1 = menu->unk14 - menu->w;
        if (var_a1 == 1) {
            var_a1 = 2;
        }
        new_var2 = -1;
        if (var_a1 == new_var2) {
            var_a1 = -2;
        }
        menu->w += var_a1 / 2;

        var_a1 = menu->unk16 - menu->h;
        if (var_a1 == 1) {
            var_a1 = 2;
        }
        if (var_a1 == -1) {
            var_a1 = -2;
        }
        menu->h += var_a1 / 2;

        x = cx + menu->w;
        y = cy + menu->h;

        if (menu->unk1C == 1) {
            menu->unk1D++;
            j = menu->unk1D; // FAKE?
            if (menu->unk1D == 16) {
                menu->unk1C = 2;
                prim->drawMode = DRAW_HIDE;
                continue;
            }
            cy += ch / 16 * menu->unk1D;
            ch -= ch / 16 * menu->unk1D;
            j = 16 - menu->unk1D;

            cursorXMovement = cw / 2 * (128 - D_800A2D80[j]) / 128;
            cx += cursorXMovement;
            cw -= cursorXMovement * 2;
        }
        if (menu->unk1C == 3) {
            menu->unk1D++;
            j = menu->unk1D; // FAKE?
            if (menu->unk1D == 16) {
                menu->unk1C = 0;
            } else {
                cursorXMovement =
                    cw / 2 * (128 - D_800A2D80[menu->unk1D]) / 128;
                cx += cursorXMovement;
                cw -= cursorXMovement * 2;
                j = 16 - menu->unk1D; // FAKE?
                var_a1 = ch / 16 * j;
                ch -= var_a1;
            }
        }
        menu->unk1.x = cx;
        menu->unk1.y = cy;
        menu->unk1.w = cw;
        menu->unk1.h = ch;
        SetPrimRect(prim, cx, cy, cw, ch);

        r0 = (s16)(g_Settings.windowColors[0] * 8) - 0x20;
        if (r0 < 0) {
            r0 = 0;
        }
        g0 = (s16)(g_Settings.windowColors[1] * 8) - 0x20;
        if (g0 < 0) {
            g0 = 0;
        }
        b0 = (s16)(g_Settings.windowColors[2] * 8) - 0x20;
        if (b0 < 0) {
            b0 = 0;
        }
        r1 = (s16)(g_Settings.windowColors[0] * 8) + 0x20;
        if (r1 > 0xFF) {
            r1 = 0xFF;
        }
        g1 = (s16)(g_Settings.windowColors[1] * 8) + 0x20;
        if (g1 > 0xFF) {
            g1 = 0xFF;
        }
        b1 = (s16)(g_Settings.windowColors[2] * 8) + 0x20;
        if (b1 > 0xFF) {
            b1 = 0xFF;
        }
        if (g_StageId >= STAGE_RNO0 && g_StageId < STAGE_MAD) {
            swap = r0;
            r0 = r1;
            r1 = swap;
            swap = g0;
            g0 = g1;
            g1 = swap;
            swap = b0;
            b0 = b1;
            b1 = swap;
        }
        prim->r0 = r0;
        prim->g0 = g0;
        prim->b0 = b0;

        prim->r1 = r0;
        prim->g1 = g0;
        prim->b1 = b0;

        prim->r2 = r1;
        prim->g2 = g1;
        prim->b2 = b1;

        prim->r3 = r1;
        prim->g3 = g1;
        prim->b3 = b1;
        prim->priority = menu->otIdx;
        prim->drawMode = DRAW_DITHERING | DRAW_MENU;

        // draw the white window border
#ifdef PLATFORM_PSYZ
        if (i == MENU_DG_BG) { // the status page: a background, no border
            goto no_border;
        }
#endif
        MenuDrawLine(cx, cy, cx, cy + ch - 1, i + 1);
        MenuDrawLine(cx, cy, cx + cw - 1, cy, i + 1);
        MenuDrawLine(cx + cw - 1, cy, cx + cw - 1, cy + ch - 1, i + 1);
        MenuDrawLine(cx, cy + ch - 1, cx + cw - 1, cy + ch - 1, i + 1);
#ifdef PLATFORM_PSYZ
    no_border:
#endif

        switch (i) {
        case MENU_DG_MAIN:
            func_800F6568(menu);
            func_800F8754(menu, x, y);
            break;
        case MENU_DG_BG:
            MenuDrawStats(1);
            break;
        case MENU_DG_EQUIP_OVERVIEW:
            MenuDrawStats(2);
            equipIndex = g_Status.equipment[LEFT_HAND_SLOT];
            equip = &g_EquipDefs[equipIndex];
#ifdef PLATFORM_PSYZ
            DrawEquippedName(equip->name, 0, equip->isConsumable, menu);
#else
            MenuDrawStr(equip->name, 112, EQ_TEXT_Y(0), menu);
#endif
            DrawConsumableCount(equipIndex, LEFT_HAND_SLOT, menu);
            LoadEquipIcon(equip->icon, equip->iconPalette, 0x10);

            equipIndex = g_Status.equipment[RIGHT_HAND_SLOT];
            equip = &g_EquipDefs[equipIndex];
#ifdef PLATFORM_PSYZ
            DrawEquippedName(equip->name, 1, equip->isConsumable, menu);
#else
            MenuDrawStr(equip->name, 112, EQ_TEXT_Y(1), menu);
#endif
            DrawConsumableCount(equipIndex, RIGHT_HAND_SLOT, menu);
            flag = equip->itemCategory == 5;
            LoadEquipIcon(equip->icon, equip->iconPalette, 0x11);

            for (j = 0; j < 5; j++) {
                acc = &g_AccessoryDefs[g_Status.equipment[j + 2]];
#ifdef PLATFORM_PSYZ
                DrawEquippedName(acc->name, j + 2, false, menu);
#else
                MenuDrawStr(acc->name, 112, EQ_TEXT_Y(j + 2), menu);
#endif
                LoadEquipIcon(acc->icon, acc->iconPalette, j + 0x12);
            }
#ifdef PLATFORM_PSYZ
            if (POCKET_SHOWN()) {
                equip = &g_EquipDefs[g_QuickItem];
                MenuDrawStr(PocketLabel(), POCKET_X, EQ_TEXT_Y(0), menu);
                PocketName(equip->name, menu);
                if (g_QuickItem) {
                    DrawConsumableCount(g_QuickItem, QUICK_SLOT, menu);
                }
                LoadEquipIcon(equip->icon, equip->iconPalette,
                              0x10 + QUICK_SLOT);
            }
#endif

            for (j = 0; j < EQUIP_ROWS; j++) {
                if ((j == 0 || j == 1) && flag) {
                    if (j == 0) {
                        func_800F892C(j + 0x10, MENU_X(0x5E, 123),
                                      EQ_ICON_Y(j) + 6, menu);
                    }
#ifdef PLATFORM_PSYZ
                } else if (j == QUICK_SLOT) {
                    if (POCKET_SHOWN()) {
                        func_800F892C(j + 0x10, POCKET_X, EQ_ICON_Y(1), menu);
                    }
#endif
                } else {
                    func_800F892C(
                        j + 0x10, MENU_X(0x5E, 123), EQ_ICON_Y(j), menu);
                }
            }
            func_800F6618(i, g_MenuStep != 0x40);
            break;
        case MENU_DG_EQUIP_SELECTOR:
            func_800F8990(menu, x, y);
            MenuStatChangesDraw();
#ifdef PLATFORM_PSYZ
            MenuDrawPageTabs(menu);
#endif
            break;
        case MENU_DG_INFO_BAR:
            func_800F5AE4(menu);
            break;
        case MENU_DG_RELICS:
            DrawRelicsMenu(menu);
            break;
        case MENU_DG_SPELLS:
            MenuSpellsDraw(menu);
            break;
        case MENU_DG_SETTINGS:
            MenuSystemDraw(menu);
            break;
        case MENU_DG_CLOAK_COLOR:
            MenuDrawAlucardCloakPreview(menu);
            MenuJosephsCloakDraw(menu);
            break;
        case MENU_DG_CFG_BUTTONS:
            MenuButtonConfigDraw(menu);
            break;
        case MENU_DG_CLOAK_LINING:
            MenuReverseCloakDraw(menu);
            break;
        case MENU_DG_CFG_SOUND:
            MenuSoundConfigDraw(menu);
            break;
        case MENU_DG_WINDOW_COLORS:
            MenuWindowColorsDraw(menu);
            break;
        case MENU_DG_TIME_ATTACK:
            MenuTimeAttackDraw(menu);
            break;
        case MENU_DG_EQUIP_SORT:
            MenuEquipSortDraw(menu);
            break;
        case MENU_DG_FAMILIARS:
#ifdef PLATFORM_PSYZ
            if (s_BestPage) { // the bestiary shares the window
                BestiaryDraw(menu);
                break;
            }
#endif
            MenuFamiliarsDraw(menu);
            break;
#if TARGET == TARGET_PSP
        case MENU_PSP_EXTRA_1:
        case MENU_PSP_EXTRA_3:
            func_psp_090ED9E0(menu);
            break;
        case MENU_PSP_EXTRA_2:
            func_psp_090EDA78(menu);
            break;
#endif
        }
    }
}

void func_800F9690(void) {
    Primitive* prim = &g_PrimBuf[D_801377FC[NUM_MENU + 0]];

#ifdef PLATFORM_PSYZ
    SetPrimRect(
        prim, MENU_X(27, 39), MENU_X(195, 201), MENU_X(28, 16), MENU_X(28, 16));
#endif
    if (D_80137608 != 0) {
        prim->drawMode = DRAW_MENU;
    } else {
        prim->drawMode = DRAW_HIDE;
    }
    if (g_Menus[MENU_DG_INFO_BAR].unk1C != 0) {
        prim->drawMode = DRAW_HIDE;
    }
}

void func_800F96F4(void) {
    Primitive* prim;
    s32 temp_a2;

    temp_a2 = g_Menus[MENU_DG_EQUIP_SELECTOR].unk1C == 0;
    prim = &g_PrimBuf[D_801377FC[NUM_MENU + 1]];

    if (D_80137844[0] && temp_a2) {
        prim->drawMode = DRAW_MENU;
        if (D_80137844[0] == 1) {
            prim->clut = 0x188;
        } else {
            D_80137844[0] -= 1;
            prim->clut = 0x181;
        }
    } else {
        prim->drawMode = DRAW_HIDE;
    }
    prim = prim->next;
    if (D_80137844[1] && temp_a2) {
        prim->drawMode = DRAW_MENU;
        if (D_80137844[1] == 1) {
            prim->clut = 0x188;
        } else {
            D_80137844[1] -= 1;
            prim->clut = 0x181;
        }
    } else {
        prim->drawMode = DRAW_HIDE;
    }
#ifdef PLATFORM_PSYZ
    // the marks of the button set instead (MenuDrawPageTabs); the stock
    // pictures stay when the atlas is off
    prim = &g_PrimBuf[D_801377FC[NUM_MENU + 1]];
    for (temp_a2 = 0; temp_a2 < 2; temp_a2++, prim = prim->next) {
        prim->x0 = prim->x2 = MENU_X(7, 40);
        prim->x1 = prim->x3 = prim->x0 + 16;
        g_PageTab[temp_a2] = prim->drawMode == DRAW_HIDE ? 0
                             : prim->clut == 0x188    ? 1
                                                      : 2;
        if (LANG_MENU_FONT_ON()) {
            prim->drawMode = DRAW_HIDE;
        } else {
            g_PageTab[temp_a2] = 0;
        }
    }
#endif
}

static void func_800F97DC(void) {
    D_8013794C = g_Pix[0];
    D_80137950 = 0x180;
    D_80137954 = 0;
}

void func_800F9808(u32 y) {
    s32 w;
    s32 i;
    u_long* oldPos;

    w = 0;
    if (y == 2) {
        w = 0x20;
    }
    y = func_800F548C(y);
    oldPos = (u_long*)D_8013794C;

    for (i = 0; i < (w + 0x100) * 16 / 2; i++) {
        *D_8013794C++ = 0;
    }

    LoadTPage(oldPos, 0, 0, 0x180, y, w + 0x100, 16);
}

void func_800F98AC(const char* str, u32 y) {
    s32 x;
    s32 i;
    u8* bitmap;
    u32 ch16;

    x = 0;
    if (y & 0x100) {
        x = 0x40;
    }
    y = func_800F548C(y);

    while (*str != 0) {
        // Loads a big-endian u16 from str.
        // This is connected to shift-jis.
        ch16 = *str++ << 8;
        ch16 += *str++;
        bitmap = (u8*)func_80106A28(ch16, 0);
        for (i = 0; i < 0x60; i++) {
            D_8013794C[i] = *bitmap++;
        }
        LoadTPage(
            (u_long*)D_8013794C, 0, 0, D_80137950 + x, D_80137954 + y, 12, 16);
        D_8013794C += 0x60;
        x += 3;
    }
}

#if REGION != REGION_JP
#ifdef PLATFORM_PSYZ
// The save and memory card box (func_800F9D88) draws its text in the agreed
// serif menu font (Lang_SerifGlyph: the cells of the shop and the dialogue, en
// and uk) instead of the wide 12x16 BIOS glyphs; the BIOS glyph for a code with
// no cell.
static s32 g_SaveBoxSerif;
#endif
void func_800F99B8(const char* str, u32 y, bool arg2) {
    // See src/st/blit_char.h
    const u16 DOUBLE_SPACE = 0x8140;
    const u16 RIGHT_DOUBLE_QUOTATION_MARK = 0x8168;

    const s32 FontWidth = 12;
    const s32 FontHeight = 16;
    s32 ch16;
    u8* var_a2;
    s32 var_a3;
    u8 ch;
    s32 var_s2;
    s32 var_s3;
    s32 var_s4;
    s32 x;
    s32 i, j;
    u8* dest_addr;

    if (arg2 == 0) {
        var_s4 = 0x90;
    } else {
        var_s4 = 0x3C;
    }
#ifdef PLATFORM_PSYZ
    // a relic name of the left column may be 132 px wide (texels 0..132
    // of its page); the right column moves to texels 132..252
    // (RELIC_* in DrawRelicsMenu; a sprite edge at 256 wraps to u 0)
    if (arg2 && !(y & 0x200)) {
        var_s4 = 0x42;
    }
    // 0x400: the long name alone in its row (RELIC_LONG, func_800F9E18)
    if (g_Lang && arg2 && (y & 0x400)) {
        var_s4 = RELIC_LONG_W / 2;
    }
    y &= ~0x400;
#endif
    for (i = 0; i < var_s4 * FontHeight; i++) {
        D_8013794C[i] = 0;
    }
    var_s3 = 0;
    x = 0;
    if (y & 0x100) {
        x = 0x40;
    }
    if (y & 0x200) {
        x += 0x20;
#ifdef PLATFORM_PSYZ
        if (arg2) {
            x += 1; // 132 texels
        }
#endif
        y &= ~0x200;
    }
    y = func_800F548C(y);
    while (*str != 0) {
        var_s2 = 0;
        ch = *str++;
        if ('a' <= ch && ch <= 'z') {
            ch16 = ch + 0x8220;
        } else if ('A' <= ch && ch <= 'Z') {
            ch16 = ch + 0x821F;
        } else if (ch == ' ') {
            ch16 = DOUBLE_SPACE;
            var_s2 = 2;
        } else {
            // load ch16 as a big-endian value corresponding with shift-jis
            ch16 = ch << 8;
            ch16 += *str++;
            if (ch16 == RIGHT_DOUBLE_QUOTATION_MARK) {
                str += 2;
            }
            if (ch16 == DOUBLE_SPACE) {
                ch = ' ';
                var_s2 = 2;
            }
        }
#ifdef PLATFORM_PSYZ
        var_a2 = g_SaveBoxSerif ? Lang_SerifGlyph(ch < 0x80 ? ch : ch16) : NULL;
        if (!var_a2)
#endif
            var_a2 = func_80106A28(ch16, 0);
        while (1) {
            if (ch == ' ') {
                break;
            }
            for (i = 0; i < FontHeight; i++) {
                // probably fake, i think var_a2 is a 2d array like [6][??]
                if (var_a2[i * FontWidth / 2] != 0) {
                    break;
                }
            }
            if (i != FontHeight) {
                break;
            }
            for (i = 0; i < FontHeight; i++) {
                dest_addr = &var_a2[i * FontWidth / 2];
                // Effectively shift everything down an index
                for (j = 0; j < 5; j++) {
                    dest_addr[0] = dest_addr[1];
                    dest_addr += 1;
                }
                // Set last index to 0
                *dest_addr = 0;
            }
        }
        for (i = 0, var_a3 = 0; i < FontHeight; i++) {
            for (j = 0; j < FontWidth / 2; j++) {
                // similar to above comment, this could be var_a2[i][j]
                if ((var_a2[i * FontWidth / 2 + j] != 0) && (var_a3 < j)) {
                    var_a3 = j;
                }
            }
        }
        for (i = 0; i < FontHeight; i++) {
            if (var_a2[i * FontWidth / 2 + var_a3] & 0xF0) {
                break;
            }
        }
        if (i != FontHeight) {
            var_a3 += 1;
        }
        if (var_a3 < FontWidth / 2) {
            var_a3 += 1;
        }
#ifdef PLATFORM_PSYZ
        // the 12-texel cell is clipped at the right edge (or it would
        // spill into the next row); its ink ends var_a3 bytes in, so a
        // name as wide as the column still shows whole
        if (var_s3 + FontWidth / 2 > var_s4) {
            for (i = 0; i < FontHeight; i++) {
                for (j = 0; j < var_s4 - var_s3; j++) {
                    D_8013794C[i * var_s4 + var_s3 + j] =
                        var_a2[i * FontWidth / 2 + j];
                }
            }
            break;
        }
#endif
        for (i = 0; i < FontHeight; i++) {
            dest_addr = &D_8013794C[i * var_s4 + var_s3];
            *dest_addr++ = *var_a2++;
            *dest_addr++ = *var_a2++;
            *dest_addr++ = *var_a2++;
            *dest_addr++ = *var_a2++;
            *dest_addr++ = *var_a2++;
            *dest_addr++ = *var_a2++;
        }
        var_s3 += var_a3 + var_s2;
        if (var_s3 >= var_s4) {
            break;
        }
    }

#ifdef PLATFORM_PSYZ
    if (arg2) {
        s_RelicInk = MIN(var_s3, var_s4) * 2;
    }
#endif
    LoadTPage((u_long*)D_8013794C, 0, 0, D_80137950 + x, D_80137954 + y,
              var_s4 * 2, 0x10);
    D_8013794C += var_s4 * FontHeight;
}
#endif

#ifdef PLATFORM_PSYZ
// the text of the row under the cursor, drawn as an item description (one
// line of 288 px; ua_items.json / es_items.json SHOP_DESC)
static void SpellInfoText(void) {
    int move = g_MenuNavigation.cursorSpells - D_801375DC;
    u8 id;

    if (move == SPELL_MOVES) { // the High Jump row
        ShowText(g_RelicDefs[RELIC_GRAVITY_BOOTS].desc, 2);
        return;
    }
    if (move >= 0) {
        ShowText(move == 0 ? LANG_SJIS("Shield Rod and a shield． And more．")
                           : LANG_SJIS("Some weapons have a special move．"),
                 2);
        return;
    }
    id = SPELL_AT(g_MenuNavigation.cursorSpells);
    id ^= SPELL_FLAG_KNOWN;
    ShowText(g_SpellDefs[id].description, 2);
}
#endif

void func_800F9D40(const char* str, u32 y, bool arg2) {
    if (arg2) {
        D_8013794C = g_Pix[2];
    }

    D_80137950 = 0;
    D_80137954 = 0x100;
    func_800F98AC(str, y);
}

#if REGION != REGION_JP
void func_800F9D88(const char* str, u32 y, bool arg2) {
    if (arg2) {
        D_8013794C = g_Pix[2];
    }
    D_80137950 = 0;
    D_80137954 = 0x100;
#ifdef PLATFORM_PSYZ
    g_SaveBoxSerif = 1;
#endif
#if VERSION < VER_US
    func_800F99B8(str, y, true);
#else
    func_800F99B8(str, y, false);
#endif
#ifdef PLATFORM_PSYZ
    g_SaveBoxSerif = 0;
#endif
}
#endif

void func_800F9DD0(const char* src, char* dst) {
    s32 i;

#ifdef PLATFORM_PSYZ
    // the whole name: a uk name can have more than 16 two-byte letters
    // (Темна метаморфоза has 17), which the PS1 loop cut off. An odd length
    // gets an ASCII space, so the full-width spaces after it stay pairs.
    for (i = 0; *src; i++) {
        *dst++ = *src++;
    }
    if (i & 1) {
        *dst = ' ';
    }
    return;
#endif
    for (i = 0; i < 16; i++) {
        if (*src == 0)
            break;
        *dst++ = *src++;
        *dst++ = *src++;
    }
}

#if REGION != REGION_JP
void func_psp_091040A0(u_long** gfxBank);
#if VERSION < VER_US
void func_800F9E18(s32 arg0) {
    const int ItemsPerRow = 2;
#ifdef PLATFORM_PSYZ
    char buffer[64]; // uk relic names take 2 bytes per letter
#else
    char buffer[38];
#endif
    s32 nHalfScreenSize = arg0 * 5;
    s32 nItems = nHalfScreenSize + 5;
    s32 i;

    for (i = nHalfScreenSize; i < nItems; i++) {
        strcpy(buffer, g_RelicDefs[i * ItemsPerRow + 0].name);
        if ((i & 1) == 0) {
            func_800F99B8(buffer, (i / ItemsPerRow) + 0x80, true);
        } else {
            func_800F99B8(buffer, (i / ItemsPerRow) + 0x103, true);
        }

        strcpy(buffer, g_RelicDefs[i * ItemsPerRow + 1].name);
        if ((i & 1) == 0) {
            func_800F99B8(buffer, (i / ItemsPerRow) + 0x280, true);
        } else {
            func_800F99B8(buffer, (i / ItemsPerRow) + 0x303, true);
        }
    }
}
#else
void func_800F9E18(s32 arg0) {
    const int ItemsPerRow = 2;
#ifdef PLATFORM_PSYZ
    char buffer[64]; // uk relic names take 2 bytes per letter
#else
    char buffer[38];
#endif
    s32 nHalfScreenSize = arg0 * 5;
    s32 i = (arg0 * 5) + 5;
    s32 nItems = i;

    static RECT D_800A2D90 = {0x180, 0x30, 0x80, 0x80};

    if (arg0 == 0) {
        ClearImage(&D_800A2D90, 0, 0, 0);
        DrawSync(0);
    }

#if TARGET == TARGET_PSP
    D_psp_0914A388[3] = GetLang(
        NULL, D_psp_0914A0D0, D_psp_09149E90, D_psp_0914A248, D_psp_09149FB0);
    if (D_psp_0914A388[3] != NULL) {
        func_psp_091040A0(D_psp_0914A388);
    }
#endif

    for (i = nHalfScreenSize; i < nItems; i++, nHalfScreenSize++) {
#ifdef PLATFORM_PSYZ
        // uk: the long name fills its row; its right neighbour goes to the
        // spare row (RELIC_LONG in DrawRelicsMenu)
        if (g_Lang && i == RELIC_LONG / ItemsPerRow) {
            strcpy(buffer, g_RelicDefs[RELIC_LONG].name);
            func_800F99B8(buffer, (i / ItemsPerRow + 0x80) | 0x400, true);
            s_RelicNameWidth[RELIC_LONG] = s_RelicInk;
            strcpy(buffer, g_RelicDefs[RELIC_LONG + 1].name);
            func_800F99B8(buffer, RELIC_SPARE_Y, true);
            s_RelicNameWidth[RELIC_LONG + 1] = s_RelicInk;
            continue;
        }
#endif
        strcpy(buffer, g_RelicDefs[i * ItemsPerRow + 0].name);
        if ((nHalfScreenSize & 1) == 0) {
            func_800F99B8(buffer, (nHalfScreenSize / ItemsPerRow) + 0x80, true);
        } else {
            func_800F99B8(
                buffer, (nHalfScreenSize / ItemsPerRow) + 0x103, true);
        }

#ifdef PLATFORM_PSYZ
        s_RelicNameWidth[i * ItemsPerRow] = s_RelicInk;
#endif
        strcpy(buffer, g_RelicDefs[i * ItemsPerRow + 1].name);
        if ((nHalfScreenSize & 1) == 0) {
            func_800F99B8(
                buffer, (nHalfScreenSize / ItemsPerRow) + 0x280, true);
        } else {
            func_800F99B8(
                buffer, (nHalfScreenSize / ItemsPerRow) + 0x303, true);
        }
#ifdef PLATFORM_PSYZ
        s_RelicNameWidth[i * ItemsPerRow + 1] = s_RelicInk;
#endif
    }
}
#endif
#else
void func_800F9E18(s32 arg0) {
    const int ItemsPerRow = 2;
#ifdef FIX_UB
    // Space character used in the strcpy is 1 byte on SHIFT-JIS, but two chars
    // on UTF-8. The buffer size needs to be bigger to avoid overflows.
    char buffer[2][40];
#else
    char buffer[2][20];
#endif
    s32 nItems = (arg0 * 5) + 5;
    s32 i;

    for (i = arg0 * 5; i < nItems; i++) {
        strcpy(buffer, "　　　　　　　　　　　　　　　　　　　　　");
        func_800F9DD0(g_RelicDefs[i * ItemsPerRow + 0].name, buffer[0]);
        func_800F9DD0(g_RelicDefs[i * ItemsPerRow + 1].name, buffer[1]);
        if ((i % ItemsPerRow) == 0) {
            func_800F98AC(buffer, i / ItemsPerRow + 0x80);
        } else {
            func_800F98AC(buffer, i / ItemsPerRow + 0x103);
        }
    }
}
#endif

void func_800F9F40(void) {
#ifdef FIX_UB
    // Space character used in the strcpy is 1 byte on SHIFT-JIS, but two chars
    // on UTF-8. The buffer size needs to be bigger to avoid overflows.
    char buffer[64];
#else
    char buffer[38];
#endif
    u8 spellId;
    s32 i;

    for (i = 0; i < NUM_SPELLS; i++) {
        spellId = SPELL_AT(i);
        if (spellId & 0x80) {
            spellId ^= 0x80;
#ifdef PLATFORM_PSYZ
            // Shift-JIS full-width spaces (the literal is UTF-8 here, whose
            // bytes after the name drew as garbage): 20 clear the 240 px row
            for (s32 j = 0; j < 40; j += 2) {
                buffer[j] = 0x81;
                buffer[j + 1] = 0x40;
            }
            buffer[40] = 0;
#else
            strcpy(buffer, "　　　　　　　　　　　　　　　　　　　　　");
#endif
            func_800F9DD0(g_SpellDefs[spellId].name, buffer);
            ShowText(buffer, 0x80 + i);
        }
    }
}

// original name: PSX_cursor_up_down
void MenuHandleCursorInput(s32* nav, u8 nOptions, u32 type) {
    const int ItemsPerPage = 12;
    s32 limit;
    u8 prevCursor = *nav;

    switch (type) {
    case 3:
        if (g_pads[0].repeat & PAD_UP) {
            if (*nav) {
                *nav -= 1;
            }
        }
        if (g_pads[0].repeat & PAD_DOWN) {
            if (*nav != nOptions - 1) {
                *nav += 1;
            }
        }
        break;
    case 0:
        if (g_pads[0].repeat & PAD_UP) {
            *nav -= 1;
            if (*nav == -1) {
                *nav = nOptions - 1;
            }
        }
        if (g_pads[0].repeat & PAD_DOWN) {
            *nav += 1;
            if (*nav == nOptions) {
                *nav = 0;
            }
        }
        break;
    case 4:
        if (g_pads[0].repeat & PAD_LEFT) {
            if (*nav) {
                *nav -= 1;
            }
        }
        if (g_pads[0].repeat & PAD_RIGHT) {
            if (*nav != nOptions - 1) {
                *nav += 1;
            }
        }
        break;
    case 5:
        if (g_pads[0].repeat & PAD_LEFT) {
            *nav -= 1;
            if (*nav == -1) {
                *nav = nOptions - 1;
            }
        }
        if (g_pads[0].repeat & PAD_RIGHT) {
            *nav += 1;
            if (*nav == nOptions) {
                *nav = 0;
            }
        }
        break;
    case 1:
    case 2:
        if (g_pads[0].repeat & PAD_UP) {
            if (*nav >= 2) {
                *nav -= 2;
            }
        }
        if (g_pads[0].repeat & PAD_DOWN) {
            if (*nav == nOptions - 2) {
                if (*nav & 1) {
                    *nav += 1;
                }
            }
            if (*nav < nOptions - 2) {
                *nav += 2;
            }
        }
        if (g_pads[0].repeat & (PAD_LEFT | PAD_RIGHT)) {
            *nav ^= 1;
            if (*nav == nOptions) {
#ifdef PLATFORM_PSYZ
                // port: the lone last item of the left column moves to the
                // last item of the right column, one row up.
                *nav = nOptions >= 3 ? nOptions - 2 : nOptions - 1;
#else
                *nav ^= 1;
#endif
            }
        }
        if (type == 2) {
            if (g_pads[0].repeat & PAD_L1) {
                if (*nav >= ItemsPerPage) {
                    *nav -= ItemsPerPage;
                    g_Menus[MENU_DG_EQUIP_SELECTOR].unk16 += 0x48;
                    if (g_Menus[MENU_DG_EQUIP_SELECTOR].unk16 > 0) {
                        g_Menus[MENU_DG_EQUIP_SELECTOR].unk16 = 0;
                    }
                } else {
                    *nav = 0;
                    g_Menus[MENU_DG_EQUIP_SELECTOR].unk16 = 0;
                }
            }
            if (g_pads[0].repeat & PAD_R1) {
                if (*nav < nOptions - ItemsPerPage) {
                    *nav += ItemsPerPage;
                    g_Menus[MENU_DG_EQUIP_SELECTOR].unk16 -= 0x48;
                    limit = ((nOptions - 1) / 2 - 5) * -ItemsPerPage;
                    if (g_Menus[MENU_DG_EQUIP_SELECTOR].unk16 < limit) {
                        g_Menus[MENU_DG_EQUIP_SELECTOR].unk16 = limit;
                    }
                } else {
                    *nav = nOptions - 1;
                    if (nOptions > ItemsPerPage) {
                        g_Menus[MENU_DG_EQUIP_SELECTOR].unk16 =
                            ((nOptions - 1) / 2 - 5) * -ItemsPerPage;
                    }
                }
            }
        }
        break;
    }

    if (prevCursor != *nav) {
        PlaySfx(SFX_UI_MOVE);
    }
}

void func_800FA3C4(s32 cursorIndex, s32 arg1, s32 arg2) {
    s32 limit;
    s32 x0, y0;
    s32 a, b; // quotient and remainder of cursorIndex / 2

    MenuContext* menu = &g_Menus[MENU_DG_EQUIP_SELECTOR];

    if (menu->unk1C) {
        return;
    }
    a = cursorIndex & 1;
    b = cursorIndex / 2;
    x0 = (a * 0xA8) + 0x28;
    limit = -(menu->unk16 / 12);
#ifdef PLATFORM_PSYZ
    // port: the list scrolls one row early. The cursor stops on the second
    // visible row from the edge while more rows are past that edge.
    {
        s32 rows = menu->cursorH / 12;
        s32 top = (func_800FD6C4(D_801375CC) + 1) / 2 - rows; // last top row

        while (b < limit + 1 && limit > 0) {
            menu->unk16 += 12;
            limit--;
        }
        while (b > limit + rows - 2 && limit < top) {
            menu->unk16 -= 12;
            limit++;
        }
        y0 = (b - limit) * 12 + menu->cursorY + 1;
    }
#else
    if (b < limit) {
        // Below some limit
        menu->unk16 += 12;
        y0 = menu->cursorY + 1;
    } else if (b >= limit + menu->cursorH / 12) {
        // Beyond that limit, on the other side
        menu->unk16 -= 12;
        y0 = (menu->cursorY + 1) + (menu->cursorH / 12 - 1) * 12;
    } else {
        // Somewhere in between
        y0 = (b - limit) * 12 + menu->cursorY + 1;
    }
#endif

    if (D_801375CC == EQUIP_HAND) {
        g_MenuNavigation.scrollEquipType[EQUIP_HAND] = menu->unk16;
    } else {
        g_MenuNavigation.scrollEquipType[EQUIP_HEAD + D_801375D4] = menu->unk16;
    }
    if (arg2) {
#ifdef PLATFORM_PSYZ
        // port: a red bar under the name, as the red bars of the other lists,
        // not a white frame over the cells. It ends 2 px before the count.
        // the columns of func_800F8990: the 4:3 window starts at x 36
        // and its columns are 148 apart; the count tens start 104 past x0
        x0 = menu->cursorX + MENU_X(0x28, 39) + a * MENU_X(0xA8, 148);
        if (!arg1) {
            func_800F5E68(menu, 0, x0, y0, MENU_X(0x76, 102), 0xB, 0, 1);
            return;
        }
#endif
        if (!arg1) {
            MenuDrawLine(x0, y0, x0 + 0x70, y0, 0);
            MenuDrawLine(x0, y0, x0, y0 + 0xB, 0);
            MenuDrawLine(x0 + 0x70, y0, x0 + 0x70, y0 + 0xB, 0);
            MenuDrawLine(x0, y0 + 0xB, x0 + 0x70, y0 + 0xB, 0);
        } else {
            MenuDrawLine(x0, y0, x0 + 0x70, y0 + 0xB, 0);
            MenuDrawLine(x0, y0 + 0xB, x0 + 0x70, y0, 0);
        }
    }
}

void MenuEquipHandlePageScroll(s32 arg0) {
    const int ItemsPerPage = 12;
    s16 limit;
    s32 nItems;
    s32* cursorIndex;

    MenuContext* menu = &g_Menus[MENU_DG_EQUIP_SELECTOR];

    if (D_801375CC == EQUIP_HAND) {
        cursorIndex = &g_MenuNavigation.cursorHandEquipType;
#ifdef PLATFORM_PSYZ
        if (g_QuickMode) {
            cursorIndex = &s_QuickNav; // the Pocket's own list
        }
#endif
    } else {
        cursorIndex = &g_MenuNavigation.cursorEquipType[D_801375D4];
    }

    nItems = func_800FD6C4(D_801375CC);
#ifdef PLATFORM_PSYZ
    s32 previous = *cursorIndex;
#endif
    if (arg0 != 0) {
        if (g_pads[0].repeat & PAD_L1) {
            if (*cursorIndex >= ItemsPerPage) {
                *cursorIndex -= ItemsPerPage;
                menu->unk16 += 0x48;
                if (menu->unk16 > 0) {
                    menu->unk16 = 0;
                }
                if (D_80137844[0] != 0) {
                    D_80137844[0] = 5;
                }
            } else {
                *cursorIndex = 0;
                menu->unk16 = 0;
            }
        }
        if (g_pads[0].repeat & PAD_R1) {
            if (*cursorIndex < nItems - ItemsPerPage) {
                *cursorIndex += ItemsPerPage;
                menu->unk16 -= 0x48;
                if (menu->unk16 < ((nItems - 1) / 2 - 5) * -ItemsPerPage) {
                    menu->unk16 = ((nItems - 1) / 2 - 5) * -ItemsPerPage;
                }
                if (D_80137844[1] != 0) {
                    D_80137844[1] = 5;
                }
            } else {
                *cursorIndex = nItems - 1;
                if (nItems > ItemsPerPage) {
                    menu->unk16 = ((nItems - 1) / 2 - 5) * -ItemsPerPage;
                }
            }
        }
    }
#ifdef PLATFORM_PSYZ
    if (s_EquipSort.n) {
        *cursorIndex = Eqs_Fix(&s_EquipSort, previous, *cursorIndex);
    }
#endif
    func_800FA3C4(*cursorIndex, 0, 0);
}

// If you use both attack buttons at once, see if something special
// happens. Applies to Shield Rod + Shield, or dual Heaven Swords
void CheckWeaponCombo(void) {
    s32 i;

    u32 handFlag = 0x80000000; // right hand

    s32 leftHand = g_Status.equipment[LEFT_HAND_SLOT];
    s32 rightHand = g_Status.equipment[RIGHT_HAND_SLOT];

    u32 combo =
        g_EquipDefs[leftHand].comboSub & g_EquipDefs[rightHand].comboMain;

    if (combo != 0) {
        handFlag = 0;
    }

    combo |= g_EquipDefs[leftHand].comboMain & g_EquipDefs[rightHand].comboSub;

#ifdef PLATFORM_PSYZ
    if (combo & g_EquipDefs[WOODLAND_SPELL].comboSub) {
        D_8013AEE4 = handFlag + WOODLAND_SPELL;
        return;
    }
#endif
    if (combo != 0) {
        for (i = 0xAA; i < 0xD9; i++) {
            if (combo & g_EquipDefs[i].comboSub) {
                D_8013AEE4 = handFlag + i;
                return;
            }
        }
    }
    D_8013AEE4 = 0;
}

bool LoadWeaponPrg(s32 equipIndex) {
    s32 equipId;
    s32 weaponId;

    equipId = g_Status.equipment[equipIndex];
    if (g_Status.equipment[ARMOR_SLOT] == ITEM_AXE_LORD_ARMOR) {
        equipId = 0xD8;
    }

    weaponId = g_EquipDefs[equipId].weaponId;
    if (weaponId == g_EquippedWeaponIds[equipIndex] || weaponId == 0xFF) {
        return 1;
    }

    if (g_UseDisk) {
        if (g_IsUsingCd) {
            return 0;
        }
        g_CdStep = CdStep_LoadInit;
        g_LoadFile = CdFile_Weapon0 + equipIndex;
    } else {
        if (LoadFileSim(weaponId, SimFileType_Weapon0Prg + equipIndex) < 0) {
            return 0;
        }
        if (LoadFileSim(weaponId, SimFileType_Weapon0Chr + equipIndex) < 0) {
            return 0;
        }
    }
    g_EquippedWeaponIds[equipIndex] = weaponId;
    return 1;
}

void InitWeapon(s32 itemSlot) {
    // Called twice every time the in-game menu is closed.
    // It will be called twice, with LEFT_HAND_SLOT and then RIGHT_HAND_SLOT

    void (*loadWeaponPalette)(s32);
    s32 i;
    Entity* entity;
    u16 entityId;

    u32 equipId = g_Status.equipment[itemSlot];

    // Having the Axe Lord Armor equipped will not load any normal weapon
    if (g_Status.equipment[ARMOR_SLOT] == ITEM_AXE_LORD_ARMOR) {
        equipId = 0xD8;
    }

    // Do not re-load the same weapon
    if (equipId == g_PrevEquippedWeapons[itemSlot]) {
        return;
    }

    // Assign the right palette to the weapon graphics
    if (itemSlot == LEFT_HAND_SLOT) {
        loadWeaponPalette = D_8017A000.LoadWeaponPalette;
    } else {
        loadWeaponPalette = D_8017D000.LoadWeaponPalette;
    }
    loadWeaponPalette(g_EquipDefs[equipId].palette);

    // Destroy any entity spawned by the previously equipped weapon.
    // 0xE0-0xEF: weapon0 (left hand) entities
    // 0xF0-0xFF: weapon1 (right hand) entities
    entity = g_Entities;
    for (i = 0; i < STAGE_ENTITY_START; i++) {
        entityId = entity->entityId;
        if (entityId >= itemSlot * 16 + WEAPON_0_START &&
            entityId <= itemSlot * 16 + WEAPON_0_END) {
            DestroyEntity(entity);
        }
        if (entityId >= WEAPON_0_START + 8 && entityId < WEAPON_0_START + 14) {
            DestroyEntity(entity);
        }
        if (entityId >= WEAPON_1_START + 8 && entityId < WEAPON_1_START + 14) {
            DestroyEntity(entity);
        }
        entity++;
    }
}

// original name: servant_work_clear
void ServantWorkClear(void) {
    s32 i;
    Entity* entity;

    entity = &g_Entities[4];
    for (i = 4; i < STAGE_ENTITY_START; i++, entity++) {
        u16 entityID = entity->entityId;
        if (entityID >= 0xD0 && entityID < 0xE0) {
            DestroyEntity(entity);
        }
    }
}

void MenuHide(s32 menuDialogue) {
    g_Menus[menuDialogue].unk1C = 1;
    g_Menus[menuDialogue].unk1D = 0;
}

static void MenuShow(s32 menuDialogue) {
    g_Menus[menuDialogue].unk1C = 3;
    g_Menus[menuDialogue].unk1D = 0;
}

void func_800FABEC(s32 menuDialogue) { g_Menus[menuDialogue].unk1C = 0; }

void func_800FAC0C(s32 menuDialogue) { g_Menus[menuDialogue].unk1C = 2; }

void func_800FAC30(void) {
    D_80137844[0] = 0;
    D_80137844[1] = 0;
}

void func_800FAC48(void) {
    ClearImage(&g_Vram.D_800ACD90, 0, 0, 0);
    ClearImage(&g_Vram.D_800ACDC8, 0, 0, 0);
}

void func_800FAC98(void) { func_800F9808(2); }

bool func_800FACB8(void) {
    if (g_pads[0].tapped & PAD_R2) {
        g_MenuNavigation.cursorEquip++;
        if (g_MenuNavigation.cursorEquip == EQUIP_ROWS) {
            g_MenuNavigation.cursorEquip = 0;
        }
        return true;
    }
    if (g_pads[0].tapped & PAD_L2) {
        g_MenuNavigation.cursorEquip--;
        if (g_MenuNavigation.cursorEquip == -1) {
            g_MenuNavigation.cursorEquip = EQUIP_ROWS - 1;
        }
        return true;
    }
    return false;
}

void func_800FAD34(const char* str, u8 count, u16 equipIcon, u16 palette) {
    D_80137608 = 0;
    func_800F9808(2);

    if (!count) {
        return;
    }
    D_80137608 = 1;
    ShowText(str, 2);
    LoadEquipIcon(equipIcon, palette, 0x1F);
}

#ifdef PLATFORM_PSYZ
static int s_PocketHintMode; // easy_spells at the last draw of the hint

// The line of the empty Pocket slot: the inputs that use the item, with the
// player's Pocket button (Shift-JIS as ShowText reads it)
// a button's name, appended in the Shift-JIS that ShowText reads
static void PutMark(char* line, size_t size, u8 mark) {
    // the PS face marks are shapes with no letters: the Shift-JIS shapes of
    // the ROM font (square, circle, cross, triangle)
    static const char* const face[] = {
        "\x81\xA0", "\x81\x9B", "\x81\x7E", "\x81\xA2"};
    const char* s = Buttons_Name(mark);
    char name[16];
    int n = 0;

    for (; s && *s && n < 12; s++) {
        if (*s >= '0' && *s <= '9') { // a full width digit
            name[n++] = (char)0x82;
            name[n++] = (char)(0x4F + *s - '0');
        } else {
            name[n++] = *s;
        }
    }
    name[n] = 0;
    strncat(line, n ? name : face[mark & 3],
            size - strlen(line) - 1);
}

static const char* PocketHint(void) {
    static char line[96];
    u8 marks[2];

    s_PocketHintMode = g_EasySpells;
    SimpleSpells_ItemMarks(marks);
    snprintf(line, sizeof(line), "%s", LANG_SJIS("Food or card： "));
    PutMark(line, sizeof(line), marks[0]);
    if (!g_EasySpells) { // Pocket alone, or with the item button
        strncat(line, LANG_SJIS("， or "), sizeof(line) - strlen(line) - 1);
        PutMark(line, sizeof(line), marks[0]);
    }
    strncat(line, LANG_SJIS("＋"), sizeof(line) - strlen(line) - 1);
    PutMark(line, sizeof(line), marks[1]);
    return line;
}
#endif

void func_800FADC0(void) {
    s32 cursorEquip;

#ifdef PLATFORM_PSYZ
    if (IS_QUICK_SLOT()) {
        func_800FAD34(g_QuickItem ? g_EquipDefs[g_QuickItem].description
                                  : PocketHint(),
                      1, g_EquipDefs[g_QuickItem].icon,
                      g_EquipDefs[g_QuickItem].iconPalette);
        return;
    }
#endif
    if (g_MenuNavigation.cursorEquip < 2) {
        cursorEquip = g_Status.equipment[g_MenuNavigation.cursorEquip];
        func_800FAD34(g_EquipDefs[cursorEquip].description, 1,
                      g_EquipDefs[cursorEquip].icon,
                      g_EquipDefs[cursorEquip].iconPalette);
    } else {
        cursorEquip = g_Status.equipment[g_MenuNavigation.cursorEquip];
        func_800FAD34(g_AccessoryDefs[cursorEquip].description, 1,
                      g_AccessoryDefs[cursorEquip].icon,
                      g_AccessoryDefs[cursorEquip].iconPalette);
    }
}

void func_800FAE98(void) {
    func_800FADC0();
    g_MenuStep = MENU_STEP_EQUIP;
}

void func_800FAEC4(s32* cursor, u8 count, const char* str, u16 icon, u16 pal) {
    g_IsSelectingEquipment = 0;
    func_800FAC98();
    func_800FAD34(str, count, icon, pal);
    g_MenuStep++;
}

// original name: PSX_equip_id_init
#ifdef PLATFORM_PSYZ
static bool func_800FB1EC(s32 arg0);

static bool EquipSortRebuild(bool hand) {
    u8* order = GetEquipOrder(D_801375CC);
    u8* count = GetEquipCount(D_801375CC);
    EqsRow rows[NUM_HAND_ORDER];
    int mode = EquipSortMode();
    int n = 0;
    const bool saturn = hand && Saturn_Installed();
    const u8* ranks = mode == EQS_NAME ? Lang_EquipNameRanks(hand) : NULL;
    for (int i = 0; i < (hand ? NUM_HAND_ORDER : NUM_BODY_ITEMS); i++) {
        int id = order[i];
        if (hand ? !saturn && IS_SATURN_HAND_ITEM(id)
                 : g_AccessoryDefs[i].equipType != D_801375D4) {
            continue;
        }
        bool pinned = func_800FB1EC(id);
        if (!pinned && !count[id]) {
            continue;
        }
        rows[n++] = (EqsRow){
            .pos = i,
            .id = id,
            .cat = hand ? g_EquipDefs[id].itemCategory : 0,
            .pinned = pinned,
            .count = count[id],
            .atk = hand ? g_EquipDefs[id].attack : g_AccessoryDefs[id].attBonus,
            .def = hand ? g_EquipDefs[id].defense : g_AccessoryDefs[id].defBonus,
            .nameRank = ranks ? ranks[id] : id,
            .name = mode == EQS_NAME && !g_Lang
                        ? GetEquipmentName(D_801375CC, id) : NULL,
        };
    }
    int cells = Eqs_Build(mode | (*EquipSortReverse() ? EQS_REVERSE : 0), hand,
                          rows, n, g_Settings.equipOrderTypes, D_801375D8,
                          &s_EquipSort);
    if (hand && cells) {
        g_HandListN = cells;
    } else if (!hand) {
        g_BodyListN = cells;
    }
    return cells != 0;
}

static void EquipSortClampCursor(s32* nav, s32 size) {
    if (*nav < 0 || *nav >= size) {
        *nav = 0;
    }
    if (s_EquipSort.n) {
        *nav = Eqs_Fix(&s_EquipSort, 0, *nav);
    }
}
#endif

void func_800FAF44(bool isAccessory) {
    s32 i;
    s32* ptr;

    D_801375D8 = g_Pix[3];
    ptr = g_Pix[3];

#ifdef PLATFORM_PSYZ
    g_QuickMode = 0;
    s_EquipSort.n = g_BodyListN = 0;
#endif
    if (!isAccessory) {
#ifdef PLATFORM_PSYZ
        if (IS_QUICK_SLOT()) {
            for (i = 0; i < NUM_HAND_ORDER; i++) {
                s32 id = g_Status.equipHandOrder[i];
                if (id == 0 || (QuickItem_Eligible(id) &&
                                (g_Status.equipHandCount[id] ||
                                 id == g_QuickItem))) {
                    *ptr++ = i;
                }
            }
            g_QuickMode = 1;
            g_QuickListN = ptr - (s32*)g_Pix[3];
            g_Menus[MENU_DG_EQUIP_SELECTOR].h =
                g_Menus[MENU_DG_EQUIP_SELECTOR].unk16 = 0;
            return;
        }
        const bool saturnInstalled = Saturn_Installed();
#endif
        for (i = 0; i < NUM_HAND_ORDER; i++) {
#ifdef PLATFORM_PSYZ
            if (!saturnInstalled &&
                IS_SATURN_HAND_ITEM(g_Status.equipHandOrder[i])) {
                continue;
            }
#endif
            *ptr++ = i;
        }
#ifdef PLATFORM_PSYZ
        g_HandListN = ptr - (s32*)g_Pix[3];
#endif
        g_Menus[MENU_DG_EQUIP_SELECTOR].h =
            g_Menus[MENU_DG_EQUIP_SELECTOR].unk16 =
                g_MenuNavigation.scrollEquipType[EQUIP_HAND];
    } else {
        g_Menus[MENU_DG_EQUIP_SELECTOR].h =
            g_Menus[MENU_DG_EQUIP_SELECTOR].unk16 =
                g_MenuNavigation.scrollEquipType[EQUIP_HEAD + D_801375D4];
        for (i = 0; i < 90; i++) {
            if (g_AccessoryDefs[i].equipType == D_801375D4) {
                *ptr++ = i;
            }
        }
    }
#ifdef PLATFORM_PSYZ
    if (*EquipSortSetting() != EQS_MANUAL && EquipSortRebuild(!isAccessory)) {
        MenuContext* list = &g_Menus[MENU_DG_EQUIP_SELECTOR];
        int lastRow = MAX(0, (s_EquipSort.n + 1) / 2 - list->cursorH / 12);
        list->h = list->unk16 = MAX(-12 * lastRow, MIN(0, list->unk16));
        EquipSortClampCursor(EquipSortCursor(!isAccessory), s_EquipSort.n);
    }
#endif
}

void func_800FB004(void) {
    s32 nItems = func_800FD6C4(D_801375CC);

    if (-g_Menus[MENU_DG_EQUIP_SELECTOR].h / 12) {
        if (D_80137844[0] == 0) {
            D_80137844[0] = 1;
        }
    } else {
        D_80137844[0] = 0;
    }

    if ((-g_Menus[MENU_DG_EQUIP_SELECTOR].h +
         g_Menus[MENU_DG_EQUIP_SELECTOR].cursorH) /
            12 <
        nItems / 2) {
        if (D_80137844[1] == 0) {
            D_80137844[1] = 1;
        }
    } else {
        D_80137844[1] = 0;
    }
}

EquipMenuHelper g_EquipMenuHelper[] = {
    {EQUIP_HAND, 0, false},     // LEFT_HAND_SLOT
    {EQUIP_HAND, 0, false},     // RIGHT_HAND_SLOT
    {EQUIP_HEAD, 0, true},      // HEAD_SLOT
    {EQUIP_ARMOR, 1, true},     // ARMOR_SLOT
    {EQUIP_CAPE, 2, true},      // CAPE_SLOT
    {EQUIP_ACCESSORY, 3, true}, // ACCESSORY_1_SLOT
    {EQUIP_ACCESSORY, 3, true}, // ACCESSORY_2_SLOT
#ifdef PLATFORM_PSYZ
    {EQUIP_HAND, 0, false}, // QUICK_SLOT
#endif
};

// original name : PSX_id_init
void func_800FB0FC(void) {
    EquipMenuHelper* helper = &g_EquipMenuHelper[g_MenuNavigation.cursorEquip];

    D_801375CC = helper->equipTypeFilter;
    D_801375D4 = helper->index;
    func_800FAF44(helper->isAccessory);
    func_800FB004();
}

void func_800FB160(s32 arg0, s32 arg1, s32 equipType) {
    u8 swap;
    u8* equipOrder;

    equipOrder = GetEquipOrder(equipType);
    swap = equipOrder[D_801375D8[arg0]];
    equipOrder[D_801375D8[arg0]] = equipOrder[D_801375D8[arg1]];
    equipOrder[D_801375D8[arg1]] = swap;
}

static bool func_800FB1EC(s32 arg0) {
    if (D_801375CC == EQUIP_HAND) {
        if (arg0 == 0) {
            return true;
        }
    } else if (arg0 == 0x1A || arg0 == 0 || arg0 == 0x30 || arg0 == 0x39) {
        return true;
    }
    return false;
}

s32 D_800A2DEC[] = {
    0x1A, 0x00, 0x30, 0x39, 0x39,
};

MenuContextInit g_MenuInit[NUM_MENU] = {
#if REGION != REGION_JP
    {STPOS(158, 7), STPOS(100, 146), STPOS(76, 90), STPOS(80, 77), 0x40}, // MENU_DG_MAIN
    {0, STPOS(24, 0), STPOS(360, 384), STPOS(200, 240), 0x10}, // MENU_DG_BG
    {0, 24, 360, 97, 0x20},    // MENU_DG_EQUIP_OVERVIEW
    {0, 120, 360, 74, 0x20},   // MENU_DG_EQUIP_SELECTOR
    {0, 193, 360, 31, 0x40},   // MENU_DG_INFO_BAR
    {0, 24, 360, 170, 0x20},   // MENU_DG_RELICS
    {0, 24, 360, 170, 0x20},   // MENU_DG_SPELLS
    {0, 24, 360, 170, 0x20},   // MENU_DG_SETTINGS
#ifdef PLATFORM_PSYZ
    {CLOAK_WIN_X, 120, CLOAK_WIN_W, 64, 0x30}, // MENU_DG_CLOAK_COLOR
#else
    {168, 120, 144, 64, 0x30}, // MENU_DG_CLOAK_COLOR
#endif
#ifdef PLATFORM_PSYZ
    {148, 44, 200, 128, 0x30}, // MENU_DG_CFG_BUTTONS (8 rows: the Pocket)
#else
    {148, 44, 200, 112, 0x30}, // MENU_DG_CFG_BUTTONS
#endif
#ifdef PLATFORM_PSYZ
    {CLOAK_WIN_X, 44, 70, 32, 0x30}, // MENU_DG_CLOAK_LINING (w: MenuReverseCloakDraw)
#else
    {172, 44, 65, 32, 0x30},   // MENU_DG_CLOAK_LINING
#endif
    {172, 112, 57, 32, 0x30},  // MENU_DG_CFG_SOUND
    {172, 76, 124, 40, 0x30},  // MENU_DG_WINDOW_COLORS
    {12, 32, 340, 153, 0x30},  // MENU_DG_TIME_ATTACK
    {276, 32, 77, 183, 0x50},  // MENU_DG_EQUIP_SORT
    {0, 24, 360, 200, 0x18},   // MENU_DG_FAMILIARS
#elif TARGET == TARGET_PSP
    {142, 100, 84, 112, 0x40}, // MENU_DG_MAIN
    {0, 24, 360, 200, 0x10},   // MENU_DG_BG
    {0, 24, 360, 97, 0x20},    // MENU_DG_EQUIP_OVERVIEW
    {0, 120, 360, 74, 0x20},   // MENU_DG_EQUIP_SELECTOR
    {0, 193, 360, 31, 0x40},   // MENU_DG_INFO_BAR
    {0, 24, 360, 170, 0x20},   // MENU_DG_RELICS
    {0, 24, 360, 170, 0x20},   // MENU_DG_SPELLS
    {0, 24, 360, 170, 0x20},   // MENU_DG_SETTINGS
    {168, 120, 144, 64, 0x30}, // MENU_DG_CLOAK_COLOR
    {148, 44, 200, 112, 0x30}, // MENU_DG_CFG_BUTTONS
    {172, 44, 89, 32, 0x30},   // MENU_DG_CLOAK_LINING
    {172, 112, 57, 32, 0x30},  // MENU_DG_CFG_SOUND
    {172, 76, 124, 40, 0x30},  // MENU_DG_WINDOW_COLORS
    {12, 32, 340, 153, 0x30},  // MENU_DG_TIME_ATTACK
    {276, 32, 77, 183, 0x50},  // MENU_DG_EQUIP_SORT
    {0, 24, 360, 200, 0x18},   // MENU_DG_FAMILIARS
    {240, 180, 65, 32, 0x50},  // MENU_PSP_EXTRA_1
    {128, 100, 88, 48, 0x1FB}, // MENU_PSP_EXTRA_2
    {176, 180, 65, 32, 0x1FB}, // MENU_PSP_EXTRA_3
#elif REGION == REGION_JP
    {172, 100, 48, 80, 0x40},  // MENU_DG_MAIN
    {0, 24, 360, 200, 0x10},   // MENU_DG_BG
    {0, 24, 360, 97, 0x20},    // MENU_DG_EQUIP_OVERVIEW
    {0, 120, 360, 74, 0x20},   // MENU_DG_EQUIP_SELECTOR
    {0, 193, 360, 31, 0x40},   // MENU_DG_INFO_BAR
    {0, 24, 360, 170, 0x20},   // MENU_DG_RELICS
    {0, 24, 360, 170, 0x20},   // MENU_DG_SPELLS
    {0, 24, 360, 170, 0x20},   // MENU_DG_SETTINGS
    {168, 120, 144, 64, 0x30}, // MENU_DG_CLOAK_COLOR
    {124, 44, 160, 112, 0x30}, // MENU_DG_CFG_BUTTONS
    {124, 44, 44, 32, 0x30},   // MENU_DG_CLOAK_LINING
    {124, 112, 41, 32, 0x30},  // MENU_DG_CFG_SOUND
    {124, 76, 124, 40, 0x30},  // MENU_DG_WINDOW_COLORS
    {112, 32, 240, 153, 0x30}, // MENU_DG_TIME_ATTACK
    {296, 32, 45, 183, 0x50},  // MENU_DG_EQUIP_SORT
    {0, 24, 360, 200, 0x18},   // MENU_DG_FAMILIARS
#endif
};

#if REGION != REGION_JP
#define PAD_MENU_CONFIRM_ALT (PAD_CROSS)
#define PAD_MENU_CONFIRM (PAD_MENU_CONFIRM_ALT)
#define PAD_MENU_BACK (PAD_TRIANGLE)
#define PAD_MENU_SORT (PAD_SQUARE)
#elif TARGET == TARGET_PSP
#define PAD_MENU_CONFIRM_ALT (g_ConfirmButton)
#define PAD_MENU_CONFIRM (PAD_MENU_CONFIRM_ALT | PAD_SQUARE)
#define PAD_MENU_BACK (g_CancelButton)
#define PAD_MENU_SORT (PAD_TRIANGLE)
#elif REGION == REGION_JP
#define PAD_MENU_CONFIRM_ALT (PAD_CIRCLE)
#define PAD_MENU_CONFIRM (PAD_MENU_CONFIRM_ALT | PAD_SQUARE)
#define PAD_MENU_BACK (PAD_CROSS)
#define PAD_MENU_SORT (PAD_TRIANGLE)
#endif
#define PAD_MENU_BACK_ALT (PAD_MENU_BACK | PAD_MENU_CONFIRM)

s32 func_800FB23C(s32* nav, u8* order, u8* count, u32* selected) {
    s32 prevCursor;
    s32 nItems;
    s32 ret;
    s32 var_s4;
    s32 var_s6;
    u16 prevItemId;
    u16 yetAnotherId;
    u16 itemId;

    ret = 0;
    nItems = func_800FD6C4(D_801375CC);
    prevCursor = *nav;
    MenuHandleCursorInput(nav, nItems, 2);
#ifdef PLATFORM_PSYZ
    if (s_EquipSort.n) {
        *nav = Eqs_Fix(&s_EquipSort, prevCursor, *nav);
    }
#endif
    itemId = order[D_801375D8[*nav]];
    prevItemId = *selected;
    if (count[itemId] != 0) {
        *selected = itemId;
    } else {
        *selected = 0;
    }

    if (D_801375CC == EQUIP_HAND) {
        yetAnotherId = g_Status.equipment[1 - D_801375D0];
        if (count[itemId] != 0) {
            if (g_EquipDefs[prevItemId].itemCategory == ITEM_TWOHAND) {
                g_Status.equipment[1 - D_801375D0] = 0;
            }
            if (g_EquipDefs[itemId].itemCategory == ITEM_TWOHAND) {
                g_Status.equipment[1 - D_801375D0] = itemId & 0xFFFF;
            }
        } else if (g_EquipDefs[prevItemId].itemCategory == ITEM_TWOHAND) {
            g_Status.equipment[1 - D_801375D0] = 0;
        }
    }
    make_all();
    var_s6 =
        (g_Player.status & (PLAYER_STATUS_TRANSFORM | PLAYER_STATUS_UNK10) |
         PLAYER.step == Player_UnmorphWolf | PLAYER.step == Player_BossGrab |
#if VERSION >= VER_EU
         PLAYER.step == Player_Teleport |
#endif
         g_Player.grabState) &&
        itemId == ITEM_AXE_LORD_ARMOR && D_801375CC == EQUIP_ARMOR &&
        count[itemId] != 0;
    var_s6 |= D_801375CC == EQUIP_HAND && count[itemId] != 0 &&
              (itemId == ITEM_LIFE_APPLE || itemId == ITEM_HAMMER);
    D_80137948 = 0;
    if (!var_s6) {
        D_80137948 = 1;
        func_800F7244();
    }
    *selected = prevItemId;
    if (D_801375CC == EQUIP_HAND) {
        g_Status.equipment[1 - D_801375D0] = yetAnotherId;
    }
    make_all();
    if (g_pads[0].tapped & PAD_MENU_SORT) {
#ifdef PLATFORM_PSYZ
        if (s_EquipSort.n) {
            PlaySfx(SFX_UI_ERROR);
        } else
#endif
        if (!g_IsSelectingEquipment) {
            if (!func_800FB1EC(itemId)) {
                g_EquipmentCursor = *nav;
                g_IsSelectingEquipment++;
                PlaySfx(SFX_UI_CONFIRM);
            } else {
                PlaySfx(SFX_UI_ERROR);
            }
        } else {
            if (!func_800FB1EC(itemId)) {
                func_800FB160(g_EquipmentCursor, *nav, D_801375CC);
                g_IsSelectingEquipment = 0;
                ret = 2;
                PlaySfx(SFX_UI_CONFIRM);
            } else {
                PlaySfx(SFX_UI_ERROR);
            }
        }
    } else if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
        if (g_IsSelectingEquipment) {
            if (!func_800FB1EC(itemId)) {
                func_800FB160(g_EquipmentCursor, *nav, D_801375CC);
                g_IsSelectingEquipment = 0;
                ret = 2;
                PlaySfx(SFX_UI_CONFIRM);
            } else {
                PlaySfx(SFX_UI_ERROR);
            }
        } else if (var_s6) {
            PlaySfx(SFX_UI_ERROR);
        } else {
            PlaySfx(SFX_UI_CONFIRM);
            if (count[itemId] != 0) {
                var_s4 = 1;
                *selected = itemId;
                if (!func_800FB1EC(itemId)) {
                    count[itemId]--;
                }
                if (D_801375CC == EQUIP_HAND && itemId == ITEM_SWORD_FAMILIAR) {
                    if (g_Status.relics[RELIC_SWORD_CARD] & RELIC_FLAG_FOUND &&
                        g_Status.relics[RELIC_SWORD_CARD] & RELIC_FLAG_ACTIVE) {
                        g_Status.relics[RELIC_SWORD_CARD] = RELIC_FLAG_FOUND;
                        g_Servant = 0;
                    }
                }
            } else {
                var_s4 = 0;
                if (D_801375CC == EQUIP_HAND) {
                    if (*selected == 0) {
                        goto block_5b0;
                    } else {
                        *selected = 0;
                    }
                } else {
                    *selected = D_800A2DEC[D_801375D4];
                }
            }
            AddToInventory(prevItemId, D_801375CC);
            if (D_801375CC == EQUIP_HAND) {
                if (g_EquipDefs[prevItemId].itemCategory == ITEM_TWOHAND) {
                    g_Status.equipment[1 - D_801375D0] = 0;
                }
                if (g_EquipDefs[itemId].itemCategory == ITEM_TWOHAND &&
                    var_s4) {
                    if (g_EquipDefs[yetAnotherId].itemCategory !=
                        ITEM_TWOHAND) {
                        AddToInventory(yetAnotherId, D_801375CC);
                    }
                    g_Status.equipment[1 - D_801375D0] = itemId & 0xFFFF;
                }
            }
        block_5b0:
#ifdef PLATFORM_PSYZ
            if (s_EquipSort.n) {
                bool hand = D_801375CC == EQUIP_HAND;
                if (!EquipSortRebuild(hand)) {
                    MenuContext* list = &g_Menus[MENU_DG_EQUIP_SELECTOR];
                    s16 h = list->h, target = list->unk16;
                    func_800FAF44(!hand);
                    list->h = h;
                    list->unk16 = target;
                }
                nItems = func_800FD6C4(D_801375CC);
                EquipSortClampCursor(nav, nItems);
            }
#endif
            ret = 2;
        }
    }
    func_800FA3C4(*nav, var_s6, 1);
    if (-g_Menus[MENU_DG_EQUIP_SELECTOR].h / 12) {
        if (g_pads[0].repeat & PAD_L1) {
            D_80137844[0] = 5;
        } else if (D_80137844[0] == 0) {
            D_80137844[0] = 1;
        }
    } else {
        D_80137844[0] = 0;
    }
    if ((-g_Menus[MENU_DG_EQUIP_SELECTOR].h +
         g_Menus[MENU_DG_EQUIP_SELECTOR].cursorH) /
            12 <
        (nItems + 1) / 2) {
        if (g_pads[0].repeat & PAD_R1) {
            D_80137844[1] = 5;
        } else if (D_80137844[1] == 0) {
            D_80137844[1] = 1;
        }
    } else {
        D_80137844[1] = 0;
    }

    if (func_800FACB8()) {
        return 1;
    }

    if (g_pads[0].tapped & PAD_MENU_BACK) {
        if (g_IsSelectingEquipment) {
            g_IsSelectingEquipment = 0;
        } else {
            func_800FAE98();
            return 0;
        }
    }
    if (prevCursor != *nav) {
        return 2;
    }
    return ret;
}

void func_800FB9BC(void) {
    const s32 ItemsPerRow = 2;
#if SKIP_JP_RELICS
    const s32 VertScrollWindow = JP_RELICS_HIDDEN ? 120 : 140;
    const s32 YScrollPerElement = JP_RELICS_HIDDEN ? 14 : 15;
#else
    const s32 VertScrollWindow = 140;
    const s32 YScrollPerElement = 15;
#endif

    s32 i;
    MenuContext* context;

    context = g_Menus;
    for (i = 0; i < NUM_MENU; i++, context++) {
        context->cursorX = context->unk1.x = MENU_INIT[i].cursorX;
#if TARGET == TARGET_PSP
        context->cursorX += 12;
#endif
        context->cursorY = context->unk1.y = MENU_INIT[i].cursorY;
        context->cursorW = context->unk1.w = MENU_INIT[i].cursorW;
        context->cursorH = context->unk1.h = MENU_INIT[i].cursorH;
        context->unk14 = 0;
        context->w = 0;
        context->unk16 = 0;
        context->h = 0;
        context->otIdx = MENU_INIT[i].otIdx;
        context->unk1C = 2;
    }
#ifdef PLATFORM_PSYZ
    // a save made with jp_cards = extra or jp may hold the cursor on relic
    // 28 or 29, past the end of the list under jp_cards = off
    if (g_MenuNavigation.cursorRelic >= NUM_AVAIL_RELICS) {
        g_MenuNavigation.cursorRelic = NUM_AVAIL_RELICS - 1;
    }
    context = &g_Menus[MENU_DG_RELICS];
    context->cursorX = context->unk1.x = RELIC_X0;
    context->cursorW = context->unk1.w = RELIC_WIDTH;
#endif
    g_Menus[MENU_DG_RELICS].h = g_Menus[MENU_DG_RELICS].unk16 =
        ((g_MenuNavigation.cursorRelic / ItemsPerRow) * -VertScrollWindow) /
        YScrollPerElement;
}

// original name: PSX_sort_item
void func_800FBAC4(void) {
    s32 i, j;
    s32* ptr;

    for (i = g_EquipOrderType; i > 0; i--) {
        // j is used as a temp to swap these two variables.
        j = g_Settings.equipOrderTypes[i];
        g_Settings.equipOrderTypes[i] = g_Settings.equipOrderTypes[i - 1];
        g_Settings.equipOrderTypes[i - 1] = j;
    }
    g_EquipOrderType = 0;
#ifdef PLATFORM_PSYZ
    if (g_EquipSortHand != EQS_MANUAL) {
        return; // Only rotate the Type group priority in sorted modes.
    }
#endif
    ptr = D_801375D8;
    *ptr++ = 0;
    for (i = 0; i < ITEM_END; i++) {
        s32 importantcategory = g_Settings.equipOrderTypes[i];
        for (j = 0; j < NUM_HAND_ORDER; j++) {
            s32 order = g_Status.equipHandOrder[j];
            if (g_Status.equipHandCount[order] != 0 && order != 0 &&
                g_EquipDefs[order].itemCategory == importantcategory) {
                *ptr++ = order;
            }
        }
    }
    for (j = 0; j < NUM_HAND_ORDER; j++) {
        s32 order = g_Status.equipHandOrder[j];
        if (g_Status.equipHandCount[order] == 0) {
            *ptr++ = order;
        }
    }

    ptr = D_801375D8;
    for (i = 0; i < NUM_HAND_ORDER; i++) {
        g_Status.equipHandOrder[i] = *ptr++;
    }
}

#ifdef PLATFORM_PSYZ
// relic_toggle = modern: the relic switch is a pill with no text, the knob
// right on green (ON) or left on red (OFF). It takes the stock switch's
// texels (47x15 at u 0 ON and u 0x30 OFF, v 0x70 of page 0x1F at VRAM
// 960,256, 4 bits) and its 7 fade cluts (0x1C8.., the pulse of the
// selected one), so the draw call and its dim and pulse stay. The stock
// pixels are saved when the menu opens and put back when it closes.
#define TOGGLE_SHADES 7
static void RelicToggle(int on) {
    // the clut entries: 1, 2 green and its edge; 3, 4 the knob and its
    // edge; 5, 6 red and its edge
    static const u8 rgb[7][3] = {{0, 0, 0},       {46, 170, 82},
                                 {32, 119, 57},   {255, 255, 255},
                                 {190, 190, 190}, {214, 64, 64},
                                 {150, 45, 45}};
    static u16 saved[24 * 15], savedClut[TOGGLE_SHADES][16];
    static int painted;
    RECT tex = {960, 256 + 0x70, 24, 15}, clut;
    u16 img[24 * 15], pal[16];
    s32 i, x, y, half, ink, id, px, py, d;

    if (on == painted || (on && g_RelicToggle != RELIC_TOGGLE_MODERN)) {
        return;
    }
    clut.w = 16;
    clut.h = 1;
    if (on) {
        StoreImage(&tex, (u_long*)saved);
        for (i = 0; i < TOGGLE_SHADES; i++) {
            id = g_ClutIds[0x1C8 + i];
            clut.x = (id & 0x3F) << 4;
            clut.y = id >> 6;
            StoreImage(&clut, (u_long*)savedClut[i]);
        }
        DrawSync(0);
        // a 26x13 pill at x 10, y 1, the knob of radius 4.5 in one end
        for (i = 0; i < 24 * 15; i++) {
            img[i] = 0;
        }
        for (half = 0; half < 2; half++) {
            for (y = 0; y < 15; y++) {
                for (x = 0; x < 47; x++) {
                    // pixel centres in half pixels: the caps at 33 and 59
                    px = x * 2 + 1;
                    py = y * 2 + 1 - 15;
                    d = px < 33 ? 33 - px : px > 59 ? px - 59 : 0;
                    d = d * d + py * py;
                    ink = d > 13 * 13 ? 0 : d > 11 * 11 ? 2 : 1;
                    d = px - (half ? 33 : 59);
                    d = d * d + py * py;
                    ink = d <= 7 * 7 ? 3 : d <= 9 * 9 ? 4 : ink;
                    if (half && (ink == 1 || ink == 2)) {
                        ink += 4; // red
                    }
                    img[y * 24 + half * 12 + x / 4] |= ink << (x & 3) * 4;
                }
            }
        }
        LoadImage(&tex, (u_long*)img);
        // the pulse of the selected switch: 75% to 100%
        for (i = 0; i < TOGGLE_SHADES; i++) {
            for (ink = 0; ink < 16; ink++) {
                pal[ink] = 0;
                if (ink && ink < 7) {
                    for (x = 0; x < 3; x++) {
                        y = rgb[ink][x] * 31 * (18 + i) / (255 * 24);
                        pal[ink] |= (y ? y : 1) << x * 5;
                    }
                }
            }
            id = g_ClutIds[0x1C8 + i];
            clut.x = (id & 0x3F) << 4;
            clut.y = id >> 6;
            LoadImage(&clut, (u_long*)pal);
        }
    } else {
        LoadImage(&tex, (u_long*)saved);
        for (i = 0; i < TOGGLE_SHADES; i++) {
            id = g_ClutIds[0x1C8 + i];
            clut.x = (id & 0x3F) << 4;
            clut.y = id >> 6;
            LoadImage(&clut, (u_long*)savedClut[i]);
        }
    }
    DrawSync(0);
    painted = on;
}
#define RELIC_TOGGLE(on) RelicToggle(on)
#else
#define RELIC_TOGGLE(on)
#endif

#ifdef PLATFORM_PSYZ
static bool EquipSortOpen(s32 back) {
    if (!(g_pads[0].tapped & PAD_MENU_SORT_MODE) || g_QuickMode ||
        g_IsSelectingEquipment) {
        return false;
    }
    s_SortPick = true;
    s_SortBack = back;
    g_Menus[MENU_DG_EQUIP_SORT].cursorH = D_801375CC == EQUIP_HAND ? 88 : 72;
    g_EquipOrderType = *EquipSortSetting();
    PlaySfx(SFX_UI_CONFIRM);
    MenuShow(MENU_DG_EQUIP_SORT);
    g_MenuStep = MENU_STEP_EQUIP_SORT;
    return true;
}

// a new sort of the list shown (the INI choice of the list, 0 or 1
// reversed): the list from its top, rebuilt
static void EquipSortSet(int setting, int reverse) {
    bool hand = D_801375CC == EQUIP_HAND;
    *EquipSortSetting() = setting;
    *EquipSortReverse() = reverse;
    *EquipSortCursor(hand) = 0;
    s32 scroll = hand ? EQUIP_HAND : EQUIP_HEAD + D_801375D4;
    g_MenuNavigation.scrollEquipType[scroll] = 0;
    PortIni_Save();
    func_800FB0FC();
}

// Select: the next sort of the popup's list, in the stock order of that
// sort; R3: the other direction (not in Manual; not with L1 or L3 held:
// L1+R3 rewinds, L3+R3 opens the port menu), as in the Librarian's shop.
// Then the list step starts again from back, as after the popup.
static bool EquipSortKeys(s32 back) {
    u16 tap = g_pads[0].tapped;
    if (g_pads[0].pressed & (PAD_L1 | PAD_L3)) {
        tap &= ~PAD_R3;
    }
    if (!(tap & (PAD_SELECT | PAD_R3)) || g_QuickMode ||
        g_IsSelectingEquipment) {
        return false;
    }
    int setting = *EquipSortSetting();
    if (tap & PAD_SELECT) {
        EquipSortSet((setting + 1) % (D_801375CC == EQUIP_HAND ? 5 : 4), 0);
    } else if (setting == EQS_MANUAL) {
        PlaySfx(SFX_UI_ERROR);
        return false;
    } else {
        EquipSortSet(setting, !*EquipSortReverse());
    }
    PlaySfx(SFX_UI_CONFIRM);
    g_MenuStep = back;
    return true;
}

static void EquipSortPopup(void) {
    bool hand = D_801375CC == EQUIP_HAND;
    int* setting = EquipSortSetting();
    MenuHandleCursorInput(&g_EquipOrderType, hand ? 5 : 4, 0);
    u16 tapped = g_pads[0].tapped;
    if (tapped & PAD_MENU_CONFIRM_ALT) {
        PlaySfx(SFX_UI_CONFIRM);
        if (*setting != g_EquipOrderType) {
            EquipSortSet(g_EquipOrderType, 0);
        }
    } else if (!(tapped & (PAD_MENU_BACK | PAD_MENU_SORT_MODE))) {
        return;
    }
    MenuHide(MENU_DG_EQUIP_SORT);
    s_SortPick = false;
    g_EquipOrderType = 0;
    g_MenuStep = s_SortBack;
}
#endif

void MenuHandle(void) {
    s32 i;
    s32 id;
    s32 var_s1;
    u8 equipId;
    s32 isSecondAccessory;

#if IS_VER_INTL
    D_8013784C = 0;
#endif
#ifdef PLATFORM_PSYZ
    bool compact = Wide_GetScale() && g_Aspect == ASPECT_4_3;
    if (s_CompactPause != compact) {
        s_CompactPause = compact;
        if (g_MenuStep != MENU_STEP_INIT) {
            for (i = 0; i < NUM_MENU; i++) {
                g_Menus[i].cursorX = MENU_INIT[i].cursorX;
                g_Menus[i].cursorW = MENU_INIT[i].cursorW;
            }
            g_Menus[MENU_DG_RELICS].cursorX = RELIC_X0;
            g_Menus[MENU_DG_RELICS].cursorW = RELIC_WIDTH;
            EquipWide(
                g_QuickEnabled && g_Menus[MENU_DG_EQUIP_OVERVIEW].unk1C != 2);
            RelicInfoBar(g_RelicPage);
            ButtonWinPlace();
            if (s_BestPage) {
                FamiliarWindow(MENU_X(BEST_X, 36), MENU_X(BEST_W, 312));
            }
        }
    }
#endif
    D_80137614 = 1;
    func_800F97DC();
#ifdef PLATFORM_PSYZ
    // port: Start on the button settings keeps the draft, or stays
    if (g_MenuStep == MENU_STEP_SYSTEM_BUTTONS &&
        g_pads[0].tapped & PAD_START) {
        // Start bound to the bottom button is the hold, not this
        if (!(PortMenu_SouthPad() & PAD_START)) {
            if (ButtonCfgCommit()) {
                g_MenuStep = MENU_STEP_EXIT_BEGIN;
            } else {
                PlaySfx(SFX_UI_ERROR);
            }
        }
    } else
#endif
    if (g_MenuStep >= MENU_STEP_OPENED && g_pads[0].tapped & PAD_START) {
        if (CheckIfAllButtonsAreAssigned()) {
            g_MenuStep = MENU_STEP_EXIT_BEGIN;
        } else {
#ifdef PLATFORM_PSYZ
            PlaySfx(SFX_UI_ERROR);
#else
            goto block_117;
#endif
        }
    }
block_4:
    switch (g_MenuStep) {
    case MENU_STEP_INIT:
        if (!CdSoundCommandQueueEmpty()) {
            break;
        }
#if TARGET == TARGET_PSP
        func_psp_090EAFA8();
#endif
#ifdef PLATFORM_PSYZ
        s_BestVramKept = false; // a menu that never closed: nothing to put back
        // C224: the music goes on in the menu; a voice line still pauses
        s_MenuPausedXa = RoomMusic_XaIsOneShot();
        if (s_MenuPausedXa)
#endif
            PlaySfx(SET_UNK_10);
        func_800EA5E4(0);
        func_800FAC30();
        func_800FB9BC();
        g_PrevEquippedWeapons[LEFT_HAND_SLOT] =
            g_Status.equipment[LEFT_HAND_SLOT];
        g_PrevEquippedWeapons[RIGHT_HAND_SLOT] =
            g_Status.equipment[RIGHT_HAND_SLOT];
        if (g_Status.equipment[ARMOR_SLOT] == ITEM_AXE_LORD_ARMOR) {
            g_PrevEquippedWeapons[LEFT_HAND_SLOT] = 0xD8;
            g_PrevEquippedWeapons[RIGHT_HAND_SLOT] = 0xD8;
        }
        g_ServantPrevious = g_Servant;
#ifdef PLATFORM_PSYZ
        D_801375DC = SimpleSpells_List(s_Spells);
#else
        for (i = 0; i < NUM_SPELLS; i++) {
            if (!(g_Status.spells[i] & SPELL_FLAG_KNOWN)) {
                break;
            }
        }
        D_801375DC = i;
#endif
#ifdef PLATFORM_PSYZ
        if ((u32)g_MenuNavigation.cursorSpells >= (u32)MenuSpellCount()) {
            g_MenuNavigation.cursorSpells = 0;
        }
#endif
        for (i = 0; i < LEN(D_801375E0); i++) {
            D_801375E0[i] = 0;
        }
        for (i = 0; i < NUM_RELICS; i++) {
            if (!(g_Status.relics[i] & RELIC_FLAG_FOUND)) {
                continue;
            }
            if (g_RelicDefs[i].unk0C == 0) {
                continue;
            }
            D_801375E0[g_RelicDefs[i].unk0C - 1] = 1;
            D_801375E0[NUM_FAMILIARS] = 1;
        }
        g_IsCloakLiningUnlocked =
            g_Status.equipBodyCount[ITEM_REVERSE_CLOAK] |
            g_Status.equipment[CAPE_SLOT] == ITEM_REVERSE_CLOAK;
        g_IsCloakColorUnlocked =
            g_Status.equipBodyCount[ITEM_JOSEPHS_CLOAK] |
            g_Status.equipment[CAPE_SLOT] == ITEM_JOSEPHS_CLOAK;
        g_MenuStep++;
        break;
    case MENU_STEP_FADE_FROM_GAME:
        if (func_801025F4() == 0) {
            break;
        }
        SetGPUBuffRGBZero();
        SetFadeWidth(DISP_MENU_W);
        SetMenuDisplayBuffer();
        func_800FAC48();
        D_800973EC = 1;
        g_MenuStep++;
        break;
    case MENU_STEP_OPENING:
        if (func_80133950()) {
            prevMusicId = currentMusicId;
            currentMusicId = 0;
#ifdef PLATFORM_PSYZ
            if (!func_800F84CC()) {
                g_MenuStep = MENU_STEP_EXIT_BEGIN;
                return;
            }
#endif
            func_800F6A48();
#ifndef PLATFORM_PSYZ
            func_800F84CC();
#endif
            LANG_MENU_FONT(1);
            RELIC_TOGGLE(1);
            SetFadeMode(FADE_FROM_BLACK);
#if REGION != REGION_JP
            func_800F98AC(D_800A2D64, 0);
#elif TARGET == TARGET_PSP
            func_800F98AC(D_800A2D10, 0);
            func_800F98AC(D_800A2D14, 0x100);
            func_800F98AC(D_800A2D18, 1);
            func_800F98AC(D_800A2D58, 0x101);
#elif REGION == REGION_JP
            func_800F98AC(D_800A2D10, 0);
            func_800F98AC(D_800A2D14, 0x100);
            func_800F98AC(D_800A2D18, 1);
#endif
            func_800FABEC(MENU_DG_MAIN);
            func_800FABEC(MENU_DG_BG);
            D_80137608 = 0;
            g_IsSelectingEquipment = 0;
#ifdef PLATFORM_PSYZ
            s_MenuOpenT = g_Timer; // the marquees start again (C92)
            g_MenuNavigation.cursorMain = 0; // PC: always open on the top row
#endif
            g_MenuStep = MENU_STEP_OPENED;
        }
        break;
    case MENU_STEP_EXIT_BEGIN:
#ifdef PLATFORM_PSYZ
        if (g_MenuNavigation.cursorButtons >= BUTTON_ROWS) { // as above
            g_MenuNavigation.cursorButtons = 0;
        }
        RelicInfoBar(0); // Start on the relic page: drop the wide scale
#endif
        SetFadeMode(FADE_TO_BLACK);
        g_MenuStep++;
        break;
    case MENU_STEP_EXIT_4:
        if (func_801025F4()) {
            LANG_MENU_FONT(0);
            RELIC_TOGGLE(0);
#ifdef PLATFORM_PSYZ
            BestiaryVram(false);
#endif
            SetFadeWidth(DISP_STAGE_W);
            SetStageDisplayBuffer();
            func_800FAC48();
            func_800EB6B4();
            g_MenuStep++;
        }
        break;
    case MENU_STEP_EXIT_5:
        UpdateCapePalette();
        LoadGfxAsync(D_80097904);
#ifdef PLATFORM_PSYZ
        RoomStitch_MenuGfx(); // a stitched room's second bank
#endif
        g_MenuStep++;
        break;
    case MENU_STEP_EXIT_6:
        if (func_800EB720()) {
            break;
        }
        if (!LoadWeaponPrg(LEFT_HAND_SLOT)) {
            break;
        }
        if (!g_UseDisk) {
            InitWeapon(LEFT_HAND_SLOT);
        }
        g_MenuStep++;
        break;
    case MENU_STEP_EXIT_7:
        if (g_UseDisk) {
            if (g_IsUsingCd) {
                break;
            }
            InitWeapon(LEFT_HAND_SLOT);
        }
        g_MenuStep++;
        break;
    case MENU_STEP_EXIT_8:
        if (!LoadWeaponPrg(RIGHT_HAND_SLOT)) {
            break;
        }
        if (!g_UseDisk) {
            InitWeapon(RIGHT_HAND_SLOT);
        }
        g_MenuStep++;
        break;
    case MENU_STEP_EXIT_9:
        if (g_UseDisk) {
            if (g_IsUsingCd) {
                break;
            }
            InitWeapon(RIGHT_HAND_SLOT);
        }
        g_MenuStep++;
        break;
    case MENU_STEP_EXIT_10:
        if (g_Servant == FAM_ACTIVE_NONE || g_Servant != g_ServantPrevious) {
            ServantWorkClear();
        }
        if (g_Servant == FAM_ACTIVE_NONE || g_Servant == g_ServantLoaded) {
            if (g_Servant != FAM_ACTIVE_NONE) {
                if (g_Servant != g_ServantPrevious) {
                    if (g_Status.statsFamiliars[g_Servant - 1].unk8 < 9999) {
                        g_Status.statsFamiliars[g_Servant - 1].unk8++;
                    }
                    InitializeServant(MENU_SWITCH_SERVANT);
                } else {
                    InitializeServant(MENU_SAME_SERVANT);
                }
            }
            g_MenuStep += 2;
        } else {
            if (g_UseDisk) {
                g_CdStep = CdStep_LoadInit;
                g_LoadFile = CdFile_ServantChr;
                g_LoadOvlIdx = g_Servant - 1;
            }
            g_MenuStep++;
        }
        break;
    case MENU_STEP_EXIT_11:
#if TARGET == TARGET_PSP
        if (!func_psp_08932EA4()) {
            break;
        }
#endif
        if (g_UseDisk) {
            if (g_IsUsingCd) {
                break;
            }
        } else {
            func_800E6250();
        }
        InitializeServant(MENU_SWITCH_SERVANT);
        g_ServantLoaded = g_Servant;
        if (g_Status.statsFamiliars[g_Servant - 1].unk8 < 9999) {
            g_Status.statsFamiliars[g_Servant - 1].unk8++;
        }
        g_MenuStep++;
        break;
    case MENU_STEP_EXIT_12:
        if (g_IsUsingCd) {
            break;
        }
        if (!CdSoundCommandQueueEmpty()) {
            break;
        }
        currentMusicId = prevMusicId;
#ifdef PLATFORM_PSYZ
        if (stopMusicFlag == 0 && s_MenuPausedXa) {
#else
        if (stopMusicFlag == 0) {
#endif
            PlaySfx(SET_XA_PLAYBACK);
        }
        CheckWeaponCombo();
        make_all();
        D_800973EC = 0;
        func_800FAC30();
        func_800F86E4();
        func_8010A234(1);
        g_MenuStep++;
        break;
    case MENU_STEP_EXIT_13:
        if (!func_80133950()) {
            break;
        }
        SetFadeMode(FADE_FROM_BLACK);
        g_MenuStep++;
#if TARGET == TARGET_PSP
        if (D_psp_091CDD48) {
            D_psp_091CDD48 = 0;
            SetGameState(Game_GameOver);
            g_GameStep = 0x63;
        }
#endif
        break;
    case MENU_STEP_RETURN_TO_GAMEPLAY:
        if (func_801025F4() == 0) {
            break;
        }
        PlaySfx(SET_UNPAUSE_SFX_SCRIPTS);
        PlaySfx(SET_KEY_ON_20_21);
        PlaySfx(SET_KEY_ON_22_23);
        g_GameEngineStep = Engine_Normal;
        break;
    case MENU_STEP_OPENED:
        if (g_pads[0].tapped & PAD_MENU_BACK) {
            g_MenuStep = MENU_STEP_EXIT_BEGIN;
            goto block_4;
        }
#ifdef PLATFORM_PSYZ
        MainClamp();
        MenuHandleCursorInput(&g_MenuNavigation.cursorMain, MainCount(), 0);
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            switch (MainAction(g_MenuNavigation.cursorMain)) {
            case 5:
                g_MenuStep = MENU_STEP_BESTIARY_INIT;
                break;
#else
        MenuHandleCursorInput(&g_MenuNavigation.cursorMain, 5, 0);
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            switch (g_MenuNavigation.cursorMain) {
#endif
            case 0:
#ifdef PLATFORM_PSYZ
                EquipWide(g_QuickEnabled);
#endif
                MenuShow(MENU_DG_EQUIP_OVERVIEW);
                func_800FB0FC();
                func_800FADC0();
                MenuShow(MENU_DG_EQUIP_SELECTOR);
                MenuShow(MENU_DG_INFO_BAR);
                g_MenuStep = MENU_STEP_EQUIP;
                break;
            case 1:
                if (MenuSpellCount()) {
                    g_MenuStep = MENU_STEP_SPELL_INIT;
                }
                break;
            case 2:
                func_800F9E18(0);
                g_MenuStep = MENU_STEP_RELIC_INIT;
                break;
            case 3:
                g_MenuStep = MENU_STEP_SYSTEM_INIT;
                break;
            case 4:
                if (D_801375E0[NUM_FAMILIARS]) {
                    g_MenuStep = MENU_STEP_FAMILIAR_INIT;
                }
                break;
#if TARGET == TARGET_PSP
            case 5:
                if (D_8006C378 < 0) {
                    break;
                }
                MenuShow(MENU_PSP_EXTRA_1);
                D_psp_091CDD40 = 1;
                g_MenuStep = 0x80;
                break;
            case 6:
                MenuShow(MENU_PSP_EXTRA_1);
                D_psp_091CDD40 = 1;
                g_MenuStep = 0x90;
                break;
#endif
            }
            if (g_MenuStep == MENU_STEP_OPENED) {
                PlaySfx(SFX_UI_ERROR);
            } else {
                MenuHide(MENU_DG_MAIN);
                MenuHide(MENU_DG_BG);
                PlaySfx(SFX_UI_CONFIRM);
            }
        }
        break;
#if TARGET == TARGET_PSP
    case 0x80:
        if (g_pads[0].tapped & PAD_MENU_BACK) {
            PlaySfx(SFX_UI_ERROR);
            MenuHide(MENU_PSP_EXTRA_1);
            g_MenuStep = MENU_STEP_OPENED;
            break;
        }
        MenuHandleCursorInput(&D_psp_091CDD40, 2, 0);
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            if (D_psp_091CDD40 == 0) {
                PlaySfx(SFX_UI_CONFIRM);
                func_psp_090DFC80();
                MenuHide(MENU_PSP_EXTRA_1);
                D_psp_091CDD48 = 1;
                g_MenuStep = MENU_STEP_EXIT_BEGIN;
                goto block_4;
            }
            PlaySfx(SFX_UI_ERROR);
            MenuHide(MENU_PSP_EXTRA_1);
            g_MenuStep = MENU_STEP_OPENED;
        }
        break;
    case 0x90:
        if (g_pads[0].tapped & PAD_MENU_BACK) {
            PlaySfx(SFX_UI_ERROR);
            MenuHide(MENU_PSP_EXTRA_1);
            g_MenuStep = MENU_STEP_OPENED;
            break;
        }
        MenuHandleCursorInput(&D_psp_091CDD40, 2, 0);
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            if (D_psp_091CDD40 == 0) {
                PlaySfx(SFX_UI_CONFIRM);
                MenuHide(MENU_PSP_EXTRA_1);
                D_psp_091CDD48 = 1;
                g_MenuStep = MENU_STEP_EXIT_BEGIN;
                goto block_4;
            }
            PlaySfx(SFX_UI_ERROR);
            MenuHide(MENU_PSP_EXTRA_1);
            g_MenuStep = MENU_STEP_OPENED;
        }
        break;
#endif
#ifdef PLATFORM_PSYZ
    case MENU_STEP_BESTIARY_INIT:
        func_800EAEA4();
        BestiaryOpen();
        MenuShow(MENU_DG_FAMILIARS);
        g_MenuStep++;
        break;
    case MENU_STEP_BESTIARY:
        if (g_pads[0].tapped & (PAD_MENU_CONFIRM | PAD_MENU_BACK)) {
            MenuShow(MENU_DG_MAIN);
            MenuShow(MENU_DG_BG);
            func_800EAEA4();
            MenuHide(MENU_DG_FAMILIARS);
            g_MenuStep = MENU_STEP_OPENED;
            break;
        }
        BestiaryInput();
        break;
#endif
    case MENU_STEP_FAMILIAR_INIT:
        func_800EA5E4(0x21);
        func_800EAEA4();
#ifdef PLATFORM_PSYZ
        s_BestPage = false;
        FamiliarWindow(MENU_INIT[MENU_DG_FAMILIARS].cursorX,
                       MENU_INIT[MENU_DG_FAMILIARS].cursorW);
#endif
        MenuShow(MENU_DG_FAMILIARS);
        g_MenuStep++;
        break;
    case MENU_STEP_FAMILIAR:
        if (g_pads[0].tapped & (PAD_MENU_CONFIRM | PAD_MENU_BACK)) {
            MenuShow(MENU_DG_MAIN);
            MenuShow(MENU_DG_BG);
            func_800EAEA4();
            MenuHide(MENU_DG_FAMILIARS);
            g_MenuStep = MENU_STEP_OPENED;
        }
        break;
    case MENU_STEP_SYSTEM_INIT:
        func_800F82F4();
        MenuShow(MENU_DG_INFO_BAR);
        MenuShow(MENU_DG_SETTINGS);
        g_MenuStep++;
    case MENU_STEP_SYSTEM:
        MenuHandleCursorInput(&g_MenuNavigation.cursorSettings, 6, 0);
        func_800F9808(2);
        i = g_MenuNavigation.cursorSettings + 1;
        if (i == 2 && !g_IsCloakLiningUnlocked) {
            i = 0;
        }
        if (i == 3 && !g_IsCloakColorUnlocked) {
            i = 0;
        }
        if (i == 6 && !g_GameClearFlag) {
            i = 0;
        }
#if VERSION == VER_USPROTO
        if (i == 6) {
            i = 0;
        }
#endif
#ifdef PLATFORM_PSYZ
        ShowText(i == 1 ? LANG_SJIS("Button settings") : D_800A2D48[i], 2);
#else
        ShowText(D_800A2D48[i], 2);
#endif
        if (g_pads[0].tapped & PAD_MENU_BACK) {
            MenuShow(MENU_DG_MAIN);
            MenuShow(MENU_DG_BG);
            MenuHide(MENU_DG_INFO_BAR);
            MenuHide(MENU_DG_SETTINGS);
            g_MenuStep = MENU_STEP_OPENED;
        } else if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            switch (g_MenuNavigation.cursorSettings) {
            case 0:
#ifdef PLATFORM_PSYZ
                ButtonWinPlace();
                ButtonCfg_Open(
                    &s_Btn, g_Settings.buttonConfig, g_pads[0].pressed);
#endif
                MenuShow(MENU_DG_CFG_BUTTONS);
                g_MenuStep = MENU_STEP_SYSTEM_BUTTONS;
                break;
            case 1:
                if (g_IsCloakLiningUnlocked) {
                    MenuShow(MENU_DG_CLOAK_LINING);
                    g_MenuStep = MENU_STEP_SYSTEM_CLOAK_LINING;
                }
                break;
            case 2:
                if (g_IsCloakColorUnlocked) {
                    func_800FABEC(MENU_DG_CLOAK_COLOR);
                    g_MenuStep = MENU_STEP_SYSTEM_CLOAK_COLOR;
                }
                break;
            case 3:
                MenuShow(MENU_DG_WINDOW_COLORS);
                g_MenuStep = MENU_STEP_SYSTEM_WINDOW_COLOR;
                break;
            case 4:
                MenuShow(MENU_DG_CFG_SOUND);
                g_MenuStep = MENU_STEP_SYSTEM_SOUND;
                break;
            case 5:
#if VERSION != VER_USPROTO
                if (g_GameClearFlag) {
                    SortTimeAttackEntries();
                    MenuShow(MENU_DG_TIME_ATTACK);
                    g_MenuStep = MENU_STEP_SYSTEM_TIME_ATTACK;
                }
#endif
                break;
            }
            if (g_MenuStep != MENU_STEP_SYSTEM) {
                PlaySfx(SFX_UI_CONFIRM);
            } else {
                PlaySfx(SFX_UI_ERROR);
            }
        }
        break;
    case MENU_STEP_SYSTEM_BUTTONS:
#ifdef PLATFORM_PSYZ
    {
        // port: a press picks the button of the row, the bottom button held
        // leaves. One more row: the button held for easy spells (sotn.ini)
        s32 easy = g_EasyButton & 7;
        u16 south = PortMenu_SouthPad();
        char hint[64];

        ButtonWinPlace(); // the Pocket can turn on over the open window
        if (PortMenu_IsOpen()) { // it takes the pad: no release, no press
            ButtonCfg_Rearm(&s_Btn);
            break;
        }
        if (g_MenuNavigation.cursorButtons > BUTTON_ROWS) {
            g_MenuNavigation.cursorButtons = BUTTON_ROWS; // the Pocket went off
        }
        if (s_Btn.hold <= 0) { // the release picks for the row of the press
            MenuHandleCursorInput(
                &g_MenuNavigation.cursorButtons, BUTTON_ROWS + 1, 0);
        }
        switch (ButtonCfg_Frame(
            &s_Btn, g_pads[0].pressed, south, g_ButtonMask,
            g_MenuNavigation.cursorButtons, BUTTON_ROWS, &easy)) {
        case BTNCFG_SET:
            PlaySfx(SFX_UI_CONFIRM);
            break;
        case BTNCFG_EASY:
            PlaySfx(SFX_UI_CONFIRM);
            if (easy != g_EasyButton) {
                g_EasyButton = easy;
                PortIni_Save();
            }
            break;
        case BTNCFG_REFUSED:
            PlaySfx(SFX_UI_ERROR);
            break;
        case BTNCFG_EXIT:
        case BTNCFG_CANCEL: // an empty row: the draft does not commit
            if (ButtonCfgCommit() || !ButtonCfg_Complete(&s_Btn, BUTTON_ROWS)) {
                PlaySfx(SFX_UI_CONFIRM);
                MenuHide(MENU_DG_CFG_BUTTONS);
                g_MenuStep = MENU_STEP_SYSTEM;
                // the save keeps the cursor: a build without the easy spells
                // row must not see it there
                if (g_MenuNavigation.cursorButtons >= BUTTON_ROWS) {
                    g_MenuNavigation.cursorButtons = 0;
                }
            }
            break;
        }

        func_800F9808(2);
        if (!ButtonCfg_Complete(&s_Btn, BUTTON_ROWS) && s_Btn.hold == 0) {
            ShowText(LANG_SJIS("Assign all buttons"), 2);
        } else {
            // mark 2: the bottom button itself, whatever it is bound to
            snprintf(hint, sizeof(hint), "%s", LANG_SJIS("Hold "));
            PutMark(hint, sizeof(hint), 2);
            strncat(hint,
                    ButtonCfg_Complete(&s_Btn, BUTTON_ROWS)
                        ? LANG_SJIS(" to exit")
                        : LANG_SJIS(" ３ s to undo"),
                    sizeof(hint) - strlen(hint) - 1);
            ShowText(hint, 2);
        }
        break;
    }
#else
        MenuHandleCursorInput(&g_MenuNavigation.cursorButtons, BUTTON_ROWS, 0);
            MenuHandleCursorInput(
                &g_Settings.buttonConfig[g_MenuNavigation.cursorButtons], 8, 5);
        if (g_pads[0].tapped & PAD_MENU_BACK_ALT) {
            if (CheckIfAllButtonsAreAssigned()) {
                PlaySfx(SFX_UI_CONFIRM);
                MenuHide(MENU_DG_CFG_BUTTONS);
                g_MenuStep = MENU_STEP_SYSTEM;
            } else {
            block_117:
                func_800F9808(2);
#if IS_VER_INTL
                ShowText("Assign the function to each button．", 2);
#elif TARGET == TARGET_PSP
                switch (g_UserLanguage) {
                default:
                case LANG_EN:
                    buttonAssignStr = "Allocate all button functions";
                    break;
                case LANG_FR:
                    buttonAssignStr = "Attr. toutes les fonctions des touches";
                    break;
                case LANG_SP:
                    buttonAssignStr = "Asigna las funciones de los botones";
                    break;
                case LANG_GE:
                    buttonAssignStr = "Standard-Tastenbelegung";
                    break;
                case LANG_IT:
                    buttonAssignStr = "Assegna tutte le funzioni tasto";
                    break;
                }
                ShowText(buttonAssignStr, 2);
#else
                func_800F98AC("すべてのボタンを割り当ててください。", 2);
#endif
                PlaySfx(SFX_UI_ERROR);
            }
        }
        break;
#endif
    case MENU_STEP_SYSTEM_CLOAK_LINING:
        MenuHandleCursorInput(&g_Settings.isCloakLiningReversed, 2, 0);
        if (!(g_pads[0].tapped & PAD_MENU_BACK_ALT)) {
            break;
        }
        PlaySfx(SFX_UI_CONFIRM);
        MenuHide(MENU_DG_CLOAK_LINING);
        g_MenuStep = MENU_STEP_SYSTEM;
        break;
    case MENU_STEP_SYSTEM_CLOAK_COLOR:
        MenuHandleCursorInput(&g_MenuNavigation.cursorCloak, 6, 0);
        MenuHandleCursorInput(
            &g_Settings.cloakColors[g_MenuNavigation.cursorCloak], 32, 5);
        if (g_pads[0].tapped & PAD_MENU_BACK_ALT) {
            PlaySfx(SFX_UI_CONFIRM);
            func_800FAC0C(MENU_DG_CLOAK_COLOR);
            g_MenuStep = MENU_STEP_SYSTEM;
        }
        break;
    case MENU_STEP_SYSTEM_WINDOW_COLOR:
        MenuHandleCursorInput(&g_MenuNavigation.cursorWindowColors, 3, 0);
        MenuHandleCursorInput(
            &g_Settings.windowColors[g_MenuNavigation.cursorWindowColors], 16,
            5);
        if (g_pads[0].tapped & PAD_MENU_BACK_ALT) {
            PlaySfx(SFX_UI_CONFIRM);
            MenuHide(MENU_DG_WINDOW_COLORS);
            g_MenuStep = MENU_STEP_SYSTEM;
        }
        break;
    case MENU_STEP_SYSTEM_SOUND:
        MenuHandleCursorInput(&g_Settings.isSoundMono, 2, 0);
        ApplySoundMode();
        if (g_pads[0].tapped & PAD_MENU_BACK_ALT) {
            PlaySfx(SFX_UI_CONFIRM);
            MenuHide(MENU_DG_CFG_SOUND);
            g_MenuStep = MENU_STEP_SYSTEM;
        }
        break;
    case MENU_STEP_SYSTEM_TIME_ATTACK:
        MenuHandleCursorInput(&g_MenuNavigation.cursorTimeAttack, 0x10, 3);
        if (g_pads[0].tapped & PAD_MENU_BACK_ALT) {
            PlaySfx(SFX_UI_CONFIRM);
            MenuHide(MENU_DG_TIME_ATTACK);
            g_MenuStep = MENU_STEP_SYSTEM;
        }
        break;
    case MENU_STEP_RELIC_INIT:
        func_800F9E18(1);
        g_MenuStep++;
        break;
    case MENU_STEP_RELIC_INIT_2:
#ifdef PLATFORM_PSYZ
        RelicInfoBar(1);
#endif
        MenuShow(MENU_DG_INFO_BAR);
        MenuShow(MENU_DG_RELICS);
        func_800F9808(2);
        id = g_MenuNavigation.cursorRelic;
#if SKIP_JP_RELICS
        if (JP_RELICS_HIDDEN && id >= RELIC_JP_0) {
            id += 2; // Skip the two exclusive Japanese relics
        }
#endif
        if (g_Status.relics[id] & RELIC_FLAG_FOUND) {
            ShowText(g_RelicDefs[id].desc, 2);
        }
        func_800F9E18(2);
        g_MenuStep++;
        break;
    case MENU_STEP_RELIC:
#if SKIP_JP_RELICS
#ifdef PLATFORM_PSYZ
        if (!JP_RELICS_HIDDEN) {
            g_Menus[MENU_DG_RELICS].unk16 =
                ((g_MenuNavigation.cursorRelic / 2) * -140) / 15;
        } else
#endif
        g_Menus[MENU_DG_RELICS].unk16 =
            ((g_MenuNavigation.cursorRelic / 2) * -120) / 14;
#else
        g_Menus[MENU_DG_RELICS].unk16 =
            ((g_MenuNavigation.cursorRelic / 2) * -140) / 15;
#endif
        var_s1 = g_MenuNavigation.cursorRelic;
#if SKIP_JP_RELICS
        if (JP_RELICS_HIDDEN && var_s1 >= RELIC_JP_0) {
            var_s1 += 2; // Skip the two exclusive Japanese relics
        }
#endif
        MenuHandleCursorInput(
            &g_MenuNavigation.cursorRelic, NUM_AVAIL_RELICS, 1);
        id = g_MenuNavigation.cursorRelic;
#if SKIP_JP_RELICS
        if (JP_RELICS_HIDDEN && id >= RELIC_JP_0) {
            id += 2; // Skip the two exclusive Japanese relics
        }
#endif
        if (g_pads[0].tapped & PAD_MENU_CONFIRM &&
            g_Status.relics[id] & RELIC_FLAG_FOUND) {
            PlaySfx(SFX_UI_CONFIRM);
            g_Status.relics[id] = g_Status.relics[id] ^ 2;
            if (g_RelicDefs[id].unk0C > 0) {
                for (i = 0; i < NUM_RELICS; i++) {
                    if (i == id) {
                        continue;
                    }
                    if (g_RelicDefs[i].unk0C <= 0) {
                        continue;
                    }
                    g_Status.relics[i] &= ~RELIC_FLAG_ACTIVE;
                }

                if (g_Status.relics[id] & RELIC_FLAG_ACTIVE) {
                    g_Servant = g_RelicDefs[id].unk0C;
#if TARGET == TARGET_PSP
                    func_psp_08932E78(g_Servant - 1);
#endif
                    if (g_Servant == FAM_ACTIVE_SWORD) {
                        if (g_Status.equipment[LEFT_HAND_SLOT] ==
                            ITEM_SWORD_FAMILIAR) {
                            g_Status.equipment[LEFT_HAND_SLOT] =
                                ITEM_EMPTY_HAND;
                            AddToInventory(ITEM_SWORD_FAMILIAR, 0);
                        }
                        if (g_Status.equipment[RIGHT_HAND_SLOT] ==
                            ITEM_SWORD_FAMILIAR) {
                            g_Status.equipment[RIGHT_HAND_SLOT] =
                                ITEM_EMPTY_HAND;
                            AddToInventory(ITEM_SWORD_FAMILIAR, 0);
                        }
                    }
                } else {
                    g_Servant = FAM_ACTIVE_NONE;
                }
            }
        }
        if (var_s1 != id) {
            func_800F9808(2);
            if (g_Status.relics[id] & RELIC_FLAG_FOUND) {
                ShowText(g_RelicDefs[id].desc, 2);
            }
        }

        D_80137608 = 0;
        if (g_Status.relics[id] & RELIC_FLAG_FOUND) {
            D_80137608 = 1;
            LoadEquipIcon(
                g_RelicDefs[id].icon, g_RelicDefs[id].iconPalette, 0x1F);
        }
        if (g_pads[0].tapped & PAD_MENU_BACK) {
            MenuShow(MENU_DG_MAIN);
            MenuShow(MENU_DG_BG);
            MenuHide(MENU_DG_INFO_BAR);
            MenuHide(MENU_DG_RELICS);
#ifdef PLATFORM_PSYZ
            RelicInfoBar(0);
#endif
            D_80137608 = 0;
            g_MenuStep = MENU_STEP_OPENED;
        }
        break;

    case MENU_STEP_SPELL_INIT:
        MenuShow(MENU_DG_INFO_BAR);
        MenuShow(MENU_DG_SPELLS);
        func_800F9808(2);
#ifdef PLATFORM_PSYZ
        FillSpellList(); // the Sword familiar may have changed since
#endif
        func_800F9F40();
#if VERSION >= VER_USPROTO
        func_800F9808(2);
#ifdef PLATFORM_PSYZ
        SpellInfoText();
#else
        id = g_Status.spells[g_MenuNavigation.cursorSpells];
        id ^= SPELL_FLAG_KNOWN;
        ShowText(g_SpellDefs[id].description, 2);
#endif
#endif
        g_MenuStep++;
        break;
    case MENU_STEP_SPELL:
        var_s1 = g_MenuNavigation.cursorSpells;
#ifdef PLATFORM_PSYZ
        // the port menu may have changed the setting over this screen
        if (s_SpellsMode != g_EasySpells) {
            g_MenuStep = MENU_STEP_SPELL_INIT;
            break;
        }
        if (MenuSpellCount() &&
            g_MenuNavigation.cursorSpells >= MenuSpellCount()) {
            g_MenuNavigation.cursorSpells = MenuSpellCount() - 1;
        }
        if (MenuSpellCount())
#endif
            MenuHandleCursorInput(
                &g_MenuNavigation.cursorSpells, MenuSpellCount(), 3);
#if VERSION >= VER_USPROTO
        if (var_s1 != g_MenuNavigation.cursorSpells) {
#else
        if (1) {
#endif
            func_800F9808(2);
#ifdef PLATFORM_PSYZ
            SpellInfoText();
#else
            id = g_Status.spells[g_MenuNavigation.cursorSpells];
            id ^= SPELL_FLAG_KNOWN;
            ShowText(g_SpellDefs[id].description, 2);
#endif
        }
        if (
#ifdef PLATFORM_PSYZ
            !MenuSpellCount() ||
#endif
            (g_pads[0].tapped & PAD_MENU_BACK)) {
            MenuShow(MENU_DG_MAIN);
            MenuShow(MENU_DG_BG);
            MenuHide(MENU_DG_INFO_BAR);
            MenuHide(MENU_DG_SPELLS);
            g_MenuStep = MENU_STEP_OPENED;
        }
        break;
    case MENU_STEP_UNK_32:
        if (func_801025F4()) {
            SetFadeWidth(DISP_STAGE_W);
            SetStageDisplayBuffer();
            func_800FAC48();
            g_MenuStep++;
        }
        break;
    case MENU_STEP_UNK_33:
        if (!g_IsUsingCd) {
            g_GpuBuffers[1].draw.isbg = 0;
            g_GpuBuffers[0].draw.isbg = 0;
            func_801083BC();
            g_MenuStep++;
        }
        break;
    case MENU_STEP_UNK_34:
        func_800F5A90();
        g_MenuStep++;
        break;
    case MENU_STEP_UNK_35:
        func_800F5A90();
        if (g_pads[0].tapped & (PAD_MENU_CONFIRM | PAD_MENU_BACK)) {
            func_801073C0();
            g_CdStep = CdStep_None;
            SetGPUBuffRGBZero();
            SetFadeWidth(DISP_MENU_W);
            SetMenuDisplayBuffer();
            func_800FAC48();
            g_MenuStep++;
        }
        break;
    case MENU_STEP_UNK_36:
        SetFadeMode(FADE_FROM_BLACK);
        func_800F9808(2);
#ifdef PLATFORM_PSYZ
        if (g_MenuNavigation.cursorSpells >= D_801375DC) { // a move
            SpellInfoText();
        } else
#endif
        {
            id = SPELL_AT(g_MenuNavigation.cursorSpells);
            id ^= SPELL_FLAG_KNOWN;
            func_800F98AC(g_SpellDefs[id].description, 2);
        }
        func_800F9F40();
        g_MenuStep++;
        break;
    case MENU_STEP_UNK_37:
        if (func_801025F4() == 0) {
            break;
        }
        g_MenuStep = MENU_STEP_SPELL;
        break;
    case MENU_STEP_EQUIP:
        D_80137948 = 0;
        func_800FB0FC();
        var_s1 = g_MenuNavigation.cursorEquip;
#ifdef PLATFORM_PSYZ
        // Right goes to the Pocket, Left back to the slot it came from; Up and
        // Down stay on the stock slots
        if (g_QuickEnabled) {
            if (IS_QUICK_SLOT()) {
                if (g_pads[0].repeat & PAD_LEFT) {
                    g_MenuNavigation.cursorEquip = s_QuickFrom;
                    PlaySfx(SFX_UI_MOVE);
                }
            } else if (g_pads[0].repeat & PAD_RIGHT) {
                s_QuickFrom = g_MenuNavigation.cursorEquip;
                g_MenuNavigation.cursorEquip = QUICK_SLOT;
                PlaySfx(SFX_UI_MOVE);
            } else {
                MenuHandleCursorInput(
                    &g_MenuNavigation.cursorEquip, NUM_ITEM_SLOTS, 0);
            }
        } else {
            MenuHandleCursorInput(&g_MenuNavigation.cursorEquip, EQUIP_ROWS, 0);
        }
#else
        MenuHandleCursorInput(&g_MenuNavigation.cursorEquip, EQUIP_ROWS, 0);
#endif
        MenuEquipHandlePageScroll(1);
        func_800FB0FC();
        if (var_s1 != g_MenuNavigation.cursorEquip) {
            func_800FADC0();
        }
#ifdef PLATFORM_PSYZ
        // the port menu may have changed the switch over this screen
        if (IS_QUICK_SLOT() && !g_QuickItem &&
            s_PocketHintMode != g_EasySpells) {
            func_800FADC0();
        }
        if (EquipSortOpen(MENU_STEP_EQUIP) ||
            EquipSortKeys(MENU_STEP_EQUIP)) {
            break;
        }
        if (g_pads[0].tapped & PAD_MENU_SORT && D_801375CC == EQUIP_HAND &&
            !g_QuickMode) {
#else
        if (g_pads[0].tapped & PAD_MENU_SORT && D_801375CC == EQUIP_HAND) {
#endif
            PlaySfx(SFX_UI_CONFIRM);
#ifdef PLATFORM_PSYZ
            g_Menus[MENU_DG_EQUIP_SORT].cursorH =
                MENU_INIT[MENU_DG_EQUIP_SORT].cursorH;
#endif
            MenuShow(MENU_DG_EQUIP_SORT);
            g_MenuStep = MENU_STEP_EQUIP_SORT;
            g_EquipOrderType = 0;
        } else if (g_pads[0].tapped & PAD_MENU_BACK) {
            MenuHide(MENU_DG_EQUIP_OVERVIEW);
            MenuHide(MENU_DG_EQUIP_SELECTOR);
            MenuHide(MENU_DG_INFO_BAR);
#ifdef PLATFORM_PSYZ
            g_QuickMode = 0;
            EquipWide(0);
#endif
            MenuShow(MENU_DG_MAIN);
            MenuShow(MENU_DG_BG);
            D_80137844[0] = 0;
            D_80137844[1] = 0;
            D_80137608 = 0;
            g_MenuStep = MENU_STEP_OPENED;
        } else if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
            PlaySfx(SFX_UI_CONFIRM);
        block_191:
            func_800FB0FC();
            if (g_MenuNavigation.cursorEquip < HEAD_SLOT
#ifdef PLATFORM_PSYZ
                || IS_QUICK_SLOT()
#endif
            ) {
                g_MenuStep = MENU_STEP_EQUIP_HAND_INIT;
            } else {
                g_MenuStep = MENU_STEP_EQUIP_ACC_INIT;
            }
        }
        break;
    case MENU_STEP_EQUIP_SORT:
#ifdef PLATFORM_PSYZ
        if (s_SortPick) {
            EquipSortPopup();
            break;
        }
#endif
        func_800FB0FC();
        MenuHandleCursorInput(&g_EquipOrderType, 11, 0);
        MenuEquipHandlePageScroll(0);
#if VERSION == VER_JP12
        if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
#else
        if (g_pads[0].tapped & PAD_MENU_CONFIRM_ALT) {
#endif
            PlaySfx(SFX_UI_CONFIRM);
            func_800FBAC4();
#ifdef PLATFORM_PSYZ
            func_800FAF44(false);
#endif
            g_Menus[MENU_DG_EQUIP_SELECTOR].unk16 = 0;
            g_MenuNavigation.cursorHandEquipType = 0;
            func_800FB0FC();
        } else if (g_pads[0].tapped & (PAD_MENU_BACK
#ifdef PLATFORM_PSYZ
                                       | PAD_MENU_SORT_MODE
#endif
                                       )) {
            MenuHide(MENU_DG_EQUIP_SORT);
            g_MenuStep = MENU_STEP_EQUIP;
        }
        break;
    case MENU_STEP_EQUIP_HAND_INIT:
#ifdef PLATFORM_PSYZ
        if (IS_QUICK_SLOT()) {
            QuickHandStep(true);
            break;
        }
#endif
#ifdef PLATFORM_PSYZ
        func_800FAF44(false);
        if (g_MenuNavigation.cursorHandEquipType >= g_HandListN) {
            g_MenuNavigation.cursorHandEquipType = 0;
            g_Menus[MENU_DG_EQUIP_SELECTOR].h =
                g_Menus[MENU_DG_EQUIP_SELECTOR].unk16 = 0;
        }
        equipId =
            g_Status.equipHandOrder[D_801375D8[g_MenuNavigation.cursorHandEquipType]];
#else
        equipId = g_Status.equipHandOrder[g_MenuNavigation.cursorHandEquipType];
#endif
        func_800FAEC4(
            &g_MenuNavigation.cursorHandEquipType,
            g_Status.equipHandCount[equipId], g_EquipDefs[equipId].description,
            g_EquipDefs[equipId].icon, g_EquipDefs[equipId].iconPalette);
#ifndef PLATFORM_PSYZ
        func_800FAF44(false);
#endif
    case MENU_STEP_EQUIP_HAND:
#ifdef PLATFORM_PSYZ
        if (EquipSortOpen(MENU_STEP_EQUIP_HAND_INIT) ||
            EquipSortKeys(MENU_STEP_EQUIP_HAND_INIT)) {
            break;
        }
        if (IS_QUICK_SLOT()) {
            if (QuickHandStep(false) == 1) {
                goto block_191;
            }
            break;
        }
#endif
        if (g_MenuNavigation.cursorEquip == LEFT_HAND_SLOT) {
            D_801375D0 = LEFT_HAND_SLOT;
        } else {
            D_801375D0 = RIGHT_HAND_SLOT;
        }
        i = func_800FB23C(
            &g_MenuNavigation.cursorHandEquipType, g_Status.equipHandOrder,
            g_Status.equipHandCount, &g_Status.equipment[D_801375D0]);
        if (i == 2) {
#ifdef PLATFORM_PSYZ
            equipId = g_Status.equipHandOrder
                [D_801375D8[g_MenuNavigation.cursorHandEquipType]];
#else
            equipId =
                g_Status.equipHandOrder[g_MenuNavigation.cursorHandEquipType];
#endif
            func_800FAD34(
                g_EquipDefs[equipId].description,
                g_Status.equipHandCount[equipId], g_EquipDefs[equipId].icon,
                g_EquipDefs[equipId].iconPalette);
        } else if (i == 1) {
            goto block_191;
        }
        break;
    case MENU_STEP_EQUIP_ACC_INIT:
#ifdef PLATFORM_PSYZ
        func_800FAF44(true);
        EquipSortClampCursor(EquipSortCursor(false),
                             func_800FD6C4(D_801375CC));
#endif
        equipId =
            g_Status.equipBodyOrder
                [D_801375D8[g_MenuNavigation.cursorEquipType[D_801375D4]]];
        func_800FAEC4(
            &g_MenuNavigation.cursorEquipType[D_801375D4],
            g_Status.equipBodyCount[equipId],
            g_AccessoryDefs[equipId].description, g_AccessoryDefs[equipId].icon,
            g_AccessoryDefs[equipId].iconPalette);
#ifndef PLATFORM_PSYZ
        func_800FAF44(true);
#endif
    case MENU_STEP_EQUIP_ACC:
#ifdef PLATFORM_PSYZ
        if (EquipSortOpen(MENU_STEP_EQUIP_ACC_INIT) ||
            EquipSortKeys(MENU_STEP_EQUIP_ACC_INIT)) {
            break;
        }
#endif
        isSecondAccessory =
            (g_MenuNavigation.cursorEquip == ACCESSORY_2_SLOT) ? 1 : 0;
        i = func_800FB23C(
            &g_MenuNavigation.cursorEquipType[D_801375D4],
            g_Status.equipBodyOrder, g_Status.equipBodyCount,
            &g_Status.wornEquipment[D_801375D4 + isSecondAccessory]);
        if (i == 2) {
            equipId =
                g_Status.equipBodyOrder
                    [D_801375D8[g_MenuNavigation.cursorEquipType[D_801375D4]]];
            func_800FAD34(
                g_AccessoryDefs[equipId].description,
                g_Status.equipBodyCount[equipId], g_AccessoryDefs[equipId].icon,
                g_AccessoryDefs[equipId].iconPalette);
        } else if (i == 1) {
            goto block_191;
        }
        break;
    }
#ifdef PLATFORM_PSYZ
    g_ButtonScreen = g_MenuStep == MENU_STEP_SYSTEM_BUTTONS;
    if (g_MenuStep >= MENU_STEP_EQUIP && g_MenuStep <= MENU_STEP_EQUIP_ACC) {
        g_EquipPadGate = 8;
    } else {
        g_EquipPadGate = 0;
        s_SortPick = false;
    }
    if (D_801377FC[0] < 0) {
        return;
    }
#endif
    if (g_MenuStep >= MENU_STEP_OPENED || g_MenuStep == MENU_STEP_EXIT_BEGIN ||
        g_MenuStep == MENU_STEP_EXIT_4) {
        MenuDraw();
        func_800F9690();
        func_800F96F4();
    }
}

#if VERSION >= VER_USPROTO
void func_800FD39C(s32 x, s32 y, s32 w, s32 h, s32 u, s32 v, s32 pal, s32 _,
                   s32 blend, s32 color) {
    GpuBuffer* gpuBuffer;
    SPRT* sprt;

    sprt = &g_CurrentBuffer->sprite[g_GpuUsage.sp];
    gpuBuffer = g_CurrentBuffer;
    SetSemiTrans(sprt, 0);
    SetShadeTex(sprt, blend);
    sprt->x0 = x;
    sprt->y0 = y;
    sprt->w = w;
    sprt->h = h;
    sprt->u0 = u;
    sprt->v0 = v;
    sprt->b0 = sprt->g0 = sprt->r0 = color;
    sprt->clut = g_ClutIds[pal];
    AddPrim(&gpuBuffer->ot[0x1FF], sprt);
    g_GpuUsage.sp++;
}
#endif

#if VERSION == VER_USPROTO
static char e3_version_banner[] = _S("-E3 Version-");

static void DrawE3BannerChar(char ch, s32 x, s32 y) {
    func_800FD39C(
        x, y, 8, 8, (ch & 0xF) * 8, (ch & 0xF0) >> 1, 0x196, 0x1E, 1, 0);
}

// Draws the "-E3 Version-" label on top of the screen
void DrawE3Banner(void) {
    const s32 ChWidth = 8;
    const char* str = e3_version_banner;
    s32 x = 140;
    char ch;

    while (true) {
        ch = *str++;
        if (ch == 0xFF) {
            ch = *str++;
            if (ch == 0) {
                break;
            }
        }
        DrawE3BannerChar(ch, x, 32);
        x += ChWidth;
    }
    D_80137614 = 1;
    func_800F53D4(0x1E, 0x1FF);
}
#endif

#if TARGET == TARGET_PSP
void DrawHudSubweapon2(void) {
    D_80137614 = 1;
    func_800F97DC();
    func_psp_090EAFA8();
    DrawHudSubweapon();
    switch (g_MenuStep) {
    case MENU_STEP_INIT:
        func_800F84CC();
        func_800F98AC(*D_800A2D58, 0x101);
        func_800FB9BC();
        D_psp_091CDD50 = 0;
        g_MenuNavigation.cursorMain = 0;
        MenuShow(MENU_PSP_EXTRA_2);
        g_MenuStep++;
        break;

    case MENU_STEP_FADE_FROM_GAME:
        if (g_pads[0].tapped & (PAD_MENU_BACK | 8)) {
            PlaySfx(SFX_UI_ERROR);
            g_MenuStep = 0x62;
        } else {
            MenuHandleCursorInput(&g_MenuNavigation.cursorMain, 3, 0);
            if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
                switch (g_MenuNavigation.cursorMain) {
                case 0:
                    PlaySfx(SFX_UI_ERROR);
                    g_MenuStep = 0x62;
                    break;

                case 1:
                    if (D_8006C378 >= 0) {
                        PlaySfx(SFX_UI_CONFIRM);
                        MenuShow(MENU_PSP_EXTRA_3);
                        D_psp_091CDD40 = 1;
                        g_MenuStep = MENU_STEP_EXIT_10;
                    }
                    break;

                case 2:
                    PlaySfx(SFX_UI_CONFIRM);
                    MenuShow(MENU_PSP_EXTRA_3);
                    D_psp_091CDD40 = 1;
                    g_MenuStep = 0x14;
                    break;
                }
            }
        }
        break;

    case MENU_STEP_EXIT_10:
        if (g_pads[0].tapped & PAD_MENU_BACK) {
            PlaySfx(SFX_UI_ERROR);
            MenuHide(MENU_PSP_EXTRA_3);
            g_MenuStep = MENU_STEP_FADE_FROM_GAME;
        } else {
            MenuHandleCursorInput(&D_psp_091CDD40, 2, 0);
            if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
                if (D_psp_091CDD40 == 0) {
                    PlaySfx(SFX_UI_CONFIRM);
                    func_psp_090DFC80();
                    MenuHide(MENU_PSP_EXTRA_3);
                    D_psp_091CDD50 = 1;
                    g_MenuStep = 0x62;
                } else {
                    PlaySfx(SFX_UI_ERROR);
                    MenuHide(MENU_PSP_EXTRA_3);
                    g_MenuStep = MENU_STEP_FADE_FROM_GAME;
                }
            }
        }
        break;

    case 0x14:
        if (g_pads[0].tapped & PAD_MENU_BACK) {
            PlaySfx(SFX_UI_ERROR);
            MenuHide(MENU_PSP_EXTRA_3);
            g_MenuStep = MENU_STEP_FADE_FROM_GAME;
        } else {
            MenuHandleCursorInput(&D_psp_091CDD40, 2, 0);
            if (g_pads[0].tapped & PAD_MENU_CONFIRM) {
                if (D_psp_091CDD40 == 0) {
                    PlaySfx(SFX_UI_CONFIRM);
                    MenuHide(MENU_PSP_EXTRA_3);
                    D_psp_091CDD50 = 1;
                    g_MenuStep = 0x62;
                } else {
                    PlaySfx(SFX_UI_ERROR);
                    MenuHide(MENU_PSP_EXTRA_3);
                    g_MenuStep = MENU_STEP_FADE_FROM_GAME;
                }
            }
        }
        break;

    case 0x62:
        MenuHide(MENU_PSP_EXTRA_2);
        g_MenuStep++;
        break;

    case 0x63:
        if (g_Menus[MENU_PSP_EXTRA_2].unk1C == 2) {
            g_MenuStep++;
        }
        break;

    case 0x64:
        if (D_psp_091CDD50 != 0) {
            SetGameState(Game_GameOver);
            g_GameStep = 0x63;
            PlaySfx(SET_UNPAUSE_SFX_SCRIPTS);
            PlaySfx(SET_KEY_ON_20_21);
            PlaySfx(SET_KEY_ON_22_23);
        }
        D_800974A4 = 0;
        g_GameEngineStep = Engine_Normal;
        g_MenuStep++;
        break;

    case 0x65:
        break;
    }
    MenuDraw();
}
#endif
