// SPDX-License-Identifier: AGPL-3.0-or-later
// Wide view maths. No game headers, so src/pc/wide_test.c can check it.
#ifndef WIDE_H
#define WIDE_H

// Above this view width in game pixels the tile budget runs out.
#define WIDE_VIEW_MAX 960

// Changes only when the horizontal view margin changes.
#ifdef PLATFORM_PSYZ
extern unsigned int g_WideGen;
#else
#define g_WideGen 0
#endif

static inline void Wide_UpdateX(int* wide_x, unsigned int* gen, int next_x) {
    if (*wide_x != next_x) {
        *wide_x = next_x;
        ++*gen;
    }
}

// Stage scales (size of one game pixel) that fit a screen part of w x h
// pixels: the 256 columns and the stage clip rows must fit (hi), and the
// view w / scale must stay within WIDE_VIEW_MAX (lo). lo <= hi always.
static inline void Wide_ScaleRange(int w, int h, int rows, int* lo, int* hi) {
    *hi = w / 256 < h / rows ? w / 256 : h / rows;
    *hi = *hi < 1 ? 1 : *hi;
    *lo = (w + WIDE_VIEW_MAX - 1) / WIDE_VIEW_MAX;
    *lo = *lo > *hi ? *hi : *lo;
}

// The view width in game pixels at scale k: the screen width, at most
// WIDE_VIEW_MAX (black pillars past it), even.
static inline int Wide_ViewW(int w, int k) {
    return (w / k < WIDE_VIEW_MAX ? w / k : WIDE_VIEW_MAX) & ~1;
}

// Scroll range [*lo, *hi] that keeps the view inside the room [start, end).
// The view is the fb (256 or 240 px) plus m px on each side. pad0 and pad1
// are the original clamp insets (x: 0 and 256, y: 4 and 252); m = 0 gives
// the original range. A room smaller than the view gets its centre.
static inline void Wide_ScrollRange(
    int start, int end, int fb, int m, int pad0, int pad1, int* lo, int* hi) {
    *lo = start + (m > pad0 ? m : pad0);
    *hi = end - (fb + m > pad1 ? fb + m : pad1);
    if (*lo > *hi) {
        *lo = *hi = (start + end - fb) / 2;
    }
}

// The range for a room whose top bt and bottom bb rows hold no art (Saturn
// stages): the view never shows them. bt = bb = 0 is Wide_ScrollRange.
static inline void Wide_BandRange(int start, int end, int fb, int m, int pad0,
                                  int pad1, int bt, int bb, int* lo, int* hi) {
    Wide_ScrollRange(start + bt, end - bb, fb, m, bt ? 0 : pad0,
                     bb ? fb : pad1, lo, hi);
}

// The PS1 bars at the room top and bottom. The PS1 shows only the frame
// rows c0..c1, at a scroll in [lo, hi]: no room row above lo + c0 or below
// hi + c1 was ever shown. Narrow the clip rows *y0..*y1 (frame rows at this
// scroll) to the rows the PS1 shows. A one-screen room (lo == hi) keeps the
// bars c0..c1. Wide_ViewRule calls it only for one-screen rooms and for ST0
// in 16:9; other tall rooms show the real rows (C91).
static inline void Wide_PsxRows(
    int lo, int hi, int scroll, int c0, int c1, int* y0, int* y1) {
    if (*y0 < lo + c0 - scroll) {
        *y0 = lo + c0 - scroll;
    }
    if (*y1 > hi + c1 - scroll) {
        *y1 = hi + c1 - scroll;
    }
}

// The PS1 stage clip of func_800E34DC: frame rows 20..226 of 240.
#define WIDE_CLIP_TOP 0x14
#define WIDE_CLIP_BOTTOM (0x14 + 0xCF)
#define WIDE_FRAME_H 240
// The PS1 tiles always reach this frame row: N_VERTI_TILES rows, 15 px scrolled
// up. The Saturn layers stop at WIDE_FRAME_H.
#define WIDE_TILE_END (17 * 16 - 15)

