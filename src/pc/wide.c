// SPDX-License-Identifier: AGPL-3.0-or-later
// Wide view. The Switch uses the 16:9 screen; a PC uses the whole window
// width (an ultrawide too), up to a 960 game pixel view, at an integer
// scale the player picks. psyz draws a canvas of (screen / scale) game
// pixels; the stage code reads the extra columns per side in g_WideX (0 in
// 4:3). g_WideY stays 0. Stage rows, one rule for every aspect (C91, C95):
// a tall room shows the PS1 camera and the real rows past the PS1 clip, and
// its camera stops at tile rows 1 and N-2 where the canvas shows them
// (Wide_EdgeY: 12 rows top, 4 bottom on a 240-row canvas). A one-screen
// room keeps the PS1 bars (rows 20..226). Saturn bands stay black. Only ST0
// in 16:9 keeps its hold and trim (C61, C77). Docked at scale 5 (384x216)
// the canvas shows about rows 16..231: only rows 20..226 must fit. A frame
// without the stage camera (cutscene clip, menus) keeps the PS1 clip and
// the black bars (Wide_ClearBars). The port overlay is drawn last, in its
// own pass (Wide_OverlayEnv, C94).
#include <game.h>
#include "pc.h"
#include "ini_keys.h"
#include <psyz/video.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "room_stitch.h"
#include "wide.h"

s32 g_WideX;
unsigned int g_WideGen;
s32 g_WideY; // always 0: stage art is drawn within the 240-row frame
s32 g_WideBandTop, g_WideBandBottom;
s32 g_WideHoldY;
s32 g_WidePinY; // PLAYER_PIN_Y
static int hold_ofs; // the draw offset Wide_BandClip set for g_WideHoldY
static int stage_clip; // frames left while Wide_BandClip sets the stage clip
static int open_bar; // Wide_OpenBar of this frame: 1 top, -1 bottom
static PsyzSize last_disp;
static int last_fbw, last_fbh, last_rows, last_fill, last_relic;
static bool last_ending, last_pause;
extern int g_RelicPage; // 1 while the relic page is up (src/dra/menu.c)

int Wide_GetScale(void) { return g_IniScale; }

void Wide_InvalidateLayout(void) { last_disp = (PsyzSize){0, 0}; }

// aspect: the shape of the picture inside the window (auto: the window
// shape). The game sees a display of that shape, psyz centres it in
// the window: black bars on two sides.
static const short aspect_wh[WIDE_ASPECTS][2] = {
    {0, 0}, {4, 3}, {16, 10}, {16, 9}, {21, 9}, {239, 100}, {32, 9}};

static PsyzSize DisplaySize(void) {
    PsyzSize d = Psyz_VideoGetDisplaySize();
    int w = aspect_wh[g_Aspect][0], h = aspect_wh[g_Aspect][1];
    // within 1% of the window shape (2.39:1 on 3440x1440): the whole window,
    // else a row less would drop the 240-row pictures to a smaller scale
    if (!w || d.w <= 0 || d.h <= 0 ||
        llabs((long long)d.w * h - (long long)d.h * w) * 100 <=
            (long long)d.h * w) {
        return d;
    }
    if ((long long)d.w * h > (long long)d.h * w) {
        d.w = (int)((long long)d.h * w / h) & ~1;
    } else {
        d.h = (int)((long long)d.w * h / w) & ~1;
    }
    return d;
}

int Wide_Is16x9(void) {
    if (!g_IniScale || g_WideX <= 0) {
        return false;
    }
    if (g_Aspect) {
        return g_Aspect == ASPECT_16_9;
    }
    // Auto follows the display. Allow the same 1% rounding as DisplaySize.
    return last_disp.h > 0 &&
           llabs((long long)last_disp.w * 9 - (long long)last_disp.h * 16) *
                   100 <= (long long)last_disp.h * 16;
}

static bool Wide_IsSt0PrologueRoom(void) {
    return g_StageId == STAGE_ST0 && g_Tilemap.left == 0 && g_Tilemap.top == 2;
}

