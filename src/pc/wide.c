// SPDX-License-Identifier: AGPL-3.0-or-later
// Wide view. The Switch uses the 16:9 screen; a PC uses the whole window
// width (an ultrawide too), up to a 960 game pixel view, at an integer
// scale the player picks. psyz draws a canvas of (screen / scale) game
// pixels; the stage code reads the extra columns per side in g_WideX (0 in
// 4:3). g_WideY stays 0. Stage rows, one rule for every aspect (C91, C95):
// a tall room shows the PS1 camera and the real rows past the PS1 clip, and
// its camera stops at tile rows 1 and N-2 where the canvas shows them
// (Wide_EdgeY: 12 rows top, 4 bottom on a 240-row canvas). A one-screen
// room keeps the PS1 bars (rows 20..226). Saturn bands stay black. Canvas
// rows past the frame that the tiles do not always fill (1080p at scale 4)
// are a black bar over the whole picture (Wide_ViewRule). Only ST0
// in 16:9 keeps its hold and trim (C61, C77). Docked at scale 5 (384x216)
// the canvas shows about rows 16..231: only rows 20..226 must fit. A frame
// without the stage camera (cutscene clip, menus) keeps the PS1 clip and
// the black bars (Wide_ClearBars). The port overlay is drawn last, in its
// own pass over the display (Wide_OverlayEnv, C94; port_menu.c OverlaySpace).
#include <game.h>
#include "pc.h"
#include "ini_keys.h"
#include <psyz/video.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "room_stitch.h"
#include "save_room_look.h"
#include "wide.h"
#include "wide_decide.h"

_Static_assert(WIDE_STAGE_W == DISP_STAGE_W && WIDE_MENU_W == DISP_MENU_W &&
                   WIDE_TITLE_W == DISP_TITLE_W && WIDE_STAGE_H == DISP_STAGE_H &&
                   WIDE_STAGE_H == DISP_MENU_H && WIDE_STAGE_H == DISP_TITLE_H,
               "wide decision frame dimensions must match the game");

s32 g_WideX;
unsigned int g_WideGen;
s32 g_WideY; // always 0: stage art is drawn within the 240-row frame
s32 g_WideBandTop, g_WideBandBottom;
s32 g_WideHoldY;
s32 g_WidePinY; // PLAYER_PIN_Y
static int hold_ofs; // the draw offset Wide_BandClip set for g_WideHoldY
static int stage_clip; // frames left while Wide_BandClip sets the stage clip
static int open_bar; // Wide_OpenBar of this frame: 1 top, -1 bottom
static WideLayout last_layout;
extern int g_RelicPage; // 1 while the relic page is up (src/dra/menu.c)

int Wide_GetScale(void) { return g_IniScale; }

void Wide_InvalidateLayout(void) { last_layout.display = (WideSize){0, 0}; }

// aspect: the shape of the picture inside the window (auto: the window
// shape). The game sees a display of that shape, psyz centres it in
// the window: black bars on two sides.
static const short aspect_wh[WIDE_ASPECTS][2] = {
    {0, 0}, {4, 3}, {16, 10}, {16, 9}, {21, 9}, {239, 100}, {32, 9}};

static WideSize DisplaySize(void) {
    PsyzSize d = Psyz_VideoGetDisplaySize();
    return Wide_DisplaySize(
        (WideSize){d.w, d.h}, aspect_wh[g_Aspect][0], aspect_wh[g_Aspect][1]);
}

int Wide_Is16x9(void) {
    if (!g_IniScale || g_WideX <= 0) {
        return false;
    }
    if (g_Aspect) {
        return g_Aspect == ASPECT_16_9;
    }
    // Auto follows the display. Allow the same 1% rounding as DisplaySize.
    return last_layout.display.h > 0 &&
           llabs((long long)last_layout.display.w * 9 -
                 (long long)last_layout.display.h * 16) *
                   100 <=
               (long long)last_layout.display.h * 16;
}

static int s_PhotoFlash;
static int s_PhotoHudFade;
static u32 s_PhotoHudFrame;

void Wide_SetPhotoFlash(int level) { s_PhotoFlash = level; }

