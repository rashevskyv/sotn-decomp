// SPDX-License-Identifier: AGPL-3.0-or-later
// The light of the stained-glass windows (glass_light.h), after beamPicture(),
// shadePicture() and drawRays() of the mock-up. The game half makes the bytes
// of the three pictures from the tile VRAM and the palettes; the GL half
// uploads them and draws the light in one pass (the hall: two). One room at a
// time: the old light goes out before the new pictures are made.
#include <game.h>
#include <stdio.h>
#include <string.h>
#include "room_light.h" // before windows.h of glad
#ifdef _WIN32
#include <glad/glad.h> // its windows.h defines "near" and "far"
#else
#include <GLES3/gl3.h>
#endif
#include "castle_view.h"
#include "glass_light.h"
#include "glass_light_glsl.h"

extern int g_Dithering; // sotn.ini, ini_keys.c

extern s32 g_SlideSide;           // 4CE2C.c: -1 none, else a room slide runs
extern u16 g_TileVram[512 * 512]; // sim_pc.c: VRAM x 512..1023, y 0..511

#define EDGE 1.25f // the beam picture is wider than the beam, to be blurred
#define SMEAR .25f // how much of the glass one place of the beam mixes
#define FADE 16    // frames a light comes and goes
#define SEEN 6     // windows of one frame at most
#define WINS GLASS_WINS
#define BEAM_W 128 // across the beam
#define BEAM_H 64  // along it
#define ROWS 24    // of the shade picture in one frame
enum { GLASS_W = 64, GLASS_H = 160 };               // the largest glass
enum { ROOM_TILES = 128 * 112, SHADE = 256 * 224 }; // of the 8 x 7 stairs
enum { UNIT_NOISE = 10, UNIT_PANE = 13, UNIT_BEAM, UNIT_SHADE };
enum { OUT_LIT, OUT_AIR, OUT_SKY, OUTS };
#define ROUGH(v) (((v) + 3) / 4) // the air of the hall: each 4th px

typedef struct {
    u8 left, top, w, h; // map cell and cells, upright castle
    u8 kind, n;         // TUNE_ROSE.., windows
    short win[WINS][2]; // room px, top left
} Room;

static const Room s_Rooms[] = {
    {16, 19, 1, 1, TUNE_ROSE, 1, {{96, 80}}},
    {16, 21, 1, 1, TUNE_ROSE, 1, {{80, 48}}},
    {10, 20, 1, 3, TUNE_ROSE, 1, {{96, 224}}},
    {13, 21, 1, 1, TUNE_ROSE, 1, {{96, 80}}},
    {2,
     21,
     8,
     7,
     TUNE_GLASS,
     7,
     {{352, 1592},
      {496, 1560},
      {752, 1304},
      {1008, 1048},
      {1264, 792},
      {1520, 536},
      {1776, 280}}},
    // the panes are in perspective: only for "is it near the view"
    {11, 21, 2, 2, TUNE_HALL, 1, {{330, 180}}},
};
// of a window, by kind - TUNE_ROSE
static const short s_WinSize[][2] = {{64, 64}, {64, 160}, {140, 160}};

typedef struct {
    int n, gen;
    bool hall;
    int ox, oy; // the room's corner from that of the room on screen
    float size[2], eye[2], slant[2], half[2], fog, time, gain, dust;
    float win[SEEN][4], wink[SEEN][2];
} Frame;

// the room whose light shows
static struct {
    const Room* room; // NULL: none
    bool inv;
    int ox, oy, fade; // 0..FADE
    short num[5];     // its kind's numbers, kept while it goes out
    short power;
} s_Show;
static struct {
    const Room* room;
    bool inv, cut;
} s_Next;
static bool s_Pending; // s_Next waits for the old light to go out
static int s_WasLeft, s_WasTop;
static u8 s_Stone[ROOM_TILES], s_NextStone[ROOM_TILES];
static u32 s_FillAt, s_ReadAt; // g_Timer then
static bool s_Hall;            // our light of the hall is on the screen
static int s_Reads;            // of the glass picture of this room
static int s_Step;             // the first pictures of a room; 3: all made
static int s_Gen;              // counts the rooms shown
static Frame s_Frame[2];       // one for each frame buffer

