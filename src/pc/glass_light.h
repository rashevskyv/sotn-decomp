// SPDX-License-Identifier: AGPL-3.0-or-later
// The light of the stained-glass windows of the Royal Chapel and its inverted
// twin (glass_light.c). The look: research/web/lighting (index.html). Needs
// game.h before it.
#ifndef GLASS_LIGHT_H
#define GLASS_LIGHT_H

#include <stdbool.h>
#include "light_tune.h"

enum { GLASS_WINS = 7 }; // windows of one room at most

// the game half
// a new room; stone: 1 byte a tile, != 0 stone, g_Tilemap.hSize * 16 a row
void GlassLight_Load(const u8* stone);
// each frame of a lit room; buf: 0 or 1, the frame buffer
void GlassLight_Fill(int buf, const LightTune* tune);
bool GlassLight_On(void); // our light replaces that of the hall's entity
// the panes that shine now: middle x, y in px of the room on screen, strength
// 0..1. Returns how many
int GlassLight_Panes(float (*pane)[3]);

// the GL half
typedef struct {
    unsigned lit; // light on things; a: the glass itself, it does not get dark
    unsigned air; // light in the air before everything, to be screened over
    unsigned sky; // the same where the room shows the hall behind it; else 0
    float slant[2];
} GlassLit;
// draws them for that frame: w, h: the view in game px; x, y: where the room's
// corner lies in it. false: no rays. Texel (i, j) is the game px (i, j) of the
// view, row 0 on top, as in P5 of room_light_glsl.h. Leaves another framebuffer
// and viewport bound
bool GlassLight_Draw(int buf, int w, int h, int x, int y, GlassLit* out);
void GlassLight_Warm(void); // compiles, at the start of the game

#endif
