// SPDX-License-Identifier: AGPL-3.0-or-later
// Check of the wide view maths. Run: cc src/pc/wide_test.c && ./a.out
#include <assert.h>
#include <stdio.h>
#include "corridor.h"
#include "edge_fill_table.h"
#include "wide.h"

// room_edge 3: the table (owner's NO1 example, EDGE_FILL.md section 3) and
// the darkening of the map row bands (4CE2C.c EdgeStrip)
static void edge_fill(void) {
    int dark = -1, feather = -1, ya, yb, x;
    const int y0 = -48, y1 = 288; // the stage rows a strip quad covers

    // NO1 room 12 (cell 59, row 23): left side room 11 SEAMLESS, right side
    // room 13 (pink tower) not in the table
    assert(EdgeFill_Class("no1", 12, 0, 23) == EDGE_FILL_SEAMLESS);
    assert(EdgeFill_Class("no1", 12, 1, 23) == EDGE_FILL_NONE);
    // NO1 room 10 (rows 23..24): right side rooms 11 and 9 NEAR, only for
    // the empty row at the junction (drawn full, the junction rule fills
    // it); left side no room and save room 17: none, as room_edge 1
    assert(EdgeFill_Class("no1", 10, 1, 23) == (EDGE_FILL_NEAR | EDGE_FILL_JOIN));
    assert(EdgeFill_Class("no1", 10, 1, 24) == (EDGE_FILL_NEAR | EDGE_FILL_JOIN));
    assert(EDGE_FILL_FULL(EdgeFill_Class("no1", 10, 1, 23)));
    assert(!Wide_EdgeBand(EDGE_FILL_NEAR | EDGE_FILL_JOIN, &dark, &feather));
    // NO3 room 16 right side (room 15): NEAR, some seam tiles differ: fade
    assert(EdgeFill_Class("no3", 16, 1, 38) == EDGE_FILL_NEAR);
    assert(!EDGE_FILL_FULL(EDGE_FILL_NEAR));
    assert(EDGE_FILL_FULL(EDGE_FILL_SEAMLESS) && !EDGE_FILL_FULL(0));
    assert(EdgeFill_Class("no1", 10, 0, 23) == EDGE_FILL_NONE);
    assert(EdgeFill_Class("no1", 10, 0, 24) == EDGE_FILL_NONE);
    assert(EdgeFill_Class("no1", 10, 1, 25) == EDGE_FILL_NONE); // no row 25
    // the inverted castle mirrors the sides; another stage or module misses
    assert(EdgeFill_Class("rno1", 12, 1, 40) == EDGE_FILL_SEAMLESS);
    assert(EdgeFill_Class("no2", 12, 0, 23) == EDGE_FILL_NONE);
    assert(EdgeFill_Class("no0", 14, 1, 25) == EDGE_FILL_SEAMLESS);
    assert(EdgeFill_Class("no0_sat", 14, 1, 25) == EDGE_FILL_SEAMLESS);
    assert(EdgeFill_Class("no0_s", 14, 1, 25) == EDGE_FILL_NONE);

    // SEAMLESS: no darkening at all
    assert(!Wide_EdgeBand(EDGE_FILL_SEAMLESS, &dark, &feather));
    assert(dark == -1 && feather == -1);
    // none: exactly the room_edge 1 strip
    assert(Wide_EdgeBand(EDGE_FILL_NONE, &dark, &feather));
    assert(dark == ROOM_EDGE_HYB_DARK && feather == ROOM_EDGE_HYB_FEATHER);
    // NEAR: 0 at the seam, 40% after 16 px, black at the strip end, never
    // darker than the room_edge 1 strip
    assert(Wide_EdgeBand(EDGE_FILL_NEAR, &dark, &feather));
    assert(dark == ROOM_EDGE_NEAR_DARK && feather == ROOM_EDGE_NEAR_FEATHER);
    assert(Wide_EdgeDark(0, 0, dark, feather) == 0);
    assert(Wide_EdgeDark(16, 0, dark, feather) == 102);
    assert(Wide_EdgeDark(ROOM_EDGE_STRIP, 0, dark, feather) == 255);
    for (x = 0; x <= ROOM_EDGE_STRIP; x++) {
        assert(Wide_EdgeDark(x, 0, dark, feather) <=
               Wide_EdgeDark(x, 0, ROOM_EDGE_HYB_DARK, ROOM_EDGE_HYB_FEATHER));
    }

    // room_fill_dim: 0 keeps the strip, 100 is black, more is never
    // lighter; the default NEAR strip is darker than the 0.8.306 one
    assert(Wide_Dim(ROOM_EDGE_NEAR_DARK, 0) == ROOM_EDGE_NEAR_DARK);
    assert(Wide_Dim(ROOM_EDGE_NEAR_DARK, -5) == ROOM_EDGE_NEAR_DARK);
    assert(Wide_Dim(ROOM_EDGE_NEAR_DARK, 100) == 255);
    assert(Wide_Dim(ROOM_EDGE_HYB_DARK, 250) == 255);
    assert(Wide_Dim(0, 60) == 153 && Wide_Dim(255, 0) == 255);
    assert(Wide_Dim(ROOM_EDGE_NEAR_DARK, 50) == 178); // 40% -> 70%
    for (x = 1; x <= 100; x++) {
        assert(Wide_Dim(ROOM_EDGE_NEAR_DARK, x) >=
               Wide_Dim(ROOM_EDGE_NEAR_DARK, x - 1));
        assert(Wide_Dim(ROOM_EDGE_NEAR_DARK, x) <=
               Wide_Dim(ROOM_EDGE_HYB_DARK, x));
    }
    // the seam of a dimmed strip still joins the room
    assert(Wide_EdgeDark(0, 0, Wide_Dim(ROOM_EDGE_NEAR_DARK, 100),
                         ROOM_EDGE_NEAR_FEATHER) == 0);

    // the own-tile fill has no holes: the nearest tile of the column, the
    // row above first; an empty column gives none
    {
        static const unsigned short col[] = {
            0, 7, 0, // 3 columns, 5 rows: column 0 empty, column 2 one tile
            0, 0, 0, //
            0, 0, 9, //
            0, 8, 0, //
            0, 0, 0,
        };
        assert(Wide_SolidTile(col, 3, 5, 0, 2) == 0);
        assert(Wide_SolidTile(col, 3, 5, 1, 0) == 7);
        assert(Wide_SolidTile(col, 3, 5, 1, 1) == 7);
        assert(Wide_SolidTile(col, 3, 5, 1, 2) == 8); // 1 row down, 2 up
        assert(Wide_SolidTile(col, 3, 5, 1, 4) == 8);
        assert(Wide_SolidTile(col, 3, 5, 2, 0) == 9);
        assert(Wide_SolidTile(col, 3, 5, 2, 99) == 9 &&
               Wide_SolidTile(col, 3, 5, 2, -4) == 9);
        assert(Wide_SolidTile(col, 3, 5, 3, 0) == 0); // no such column
    }
    // wall damage: the marks of a tile depend on its place alone, stay
    // inside the tile, and about half of the tiles have one
    {
        WideMark m[WIDE_MARKS_MAX], m2[WIDE_MARKS_MAX];
        int tx, ty, k, n, hit = 0, quads = 0;

        for (ty = 0; ty < 64; ty++) {
            for (tx = -8; tx < 56; tx++) {
                n = Wide_Damage(Wide_DamageHash(tx, ty, 0x41), m);
                assert(n >= 0 && n <= WIDE_MARKS_MAX);
                assert(n == Wide_Damage(Wide_DamageHash(tx, ty, 0x41), m2));
                for (k = 0; k < n; k++) {
                    assert(m[k].w >= 1 && m[k].h >= 1);
                    assert(m[k].x + m[k].w <= 16 && m[k].y + m[k].h <= 16);
                    assert(m[k].x == m2[k].x && m[k].y == m2[k].y &&
                           m[k].a == m2[k].a && m[k].b == m2[k].b);
                    assert(m[k].a <= 170 && m[k].b <= 170); // never black
                }
                hit += n > 0;
                quads += n;
            }
        }
        assert(hit > 4096 * 45 / 100 && hit < 4096 * 65 / 100);
        assert(quads < 4096); // under one quad a tile
        // another stage, another wall
        assert(Wide_DamageHash(3, 4, 1) != Wide_DamageHash(3, 4, 2));
    }

    // the bands on the screen: one run of all bands covers the full rows
    // (NO1 room 10 left side: the room_edge 1 quads, unchanged)
    Wide_EdgeBandY(0, 2, 2, -100, y0, y1, &ya, &yb);
    assert(ya == y0 && yb == y1);
    // NO1 room 10 right side, camera 100 px down: row 23 above y 156,
    // row 24 below it, each run out to the screen rows
    Wide_EdgeBandY(0, 1, 2, -100, y0, y1, &ya, &yb);
    assert(ya == y0 && yb == 156);
    Wide_EdgeBandY(1, 2, 2, -100, y0, y1, &ya, &yb);
    assert(ya == 156 && yb == y1);
    // a band off the screen: an empty quad
    Wide_EdgeBandY(2, 3, 3, 0, y0, y1, &ya, &yb);
    assert(ya == y1 && yb == y1);
    Wide_EdgeBandY(1, 2, 3, -600, y0, y1, &ya, &yb);
    assert(ya == y0 && yb == y0);
}