// the bytes of the pictures; new: not on the GPU yet
static u8 s_GlassPx[GLASS_W * GLASS_H * 4], s_BeamPx[BEAM_W * BEAM_H * 4];
static u8 s_ShadePx[SHADE];
static int s_GlassW, s_GlassH, s_ShadeW, s_ShadeH;
static bool s_NewGlass, s_NewBeam, s_NewShade;
static float s_Half[2];      // of the glass across and along the beam, px
static float s_BeamSlant[2]; // of s_BeamPx; 0, 0: none
static float s_ShadeKey[3];  // slant and length of s_ShadePx; 0: none

static int s_Gl; // 0: not made yet, 1: made, -1: it failed
static GLuint s_Program, s_Vao, s_Fbo, s_Out[OUTS];
static GLuint s_PaneTex, s_BeamTex, s_ShadeTex, s_NoiseTex;
static GLuint s_RoughFbo, s_RoughTex; // the air of the hall
static int s_W, s_H;                  // of s_Out
static int s_UpGen;                   // the room whose pictures are on the GPU
static struct {
    GLint org, size, slant, half, eye, fog, time, gain, dust, wins, hall, win,
        wink;
} s_At;

// --- the game ---

static float Clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

// the row of the room on screen, or NULL; inv: the inverted castle
static const Room* Find(bool* inv) {
    *inv = g_StageId == STAGE_RDAI;
    if (g_StageId != STAGE_DAI && !*inv) {
        return NULL;
    }
    const int w = g_Tilemap.hSize, h = g_Tilemap.vSize;
    int left = g_Tilemap.left & 63, top = g_Tilemap.top & 63;
    if (*inv) { // the same room turned by 180 degrees
        left = 63 - (left + w - 1);
        top = 63 - (top + h - 1);
    }
    for (int i = 0; i < LEN(s_Rooms); i++) {
        const Room* r = &s_Rooms[i];

        if (r->left == left && r->top == top && r->w == w && r->h == h) {
            return r;
        }
    }
    return NULL;
}

// window i of a room as it stands: x, y, w, h in room px
static void Window(const Room* r, bool inv, int i, int out[4]) {
    out[2] = s_WinSize[r->kind - TUNE_ROSE][0];
    out[3] = s_WinSize[r->kind - TUNE_ROSE][1];
    out[0] = inv ? r->w * 256 - r->win[i][0] - out[2] : r->win[i][0];
    out[1] = inv ? r->h * 256 - r->win[i][1] - out[3] : r->win[i][1];
}

int GlassLight_Panes(float (*pane)[3]) {
    const Room* r = s_Show.room;
    int n = 0;

    for (; r && s_Show.fade && s_Show.num[0] && n < r->n; n++) {
        int w[4];

        Window(r, s_Show.inv, n, w);
        pane[n][0] = w[0] + w[2] / 2 + s_Show.ox;
        pane[n][1] = w[1] + w[3] / 2 + s_Show.oy;
        pane[n][2] = (float)s_Show.fade / FADE;
    }
    return n;
}

void GlassLight_Load(const u8* stone) {
    const int left = g_Tilemap.left & 63, top = g_Tilemap.top & 63;

    s_Next.cut = g_SlideSide == -1;
    // a cut, or the old light was not on the screen: it goes at once
    if (s_Next.cut || g_Timer - s_FillAt > 1) {
        s_Show.fade = 0;
    }
    // else it stays where it is on the screen while the room slides
    s_Show.ox += (s_WasLeft - left) * 256;
    s_Show.oy += (s_WasTop - top) * 256;
    s_WasLeft = left;
    s_WasTop = top;
    s_Next.room = Find(&s_Next.inv);
    if (s_Next.room) {
        memcpy(s_NextStone, stone, s_Next.room->w * s_Next.room->h * 256);
    }
    s_Pending = true;
}

// a texel of a 4 bit tile page 0..7, PSX 15 bit; clut: its 16 colours
static u16 Texel(int page, int u, int v, const u16* clut) {
    return clut[g_TileVram[v * 512 + page * 64 + u / 4] >> (u & 3) * 4 & 15];
}

// glass_of() of bake.py: what the light becomes behind the glass
static void GlassOf(u16 c, u8* out) {
    float t[3], v = 0;

    for (int k = 0; k < 3; k++) {
        const int five = c >> k * 5 & 31;

        t[k] = (five * 8 + five / 4) / 255.f;
        v = fmaxf(v, t[k]);
    }
    const float n = Clamp01((v - .10f) / (.55f - .10f));
    const float much = powf(n * n * (3 - 2 * n), .7f);
    for (int k = 0; k < 3; k++) {
        out[k] = (u8)((t[k] / fmaxf(v, .01f) * .94f + .06f) * much * 255 + .5f);
    }
}

