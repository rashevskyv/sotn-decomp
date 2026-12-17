// SPDX-License-Identifier: AGPL-3.0-or-later
// Offline test of src/pc/map_hints.h.
#define _POSIX_C_SOURCE 200809L
#include <unistd.h>
#undef NDEBUG
#include "map_hints.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static MapHint Pin(int inv, int cx, int cy) {
    MapHint h;
    memset(&h, 0, sizeof(h));
    h.inverted = inv;
    h.cx = cx;
    h.cy = cy;
    h.px = 100;
    h.py = 200;
    h.stage = 3;
    h.room = 7;
    h.kind = 2;
    h.w = 320;
    h.h = 240;
    h.aspect_w = 4;
    h.aspect_h = 3;
    h.game_time = 123456789012LL;
    h.wall_time = 1765800000LL;
    return h;
}

static void TestKeyAndLines(void) {
    static const unsigned char name[8] = {0x80, 0x01, 0xAB, 0xff, 0, 0x10, 0x7f, 0x33};
    char key[64], line[256];
    MapHint a = Pin(1, 63, 0), b;
    MapHintSet s;

    assert(MapHints_FolderKey(key, sizeof(key), "alucard", name));
    assert(strcmp(key, "alucard_8001abff00107f33") == 0);
    assert(!MapHints_FolderKey(key, 8 + 16, "alucard", name)); // no room for the NUL
    assert(MapHints_FolderKey(key, 8 + 17, "alucard", name));

    a.id = 9;
    assert(MapHints_FormatLine(line, sizeof(line), &a) > 0);
    assert(MapHints_ParseLine(line, &b));
    {
        char again[256];
        MapHints_FormatLine(again, sizeof(again), &b);
        assert(strcmp(line, again) == 0 && b.id == 9 && b.game_time == a.game_time);
    }
    strcat(line, "\n"); // a line end is fine
    assert(MapHints_ParseLine(line, &b));

    // six kinds of bad line
    {
        char good[256], bad[256];
        MapHint keep = Pin(0, 1, 1);
        MapHints_FormatLine(good, sizeof(good), &keep);
        assert(MapHints_ParseLine(good, &keep));
        const char* bads[] = {
            "pin 1 0 5 5 10 10 1 1 1 320 240 4 3 100", // missing field
            "pin 1 0 64 5 10 10 1 1 1 320 240 4 3 100 200", // cell out of range
            "pin 1 0 5 -1 10 10 1 1 1 320 240 4 3 100 200",
            "pin 1 0 5 5 10 10 1 1 4 320 240 4 3 100 200", // kind out of range
            "pin 1 0 5 5 10 10 1 1 1 433 240 4 3 100 200", // size too wide
            "pin 1 0 5 5 10 10 1 1 1 320 0 4 3 100 200", // size too small
            "pin 1 0 5 5 10 10 1 1 1 320 241 4 3 100 200", // size too high
            "pin 1 0 5 5 10 10 1 1 1 abc 240 4 3 100 200", // not a number
            "pin 1 0 5 5 10 10 1 1 1 320 240 4 3 100 200 9", // extra field
            "dot 1 0 5 5 10 10 1 1 1 320 240 4 3 100 200", // wrong tag
            "",
        };
        for (unsigned i = 0; i < sizeof(bads) / sizeof(*bads); i++) {
            MapHint t = keep;
            snprintf(bad, sizeof(bad), "%s", bads[i]);
            assert(!MapHints_ParseLine(bad, &t));
            assert(memcmp(&t, &keep, sizeof(t)) == 0); // not changed
        }
        assert(MapHints_ParseLine("pin 1 0 5 5 10 10 1 1 1 432 240 4 3 100 200", &b));
        assert(MapHints_ParseLine("pin 1 0 0 63 0 255 1 1 0 1 1 1 1 0 0", &b));
    }

    // a file: header, good lines, bad lines in the middle
    {
        const char* text = MAP_HINTS_HEADER "\n"
            "pin 4 0 5 5 10 10 1 1 1 320 240 4 3 1 2\n"
            "pin 5 0 99 5 10 10 1 1 1 320 240 4 3 1 2\n"
            "junk\n"
            "pin 7 1 6 6 10 10 1 1 3 320 240 16 9 1 2\n";
        assert(MapHints_Load(&s, text) == 2);
        assert(s.count == 2 && s.next_id == 8);
        assert(MapHints_Load(&s, "SOTNHINTS 2\npin 4 0 5 5 10 10 1 1 1 320 240 4 3 1 2\n") == -1);
        assert(MapHints_Load(&s, "pin 4 0 5 5 10 10 1 1 1 320 240 4 3 1 2\n") == -1);
        assert(MapHints_Load(&s, MAP_HINTS_HEADER) == 0);
    }
}