// room_fill and room_edge: the mode of a room (Wide_EdgeMode), the table
// rows of tall rooms one cell wide, and the reload after a room_stitch
// change in the menu (Wide_StitchReload)
static void room_fill(void) {
    static const struct {
        const char* stage;
        int room, top, rows, tableRows; // tableRows: SEAMLESS or NEAR, L + R
    } tall[] = {
        {"nz1", 7, 12, 3, 4},   // clock tower: left all three rows, right one
        {"lib", 8, 19, 3, 5},   // library: 5 of 6 rows
        {"no4", 0, 26, 11, 9},  // the 11 row shaft: NEAR rows only
        {"no2", 6, 16, 6, 1},   // 6 rows, a next room at the bottom row only
        {"nz0", 22, 28, 7, 1},  // 7 rows, the bottom left row only
        {"chi", 0, 38, 4, 0},   // no next room with the same art: all none
        {"no4_sat", 0, 26, 11, 9}, // the same room in the Saturn room table
    };
    unsigned i;
    int edge, h, side, k, n, ask = 0;

    // room_fill 0: room_edge alone, clamped
    for (edge = -1; edge <= 4; edge++) {
        for (h = 1; h <= 3; h++) {
            assert(Wide_EdgeMode(edge, 0, h) ==
                   (edge < 0 ? 0 : edge > 3 ? 3 : edge));
        }
    }
    // room_fill 1: mode 3 in a room one cell wide, room_edge in the rest
    // (a stitched room is wider)
    for (edge = 0; edge <= 3; edge++) {
        assert(Wide_EdgeMode(edge, 1, 1) == 3);
        assert(Wide_EdgeMode(edge, 1, 2) == edge);
        assert(Wide_EdgeMode(edge, 1, 15) == edge);
    }

    // a tall room has a table class on each row with a joining next room
    for (i = 0; i < sizeof(tall) / sizeof(*tall); i++) {
        n = 0;
        for (side = 0; side < 2; side++) {
            for (k = 0; k < tall[i].rows; k++) {
                n += EdgeFill_Class(tall[i].stage, tall[i].room, side,
                                    tall[i].top + k) != EDGE_FILL_NONE;
            }
            // no row above or below the room
            assert(!EdgeFill_Class(
                tall[i].stage, tall[i].room, side, tall[i].top - 1));
            assert(!EdgeFill_Class(tall[i].stage, tall[i].room, side,
                                   tall[i].top + tall[i].rows));
        }
        assert(n == tall[i].tableRows);
    }
    // NZ1 room 7, left: one class run over the three rows, no dark quad
    for (k = 12; k <= 14; k++) {
        assert(EdgeFill_Class("nz1", 7, 0, k) == EDGE_FILL_SEAMLESS);
    }

    // the reload: once, in play, after the menu closed with a new value
    assert(!Wide_StitchReload(&ask, 0, 1, 1, 0) && !ask); // no menu: never
    assert(!Wide_StitchReload(&ask, 1, 1, 0, 0) && ask);  // the menu opens
    assert(!Wide_StitchReload(&ask, 1, 1, 1, 0));         // 0 -> 1 in it
    assert(!Wide_StitchReload(&ask, 0, 0, 1, 0) && ask);  // closed, no play
    assert(Wide_StitchReload(&ask, 0, 1, 1, 0) && !ask);  // play: reload
    assert(!Wide_StitchReload(&ask, 0, 1, 1, 0));         // once: no loop
    // the game refused that reload (a boss room): used stays 0. A later
    // menu with no change of the value does not load the stage
    assert(!Wide_StitchReload(&ask, 1, 1, 1, 0));
    assert(!Wide_StitchReload(&ask, 0, 1, 1, 0) && !ask);
    // the value changed and put back in the menu: no reload
    assert(!Wide_StitchReload(&ask, 1, 1, 0, 0));
    assert(!Wide_StitchReload(&ask, 1, 1, 2, 0));
    assert(!Wide_StitchReload(&ask, 1, 1, 0, 0));
    assert(!Wide_StitchReload(&ask, 0, 1, 0, 0) && !ask);
    // changed on the title screen, before a stage loaded: the load takes it
    assert(!Wide_StitchReload(&ask, 1, 0, 0, -1));
    assert(!Wide_StitchReload(&ask, 0, 1, 1, -1) && !ask);
    // the menu opened again before a play frame: still one reload, and the
    // first open gives the value to compare with
    assert(!Wide_StitchReload(&ask, 1, 0, 0, 0));
    assert(!Wide_StitchReload(&ask, 0, 0, 2, 0));
    assert(!Wide_StitchReload(&ask, 1, 0, 2, 0));
    assert(Wide_StitchReload(&ask, 0, 1, 2, 0));
    assert(!Wide_StitchReload(&ask, 0, 1, 2, 0));
}

static void width_generation(void) {
    int wide_x = 0;
    unsigned int gen = 0;

    Wide_UpdateX(&wide_x, &gen, 0);
    assert(wide_x == 0 && gen == 0);
    Wide_UpdateX(&wide_x, &gen, 64);
    assert(wide_x == 64 && gen == 1);
    Wide_UpdateX(&wide_x, &gen, 64);
    assert(wide_x == 64 && gen == 1);
    Wide_UpdateX(&wide_x, &gen, 96);
    assert(wide_x == 96 && gen == 2);
    Wide_UpdateX(&wide_x, &gen, 0);
    assert(wide_x == 0 && gen == 3);
}