// The stage view of one frame (C91), the one rule for every aspect: the
// rows the stage is drawn higher (dy; the view is scroll + dy) and the
// frame rows clip0..clip1 it may draw. Wide_BandClip is its only caller.
// A tall room shows the PS1 camera and the real rows past the PS1 bars at
// its top and bottom, in 4:3 and wider (owner, C91); a one-screen room keeps
// the PS1 bars. Only ST0 keeps its 16:9 hold and bars. The camera of a tall
// room stops at tile rows 1 and N-2 (Wide_EdgeY, C95).
typedef struct {
    int wide;         // g_WideX != 0: 16:9 and wider
    int psx_bars;     // Wide_StageHasPsxBars
    int lo, hi;       // the scroll range (Wide_BandRange)
    int scroll;       // the camera row
    int hold;         // the hold the 16:9 camera asks for (ST0, C80)
    int y0, y1;       // the art rows of the room at scroll (frame rows)
    int open0, open1; // no PS1 bar on this side (a lock, a Saturn band)
    int open_bar;     // Wide_OpenBar of the camera: 1 top, -1 bottom
    int room_h;       // vSize * 256
    int st0;          // ST0 keeps its own 16:9 hold and bars (C61, C77)
    int cy0, cy1;     // the canvas rows (Psyz_VideoGetDrawArea); 0, 0: any
    int tile_end;     // the frame row the tiles always reach
} WideViewIn;

typedef struct {
    int dy;
    int clip0, clip1;
} WideView;

static inline WideView Wide_ViewRule(const WideViewIn* in) {
    WideView v;
    int y0 = in->y0, y1 = in->y1, view;

    v.dy = in->wide && in->st0 ? in->hold : 0; // 4:3 never holds
    view = in->scroll + v.dy;
    if (v.dy) { // the art goes on below a lock (the room is taller)
        y0 -= v.dy;
        y1 = in->room_h - view;
    }
    if ((in->wide && in->st0) || in->lo >= in->hi) {
        Wide_PsxRows(in->lo, in->hi, view,
                     in->open0 ? -WIDE_FRAME_H : WIDE_CLIP_TOP,
                     in->open1 ? 2 * WIDE_FRAME_H : WIDE_CLIP_BOTTOM, &y0,
                     &y1);
    }
    if (in->psx_bars) {
        y0 = y0 > WIDE_CLIP_TOP ? y0 : WIDE_CLIP_TOP;
        y1 = y1 < WIDE_CLIP_BOTTOM ? y1 : WIDE_CLIP_BOTTOM;
    // A tall room can expose the art under a PS1 bar (Wide_OpenBar).
    } else if (in->wide && in->open_bar > 0) {
        y0 = y0 < -view ? y0 : -view;
    } else if (in->wide && in->open_bar < 0) {
        y1 = y1 > in->room_h - view ? y1 : in->room_h - view;
    }
    v.clip0 = y0 < 0 ? 0 : y0 > WIDE_FRAME_H ? WIDE_FRAME_H : y0;
    v.clip1 = y1 < v.clip0 ? v.clip0 : y1 > WIDE_FRAME_H ? WIDE_FRAME_H : y1;
    // A canvas taller than the frame (1080p at scale 4: rows -15..255) has
    // rows where the tile rows of the stage come and go with the camera. A
    // clip on the frame edge opens them, a clip one row inside it makes them
    // a black bar over the whole picture, as in a one-screen room.
    if (!in->st0 && v.clip0 == 0 && in->cy0 < 0) {
        v.clip0 = 1;
    }
    if (!in->st0 && v.clip1 == WIDE_FRAME_H && in->cy1 > in->tile_end) {
        v.clip1 = WIDE_FRAME_H - 1;
    }
    return v;
}

// Trim the scroll range on each side. Keep the trims in proportion if the
// room is too short for both trims.
static inline int Wide_ClampTallY(
    int scroll, int lo, int hi, int top_trim, int bottom_trim) {
    if (hi <= lo || scroll < lo || scroll > hi) {
        return scroll;
    }
    if (top_trim + bottom_trim > hi - lo) {
        top_trim = top_trim * (hi - lo) / (top_trim + bottom_trim);
        bottom_trim = hi - lo - top_trim;
    }
    lo += top_trim;
    hi -= bottom_trim;
    return scroll < lo ? lo : scroll > hi ? hi : scroll;
}