static void TestLimitAndIds(void) {
    MapHintSet s;
    MapHint h = Pin(0, 1, 1);
    int i, id;

    memset(&s, 0, sizeof(s));
    for (i = 0; i < MAP_HINTS_MAX; i++) {
        assert(MapHints_Add(&s, &h) == i);
    }
    assert(MapHints_Add(&s, &h) == -1 && s.count == MAP_HINTS_MAX);
    assert(!MapHints_Remove(&s, 999));
    assert(MapHints_Remove(&s, 5) && s.count == MAP_HINTS_MAX - 1);
    assert(MapHints_Remove(&s, MAP_HINTS_MAX - 1)); // the last one
    id = MapHints_Add(&s, &h);
    assert(id == MAP_HINTS_MAX); // not 5, not 47: ids are never reused
    for (i = 0; i < s.count; i++) {
        assert(s.hint[i].id != 5 && s.hint[i].id != MAP_HINTS_MAX - 1);
    }
    assert(MapHints_Add(&s, &h) == MAP_HINTS_MAX + 1);
}

static void TestIndex(void) {
    MapHintSet s;
    MapHint h = Pin(0, 3, 4);
    char name[11];
    const char* file = MAP_HINTS_HEADER "\r\nnext 42\r\n"
        "pin 4 0 5 5 10 10 1 1 1 320 240 4 3 1 2\n"
        "pin 4 0 6 6 10 10 1 1 1 320 240 4 3 1 2\n"
        "pin 1000000 0 5 5 10 10 1 1 1 320 240 4 3 1 2\n"
        "pin 4294967298 0 5 5 10 10 1 1 1 320 240 4 3 1 2\n"
        "pin 1 0 5 5 10 10 1 1 1 320 240 4097 3 1 2\n"
        "pin 2 0 5 5 10 10 1 1 1 320 240 4 4097 1 2\n"
        "pin 3 0 5 5 10 10 1\n1 1 320 240 4 3 1 2\n";
    assert(MapHints_Load(&s, file) == 1 && s.hint[0].cx == 5);
    assert(MapHints_Remove(&s, 4));
    assert(MapHints_Add(&s, &h) == 42);
    assert(MapHints_PicName(name, sizeof(name), 42));
    assert(!strcmp(name, "000042.png"));
    assert(!MapHints_PicName(name, 10, 42));
    assert(MapHints_Load(&s, MAP_HINTS_HEADER "\nnext 1000001\n") == 0);
    assert(s.next_id == 0);
    assert(MapHints_Load(&s, MAP_HINTS_HEADER "\nnext 1\n"
        "pin 999998 0 5 5 10 10 1 1 1 320 240 4096 3 1 2\n") == 1);
    assert(MapHints_Add(&s, &h) == MAP_HINTS_ID_MAX);
    assert(MapHints_Add(&s, &h) == -1);
}

