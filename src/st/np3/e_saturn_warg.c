// SPDX-License-Identifier: AGPL-3.0-or-later
// PC, Saturn Maria: NO3's Warg in NP3 (C150). On the Saturn, Maria's first
// enemy in the Castle Entrance is a Warg (STAGE_0X room 0, entity 0x4A at
// Saturn x 480, PSX x 384). stage_np3.c puts it in room 0 in place of the
// Owl Knight and loads its graphics.
#include "np3.h"
#include "sfx.h"

#ifdef NP3_SATURN_WARG
#define E_ID_4B E_SATURN_WARG_PART
#define E_EXPLODE_PUFF_TRANS E_SATURN_WARG_PUFF
void EntityExplosionVariants(Entity* self); // e_misc.h
#include "../e_warg.h"
#endif
