// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SOTN_WOODLAND_SPELL_H
#define SOTN_WOODLAND_SPELL_H

#include "game.h"

enum {
    WOODLAND_SPELL = ITEM_WOODLAND_SPELL,
    WOODLAND_COMBO = 0x4000,
    WOODLAND_MP = 30,
    E_WOODLAND_FLASH = E_POCKET_FOOD + 1,
    E_WOODLAND_VINE,
    E_WOODLAND_THORNS,
};

bool Balance_WoodlandActive(void);
Entity* WoodlandSpell_Spawn(unsigned hand);
void EntityWoodlandFlash(Entity* self);
void EntityWoodlandVine(Entity* self);
void EntityWoodlandThorns(Entity* self);
#endif
