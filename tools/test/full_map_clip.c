// SPDX-License-Identifier: AGPL-3.0-or-later
#include <assert.h>
#include <stdlib.h>
#include "full_map.h"
#include "video_layout.h"

typedef struct {
    int x, y, w, h;
} RECT;
typedef RECT DR_AREA;
typedef struct {
    int ofs[2];
    RECT clip;
} DRAWENV;
typedef struct {
    DRAWENV draw;
} GpuBuffer;
typedef int POLY_GT4;
typedef void* OT_TYPE;

static GpuBuffer g_GpuBuffers[2];
static GpuBuffer* g_CurrentBuffer;
FullMapView g_FullMapView;
enum { FULL_MAP_TEXTURE, FULL_MAP_PLAYER, FULL_MAP_WARP, FULL_MAP_QUADS };
static void* packets[3];
static int count;

static void SetDrawArea(DR_AREA* packet, RECT* rect) { *packet = *rect; }
static void AddPrim(OT_TYPE* ot, void* packet) {
    (void)ot;
    assert(count < 3);
    packets[count++] = packet;
}

enum { PAD_L2 = 1, PAD_R2 = 2, PAD_L1 = 4, PAD_L3 = 8, PAD_R3 = 16 };
typedef unsigned short u16;
static struct {
    int pressed, previous, tapped;
} g_pads[1];
static int is_open, g_WarpMapCursor[3];
static int viewer;
static int MapHints_Busy(void) { return viewer; }
static void MapHints_Follow(void) {}
static int stick_x, stick_y;
static int right_y, zooms, old_map;
static void ReadStick(int right, int* x, int* y) {
    *x = right ? 0 : stick_x; // the left stick pans, the right one zooms
    *y = right ? right_y : stick_y;
}
static void CastleView_ToggleOld(void) { old_map ^= 1; }
// the painted map (castle_view.h): on, it takes the zoom and the stick
static int painted, pan_x, pan_y;
static int CastleView_On(void) { return painted; }
static void CastleView_Zoom(int direction, int x, int y) {
    (void)x, (void)y;
    zooms += direction;
}
static void CastleView_PanFrame(int dx, int dy) {
    pan_x += dx;
    pan_y += dy;
}
// the overlay space of port_menu.c, for MapSpace
static int ov_s, ov_x, ov_y, ov_dw, ov_dh;
static int map_k, map_m, map_cx, map_cy;

#include "full_map_impl.inc"

// the teleport map: every texel of a cell is s / 64 map pixels, any origin
static void CheckCastleWalls(void) {
    for (int inv = 0; inv < 2; inv++) {
        for (int step = 1; step <= 12; step++) {
            for (int o16 = -4000; o16 < 4000; o16 += 137) {
                for (int t = 0; t < 256; t++) {
                    assert(TexPos(o16, step * 64, t + 1, inv) -
                               TexPos(o16, step * 64, t, inv) ==
                           step);
                }
            }
        }
    }
}

// its tiles are signed 11 bits and a unit is a whole number of map pixels
static void CheckMapSpace(int w, int h) {
    ov_dw = w;
    ov_dh = h;
    ov_s = MAX(1, MIN((h + 120) / 240, w / 256));
    ov_x = (w - 256 * ov_s) / 2;
    ov_y = (h - 240 * ov_s) / 2;
    MapSpace();
    assert(map_m * map_k == ov_s);
    assert(-ov_x / map_k - map_cx >= -1024);
    assert((w - ov_x) / map_k - map_cx <= 1023);
    assert(-ov_y / map_k - map_cy >= -1024);
    assert((h - ov_y) / map_k - map_cy <= 1023);
}

static void CheckClip(int buffer, int slot) {
    POLY_GT4 quad;
    VideoLayout layout = {
        .fb = {256, 240},
        .canvas = {432, 256},
        .screen = {-88, -8, 344, 248},
    };
    int x = buffer * 256;
    g_CurrentBuffer = &g_GpuBuffers[buffer];
    g_CurrentBuffer->draw = (DRAWENV){{x, 0}, {x, 0, 256, 240}};
    count = 0;
    FullMap_AddQuad(NULL, &quad, slot);
    assert(count == 3 && packets[1] == &quad);
    // AddPrim prepends, so packet 2 clips and packet 0 restores.
    RECT clip = *(RECT*)packets[2], restore = *(RECT*)packets[0];
    PsyzRect scissor = VideoLayout_MapArea(
        &layout, x, 0, Psyz_RectFromSize(clip.x, clip.y, clip.w, clip.h), 1);
    assert(scissor.sx >= 88 && scissor.ex <= 344);
    assert(scissor.sy >= 8 && scissor.ey <= 248);
    assert(scissor.sx < 216 && scissor.ex > 216);
    assert(scissor.sy < 128 && scissor.ey > 128);
    assert(restore.x == x && restore.y == 0);
    assert(restore.w == 256 && restore.h == 240);
}

static void CheckWarpVisible(void) {
    int x = FullMap_Point(&g_FullMapView, FullMap_RoomX(60, 0), 0);
    int y = FullMap_Point(&g_FullMapView, FullMap_RoomY(56, 0), 1);
    assert(x >= 1 && x < 255 && y >= 1 && y < 239);
}

