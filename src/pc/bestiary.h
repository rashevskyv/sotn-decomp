// SPDX-License-Identifier: AGPL-3.0-or-later
// The bestiary: who owns it and what it says about each monster. One source for
// the Start menu page (src/dra/menu.c) and the bottom screen. An entry is the
// index of the librarian's Enemy list (kill_stats.h).
#ifndef BESTIARY_H
#define BESTIARY_H
#include <game.h>
#include "kill_stats.h"

// the "bestiary" setting (ini_keys.h)
enum { BESTIARY_BUY, BESTIARY_START, BESTIARY_ORIGINAL };
#define BESTIARY_PRICE 1000

extern int g_BestiaryMode;

// its words in tools/lang/{uk,es}/*_port.json
enum {
    P_BESTIARY = 1100, // the row's and the page's name
    P_BESTIARY_HELP,
    P_BESTIARY_BUY,
    P_BESTIARY_START,
    P_BESTIARY_ORIGINAL,
    P_BESTIARY_DESC, // the Start menu's line under its row
    P_BESTIARY_NONE, // "No monsters yet."
    P_BESTIARY_KILLED,
    P_BESTIARY_COMMON,
    P_BESTIARY_RARE,
    P_BESTIARY_BIG_HEART,
    P_BESTIARY_HEART_VESSEL,
    P_BESTIARY_MEAT,
    P_BESTIARY_POTION,
    P_BESTIARY_SUBWEAPON,
    P_BESTIARY_SHOP, // the librarian's row while it is for sale, with the price
};

// the Start menu has its row, the bottom screen its Monsters page
bool Bestiary_Owned(void);
// the librarian's row asks for the price
bool Bestiary_ForSale(void);
// takes the gold; false: not enough, or nothing to sell
bool Bestiary_Buy(void);

typedef struct {
    int code;      // the EnemyDef drop code, 0: no drop
    int hand;      // g_EquipDefs index for the name and icon, -1: not one
    int accessory; // g_AccessoryDefs index, -1: not one
    bool hidden;   // the rare drop, not found yet: show no name and no icon
} BestiaryDrop;

typedef struct {
    int entry, enemyId;
    const char* name; // cells, FF end; NULL: the record has none
    int level;        // -1: "??"
    int hp;           // -1: "????"
    int attack, defense, exp;
    u16 weak, strong, immune, absorb; // ELEMENT_* bits
    BestiaryDrop drop[2];             // the common one, the rare one
    u32 kills;
} BestiaryInfo;

// the entries of this install: the Saturn-only ones with its stages only
int Bestiary_Count(void);
// the g_EnemyDefs row of an entry, filled; -1: no such entry
int Bestiary_EnemyId(int entry);
bool Bestiary_Info(int entry, BestiaryInfo* out);
// what a shown drop is called: cells, FF end. NULL: no drop, or hidden
const char* Bestiary_DropName(const BestiaryDrop* drop);
// the name of element i of elements.h, "None" for -1: cells, FF end
const char* Bestiary_ElementName(int i);
// the known entries in the list's order; out holds KILL_ENTRIES
int Bestiary_Known(int* out);
// the entry to open on: the last killed, else the first known, -1: none
int Bestiary_First(void);
u32 Bestiary_TotalKills(void);

#endif