static void range(int start, int end, int fb, int m, int p0, int p1, int lo,
                  int hi) {
    int a, b;
    Wide_ScrollRange(start, end, fb, m, p0, p1, &a, &b);
    if (a != lo || b != hi) {
        printf("range %d..%d m %d: got %d..%d, want %d..%d\n", start, end, m,
               a, b, lo, hi);
    }
    assert(a == lo && b == hi);
}

// A stage on a w x h screen part at the asked scale: pixel size k, view
// width, g_WideX and the black pillar on each side (as src/pc/wide.c).
static void stage(int w, int h, int ask, int k, int view, int wx, int pillar) {
    int lo, hi, s, v;
    Wide_ScaleRange(w, h, 207, &lo, &hi);
    s = ask < lo ? lo : ask > hi ? hi : ask;
    v = Wide_ViewW(w, s);
    if (s != k || v != view || (v - 256) / 2 != wx || (w - v * s) / 2 != pillar) {
        printf("stage %dx%d ask %d: got %d %d %d %d\n", w, h, ask, s, v,
               (v - 256) / 2, (w - v * s) / 2);
    }
    assert(s == k && v == view && (v - 256) / 2 == wx);
    assert((w - v * s) / 2 == pillar);
}

// Wide_BandClip before Wide_ViewRule (C91 step 1): the rule must match it.
static WideView old_band_clip(const WideViewIn* in) {
    WideView v;
    int y0 = in->y0, y1 = in->y1, hold = in->wide ? in->hold : 0;
    int view = in->scroll + hold;
    if (hold) {
        y0 -= hold;
        y1 = in->room_h - view;
    }
    if (in->wide || in->lo >= in->hi) {
        Wide_PsxRows(in->lo, in->hi, view, in->open0 ? -240 : 20,
                     in->open1 ? 480 : 227, &y0, &y1);
    }
    if (in->psx_bars) {
        y0 = y0 > 20 ? y0 : 20;
        y1 = y1 < 227 ? y1 : 227;
    } else if (in->wide && in->open_bar > 0) {
        y0 = y0 < -view ? y0 : -view;
    } else if (in->wide && in->open_bar < 0) {
        y1 = y1 > in->room_h - view ? y1 : in->room_h - view;
    }
    y0 = y0 < 0 ? 0 : y0 > 240 ? 240 : y0;
    y1 = y1 < y0 ? y0 : y1 > 240 ? 240 : y1;
    v.dy = hold;
    v.clip0 = y0;
    v.clip1 = y1;
    return v;
}

// A room of vsize screens, no lock, no band, at this scroll.
static WideView view_at(int wide, int vsize, int scroll, int hold) {
    WideViewIn in = {0};
    in.wide = wide;
    in.room_h = vsize * 256;
    Wide_BandRange(0, in.room_h, 240, 0, 4, 252, 0, 0, &in.lo, &in.hi);
    in.scroll = scroll;
    in.hold = hold;
    in.y0 = -scroll;
    in.y1 = in.room_h - scroll;
    return Wide_ViewRule(&in);
}

// C95: a tall room never shows its first and last tile row.
static void edge_rows(void) {
    int s, pin;

    assert(Wide_EdgeY(4, 4, 260, 0, 240, 0, 0, &pin) == 16); // top, T 12
    assert(pin == -12); // C105: the exit rows stay world rows below lo
    assert(Wide_EdgeY(260, 4, 260, 0, 240, 0, 0, &pin) == 256); // bottom, B 4
    assert(pin == 0);
    assert(Wide_EdgeY(130, 4, 260, 0, 240, 0, 0, &pin) == 130); // middle
    assert(pin == 0);
    assert(Wide_EdgeY(19, 4, 260, 0, 240, 0, 0, &pin) == 19 && pin == 0);
    // 16:9 1080p scale 5, canvas rows 16..232: the PS1 camera
    assert(Wide_EdgeY(4, 4, 260, 16, 232, 0, 0, &pin) == 4 && pin == 0);
    assert(Wide_EdgeY(260, 4, 260, 16, 232, 0, 0, &pin) == 260);
    // a camera lock: no trim on its side
    assert(Wide_EdgeY(4, 4, 260, 0, 240, 1, 0, &pin) == 4 && pin == 0);
    assert(Wide_EdgeY(260, 4, 260, 0, 240, 0, 1, &pin) == 260);
    assert(Wide_EdgeY(4, 4, 4, 0, 240, 0, 0, &pin) == 4 && pin == 0);
    assert(Wide_EdgeY(0, 4, 260, 0, 240, 0, 0, &pin) == 0 && pin == 0);
    // C105: the camera holds the trimmed top for every player row
    for (s = 4; s <= 260; s++) {
        int y = Wide_EdgeY(s, 4, 260, 0, 240, 0, 0, &pin);
        assert(y >= 16 && y <= 256);
        assert(pin == (y == 16 ? -12 : 0));
    }
}

