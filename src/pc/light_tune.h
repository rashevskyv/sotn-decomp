// SPDX-License-Identifier: AGPL-3.0-or-later
// The numbers of the dynamic light (light_tune.c): for the light code and the
// /light page of the editor server.
#ifndef LIGHT_TUNE_H
#define LIGHT_TUNE_H

#include <stdbool.h>

// the kinds: LIGHT_CANDLE .. LIGHT_LANTERN of room_light.h, then the crystal,
// the stained glass (glass_light.c) and the teleport disc
enum {
    TUNE_CRYSTAL = 9,
    TUNE_ROSE,
    TUNE_GLASS,
    TUNE_HALL,
    TUNE_PORTAL,
    TUNE_KINDS
};
enum { LIGHT_ONES = 32 }; // own strengths of one room
typedef struct {
    short look[3];             // relief, shine, all light %
    short room[3];             // darkness, power, far
    short kind[TUNE_KINDS][5]; // strength, radius, warm, sway, flicker
    short one[LIGHT_ONES][3];  // one source: x, y in room px, strength %
    int ones;
    // the darkness of a room, as its lights leave it (method 4 of the mock-up):
    // % less with lights, % of the view lit that counts as all of it, colour of
    // the lights in the dark, relief without a light
    short dark[4];
    short wall[3]; // front stone: lit %, depth in px, % darker deep inside
} LightTune;

// the values of a room; the pointer stays valid, the content changes with the
// next call for another room
const LightTune* LightTune_At(int stage, int left, int top, bool save);
// lights of each kind in the room on screen; the light code writes it
extern unsigned char g_LightTuneHere[TUNE_KINDS];
// page button: the picture without the light, not saved
extern bool g_LightTuneOff;

// For the editor page. A scope is one set of rooms; "what" is one line of
// numbers: look, room, the kinds, then dark and wall (as look: one line for
// the whole game).
enum { TUNE_ALL, TUNE_SAVE, TUNE_STAGE, TUNE_ROOM, TUNE_SCOPES };
enum {
    TUNE_LOOK,
    TUNE_ROOMVAL,
    TUNE_KIND0,
    TUNE_DARK = TUNE_KIND0 + TUNE_KINDS,
    TUNE_WALL,
    TUNE_WHATS
};
// the line of one source: not in the loops over TUNE_WHATS, scope room only
enum { TUNE_ONE = 31 };
_Static_assert((int)TUNE_WHATS <= (int)TUNE_ONE, "what has 5 bits of the key");
int LightTune_What(const char* name);  // -1: unknown
const char* LightTune_Name(int what);
int LightTune_Count(int what);         // numbers in the line
// the entry of exactly this scope, or NULL
const short* LightTune_Get(
    int scope, int stage, int left, int top, int what);
// LightTune_Count(what) numbers; returns NULL or the error
const char* LightTune_Set(
    int scope, int stage, int left, int top, int what, const long* v);
// back to the built-in numbers; an entry with none goes
void LightTune_Reset(int scope, int stage, int left, int top, int what);
// the built-in numbers of this line, or NULL
const short* LightTune_Base(
    int scope, int stage, int left, int top, int what);
// own strength of the source at room px x, y (2 px, as the light code matches
// live candles): 100 = as its kind
int LightTune_One(const LightTune* t, int x, int y);
int LightTune_OneBase(int stage, int left, int top, int x, int y); // built in
// 0..200; returns NULL or the error
const char* LightTune_SetOne(
    int stage, int left, int top, int x, int y, long v);
void LightTune_ResetOne(int stage, int left, int top, int x, int y);
const char* LightTune_Save(void); // NULL or the error
// all current values as data/light/light.txt has them
const char* LightTune_Text(void);

#endif