void Wide_SetPhotoHudFade(int level) {
    s_PhotoHudFade = level;
    s_PhotoHudFrame = g_Timer;
}

int Wide_PhotoHudFade(void) {
    return g_StageId == STAGE_ST0 && D_8003C744 == 3 &&
                   s_PhotoHudFrame == g_Timer
               ? s_PhotoHudFade
               : 0x80;
}

int Wide_PhotoFlash(void) {
    // Keep the last white frame through the stage-to-scroll layout change.
    const bool photo = g_GameState == Game_Play && D_8003C744 == 5;
    const bool handoff = g_GameState == Game_GameOver ||
                         (g_GameState == Game_PrologueEnd && g_GameStep <= 3);
    if (g_StageId != STAGE_ST0 || !Wide_Is16x9() ||
        (!photo && !handoff)) {
        s_PhotoFlash = 0;
    }
    return s_PhotoFlash;
}

static bool Wide_IsSt0PrologueRoom(void) {
    return g_StageId == STAGE_ST0 && g_Tilemap.left == 0 && g_Tilemap.top == 2;
}

// ST0 keeps its own lock rules (C61, C77, C80).
static bool Wide_CameraLockInside(void) {
    return g_StageId != STAGE_ST0 &&
           Wide_LockInside(
               g_Tilemap.y, g_Tilemap.height, g_Tilemap.vSize * 256);
}

int Wide_StageHasPsxBars(int lo, int hi) {
    // ST0 room 0 contains the stairs and the route to the throne.
    return Wide_Is16x9() && ((lo == hi && !Wide_CameraLockInside()) ||
                             Wide_IsSt0PrologueRoom());
}

int Wide_St0Throne(void) {
    return Wide_Is16x9() && Wide_IsSt0PrologueRoom() &&
           g_Tilemap.height == 256 &&
           (g_Tilemap.width == DISP_STAGE_W || g_PlayerX < DISP_STAGE_W);
}

int Wide_St0ArenaMargin(void) {
    // The throne camera stays at the original position. The final form
    // can be fought on the real right-hand tiles and their reflection.
    if (D_8003C744 < 2 || !Wide_St0Throne()) {
        return 0;
    }
    return CLAMP((g_Tilemap.hSize - 1) * DISP_STAGE_W, 0, g_WideX);
}

static bool s_RoomRebuildRequested;
static int s_CommittedAspect = -1;
static int s_RoomAspect = -1;

void Wide_RequestRoomRebuild(void) { s_RoomRebuildRequested = true; }

bool Wide_RoomRebuildPending(void) {
    return s_RoomRebuildRequested && g_IniScale &&
           s_CommittedAspect == g_Aspect && s_RoomAspect != s_CommittedAspect;
}

void Wide_ClearRoomRebuild(void) {
    s_RoomRebuildRequested = false;
    s_RoomAspect = s_CommittedAspect;
}

void Wide_SetAspect(int aspect) {
    aspect = (aspect + WIDE_ASPECTS) % WIDE_ASPECTS;
    if (aspect == g_Aspect) {
        return;
    }
    g_Aspect = aspect;
    Wide_RequestRoomRebuild();
    Wide_InvalidateLayout();
    fprintf(stderr, "[video] menu: aspect %s\n", g_AspectNames[g_Aspect]);
    PortIni_Save();
}

float Wide_PixelAspect(void) {
    PsyzRect g = Psyz_VideoGetDrawArea(), p = Psyz_VideoGetPresentArea();
    float gw = g.ex - g.sx, gh = g.ey - g.sy, pw = p.ex - p.sx, ph = p.ey - p.sy;
    return gw > 0 && gh > 0 && pw > 0 && ph > 0 ? (pw / gw) / (ph / gh) : 1;
}

void Wide_Config(int scale) {
    g_IniScale = scale;
    Wide_InvalidateLayout();
    Psyz_VideoSetAspectMode(PSYZ_ASPECT_SQUARE); // 1 game px = k x k px
}

// A title or menu frame: the part of the canvas the screen shows, in the
// frame's pixels, and the zoom that draws the overlay text about as large
// as on a stage. zoom 0: a stage, or no wide view.
static int canvas[4], canvas_zoom;