static void view_rule(void) {
    WideView v;
    int n = 0;

    // the rule is the old Wide_BandClip, over all inputs
    for (int wide = 0; wide < 2; wide++)
    for (int bars = 0; bars < 2; bars++)
    for (int vs = 1; vs <= 2; vs++)
    for (int o = 0; o < 4; o++)
    for (int ob = -1; ob <= 1; ob++)
    for (int hold = -14; hold <= 20; hold += 17)
    for (int s = -20; s <= 280; s += 3) {
        WideViewIn in = {wide, bars, 0, 0, s, hold, 0, 0, o & 1, o >> 1, ob,
                         vs * 256};
        WideView a, b;
        Wide_BandRange(0, in.room_h, 240, 0, 4, 252, 0, 0, &in.lo, &in.hi);
        in.y0 = -s;
        in.y1 = in.room_h - s;
        for (in.st0 = 0; in.st0 < 2; in.st0++) {
            a = Wide_ViewRule(&in);
            b = old_band_clip(&in);
            if (!wide || in.st0) { // 4:3 and ST0: as before C91 step 6
                assert(a.dy == b.dy && a.clip0 == b.clip0 &&
                       a.clip1 == b.clip1);
            } else if (in.lo < in.hi && !bars) { // 16:9 tall: the 4:3 rows
                in.wide = 0;
                b = old_band_clip(&in);
                in.wide = 1;
                assert(a.clip0 == b.clip0 && a.clip1 == b.clip1);
            }
            if (!wide || !in.st0) {
                assert(a.dy == 0); // no hold but the ST0 one
            }
            n++;
        }
    }
    assert(n > 10000);

    // A one-screen lock at world row 100 has room art above it.
    WideViewIn locked = {
        .wide = 1, .lo = 104, .hi = 104, .scroll = 104,
        .y0 = 100 - 104, .y1 = 512 - 104, .open0 = 1, .room_h = 512,
    };
    v = Wide_ViewRule(&locked);
    assert(v.dy == 0 && v.clip0 == 0 && v.clip1 == 227);

    // In 16:9 the PS1 bars stay fixed even if the lock opens one side.
    locked.psx_bars = 1;
    v = Wide_ViewRule(&locked);
    assert(v.dy == 0 && v.clip0 == 20 && v.clip1 == 227);

    // one-screen room: the PS1 bars, 4:3 and wider than 16:9
    v = view_at(0, 1, 4, 0);
    assert(v.dy == 0 && v.clip0 == 20 && v.clip1 == 227);
    v = view_at(1, 1, 4, 0);
    assert(v.dy == 0 && v.clip0 == 20 && v.clip1 == 227);
    // 4:3 tall room: real rows at the top, in the middle, at the bottom
    v = view_at(0, 2, 4, 20);
    assert(v.dy == 0 && v.clip0 == 0 && v.clip1 == 240);
    v = view_at(0, 2, 130, 0);
    assert(v.clip0 == 0 && v.clip1 == 240);
    v = view_at(0, 2, 260, -13);
    assert(v.dy == 0 && v.clip0 == 0 && v.clip1 == 240);
    // 16:9 tall room: the same real rows, no hold (C91 step 6)
    v = view_at(1, 2, 4, 20);
    assert(v.dy == 0 && v.clip0 == 0 && v.clip1 == 240);
    v = view_at(1, 2, 260, -13);
    assert(v.dy == 0 && v.clip0 == 0 && v.clip1 == 240);
    // a hand-off past the room top: black above the room
    v = view_at(0, 2, -10, 0);
    assert(v.clip0 == 10 && v.clip1 == 240);

    // a canvas taller than the frame: a bar where the tiles do not reach
    WideViewIn tall = {
        .wide = 1, .lo = 4, .hi = 260, .scroll = 130,
        .y0 = -130, .y1 = 512 - 130, .room_h = 512, .cy0 = -15, .cy1 = 255,
        .tile_end = WIDE_TILE_END,
    };
    v = Wide_ViewRule(&tall); // 1080p at scale 4
    assert(v.clip0 == 1 && v.clip1 == 240);
    tall.tile_end = WIDE_FRAME_H; // the same with Saturn layers
    v = Wide_ViewRule(&tall);
    assert(v.clip0 == 1 && v.clip1 == 239);
    tall.tile_end = WIDE_TILE_END;
    tall.cy0 = -60;
    tall.cy1 = 300;
    v = Wide_ViewRule(&tall); // 1080p at scale 3
    assert(v.clip0 == 1 && v.clip1 == 239);
    tall.cy0 = 0;
    tall.cy1 = 240;
    v = Wide_ViewRule(&tall); // 720p at scale 3
    assert(v.clip0 == 0 && v.clip1 == 240);
}

// The view row of a lock y..h in a room room_h rows tall, as WideCamera and
// Wide_ClampStageY make it: the PS1 follow, then the trim of the room.
static int lock_view(int* base, int py, int y, int h, int room_h, int snap) {
    int pin;

    *base = Wide_FollowY(*base, py, y + 4, h - 252, y, snap);
    return Wide_EdgeY(*base, 4, room_h - 252, 0, 240, 0, 0, &pin);
}

// A camera gate (src/st/e_lock_camera.h): the player stands at py on the side
// y0..h0 and crosses to y1..h1. The lock range starts at the camera row and
// slides 2 px a frame to y1..h1; after 16 frames it is there. 1 = the view
// row is `row` before, during and after the crossing.
static int gate_keeps(
    int room_h, int y0, int h0, int y1, int h1, int py, int row) {
    int base = 0, y, h, f;
    int view = lock_view(&base, py, y0, h0, room_h, 1);

    if (view != row) {
        return 0;
    }
    y = view - 4;
    h = view + 252;
    for (f = 0; f < 40; f++) {
        if (f >= 16) {
            y = y1;
            h = h1;
        } else if (f) {
            y = (y1 - y) / 2 ? y + (y1 > y ? 2 : -2) : y1;
            h = (h1 - h) / 2 ? h + (h1 > h ? 2 : -2) : h1;
        }
        if (lock_view(&base, py, y, h, room_h, 0) != row) {
            return 0;
        }
    }
    return 1;
}

// Halls and shafts in one room: a jump in a hall and a gate crossing keep the
// camera row. The gates of NO0 room 0 (src/st/no0/e_lock_camera.c), the
// player on the floor under each gate (py = floor - 25).
static void lock_rooms(void) {
    int base, py;

    assert(Wide_LockInside(0, 256, 768) && Wide_LockInside(251, 768, 768));
    assert(!Wide_LockInside(0, 768, 768) && !Wide_LockInside(0, 200, 256));
    // top hall and left shaft, x 336, floor 160
    assert(gate_keeps(768, 0, 256, 0, 507, 135, 16));
    assert(gate_keeps(768, 0, 507, 0, 256, 135, 16));
    // left shaft and middle hall, x 336, floor 416
    assert(gate_keeps(768, 0, 507, 251, 507, 391, 255));
    assert(gate_keeps(768, 251, 507, 0, 507, 391, 255));
    // middle hall and right shaft, x 1272, floor 416
    assert(gate_keeps(768, 251, 507, 251, 768, 391, 255));
    assert(gate_keeps(768, 251, 768, 251, 507, 391, 255));
    // right shaft and bottom hall, x 1280, floor 704
    assert(gate_keeps(768, 251, 768, 512, 768, 679, 512));
    assert(gate_keeps(768, 512, 768, 251, 768, 679, 512));
    // NZ1 room 9, x 448, floor 144: the whole room and its top screen
    assert(gate_keeps(512, 0, 512, 0, 256, 119, 16));
    assert(gate_keeps(512, 0, 256, 0, 512, 119, 16));
    // a jump in a hall does not move the view
    for (py = 60; py <= 183; py++) {
        base = 4;
        assert(lock_view(&base, py, 0, 256, 768, 0) == 16);
        base = 255;
        assert(lock_view(&base, py + 256, 251, 507, 768, 0) == 255);
        base = 516;
        assert(lock_view(&base, py + 512, 512, 768, 768, 0) == 512);
    }
    // a shaft follows the player between its halls
    base = 0;
    assert(lock_view(&base, 300, 0, 507, 768, 1) == 164);
    assert(lock_view(&base, 600, 251, 768, 768, 1) == 464);
}

// the slide scroll: t = 0 puts the player at his old screen x, t = n at the
// follow scroll, and a turn-around never lets him out of the view
static void slide_scroll(void) {
    enum { FB = 256, M = 85 };
    int n = Wide_SlideFrames(800), t, p, base, d, left, s, oldX;

    for (base = -50; base <= 600; base += 70) {
        for (p = base + 20; p <= base + FB + 40; p += 30) {
            for (oldX = -M; oldX <= FB + M - 1; oldX += 41) {
                d = p - oldX - base; // 5087C.c: g_PlayerX - oldX - scroll
                s = Wide_SlideScroll(base, d, Wide_SlideLeft(0, n), p, FB, M);
                assert(p - s == oldX); // inside the keep range: exact
                s = Wide_SlideScroll(base, d, Wide_SlideLeft(n, n), p, FB, M);
                assert(s == base); // the player is in the base view
            }
        }
    }
    // turn-around and dashes: the player runs back and forth, fast
    for (base = 0; base <= 400; base += 100) {
        for (d = -700; d <= 700; d += 175) {
            for (t = 0; t < n; t++) {
                left = Wide_SlideLeft(t, n);
                for (p = -1200; p <= 1800; p += 37) {
                    s = Wide_SlideScroll(base, d, left, p, FB, M);
                    assert(p - s >= -M && p - s <= FB + M - 1);
                }
            }
        }
    }
}

