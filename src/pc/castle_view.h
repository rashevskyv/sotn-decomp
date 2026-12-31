// SPDX-License-Identifier: AGPL-3.0-or-later
// The painted castle map (sotn.ini castle_map): another picture for the SELECT
// map and the warp portal map. It reads the same explored cells as the classic
// map. The classic map stays: with castle_map = classic, and when a file of
// the painted one is missing or not loaded yet.
#ifndef SOTN_CASTLE_VIEW_H
#define SOTN_CASTLE_VIEW_H

#include <stdbool.h>
#include <stddef.h>

enum {
    CASTLE_MAP_CLASSIC,
    CASTLE_MAP_LIVING,
    CASTLE_MAP_ENGRAVING,
    CASTLE_MAP_INK,
    CASTLE_MAP_SILHOUETTE,
    CASTLE_MAP_PARCHMENT,
    CASTLE_MAP_LOOKS
};
extern int g_CastleMapLook; // one of the above

// a file of the painted map (in the program, else in data/CASTLEMAP), to
// free(); NULL: none
void* CastleView_File(const char* name, size_t* size);
// <name>.png of disks/castlemap as RGBA32, or NULL; SDL_DestroySurface it
struct SDL_Surface* CastleView_Picture(const char* name);
// a GL program of two shader bodies without #version, or 0 (logged)
unsigned CastleView_Program(const char* vertex, const char* fragment);
bool CastleView_HasFiles(void); // the painted map is there
void CastleView_OnFrame(void);  // every frame: load and free the files
void CastleView_Open(void);     // a map opens: round the hero
bool CastleView_On(void);       // the map screen shows this picture
// The port page is shown one present after it is built, so the painting waits:
// Step once a frame before the page is built, Show when the page is submitted
void CastleView_Step(void);
void CastleView_Show(void);
void CastleView_ToggleOld(void); // the classic map over this one, in its size
// the painted rooms in the minimap box (window pixels) that begins at cell
// fx, fy; false: not loaded, the caller draws the classic minimap. secrets: a
// bit for each open secret passage, a change paints the rooms again
bool CastleView_Mini(int x, int y, int w, int h, int fx, int fy, int cols,
                     int rows, int secrets);
const unsigned char* PortMenu_MapColors(void); // port_menu.c: 16 r, g, b
void CastleView_Shutdown(void); // the game ends: wait for the loading thread

// the view: cells of the castle, pixels of the window
void CastleView_Zoom(int direction, int x, int y); // at a pointer; x < 0: none
void CastleView_Pan(float dx, float dy); // the picture moves by that much
void CastleView_PanFrame(int dx, int dy); // the same in game pixels
void CastleView_Follow(float cx, float cy); // a cell comes to the middle
void CastleView_CellAt(int x, int y, float* cx, float* cy);
void CastleView_PointOf(float cx, float cy, int* x, int* y);

// the names of the areas (port_menu.c draws the text)
int CastleView_LabelSize(void); // window pixels a pixel of the font; 0: no names
// the next known area from *i on: its stage, the middle of its name in window
// pixels, its colour; false at the end
bool CastleView_Label(int* i, int* stage, int* x, int* y, unsigned char rgb[3]);

// the window hooks of psyz: they also draw the HD movies (fmv_hd.h)
void CastleView_Hook(void);

#endif
