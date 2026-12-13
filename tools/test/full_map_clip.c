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

enum { PAD_L2 = 1, PAD_R2 = 2 };
static struct {
    int pressed;
} g_pads[1];
static int is_open, g_WarpMapCursor[3];
static void ReadStick(int right, int* x, int* y) {
    assert(right == 1);
    *x = *y = 0;
}

#include "full_map_impl.inc"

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
    g_pads[0].pressed = PAD_L2;
    for (int i = 0; i < 100; i++) {
        FullMap_Input();
        if (warp) {
            CheckWarpVisible();
        }
    }
    assert(g_FullMapView.scale == FULL_MAP_ONE);
    assert(g_FullMapView.x == 0 && g_FullMapView.y == 0);
}

int main(void) {
    FullMap_Reset(&g_FullMapView, 0);
    FullMap_Zoom(&g_FullMapView, FULL_MAP_MAX, 128, 120);
    for (int buffer = 0; buffer < 2; buffer++) {
        for (int slot = 0; slot < FULL_MAP_QUADS; slot++) {
            CheckClip(buffer, slot);
        }
    }
    CheckZoom(0);
    CheckZoom(1);
    return 0;
}