// The PS1 stage clip of func_800E34DC: rows 20..226.
#define CLIP_TOP WIDE_CLIP_TOP
#define CLIP_BOTTOM WIDE_CLIP_BOTTOM

static bool Wide_HasStageSides(void) {
    return g_IniScale && g_WideX > 0 && last_layout.display.w * 3 > last_layout.display.h * 4;
}

void Wide_StageFade(POLY_G4* quad, const Primitive* prim) {
    // Use the source rectangle so camera shake does not change which
    // screen effects reach the edges. Some full-screen quads end at row 224.
    if (!Wide_HasStageSides() || canvas_zoom ||
        prim->x0 != prim->x2 || prim->x1 != prim->x3 ||
        prim->y0 != prim->y1 || prim->y2 != prim->y3 ||
        prim->y0 > CLIP_TOP || prim->y2 < 224) {
        return;
    }

    if (prim->x0 <= 0 && prim->x1 >= DISP_STAGE_W - 1) {
        PsyzRect area = Psyz_VideoGetDrawArea();
        quad->x0 = quad->x2 = -g_WideX;
        quad->x1 = quad->x3 = DISP_STAGE_W + g_WideX;
        quad->y0 = quad->y1 = area.sy;
        quad->y2 = quad->y3 = area.ey;
    } else if (prim->drawMode == (DRAW_TPAGE2 | DRAW_TPAGE | DRAW_TRANSP) &&
               prim->x0 > 0 && prim->x0 < DISP_STAGE_W &&
               prim->r1 >= prim->r0 && prim->r3 >= prim->r2) {
        // An additive gradient with its bright end at the frame edge, or
        // flat once it is saturated (the RBO6 white flash after Dracula,
        // e_conclude_fight.c step 7: both ends reach 0xFF).
        if (prim->x1 == 0) {
            quad->x1 = quad->x3 = -g_WideX;
        } else if (prim->x1 == DISP_STAGE_W) {
            quad->x1 = quad->x3 = DISP_STAGE_W + g_WideX;
        }
    }
}

s32 Wide_DreWallX(s32 stock, bool right) {
    if (g_StageId != STAGE_DRE || !Wide_HasStageSides() ||
        g_CutsceneHasControl || g_unkGraphicsStruct.pauseEnemies) {
        return stock;
    }

    // Keep the original 8-pixel inset at the edge of the canvas or room.
    s32 scroll = g_Tilemap.scrollX.i.hi;
    if (right) {
        return MIN(stock + g_WideX, g_Tilemap.width - scroll - 8);
    }
    return MAX(stock - g_WideX, g_Tilemap.x - scroll + 8);
}

void Wide_Tile(TILE* tile) {
    int x = tile->x0, y = tile->y0, w = tile->w, h = tile->h;
    if (canvas_zoom) {
        // a title or menu frame (384 or 512 wide): a large tile that
        // touches a frame edge grows to the canvas edge, so a fade covers
        // the side pieces of the menu and prologue pictures too. Tiles side
        // by side (the prologue fades: 0..192, 192..384, 384..512) do not
        // overlap.
        int fw = canvas[0] + canvas[2], fh = canvas[1] + canvas[3];
        if (w < 128 || h < 120) {
            return;
        }
        if (x <= 0) {
            w += x - canvas[0];
            x = canvas[0];
        }
        if (x + w >= fw) {
            w = canvas[2] - x;
        }
        if (y <= 0) {
            h += y - canvas[1];
            y = canvas[1];
        }
        if (y + h >= fh) {
            h = canvas[3] - y;
        }
    } else if (g_WideX || g_WideY || g_WideHoldY) {
        // a fade also covers the rows the hold moves the stage by
        int my = g_WideHoldY < 0 ? -g_WideHoldY : g_WideHoldY;
        Wide_StretchRect(&x, &y, &w, &h, g_WideX, g_WideY + my);
    } else {
        return;
    }
    tile->x0 = x;
    tile->y0 = y;
    tile->w = w;
    tile->h = h;
}