int Wide_StageHasPsxBars(int lo, int hi) {
    // ST0 room 0 contains the stairs and the route to the throne.
    return Wide_Is16x9() && (lo == hi || Wide_IsSt0PrologueRoom());
}

int Wide_St0Throne(void) {
    return Wide_Is16x9() && Wide_IsSt0PrologueRoom() &&
           g_Tilemap.height == 256 &&
           (g_Tilemap.width == DISP_STAGE_W || g_PlayerX < DISP_STAGE_W);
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

static void Wide_CommitAspect(void) {
    if (s_CommittedAspect >= 0 && s_CommittedAspect != g_Aspect) {
        Wide_RequestRoomRebuild();
    }
    s_CommittedAspect = g_Aspect;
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
    return g_IniScale && g_WideX > 0 && last_disp.w * 3 > last_disp.h * 4;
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

// Display pixels (window or touch) to frame pixels, the coordinates of the
// port menu prims: 0,0 is the top-left of the 256x240 frame.
// A frame of non-square pixels (the prologue scroll) gets the port menu in
// square pixels (port_menu.c Rect): x is in those, about the frame centre.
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

// The screen part of a stage frame: on the Switch the largest 16:9
// rectangle (its screens are 16:9), on a PC the whole window, so the stage
// fills the width of any monitor.
static PsyzSize StageRect(PsyzSize d) {
#ifdef __SWITCH__
    if (d.w * 9 > d.h * 16) {
        d.w = d.h * 16 / 9;
    } else {
        d.h = d.w * 9 / 16;
    }
#endif
    return d;
}

static void ScaleRange(PsyzSize req, int* lo, int* hi) {
    Wide_ScaleRange(req.w, req.h, CLIP_BOTTOM - CLIP_TOP, lo, hi);
}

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
    WideViewIn in = {
        .wide = g_WideX != 0,
        .scroll = g_Tilemap.scrollY.i.hi,
        .hold = hold,
        .y0 = y0,
        .y1 = y1,
        // no PS1 bar on a Saturn band side (art up to the band) or where a
        // camera lock (g_Tilemap.y, height) stops inside the room
        .open0 = g_WideBandTop || g_Tilemap.y > 0,
        .open1 = g_WideBandBottom || g_Tilemap.height < g_Tilemap.vSize * 256,
        .open_bar = open_bar,
        .room_h = g_Tilemap.vSize * 256,
        .st0 = g_StageId == STAGE_ST0,
    };
    WideView v;

    Wide_BandRange(g_Tilemap.y, g_Tilemap.height, 240, g_WideY, 4, 252,
                   g_WideBandTop, g_WideBandBottom, &in.lo, &in.hi);
    in.psx_bars = Wide_StageHasPsxBars(in.lo, in.hi);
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

    open_bar = 0;
    *hold = 0;
    g_WidePinY = 0;
    // 4:3 trims the tall-room edges too (C95), only ST0 keeps the PS1 camera
    if (!g_IniScale ||
        ((!g_WideX || g_Aspect == ASPECT_4_3) && g_StageId == STAGE_ST0) ||
        Wide_StageHasPsxBars(lo, hi) || scroll < lo || scroll > hi ||
        g_WideBandTop || g_WideBandBottom ||
        g_GameState != Game_Play || g_DemoMode != Demo_None ||
        g_GpuBuffers[0].draw.clip.y != g_GpuBuffers[1].draw.clip.y ||
        Wide_Canvas(&x0, &y0, &x1, &y1)) {
        return scroll;
    }
    y0 = MAX(y0, 0);
    y1 = MIN(y1, DISP_STAGE_H);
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

// The 4:3 display rules for the frames outside a stage (not Game_Play),
// one row per PS1 frame width. All rows fill the 240 rows at the stage
// scale k, in a 4:3 picture: 960x720 at 720p, 1280x960 at 1080p.
// tv 0: square pixels, the 4:3 middle 320 columns; the sides are cut.
// tv 1: all columns in the 4:3 picture, TV-shape pixels as on the PS1
//       (384: 0.83 wide). psyz renders the canvas, HD art in it too, at k
//       (integer prescale: 384 * k columns) and the present scales it
//       down linearly to 320 * k (sharp bilinear).
// Stages (256) keep their own frame width.
typedef struct {
    int w;
    int visible;
    bool tv, play, prologue;
    bool wide; // also shown in the wide (16:9) shapes, the canvas widened
} Wide43Rule;

static const Wide43Rule rule43[] = {
    {DISP_TITLE_W, 320, false, false, false, false},         // title
    {DISP_TITLE_W, DISP_TITLE_W, false, false, true, false}, // prologue
    {DISP_MENU_W, DISP_MENU_W, true, false, false, true},    // select menus
    {DISP_MENU_W, 320, false, true, false, false},           // compact pause
};

static const Wide43Rule* Wide_Rule43(int w, int h) {
    if (h != DISP_STAGE_H) {
        return NULL;
    }
    for (int i = 0; i < LEN(rule43); i++) {
        if (w == rule43[i].w && (g_GameState == Game_Play) == rule43[i].play &&
            (g_GameState == Game_PrologueEnd) == rule43[i].prologue) {
            if (g_Aspect == ASPECT_4_3 || rule43[i].wide) {
                return &rule43[i];
            }
            return NULL;
        }
    }
    return NULL;
}

void Wide_OverlayEnv(DRAWENV* out) {
    // This draw page becomes the other buffer's display page on the flip.
    const RECT* frame = &g_CurrentBuffer->next->disp.disp;
    const Wide43Rule* rule =
        g_IniScale ? Wide_Rule43(frame->w, frame->h) : NULL;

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
    const Wide43Rule* rule =
        g_IniScale ? Wide_Rule43(disp->disp.w, disp->disp.h) : NULL;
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
    PsyzSize d, req;
    static int last_tv;
    int fbw, fbh, k, s, lo, hi, rows, keep, mfill, prologue = 0, tv = 0;
    bool ending, pause;
    const Wide43Rule* rule;
    RECT* clip = &g_GpuBuffers[0].draw.clip;
    // 4:3: the PS1 view. No wide columns (g_WideX 0), the stock camera
    // (5087C.c runs WideCamera only with g_WideX) with the tall-room edge
    // trim of C95 (Wide_ClampStageY), at the largest integer
    // scale that fits, square pixels, nearest: 256x240 is 768x720 at 720p.
    // It is a native output as 16:9 (psyz renders at that scale), so HD
    // textures and the after-images stay sharp. The title and the select
    // menus follow rule43 (above Wide_PutEnvs).
    bool four3 = g_Aspect == ASPECT_4_3;

    if (!g_IniScale) {
        return;
    }
    d = DisplaySize();
    fbw = g_GpuBuffers[0].disp.disp.w;
    fbh = g_GpuBuffers[0].disp.disp.h;
    if (fbw <= 0 || fbh <= 0) {
        fbw = DISP_STAGE_W;
        fbh = DISP_STAGE_H;
    }
    rule = Wide_Rule43(fbw, fbh);
    pause = rule && rule->play;
    ending = !four3 && g_GameState == Game_Ending &&
             fbw == DISP_STAGE_W && fbh == DISP_STAGE_H;
    // a stage frame: the clip of Wide_BandClip (the art rows of the room) or
    // the PS1 clip. Only the rows 20..226 must fit, so docked shows the stage
    // at scale 5 (384x216): the canvas shows the rows 16..231 and cuts the
    // rest. Game over opens the clip when the melt starts (Gameover_5,
    // game_handlers.c), and the loading screen is a full 240-row picture:
    // all rows fit then.
    rows = (stage_clip > 0 || (clip->y >= CLIP_TOP &&
                               clip->y + clip->h <= CLIP_BOTTOM)) &&
           (g_GameState == Game_Play ||
            (g_GameState == Game_GameOver &&
             (g_GameStep < Gameover_6 || g_GameStep >= Gameover_Alt)));
    // a pause (port menu, level up, status, menu fades, door, death) runs no
    // stage camera, so the clip of the last frame stays: it must not count
    // down to the PS1 clip. The map is the exception: its picture covers the
    // rows 1..255, so all 240 rows must fit there
    if (stage_clip > 0 &&
        !(g_GameState == Game_Play && g_GameEngineStep != Engine_Map)) {
        stage_clip--;
    }
    if (d.w <= 0 || d.h <= 0 ||
        (d.w == last_disp.w && d.h == last_disp.h && fbw == last_fbw &&
         fbh == last_fbh && rows == last_rows && g_MenuFill == last_fill &&
         g_RelicPage == last_relic && ending == last_ending &&
         pause == last_pause)) {
        if (ending) {
            Wide_ClearBars();
        }
        return;
    }
    last_ending = ending;
    last_pause = pause;
    last_relic = g_RelicPage;
    last_disp = d;
    last_fbw = fbw;
    last_fbh = fbh;
    last_rows = rows;
    last_fill = g_MenuFill;

    req = four3 ? d : StageRect(d);
    ScaleRange(req, &lo, &hi);
    k = four3 ? MAX(MIN(d.w / DISP_STAGE_W, d.h / DISP_STAGE_H), 1)
              : Clamp(g_IniScale, lo, hi);
    keep = !four3 && rows && fbw == DISP_STAGE_W && fbh == DISP_STAGE_H;
    // pause, status and equip menus: only rows 20..226 hold the picture, so
    // they fill a wide screen at one scale (menu_fill_screen)
    mfill = !four3 && g_MenuFill && fbw == DISP_MENU_W && fbh == DISP_MENU_H;
    if (!keep) {
        k = MIN(k, MAX(req.h / DISP_STAGE_H, 1)); // all 240 rows must fit
        if (fbw == DISP_STAGE_W && fbh == DISP_STAGE_H &&
            (four3 || g_GameState != Game_GameOver)) { // game over fills 16:9
            // black bars above and below, not the VRAM rows past the frame
            req.h = MIN(req.h, DISP_STAGE_H * k);
        }
    }
    // The ending art has no extra columns beside the stage frame.
    req.w = MIN(req.w, ((four3 || ending) ? DISP_STAGE_W : WIDE_VIEW_MAX) * k);
    Wide_UpdateX(
        &g_WideX, &g_WideGen,
        four3 || ending ? 0 : (Wide_ViewW(req.w, k) - DISP_STAGE_W) / 2);
    Psyz_VideoSetKeepRows((keep || mfill) ? CLIP_TOP : 0,
                          (keep || mfill) ? CLIP_BOTTOM : 0);

    if (fbw == DISP_STAGE_W && fbh == DISP_STAGE_H) {
        s = k;
    } else {
        // title, menus, movies: the PS1 frame at the largest integer scale
        // that fits, nothing around it
        // the relic page of the pause menu is 416 wide (menu.c RELIC_WIN_W)
        s = MAX(MIN(d.w / (g_RelicPage && fbw == DISP_MENU_W &&
                                   fbh == DISP_MENU_H
                               ? 416
                               : fbw),
                    d.h / fbh),
                1);
        req.w = fbw * s;
        req.h = fbh * s;
        if (fbw == DISP_TITLE_W && fbh == DISP_TITLE_H) {
            // title: the canvas is the whole display at that scale; the
            // title code (src/st/sel/title.c) stretches its background
            req = d;
            if (g_GameState == Game_PrologueEnd) {
                // the prologue scroll (src/st/st0/prologue_scroll.c): the
                // 512 frame in the PS1 4:3 shape; the canvas is the whole
                // display, the scroll code fills the sides (HD side pieces)
                prologue = 1;
                s = MAX(MIN(d.w / 320, d.h / 240), 1);
            }
        }
        if (fbw == DISP_MENU_W && fbh == DISP_MENU_H) {
            // pause menu: the 384 frame stays centred with black margins;
            // the whole display is the canvas, so the uk relic window may
            // reach past the frame (RELIC_WIN_X in src/dra/menu.c)
            req = d;
            if (mfill) {
                // the relic page is 416 wide (menu.c RELIC_WIN_W): all of it
                // must fit, so that page takes the width of 416
                s = MAX(MIN(d.w / (g_RelicPage ? 416 : fbw),
                            d.h / (CLIP_BOTTOM - CLIP_TOP)),
                        1);
            }
        }
        if (rule && rule->wide && !four3) {
            // 16:9 and other wide shapes: the labels keep the 4:3 scale and
            // place of this window height (same as the 4:3 picture); the
            // canvas is the whole display, so the backdrop wings widen it
            PsyzSize d43 = {MIN(d.w, d.h * 4 / 3) & ~1, d.h};
            s = k = MAX(MIN(d43.w / DISP_STAGE_W, d43.h / DISP_STAGE_H), 1);
            req = d;
            tv = rule->tv;
        } else if (rule) {
            s = k;
            req = (PsyzSize){320 * s, DISP_STAGE_H * s};
            tv = rule->tv;
        }
    }
    canvas_zoom = 0;
    if (fbw != DISP_STAGE_W || fbh != DISP_STAGE_H) {
        // the prologue and tv frames show 4:3, so a frame pixel is
        // fbh*4/3 / fbw wide
        int cw = prologue || tv ? req.w * fbw * 3 / (s * fbh * 4) : req.w / s;
        int mx = (cw - fbw) / 2, my = (req.h / s - fbh) / 2;
        canvas[0] = -mx;
        canvas[1] = -my;
        canvas[2] = fbw + mx;
        canvas[3] = fbh + my;
        canvas_zoom = MAX((k + s / 2) / s, 1);
    }
    Psyz_VideoSetAspectMode(
        prologue || tv ? PSYZ_ASPECT_DISPLAY : PSYZ_ASPECT_SQUARE);
    // 512 or 384 columns in a 4:3 picture: nearest repeats some columns, so
    // these frames are smoothed (sharp bilinear); the rest stays nearest
    Psyz_VideoSetLinearPresent(prologue || tv);
    // sharp bilinear: a tv canvas renders at s (384 * s columns, more than
    // the 320 * s of the picture), so its present only scales down; psyz
    // takes at most 8 (4K: s 9, 384 * 8 columns still more than 2880)
    if (tv || last_tv) {
        Psyz_VideoSetInternalResolution(
            tv ? MIN(s, PSYZ_INTERNAL_RES_MAX) : g_GameParams.scale);
    }
    last_tv = tv;
    Psyz_VideoSetScale(s);
    Psyz_VideoSetResolution(req);
    Wide_CommitAspect();
    if (fbw == DISP_STAGE_W && fbh == DISP_STAGE_H) {
        Wide_ClearBars();
    }
    fprintf(stderr,
            "[video] output %dx%d scale %d (asked %d) "
            "frame %dx%d internal %dx%d margin x %d y %d keep rows %d "
            "aspect %s state %d step %d relic page %d\n",
            d.w, d.h, s, g_IniScale, fbw, fbh, req.w / s & ~1,
            req.h / s & ~1, (int)g_WideX, (int)g_WideY, keep,
            g_AspectNames[g_Aspect], (int)g_GameState, (int)g_GameStep,
            g_RelicPage);
}

// Port menu state.
void Wide_MenuGet(int* scale, int* lo, int* hi) {
    ScaleRange(StageRect(DisplaySize()), lo, hi);
    *scale = g_IniScale == WIDE_SCALE_MAX ? WIDE_SCALE_MAX
             : g_IniScale                ? Clamp(g_IniScale, *lo, *hi)
                                        : 0;
}

void Wide_MenuSet(int scale) {
    Wide_Config(scale);
    PortIni_Save();
}