static void CheckZoom(int warp) {
    FullMap_Reset(&g_FullMapView, 0);
    g_WarpMapCursor[0] = warp;
    g_WarpMapCursor[1] = 60;
    g_WarpMapCursor[2] = 56;
    g_pads[0].pressed = PAD_R2;
    g_pads[0].tapped = 0;
    FullMap_Input(); // a held button is not a new step
    assert(g_FullMapView.scale == FULL_MAP_ONE);
    g_pads[0].tapped = PAD_R2;
    for (int i = 0; i < 100; i++) {
        FullMap_Input();
        if (warp) {
            CheckWarpVisible();
        }
    }
    assert(g_FullMapView.scale == FULL_MAP_MAX);
    if (!warp) {
        int x = FullMap_Point(&g_FullMapView, FullMap_RoomX(60, 0), 0);
        int y = FullMap_Point(&g_FullMapView, FullMap_RoomY(56, 0), 1);
        assert(x >= 256 && y >= 240);
    }
    g_pads[0].pressed = g_pads[0].tapped = PAD_L2;
    for (int i = 0; i < 100; i++) {
        FullMap_Input();
        if (warp) {
            CheckWarpVisible();
        }
    }
    assert(g_FullMapView.scale == FULL_MAP_ONE);
    assert(g_FullMapView.x == 0 && g_FullMapView.y == 0);
}

// the stick moves the map on the screen: left is left, up (SDL y < 0) is up
static void CheckStick(void) {
    FullMap_Reset(&g_FullMapView, 0);
    g_WarpMapCursor[0] = 0;
    FullMap_Zoom(&g_FullMapView, 1);
    g_pads[0].pressed = g_pads[0].tapped = 0;
    int x = FullMap_Point(&g_FullMapView, 128, 0);
    int y = FullMap_Point(&g_FullMapView, 120, 1);
    stick_x = stick_y = -32767;
    viewer = 1;
    g_pads[0].pressed = g_pads[0].tapped = PAD_R2;
    FullMap_Input();
    assert(g_FullMapView.scale == 2);
    assert(FullMap_Point(&g_FullMapView, 128, 0) == x);
    assert(FullMap_Point(&g_FullMapView, 120, 1) == y);
    viewer = 0;
    g_pads[0].pressed = g_pads[0].tapped = 0;
    FullMap_Input();
    assert(FullMap_Point(&g_FullMapView, 128, 0) < x);
    assert(FullMap_Point(&g_FullMapView, 120, 1) < y);
    painted = 1; // there the stick moves the view: left, and the map goes right
    FullMap_Input();
    assert(pan_x > 0 && pan_y > 0);
    painted = 0;
    stick_x = stick_y = 0;
}

// one step as the right stick passes half its way, then one each 12 frames;
// R3 alone puts the old map on as it is let go
static void CheckRightStick(void) {
    painted = 1;
    g_pads[0].pressed = g_pads[0].tapped = 0;
    zooms = 0;
    right_y = -32767;
    for (int i = 0; i < 25; i++) {
        FullMap_Input();
    }
    assert(zooms == 3);
    right_y = 0;
    FullMap_Input();
    right_y = 32767;
    FullMap_Input();
    assert(zooms == 2);
    right_y = 0;
    g_pads[0].pressed = g_pads[0].tapped = PAD_R3;
    FullMap_Input();
    assert(!old_map);
    g_pads[0].pressed = g_pads[0].tapped = 0;
    FullMap_Input(); // let go while the map was closed
    assert(!old_map);
    g_pads[0].pressed = g_pads[0].tapped = PAD_R3;
    FullMap_Input();
    g_pads[0].pressed = g_pads[0].tapped = 0;
    g_pads[0].previous = PAD_R3;
    FullMap_Input();
    assert(old_map);
    g_pads[0].pressed = g_pads[0].tapped = PAD_R3 | PAD_L3; // the port menu
    FullMap_Input();
    g_pads[0].pressed = g_pads[0].tapped = 0;
    g_pads[0].previous = PAD_R3 | PAD_L3;
    FullMap_Input();
    assert(old_map);
    g_pads[0].previous = 0;
    painted = 0;
}

int main(void) {
    CheckStick();
    CheckRightStick();
    CheckCastleWalls();
    CheckMapSpace(256, 240);
    CheckMapSpace(1280, 720);
    CheckMapSpace(1920, 1080);
    CheckMapSpace(2560, 1440);
    CheckMapSpace(3440, 1440);
    CheckMapSpace(3840, 2160);
    FullMap_Reset(&g_FullMapView, 0);
    FullMap_Zoom(&g_FullMapView, 1);
    FullMap_Zoom(&g_FullMapView, 1);
    for (int buffer = 0; buffer < 2; buffer++) {
        for (int slot = 0; slot < FULL_MAP_QUADS; slot++) {
            CheckClip(buffer, slot);
        }
    }
    CheckZoom(0);
    CheckZoom(1);
    return 0;
}
