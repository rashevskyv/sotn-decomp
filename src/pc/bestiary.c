// SPDX-License-Identifier: AGPL-3.0-or-later
// The bestiary's data (bestiary.h), by the rules of the librarian's Enemy list
// (func_us_801B7DF8, src/st/lib/e_shop.c).
#include <game.h>
#include <enemies.h>
#include <items.h>
#include "bestiary.h"
#include "saturn_bestiary.h"
#include "pc.h"
#include "../st/enemy_lookup.h"

extern EnemyDef g_EnemyDefs[]; // src/dra/dra.h
extern Equipment g_EquipDefs[];
extern Accessory g_AccessoryDefs[];

int g_BestiaryMode = BESTIARY_BUY;

bool Bestiary_Owned(void) {
    return g_BestiaryMode == BESTIARY_START ||
           (g_BestiaryMode == BESTIARY_BUY && g_BestiaryBought);
}

bool Bestiary_ForSale(void) {
    return g_BestiaryMode == BESTIARY_BUY && !g_BestiaryBought;
}

bool Bestiary_Buy(void) {
    if (!Bestiary_ForSale() || g_Status.gold < BESTIARY_PRICE) {
        return false;
    }
    g_Status.gold -= BESTIARY_PRICE;
    g_BestiaryBought = 1;
    return true;
}

// the enemy the list shows for an entry: the first one of the table
static int EnemyOf(int entry) {
    int i;

    for (i = 0; i < LEN(g_testCollEnemyLookup); i++) {
        if (g_testCollEnemyLookup[i] == entry + 1) {
            return i;
        }
    }
    return -1;
}

int Bestiary_Count(void) {
    return Saturn_Installed() ? KILL_ENTRIES : KILL_PS1;
}

int Bestiary_EnemyId(int entry) {
    int id;

    if ((u32)entry >= (u32)Bestiary_Count()) {
        return -1;
    }
    if (entry < KILL_PS1) {
        return EnemyOf(entry);
    }
    id = KillStats_SaturnId(entry);
#ifdef ENABLE_SATURN_STAGES
    SaturnBestiary_Record(id);
#endif
    return id;
}

static BestiaryDrop Drop(int code, bool hidden) {
    BestiaryDrop d = {code, -1, -1, code && hidden};
    int item = code - 0x80;

    if (item >= SATURN_DROP_BASE) {
        d.hand = SATURN_DROP_HAND(item);
    } else if (item >= NUM_HAND_ITEMS) {
        d.accessory = item - NUM_HAND_ITEMS;
    } else if (item >= 0) {
        d.hand = item;
    }
    return d;
}

// the port word, else en as cells
static const char* WordOr(int id, const char* en, char* buf) {
    const char* word = id ? Lang_Port(id) : NULL;
    int i;

    if (word) {
        return word;
    }
    for (i = 0; en[i]; i++) {
        buf[i] = en[i] - 0x20;
    }
    buf[i] = (char)0xFF;
    buf[i + 1] = 0;
    return buf;
}

// what is not an item (code < 0x80): the big heart, money, and so on
static const char* CodeName(int code) {
    static const u16 money[] = {1, 25, 50, 100, 250, 400, 700, 1000, 2000, 5000};
    static char cells[24];
    char text[24];
    const char* en;
    int id;

    if (code >= 2 && code < 2 + LEN(money)) {
        snprintf(text, sizeof(text), "$%d", money[code - 2]);
        en = text;
        id = 0;
    } else if (code == 1) {
        en = "Big heart", id = P_BESTIARY_BIG_HEART;
    } else if (code == 12) {
        en = "Heart vessel", id = P_BESTIARY_HEART_VESSEL;
    } else if (code == 13) {
        en = "Meat", id = P_BESTIARY_MEAT;
    } else if (code == 23) {
        en = "Life potion", id = P_BESTIARY_POTION;
    } else {
        en = "Subweapon", id = P_BESTIARY_SUBWEAPON;
    }
    return WordOr(id, en, cells);
}

const char* Bestiary_DropName(const BestiaryDrop* drop) {
    if (!drop->code || drop->hidden) {
        return NULL;
    }
    if (drop->hand >= 0) {
        return g_EquipDefs[drop->hand].name;
    }
    if (drop->accessory >= 0) {
        return g_AccessoryDefs[drop->accessory].name;
    }
    return CodeName(drop->code);
}

const char* Bestiary_Elements(u16 mask) {
    static const u16 bit[] = {
        ELEMENT_HOLY,  ELEMENT_DARK,   ELEMENT_FIRE,  ELEMENT_THUNDER,
        ELEMENT_ICE,   ELEMENT_WATER,  ELEMENT_STONE, ELEMENT_POISON,
        ELEMENT_CURSE, ELEMENT_CUT,    ELEMENT_HIT};
    static const char* const en[] = {"Holy",  "Dark",   "Fire",  "Thunder",
                                     "Ice",   "Water",  "Stone", "Poison",
                                     "Curse", "Cut",    "Hit"};
    static char cells[160];
    char one[16];
    const char* w;
    int i, n = 0;

    for (i = 0; i < LEN(bit); i++) {
        if (!(mask & bit[i])) {
            continue;
        }
        if (n) {
            cells[n++] = ',' - 0x20;
            cells[n++] = 0; // a space
        }
        for (w = WordOr(88 + i, en[i], one); (u8)*w != 0xFF && n < 156; w++) {
            cells[n++] = *w;
        }
    }
    if (!n) {
        return WordOr(87, "None", cells);
    }
    cells[n] = 0xFF;
    cells[n + 1] = 0;
    return cells;
}

bool Bestiary_Info(int entry, BestiaryInfo* out) {
    const EnemyDef* e;
    int id;

    if ((id = Bestiary_EnemyId(entry)) < 0) {
        return false;
    }
    e = &g_EnemyDefs[id];
    out->entry = entry;
    out->enemyId = id;
    out->name = e->name;
    out->level = entry ? e->level : -1;
    out->hp = e->hitPoints > 9999 ? -1 : e->hitPoints;
    out->attack = e->attack;
    out->defense = e->defense;
    out->exp = e->exp;
    out->weak = e->weaknesses;
    out->strong = e->strengths;
    out->immune = e->immunes;
    out->absorb = e->absorbs;
    out->drop[0] = Drop(e->uncommonItemId, false);
    out->drop[1] = Drop(e->rareItemId, !KillStats_RareFound(entry));
    out->kills = KillStats_Kills(entry);
    return true;
}

// The librarian lists Dracula (entry 0) always: his met bit comes only when
// that list opens. Here he joins as soon as any monster is met.
int Bestiary_Known(int* out) {
    int e, n = 1;

    out[0] = 0;
    for (e = 1; e < Bestiary_Count(); e++) {
        if (KillStats_Met(e)) {
            out[n++] = e;
        }
    }
    return n > 1 || KillStats_Met(0) ? n : 0;
}

int Bestiary_First(void) {
    int e = KillStats_Last();

    if (e >= 0 && e < Bestiary_Count() && KillStats_Met(e)) {
        return e;
    }
    for (e = 0; e < Bestiary_Count(); e++) {
        if (KillStats_Met(e)) {
            return 0; // the top of the list
        }
    }
    return -1;
}

u32 Bestiary_TotalKills(void) {
    u32 sum = 0;
    int e;

    for (e = 0; e < Bestiary_Count(); e++) {
        sum += g_KillStats[e];
    }
    return sum;
}