// The bottom-corner name plate (enemy names on the right, picked-up items and
// gold on the left) moves from the PS1 corner to the same corner of the wide
// view. The plate keeps the side its caller picked.
void Wide_MoveCornerText(s32 prims, s32 left) {
    Primitive* p;
    s32 dx = left ? -g_WideX : g_WideX;

    if ((!g_WideX && !g_WideY) || prims < 0 || prims >= MAX_PRIM_COUNT) {
        return;
    }
    for (p = &g_PrimBuf[prims]; p; p = p->next) {
        p->x0 += dx;
        p->x1 += dx;
        p->x2 += dx;
        p->x3 += dx;
        p->y0 += g_WideY;
        p->y1 += g_WideY;
        p->y2 += g_WideY;
        p->y3 += g_WideY;
    }
}

// Display pixels (window or touch) to frame pixels: 0,0 is the top-left of
// the 256x240 frame (the warp map rooms). The port menu has its own space
// (port_menu.c OverlaySpace). A frame of non-square pixels (the prologue
// scroll) gives x in square pixels about the frame centre.
void Wide_ScreenToFrame(float sx, float sy, int* x, int* y) {
    PsyzRect g = Psyz_VideoGetDrawArea(), p = Psyz_VideoGetPresentArea();
    float pw = p.ex - p.sx, ph = p.ey - p.sy, a = Wide_PixelAspect();
    float fx = pw > 0 ? g.sx + (sx - p.sx) * (g.ex - g.sx) / pw : sx;
    int cx = g_CurrentBuffer->disp.disp.w / 2;
    if (a < 0.98f || a > 1.02f) {
        fx = cx + (fx - cx) * a;
    }
    *x = (int)floorf(fx); // floor: the margin left of the frame is negative
    *y = (int)floorf(ph > 0 ? g.sy + (sy - p.sy) * (g.ey - g.sy) / ph : sy);
}

static int Clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// The stage is limited to 16:9 on Switch. A PC uses the whole display.
#ifdef __SWITCH__
#define LIMIT_STAGE_TO_16X9 true
#else
#define LIMIT_STAGE_TO_16X9 false
#endif

// The frame clear covers only the clip: black out the rows y0..y1 of both
// pages, or they keep an old picture. A rect on a frame edge reaches the
// canvas edge.
static void ClearRows(int y0, int y1) {
    for (int i = 0; i < 2 && y1 > y0; i++) {
        DRAWENV* d = &g_GpuBuffers[i].draw;
        RECT r = {d->clip.x, y0, d->clip.w, y1 - y0};
        ClearImage(&r, 0, 0, 0);
    }
}

void Wide_ClearStageClipMargins(void) {
    const RECT* clip = &g_GpuBuffers[0].draw.clip;
    if (clip->y == g_GpuBuffers[1].draw.clip.y) {
        ClearRows(0, clip->y);
        ClearRows(clip->y + clip->h, DISP_STAGE_H);
    }
}

void Wide_ResetHold(void) { hold_ofs = g_WideHoldY = 0; }

// The black bars of a stage frame: on a stage start (func_800E34DC), as the
// screen before may have drawn there, and on a new canvas.
void Wide_ClearBars(void) {
    if (g_WideX || (g_IniScale && g_GameState == Game_Ending)) {
        ClearRows(0, CLIP_TOP);
        ClearRows(CLIP_BOTTOM, DISP_STAGE_H);
    }
}