// the glass of the shown room; it is the room on screen
static void Picture(u8* out) {
    const u16* cluts = &g_Clut[0][0];
    const bool inv = s_Show.inv;

    for (int i = 0; i < s_GlassW * s_GlassH; i++) {
        out[i * 4] = out[i * 4 + 1] = out[i * 4 + 2] = 0;
        out[i * 4 + 3] = 255;
    }
    if (s_Show.room->kind == TUNE_HALL) {
        // the pane of the hall's light (no frame): page 7, u 4..27, v 1..173,
        // nearest to 42 x 118, black around
        const u16* clut = cluts + (inv ? 0x200 : 0x204) * 16;

        for (int y = 0; y < 118; y++) {
            for (int x = 0; x < 42; x++) {
                const u16 c = Texel(7, 4 + (2 * x + 1) * 24 / (2 * 42),
                                    1 + (2 * y + 1) * 173 / (2 * 118), clut);

                GlassOf(c, &out[((y + 5) * s_GlassW + x + 11) * 4]);
            }
        }
        return;
    }
    // the tiles under the first window
    const BgLayer* bg = &g_BgLayers[0];
    const int stride = g_Tilemap.hSize * 16;
    const bool back = bg->layout && bg->tileDef && bg->w == g_Tilemap.hSize &&
                      bg->h == g_Tilemap.vSize;
    int win[4];

    Window(s_Show.room, inv, 0, win);
    for (int y = 0; y < s_GlassH; y++) {
        for (int x = 0; x < s_GlassW; x++) {
            // the mask stands upright in the castle it was made for
            const float mx = (inv ? s_GlassW - 1 - x : x) + .5f;
            const float my = (inv ? s_GlassH - 1 - y : y) + .5f;
            const bool in =
                s_Show.room->kind == TUNE_ROSE
                    ? hypotf(mx - 32, my - 32) <= 24.5f
                    : mx > 14 && mx < 51 && my > 14 && my < 147 &&
                          (my > 32 || hypotf(mx - 32.5f, my - 32.5f) <= 18.5f);
            const int rx = win[0] + x, ry = win[1] + y;
            const int at = (ry >> 4) * stride + (rx >> 4);
            const TileDefinition* def = g_Tilemap.tileDef;
            u32 flags = g_Tilemap.flags;
            int tile = g_Tilemap.fg[at];

            if (!tile && back) {
                tile = bg->layout[at];
                def = bg->tileDef;
                flags = bg->flags;
            }
            if (!in || !tile || def->gfxPage[tile] > 7) {
                continue;
            }
            const int gfx = def->gfxIndex[tile];
            const int pal =
                def->clut[tile] + (flags & LAYER_CLUT_ALT ? 0x100 : 0);
            const u16 c =
                Texel(def->gfxPage[tile], (gfx << 4 & 0xFF) + (rx & 15),
                      (gfx & 0xF0) + (ry & 15), cluts + pal * 16);

            GlassOf(c, &out[(y * s_GlassW + x) * 4]);
        }
    }
}

// The palettes come some frames after the room: at once, then each 30 frames,
// 4 times in all.
static void Glass(void) {
    static u8 pic[sizeof(s_GlassPx)];
    const bool hall = s_Show.room->kind == TUNE_HALL;

    if (s_Reads == 4 || (s_Reads && g_Timer - s_ReadAt < 30) || !g_Tilemap.fg ||
        !g_Tilemap.tileDef) {
        return;
    }
    s_ReadAt = g_Timer;
    s_GlassW = hall ? 64 : s_WinSize[s_Show.room->kind - TUNE_ROSE][0];
    s_GlassH = hall ? 128 : s_WinSize[s_Show.room->kind - TUNE_ROSE][1];
    Picture(pic);
    if (!s_Reads++ || memcmp(pic, s_GlassPx, s_GlassW * s_GlassH * 4)) {
        memcpy(s_GlassPx, pic, s_GlassW * s_GlassH * 4);
        s_NewGlass = true;
        s_BeamSlant[0] = s_BeamSlant[1] = 0;
    }
}

// a channel of the glass, 0 outside
static float At(int x, int y, int c) {
    return x < 0 || y < 0 || x >= s_GlassW || y >= s_GlassH
               ? 0
               : s_GlassPx[(y * s_GlassW + x) * 4 + c];
}

