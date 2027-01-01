// SPDX-License-Identifier: AGPL-3.0-or-later
// The bestiary's data: the price, who owns it, the list, the page's values and
// the purchase in the save. tools/test/run.py t_bestiary.
#include <game.h>
#include <items.h>
#include <assert.h>
#include <stdio.h>
#include "pc.h"
#include "bestiary.h"

u8 g_CastleFlags[0x300];
u32 g_QuickItem;
u8 g_Playthrough[8];
PlayerStatus g_Status;
EnemyDef g_EnemyDefs[430];
static bool saturn;
Equipment g_EquipDefs[SATURN_DROP_HAND(SATURN_DROP_BASE) + 8];
Accessory g_AccessoryDefs[NUM_BODY_ITEMS];
bool QuickItem_Eligible(u32 id) { return false; }
bool Saturn_Installed(void) { return saturn; }
const char* Lang_Port(int index) { return NULL; }

static void Meet(int entry) {
    g_CastleFlags[ENEMY_LIST_190 + (entry >> 3)] |= 1 << (entry & 7);
}

// cells back to ASCII
static bool Is(const char* cells, const char* text) {
    if (!cells) {
        return false;
    }
    for (; *text; text++, cells++) {
        if ((u8)*cells != *text - 0x20) {
            return false;
        }
    }
    return (u8)*cells == 0xFF;
}

int main(void) {
    static u8 card[0x2000];
    static int known[KILL_ENTRIES];
    PlayerStatusPs1 ps1;
    PlayerStatus out;
    BestiaryInfo info;
    EnemyDef* e;

    // bought once, for 1000 gold; the other two modes never take gold
    assert(!Bestiary_Owned() && Bestiary_ForSale());
    g_Status.gold = BESTIARY_PRICE - 1;
    assert(!Bestiary_Buy() && g_Status.gold == BESTIARY_PRICE - 1);
    g_BestiaryMode = BESTIARY_START;
    g_Status.gold = 5000;
    assert(Bestiary_Owned() && !Bestiary_ForSale() && !Bestiary_Buy());
    assert(g_Status.gold == 5000 && !g_BestiaryBought);
    g_BestiaryMode = BESTIARY_ORIGINAL;
    assert(!Bestiary_Owned() && !Bestiary_ForSale() && !Bestiary_Buy());
    g_BestiaryMode = BESTIARY_BUY;
    g_Status.gold = BESTIARY_PRICE;
    assert(Bestiary_Buy() && g_Status.gold == 0 && Bestiary_Owned());
    assert(!Bestiary_ForSale() && !Bestiary_Buy());
    g_BestiaryMode = BESTIARY_ORIGINAL;
    assert(!Bestiary_Owned() && g_BestiaryBought); // kept for later
    g_BestiaryMode = BESTIARY_BUY;

    // the save keeps it; an older save has none
    Status_ToPs1(&ps1, &g_Status, card + sizeof(SaveData));
    g_BestiaryBought = 0;
    Status_FromPs1(&out, &ps1, card + sizeof(SaveData));
    assert(g_BestiaryBought == 1);
    memset(card, 0, sizeof(card));
    Status_FromPs1(&out, &ps1, card + sizeof(SaveData));
    assert(!g_BestiaryBought && !Bestiary_Owned());

    // the list: the met entries; it opens on the last killed
    assert(Bestiary_Known(known) == 0 && Bestiary_First() == -1);
    Meet(3);
    Meet(9);
    // Dracula leads the list, as at the librarian
    assert(Bestiary_Known(known) == 3 && known[0] == 0 && known[1] == 3 &&
           known[2] == 9);
    assert(Bestiary_First() == 0);
    g_KillLast = 9 + 1;
    g_KillStats[9] = 4;
    g_KillStats[3] = 1;
    assert(Bestiary_First() == 9 && Bestiary_TotalKills() == 5);

    // one page
    assert(!Bestiary_Info(-1, &info) && !Bestiary_Info(KILL_PS1, &info));
    assert(Bestiary_Info(9, &info));
    assert(KillStats_Entry(info.enemyId) == 9 && info.kills == 4);
    e = &g_EnemyDefs[info.enemyId];
    e->hitPoints = 10000;
    e->level = 7;
    e->uncommonItemId = 0x80 + NUM_HAND_ITEMS + 2; // an accessory
    e->rareItemId = 0x80 + 5;                      // a hand item
    g_EquipDefs[5].name = "x";
    assert(Bestiary_Info(9, &info) && info.hp == -1 && info.level == 7);
    assert(info.drop[0].accessory == 2 && info.drop[0].hand == -1);
    assert(info.drop[1].hand == 5 && info.drop[1].hidden);
    assert(!Bestiary_DropName(&info.drop[1]));
    g_CastleFlags[ENEMY_LIST_RAREDROP_1B0 + 1] |= 1 << 1;
    e->uncommonItemId = 4; // money
    assert(Bestiary_Info(9, &info) && !info.drop[1].hidden);
    assert(Bestiary_DropName(&info.drop[1]) == g_EquipDefs[5].name);
    assert(Is(Bestiary_DropName(&info.drop[0]), "$50"));
    assert(Bestiary_Info(0, &info) && info.level == -1);
    // "Holy, Ice" and "None" as cells
    const char* el = Bestiary_Elements(ELEMENT_HOLY | ELEMENT_ICE);
    assert(el[0] == 'H' - 0x20 && el[4] == ',' - 0x20 && el[5] == 0 &&
           el[6] == 'I' - 0x20 && (u8)el[9] == 0xFF);
    assert(Bestiary_Elements(0)[0] == 'N' - 0x20);
    // the Saturn-only entries: with its stages only
    Meet(KILL_ENTRIES - 1);
    g_KillLast = KILL_ENTRIES;
    assert(Bestiary_Count() == KILL_PS1 && Bestiary_Known(known) == 3 &&
           Bestiary_First() == 0);
    g_KillStats[KILL_ENTRIES - 1] = 2;
    assert(Bestiary_TotalKills() == 5); // only the listed rows
    saturn = true;
    assert(Bestiary_TotalKills() == 7);
    assert(Bestiary_Count() == KILL_ENTRIES && Bestiary_Known(known) == 4 &&
           known[3] == KILL_ENTRIES - 1 &&
           Bestiary_First() == KILL_ENTRIES - 1);
    assert(Bestiary_Info(KILL_ENTRIES - 1, &info) && info.enemyId == 425);
    puts("ok");
    return 0;
}