// The stage camera supplies the room's art rows in frame coordinates.
// Tall rooms show real rows past the PS1 clip. Single-screen rooms keep
// the PS1 bars. Rows outside the art, including Saturn bands, stay black.
// Only the wide ST0 view can shift the draw offset.
void Wide_BandClip(int y0, int y1, int hold) {
    DRAWENV* d0 = &g_GpuBuffers[0].draw;
    DRAWENV* d1 = &g_GpuBuffers[1].draw;
    // halls and shafts in one room: the rows of the room, no bar on any side
    bool lock = Wide_CameraLockInside();
    // the save room look draws its picture past the PS1 bars
    bool save = SaveLook_On();
    WideViewIn in = {
        .wide = g_WideX != 0,
        .scroll = g_Tilemap.scrollY.i.hi,
        .hold = hold,
        .y0 = lock ? g_WideBandTop - g_Tilemap.scrollY.i.hi : y0,
        .y1 = lock ? g_Tilemap.vSize * 256 - g_WideBandBottom -
                         g_Tilemap.scrollY.i.hi
                   : y1,
        // no PS1 bar on a Saturn band side (art up to the band) or where a
        // camera lock (g_Tilemap.y, height) stops inside the room
        .open0 = save || lock || g_WideBandTop || g_Tilemap.y > 0,
        .open1 = save || lock || g_WideBandBottom ||
                 g_Tilemap.height < g_Tilemap.vSize * 256,
        .open_bar = open_bar,
        .room_h = g_Tilemap.vSize * 256,
        .st0 = g_StageId == STAGE_ST0,
    };
    WideView v;

    Wide_BandRange(g_Tilemap.y, g_Tilemap.height, 240, g_WideY, 4, 252,
                   g_WideBandTop, g_WideBandBottom, &in.lo, &in.hi);
    in.psx_bars = Wide_StageHasPsxBars(in.lo, in.hi) && !save;
    if (!save) {
        PsyzRect canvas_area = Psyz_VideoGetDrawArea();
        in.cy0 = canvas_area.sy;
        in.cy1 = canvas_area.ey;
        in.tile_end = g_PcStageLayerRenderer ? WIDE_FRAME_H : WIDE_TILE_END;
    }
    v = Wide_ViewRule(&in);
    // the stage is drawn g_WideHoldY rows higher
    g_WideHoldY = v.dy;
    if (d0->clip.y != d1->clip.y) {
        return; // the two-page clip of 42398.c
    }
    d0->ofs[1] += hold_ofs - v.dy;
    d1->ofs[1] += hold_ofs - v.dy;
    hold_ofs = v.dy;
    y0 = v.clip0;
    y1 = v.clip1;
    d0->clip.y = d1->clip.y = y0;
    d0->clip.h = d1->clip.h = y1 - y0;
    stage_clip = 3;
    if (y0 > 0 || y1 < DISP_STAGE_H) {
        ClearRows(0, y0);
        ClearRows(y1, DISP_STAGE_H);
    }
}

int Wide_Canvas(int* x0, int* y0, int* x1, int* y1) {
    if (g_IniScale && !canvas_zoom) {
        PsyzRect area = Psyz_VideoGetDrawArea();
        *x0 = area.sx;
        *y0 = area.sy;
        *x1 = area.ex;
        *y1 = area.ey;
        return 0; // stage canvas; no separate UI zoom
    }
    *x0 = canvas[0];
    *y0 = canvas[1];
    *x1 = canvas[2];
    *y1 = canvas[3];
    return g_IniScale ? canvas_zoom : 0;
}