// The beam of a window: x across it (-EDGE..EDGE of the half size), y how far
// on the way.
static void Beam(float sx, float sy) {
    static float lines[BEAM_H][BEAM_W * 3], mixed[BEAM_H][BEAM_W * 3];
    const int w = s_GlassW, h = s_GlassH;
    float halfA = 1, halfL = 1;

    if (sx == s_BeamSlant[0] && sy == s_BeamSlant[1]) {
        return;
    }
    s_BeamSlant[0] = sx;
    s_BeamSlant[1] = sy;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const u8* px = &s_GlassPx[(y * w + x) * 4];
            const float dx = x + .5f - w / 2.f, dy = y + .5f - h / 2.f;

            if (px[0] | px[1] | px[2]) {
                halfA = fmaxf(halfA, fabsf(dx * sy - dy * sx));
                halfL = fmaxf(halfL, fabsf(dx * sx + dy * sy));
            }
        }
    }
    // lines: BEAM_H samples along the way for each place across
    for (int x = 0; x < BEAM_W; x++) {
        for (int a = 0; a < BEAM_H; a++) {
            const float across = ((x + .5f) / 64 - 1) * EDGE * halfA;
            const float along = ((a + .5f) / 32 - 1) * halfL;
            const float px = w / 2.f + across * sy + along * sx - .5f;
            const float py = h / 2.f - across * sx + along * sy - .5f;
            const int i = (int)floorf(px), j = (int)floorf(py);
            const float u = px - i, v = py - j;

            for (int c = 0; c < 3; c++) {
                lines[a][x * 3 + c] =
                    (At(i, j, c) * (1 - u) + At(i + 1, j, c) * u) * (1 - v) +
                    (At(i, j + 1, c) * (1 - u) + At(i + 1, j + 1, c) * u) * v;
            }
        }
    }
    // the mix of all colours of the glass is nearly white
    float mean[3] = {0, 0, 0}, white[3];
    for (int a = 0; a < BEAM_H; a++) {
        for (int i = 0; i < BEAM_W * 3; i++) {
            mean[i % 3] += lines[a][i];
        }
    }
    for (int c = 0; c < 3; c++) {
        white[c] =
            sqrtf((mean[0] + mean[1] + mean[2]) / 3 / (mean[c] ? mean[c] : 1));
    }
    // near the window the lower edge of the glass colours the beam, far away
    // its upper part
    float top = 0;
    for (int y = 0; y < BEAM_H; y++) {
        float* row = mixed[y];
        float sum = 0;

        memset(row, 0, sizeof(mixed[y]));
        for (int a = 0; a < BEAM_H; a++) {
            const float d = ((a + .5f) / 64 - 1 + (y + .5f) / 64) / SMEAR;
            const float weight = expf(-d * d);

            if (weight < 1e-3f) {
                continue; // nothing to see, and the half of the work
            }
            sum += weight;
            for (int i = 0; i < BEAM_W * 3; i++) {
                row[i] += weight * lines[a][i];
            }
        }
        for (int x = 0; x < BEAM_W; x++) {
            float* col = &row[x * 3];

            for (int c = 0; c < 3; c++) {
                col[c] *= white[c];
            }
            const float grey = (col[0] + col[1] + col[2]) / 3 / sum;
            for (int c = 0; c < 3; c++) {
                const float v =
                    fmaxf(0, grey + (col[c] / sum - grey) * 1.3f); // vivid

                col[c] = v;
                top = fmaxf(top, v);
            }
        }
    }
    for (int i = 0; i < BEAM_W * BEAM_H; i++) {
        for (int c = 0; c < 3; c++) {
            s_BeamPx[i * 4 + c] = (u8)(mixed[i / BEAM_W][i % BEAM_W * 3 + c] /
                                           (top ? top : 1) * 255 +
                                       .5f);
        }
    }
    s_Half[0] = halfA;
    s_Half[1] = halfL;
    s_NewBeam = true;
}