// The top trim must not leave the player py above the view. On the PS1 the
// player is above the screen top (posY < 0) only in the room exit rows
// (scroll lo), and the PS1/Saturn movement code stops a fast player there
// (src/ric/pl_main.c, MARIA.PRG 0x060A6436). A trim makes more such rows
// (ST0 16:9: 20): Maria hung in them after a
// fall from the room above (C66). They show while the player is in them.
// Other tall rooms move the pin row instead (PLAYER_PIN_Y, C105).
static inline int Wide_TrimKeepsPlayer(int scroll, int lo, int py) {
    if (py >= scroll) {
        return scroll;
    }
    return py > lo ? py : lo;
}

// A tall room never shows its first and last tile row (C95): the camera
// range loses the rows of those tile rows the canvas cy0..cy1 (frame rows)
// would show at lo = y + 4 and hi = h - 252. No trim on a camera lock side.
// The camera holds for every player row (C105): *pin (<= 0) is the screen
// row above which the fast-move code pins the player (PLAYER_PIN_Y), so at
// the trimmed top the player reaches the exit rows (world < lo) as on the
// PS1 without a camera move.
#define WIDE_EDGE_TOP 12
#define WIDE_EDGE_BOTTOM (WIDE_FRAME_H - 4)
static inline int Wide_EdgeY(int scroll, int lo, int hi, int cy0, int cy1,
                             int in_top, int in_bottom, int* pin) {
    int top = in_top || cy0 >= WIDE_EDGE_TOP ? 0 : WIDE_EDGE_TOP - cy0;
    int bottom =
        in_bottom || cy1 <= WIDE_EDGE_BOTTOM ? 0 : cy1 - WIDE_EDGE_BOTTOM;
    int edge = Wide_ClampTallY(lo, lo, hi, top, bottom);

    scroll = Wide_ClampTallY(scroll, lo, hi, top, bottom);
    *pin = scroll == edge ? lo - edge : 0;
    return scroll;
}

// A camera lock (EntityLockCamera, a cutscene script) keeps the camera in the
// rows y..height of a room taller than one screen: halls and shafts in one
// room (NO0 room 0, CEN room 1). Such a lock draws no PS1 bars, and its camera
// is the PS1 camera with the C95 trim of the whole room (Wide_EdgeY with the
// room range, no lock side). The trim does not depend on the lock, so a hall,
// a shaft and the gate between them (the lock range slides 2 px a frame from
// the camera row, src/st/e_lock_camera.h) show the same rows.
static inline int Wide_LockInside(int y, int height, int room_h) {
    return room_h > 256 && (y > 0 || height < room_h);
}

// The PS1 bar at the room edge on one side, a camera lock inside the room on
// the other, and a range too short to trim the bar (Wide_ClampTallY): the
// view shows the room rows under the bar and keeps the PS1 scroll, so no bar
// and no camera move (owner, 2026-11-29: ST0 room 0 past x 848, a 256-row
// lock in a 512-row room). Returns 1 for the top bar, -1 for the bottom one.
static inline int Wide_OpenBar(int lo, int hi, int top_trim, int bottom_trim,
                               int in_top, int in_bottom) {
    if (in_bottom && top_trim > hi - lo) {
        return 1;
    }
    if (in_top && bottom_trim > hi - lo) {
        return -1;
    }
    return 0;
}

// ST0 throne in 16:9 (C77; the owner tunes these): the side pictures darken
// outward from THRONE_VIGNETTE_START px past the PS1 picture edge to
// THRONE_VIGNETTE_DARK (of 255) at the screen edge, ease-out over the rest
// of the margin. The darkening fades in over THRONE_VIGNETTE_FADE frames
// when Richter enters.
#define THRONE_VIGNETTE_START 0
#define THRONE_VIGNETTE_DARK 179 // 70%
#define THRONE_VIGNETTE_FADE 20

// darkness (of 255) x px out from the PS1 picture edge, margin m px wide
static inline int Wide_ThroneDark(int x, int m) {
    int w = m - THRONE_VIGNETTE_START;

    x -= THRONE_VIGNETTE_START;
    if (x <= 0 || w <= 0) {
        return 0;
    }
    x = x < w ? x : w;
    return THRONE_VIGNETTE_DARK * (w * w - (w - x) * (w - x)) / (w * w);
}

