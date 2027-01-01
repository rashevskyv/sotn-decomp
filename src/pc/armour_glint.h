#ifndef ARMOUR_GLINT_H
#define ARMOUR_GLINT_H

// The glints of a piece of armour, moved to the side of the light. Nothing is painted: a picture here is a piece of
// a sprite as palette numbers, one byte each, row by row, with an empty border of one dot all round it (w and h
// include the border), and the result holds the same numbers in other places.
// Port of research/web/lighting/armour.py, the simulation the look was judged on: keep the two in step.

#include <stdint.h>

#define ARMOUR_GLINT_SIDE 96 // the biggest piece, border included
#define ARMOUR_GLINT_TURNS 16

// Cuts a piece of the Axe Knight into plates: plate[] gets 0 where a dot stays as painted, else the number of the
// plate. row: which of his two palettes the piece has (0: the armour, 1: the shield). head: it carries the plume.
void ArmourGlintPlates(const uint8_t* idx, int w, int h, int row, int head, uint8_t* plate);

// The piece as a light from `turn` sees it. Turn 0 is the artist's own light, up left, and gives idx back; the turns
// go clockwise on screen. idx and plate lie as drawn on screen (mirrored already). clut: his PS1 colours.
void ArmourGlintRelit(const uint8_t* idx, const uint8_t* plate, int w, int h, const uint16_t* clut, int turn,
                      uint8_t* out);

#endif