static void TestFiles(void) {
    char dir[] = "/tmp/map_hints_XXXXXX", path[128], tmp[128];
    MapHintSet s = {0}, loaded;
    MapHint h = Pin(1, 6, 9);
    assert(mkdtemp(dir));
    snprintf(path, sizeof(path), "%s/index.txt", dir);
    snprintf(tmp, sizeof(tmp), "%s/index.tmp", dir);
    assert(MapHints_ReadFile(&loaded, path) == 1 && loaded.count == 0);
    assert(MapHints_Add(&s, &h) == 0);
    assert(MapHints_Add(&s, &h) == 1);
    assert(MapHints_Remove(&s, 1));
    assert(MapHints_WriteFile(&s, dir));
    assert(access(tmp, F_OK) != 0);
    assert(!MapHints_WriteFile(&s, tmp));
    assert(MapHints_ReadFile(&loaded, path) == 1 && loaded.count == 1);
    char a[256], b[256];
    MapHints_FormatLine(a, sizeof(a), &s.hint[0]);
    MapHints_FormatLine(b, sizeof(b), &loaded.hint[0]);
    h.cx = 7;
    assert(!strcmp(a, b) && MapHints_Add(&loaded, &h) == 2);
    assert(MapHints_WriteFile(&loaded, dir));
    assert(MapHints_ReadFile(&s, path) == 1 && s.count == 2 && s.next_id == 3);
    FILE* f = fopen(path, "wb");
    assert(f && fputs("SOTNHINTS 2\n", f) >= 0 && !fclose(f));
    assert(MapHints_ReadFile(&s, path) == 0 && !s.count);
    assert(!remove(path) && !rmdir(dir));
}

// every cell of both castles visited
static unsigned char seen[0x800];

static void TestExplored(void) {
    static unsigned char map[0x800];
    MapHintSet s = {0};
    MapHint h = {.cx = 6, .cy = 3};
    int a = MapHints_Add(&s, &h);
    h.inverted = 1;
    int b = MapHints_Add(&s, &h);
    assert(MapHints_Next(&s, -1, 1, 0, map) == -1);
    assert(MapHints_Next(&s, a, 1, 0, map) == -1);
    // the bits of func_800F2014; the other one (a bought map) does not count
    int idx = (6 >> 2) + 3 * 16, bit = 1 << ((3 - (6 & 3)) * 2);
    map[idx] = bit << 1;
    assert(!MapHints_Shown(&s.hint[0], 0, map));
    map[idx] = bit;
    assert(MapHints_Next(&s, -1, 1, 0, map) == a);
    assert(MapHints_Next(&s, -1, 1, 1, map) == -1);
    map[idx + 0x400] = bit;
    assert(MapHints_Next(&s, -1, 1, 1, map) == b);
    assert(s.count == 2);
}

static void TestPlaythrough(void) {
    static const unsigned char name[8] = "alucard ", none[8];
    static const unsigned char one[8] = {1}, two[8] = {2};
    char old[64], a[64], b[64];
    assert(MapHints_Folder(old, sizeof(old), "p0", name, none));
    assert(MapHints_Folder(a, sizeof(a), "p0", name, one));
    assert(MapHints_Folder(b, sizeof(b), "p0", name, two));
    assert(!strncmp(old, "hints/p0_", 9) && !strncmp(a, "hints/id_01", 11));
    assert(strcmp(a, b));
    assert(!MapHints_Folder(a, 8, "p0", name, one));

    // carried over, in a temporary folder
    char dir[] = "/tmp/map_hints_XXXXXX";
    assert(mkdtemp(dir) && !chdir(dir));
    MapHintSet s = {0}, r;
    MapHint h = {.w = 1, .h = 1, .aspect_w = 4, .aspect_h = 3};
    MapHints_Add(&s, &h);
    FILE* f = fopen("000000.png", "wb");
    assert(f && fputs("picture", f) >= 0 && !fclose(f));
    assert(MapHints_CopyFile("000000.png", "copy.png"));
    assert(MapHints_CopyFile("000000.png", "copy.png")); // there already
    assert(MapHints_CopyFile("none.png", "other.png"));  // no picture
    assert(MapHints_CopyFolder(&s, ".", "."));
    assert(MapHints_ReadFile(&r, "index.txt") == 1 && r.count == 1);
    char text[16] = {0};
    f = fopen("copy.png", "rb");
    assert(f && fread(text, 1, sizeof(text) - 1, f) == 7 && !fclose(f));
    assert(!strcmp(text, "picture"));
    assert(!remove("000000.png") && !remove("copy.png") && !remove("index.txt"));
    assert(!chdir("/tmp") && !rmdir(dir));
}