// light left behind stone at room px x, y; (dx, dy): against the light
static u8 Open(float x, float y, float dx, float dy) {
    const Room* r = s_Show.room;
    const bool hall = r->kind == TUNE_HALL;
    const int tw = r->w * 16, th = r->h * 16;
    float reach = hall ? 40 : 48;

    // to where the line against the light enters a window
    float best = INFINITY;

    for (int i = 0; i < r->n; i++) {
        int w[4];

        Window(r, s_Show.inv, i, w);
        const float a = (w[0] - x) / dx, b = (w[0] + w[2] - x) / dx;
        const float c = (w[1] - y) / dy, d = (w[1] + w[3] - y) / dy;
        const float t = fmaxf(fmaxf(fminf(a, b), fminf(c, d)), 0);
        if (t < best && t <= fminf(fmaxf(a, b), fmaxf(c, d))) {
            best = t;
        }
    }
    if (best < INFINITY) {
        reach = hall ? fminf(best, reach) : best;
    }
    const int steps = (int)ceilf(reach / 4);
    const float part = steps ? reach / steps : 0;
    float len = 0;
    for (int k = 0; k < steps && len < 12; k++) {
        const float f = (k + .5f) * part;
        const int tx = (int)floorf((x + dx * f) / 16);
        const int ty = (int)floorf((y + dy * f) / 16);

        if (tx >= 0 && ty >= 0 && tx < tw && ty < th && s_Stone[ty * tw + tx]) {
            len += part;
        }
    }
    return Light_Left(len);
}

// One texel for 8 x 8 px of the room. Only the cells that a window or its beam
// of length len can reach get the maths; the hall: all. The stairs take some
// 10 ms on the Switch: at most so many rows a call. true: the picture is whole
static bool Shade(float sx, float sy, float len, int rows) {
    static float box[WINS][4]; // x0, y0, x1, y1
    static int next;           // row
    const Room* r = s_Show.room;

    if (sx != s_ShadeKey[0] || sy != s_ShadeKey[1] || len != s_ShadeKey[2]) {
        next = 0;
    } else if (next == s_ShadeH) {
        return true;
    }
    s_ShadeKey[0] = sx;
    s_ShadeKey[1] = sy;
    s_ShadeKey[2] = len;
    for (int i = 0; i < r->n && !next; i++) {
        int w[4];

        Window(r, s_Show.inv, i, w);
        // the glass is inside this circle, so the beam is inside this box
        const float half = hypotf(w[2], w[3]) / 2;
        float* b = box[i];
        b[0] = b[1] = INFINITY;
        b[2] = b[3] = -INFINITY;
        for (int k = 0; k < 4; k++) {
            const float along = k & 1 ? half + len : -half;
            const float across = (k & 2 ? EDGE : -EDGE) * half;
            const float x = w[0] + w[2] / 2 + sx * along + sy * across;
            const float y = w[1] + w[3] / 2 + sy * along - sx * across;

            b[0] = fminf(b[0], x - 32);
            b[1] = fminf(b[1], y - 32);
            b[2] = fmaxf(b[2], x + 32);
            b[3] = fmaxf(b[3], y + 32);
        }
    }
    s_ShadeW = r->w * 32;
    s_ShadeH = r->h * 32;
    for (int cy = next; cy < MIN(next + rows, s_ShadeH); cy++) {
        for (int cx = 0; cx < s_ShadeW; cx++) {
            const float x = cx * 8 + 4, y = cy * 8 + 4;
            bool in = r->kind == TUNE_HALL;

            for (int i = 0; i < r->n && !in; i++) {
                in = x >= box[i][0] && y >= box[i][1] && x <= box[i][2] &&
                     y <= box[i][3];
            }
            s_ShadePx[cy * s_ShadeW + cx] = in ? Open(x, y, -sx, -sy) : 255;
        }
    }
    next = MIN(next + rows, s_ShadeH);
    s_NewShade |= next == s_ShadeH;
    return next == s_ShadeH;
}

// the windows of the frame: at most SEEN, the nearest to the middle of the view
// first
static void Windows(Frame* f, float len) {
    const Room* r = s_Show.room;
    const float x0 = g_Tilemap.scrollX.i.hi - WIDE_X - s_Show.ox;
    const float y0 = g_Tilemap.scrollY.i.hi - WIDE_Y - s_Show.oy;
    const float x1 = x0 + 256 + 2 * WIDE_X, y1 = y0 + 240 + 2 * WIDE_Y;
    float dist[SEEN];

    for (int i = 0; i < r->n; i++) {
        int w[4];

        Window(r, s_Show.inv, i, w);
        // a calm breathing
        const float k =
            s_Show.num[0] / 100.f * s_Show.fade / FADE *
            (float)((1 + .05 * Light_Noise(f->time * .12 + i * 7.3)) *
                    (.88 + .24 * Light_Hash(i + 3)));
        if (k <= 0 || w[0] - len >= x1 || w[0] + w[2] + len <= x0 ||
            w[1] - len >= y1 || w[1] + w[3] + len <= y0) {
            continue;
        }
        const float d = hypotf(
            w[0] + w[2] / 2 - (x0 + x1) / 2, w[1] + w[3] / 2 - (y0 + y1) / 2);
        int at = f->n;
        while (at && d < dist[at - 1]) {
            at--;
        }
        if (at == SEEN) {
            continue;
        }
        f->n += f->n < SEEN;
        for (int j = f->n - 1; j > at; j--) {
            dist[j] = dist[j - 1];
            memcpy(f->win[j], f->win[j - 1], sizeof(f->win[j]));
            memcpy(f->wink[j], f->wink[j - 1], sizeof(f->wink[j]));
        }
        dist[at] = d;
        for (int c = 0; c < 4; c++) {
            f->win[at][c] = (float)w[c];
        }
        f->wink[at][0] = k;
        f->wink[at][1] = len;
    }
}