// Room edge strips (sotn.ini room_edge 1 hybrid, 2 neighbours, 3 seamless
// neighbours; 4CE2C.c):
// the side strip past a left or right room edge shows tiles, darkened by
// Wide_EdgeDark. The owner tunes these.
#define ROOM_EDGE_STRIP 96        // px past the edge with tiles; black after
#define ROOM_EDGE_MIRROR_COLS 3   // hybrid: the edge columns it mirrors
#define ROOM_EDGE_HYB_DARK 153    // 60%: the hybrid strip after the feather
#define ROOM_EDGE_HYB_FEATHER 12  // px from the seam (no darkening) to it
#define ROOM_EDGE_NEXT_DARK 191   // 75%: the next room after the feather
#define ROOM_EDGE_NEXT_FEATHER 36 // px from the seam (black) to it
#define ROOM_EDGE_FADE 20         // frames from black after a room load

// Darkness (of 255) x px out from the room edge: seam at the edge, linear
// to dark at feather px, then quadratic to black at ROOM_EDGE_STRIP px.
static inline int Wide_EdgeDark(int x, int seam, int dark, int feather) {
    int w = ROOM_EDGE_STRIP - feather;

    if (x <= 0) {
        return seam;
    }
    if (x < feather) {
        return seam + (dark - seam) * x / feather;
    }
    if (x >= ROOM_EDGE_STRIP || w <= 0) {
        return 255;
    }
    x -= feather;
    return dark + (255 - dark) * x * x / (w * w);
}

// d of Wide_EdgeDark, level frames of ROOM_EDGE_FADE after a room load:
// black at 0, d at ROOM_EDGE_FADE and after
static inline int Wide_EdgeFadeIn(int d, int level) {
    level = level < 0 ? 0 : level > ROOM_EDGE_FADE ? ROOM_EDGE_FADE : level;
    return 255 - (255 - d) * level / ROOM_EDGE_FADE;
}

// sotn.ini room_fill_dim (0..100, percent): the extra darkness of the side
// strips of room_edge 1..3. A strip darkness d (of 255) moves that part of
// the way to black: 0 keeps d (the look before the key), 100 is black. The
// seam value and the feather width stay, so a strip that joins the room at
// its seam still joins it. A SEAMLESS band has no strip and stays as it is.
#define ROOM_FILL_DIM_MAX 100
static inline int Wide_Dim(int d, int dim) {
    dim = dim < 0 ? 0 : dim > ROOM_FILL_DIM_MAX ? ROOM_FILL_DIM_MAX : dim;
    return d + (255 - d) * dim / ROOM_FILL_DIM_MAX;
}

// The room slide (sotn.ini room_slide, 5087C.c and 4CE2C.c): a walk through
// the left or right edge into the next room shows no fade. The room loads,
// the camera starts at the view it had (in the new room that view lies
// partly outside the room) and eases to its place in the new room, and the
// room that was left is drawn beside the new one from its tiles.
#define ROOM_SLIDE_MS_MIN 300
#define ROOM_SLIDE_MS_MAX 1500

// frames of a slide of ms milliseconds (sotn.ini room_slide_time), 60 a second
static inline int Wide_SlideFrames(int ms) {
    ms = ms < ROOM_SLIDE_MS_MIN ? ROOM_SLIDE_MS_MIN
                                : ms > ROOM_SLIDE_MS_MAX ? ROOM_SLIDE_MS_MAX : ms;
    return ms * 60 / 1000;
}

// The part (of 256) of the start offset that is left t frames into a slide
// of n frames: a cubic ease-out, so the view starts fast (the player stands
// at the view edge at the start and must not walk out of it) and stops
// softly. 256 at t <= 0, 0 from t = n on, never higher later.
static inline int Wide_SlideLeft(int t, int n) {
    long long r = n - t;

    if (n <= 0 || t >= n) {
        return 0;
    }
    if (t <= 0) {
        return 256;
    }
    return (int)(256 * r * r * r / ((long long)n * n * n));
}

// the camera offset: d px at the start of the slide, 0 at its end
static inline int Wide_SlideOffset(int d, int left) { return d * left / 256; }

// The slide scroll keeps the player in the view (fb px plus m px a side):
// a player faster than the view (a dash, a bat) pulls it along.
static inline int Wide_SlideKeep(int scroll, int p, int fb, int m) {
    return scroll < p - (fb + m - 1) ? p - (fb + m - 1)
                                     : scroll > p + m ? p + m : scroll;
}