static void TestNext(void) {
    MapHintSet s;
    MapHint h;
    int a, b, c, d, x, y;

    memset(&s, 0, sizeof(s));
    h = Pin(0, 9, 2); a = MapHints_Add(&s, &h); // 0
    h = Pin(0, 3, 5); b = MapHints_Add(&s, &h); // 1
    h = Pin(1, 1, 1); x = MapHints_Add(&s, &h); // other castle
    h = Pin(0, 3, 2); c = MapHints_Add(&s, &h); // 3: (3,2)
    h = Pin(0, 3, 2); d = MapHints_Add(&s, &h); // 4: same cell, later id
    h = Pin(1, 8, 8); y = MapHints_Add(&s, &h);
    // normal order by cy, cx, id: c(3,2) d(3,2) a(9,2) b(3,5)
    assert(MapHints_Next(&s, c, 1, 0, seen) == d);
    assert(MapHints_Next(&s, d, 1, 0, seen) == a);
    assert(MapHints_Next(&s, a, 1, 0, seen) == b);
    assert(MapHints_Next(&s, b, 1, 0, seen) == c); // wraps
    assert(MapHints_Next(&s, c, -1, 0, seen) == b); // wraps back
    assert(MapHints_Next(&s, a, -1, 0, seen) == d);
    // unknown current, and a current from the other castle
    assert(MapHints_Next(&s, 77, 1, 0, seen) == c);
    assert(MapHints_Next(&s, 77, -1, 0, seen) == b);
    assert(MapHints_Next(&s, x, 1, 0, seen) == c);
    // inverted castle only has x(1,1) y(8,8)
    assert(MapHints_Next(&s, x, 1, 1, seen) == y);
    assert(MapHints_Next(&s, y, 1, 1, seen) == x);
    assert(MapHints_Next(&s, x, -1, 1, seen) == y);
    assert(MapHints_Next(&s, a, 1, 1, seen) == x);
    // a single pin returns itself, an empty castle returns -1
    MapHints_Remove(&s, y);
    assert(MapHints_Next(&s, x, 1, 1, seen) == x && MapHints_Next(&s, x, -1, 1, seen) == x);
    MapHints_Remove(&s, x);
    assert(MapHints_Next(&s, -1, 1, 1, seen) == -1);
}