int Wide_ClampStageY(int scroll, int lo, int hi, int* hold) {
    int x0, y0, x1, y1, top, bottom, in_top, in_bottom;
    bool lock = Wide_CameraLockInside();

    open_bar = 0;
    *hold = 0;
    g_WidePinY = 0;
    // 4:3 trims the tall-room edges too (C95), only ST0 keeps the PS1 camera
    if (!g_IniScale ||
        ((!g_WideX || g_Aspect == ASPECT_4_3) && g_StageId == STAGE_ST0) ||
        Wide_StageHasPsxBars(lo, hi) ||
        (!lock && (scroll < lo || scroll > hi)) ||
        g_WideBandTop || g_WideBandBottom ||
        g_GameState != Game_Play || g_DemoMode != Demo_None ||
        g_GpuBuffers[0].draw.clip.y != g_GpuBuffers[1].draw.clip.y ||
        Wide_Canvas(&x0, &y0, &x1, &y1)) {
        return scroll;
    }
    y0 = MAX(y0, 0);
    y1 = MIN(y1, DISP_STAGE_H);
    if (lock) {
        // halls and shafts in one room: the trim of the room (Wide_LockInside)
        if (g_CutsceneHasControl) {
            return scroll;
        }
        Wide_BandRange(0, g_Tilemap.vSize * 256, 240, g_WideY, 4, 252, 0, 0,
                       &lo, &hi);
        return Wide_EdgeY(scroll, lo, hi, y0, y1, 0, 0, &g_WidePinY);
    }
    // An interior camera limit has no PS1 bar on its side.
    in_top = g_Tilemap.y > 0;
    in_bottom = g_Tilemap.height < g_Tilemap.vSize * 256;
    top = in_top ? 0 : MAX(CLIP_TOP - y0, 0);
    bottom = in_bottom ? 0 : MAX(y1 - CLIP_BOTTOM, 0);
    // A fixed range (a lock, a cutscene) keeps its scroll, and so does a bar
    // the view shows the room rows of
    open_bar = g_WideX ? Wide_OpenBar(lo, hi, top, bottom, in_top, in_bottom)
                       : 0;
    if (open_bar || lo >= hi || g_CutsceneHasControl) {
        return scroll;
    }
    // a tall room stops at tile rows 1 and N-2, no hold (owner, C95); ST0
    // keeps its trim and hold (C61, C77)
    if (g_StageId != STAGE_ST0) {
        return Wide_EdgeY(
            scroll, lo, hi, y0, y1, in_top, in_bottom, &g_WidePinY);
    }
    // The camera keeps the player in its rows (Wide_TrimKeepsPlayer), but
    // the view stays at the trimmed top: the stage is drawn *hold rows
    // higher, so no bar and no view move at the top edge (C80).
    top = Wide_ClampTallY(scroll, lo, hi, top, bottom);
    scroll = Wide_TrimKeepsPlayer(top, lo, g_PlayerY);
    *hold = top - scroll;
    return scroll;
}

static WideFrameState FrameState(void) {
    switch (g_GameState) {
    case Game_Play:
        return WIDE_FRAME_PLAY;
    case Game_GameOver:
        return g_GameStep < (Wide_Is16x9() ? Gameover_5 : Gameover_6) ||
                       g_GameStep >= Gameover_Alt
                   ? WIDE_FRAME_GAME_OVER_STAGE
                   : WIDE_FRAME_GAME_OVER;
    case Game_PrologueEnd:
        return WIDE_FRAME_PROLOGUE_END;
    case Game_Ending:
        return WIDE_FRAME_ENDING;
    default:
        return WIDE_FRAME_OTHER;
    }
}

void Wide_OverlayEnv(DRAWENV* out) {
    // This draw page becomes the other buffer's display page on the flip.
    const RECT* frame = &g_CurrentBuffer->next->disp.disp;
    const Wide43Rule* rule =
        g_IniScale ? Wide_Rule43((WideSize){frame->w, frame->h}, FrameState(),
                                 g_Aspect == ASPECT_4_3)
                   : NULL;

    *out = g_CurrentBuffer->draw;
    out->clip = *frame;
    out->ofs[0] = frame->x;
    out->ofs[1] = frame->y;
    out->isbg = 0;
    if (rule && rule->visible < rule->w) {
        out->clip.x += (rule->w - rule->visible) / 2;
        out->clip.w = rule->visible;
    }
}

void Wide_PutEnvs(DRAWENV* draw, DISPENV* disp) {
    PerfLog_Mark(PERF_GFX); // the main loop calls it before DrawOTag
    const Wide43Rule* rule =
        g_IniScale ? Wide_Rule43((WideSize){disp->disp.w, disp->disp.h},
                                 FrameState(), g_Aspect == ASPECT_4_3)
                   : NULL;
    if (rule && rule->visible < rule->w) {
        // Give psyz the actual framebuffer width for its scale calculation.
        // Keep DRAWENV.ofs so primitives still use the original coordinates.
        int left = (rule->w - rule->visible) / 2;
        DRAWENV cropped_draw = *draw;
        DISPENV cropped_disp = *disp;
        cropped_draw.clip.x += left;
        cropped_draw.clip.w = rule->visible;
        cropped_disp.disp.x += left;
        cropped_disp.disp.w = rule->visible;
        PutDrawEnv(&cropped_draw);
        PutDispEnv(&cropped_disp);
        return;
    }

    PutDrawEnv(draw);
    PutDispEnv(disp);
}