// The view scroll during a slide: the follow scroll base plus the start
// offset d that runs out with left (Wide_SlideLeft), kept on the player p.
// At the start (left 256, d = p - oldScreenX - base) the player has the screen
// x of the last frame in the room that was left; at the end the scroll is base.
static inline int Wide_SlideScroll(int base, int d, int left, int p, int fb,
                                   int m) {
    return Wide_SlideKeep(base + Wide_SlideOffset(d, left), p, fb, m);
}

// A slide moves the view left or right only. So the room that was left
// (map rows t0..b0) and the new room (t1..b1) must have the same rows:
// then the camera height and the stage clip of the two rooms are the same.
// ponytail: other heights keep the fade; a slide there needs an ease of the
// camera height and of the clip (Wide_BandClip) too.
static inline int Wide_SlideRows(int t0, int b0, int t1, int b1) {
    return t0 == t1 && b0 == b1;
}

// The room slide decision (4CE2C.c RoomSlide_Can) on plain numbers: a room of
// the table with what the decision reads. fgOk: its fg layer lies on the map
// cells of the room; params, page, index, clut: that layer's.
typedef struct {
    int left, top, right, bottom, tileset, objGfx, boss;
    int fgOk, params, page, index, clut;
} WideSlideRoom;

// Can the walk from room o into room n slide? The same palette set, tile set
// and sprite bank; both fg layers on their cells, not with the params 0x20,
// 0x40, 0x80 (a flag a plain tile draw lacks); the same tile page, index and
// palette; no boss room; no 0xFF (save, loading, redirect) room; the same map
// rows (Wide_SlideRows); touching at a left or right edge. *side: 0 when o is
// left of n, 1 when right.
static inline int Wide_SlideCan(const WideSlideRoom* o, const WideSlideRoom* n,
                                int* side) {
    if (o->tileset == 0xFF || n->tileset == 0xFF || o->tileset != n->tileset ||
        o->objGfx != n->objGfx || !o->fgOk || !n->fgOk ||
        ((o->params | n->params) & 0xE0) || o->page != n->page ||
        o->index != n->index || o->clut != n->clut || o->boss || n->boss ||
        !Wide_SlideRows(o->top, o->bottom, n->top, n->bottom)) {
        return 0;
    }
    if (o->right + 1 == n->left) {
        *side = 0;
    } else if (n->right + 1 == o->left) {
        *side = 1;
    } else {
        return 0;
    }
    return 1;
}

// The darkness of the old room's side during a slide: the steady darkness d
// of that side (its strip or cover, of 255) comes in with the slide, from
// none at the start. left: Wide_SlideLeft.
static inline int Wide_SlideDark(int d, int left) {
    return d * (256 - left) / 256;
}

// The own-tile fill of a side strip (room_edge 1, and 2 and 3 where no next
// room joins) copies the room's edge columns. A cell of an edge column
// with no tile (a door opening, open air) left a hole in the strip. The
// hole takes the nearest tile of the same column, above or below: the tile
// in column col of a layout w x h tiles nearest to row ty (the row above
// wins a tie), or 0 when the whole column is empty.
static inline int Wide_SolidTile(
    const unsigned short* layout, int w, int h, int col, int ty) {
    int d, t;

    if (col < 0 || col >= w || h <= 0) {
        return 0;
    }
    ty = ty < 0 ? 0 : ty >= h ? h - 1 : ty;
    for (d = 0; d < h; d++) {
        if (ty - d >= 0 && (t = layout[(ty - d) * w + col])) {
            return t;
        }
        if (ty + d < h && (t = layout[(ty + d) * w + col])) {
            return t;
        }
    }
    return 0;
}

// Wall damage (sotn.ini room_fill_damage): small dark marks over the own-
// tile fill of a side strip, so the copied columns look less alike. A mark
// is a rect of whole game pixels inside its 16 px tile, drawn in the darken
// mode (the picture times 1 - dark / 255: the colours stay those of the
// room palette, only darker). The marks of a tile come from a hash of its
// world tile position alone, so they never move on the wall and are the
// same on every frame. No light marks: the darken mode cannot lighten.
typedef struct {
    unsigned char x, y, w, h; // px inside the tile
    unsigned char a, b;       // darkness (of 255) at its left and right
} WideMark;
#define WIDE_MARKS_MAX 2 // a tile