void GlassLight_Fill(int buf, const LightTune* tune) {
    Frame* f = &s_Frame[buf];
    bool inv;
    const Room* here = Find(&inv);

    s_FillAt = g_Timer;
    s_Hall = false;
    if (here) {
        g_LightTuneHere[here->kind] += here->n;
    }
    // the old light is out: the new room takes its place
    if (s_Pending && !s_Show.fade) {
        s_Pending = false;
        s_Show.room = s_Next.room;
        s_Show.inv = s_Next.inv;
        s_Show.ox = s_Show.oy = 0;
        // the hall: our light takes the place of the painted one in one frame
        s_Show.fade =
            s_Next.room && (s_Next.cut || s_Next.room->kind == TUNE_HALL)
                ? FADE
                : 0;
        memcpy(s_Stone, s_NextStone, sizeof(s_Stone));
        s_Gen++;
        s_Reads = s_Step = 0;
        s_BeamSlant[0] = s_BeamSlant[1] = 0;
        s_ShadeKey[1] = 0;
    }
    if (s_Pending) {
        s_Show.fade--;
    } else if (s_Show.room) {
        if (s_Step == 3 || !s_Show.fade) { // it waits for the pictures
            s_Show.fade += s_Show.fade < FADE;
        }
        memcpy(s_Show.num, tune->kind[s_Show.room->kind], sizeof(s_Show.num));
        s_Show.power = tune->room[1] * tune->look[2] / 100;
        // not while pending: the tiles are those of the next room
        if (here == s_Show.room && inv == s_Show.inv) {
            Glass();
        }
    }
    f->n = 0;
    f->gen = s_Gen;
    if (!s_Show.room || !s_Show.fade || !s_Reads) {
        return;
    }
    if (!s_Step) { // the glass is made: all three together take too long
        s_Step = 1;
        return;
    }
    const bool hall = s_Show.room->kind == TUNE_HALL;
    const float angle = (s_Show.num[3] - 50) * 1.2f * 3.14159265f / 180;
    float sx = sinf(angle);
    if (fabsf(sx) < .001f) {
        sx = .001f;
    }
    // the light of the inverted castle goes up, as the painted light does
    const float sy = s_Show.inv ? -cosf(angle) : cosf(angle);
    const float len = s_Show.num[1] * (hall ? 8 : 2.5f);

    if (!hall) {
        Beam(sx, sy);
    }
    if (s_Step == 1) {
        s_Step = 2;
        return;
    }
    // after a cut the screen is still black: a late frame there is not seen
    const bool whole =
        Shade(sx, sy, len, s_Step == 3 || s_Next.cut ? SHADE : ROWS);
    if (s_Step == 2) {
        s_Step += whole;
        // the entity asks before the next Fill: the painted light goes in the
        // same frame as ours comes
        s_Hall = whole && hall;
        return;
    }
    f->hall = hall;
    f->ox = s_Show.ox;
    f->oy = s_Show.oy;
    f->size[0] = s_Show.room->w * 256;
    f->size[1] = s_Show.room->h * 256;
    // the draw offset of the hall's entity: SetGeomOffset(128, 160)
    f->eye[0] = 128 + g_Tilemap.scrollX.i.hi - s_Show.ox;
    f->eye[1] = 160 + g_Tilemap.scrollY.i.hi - s_Show.oy;
    f->slant[0] = sx;
    f->slant[1] = sy;
    f->half[0] = s_Half[0];
    f->half[1] = s_Half[1];
    f->fog = s_Show.num[2] / 100.f;
    f->dust = s_Show.num[4] / 100.f * .6f;
    f->gain = s_Show.power / 100.f;
    // small, so that float holds it
    f->time = g_Timer % (1 << 18) / 60.f;
    Windows(f, len);
    s_Hall = hall && f->n;
}

