// SPDX-License-Identifier: AGPL-3.0-or-later
// What the /light page of the editor server needs from the game (light_page.c):
// the light sources of the room and a picture of the game. Needs game.h before
// it.
#ifndef LIGHT_PAGE_H
#define LIGHT_PAGE_H

typedef struct {
    short x, y; // of the flame, room px
    short kind; // of light_tune.h
} LightDot;

// once per room load: the entity list of the room, broken candles too
void LightPage_List(const u16* list);
// the sources of the room on screen, the save crystal last; returns the count
int LightPage_Sources(const LightDot** out);

void LightPage_Want(void);   // the next frame gives a picture
void LightPage_Add(void* ot); // once a frame
// the last picture, to free(), or NULL: s16 {w, h, x, y, stage, left, top, 0},
// then w * h RGB, top row first; x, y: room px 0,0 in the picture
void* LightPage_Take(int* size);

#endif