static inline unsigned Wide_DamageHash(int wx, int wy, int seed) {
    unsigned h = (unsigned)wx * 0x9E3779B1u ^ (unsigned)wy * 0x85EBCA6Bu ^
                 (unsigned)seed * 0xC2B2AE35u;

    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    return h ^ h >> 15;
}

// the marks of the tile with hash h; returns their count (0: no damage)
static inline int Wide_Damage(unsigned h, WideMark* m) {
    int kind = h % 20, x = (h >> 8) % 12, y = (h >> 12) % 12;
    int p = (h >> 16) % 4, q = (h >> 20) % 4, n = 0;

#define WIDE_MARK(mx, my, mw, mh, ma, mb)                                      \
    (m[n].x = (mx), m[n].y = (my), m[n].w = (mw), m[n].h = (mh),              \
     m[n].a = (ma), m[n].b = (mb), n++)
    if (kind < 3) { // a crack: down, then a step to one side
        x = x > 9 ? 9 : x;
        y = y > 7 ? 7 : y;
        WIDE_MARK(x + 2, y, 1, 4 + p, 150, 150);
        if (q & 1) {
            WIDE_MARK(x + 3, y + 3 + p, 1 + q, 1, 150, 110);
        } else {
            WIDE_MARK(x + 1 - (q >> 1), y + 3 + p, 1 + (q >> 1), 1, 110, 150);
        }
    } else if (kind < 6) { // a chipped brick: dark on one side
        WIDE_MARK(x, y, 2 + p, 2 + (q & 1), q & 2 ? 130 : 60, q & 2 ? 60 : 130);
    } else if (kind < 8) { // a stain that fades to one side
        x = x > 4 ? 4 : x;
        y = y > 6 ? 6 : y;
        WIDE_MARK(x, y, 6 + 2 * p, 5 + q, q & 1 ? 0 : 80, q & 1 ? 80 : 0);
    } else if (kind < 11) { // missing mortar: two specks
        WIDE_MARK(x, y, 2, 1, 170, 170);
        WIDE_MARK((x + 5 + p) & 15, (y + 3 + q) & 15, 1, 1, 170, 170);
    }
#undef WIDE_MARK
    return n;
}

// The wall marks of a frame stop at WIDE_DAMAGE_QUADS quads (G4 prims).
#define WIDE_DAMAGE_QUADS 32
// a cell gets marks only when it shows a tile (the own-tile fill left no
// hole there) and the cell list of the frame (count of max) has room
static inline int Wide_DamageCell(int tile, int count, int max) {
    return tile != 0 && count < max;
}
// how many of the n marks of a cell fit when `used` quads of cap are drawn
static inline int Wide_DamageFit(int used, int cap, int n) {
    return used >= cap ? 0 : n < cap - used ? n : cap - used;
}

// The edge mode of a room h_size map cells wide (4CE2C.c s_EdgeMode), from
// sotn.ini room_edge (0..3) and room_fill (0, 1). room_fill = 1 wins in a
// room one cell wide: mode 3 there, of any height. Every other room, and
// room_fill = 0, keep room_edge. So room_fill never changes a wide room.
static inline int Wide_EdgeMode(int room_edge, int room_fill, int h_size) {
    room_edge = room_edge < 0 ? 0 : room_edge > 3 ? 3 : room_edge;
    return room_fill && h_size == 1 ? 3 : room_edge;
}

// The live reload after a change of room_stitch in the port menu (cheats.c
// Cheat_OnFrame calls this on every frame). The stage reads room_stitch
// when it loads: used is the value the loaded stage took (-1: no stage
// yet), value the setting now. menu_open: the port menu is up. play: a
// frame of normal play. *ask keeps the value at the time the menu opened,
// plus 1 (0: the menu was not open). Returns 1 once: on the first play frame
// after the menu closed, if the value changed in that menu and is not the
// used one. So a change put back in the menu gives no reload, and a reload
// that the game then refuses (a boss room, a save room) is not tried again
// when the menu closes later with no change: the next stage load takes the
// value.
static inline int Wide_StitchReload(
    int* ask, int menu_open, int play, int value, int used) {
    int opened = *ask - 1;

    if (menu_open) {
        if (!*ask) {
            *ask = value + 1;
        }
        return 0;
    }
    if (!*ask || !play) {
        return 0;
    }
    *ask = 0;
    return used >= 0 && value != opened && value != used;
}