bool GlassLight_On(void) {
    return s_Hall && g_Timer - s_FillAt <= 1 && RoomLight_On() && s_Gl >= 0;
}

// --- GL ---

typedef struct {
    GLint program, vao, unit;
    GLboolean blend, scissor, mask[4];
} State;

static State Save(void) {
    State s;

    glGetIntegerv(GL_CURRENT_PROGRAM, &s.program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &s.vao);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &s.unit);
    s.blend = glIsEnabled(GL_BLEND);
    s.scissor = glIsEnabled(GL_SCISSOR_TEST);
    glGetBooleanv(GL_COLOR_WRITEMASK, s.mask);
    return s;
}

static void Restore(const State* s) {
    if (s->blend) {
        glEnable(GL_BLEND);
    }
    if (s->scissor) {
        glEnable(GL_SCISSOR_TEST);
    }
    glColorMask(s->mask[0], s->mask[1], s->mask[2], s->mask[3]);
    glUseProgram(s->program);
    glBindVertexArray(s->vao);
    glActiveTexture(s->unit);
}

static void Bind(int unit, GLuint tex) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, tex);
}

static GLuint Texture(int unit, GLint min, GLint mag, GLint wrap) {
    GLuint tex = 0;

    glGenTextures(1, &tex);
    Bind(unit, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, min);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mag);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    return tex;
}