static void TestPinRect(void) {
    FullMapView v;
    MapHint h;
    int x, y, size, scale, inv;

    for (inv = 0; inv < 2; inv++) {
        for (scale = 1; scale <= 3; scale++) {
            FullMap_Reset(&v, inv);
            v.scale = scale;
            h = Pin(inv, 10, 10);
            assert(MapHints_PinRect(&v, &h, &x, &y, &size));
            assert(size == 5 * scale);
            // centred on the room point
            assert(x + size / 2 == FullMap_Point(&v, FullMap_RoomX(10, inv), 0));
            assert(y + size / 2 == FullMap_Point(&v, FullMap_RoomY(10, inv), 1));
            // a pan moves the pin one-to-one
            v.x = -2; v.y = 3;
            assert(MapHints_PinRect(&v, &h, &x, &y, &size));
            assert(x + size / 2 == (FullMap_RoomX(10, inv) - 2) * scale);
            assert(y + size / 2 == (FullMap_RoomY(10, inv) + 3) * scale);
            // the other castle is never shown
            h.inverted = !inv;
            assert(!MapHints_PinRect(&v, &h, &x, &y, &size));
            // off the right or bottom edge, or off the left or top edge
            v.x = v.y = 0;
            h = Pin(inv, 63, 10);
            assert(!MapHints_PinRect(&v, &h, &x, &y, &size));
            h = Pin(inv, 10, 63);
            assert(!MapHints_PinRect(&v, &h, &x, &y, &size));
            h = Pin(inv, 0, 0);
            assert(!MapHints_PinRect(&v, &h, &x, &y, &size));
            // a pin that hangs half over the edge still counts as out
            h = Pin(inv, 10, 10);
            v.x = FULL_MAP_W / scale; // far to the right
            assert(!MapHints_PinRect(&v, &h, &x, &y, &size));
        }
    }
    // exact edges at scale 1, normal: room x = 4c+2, rect x = 4c, right 4c+5
    FullMap_Reset(&v, 0);
    h = Pin(0, 63, 10); // x=254: 252..257 > 255
    assert(!MapHints_PinRect(&v, &h, &x, &y, &size));
    h = Pin(0, 62, 10); // x=250: 248..253 <= 255
    assert(MapHints_PinRect(&v, &h, &x, &y, &size) && x == 248 && size == 5);
    h = Pin(0, 0, 10); // x=2: rect 0 < inset 1
    assert(!MapHints_PinRect(&v, &h, &x, &y, &size));
    h = Pin(0, 1, 10); // x=6: rect 4
    assert(MapHints_PinRect(&v, &h, &x, &y, &size) && x == 4);
}

static unsigned char g_frame[1280 * 960 * 3];
static unsigned char g_out[MAP_HINTS_PIC_W * MAP_HINTS_PIC_H * 4];

static void TestShrink(void) {
    int w = 1280, h = 960, ow, oh, x, y, i;

    // 4x4 blocks: the top two rows are (10,20,30), the bottom two (30,60,90)
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            unsigned char* p = g_frame + (y * w + x) * 3;
            int top = (y & 3) < 2;
            p[0] = top ? 10 : 30;
            p[1] = top ? 20 : 60;
            p[2] = top ? 30 : 90;
        }
    }
    assert(MapHints_Shrink(g_frame, w, h, g_out, &ow, &oh));
    assert(ow == 320 && oh == 240);
    for (i = 0; i < ow * oh; i++) {
        assert(g_out[i * 4] == 20 && g_out[i * 4 + 1] == 40 &&
               g_out[i * 4 + 2] == 60 && g_out[i * 4 + 3] == 255);
    }
    // top row first: the first pixel only sees the first block
    for (y = 0; y < 4; y++) {
        for (x = 0; x < 4; x++) {
            g_frame[(y * w + x) * 3] = 200;
        }
    }
    assert(MapHints_Shrink(g_frame, w, h, g_out, &ow, &oh));
    assert(g_out[0] == 200 && g_out[4] == 20 && g_out[ow * 4] == 20);
    // a frame as high as the cap is kept as it is
    assert(MapHints_Shrink(g_frame, 320, 240, g_out, &ow, &oh) && ow == 320 && oh == 240);
    // too wide: the factor goes up
    assert(MapHints_Shrink(g_frame, 1280, 240, g_out, &ow, &oh) && ow == 426 && oh == 80);
    // too high for the rounding: never more than 240 rows
    assert(MapHints_Shrink(g_frame, 640, 479, g_out, &ow, &oh) && oh <= 240 && ow <= 432);
    assert(!MapHints_Shrink(g_frame, 0, 0, g_out, &ow, &oh));
}

