// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef ARMOUR_DRAW_H
#define ARMOUR_DRAW_H

#include <game.h>

// The glints of the Axe Knight's armour move to the side of the flames near him. RenderEntities (4B758.c) calls these.
void ArmourDraw_Frame(void); // once a frame, before the first part
// part: the 11 words of the part in the sprite bank; poly: its quad, ot: its slot. Call it before the quad's addPrim.
void ArmourDraw_Part(const Entity* e, const s16* part, const POLY_GT4* poly, OT_TYPE* ot);

#endif