// changes the program and textures; the caller restores
static bool Setup(void) {
    static u8 noise[256 * 256 * 4];
    u32 seed = 1;

    s_Program = CastleView_Program(GLASS_LIGHT_VS, GLASS_LIGHT_FS);
    if (!s_Program) {
        return false;
    }
    glUseProgram(s_Program);
    glUniform1i(glGetUniformLocation(s_Program, "uPane"), UNIT_PANE);
    glUniform1i(glGetUniformLocation(s_Program, "uBeam"), UNIT_BEAM);
    glUniform1i(glGetUniformLocation(s_Program, "uShade"), UNIT_SHADE);
    glUniform1i(glGetUniformLocation(s_Program, "uNoise"), UNIT_NOISE);
    s_At.org = glGetUniformLocation(s_Program, "uOrg");
    s_At.size = glGetUniformLocation(s_Program, "uSize");
    s_At.slant = glGetUniformLocation(s_Program, "uSlant");
    s_At.half = glGetUniformLocation(s_Program, "uHalf");
    s_At.eye = glGetUniformLocation(s_Program, "uEye");
    s_At.fog = glGetUniformLocation(s_Program, "uFog");
    s_At.time = glGetUniformLocation(s_Program, "uTime");
    s_At.gain = glGetUniformLocation(s_Program, "uGain");
    s_At.dust = glGetUniformLocation(s_Program, "uDust");
    s_At.wins = glGetUniformLocation(s_Program, "uWins");
    s_At.hall = glGetUniformLocation(s_Program, "uHall");
    s_At.win = glGetUniformLocation(s_Program, "uWin");
    s_At.wink = glGetUniformLocation(s_Program, "uWinK");

    for (int i = 0; i < OUTS; i++) {
        s_Out[i] = Texture(UNIT_PANE, GL_NEAREST, GL_NEAREST, GL_CLAMP_TO_EDGE);
    }
    s_PaneTex = Texture(
        UNIT_PANE, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    s_BeamTex = Texture(
        UNIT_BEAM, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    s_ShadeTex = Texture(UNIT_SHADE, GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    s_RoughTex = Texture(UNIT_BEAM, GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    s_NoiseTex = Texture(UNIT_NOISE, GL_LINEAR, GL_LINEAR, GL_REPEAT);
    for (int i = 0; i < (int)sizeof(noise); i++) {
        seed = seed * 1664525u + 1013904223u;
        noise[i] = seed >> 24;
    }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, 256, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, noise);
    glGenFramebuffers(1, &s_Fbo);
    glGenFramebuffers(1, &s_RoughFbo);
    glGenVertexArrays(1, &s_Vao); // the triangle needs no buffer
    return true;
}

static bool Made(void) {
    if (!s_Gl) {
        s_Gl = Setup() ? 1 : -1;
        if (s_Gl < 0) {
            fprintf(stderr, "[glass light] the shaders do not build\n");
        }
    }
    return s_Gl > 0;
}

// n pictures of w x h as the targets of fbo
static bool Target(GLuint fbo, const GLuint* tex, int n, int w, int h) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    for (int i = 0; i < n; i++) {
        Bind(UNIT_PANE, tex[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, NULL);
        glFramebufferTexture2D(
            GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + i, GL_TEXTURE_2D, tex[i], 0);
    }
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

// the targets at the size of the view
static bool Size(int w, int h) {
    if (w == s_W && h == s_H) {
        return true;
    }
    s_W = w;
    s_H = h;
    if (!Target(s_Fbo, s_Out, OUTS, w, h) ||
        !Target(s_RoughFbo, &s_RoughTex, 1, ROUGH(w), ROUGH(h))) {
        s_Gl = -1;
        fprintf(stderr, "[glass light] no framebuffer %dx%d\n", w, h);
        return false;
    }
    return true;
}

static void Upload(const Frame* f) {
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (s_NewGlass) {
        s_NewGlass = false;
        Bind(UNIT_PANE, s_PaneTex);
        // the hall: one period of a long wall
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,
                        f->hall ? GL_REPEAT : GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, s_GlassW, s_GlassH, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, s_GlassPx);
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    if (s_NewBeam) {
        s_NewBeam = false;
        Bind(UNIT_BEAM, s_BeamTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, BEAM_W, BEAM_H, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, s_BeamPx);
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    if (s_NewShade) {
        s_NewShade = false;
        Bind(UNIT_SHADE, s_ShadeTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, s_ShadeW, s_ShadeH, 0, GL_RED,
                     GL_UNSIGNED_BYTE, s_ShadePx);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    s_UpGen = f->gen;
}

// draws into s_Fbo, w x h
static void Pass(const Frame* f, int w, int h, int x, int y) {
    static const GLenum three[] = {
        GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2};

    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    Bind(UNIT_PANE, s_PaneTex);
    Bind(UNIT_BEAM, s_BeamTex);
    Bind(UNIT_SHADE, s_ShadeTex);
    Bind(UNIT_NOISE, s_NoiseTex);
    glUseProgram(s_Program);
    glUniform1i(glGetUniformLocation(s_Program, "uDots"), g_Dithering);
    glUniform2f(s_At.org, (float)(x + f->ox), (float)(y + f->oy));
    glUniform2fv(s_At.size, 1, f->size);
    glUniform2fv(s_At.slant, 1, f->slant);
    glUniform2fv(s_At.half, 1, f->half);
    glUniform2fv(s_At.eye, 1, f->eye);
    glUniform1f(s_At.fog, f->fog);
    glUniform1f(s_At.time, f->time);
    glUniform1f(s_At.gain, f->gain);
    glUniform1f(s_At.dust, f->dust);
    glUniform1i(s_At.wins, f->n);
    glUniform4fv(s_At.win, SEEN, f->win[0]);
    glUniform2fv(s_At.wink, SEEN, f->wink[0]);
    glBindVertexArray(s_Vao);
    if (f->hall) {
        glBindFramebuffer(GL_FRAMEBUFFER, s_RoughFbo);
        glViewport(0, 0, ROUGH(w), ROUGH(h));
        glUniform1i(s_At.hall, 2);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        Bind(UNIT_BEAM, s_RoughTex);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, s_Fbo);
    glDrawBuffers(f->hall ? 3 : 2, three);
    glViewport(0, 0, w, h);
    glUniform1i(s_At.hall, f->hall);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

bool GlassLight_Draw(int buf, int w, int h, int x, int y, GlassLit* out) {
    const Frame* f = &s_Frame[buf];
    bool drawn = false;

    if (s_Gl < 0 || !f->n || w <= 0 || h <= 0) {
        return false;
    }
    const State state = Save();
    if (Made() && Size(w, h)) {
        // a queued frame of a room that is gone keeps the pictures it has
        if (f->gen == s_Gen) {
            Upload(f);
        }
        if (f->gen == s_UpGen) {
            Pass(f, w, h, x, y);
            *out = (GlassLit){
                .lit = s_Out[OUT_LIT],
                .air = s_Out[OUT_AIR],
                .sky = f->hall ? s_Out[OUT_SKY] : 0,
                .slant = {f->slant[0], f->slant[1]},
            };
            drawn = true;
        }
    }
    Restore(&state);
    return drawn;
}

// Not at the first window: the player sees the stall there. The Switch driver
// compiles at the first draw. The caller restores framebuffer and viewport.
void GlassLight_Warm(void) {
    static const Frame f = {.hall = true};
    const State state = Save();

    if (Made() && Size(16, 16)) {
        Pass(&f, 16, 16, 0, 0);
    }
    Restore(&state);
}