static void CheckLayout(int vx0, int vy0, int vx1, int vy1, int lh, int aw, int ah,
                        int ex, int ey, int ew, int eh) {
    int r[4], cap, bar;

    assert(MapHints_ViewerLayout(vx0, vy0, vx1, vy1, lh, aw, ah, r, &cap, &bar));
    assert(r[0] == ex && r[1] == ey && r[2] == ew && r[3] == eh);
    assert(r[2] * ah == r[3] * aw); // aspect kept
    assert(r[0] >= vx0 && r[0] + r[2] <= vx1); // inside the view
    assert(r[1] >= vy0 && r[1] + r[3] <= cap); // above the caption
    assert(cap + lh <= bar && bar + lh <= vy1); // caption, then bar, inside
    assert(r[0] - vx0 == vx1 - (r[0] + r[2]) || r[0] - vx0 + 1 == vx1 - (r[0] + r[2]));
}

static void TestLayout(void) {
    int r[4], cap, bar, lh, vw, a;
    static const int views[][2] = {{256, 240}, {426, 240}, {320, 240}, {64, 60}};
    static const int asp[][2] = {{4, 3}, {16, 9}, {3, 2}};

    CheckLayout(0, 0, 256, 240, 8, 4, 3, 0, 16, 256, 192);
    CheckLayout(0, 0, 256, 240, 8, 16, 9, 0, 40, 256, 144);
    CheckLayout(0, 0, 426, 240, 8, 4, 3, 65, 1, 296, 222);
    CheckLayout(0, 0, 426, 240, 8, 16, 9, 21, 4, 384, 216);
    CheckLayout(0, 0, 1280, 726, 12, 320, 240, 172, 0, 936, 702);
    CheckLayout(0, 0, 1280, 726, 12, 4, 3, 172, 0, 936, 702);
    for (int w = 400; w <= 800; w += 400) {
        assert(MapHints_ViewerLayout(0, 0, w, 324, 12, 1279, 719, r, &cap, &bar));
        assert(r[2] <= w && r[3] <= cap && cap == 300);
        assert(r[0] == (w - r[2]) / 2 && r[1] == (cap - r[3]) / 2);
        assert(w == 400 ? r[2] == w : r[3] == cap);
        assert(abs(r[2] * 719 - r[3] * 1279) < (w == 400 ? 1279 : 719));
    }
    // sweep: nothing leaves any view
    for (vw = 0; vw < 4; vw++) {
        for (a = 0; a < 3; a++) {
            for (lh = 6; lh <= 16; lh += 5) {
                int ok = MapHints_ViewerLayout(10, 20, 10 + views[vw][0], 20 + views[vw][1],
                                               lh, asp[a][0], asp[a][1], r, &cap, &bar);
                assert(ok);
                assert(r[0] >= 10 && r[0] + r[2] <= 10 + views[vw][0]);
                assert(r[1] >= 20 && r[1] + r[3] <= cap);
                assert(cap + lh <= bar && bar + lh <= 20 + views[vw][1]);
            }
        }
    }
    // a view with no room for a picture
    assert(!MapHints_ViewerLayout(0, 0, 100, 16, 8, 4, 3, r, &cap, &bar));
    assert(!MapHints_ViewerLayout(0, 0, 100, 100, 8, 0, 3, r, &cap, &bar));
}

static void TestFit(void) {
    int w, h;
    assert(MapHints_FitPicture(1280, 720, &w, &h) && w == 427 && h == 240);
    assert(MapHints_FitPicture(960, 720, &w, &h) && w == 320 && h == 240);
    assert(MapHints_FitPicture(2560, 1080, &w, &h) && w == 432 && h == 182);
    assert(MapHints_FitPicture(320, 200, &w, &h) && w == 320 && h == 200);
    assert(!MapHints_FitPicture(0, 720, &w, &h));
}

static void TestPreview(void) {
    int r[4];
    // 4:3 view: a third of the width decides
    assert(MapHints_PreviewRect(0, 20, 256, 226, 4, 3, r));
    assert(r[0] == 2 && r[1] == 22 && r[2] == 85 && r[3] == 63);
    // wide view and picture: still the width
    assert(MapHints_PreviewRect(-53, 20, 309, 226, 16, 9, r));
    assert(r[0] == -51 && r[2] == 120 && r[3] == 67);
    // 4:3 picture in the wide view: a third of the height decides
    assert(MapHints_PreviewRect(-53, 20, 309, 226, 4, 3, r));
    assert(r[2] == 90 && r[3] == 68);
    assert(!MapHints_PreviewRect(0, 0, 2, 2, 4, 3, r));
}

