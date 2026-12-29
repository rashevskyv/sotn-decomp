// SPDX-License-Identifier: AGPL-3.0-or-later
// The crystal of the save rooms as a lamp: a light inside a ball of stained
// glass. The light goes through the glass onto the walls. It goes out
// with the ball: nothing is inside the coffin.
// The mock-up: research/web/lighting (index.html). Needs game.h before it.
#ifndef SAVE_LIGHT_H
#define SAVE_LIGHT_H

#include <math.h>
#include <stdbool.h>

// of 4096: what the ball turns in a game frame while it waits (62DEC.c)
#define SAVE_LIGHT_IDLE_TURN 6
// the heartbeat's envelope, without the ball: 1 at a beat, then down
static inline float SaveLight_Throb(unsigned timer) {
    const int f = timer & 127;

    return f > 120 ? (f - 120) / 8.f : expf(-f / 16.f);
}

// --- the game, src/dra/62DEC.c: what it would draw ---
// a new set of faces. shape, open: arg0, arg2 of func_80104790; turn: its
// angle round Y (4096 a turn); y: of the middle on the 256 x 240 screen
void SaveLight_Begin(int shape, int open, int turn, int y);
// one face: v before the matrix; the uv, clut and drawMode of p are set.
// Hides p when the light draws the face itself
void SaveLight_Piece(
    const MATRIX* m, const SVECTOR v[3], bool front, Primitive* p);
// the lines round the ball: a new set, then each
void SaveLight_Wires(void);
void SaveLight_Wire(Primitive* p, bool front);

// the light went off after the prims were hidden (the port menu holds the
// game, so no new set comes): they show again
void SaveLight_Show(void);

// --- the light, room_light.c ---
typedef struct {
    float k;      // of the light now, without the fade
    float beat;   // SaveLight_Pulse: how bright the glass and the glow are
    float radius; // px
    float col[3];
    float power; // of the room's lights, 1: whole
    float dark;  // of the room, 0..1
    float glass; // 0..1: how much colour the glass gives (the page's sway)
    float fade;  // 0..1: how much of the lamp is on
} SaveLightLook;

// true while a save room has its lamp; where it is, in room px
bool SaveLight_Lamp(float* x, float* y);
// the heartbeat; 0: the ball is gone. flicker: 0..1
float SaveLight_Pulse(float flicker);
// queues the ball or the coffin of this frame, behind and before Alucard;
// buf: 0 or 1, the frame buffer; left, top: the room's scroll
void SaveLight_Add(OT_TYPE* ot, int buf, const SaveLightLook* look);
// GL: draws the glass of that frame round the light as a cube map (from the
// light out, room axes: x right, y down, z into the wall). Returns it; lod:
// the level to read. Leaves another framebuffer and viewport bound
unsigned SaveLight_Cube(int buf, float* lod);
void SaveLight_Warm(void); // compiles, at the start of the game

// --- the fog, room_fog.c: the same lamp for the frame queued last ---
typedef struct {
    float x, y;    // draw coordinates
    unsigned cube; // 0: no glass picture yet
    float lod;
    float spin; // 0: still .. 1: turning fast; the fog is sucked in while it turns
    SaveLightLook look;
} SaveLightFog;
// false: no lamp in this frame
bool SaveLight_Fog(SaveLightFog* out);

#endif
