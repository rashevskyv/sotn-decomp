// SPDX-License-Identifier: AGPL-3.0-or-later
// The bag counts of the Pocket and of a tap that uses an item (quick_item.c):
// python3 tools/test/run.py offline -k quick_item
#include <game.h>
#include <assert.h>
#include <stdio.h>

PlayerStatus g_Status;
Equipment g_EquipDefs[ITEM_WOODLAND_SPELL + 1];
s32 g_PlayableCharacter = PLAYER_ALUCARD;
u32 g_StageId = STAGE_NO3;
static int duplicator, refuse, uses;

void make_all(void) {}
// hand 1 of the stock routine: it refuses, or it runs ReduceWeapon (5D5BC.c)
int func_8010EDB8(void) {
    const u32 id = g_Status.equipment[1];
    if (refuse) {
        return 0;
    }
    uses++;
    if (!duplicator) {
        if (!g_Status.equipHandCount[id]) {
            g_Status.equipment[1] = 0;
        } else {
            g_Status.equipHandCount[id]--;
        }
    }
    return 1;
}
void AddToInventory(u16 id, EquipKind kind) {
    assert(kind == EQUIP_HAND);
    if (g_Status.equipHandCount[id] < 99) {
        g_Status.equipHandCount[id]++;
    }
}

enum { A = 159, B = 160, SWORD = 17 };
#define N(id) g_Status.equipHandCount[id]

int main(void) {
    g_QuickEnabled = 1;
    g_EquipDefs[A].unk13 = g_EquipDefs[B].unk13 = 55;
    g_EquipDefs[A].weaponId = g_EquipDefs[B].weaponId = 255;
    g_Status.equipment[1] = SWORD;

    // from the bag: two, then the last one, then none
    N(A) = 2;
    assert(UseBagItem(A) && N(A) == 1);
    assert(UseBagItem(A) && N(A) == 0);
    assert(!UseBagItem(A) && N(A) == 0 && uses == 2);
    // refused, with one and with two
    refuse = 1;
    N(A) = 1;
    assert(!UseBagItem(A) && N(A) == 1);
    N(A) = 2;
    assert(!UseBagItem(A) && N(A) == 2);
    refuse = 0;
    duplicator = 1;
    N(A) = 1;
    assert(UseBagItem(A) && N(A) == 1);
    duplicator = 0;
    // not in the prologue, not a weapon, not another character
    assert(!UseBagItem(SWORD));
    g_StageId = STAGE_ST0;
    assert(!UseBagItem(A));
    g_StageId = STAGE_NO3;
    g_PlayableCharacter = PLAYER_RICHTER;
    assert(!UseBagItem(A) && N(A) == 1);
    g_PlayableCharacter = PLAYER_ALUCARD;
    assert(g_Status.equipment[1] == SWORD && !g_QuickUse);

    // the Pocket: put, swap, empty; nothing lost or doubled
    N(A) = 2, N(B) = 1;
    assert(QuickItem_Put(A) && g_QuickItem == A && N(A) == 1);
    assert(QuickItem_Put(A) && g_QuickItem == A && N(A) == 1);
    assert(QuickItem_Put(B) && g_QuickItem == B && N(A) == 2 && N(B) == 0);
    assert(!QuickItem_Put(SWORD) && g_QuickItem == B);
    // the item left in the Pocket when the use mode starts goes back
    assert(QuickItem_Put(0) && !g_QuickItem && N(B) == 1);
    N(A) = 0;
    assert(!QuickItem_Put(A) && !g_QuickItem);
    // a full bag: it stays in the Pocket
    g_QuickItem = B, N(B) = 99;
    assert(!QuickItem_Put(0) && g_QuickItem == B && N(B) == 99);
    // the Pocket button still runs the same core
    N(B) = 1;
    assert(UseQuickItem() && g_QuickItem == B && N(B) == 0);
    assert(UseQuickItem() && !g_QuickItem && N(B) == 0);
    puts("quick item ok");
    return 0;
}