// The D-pad jump shared by the warp map and the hints.
static void TestJump(void) {
    // the warp rooms of the normal castle (port_menu.c warp_cell_n)
    static const short warp[][2] = {{0x0F, 0x26}, {0x23, 0x2C}, {0x3B, 0x11},
                                    {0x28, 0x0C}, {0x25, 0x15}, {0x02, 0x2D}};
    assert(FullMap_Jump(warp, 6, 0x0F, 0x26, 1, 0) == 1);   // right
    assert(FullMap_Jump(warp, 6, 0x0F, 0x26, -1, 0) == 5);  // left
    assert(FullMap_Jump(warp, 6, 0x25, 0x15, 0, -1) == 3);  // up
    assert(FullMap_Jump(warp, 6, 0x25, 0x15, 0, 1) == 1);   // down
    assert(FullMap_Jump(warp, 6, 0x02, 0x2D, -1, 0) == -1); // stays
    // the main axis first, though the other one is nearer
    static const short two[][2] = {{11, 15}, {20, 10}};
    assert(FullMap_Jump(two, 2, 10, 10, 1, 0) == 1);
    assert(FullMap_Jump(two, 1, 10, 10, 1, 0) == 0); // else any on that side
    assert(FullMap_Jump(two, 0, 10, 10, 1, 0) == -1);
    // the own cell is on no side; equal cells: the first
    static const short same[][2] = {{5, 5}, {7, 5}, {7, 5}};
    assert(FullMap_Jump(same, 3, 5, 5, 1, 0) == 1);
    assert(FullMap_Jump(same, 1, 5, 5, 1, 0) == -1);

    FullMapArrows a = {0};
    assert(!FullMap_Arrows(&a, 4) && !FullMap_Arrows(&a, 4)); // held at open
    assert(!FullMap_Arrows(&a, 0));
    assert(FullMap_Arrows(&a, 4) == 4);
    for (int i = 1; i <= 40; i++) {
        unsigned want = i == 24 || i == 32 || i == 40 ? 4u : 0u;
        assert(FullMap_Arrows(&a, 4) == want);
    }
}

static void TestOnePerCell(void) {
    MapHintSet s = {0}, l;
    char text[1024] = MAP_HINTS_HEADER "\nnext 9\n", line[256];
    MapHint a = Pin(0, 5, 6), b = Pin(1, 5, 6), c = Pin(0, 5, 6);
    int ids[3] = {1, 2, 3};
    MapHint* h[3] = {&a, &b, &c};
    for (int i = 0; i < 3; i++) {
        h[i]->id = ids[i];
        MapHints_FormatLine(line, sizeof(line), h[i]);
        strcat(text, line);
        strcat(text, "\n");
    }
    assert(MapHints_Load(&l, text) == 2 && l.hint[0].id == 2 && l.hint[1].id == 3);
    assert(MapHints_SameCell(&a, &c) && !MapHints_SameCell(&a, &b));
    MapHints_Add(&s, &a);
    MapHints_Add(&s, &c);
    MapHints_Add(&s, &b);
    assert(MapHints_RemoveCell(&s, &a, -1) == 2 && s.count == 1 && s.hint[0].inverted);
}

int main(void) {
    TestOnePerCell();
    TestJump();
    TestFit();
    TestPreview();
    TestKeyAndLines();
    TestLimitAndIds();
    TestIndex();
    TestFiles();
    memset(seen, 0x55, sizeof(seen));
    TestNext();
    TestExplored();
    TestPlaythrough();
    TestPinRect();
    TestShrink();
    TestLayout();
    printf("map_hints: ok\n");
    return 0;
}
