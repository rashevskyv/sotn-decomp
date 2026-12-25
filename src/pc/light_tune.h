// SPDX-License-Identifier: AGPL-3.0-or-later
// The numbers of the dynamic light (light_tune.c): for the light code and the
// /light page of the editor server.
#ifndef LIGHT_TUNE_H
#define LIGHT_TUNE_H

#include <stdbool.h>

// the kinds: LIGHT_CANDLE .. LIGHT_LANTERN of room_light.h, then the crystal
enum { TUNE_CRYSTAL = 9, TUNE_KINDS };
typedef struct {
    short look[2];             // relief, shine
    short room[3];             // darkness, power, far
    short kind[TUNE_KINDS][5]; // strength, radius, warm, sway, flicker
} LightTune;

// the values of a room; the pointer stays valid, the content changes with the
// next call for another room
const LightTune* LightTune_At(int stage, int left, int top, bool save);
// lights of each kind in the room on screen; the light code writes it
extern unsigned char g_LightTuneHere[TUNE_KINDS];
// page button: the picture without the light, not saved
extern bool g_LightTuneOff;

// For the editor page. A scope is one set of rooms; "what" is one line of
// numbers: look, room, then the kinds.
enum { TUNE_ALL, TUNE_SAVE, TUNE_STAGE, TUNE_ROOM, TUNE_SCOPES };
enum { TUNE_LOOK, TUNE_ROOMVAL, TUNE_KIND0, TUNE_WHATS = 2 + TUNE_KINDS };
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
const char* LightTune_Save(void); // NULL or the error
// all current values as data/light/light.txt has them
const char* LightTune_Text(void);

#endif
