// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SOTN_WOODLAND_SPELL_H
#define SOTN_WOODLAND_SPELL_H

#include "game.h"

enum {
    WOODLAND_SPELL = ITEM_WOODLAND_SPELL,
    WOODLAND_COMBO = 0x4000,
    WOODLAND_MP = 30,
    WOODLAND_NAME = 600,
    WOODLAND_HELP = 601,
    E_WOODLAND_FLASH = E_POCKET_FOOD + 1,
    E_WOODLAND_VINE,
    E_WOODLAND_THORNS,
};

#define WOODLAND_NAME_EN "Forest Protection"
#define WOODLAND_HELP_EN "Forest Shield + Rod/Mablung"
// the same for the 12x16 text (ShowText, Shift-JIS): full-width + and /
#define WOODLAND_HELP_SJIS "Forest Shield ＋ Rod／Mablung"

bool Balance_WoodlandActive(void);
Entity* WoodlandSpell_Spawn(unsigned hand);
void EntityWoodlandFlash(Entity* self);
void EntityWoodlandVine(Entity* self);
void EntityWoodlandThorns(Entity* self);
#endif