// Wide_SlideCan: the decision of RoomSlide_Can on plain numbers
static void slide_can(void) {
    // a room: left, top, right, bottom, tileset, objGfx, boss,
    //         fgOk, params, page, index, clut
    WideSlideRoom a = {4, 2, 4, 3, 7, 1, 0, 1, 0, 3, 5, 9};
    WideSlideRoom b = {5, 2, 6, 3, 7, 1, 0, 1, 0, 3, 5, 9};
    WideSlideRoom c;
    int side = -1;

    assert(Wide_SlideCan(&a, &b, &side) && side == 0); // a left of b
    assert(Wide_SlideCan(&b, &a, &side) && side == 1); // a right of b
    c = b; c.top = 1; // other rows
    assert(!Wide_SlideCan(&a, &c, &side));
    c = b; c.bottom = 4;
    assert(!Wide_SlideCan(&a, &c, &side));
    c = b; c.tileset = 8; // other tile set
    assert(!Wide_SlideCan(&a, &c, &side));
    c = b; c.objGfx = 2; // other sprite bank
    assert(!Wide_SlideCan(&a, &c, &side));
    c = b; c.clut = 10; // other palette
    assert(!Wide_SlideCan(&a, &c, &side));
    c = b; c.page = 4;
    assert(!Wide_SlideCan(&a, &c, &side));
    c = b; c.index = 6;
    assert(!Wide_SlideCan(&a, &c, &side));
    c = b; c.fgOk = 0; // the fg is not on the cells of the room
    assert(!Wide_SlideCan(&a, &c, &side));
    c = b; c.boss = 1;
    assert(!Wide_SlideCan(&a, &c, &side));
    c = a; c.boss = 1; // the room that was left is a boss room
    assert(!Wide_SlideCan(&c, &b, &side));
    c = b; c.tileset = 0xFF; // save, loading, redirect
    assert(!Wide_SlideCan(&a, &c, &side));
    c = a; c.tileset = 0xFF;
    assert(!Wide_SlideCan(&c, &b, &side));
    c = b; c.left = 6; c.right = 7; // a gap of one map column
    assert(!Wide_SlideCan(&a, &c, &side));
    c = b; c.left = 4; c.right = 5; // overlapping
    assert(!Wide_SlideCan(&a, &c, &side));
    // fg params: 0x20, 0x40, 0x80 of either room; the others are fine
    {
        static const int bad[] = {0x20, 0x40, 0x80};
        int i;
        for (i = 0; i < 3; i++) {
            c = b; c.params = bad[i];
            assert(!Wide_SlideCan(&a, &c, &side));
            c = a; c.params = bad[i];
            assert(!Wide_SlideCan(&c, &b, &side));
        }
        c = b; c.params = 0x1F;
        assert(Wide_SlideCan(&a, &c, &side));
    }
}