// Called on every vsync. Follows dock changes and display mode changes.
void Wide_OnFrame(void) {
    static bool last_tv;
    if (!g_IniScale) {
        return;
    }

    PsyzSize d = Psyz_VideoGetDisplaySize();
    const RECT* clip = &g_GpuBuffers[0].draw.clip;
    const RECT* frame = &g_GpuBuffers[0].disp.disp;
    WideInput in = {
        .display = {d.w, d.h},
        .frame = {frame->w, frame->h},
        .aspect = g_Aspect,
        .aspect_w = aspect_wh[g_Aspect][0],
        .aspect_h = aspect_wh[g_Aspect][1],
        .four3 = g_Aspect == ASPECT_4_3,
        .limit_stage_to_16x9 = LIMIT_STAGE_TO_16X9,
        .scale = g_IniScale,
        .menu_fill = g_MenuFill,
        .relic_page = g_RelicPage,
        .state = FrameState(),
        .map = g_GameEngineStep == Engine_Map,
        .clip_y = clip->y,
        .clip_h = clip->h,
        .stage_clip = stage_clip,
        .last_layout = last_layout,
        .wide_x = g_WideX,
        .wide_gen = g_WideGen,
        .last_tv = last_tv,
        .normal_internal_resolution = g_GameParams.scale,
        .max_internal_resolution = PSYZ_INTERNAL_RES_MAX,
        .committed_aspect = s_CommittedAspect,
    };
    WideDecision out = Wide_Decide(&in);

    stage_clip = out.stage_clip;
    if (!out.update_layout) {
        if (out.clear_bars) {
            Wide_ClearBars();
        }
        return;
    }
    last_layout = out.layout;
    if (out.width_changed) {
        g_WideX = out.wide_x;
        g_WideGen = out.wide_gen;
    }
    Psyz_VideoSetKeepRows(
        out.keep_rows ? CLIP_TOP : 0, out.keep_rows ? CLIP_BOTTOM : 0);

    canvas_zoom = out.canvas_zoom;
    if (canvas_zoom) {
        memcpy(canvas, out.canvas, sizeof(canvas));
    }
    Psyz_VideoSetAspectMode(
        out.linear_present ? PSYZ_ASPECT_DISPLAY : PSYZ_ASPECT_SQUARE);
    Psyz_VideoSetLinearPresent(out.linear_present);
    if (out.set_internal_resolution) {
        Psyz_VideoSetInternalResolution(out.internal_resolution);
    }
    last_tv = out.tv;
    Psyz_VideoSetScale(out.scale);
    Psyz_VideoSetResolution((PsyzSize){out.target.w, out.target.h});
    if (out.request_room_rebuild) {
        Wide_RequestRoomRebuild();
    }
    s_CommittedAspect = out.committed_aspect;
    if (out.clear_bars) {
        Wide_ClearBars();
    }
    fprintf(stderr,
            "[video] output %dx%d scale %d (asked %d) "
            "frame %dx%d internal %dx%d margin x %d y %d keep rows %d "
            "aspect %s state %d step %d relic page %d\n",
            out.layout.display.w, out.layout.display.h, out.scale, g_IniScale,
            out.layout.frame.w, out.layout.frame.h,
            out.target.w / out.scale & ~1, out.target.h / out.scale & ~1,
            (int)g_WideX, (int)g_WideY, out.keep, g_AspectNames[g_Aspect],
            (int)g_GameState, (int)g_GameStep, g_RelicPage);
}

// Port menu state.
void Wide_MenuGet(int* scale, int* lo, int* hi) {
    WideSize req = Wide_StageRect(DisplaySize(), LIMIT_STAGE_TO_16X9);
    Wide_ScaleRange(req.w, req.h, CLIP_BOTTOM - CLIP_TOP, lo, hi);
    *scale = g_IniScale == WIDE_SCALE_MAX ? WIDE_SCALE_MAX
             : g_IniScale                ? Clamp(g_IniScale, *lo, *hi)
                                        : 0;
}

void Wide_MenuSet(int scale) {
    Wide_Config(scale);
    PortIni_Save();
}