// room_edge 3 (seamless neighbours, edge_fill_table.h): the strip of each
// map row band of a room one cell wide has the class of its table row.
#define ROOM_EDGE_NEAR_DARK 102   // 40%: a NEAR next room after the feather
#define ROOM_EDGE_NEAR_FEATHER 16 // px from the seam (no darkening) to it

// The darkening of a band of class cls (EDGE_FILL_*: 0 none, 1 NEAR, 2
// SEAMLESS, flag 4 NEAR at a row junction only): 0 for none (SEAMLESS and
// the junction flag), else 1 and the dark and feather of Wide_EdgeDark
// with seam 0 (NEAR soft, the rest as room_edge 1).
static inline int Wide_EdgeBand(int cls, int* dark, int* feather) {
    if (cls == 2 || (cls & 4)) {
        return 0;
    }
    *dark = cls == 1 ? ROOM_EDGE_NEAR_DARK : ROOM_EDGE_HYB_DARK;
    *feather = cls == 1 ? ROOM_EDGE_NEAR_FEATHER : ROOM_EDGE_HYB_FEATHER;
    return 1;
}

// Screen rows ya..yb of the map row bands k..j - 1 of a room n bands high,
// band 0 at screen y oy: 256 px a band, the first and last band out to
// y0 and y1 (the rows the strip quads cover), all inside y0..y1.
static inline void Wide_EdgeBandY(int k, int j, int n, int oy, int y0, int y1,
                                  int* ya, int* yb) {
    *ya = k > 0 ? oy + k * 256 : y0;
    *yb = j < n ? oy + j * 256 : y1;
    *ya = *ya < y0 ? y0 : *ya > y1 ? y1 : *ya;
    *yb = *yb < y0 ? y0 : *yb > y1 ? y1 : *yb;
}

// The hybrid strip: the layout column for cell tx outside a layer row of w
// tiles, the outermost n columns mirrored about the edge and repeated
// (period 2n). Cell -1 shows column 0 flipped, -n column n - 1 flipped,
// -n - 1 column n - 1 again, unflipped; the right side likewise.
static inline int Wide_EdgeColumn(int w, int tx, int n, int* flip) {
    int k = tx < 0 ? -tx - 1 : tx - w, m;

    n = n < 1 ? 1 : n > w ? w : n;
    m = k % (2 * n);
    *flip = m < n;
    m = m < n ? m : 2 * n - 1 - m;
    return tx < 0 ? m : w - 1 - m;
}

int Wide_Is16x9(void);
void Wide_SetPhotoFlash(int level);
void Wide_SetPhotoHudFade(int level);
int Wide_PhotoHudFade(void);
int Wide_PhotoFlash(void);
int Wide_St0Throne(void);
int Wide_St0ArenaMargin(void);
void Wide_ClearStageClipMargins(void);
int Wide_StageHasPsxBars(int lo, int hi);
int Wide_ClampStageY(int scroll, int lo, int hi, int* hold);

// A large screen tile (fade, flash) that touches an edge of the 256x240
// frame grows by the margin on that side, so it covers the wide view.
static inline void Wide_StretchRect(
    int* x, int* y, int* w, int* h, int mx, int my) {
    if (*w < 128 || *h < 120) {
        return;
    }
    if (*x <= 0) {
        *w += *x + mx;
        *x = -mx;
    }
    if (*x + *w >= 256) {
        *w += mx;
    }
    if (*y <= 0) {
        *h += *y + my;
        *y = -my;
    }
    if (*y + *h >= 240) {
        *h += my;
    }
}

// Vertical follow of the original camera, anchor 136 px. A move up is
// smoothed by 4 px a frame, a move down snaps. snap != 0 is a room load or
// a cutscene. The result stays in [lo, hi], so the player stays in view,
// except for the original slide of 4 px into a room whose top is below.
static inline int Wide_FollowY(
    int scroll, int py, int lo, int hi, int top, int snap) {
    if (snap) {
        scroll = py - 136;
    } else if (py < lo + 136) {
        if (scroll - (py - 136) >= 4 && lo + 4 < scroll) {
            scroll -= 4;
        } else if (scroll < top && top != 0) {
            return scroll + 4;
        } else {
            scroll = lo;
        }
    } else if (hi + 136 < py) {
        scroll = hi;
    } else if (scroll - (py - 136) >= 4) {
        scroll -= 4;
    } else {
        scroll = py - 136;
    }
    return scroll < lo ? lo : scroll > hi ? hi : scroll;
}