// Wide_SolidTile: the nearest tile of a column, the row above wins a tie
static void solid_tile(void) {
    // 2 columns x 5 rows, row-major. m: one tile in column 0, column 1 empty
    static const unsigned short m[10] = {5, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    // tie: column 0 is 5 . . . 9 (rows 0 and 4), column 1 empty
    static const unsigned short tie[10] = {5, 0, 0, 0, 0, 0, 0, 0, 9, 0};

    assert(Wide_SolidTile(m, 2, 5, 0, 0) == 5);
    assert(Wide_SolidTile(m, 2, 5, 0, 4) == 5); // the only tile
    assert(Wide_SolidTile(m, 2, 5, 1, 2) == 0); // an empty column
    assert(Wide_SolidTile(tie, 2, 5, 0, 2) == 5); // 2 rows each way: above wins
    assert(Wide_SolidTile(tie, 2, 5, 0, 3) == 9); // 1 row to row 4
    assert(Wide_SolidTile(tie, 2, 5, 0, 1) == 5);
    // a row out of the layer clamps to the first or the last row
    assert(Wide_SolidTile(tie, 2, 5, 0, -7) == 5);
    assert(Wide_SolidTile(tie, 2, 5, 0, 99) == 9);
    // no column, no rows
    assert(Wide_SolidTile(tie, 2, 5, -1, 0) == 0);
    assert(Wide_SolidTile(tie, 2, 5, 2, 0) == 0);
    assert(Wide_SolidTile(tie, 2, 0, 0, 0) == 0);
    assert(Wide_SolidTile(tie, 2, -3, 0, 0) == 0);
}

// the wall marks: a hole (tile 0) gets none, a frame stays in its cap
static void damage_budget(void) {
    enum { CELLS = 128 };
    int c, a, n, used = 0, marks = 0;
    WideMark m[WIDE_MARKS_MAX];

    assert(!Wide_DamageCell(0, 0, CELLS) && Wide_DamageCell(1, 0, CELLS));
    assert(Wide_DamageCell(1, CELLS - 1, CELLS));
    assert(!Wide_DamageCell(1, CELLS, CELLS));
    assert(Wide_DamageFit(0, 32, 2) == 2 && Wide_DamageFit(31, 32, 2) == 1);
    assert(Wide_DamageFit(32, 32, 2) == 0 && Wide_DamageFit(40, 32, 1) == 0);
    // a frame of nothing but marks: 128 cells, the quads stop at the cap
    for (c = 0; c < CELLS; c++) {
        n = Wide_Damage(Wide_DamageHash(c, 7, 3), m);
        marks += n;
        n = Wide_DamageFit(used, WIDE_DAMAGE_QUADS, n);
        for (a = 0; a < n; a++) {
            used++;
        }
    }
    assert(marks > WIDE_DAMAGE_QUADS); // the cap bites
    assert(used == WIDE_DAMAGE_QUADS);
}

// the dark corridor (corridor.h): exit and arrival, the darkness
static void corridor(void) {
    int v, side, d;

    for (v = 1; v <= 16; v++) {
        for (side = 0; side < 2; side++) { // a room 256 px wide
            int lim = Corridor_Exit(side, 256), step = side ? v : -v;
            int x = side ? 200 : 56, nx;

            while (side ? x < lim : x >= lim) {
                x += step;
            }
            // the low byte, then the shift
            nx = (x & 255) + Corridor_Shift(side);
            assert(nx == x + (side ? -512 : 512));
            // inside the other corridor, and no exit there
            assert(side ? nx >= -CORRIDOR_LEN && nx < 0
                        : nx >= 256 && nx < 256 + CORRIDOR_LEN);
        }
    }
    assert(Corridor_Under(0) == 0 && Corridor_Over(0, 0, 0) == 0);
    assert(Corridor_Under(128) == 255);
    assert(Corridor_Over(128, 0, 0) == 153);
    assert(Corridor_Over(128, 1, 1.0f) == 153);
    assert(Corridor_Light(0, 0) == 1 && Corridor_Light(128, 0) == 0);
    for (d = 0; d <= 256; d++) {
        // the player at the seam: both rooms show the same
        int m = 256 - d;
        int o = Corridor_Over(d, d >= 128, 1.0f);
        int e = Corridor_Over(m, m > 128, 1.0f) - o;

        assert(Corridor_Under(d) == Corridor_Under(m));
        assert(e >= -1 && e <= 1);
        // the last own frame: under and over together are Corridor_Dark
        if (d <= 128) {
            float u = Corridor_Under(d) / 255.0f;
            float c = 1 - (1 - u) * (1 - Corridor_Over(d, 0, 0) / 255.0f);

            c -= Corridor_Dark(128 - d);
            assert(c <= 2 / 255.0f && c >= -2 / 255.0f);
        }
    }
    assert(Corridor_Lat(512, 512) == 0 && Corridor_Lat(767, 512) == 0);
    assert(Corridor_Lat(500, 512) == 12 && Corridor_Lat(777, 512) == 10);
    assert(Corridor_Open(0) == 384 && Corridor_Open(128) == 0);
}

int main(void) {
    int x, y, w, h;

    // 4:3 (margin 0) keeps the original clamps
    range(0, 1024, 256, 0, 0, 256, 0, 768);
    range(0, 512, 240, 0, 4, 252, 4, 260);
    // 426x240 view in a 1024 px room: the view stops at the room edges
    range(0, 1024, 256, 85, 0, 256, 85, 683);
    // 640x360 view in a 512 px room: centred, 64 px black on each side
    range(0, 512, 256, 192, 0, 256, 128, 128);
    // 640x360 view in a 256x256 room: centred on both axes
    range(0, 256, 256, 192, 0, 256, 0, 0);
    range(0, 256, 240, 60, 4, 252, 8, 8);
    // 360 rows in a 768 px tall room
    range(0, 768, 240, 60, 4, 252, 60, 468);

    // the two fade halves of the 256x240 frame cover the 640x360 view
    x = 0, y = 0, w = 128, h = 240;
    Wide_StretchRect(&x, &y, &w, &h, 192, 60);
    assert(x == -192 && w == 320 && y == -60 && h == 360);
    x = 128, y = 0, w = 128, h = 240;
    Wide_StretchRect(&x, &y, &w, &h, 192, 60);
    assert(x == 128 && w == 320 && y == -60 && h == 360);
    // small tiles stay as they are
    x = 0, y = 0, w = 16, h = 16;
    Wide_StretchRect(&x, &y, &w, &h, 192, 60);
    assert(x == 0 && w == 16 && y == 0 && h == 16);

    // prologue stairs, 640x360 view (my 60) in the 0x500x0x200 room
    range(0, 512, 240, 60, 4, 252, 60, 212);
    // room load with the player low in the room: the view stops at the
    // room bottom and the player (y 384) stays inside the 360 rows
    y = Wide_FollowY(0, 384, 60, 212, 0, 1);
    assert(y == 212 && 384 - y < 240 + 60);
    // a scroll left below the range snaps back, the player stays in view
    assert(Wide_FollowY(300, 300, 60, 212, 0, 0) == 212);
    // a move up is still smoothed by 4 px a frame
    assert(Wide_FollowY(200, 300, 60, 212, 0, 0) == 196);
    assert(Wide_FollowY(200, 180, 60, 212, 0, 0) == 196);
    // a move down snaps
    assert(Wide_FollowY(100, 300, 60, 212, 0, 0) == 164);
    // the one-shot lock at x 640 (height 0x100) in a 426 px view
    // (mx 85): the wide window creates it at scroll 704 + 85, while the
    // player is still on the stairs (x > 880). It must wait for the PS1
    // window, scroll 704, when the player is on the top platform.
    assert(!Wide_InPsxSpawnWindow(640 - (704 + 85), 128 - 128));
    assert(Wide_InPsxSpawnWindow(640 - 704, 128 - 128));
    // the locked room is 256 rows: centred, the platform (y 160) in view
    range(0, 256, 240, 60, 4, 252, 8, 8);
    y = Wide_FollowY(100, 160, 8, 8, 0, 0);
    assert(y == 8 && 160 - y < 240 + 60);

    // Saturn band 16/16: the 426x240 view (my 0) in the 512-row garden
    // shows rows 16..496, never the empty rows
    {
        int lo, hi;
        Wide_BandRange(0, 512, 240, 0, 4, 252, 16, 16, &lo, &hi);
        assert(lo == 16 && hi == 256 && hi + 240 == 496);
        // 640x360 (my 60): the margin is kept inside the band too
        Wide_BandRange(0, 768, 240, 60, 4, 252, 16, 16, &lo, &hi);
        assert(lo - 60 == 16 && hi + 240 + 60 == 752);
        // a one-screen room (256 rows, 224 of art) is centred: rows 8..248,
        // the clip then shows only 16..240 (frame rows 8..232)
        Wide_BandRange(0, 256, 240, 0, 4, 252, 16, 16, &lo, &hi);
        assert(lo == 8 && hi == 8);
        // no band: the PS1 clamps stay
        Wide_BandRange(0, 512, 240, 0, 4, 252, 0, 0, &lo, &hi);
        assert(lo == 4 && hi == 260);
    }

    // PS1 bars only where the room ends (clip rows 20..227)
    {
        int y0, y1;
        // a one-screen room (lo == hi == 4): the PS1 bars
        y0 = 0 - 4, y1 = 256 - 4;
        Wide_PsxRows(4, 4, 4, 20, 227, &y0, &y1);
        assert(y0 == 20 && y1 == 227);
        // a 512-row room in the middle: no bars
        y0 = 0 - 130, y1 = 512 - 130;
        Wide_PsxRows(4, 260, 130, 20, 227, &y0, &y1);
        assert(y0 < 0 && y1 > 240);
        // at its top: the top bar only; 10 px down it is 10 px thinner
        y0 = 0 - 4, y1 = 512 - 4;
        Wide_PsxRows(4, 260, 4, 20, 227, &y0, &y1);
        assert(y0 == 20 && y1 > 240);
        y0 = 0 - 14;
        Wide_PsxRows(4, 260, 14, 20, 227, &y0, &y1);
        assert(y0 == 10);
        // at its bottom: the bottom bar
        y0 = 0 - 260, y1 = 512 - 260;
        Wide_PsxRows(4, 260, 260, 20, 227, &y0, &y1);
        assert(y0 < 0 && y1 == 227);
        // no bar (Saturn band): the one-screen room keeps its art rows
        y0 = 16 - 8, y1 = 240 - 8;
        Wide_PsxRows(8, 8, 8, -240, 480, &y0, &y1);
        assert(y0 == 8 && y1 == 232);
    }

    // A tall room shows the same first and last world rows as the PS1.
    assert(Wide_ClampTallY(4, 4, 260, 20, 13) == 4 + 20);
    assert(Wide_ClampTallY(260, 4, 260, 20, 13) + 239 == 260 + 226);
    // Docked at scale 5: visible rows 16..231.
    assert(Wide_ClampTallY(4, 4, 260, 4, 5) + 16 == 4 + 20);
    assert(Wide_ClampTallY(260, 4, 260, 4, 5) + 231 == 260 + 226);
    assert(Wide_ClampTallY(130, 4, 260, 20, 13) == 130);
    assert(Wide_ClampTallY(4, 4, 4, 20, 13) == 4); // one screen
    assert(Wide_ClampTallY(252, 260, 516, 0, 13) == 252); // entry slide
    assert(Wide_ClampTallY(4, 4, 260, 0, 13) == 4); // interior top limit
    assert(Wide_ClampTallY(260, 4, 260, 20, 0) == 260);
    assert(Wide_ClampTallY(4, 4, 14, 20, 13) == 10); // short range
    assert(Wide_ClampTallY(14, 4, 14, 20, 13) == 10);
    // the trim keeps the player in view: a fall into the room at row 20
    assert(Wide_TrimKeepsPlayer(24, 4, 20) == 20);
    assert(Wide_TrimKeepsPlayer(24, 4, 2) == 4); // the exit rows stay above
    assert(Wide_TrimKeepsPlayer(24, 4, 30) == 24);
    // the bar rows shown: ST0 room 0 past x 848, lo == hi == 4, a lock below
    assert(Wide_OpenBar(4, 4, 20, 0, 0, 1) == 1);
    assert(Wide_OpenBar(260, 260, 0, 13, 1, 0) == -1); // a lock above
    assert(Wide_OpenBar(4, 4, 20, 13, 0, 0) == 0); // one-screen room
    assert(Wide_OpenBar(4, 260, 20, 0, 0, 1) == 0); // the trim hides it

    // edge fill: a true mirror image, the art flipped next to the edge,
    // upright again past one room width
    {
        int f;
        assert(Wide_MirrorColumn(16, -1, &f) == 0 && f);
        assert(Wide_MirrorColumn(16, -3, &f) == 2 && f);
        assert(Wide_MirrorColumn(16, -16, &f) == 15 && f);
        assert(Wide_MirrorColumn(16, -17, &f) == 15 && !f);
        assert(Wide_MirrorColumn(16, 16, &f) == 15 && f);
        assert(Wide_MirrorColumn(16, 18, &f) == 13 && f);
        assert(Wide_MirrorColumn(16, 32, &f) == 0 && !f);
        assert(Wide_MirrorColumn(16, 5, &f) == 5 && !f);
        assert(Wide_MirrorColumn(1, -2, &f) == 0 && !f);
    }

    // stage pixel size and view on a PC window (the whole window) and
    // on the 16:9 Switch screens; 99 = max
    stage(3440, 1440, 2, 4, 860, 302, 0);
    stage(3440, 1440, 3, 4, 860, 302, 0);
    stage(3440, 1440, 5, 5, 688, 216, 0);
    stage(3440, 1440, 99, 6, 572, 158, 4);
    stage(2560, 1080, 2, 3, 852, 298, 2);
    stage(2560, 1080, 4, 4, 640, 192, 0);
    stage(2560, 1080, 99, 5, 512, 128, 0);
    stage(1920, 1080, 1, 2, 960, 352, 0);
    stage(1920, 1080, 3, 3, 640, 192, 0);
    stage(1920, 1080, 4, 4, 480, 112, 0);
    stage(1920, 1080, 99, 5, 384, 64, 0);
    stage(1280, 720, 2, 2, 640, 192, 0);
    stage(1280, 720, 99, 3, 426, 85, 1);
    stage(5120, 1440, 3, 6, 852, 298, 4);
    stage(1228, 1033, 2, 2, 614, 179, 0);
    stage(1228, 1033, 99, 4, 306, 25, 2);
    stage(2000, 607, 3, 2, 960, 352, 40); // the 960 budget: pillars
    // a 16:9 screen keeps the old range, where the rows also counted
    for (w = 256; w <= 4096; w += 16) {
        int lo, hi, old_hi, old_lo;
        h = w * 9 / 16;
        Wide_ScaleRange(w, h, 207, &lo, &hi);
        old_hi = w / 256 < h / 207 ? w / 256 : h / 207;
        old_hi = old_hi < 1 ? 1 : old_hi;
        old_lo = (w + 959) / 960 > (h + 539) / 540 ? (w + 959) / 960
                                                   : (h + 539) / 540;
        old_lo = old_lo > old_hi ? old_hi : old_lo;
        assert(lo == old_lo && hi == old_hi);
    }

    // the left stick as a D-pad: dead zone, 45 degree sectors, hysteresis
    {
        enum { L = WIDE_STICK_L, R = WIDE_STICK_R, U = WIDE_STICK_U,
               D = WIDE_STICK_D };
        int dead = 11468; // 35 %
        assert(Wide_StickDirs(0, 0, dead, 0) == 0);
        assert(Wide_StickDirs(11000, 0, dead, 0) == 0); // in the dead zone
        assert(Wide_StickDirs(32767, 0, dead, 0) == R);
        assert(Wide_StickDirs(-32767, 0, dead, 0) == L);
        assert(Wide_StickDirs(0, -32767, dead, 0) == U); // SDL: up < 0
        assert(Wide_StickDirs(0, 32767, dead, 0) == D);
        assert(Wide_StickDirs(23170, 23170, dead, 0) == (R | D)); // 45 deg
        assert(Wide_StickDirs(-23170, -23170, dead, 0) == (L | U));
        // walking right with the stick 15 deg low: no crouch
        assert(Wide_StickDirs(31650, 8481, dead, 0) == R);
        // 30 deg low: the diagonal
        assert(Wide_StickDirs(28377, 16384, dead, 0) == (R | D));
        // hysteresis: 10000 stays on only when held; 20 deg low keeps down
        assert(Wide_StickDirs(10000, 0, dead, 0) == 0);
        assert(Wide_StickDirs(10000, 0, dead, R) == R);
        assert(Wide_StickDirs(30791, 11207, dead, 0) == R);
        assert(Wide_StickDirs(30791, 11207, dead, R | D) == (R | D));
    }

    // the right stick look: proportional target, eased, back to 0
    {
        int cur = 0, i;
        assert(Wide_LookStep(0, 3000, 6553, 48) == 0); // dead zone
        for (i = 0; i < 200; i++) {
            cur = Wide_LookStep(cur, 32767, 6553, 48);
        }
        assert(cur == 48);
        for (i = 0; i < 200; i++) {
            cur = Wide_LookStep(cur, -32768, 6553, 48);
        }
        assert(cur == -48);
        cur = Wide_LookStep(-48, 0, 6553, 48);
        assert(cur > -48 && cur < 0); // eases, no jump
        for (i = 0; i < 200; i++) {
            cur = Wide_LookStep(cur, 0, 6553, 48);
        }
        assert(cur == 0);
        for (i = 0; i < 200; i++) { // half way past the dead zone: half range
            cur = Wide_LookStep(cur, 6553 + (32767 - 6553) / 2, 6553, 48);
        }
        assert(cur == 23 || cur == 24);
        assert(Wide_LookStep(0, 32767, 6553, 0) == 0); // range 0: off
        // the player stays 32..224 px from the scroll: free in the middle,
        // limited near the edges, never pushed out by the look
        assert(Wide_LookClamp(1000, 48, 1128, 32, 224) == 1048);
        assert(Wide_LookClamp(1000, -48, 1128, 32, 224) == 952);
        assert(Wide_LookClamp(1000, 48, 1062, 32, 224) == 1030);
        assert(Wide_LookClamp(1000, 48, 1020, 32, 224) == 1000);
        assert(Wide_LookClamp(1000, -48, 1200, 32, 224) == 976);
        assert(Wide_LookClamp(1000, -48, 1250, 32, 224) == 1000);
    }

    // the throne vignette: none at the PS1 edge, max at the screen edge,
    // ease-out (past half the max at the middle), rising
    assert(Wide_ThroneDark(0, 85) == 0 && Wide_ThroneDark(-5, 85) == 0);
    assert(Wide_ThroneDark(85, 85) == THRONE_VIGNETTE_DARK);
    assert(Wide_ThroneDark(200, 85) == THRONE_VIGNETTE_DARK);
    assert(Wide_ThroneDark(42, 85) > THRONE_VIGNETTE_DARK / 2);
    for (x = 1; x <= 85; x++) {
        assert(Wide_ThroneDark(x, 85) >= Wide_ThroneDark(x - 1, 85));
    }

    // room_edge strips: the hybrid joins the room (0 at the seam), the next
    // room starts black; dark after the feather, black at the strip end,
    // never lighter outward past the feather; the fade-in starts black
    assert(Wide_EdgeDark(0, 0, ROOM_EDGE_HYB_DARK, ROOM_EDGE_HYB_FEATHER) == 0);
    assert(Wide_EdgeDark(-3, 255, 191, 36) == 255);
    assert(Wide_EdgeDark(ROOM_EDGE_HYB_FEATHER, 0, ROOM_EDGE_HYB_DARK,
                         ROOM_EDGE_HYB_FEATHER) == ROOM_EDGE_HYB_DARK);
    assert(
        Wide_EdgeDark(36, 255, ROOM_EDGE_NEXT_DARK, 36) == ROOM_EDGE_NEXT_DARK);
    assert(Wide_EdgeDark(ROOM_EDGE_STRIP, 0, 153, 12) == 255);
    assert(Wide_EdgeDark(500, 0, 153, 12) == 255);
    for (x = 1; x <= ROOM_EDGE_STRIP; x++) {
        int h = Wide_EdgeDark(x, 0, ROOM_EDGE_HYB_DARK, ROOM_EDGE_HYB_FEATHER);
        int n = Wide_EdgeDark(x, 255, ROOM_EDGE_NEXT_DARK, 36);
        assert(h >= Wide_EdgeDark(
                        x - 1, 0, ROOM_EDGE_HYB_DARK, ROOM_EDGE_HYB_FEATHER));
        assert(h >= 0 && h <= 255 && n >= ROOM_EDGE_NEXT_DARK && n <= 255);
        assert(
            x <= 36 || n >= Wide_EdgeDark(x - 1, 255, ROOM_EDGE_NEXT_DARK, 36));
    }
    assert(Wide_EdgeFadeIn(100, 0) == 255 && Wide_EdgeFadeIn(100, -1) == 255);
    assert(Wide_EdgeFadeIn(100, ROOM_EDGE_FADE) == 100);
    assert(Wide_EdgeFadeIn(100, 999) == 100);
    assert(Wide_EdgeFadeIn(0, ROOM_EDGE_FADE / 2) == 128);
    // the mirror of the outer 3 columns of a 16-tile row: -1..-3 show 0..2
    // flipped, -4..-6 show 2..0 again, -7 starts over; the right side alike
    {
        static const int left[] = {0, 1, 2, 2, 1, 0, 0};
        static const int lflip[] = {1, 1, 1, 0, 0, 0, 1};
        int f;
        for (x = 0; x < 7; x++) {
            assert(Wide_EdgeColumn(16, -1 - x, 3, &f) == left[x]);
            assert(f == lflip[x]);
            assert(Wide_EdgeColumn(16, 16 + x, 3, &f) == 15 - left[x]);
            assert(f == lflip[x]);
        }
        assert(Wide_EdgeColumn(2, -5, 9, &f) == 0 && f == 1);   // n <= w
        assert(Wide_EdgeColumn(16, 16, 0, &f) == 15 && f == 1); // n >= 1
    }

    // the pause menu marquee: 30 px over (S = 90 frames, period 540)
    assert(Wide_MarqueeOff(30, 239) == 0 && Wide_MarqueeOff(30, 240) == 0);
    assert(Wide_MarqueeOff(30, 240 + 89) == 29);
    assert(Wide_MarqueeOff(30, 240 + 90) == 30);
    assert(Wide_MarqueeOff(30, 240 + 90 + 179) == 30);
    assert(Wide_MarqueeOff(30, 240 + 90 + 180) == 30);
    assert(Wide_MarqueeOff(30, 240 + 90 + 183) == 29);
    assert(Wide_MarqueeOff(30, 240 + 180 + 180) == 0);
    assert(Wide_MarqueeOff(30, 240 + 540) == 0);
    assert(Wide_MarqueeOff(30, 240 + 540 + 45) == 15);
    assert(Wide_MarqueeOff(0, 1000) == 0);

    // the room slide
    {
        int ms, t, n, left, prev;

        assert(Wide_SlideFrames(800) == 48);
        assert(Wide_SlideFrames(0) == 18 && Wide_SlideFrames(9999) == 90);
        for (ms = ROOM_SLIDE_MS_MIN; ms <= ROOM_SLIDE_MS_MAX; ms += 100) {
            n = Wide_SlideFrames(ms);
            prev = 256;
            assert(Wide_SlideLeft(-1, n) == 256 && Wide_SlideLeft(0, n) == 256);
            for (t = 1; t <= n + 2; t++) { // never back, 0 from the end on
                left = Wide_SlideLeft(t, n);
                assert(left >= 0 && left <= prev);
                assert(t < n || left == 0); // 0 from the end on (it may
                                            // round to 0 a frame or two sooner)
                prev = left;
            }
            // fast at the start: half of the way in the first quarter or so
            assert(Wide_SlideLeft(n / 4 + 1, n) <= 128);
        }
        assert(Wide_SlideLeft(5, 0) == 0);
        // the start offset is whole at the start, gone at the end, each sign
        assert(Wide_SlideOffset(-426, 256) == -426);
        assert(Wide_SlideOffset(426, 256) == 426);
        assert(Wide_SlideOffset(-426, 0) == 0);
        // the player stays on a screen 256 + 2 * 85 wide: x -85..340
        assert(Wide_SlideKeep(0, 100, 256, 85) == 0);
        assert(Wide_SlideKeep(0, 400, 256, 85) == 400 - 340);
        assert(Wide_SlideKeep(0, -100, 256, 85) == -100 + 85);
        // the same map rows only
        assert(Wide_SlideRows(3, 3, 3, 3) && Wide_SlideRows(2, 4, 2, 4));
        assert(!Wide_SlideRows(3, 3, 2, 3) && !Wide_SlideRows(2, 3, 3, 3));
        // the darkening comes in: none at the start, all of it at the end
        assert(Wide_SlideDark(255, 256) == 0 && Wide_SlideDark(255, 0) == 255);
        assert(Wide_SlideDark(200, 128) == 100);
        slide_scroll();
        slide_can();
        solid_tile();
        damage_budget();
    }

    width_generation();
    view_rule();
    edge_rows();
    lock_rooms();
    edge_fill();
    room_fill();
    corridor();
    puts("wide_test ok");
    return 0;
}