// The layout column that fills a wide-view cell outside a layer row of w
// tiles (tx < 0 or tx >= w): a true mirror image about the room edge, so
// the art always joins there. Cell -1 shows column 0, -2 column 1, and so
// on; *flip is 1 where the tile art must be drawn reversed. Past a whole
// room width the mirror image is mirrored again (period 2w).
static inline int Wide_MirrorColumn(int w, int tx, int* flip) {
    int t = tx % (2 * w);

    t = t < 0 ? t + 2 * w : t;
    *flip = t >= w;
    return t < w ? t : 2 * w - 1 - t;
}

// The PS1 creates a layout entity when it is in this screen window. The wide
// view creates entities earlier; an entity that must act at its original
// moment checks this window itself.
static inline int Wide_InPsxSpawnWindow(int sx, int sy) {
    return sx >= -0x40 && sx <= 0x140 && sy >= -0x40 && sy <= 0x120;
}

// The left stick as a D-pad, 8 directions of 45 degrees each. The stick is
// on past dead (of 32767); an axis gives its direction when it holds at
// least sin 22.5 deg (0.38) of the stick length, so walking with the stick a
// little low does not crouch. held = the bits of the last frame: a held
// stick stays on down to 3/4 of dead and a held direction down to 0.30 of
// the length, so a stick on a sector edge does not flicker.
enum { WIDE_STICK_L = 1, WIDE_STICK_R = 2, WIDE_STICK_U = 4, WIDE_STICK_D = 8 };
static inline int Wide_StickDirs(int x, int y, int dead, int held) {
    long long xx = (long long)x * x, yy = (long long)y * y, m2 = xx + yy;
    long long on = held ? dead - dead / 4 : dead;
    int r = 0;

    if (m2 <= on * on) {
        return 0;
    }
    if (xx * 1000 >=
        (held & (WIDE_STICK_L | WIDE_STICK_R) ? 90 : 147) * m2) {
        r |= x < 0 ? WIDE_STICK_L : WIDE_STICK_R;
    }
    if (yy * 1000 >=
        (held & (WIDE_STICK_U | WIDE_STICK_D) ? 90 : 147) * m2) {
        r |= y < 0 ? WIDE_STICK_U : WIDE_STICK_D;
    }
    return r;
}

// The right stick look: one frame of the view offset cur (game px) on one
// axis. The target is the axis past dead, scaled to 0..range px; the offset
// moves 1/8 of the way there a frame (at least 1 px), so a released stick
// eases the view back to 0.
static inline int Wide_LookStep(int cur, int axis, int dead, int range) {
    int a = axis < 0 ? -axis : axis, t = 0, d, step;

    a = a > 32767 ? 32767 : a;
    if (a > dead && dead < 32767) {
        t = (int)((long long)(a - dead) * range / (32767 - dead));
    }
    t = axis < 0 ? -t : t;
    d = t - cur;
    step = d / 8;
    if (!step && d) {
        step = d > 0 ? 1 : -1;
    }
    return cur + step;
}

// The scroll with the look: base + look, limited so the player p (world,
// the same axis) stays a..b px from the scroll on the screen. The look never
// moves the player further out than the base scroll does.
static inline int Wide_LookClamp(int base, int look, int p, int a, int b) {
    int s = base + look;

    if (look > 0 && s > p - a) {
        s = p - a > base ? p - a : base;
    }
    if (look < 0 && s < p - b) {
        s = p - b < base ? p - b : base;
    }
    return s;
}

// The marquee offset (px) of a name `over` px wider than its field, t frames
// after the pause menu opened: 0 for 4 s, then slide 1 px per 3 frames to
// `over`, stand 3 s, slide back to 0, stand 3 s, and so on (owner, C92).
static inline int Wide_MarqueeOff(int over, unsigned t) {
    unsigned s = 3u * over, p;

    if (over <= 0 || t < 240) {
        return 0;
    }
    p = (t - 240) % (2 * (s + 180));
    return p < s         ? p / 3
           : p < s + 180 ? over
           : p < 2 * s + 180 ? over - (int)(p - s - 180) / 3
                             : 0;
}

#endif
