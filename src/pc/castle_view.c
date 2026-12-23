// SPDX-License-Identifier: AGPL-3.0-or-later
// The painted castle map (castle_view.h). It draws over the whole window, right
// before the port overlay. The files of data/CASTLEMAP are made outside the
// repository (docs/ASSET_SOURCES.md). C is the castle, 1 or 2, each in its own
// cells; a cell is 256 game pixels, a castle 64x64 cells:
//   mask_C_N.png  N texels a cell: class | distance << 3. Class: 0 nothing,
//                 1 wall, 2 free, 3 water, 4 platform, 5 spikes, 6 the mass of
//                 the castle. Distance: 0..31 texels, from a free texel to the
//                 next wall, from another one to the next free texel
//   tiles_C_T.png the rooms, T texels a cell, 32 cells a row: the cells that
//                 have a room, in reading order
//   map_C.bin     u16 room[64][64] (0: none), u8 door[64][64] (1: open to the
//                 right, 2: open down), u16 count, then for each room: u8 area,
//                 kind (1 save, 2 loading, 3 warp), tone low, tone high, saturn,
//                 0; u16 icon x, y in 1/256 cell
//   the rest      the painted background; _px and castle_C_N (N pixels a cell)
//                 for the picture without HD textures
#include <game.h>
#include "../dra/dra_bss.h"
#include "pc.h"
#include "castle_view.h"
#include "full_map.h"
#include "ini_keys.h"
#include "map_hints.h"
#include "minimap.h"
#include <SDL3/SDL.h>
#include <math.h>
#include <psyz/overlay.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <glad/glad.h>
#else
#include <GLES3/gl3.h>
#endif

#define FOLDER SOTN_DATA_DIR "/CASTLEMAP/"
#define TAU 6.2831853f

extern int g_HdTextures;
extern s32 g_WarpMapCursor[3]; // on, the cell of the warp room picked

int g_CastleMapLook = INI_DEFAULT_castle_map;

static int castle; // 1 or 2, of the wanted files; 0: none
static bool px;    // the picture in big pixels (no HD textures)
static int look;   // the look of the wanted files: the menu may change the key
static bool ready; // every wanted file is on the GPU
static bool broken; // a shader does not build here: the classic map stays
static int winW, winH, maxTexture;

// ---- files -----------------------------------------------------------------

enum { FILES = 48, UPLOAD_BYTES = 2 << 20 };
enum { NEW, DECODING, DECODED, READY, FAILED };
typedef struct {
    char name[16]; // "": the slot is free
    bool want, pixels;
    SDL_AtomicInt state;
    int w, h, row; // row: the rows on the GPU
    u8* data;
    u8* alpha; // of a sheet of clouds
    GLuint tex;
} File;
static File files[FILES];

static struct {
    u16 room[64 * 64];
    u8 door[64 * 64];
    u16 count;
    struct {
        u8 area, kind, low, high, saturn, pad;
        u16 x, y;
    } rooms[400];
} map;
enum { NO_KIND, KIND_SAVE, KIND_LOADING, KIND_WARP };

bool CastleView_HasFiles(void) {
    static int has = -1;
    if (has < 0) {
        has = Io_FileExists(FOLDER "map_1.bin");
    }
    return has;
}

// bytes a texel on the GPU: a mask 1, the rooms 2 (5551), a picture 4
static int Depth(const File* f) {
    return !strncmp(f->name, "mask", 4) ? 1 : !strncmp(f->name, "tiles", 5) ? 2 : 4;
}

static SDL_Surface* LoadPicture(const char* name) {
    char path[256];
    snprintf(path, sizeof(path), FOLDER "%s.png", name);
    FILE* f = fopen(path, "rb"); // not SDL: the browser build fetches on fopen
    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    void* data = size > 0 ? malloc(size) : NULL;
    SDL_Surface* s = NULL;
    if (data && fread(data, 1, size, f) == (size_t)size) {
        s = SDL_LoadPNG_IO(SDL_IOFromConstMem(data, size), true);
    }
    fclose(f);
    free(data);
    if (s && s->format != SDL_PIXELFORMAT_RGBA32) {
        SDL_Surface* c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32);
        SDL_DestroySurface(s);
        s = c;
    }
    return s;
}

static int Decode(void* arg) {
    File* f = arg;
    const int depth = Depth(f);
    const bool cloud = !strncmp(f->name, "big", 3) || !strncmp(f->name, "small", 5);
    SDL_Surface* s = LoadPicture(f->name);
    const size_t n = s ? (size_t)s->w * s->h : 0;
    u8* out = s ? malloc(n * depth) : NULL;
    u8* alpha = out && cloud ? malloc(n) : NULL;
    if (!out || (cloud && !alpha)) {
        fprintf(stderr, "[castle map] %s.png not loaded\n", f->name);
        free(out);
        SDL_DestroySurface(s);
        SDL_SetAtomicInt(&f->state, FAILED);
        return 0;
    }
    f->w = s->w;
    f->h = s->h;
    f->data = out;
    f->alpha = alpha;
    for (int y = 0; y < s->h; y++) {
        const u8* p = (const u8*)s->pixels + (size_t)y * s->pitch;
        const u8* color = p;
        for (int x = 0; x < s->w; x++, p += 4, out += depth) {
            if (depth == 1) {
                out[0] = p[0];
            } else if (depth == 2) {
                // an empty texel has the colour next to it: smaller sizes of
                // the picture get no dark edge
                color = p[3] >= 128 ? p : color;
                *(u16*)out = color[0] >> 3 << 11 | color[1] >> 3 << 6 |
                             color[2] >> 3 << 1 | p[3] >> 7;
            } else { // the colours times alpha, for the filter
                for (int k = 0; k < 3; k++) {
                    out[k] = (p[k] * p[3] + 127) / 255;
                }
                out[3] = p[3];
                if (alpha) {
                    *alpha++ = p[3];
                }
            }
        }
    }
    SDL_DestroySurface(s);
    SDL_SetAtomicInt(&f->state, DECODED);
    return 0;
}

static void Want(bool pixels, const char* format, ...) {
    char name[16];
    va_list args;
    va_start(args, format);
    vsnprintf(name, sizeof(name), format, args);
    va_end(args);
    File* slot = NULL;
    for (int i = 0; i < FILES; i++) {
        if (!strcmp(files[i].name, name)) {
            files[i].want = true;
            return;
        }
        if (!slot && !files[i].name[0]) {
            slot = &files[i];
        }
    }
    if (slot) {
        memset(slot, 0, sizeof(*slot));
        slot->want = true;
        slot->pixels = pixels;
        strcpy(slot->name, name);
    }
}

static const File* Get(const char* format, ...) {
    char name[16];
    va_list args;
    va_start(args, format);
    vsnprintf(name, sizeof(name), format, args);
    va_end(args);
    for (int i = 0; i < FILES; i++) {
        if (!strcmp(files[i].name, name)) {
            return &files[i];
        }
    }
    return NULL; // not while `ready`
}

static bool LoadMap(void) {
    char path[256];
    snprintf(path, sizeof(path), FOLDER "map_%d.bin", castle);
    memset(&map, 0, sizeof(map));
    const int size = FileReadToBuf(path, &map, 0, sizeof(map));
    const int head = offsetof(__typeof__(map), rooms);
    bool ok = size >= head && map.count <= LEN(map.rooms) &&
              size >= head + map.count * (int)sizeof(map.rooms[0]);
    for (int i = 0; ok && i < 64 * 64; i++) {
        ok = map.room[i] <= map.count;
    }
    if (!ok) {
        fprintf(stderr, "[castle map] %s is not valid\n", path);
    }
    return ok;
}

// ---- the view: a zoom step is a whole number of pixels a cell ---------------

static int steps[10], stepCount, zoom;
static float viewX, viewY, goX, goY; // the cell in the middle, and where it goes
static int U = 1, W, H; // the picture is W x H, a pixel of it U window pixels

// A zoom step draws the whole rooms layer. That is too much for one frame, so
// the old view stays while the layer of the new one is drawn in parts
static struct {
    bool on, fresh; // fresh: nothing of its layer is drawn yet
    int zoom;
    float x, y, goX, goY; // the view it goes to
    int presses, px, py;  // the zoom presses that came meanwhile
} next;
enum { ZOOM_PARTS = 3 };
static bool spare; // there is a second layer to draw it in

static bool Paints(void);

static void Steps(void) {
    static const u8 whole[] = {4,  5,  6,  7,  8,  10, 12, 14, 15,
                               16, 18, 20, 24, 28, 32, 40, 48, 64};
    static const short hd[] = {24, 32, 48, 64, 128, 256};
    static const short big[] = {8, 12, 16, 24, 32, 48, 64};
    U = px ? MAX(1, winH / 240) : 1;
    W = (winW + U - 1) / U;
    H = (winH + U - 1) / U;
    steps[0] = whole[0];
    for (int i = 0; i < LEN(whole); i++) { // the whole castle on the screen
        if (whole[i] * 61.5f <= W && whole[i] * (px ? 48 : 49.5f) <= H) {
            steps[0] = whole[i];
        }
    }
    stepCount = 1;
    for (int i = 0; i < (px ? LEN(big) : H > 1500 ? 6 : 5); i++) {
        const int s = px ? big[i] : hd[i];
        if (s * 10 >= steps[stepCount - 1] * 13) {
            steps[stepCount++] = s;
        }
    }
    zoom = MIN(zoom, stepCount - 1);
}

static int Size(void) { return steps[zoom]; }

// the pixel castle has 4 to 7 pixels a cell, whole pixels at every step
static int CastleTexels(int size) {
    int n = 4;
    while (n < 7 && size % n) {
        n++;
    }
    return n;
}

// The row in the middle of the window. The rooms are 46.6 rows high round row
// 28.8 (castle 2: turned). They stand above the two rows of buttons
// (port_menu.c), else at the top edge. The painted castle ends at row 58 (6):
// a tall window gets more sky, not more bare ground.
static float MiddleY(void) {
    const float h = H * .5f / steps[0];
    const float up = MIN(H / 18.f / steps[0], h - 23.5f);
    return castle != 2 ? MIN(28.8f + up, 58 - h) : MAX(35.2f + up, 6 + h);
}

// the view stays inside the picture of the whole castle
static void Clamp(void) {
    const float w = W * .5f / steps[0] - W * .5f / Size();
    const float h = H * .5f / steps[0] - H * .5f / Size();
    goX = SDL_clamp(goX, 32 - w, 32 + w);
    goY = SDL_clamp(goY, MiddleY() - h, MiddleY() + h);
}

static void Jump(void) {
    Clamp();
    viewX = goX;
    viewY = goY;
}

// the map pixel at the left or the top of a view
static int Offset(float view, int size, int extent) {
    return (int)floorf(view * size - extent * .5f + .5f);
}
static int OffsetX(void) { return Offset(viewX, Size(), W); }
static int OffsetY(void) { return Offset(viewY, Size(), H); }

static float HeroX(void) { return g_Tilemap.left + g_PlayerX / 256.f; }
static float HeroY(void) { return g_Tilemap.top + g_PlayerY / 256.f; }

static const MapHint* SelectedPin(void) {
    const MapHintView* v = MapHints_View();
    return v ? v->pin : NULL;
}

void CastleView_Open(void) {
    next.on = false;
    if (castle) {
        zoom = 0;
        goX = 32;
        goY = MiddleY();
        Jump();
    }
}

void CastleView_Zoom(int direction, int x, int y) {
    if (next.on) { // not lost: it follows the step in work
        next.presses = SDL_clamp(next.zoom + next.presses + direction, 0,
                                 stepCount - 1) -
                       next.zoom;
        next.px = x;
        next.py = y;
        return;
    }
    const int z = SDL_clamp(zoom + direction, 0, stepCount - 1);
    if (z == zoom) {
        return;
    }
    const int from = zoom;
    const float vx = viewX, vy = viewY, gx = goX, gy = goY;
    if (x >= 0) { // the place under the pointer stays there
        float ax, ay, bx, by;
        CastleView_CellAt(x, y, &ax, &ay);
        zoom = z;
        CastleView_CellAt(x, y, &bx, &by);
        goX = viewX + ax - bx;
        goY = viewY + ay - by;
    } else { // to the hero, or to the picked place when it would be off screen
        const MapHint* pin = g_WarpMapCursor[0] ? NULL : SelectedPin();
        float cx = HeroX(), cy = HeroY();
        bool go = zoom == 0;
        if (g_WarpMapCursor[0] || pin) {
            cx = pin ? pin->cx + pin->px / 256.f : g_WarpMapCursor[1] + .5f;
            cy = pin ? pin->cy + pin->py / 256.f : g_WarpMapCursor[2] + .5f;
            go |= fabsf(cx - viewX) * 2 * steps[z] > W ||
                  fabsf(cy - viewY) * 2 * steps[z] > H;
        }
        if (go) {
            goX = cx;
            goY = cy;
        }
    }
    zoom = z;
    Jump();
    if (spare && Paints()) { // the map is on screen: not in one frame
        next.on = next.fresh = true;
        next.zoom = zoom;
        next.x = next.goX = viewX;
        next.y = next.goY = viewY;
        next.presses = 0;
        zoom = from;
        viewX = vx;
        viewY = vy;
        goX = gx;
        goY = gy;
    }
}

void CastleView_Pan(float dx, float dy) {
    if (dx == 0 && dy == 0) {
        return; // the way to a followed cell goes on
    }
    if (next.on) { // the view in work moves by the same cells
        next.x = next.goX = next.x - dx / (Size() * U);
        next.y = next.goY = next.y - dy / (Size() * U);
    }
    goX = viewX - dx / (Size() * U);
    goY = viewY - dy / (Size() * U);
    Jump();
}

void CastleView_PanFrame(int dx, int dy) {
    CastleView_Pan(dx * winH / 240.f, dy * winH / 240.f);
}

void CastleView_Follow(float cx, float cy) {
    if (castle) {
        goX = cx;
        goY = cy;
        Clamp();
        next.goX = cx;
        next.goY = cy;
    }
}

void CastleView_CellAt(int x, int y, float* cx, float* cy) {
    *cx = ((float)x / U + OffsetX()) / Size();
    *cy = ((float)y / U + OffsetY()) / Size();
}

void CastleView_PointOf(float cx, float cy, int* x, int* y) {
    *x = (int)floorf((cx * Size() - OffsetX()) * U);
    *y = (int)floorf((cy * Size() - OffsetY()) * U);
}

// ---- which files, one at a time ---------------------------------------------

static bool Backed(void) {
    return look == CASTLE_MAP_LIVING || look == CASTLE_MAP_SILHOUETTE;
}

static bool Tiled(void) {
    return look == CASTLE_MAP_LIVING || look == CASTLE_MAP_ENGRAVING;
}

// texels a cell of the room pictures. The big sheet is 4096x4480: 37 MB more
// on the GPU, and a second of work where there are no threads
static int TileTexels(void) {
#if defined(__SWITCH__) || defined(__EMSCRIPTEN__)
    return 64;
#else
    return px || maxTexture < 4480 ? 64 : 128;
#endif
}

static void Commit(void);

static void Plan(void) {
    static int seen[5];
    look = g_CastleMapLook;
    const bool on = look && winH && !broken && CastleView_HasFiles();
    const int now[5] = {
        !on ? 0 : g_StageId & STAGE_INVERTEDCASTLE_FLAG ? 2 : 1, !g_HdTextures,
        winW, winH, Backed() + 2 * Tiled()};
    if (!memcmp(seen, now, sizeof(seen))) {
        return;
    }
    memcpy(seen, now, sizeof(seen));
    next.presses = 0; // the steps may change
    Commit();
    const int before = castle;
    castle = now[0];
    px = now[1];
    for (int i = 0; i < FILES; i++) {
        files[i].want = false;
    }
    if (castle && !LoadMap()) {
        castle = 0;
    }
    if (!castle) {
        return;
    }
    Steps();
    if (before != castle) {
        CastleView_Open();
    } else {
        Jump();
    }
    for (int i = 0; i < stepCount; i++) {
        Want(true, "mask_%d_%d", castle, MIN(steps[i], 64));
    }
    if (Tiled()) {
        Want(false, "tiles_%d_%d", castle, TileTexels());
    }
    if (!Backed()) {
        return;
    }
    const char* end = px ? "_px" : "";
    Want(px, "sky_%d%s", castle, end);
    Want(px, "moon_%d%s", castle, end);
    Want(px, "small_%d%s", castle, end);
    Want(px, "big_%d%s", castle, end);
    Want(px, "bats%s", end);
    for (int i = 0; i < (px ? stepCount : 1); i++) {
        char texels[4] = "";
        if (px) {
            snprintf(texels, sizeof(texels), "_%d", CastleTexels(steps[i]));
        }
        Want(px, "castle_%d%s", castle, texels);
        Want(px, "left_%d%s", castle, texels);
        Want(px, "right_%d%s", castle, texels);
    }
}

static void Underlay(int w, int h);
static bool Covers(int w, int h);

// A run that hashes its frames (psyz PSYZ_FRAME_HASH) must give the same
// frames each time: no decoder thread, a clock that counts frames.
static bool HashRun(void) {
    static int on = -1;
    if (on < 0) {
        on = SDL_getenv("PSYZ_FRAME_HASH") != NULL;
    }
    return on;
}

void CastleView_OnFrame(void) {
    static bool hooked;
    if (!hooked) {
        hooked = true;
        Psyz_UnderlayCB(Underlay);
        Psyz_UnderlayCoversCB(Covers);
    }
    if (g_GameState != Game_Play && g_CastleMapLook) {
        return; // keep the files between two games
    }
    Plan();
    File* next = NULL;
    int waiting = 0;
    ready = castle != 0;
    for (int i = 0; i < FILES; i++) {
        File* f = &files[i];
        const int state = SDL_GetAtomicInt(&f->state);
        if (!f->name[0]) {
            continue;
        }
        waiting += state == DECODING ? 2 : state == DECODED;
        if (f->want && state != READY) {
            ready = false;
            if (state == NEW && !next) {
                next = f;
            }
        }
    }
    if (next && waiting < 2) {
        SDL_SetAtomicInt(&next->state, DECODING);
        SDL_Thread* t =
            HashRun() ? NULL : SDL_CreateThread(Decode, "castle-map", next);
        if (t) {
            SDL_DetachThread(t);
        } else { // the browser build has no threads
            Decode(next);
        }
    }
}

void CastleView_Shutdown(void) {
    for (int i = 0; i < FILES; i++) { // no thread may live longer than the game
        while (SDL_GetAtomicInt(&files[i].state) == DECODING) {
            SDL_Delay(5);
        }
    }
}

bool CastleView_On(void) {
    return ready && !broken && g_canRevealMap && g_StageId != STAGE_ST0;
}

// ---- areas -----------------------------------------------------------------

// castle 1 and 2: the stage, the middle of the name in cells (on empty ground)
static const struct {
    u8 rgb[3], stage[2];
    float at[2][2];
} areas[] = {
#define BOTH(stage) {stage, stage | STAGE_INVERTEDCASTLE_FLAG}
    {{0x7f, 0x93, 0xbd}, BOTH(STAGE_NP3), {{3.2, 37.4}, {61.0, 27.1}}},
    {{0xd5, 0x8c, 0x3a}, BOTH(STAGE_NZ0), {{6.0, 34.4}, {58.2, 30.3}}},
    {{0xcf, 0x5f, 0x80}, BOTH(STAGE_NO0), {{49.4, 27.4}, {12.5, 35.9}}},
    {{0xb0, 0xa6, 0x57}, BOTH(STAGE_NO1), {{58.8, 31.6}, {5.0, 32.5}}},
    {{0xa6, 0x73, 0xd6}, BOTH(STAGE_LIB), {{45.4, 16.5}, {13.0, 40.6}}},
    {{0xb5, 0x9b, 0x78}, BOTH(STAGE_CAT), {{42.0, 48.7}, {20.2, 15.7}}},
    {{0x46, 0xa8, 0x98}, BOTH(STAGE_NO2), {{39.4, 19.9}, {22.5, 47.5}}},
    {{0x8c, 0x9a, 0x4a}, BOTH(STAGE_CHI), {{27.8, 46.6}, {35.1, 18.2}}},
    {{0x5a, 0x86, 0xdc}, BOTH(STAGE_DAI), {{19.9, 10.1}, {43.9, 53.1}}},
    {{0xd9, 0xd2, 0xc0}, BOTH(STAGE_CEN), {{31.5, 33.7}, {28.2, 33.6}}},
    {{0x37, 0x96, 0xba}, BOTH(STAGE_NO4), {{40.9, 43.9}, {21.8, 20.1}}},
    {{0xc4, 0x57, 0x4c}, BOTH(STAGE_ARE), {{11.8, 25.5}, {54.4, 44.4}}},
    {{0xdc, 0xb5, 0x46}, BOTH(STAGE_TOP), {{34.8, 4.6}, {31.6, 59.4}}},
    {{0x62, 0xb0, 0x71}, BOTH(STAGE_NZ1), {{51.2, 7.4}, {12.2, 56.6}}},
    {{0x5f, 0xae, 0x5a}, BOTH(STAGE_ID_SATURN_15), {{14.2, 46.7}, {49.8, 16.2}}},
    {{0xa8, 0x48, 0x3e}, BOTH(STAGE_ID_SATURN_16), {{30.2, 34.8}, {28.8, 31.2}}},
    {{0x6f, 0x7b, 0xd8}, {0, 0}, {{0}}}, // the warp rooms: no name on the map
#undef BOTH
};
enum { AREA_CENTER = 9, AREA_WARP = 16 };

// a cell: 2 the hero was there, 1 only on the bought map, 0 not known. The same
// bits as for the classic map
static int Known(int x, int y) {
    const u8* bank = g_CastleMap + (castle == 2 ? sizeof(g_CastleMap) / 2 : 0);
    const int bits = Minimap_CellBits(bank, x, y);
    return bits & 1 ? 2 : bits ? 1 : 0;
}

int CastleView_LabelSize(void) {
    if (Size() < 8 || Size() > (px ? 32 : 64)) {
        return 0;
    }
    const int s = px ? U : MIN((Size() + 5) / 10, MAX(1, H / 270));
    return px || s * 8 * 75 >= H ? s : 0; // too small to read: no names
}

bool CastleView_Label(int* i, int* stage, int* x, int* y, unsigned char rgb[3]) {
    for (; *i < AREA_WARP; ++*i) {
        bool known = false;
        if (*i == AREA_CENTER && Size() < 48) { // too small for its name
            continue;
        }
        for (int c = 0; c < 64 * 64 && !known; c++) {
            const int r = map.room[c];
            known = r && map.rooms[r - 1].area == *i &&
                    map.rooms[r - 1].kind < KIND_LOADING &&
                    Known(c % 64, c / 64) == 2;
        }
        if (known) {
            const float* at = areas[*i].at[castle - 1];
            *stage = areas[*i].stage[castle - 1];
            CastleView_PointOf(at[0], at[1], x, y);
            for (int k = 0; k < 3; k++) {
                const int c = areas[*i].rgb[k];
                rgb[k] = look == CASTLE_MAP_PARCHMENT
                             ? c * 3 / 10
                             : c + (255 - c) * 45 / 100;
            }
            ++*i;
            return true;
        }
    }
    return false;
}

// ---- drawing: coloured and textured quads ------------------------------------

static GLuint mapProgram, quadProgram, vao, vbo, cellTex, shapeTex, fbo, fboTex;
typedef struct {
    int w, h, size, thick, unit, look, castle, backed, cells, sheet;
    GLuint mask, tiles;
} RoomsKey;
typedef struct {
    GLuint tex, fbo;
    RoomsKey key; // what it shows
    int x, y;     // the map pixel at the top left of it
    int rows;     // the rows from there that are drawn
} Layer;
static Layer layers[2], *front = &layers[0], *back = &layers[1];
static int cells; // counts the changes of cellTex
enum {
    U_K,
    U_S,
    U_T,
    U_PX,
    U_LOOK,
    U_CASTLE,
    U_BACK,
    U_OFF,
    U_KS,
    U_NEAR,
    U_INV,
    U_LOD,
    UNIFORMS
};
static GLint mapAt[UNIFORMS]; // of the map shader
static GLint quadSize;        // uSize of the quad program

typedef struct {
    float x, y, u, v, r, g, b, a;
} Corner;
static Corner batch[6 * 1024];
static int batched;
static GLuint batchTex;
static float tint[4]; // times alpha

static void Flush(void) {
    if (!batched) {
        return;
    }
    glBindTexture(GL_TEXTURE_2D, batchTex);
    glBufferData(GL_ARRAY_BUFFER, batched * sizeof(Corner), batch, GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, batched);
    batched = 0;
}

static void Tint(float r, float g, float b, float a) {
    tint[0] = r * a;
    tint[1] = g * a;
    tint[2] = b * a;
    tint[3] = a;
}

// the next quads add light and hide nothing
static void TintLight(float r, float g, float b, float a) {
    Tint(r, g, b, a);
    tint[3] = 0;
}

// corners: top left, top right, bottom left, bottom right
static void Corners(GLuint tex, const float p[4][2], const float t[4]) {
    static const u8 order[6] = {0, 1, 2, 2, 1, 3};
    if (tex != batchTex || batched + 6 > LEN(batch)) {
        Flush();
        batchTex = tex;
    }
    for (int i = 0; i < 6; i++) {
        const int k = order[i];
        batch[batched++] = (Corner){
            p[k][0], p[k][1], t[k & 1 ? 2 : 0], t[k & 2 ? 3 : 1],
            tint[0], tint[1], tint[2],          tint[3]};
    }
}

static void Quad(GLuint tex, float x, float y, float w, float h, float u0,
                 float v0, float u1, float v1) {
    const float p[4][2] = {{x, y}, {x + w, y}, {x, y + h}, {x + w, y + h}};
    const float t[4] = {u0, v0, u1, v1};
    Corners(tex, p, t);
}

// a part of a picture, in texels of it
static void Part(const File* f, float sx, float sy, float sw, float sh, float x,
                 float y, float w, float h) {
    Quad(f->tex, x, y, w, h, sx / f->w, sy / f->h, (sx + sw) / f->w,
         (sy + sh) / f->h);
}

static void Whole(const File* f, float x, float y, float w, float h) {
    Quad(f->tex, x, y, w, h, 0, 0, 1, 1);
}

// The generated shapes, white with alpha: full, a disc, the light round the
// moon, the light of a window
enum { SHAPE_FULL, SHAPE_DISC, SHAPE_HALO, SHAPE_GLOW, SHAPES, SHAPE_SIZE = 128 };

// 1 in the middle, `value` at `at`, 0 at the edge
static float Ramp(float r, float at, float value) {
    return r <= 0   ? 1
           : r < at ? 1 + (value - 1) * r / at
           : r < 1  ? value * (1 - r) / (1 - at)
                    : 0;
}

static void MakeShapes(void) {
    static u8 t[SHAPE_SIZE][SHAPES * SHAPE_SIZE][4];
    for (int y = 0; y < SHAPE_SIZE; y++) {
        for (int x = 0; x < SHAPES * SHAPE_SIZE; x++) {
            const float dx = (x % SHAPE_SIZE + .5f) / (SHAPE_SIZE / 2) - 1;
            const float dy = (y + .5f) / (SHAPE_SIZE / 2) - 1;
            const float r = sqrtf(dx * dx + dy * dy);
            const float a[SHAPES] = {
                1, r <= 1, Ramp((r * 2 - .45f) / 1.45f, .35f, .3f),
                Ramp(r, .25f, .4f)};
            memset(t[y][x], (int)(a[x / SHAPE_SIZE] * 255 + .5f), 4);
        }
    }
    glGenTextures(1, &shapeTex);
    glBindTexture(GL_TEXTURE_2D, shapeTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SHAPES * SHAPE_SIZE, SHAPE_SIZE, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, t);
}

static void Shape(int shape, float x, float y, float w, float h) {
    const float e = .5f / SHAPE_SIZE; // the filter stays inside
    Quad(shapeTex, x, y, w, h, (shape + e) / SHAPES, e, (shape + 1 - e) / SHAPES,
         1 - e);
}

static void Fill(float x, float y, float w, float h) {
    Shape(SHAPE_FULL, x, y, w, h);
}

static void Stroke(float x0, float y0, float x1, float y1, float width) {
    const float d = MAX(.001f, hypotf(x1 - x0, y1 - y0));
    const float nx = (y0 - y1) / d * width / 2, ny = (x1 - x0) / d * width / 2;
    const float p[4][2] = {{x0 + nx, y0 + ny}, {x1 + nx, y1 + ny},
                           {x0 - nx, y0 - ny}, {x1 - nx, y1 - ny}};
    const float t[4] = {.25f / SHAPES, .5f, .5f / SHAPES, .5f}; // SHAPE_FULL
    Corners(shapeTex, p, t);
}

// ---- the living sky and the painted castle -----------------------------------

// a fixed chance, 0..1
static float Rnd(double n) {
    n = sin(n * 127.1 + 11.7) * 43758.5453;
    return (float)(n - floor(n));
}

// whole pixels in the pixel picture
static float At(float v) { return px ? floorf(v + .5f) : v; }

static float nearK; // the painted castle goes dark close up: 0..0.55

// the whole clouds of the sheets, in pixels of the pixel picture (x, y, w, h);
// HD has four times as many
static const short clouds[2][2][8][4] = {
    {{{21, 13, 95, 17}, {151, 10, 105, 20}, {14, 47, 104, 17},
      {150, 48, 100, 16}, {20, 83, 101, 17}, {149, 82, 107, 17},
      {13, 120, 94, 16}, {152, 118, 104, 17}},
     {{14, 39, 188, 58}, {240, 36, 193, 60}, {15, 147, 193, 60},
      {241, 153, 194, 54}}},
    {{{19, 16, 95, 17}, {162, 16, 93, 15}, {12, 52, 102, 17},
      {147, 52, 88, 15}, {18, 87, 100, 16}, {152, 87, 102, 17},
      {12, 121, 101, 20}, {153, 121, 93, 17}},
     {{14, 46, 192, 53}, {241, 45, 191, 60}, {15, 156, 192, 60},
      {246, 155, 187, 58}}}};

typedef struct {
    const File* f;
    float sx, sy, sw, sh, x, y, w, h;
} Cloud;

// Each cloud is a whole one: it comes in at one side of the screen and goes out
// at the other, never cut at the top or the bottom, no picture twice.
static int Clouds(Cloud* out, double t, float ux, float uy) {
    // how many on a wide screen, screens a second, answer to the view
    static const float wind[2][3] = {{8, .0024f, .07f}, {4, .0065f, .2f}};
    static const float height[2][2][2] = { // from, over
        {{.02f, .5f}, {-.04f, .42f}}, {{.25f, .62f}, {.3f, .55f}}};
    const int c = castle - 1;
    int total = 0;
    for (int kind = 0; kind < 2; kind++) {
        const File* f =
            Get("%s_%d%s", kind ? "big" : "small", castle, px ? "_px" : "");
        const int boxes = kind ? 4 : 8;
        const float k = px ? 1 : 4; // texels a pixel of the table
        float widest = 0;
        for (int i = 0; i < boxes; i++) {
            widest = MAX(widest, clouds[c][kind][i][2] * k);
        }
        const float g = px ? 1 : MIN(H / 1008.f, W * .45f / widest);
        const int fit = MAX(2, (int)(wind[kind][0] * W / H / 1.78f + .5f));
        const int n = MIN(boxes, fit);
        for (int i = 0; i < n; i++) {
            const short* b = clouds[c][kind][i];
            Cloud q = {f, b[0] * k, b[1] * k, b[2] * k, b[3] * k};
            q.w = q.sw * g;
            q.h = q.sh * g;
            if (q.w >= W * .8f) { // it must fit the screen
                continue;
            }
            const double p = W + q.w;
            const double speed = wind[kind][1] * (.75 + .5 * Rnd(i + .9));
            const double x = fmod((i + .7 * Rnd(i + c * 7 + .2)) / n * p -
                                      (t * speed + ux * wind[kind][2]) * W, p);
            const float y = (height[c][kind][0] +
                             height[c][kind][1] * fmodf(i * .618f + .1f, 1)) * H -
                            uy * wind[kind][2] * .5f * H;
            q.x = At((float)(x < 0 ? x + p : x) - q.w);
            q.y = At(SDL_clamp(y, H * .01f, H * .99f - q.h));
            out[total++] = q;
        }
    }
    return total;
}

// the storm over castle 2: a bolt now and then. Gives the strength of its light
static float Storm(double t) {
    const int n = (int)(t / 12);
    const float d = (float)(t - n * 12.) - Rnd(n) * 7;
    if (d < 0 || d > .6f) {
        return 0;
    }
    const float a = d < .1f ? 1 : (.6f - d) / .5f * .7f;
    const float width = MAX(1.2f, H / 420.f);
    float x = (.08f + .84f * Rnd(n + .4)) * W, y = H * 1.02f;
    Tint(1, .8f, .7f, a);
    for (int i = 0; i < 30; i++) {
        const float nx = x + (Rnd(n * 31. + i) - .5f) * W * .03f;
        const float ny = y - H * (.01f + .02f * Rnd(n * 13. + i));
        Stroke(x, y, nx, ny, width);
        x = nx;
        y = ny;
        if (Rnd(n * 17. + i) > .8f) {
            const float to = Rnd(n + i) - .5f;
            float bx = x, by = y;
            for (int j = 0; j < 5; j++) {
                const float ex =
                    bx + (to * .05f + (Rnd(n + i * 7. + j) - .5f) * .02f) * W;
                const float ey = by - H * .014f;
                Stroke(bx, by, ex, ey, width);
                bx = ex;
                by = ey;
            }
        }
    }
    return a;
}

static void Sky(double t) {
    const int c = castle - 1;
    const char* end = px ? "_px" : "";
    const File* sky = Get("sky_%d%s", castle, end);
    const File* moon = Get("moon_%d%s", castle, end);
    const float ux = viewX / 64 - .5f, uy = viewY / 64 - .5f;
    // the sky and the stars never move, the moon hardly; the clouds fly over it
    const float f = px ? 1 : MAX((float)W / sky->w, (float)H / sky->h);
    const float sw = sky->w * f, sh = sky->h * f;
    const float x0 = At((W - sw) / 2), y0 = c ? 0 : H - sh;
    Tint(1, 1, 1, 1);
    Quad(sky->tex, 0, 0, W, H, -x0 / sw, -y0 / sh, (W - x0) / sw, (H - y0) / sh);

    Cloud cloud[12];
    const int n = Clouds(cloud, t, ux, uy);
    for (int i = 0; i < 90; i++) { // one star in three twinkles
        float a = i % 3 ? .25f + .4f * Rnd(i + .1)
                        : .55f + .35f * sinf(t * (.6 + Rnd(i) * 1.7) + i * 9);
        const float r =
            px ? 1 : MAX(1, floorf((1 + Rnd(i + .7) * .9f) * H / 800 + .5f));
        const float x = floorf(Rnd(i + .5) * W);
        float y = floorf(powf(Rnd(i + .3), 1.4f) * H * .6f);
        y = c ? H - y - r : y;
        for (int k = 0; k < n; k++) { // a cloud hides the stars behind it
            const Cloud* q = &cloud[k];
            const float u = (x + r / 2 - q->x) / q->w;
            const float v = (y + r / 2 - q->y) / q->h;
            const int tx = q->sx + u * q->sw, ty = q->sy + v * q->sh;
            if (u >= 0 && u < 1 && v >= 0 && v < 1 && tx < q->f->w &&
                ty < q->f->h) {
                a *= 1 - q->f->alpha[ty * q->f->w + tx] / 255.f;
            }
        }
        Tint(c ? 1 : .88f, c ? .75f : .9f, c ? .63f : 1, a * .8f);
        Fill(x, y, r, r);
    }

    static const float place[2][2] = {{.87f, .2f}, {.84f, .78f}};
    static const float light[2][3] = {{.59f, .67f, .92f}, {.92f, .24f, .16f}};
    const float m = px ? moon->w : .24f * MIN(W, H);
    const float breath = .5f + .5f * sinf(t * .7);
    const float mx = At(MIN(place[c][0] * W, W - m * .56f) - ux * W * .01f);
    const float my = At(place[c][1] * H - uy * H * .01f);
    if (px) {
        TintLight(light[c][0], light[c][1], light[c][2], .05f + .02f * breath);
        for (int i = 0; i < 4; i++) {
            const float r =
                m * (.56f + i * .13f + floorf(breath * 3 + .5f) * .012f);
            Shape(SHAPE_DISC, mx - r, my - r, 2 * r, 2 * r);
        }
    } else {
        TintLight(light[c][0], light[c][1], light[c][2], .3f + .14f * breath);
        Shape(SHAPE_HALO, mx - 2 * m, my - 2 * m, 4 * m, 4 * m);
    }
    Tint(1, 1, 1, 1);
    Whole(moon, At(mx - m / 2), At(my - m / 2), m, m);

    const float bolt = c ? Storm(t) : 0;
    Tint(1, 1, 1, .6f); // the moon shines through
    for (int i = 0; i < n; i++) {
        const Cloud* q = &cloud[i];
        Part(q->f, q->sx, q->sy, q->sw, q->sh, q->x, q->y, q->w, q->h);
    }
    if (bolt > 0) {
        TintLight(1, .59f, .47f, bolt * .22f);
        Fill(0, 0, W, H);
    }
}

static void PaintedCastle(int size, int ox, int oy) {
    const int c = castle - 1, texels = CastleTexels(size);
    char end[4] = "";
    if (px) {
        snprintf(end, sizeof(end), "_%d", texels);
    }
    nearK = SDL_clamp(((float)size / (px ? texels : 16) - 1) / 3, 0, 1) * .55f;
    // the picture: 112x63 cells. A wide window sees past it: the ground goes on
    const float w = 112 * size, h = 63 * size;
    const float x = -24 * size - ox, y = (c ? 6 : -5) * size - oy;
    Tint(1 - nearK, 1 - nearK, 1 - nearK, 1);
    Whole(Get("castle_%d%s", castle, end), x, y, w, h);
    for (int k = 1; x - (k - 1) * w > 0; k++) {
        Whole(Get("left_%d%s", castle, end), x - k * w, y, w, h);
    }
    for (int k = 1; x + k * w < W; k++) {
        Whole(Get("right_%d%s", castle, end), x + k * w, y, w, h);
    }
    Tint(.031f, .027f, .055f, 1); // the colour the ground ends in
    if (c && y + 2 > 0) {
        Fill(0, 0, W, y + 2);
    } else if (!c && y + h - 2 < H) {
        Fill(0, y + h - 2, W, H - (y + h - 2));
    }
}

// lit windows of the painted castle: each one flickers for itself
static void Windows(double t, int size, int ox, int oy) {
    static const float lights[2][2][2] = {
        {{10.52f, 31.f}, {13.42f, 34.58f}}, {{53.48f, 33.f}, {50.58f, 29.42f}}};
    for (int i = 0; i < 2; i++) {
        const float* at = lights[castle - 1][i];
        const float z = sinf(t * (2 + 3 * Rnd(i)) + i * 7) *
                        sinf(t * (5 + 4 * Rnd(i + .5)) + i);
        const float a = (1 - nearK * .8f) * (.3f + .3f * z);
        if (px) {
            const float u = MAX(1, size / 4);
            TintLight(1, .61f, .24f, a);
            Fill(floorf(at[0] * 4) * u - ox, floorf(at[1] * 4) * u - oy, u, u);
        } else {
            TintLight(1, .58f, .22f, a);
            Shape(SHAPE_GLOW, (at[0] - .45f) * size - ox,
                  (at[1] - .45f) * size - oy, .9f * size, .9f * size);
        }
    }
}

// the two painted clocks show the real time; in castle 2 they hang upside down
// and go backwards
static void Hands(int size, int ox, int oy) {
    static const float clocks[2][3] = {{51.3f, 9.85f, .8f}, {32.5f, 26.35f, .9f}};
    const bool turned = castle == 2;
    if (size < 12) {
        return;
    }
    const time_t now = time(NULL);
    const struct tm* tm = localtime(&now);
    const float minute = tm ? tm->tm_min / 60.f : 0;
    const float value[2] = {tm ? (tm->tm_hour % 12 + minute) / 12 : 0, minute};
    Tint(.047f, .039f, .063f, 1);
    for (int i = 0; i < 4; i++) {
        const float* k = clocks[i / 2];
        const float v = value[i % 2], q = (turned ? .5f - v : v) * TAU;
        const float n = k[2] * (i % 2 ? .85f : .5f) * size;
        const float x = (turned ? 64 - k[0] : k[0]) * size - ox;
        const float y = (turned ? 64 - k[1] : k[1]) * size - oy;
        if (px) {
            const float u = MAX(1, size / 4);
            for (float d = 0; d <= n; d += u) {
                Fill(floorf((x + sinf(q) * d + ox) / u) * u - ox,
                     floorf((y - cosf(q) * d + oy) / u) * u - oy, u, u);
            }
        } else {
            Stroke(x, y, x + sinf(q) * n, y - cosf(q) * n,
                   MAX(1.2f, size * (i % 2 ? .08f : .12f)));
        }
    }
}

// bats: they burst out of the top of the keep when the view comes close to it,
// and again after a while
static void Bats(double t, int size, int ox, int oy) {
    static const float keep[3][2] = {{38.95f, 5.2f}, {36.2f, 6.2f}, {33.6f, 6.6f}};
    static double start = -100;
    static int flock, from;
    static bool armed = true;
    const bool turned = castle == 2;
    const File* f = Get("bats%s", px ? "_px" : "");
    const float x0 = (turned ? 64 - keep[0][0] : keep[0][0]) * size - ox;
    const float y0 = (turned ? 64 - keep[0][1] : keep[0][1]) * size - oy;
    const bool close = size * 8 > H * .25f && x0 > W * .06f && x0 < W * .94f &&
                       y0 > H * .03f && y0 < H * .97f;
    if (!close) {
        armed = true;
    } else if (armed || t - start > 15) {
        start = t;
        flock++;
        from = castle;
        armed = false;
    }
    if (from != castle || t - start > 8) {
        return;
    }
    const float fw = f->w / 6.f, fh = fw * .75f; // six frames of a flap
    for (int i = 0; i < 22; i++) {
        const double e = i * 3.7 + flock * 50;
        const float u = t - start - i * .07 - Rnd(e) * .5;
        if (u < 0) {
            continue;
        }
        const float* k = keep[i % 5 < 3 ? 0 : i % 5 - 2];
        const float side = Rnd(e + .2) * 2 - 1;
        const float out = .6f * u + .75f * u * u; // slow, then fast
        const float x = (turned ? 64 - k[0] : k[0]) * size - ox +
                        (side * out * 1.25f + sinf(u * 3 + i) * .45f * MIN(u, 1)) *
                            size;
        const float y = (turned ? 64 - k[1] : k[1]) * size - oy +
                        (turned ? 1 : -1) * size *
                            (out * (.45f + .5f * Rnd(e + .6)) -
                             sinf(u * 2.2f + i * 2) * .4f * MIN(u, 1));
        float w = (.4f + .5f * u) * size * (.8f + .5f * Rnd(e + .8));
        if (x < -w || y < -w || x > W + w || y > H + w) {
            continue;
        }
        // a far bat has its own small sprite under the big one
        const bool small = px && w < fw * .9f;
        const float low = small ? 2 : 1;
        if (px) {
            w = small ? fw / 2 : fw * MAX(1, floorf(w / fw + .5f));
        }
        Tint(1, 1, 1, MIN(1, u * 5));
        Part(f, ((int)(u * 11 + i) % 6) * fw / low, small ? fh : 0, fw / low,
             fh / low, At(x - w / 2), At(y - w * .375f), w, w * .75f);
    }
}

// ---- the map -----------------------------------------------------------------

static const char mapVertex[] =
    "void main(){gl_Position=vec4(gl_VertexID==1?3.:-1.,"
    "gl_VertexID==2?3.:-1.,0.,1.);}";

// uCell: rows 0-63 the area colour, and in alpha: 1-2 known (2 visited), 4 the
// hero's room, 8 a room with an unvisited door, 16 open to the right, 32 open
// down, 64 and 128 a secret passage there that is still closed; rows 64-127:
// r g the cell in uArt, b a the two tones of the room.
static const char mapFragment[] =
    "uniform sampler2D uMask,uCell,uArt;\n"
    "uniform bool uBack;\n"
    "uniform ivec2 uOff;\n"
    "uniform int uK,uS,uT,uPx,uLook,uCastle,uKs,uNear;\n"
    // no divisions by a uniform, the GPU has none: uKs is log2(uK), uInv is
    // 1/uS, 1/uPx and 1/(3*uPx), uLod the mip level of uArt and its margin
    "uniform vec4 uInv;\n"
    "uniform vec2 uLod;\n"
    "out vec4 o;\n"
    "struct Cell{int c;float d;int bits;ivec2 at;};\n"
    // the ground outside: rooms under it that are not known give no hint
    "float ground(float x){return x<22.?41.2:x<40.?37.3"
    ":28.5+4.8*smoothstep(45.6,49.,x);}\n"
    "Cell cell(ivec2 p){\n"
    " Cell k=Cell(0,99.,0,ivec2(0));\n"
    " if(p.x<0||p.y<0||p.x>=64*uS||p.y>=64*uS)return k;\n"
    " int m=int(texelFetch(uMask,p>>uKs,0).r*255.+.5);\n"
    " k.c=m&7;k.d=float((m>>3)*uK);k.at=ivec2((vec2(p)+.5)*uInv.x);\n"
    " k.bits=int(texelFetch(uCell,k.at,0).a*255.+.5);\n"
    " ivec2 e=uS-1-(p-k.at*uS);\n"
    " if(((k.bits&64)!=0&&e.x<uT)||((k.bits&128)!=0&&e.y<uT))"
    "{k.c=min(k.c,1);k.d=float(uK);}\n"
    " return k;}\n"
    "bool isFree(Cell k){return k.c>=2&&k.c<=5;}\n"
    "bool mass(Cell k,ivec2 p){\n"
    " vec2 g=vec2(p)/float(uS);if(uCastle==2)g=64.-g;\n"
    " return k.c>0&&((k.bits&3)>0||g.y<=ground(g.x));}\n"
    // is there a door between two cells
    "bool isOpen(ivec2 a,ivec2 b){\n"
    " ivec2 d=abs(a-b);if(d.x+d.y!=1)return d.x+d.y==0;\n"
    " int f=int(texelFetch(uCell,min(a,b),0).a*255.+.5);\n"
    " return (f&(d.x==1?16:32))!=0;}\n"
    "const int B[16]=int[16](0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5);\n"
    "float bay(ivec2 p){"
    "p=ivec2(floor((vec2(p)+.5)*uInv.y));return "
    "(float(B[(p.x&3)+4*(p.y&3)])+.5)/16.;}\n"
    "float hash(ivec2 p){uint h=uint(p.x)*374761393u+uint(p.y)*668265263u;"
    "h=(h^(h>>13u))*1274126177u;return float((h^(h>>16u))&1023u)/1023.;}\n"
    "vec3 up(vec3 c,float f){return mix(c,vec3(1.),f);}\n"
    "vec3 rgb(int h){return vec3(float((h>>16)&255),float((h>>8)&255),"
    "float(h&255))/255.;}\n"
    "void main(){\n"
    " ivec2 p=ivec2(gl_FragCoord.xy)+uOff;\n" // the map pixel
    " Cell m=cell(p);\n"
    " int st=m.bits&3;\n"
    " bool space=isFree(m),fr=space&&st>0;\n"
    // the line lies in the wall, round the known free space; a door to a cell
    // that is not visited is an exit, one pixel thicker than the line
    " Cell L=Cell(0,0.,0,ivec2(0));\n"
    " int R=0;\n"
    " if(!space){if(m.d-float(uK)<=float(uT))R=uT;}\n"
    " else if(st<2){ivec2 r=p-m.at*uS,e=min(r,uS-1-r);"
    "if(min(e.x,e.y)<=uT)R=uT+1;}\n"
    // the cell is free before it is read; a pixel R or more inside its own cell
    // sees that cell only, so the first free one is the answer
    " if(R>0){ivec2 r=p-m.at*uS,e=min(r,uS-1-r);"
    "bool one=min(e.x,e.y)>=R&&m.d<99.;\n"
    " if(!one||(m.bits&3)!=0)for(int y=-R;y<=R;y++){"
    "for(int x=-R;x<=R;x++){\n"
    "  if(x*x+y*y>R*R+1||(x==0&&y==0))continue;\n"
    "  if(one){ivec2 n=p+ivec2(x,y),w=uS-1-(n-m.at*uS);\n" // as cell()
    "   if(((m.bits&64)!=0&&w.x<uT)||((m.bits&128)!=0&&w.y<uT))continue;\n"
    "   int f=int(texelFetch(uMask,n>>uKs,0).r*255.+.5)&7;\n"
    "   if(f>=2&&f<=5){L=m;break;}continue;}\n"
    "  Cell q=cell(p+ivec2(x,y));\n"
    "  int a=q.bits&3,b=L.bits&3;\n"
    "  if(!isFree(q)||a==0||(space&&!isOpen(m.at,q.at)))continue;\n"
    "  if(a>b||(a==b&&(q.bits&4)!=0))L=q;}\n"
    "  if(one&&L.bits!=0)break;}}\n"
    " int Ls=L.bits&3;\n"
    " bool way=space&&st<2&&Ls==2,line=!space&&Ls>0;\n"
    " ivec2 who=fr?m.at:L.at;\n"
    " vec3 area=texelFetch(uCell,who,0).rgb;\n"
    " vec4 I=texelFetch(uCell,who+ivec2(0,64),0);\n"
    " bool left=((fr?m.bits:L.bits)&8)!=0,known=(fr?st:Ls)==1,"
    "cur=(L.bits&4)!=0;\n"
    // a second tone along the walls
    " bool near=fr&&m.d<=float(uNear);\n"
    " ivec2 dv=ivec2((vec2(p)+.5)*uInv.z);"
    "bool dash=((dv.x+dv.y)&1)==0;\n"
    " bool far=uS<=6,water=m.c==3,plat=m.c==4||m.c==5;\n"
    " float b=bay(p);\n"
    " vec3 c=vec3(-1.);float solid=1.;\n" // c.r < 0: the background shows
    // the picture of the room, in the first two looks
    " vec4 t=vec4(0.);\n"
    " if(uLook<=2&&st==2&&uS>=24){\n"
    "  vec4 J=texelFetch(uCell,m.at+ivec2(0,64),0);\n"
    "  int n=int(J.r*255.+.5)+256*int(J.g*255.+.5);\n"
    "  vec2 z=vec2(textureSize(uArt,0));\n"
    "  float T=z.x/32.,l=uLod.x,e=uLod.y;\n"
    "  vec2 r=clamp((vec2(p-m.at*uS)+.5)*(T*uInv.x),e,T-e);\n"
    "  if(n<65535)t=textureLod(uArt,(r+vec2(float(n%32),float(n/32))*T)/z,l);}\n"
    " float lum=dot(t.rgb,vec3(.3,.59,.11))+(b-.5)*.05;\n"
    " int tone=lum>I.a?2:lum>I.b?1:0;\n"
    " if(uLook==3){\n" // ink: dark flat colour, thin light line
    "  c=rgb(0x07080c);\n"
    "  if(fr&&!known){\n"
    "   c=area*(far?.62:near?.24:.36);\n"
    "   if(water)c=mix(c,rgb(0x2f6fd0),.55)*(((p.y/uPx)&3)==0?1.25:1.);\n"
    "   if(plat)c=area*.75;}\n"
    "  if(line)c=known?(dash?area*.62:c):up(area,.38);\n"
    " }else if(uLook==4){\n" // silhouette: the rooms glow in the painted castle
    "  if(fr&&!known){\n"
    "   vec3 f=left?rgb(0x6a3f8e):rgb(0x6d4a2b);\n"
    "   c=f*(far?1.15:near?.72:1.);\n"
    "   if(water)c=mix(c,rgb(0x2f6fd0),.6);\n"
    "   if(plat)c=f*1.6;}\n"
    "  if(line&&!known)c=left?rgb(0xd9a8ff):rgb(0xf2c25e);\n"
    "  if(line&&known)c=dash?rgb(0x4a4152):c;\n"
    " }else if(uLook==5){\n" // parchment: sepia ink on light paper
    "  bool here=mass(m,p),rim=false;\n"
    "  if(!fr)for(int k=0;k<8;k++){\n"
    "   ivec2 q=p+uT*ivec2(k==0||k==4||k==5?1:k==1||k==6||k==7?-1:0,"
    "k==2||k==4||k==6?1:k==3||k==5||k==7?-1:0);\n"
    "   if(mass(cell(q),q)!=here)rim=true;}\n"
    "  float g=hash(p/(2*uPx));\n"
    "  c=rgb(0xcdb283)*(g>.93?.95:g<.05?1.04:1.);\n"
    "  int hq=((p.x+p.y)/uPx)&(uS<16?3:7);\n"
    "  if(here&&!fr)c=hq<(uS<16?1:2)?rgb(0x7d5b38):rgb(0xa98a5c);\n"
    "  if(rim)c=rgb(0x5a3c22);\n"
    "  if(fr&&!known){\n"
    "   c=mix(rgb(0xf6ead0),area,far?.55:near?.5:.22);\n"
    "   if(water)c=((p.y/uPx+((p.x/(3*uPx))&1))&3)==0?rgb(0x3f6a93)"
    ":rgb(0xa9c3cf);\n"
    "   if(plat)c=rgb(0x7d5b38);}\n"
    "  if(line)c=known?(dash?rgb(0x5a3c22):c):rgb(0x2c1a0e);\n"
    " }else{\n" // 1 living tiles, 2 engraving
    "  bool grave=uLook==2,real=!grave&&uS>=64,plain=uS<24,mid=uS<48;\n"
    "  if(!uBack)c=rgb(0x050509);\n"
    "  if(fr&&!known){\n"
    "   vec3 one=grave?(near?area:up(area,.35)):area*(far?.7:near?.3:.46);\n"
    "   vec3 two=tone==0?area*vec3(.13,.13,.2)"
    ":tone==1?area*(mid?vec3(.33,.31,.38):vec3(.46,.43,.5))"
    ":mid?area*.82:up(area,.42);\n"
    "   c=plain||t.a<.5?one:two;\n"
    "   if(!grave&&mid&&!plain&&b<(uS==24?.55:.25))c=one;\n"
    "   if(real&&t.a>.5)c=floor(pow(t.rgb,vec3(.85))*1.18*31.+b)/31.;\n"
    "   if(water)c=mix(c,rgb(0x2f6fd0),real?.12:.4);\n"
    "   if(!real&&plat)c=up(area,.2);\n"
    "  }else if(!space&&st==2&&t.a>.5&&!plain){\n" // the wall stays, but dark
    "   vec3 bare=max(c,vec3(0.));\n"
    "   c=real?max(mix(vec3(lum),area*.6,.45)*.2,uBack?vec3(.03):bare*.55)"
    ":tone==2?max(area*vec3(.13,.12,.17),bare):bare;\n"
    // over the painted castle it fades out away from the room
    "   if(uBack)solid=clamp(1.08-m.d/(float(uS)*.4),0.,1.);}\n"
    "  if(line)c=known?(dash?area*.55:c)"
    ":grave&&plain?area*vec3(.3,.3,.42):up(area,grave?.62:.5);\n"
    " }\n"
    " if(way)c=uLook==5?rgb(0xc23a1a):rgb(0xff8a2a);\n"
    " if(line&&!known&&cur)c=uLook==5?rgb(0xc23a1a):vec3(1.);\n"
    " if((line&&(!known||dash))||way)solid=1.;\n"
    " if(c.r<0.)solid=0.;\n"
    " o=vec4(c*solid,solid);}\n";

static const char quadVertex[] =
    "layout(location=0)in vec4 aPos;layout(location=1)in vec4 aColor;\n"
    "uniform vec2 uSize;out vec2 vAt;out vec4 vColor;\n"
    "void main(){vAt=aPos.zw;vColor=aColor;\n"
    "gl_Position=vec4(aPos.x/uSize.x*2.-1.,1.-aPos.y/uSize.y*2.,0.,1.);}";
static const char quadFragment[] =
    "uniform sampler2D uArt;in vec2 vAt;in vec4 vColor;out vec4 o;\n"
    "void main(){o=texture(uArt,vAt)*vColor;}";

static GLuint Program(const char* vertex, const char* fragment) {
    const char* version = (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION);
    const char* source[2] = {
        version && strstr(version, "ES")
            ? "#version 300 es\nprecision highp float;precision highp int;"
              "precision highp sampler2D;\n"
            : "#version 330 core\n"};
    const GLuint program = glCreateProgram();
    char log[1024] = "";
    GLint ok = 0;
    for (int i = 0; i < 2; i++) {
        const GLuint shader =
            glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        source[1] = i ? fragment : vertex;
        glShaderSource(shader, 2, source, NULL);
        glCompileShader(shader);
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            glGetShaderInfoLog(shader, sizeof(log), NULL, log);
            fprintf(stderr, "[castle map] shader: %s\n", log);
        }
        glAttachShader(program, shader);
        glDeleteShader(shader);
    }
    glLinkProgram(program);
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        glGetProgramInfoLog(program, sizeof(log), NULL, log);
        fprintf(stderr, "[castle map] program: %s\n", log);
        broken = true;
    }
    return program;
}

static void SetInt(const char* name, int value) { // of the map shader
    glUniform1i(glGetUniformLocation(mapProgram, name), value);
}

// a pass of one pixel with each program: the Switch driver compiles at the
// first draw
static void WarmUp(void) {
    glBindTexture(GL_TEXTURE_2D, front->tex); // Resize gives it its size
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, NULL);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, front->fbo);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, front->tex, 0);
    glViewport(0, 0, 1, 1);
    for (int i = 2; i >= 0; i--) { // any whole texture: ends on unit 0
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, cellTex);
    }
    glUseProgram(mapProgram);
    glUniform1i(mapAt[U_K], 1);
    glUniform1i(mapAt[U_S], 1);
    glUniform1i(mapAt[U_PX], 1);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glUseProgram(quadProgram);
    glUniform2f(quadSize, 1, 1);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    Tint(1, 1, 1, 1);
    Fill(0, 0, 1, 1);
    Flush();
}

static void Setup(void) {
    mapProgram = Program(mapVertex, mapFragment);
    quadProgram = Program(quadVertex, quadFragment);
    glUseProgram(mapProgram);
    SetInt("uMask", 0);
    SetInt("uCell", 1);
    SetInt("uArt", 2);
    static const char* const names[UNIFORMS] = {
        "uK",    "uS",   "uT",  "uPx",   "uLook", "uCastle",
        "uBack", "uOff", "uKs", "uNear", "uInv",  "uLod"};
    for (int i = 0; i < UNIFORMS; i++) {
        mapAt[i] = glGetUniformLocation(mapProgram, names[i]);
    }
    glUseProgram(quadProgram); // its picture is unit 0
    quadSize = glGetUniformLocation(quadProgram, "uSize");
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    for (int i = 0; i < 2; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(Corner),
                              (void*)(i * 4 * sizeof(float)));
    }
    MakeShapes();
    glGenTextures(1, &cellTex);
    glBindTexture(GL_TEXTURE_2D, cellTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 64, 128, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, NULL);
    glGenTextures(1, &fboTex);
    glGenFramebuffers(1, &fbo);
    for (int i = 0; i < 2; i++) {
        glGenTextures(1, &layers[i].tex);
        glGenFramebuffers(1, &layers[i].fbo);
    }
    if (!broken) {
        WarmUp();
    }
}

// A secret passage is a door only when its castle flag is set, as on the
// classic map (RevealSecretPassageOnMap); else 4 and 8 in map.door: a wall
static void SecretPassages(void) {
    extern u8 D_800A2BC0[]; // cell, side, flag, flag of castle 2; ends with 0
    for (const u8* p = D_800A2BC0; *p; p += 5) {
        const int down = p[2] == WALL_TOP || p[2] == WALL_BOTTOM;
        int x = p[0] - (p[2] == WALL_LEFT), y = p[1] - (p[2] == WALL_TOP);
        if (castle == 2) {
            x = 63 - x - !down;
            y = 63 - y - down;
        }
        u8* door = &map.door[y * 64 + x];
        *door = (*door & ~(5 << down)) |
                (g_CastleFlags[p[2 + castle]] ? 1 : 4) << down;
    }
}

static uint64_t known[64]; // the known cells by row, a bit a cell

// what the shader knows of each cell (mapFragment), into cellTex on unit 1
static void SendCells(void) {
    static u8 now[128][64][4], sent[128][64][4];
    static u8 way[LEN(map.rooms) + 1];
    const int hx = (int)HeroX(), hy = (int)HeroY();
    const int hero =
        hx >= 0 && hy >= 0 && hx < 64 && hy < 64 ? map.room[hy * 64 + hx] : 0;
    SecretPassages();
    memset(way, 0, sizeof(way));
    for (int i = 0; i < 64 * 64 * 2; i++) { // each cell and its two open sides
        const int a = i / 2, b = a + (i & 1 ? 64 : 1);
        if (!(map.door[a] >> (i & 1) & 1) || b >= 64 * 64) {
            continue;
        }
        const int ka = Known(a % 64, a / 64), kb = Known(b % 64, b / 64);
        if ((ka == 2) != (kb == 2)) {
            way[map.room[ka == 2 ? a : b]] = 1;
        }
    }
    for (int i = 0, n = 0; i < 64 * 64; i++) {
        static const u8 loading[3] = {112, 104, 122};
        u8* top = now[i / 64][i % 64];
        u8* low = now[64 + i / 64][i % 64];
        const int r = map.room[i];
        if (!r) {
            memset(top, 0, 4);
            low[0] = low[1] = 255;
            continue;
        }
        const int kind = map.rooms[r - 1].kind, area = map.rooms[r - 1].area;
        memcpy(top,
               kind == KIND_LOADING || area >= LEN(areas) ? loading
                                                          : areas[area].rgb, 3);
        top[3] = Known(i % 64, i / 64) | (hero == r) << 2 | way[r] << 3 |
                 map.door[i] << 4;
        low[0] = n;
        low[1] = n++ >> 8;
        low[2] = map.rooms[r - 1].low;
        low[3] = map.rooms[r - 1].high;
    }
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, cellTex);
    if (!memcmp(now, sent, sizeof(now))) {
        return;
    }
    memcpy(sent, now, sizeof(now));
    cells++;
    memset(known, 0, sizeof(known));
    for (int i = 0; i < 64 * 64; i++) {
        known[i / 64] |=
            (uint64_t)((now[i / 64][i % 64][3] & 3) != 0) << i % 64;
    }
    glTexSubImage2D(
        GL_TEXTURE_2D, 0, 0, 0, 64, 128, GL_RGBA, GL_UNSIGNED_BYTE, now);
}

static int LineUnit(void) { return px ? 1 : MAX(1, (H + 540) / 1080); }

// The rooms layer depends on the map pixel only, not on the screen or the time.
// So it is kept in a Layer, W x H, the map pixel p at floor-mod(p, size): a
// scroll draws only what comes into view, a still map draws nothing.
static int FloorMod(int a, int n) { return (a % n + n) % n; }

// draws these map pixels, at most a screen, into a layer: split where it
// wraps. With a colour it only fills them
static void RoomsRect(int x, int y, int w, int h, const float* fill) {
    for (int j = 0, rows; j < h; j += rows) {
        const int ty = FloorMod(y + j, H);
        rows = MIN(h - j, H - ty);
        for (int i = 0, cols; i < w; i += cols) {
            const int tx = FloorMod(x + i, W);
            cols = MIN(w - i, W - tx);
            glScissor(tx, ty, cols, rows);
            if (fill) {
                glClearBufferfv(GL_COLOR, 0, fill);
            } else {
                glUniform2i(mapAt[U_OFF], x + i - tx, y + j - ty);
                glDrawArrays(GL_TRIANGLES, 0, 3);
            }
        }
    }
}

// The same picture, cheaper: no pixel further than thick + 1 from a known cell
// gets anything but the one colour of the look, so only those go to the shader.
// Parchment paints the whole castle
static void Rooms(int x, int y, int w, int h, int size, int thick) {
    static const float ink[4] = {7 / 255.f, 8 / 255.f, 12 / 255.f, 1};
    static const float night[4] = {5 / 255.f, 5 / 255.f, 9 / 255.f, 1};
    static const float clear[4];
    if (look == CASTLE_MAP_PARCHMENT) {
        RoomsRect(x, y, w, h, NULL);
        return;
    }
    RoomsRect(x, y, w, h,
              look == CASTLE_MAP_INK ? ink : Backed() ? clear : night);
    // bands of map rows, each with one set of cells: a row of cells alone, and
    // the strip where it meets the next, which has both
    const int grow = thick + 1;
    uint64_t cells = 0;
    int top = 0, bottom = 0;
    for (int i = 0; i <= 129; i++) {
        const int r = i / 2;
        const uint64_t above = r ? known[r - 1] : 0;
        const uint64_t at = r < 64 ? known[r] : 0;
        const uint64_t next = i > 128 ? 0 : i & 1 ? at : above | at;
        const int start = r * size + (i & 1 ? grow : -grow);
        const int end = i & 1 ? (r + 1) * size - grow : r * size + grow;
        if (next == cells && start <= bottom) {
            bottom = MAX(bottom, end);
            continue;
        }
        const int y0 = MAX(top, y), y1 = MIN(bottom, y + h);
        for (int a = 0, b; y0 < y1 && a < 64; a = b + 1) { // its runs
            for (; a < 64 && !(cells >> a & 1); a++) {
            }
            for (b = a; b < 64 && cells >> b & 1; b++) {
            }
            const int x0 = MAX(a * size - grow, x);
            const int x1 = MIN(b * size + grow, x + w);
            if (a < b && x0 < x1) {
                RoomsRect(x0, y0, x1 - x0, y1 - y0, NULL);
            }
        }
        cells = next;
        top = start;
        bottom = end;
    }
}

// gives a texture the size of the picture, as the colour of target
static bool Allocate(GLuint texture, GLuint target) {
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, NULL);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, target);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, texture, 0);
    return glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) ==
           GL_FRAMEBUFFER_COMPLETE;
}

// the window-size textures, ahead of the first painted frame
static int texW, texH;

static void Resize(void) {
    texW = W;
    texH = H;
    front->key.w = back->key.w = 0; // nothing is in them
    glActiveTexture(GL_TEXTURE0);
    if (!Allocate(fboTex, fbo) || !Allocate(front->tex, front->fbo)) {
        broken = true; // the classic map stays
    }
    spare = Allocate(back->tex, back->fbo); // else a zoom is one frame
}

static RoomsKey KeyOf(int size) {
    const File* mask = Get("mask_%d_%d", castle, MIN(size, 64));
    const File* tiles =
        Tiled() ? Get("tiles_%d_%d", castle, TileTexels()) : NULL;
    const RoomsKey key = {
        W,
        H,
        size,
        px ? (size < 32 ? 1 : 2)
           : (size < 12 ? 1 : size < 48 ? 2 : size < 128 ? 3 : 4) * LineUnit(),
        px ? 1 : 2 * LineUnit(),
        look,
        castle,
        Backed(),
        cells,
        tiles ? tiles->w : 0,
        mask->tex,
        tiles ? tiles->tex : 0};
    return key;
}

// the map program draws into the layer what its key says
static void Aim(const Layer* l) {
    const RoomsKey* k = &l->key;
    const int step = MIN(k->size, 64);
    if (k->tiles) {
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, k->tiles);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, k->mask);
    glUseProgram(mapProgram);
    glUniform1i(mapAt[U_K], k->size / step);
    glUniform1i(mapAt[U_S], k->size);
    glUniform1i(mapAt[U_T], k->thick);
    glUniform1i(mapAt[U_PX], k->unit);
    glUniform1i(mapAt[U_LOOK], k->look);
    glUniform1i(mapAt[U_CASTLE], k->castle);
    glUniform1i(mapAt[U_BACK], k->backed);
    glUniform1i(mapAt[U_KS], k->size / step == 4 ? 2 : k->size / step == 2);
    glUniform1i(mapAt[U_NEAR], MAX(k->thick + 1, k->size / 10));
    glUniform4f(
        mapAt[U_INV], 1.f / k->size, 1.f / k->unit, 1.f / (3 * k->unit), 0);
    if (k->tiles) { // 32 room pictures across the sheet
        const float level = MAX(0, log2f(k->sheet / 32.f / k->size));
        glUniform2f(mapAt[U_LOD], level, .5f * exp2f(ceilf(level)));
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, l->fbo);
    glViewport(0, 0, W, H);
    glDisable(GL_BLEND); // it overwrites
    glEnable(GL_SCISSOR_TEST);
}

// back to the quads, into target
static void Aimed(GLuint target) {
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, target);
    glUseProgram(quadProgram);
}

// draws rows of the layer that are still missing, at most 1/parts of it. A
// layer that shows something else starts again, its top left at ox, oy
static void Build(
    Layer* l, int size, int ox, int oy, int parts, GLuint target) {
    const RoomsKey key = KeyOf(size);
    if (memcmp(&key, &l->key, sizeof(key))) {
        l->key = key;
        l->x = ox;
        l->y = oy;
        l->rows = 0;
    }
    const int rows = MIN(H - l->rows, (H + parts - 1) / parts);
    if (rows > 0) {
        Aim(l);
        Rooms(l->x, l->y + l->rows, W, rows, size, l->key.thick);
        Aimed(target);
        l->rows += rows;
    }
}

// lays the rooms over the picture in `target`; the batch is empty
static void DrawRooms(int size, int ox, int oy, GLuint target) {
    if (abs(ox - front->x) >= W || abs(oy - front->y) >= H) {
        front->key.w = 0; // nothing of it stays
    }
    Build(front, size, ox, oy, 1, target);
    const int dx = ox - front->x, dy = oy - front->y;
    if (dx || dy) { // the new columns, then the new rows beside them
        Aim(front);
        if (dx) {
            Rooms(dx > 0 ? front->x + W : ox, oy, abs(dx), H, size,
                  front->key.thick);
        }
        if (dy) {
            Rooms(MAX(ox, front->x), dy > 0 ? front->y + H : oy, W - abs(dx),
                  abs(dy), size, front->key.thick);
        }
        Aimed(target);
        front->x = ox;
        front->y = oy;
    }
    const float u = (float)FloorMod(ox, W) / W, v = (float)FloorMod(oy, H) / H;
    glActiveTexture(GL_TEXTURE0);
    Tint(1, 1, 1, 1);
    Quad(front->tex, 0, 0, W, H, u, v, u + 1, v + 1);
}

// the zoom step in work takes effect, then the presses that waited for it
static void Commit(void) {
    if (!next.on) {
        return;
    }
    next.on = false;
    Layer* l = front;
    front = back;
    back = l;
    zoom = next.zoom;
    goX = next.x;
    goY = next.y;
    Jump();
    goX = next.goX;
    goY = next.goY;
    Clamp();
    if (next.presses) {
        const int presses = next.presses;
        next.presses = 0;
        CastleView_Zoom(presses, next.px, next.py);
    }
}

// A part of the zoom step in work, after each painted frame. The step takes
// effect before the last part, which the next present draws like any missing
// rows. The labels come one frame after the view, as they always did
static void Zooming(GLuint target) {
    if (next.on) {
        const int size = steps[next.zoom];
        if (next.fresh) { // what the second layer shows may be far from here
            next.fresh = false;
            back->key.w = 0;
        }
        Build(back, size, Offset(next.x, size, W), Offset(next.y, size, H),
              ZOOM_PARTS, target);
        if (back->rows >= H - (H + ZOOM_PARTS - 1) / ZOOM_PARTS) {
            Commit();
        }
    }
}

// The frames of the hint picture show no map yet: half of the layer is drawn in
// each, so that the first painted frame has it
static void Ahead(GLuint target) {
    glBindVertexArray(vao);
    SendCells();
    glActiveTexture(GL_TEXTURE0);
    Build(front, Size(), OffsetX(), OffsetY(), 2, target);
}

// ---- marks -------------------------------------------------------------------

// o dark, w light, r red, b blue, X the given colour
static void Icon(const char* const* rows, int count, float x, float y, int k,
                 const u8* color) {
    static const u8 ink[4][4] = {{'o', 10, 7, 12}, {'r', 226, 70, 58},
                                 {'w', 255, 246, 220}, {'b', 79, 157, 255}};
    const int width = strlen(rows[0]);
    x = floorf(x - width * k / 2.f + .5f);
    y = floorf(y - count * k / 2.f + .5f);
    for (int j = 0; j < count; j++) {
        for (int i = 0, run; i < width; i += run) {
            const char c = rows[j][i];
            for (run = 1; i + run < width && rows[j][i + run] == c; run++) {
            }
            const u8* q = c == 'X' ? color : NULL;
            for (int n = 0; n < LEN(ink); n++) {
                q = ink[n][0] == c ? &ink[n][1] : q;
            }
            if (q) {
                Tint(q[0] / 255.f, q[1] / 255.f, q[2] / 255.f, 1);
                Fill(x + i * k, y + j * k, run * k, k);
            }
        }
    }
}

static const char* const iconSave[] = {"..ooo..", ".orrro.", "orwrrro", "orrrrro",
                                       "orrrrro", ".orrro.", "..ooo.."};
static const char* const iconWarp[] = {"..ooo..", ".obbbo.", "obowobo", "obwwwbo",
                                       "obowobo", ".obbbo.", "..ooo.."};
static const char* const iconHero[] = {"ooooooo", "owwwwwo", "owwwwwo", ".owwwo.",
                                       ".owwwo.", "..owo..", "...o..."};
static const char* const iconPin[] = {
    ".ooooo.", "oXXXXXo", "oXXwXXo", "oXwwwXo", "oXXwXXo",
    "oXXXXXo", ".oXXXo.", "..oXo..", "...o..."};
static const char* const iconDot[] = {"ooo", "oXo", "ooo"};

static void Frame(float x, float y, float r, float k) {
    x = floorf(x);
    y = floorf(y);
    Fill(x - r, y - r, 2 * r, k);
    Fill(x - r, y + r - k, 2 * r, k);
    Fill(x - r, y - r, k, 2 * r);
    Fill(x + r - k, y - r, k, 2 * r);
}

static void DrawMarks(double t, int size, int ox, int oy) {
    const int f = px ? 1 : 2 * LineUnit();
    const int k =
        px ? (size < 48 ? 1 : 2)
           : (size < 16 ? 1 : size < 48 ? 2 : size < 128 ? 3 : 5) * LineUnit();
    const bool blink = (int)(t * 2) & 1;
    for (int i = 0; i < map.count; i++) {
        static const u8 dot[2][3] = {{255, 90, 74}, {90, 168, 255}};
        const int kind = map.rooms[i].kind;
        const int cx = map.rooms[i].x, cy = map.rooms[i].y;
        if ((kind != KIND_SAVE && kind != KIND_WARP) || cx >= 64 * 256 ||
            cy >= 64 * 256 || Known(cx >> 8, cy >> 8) < 2) {
            continue;
        }
        const float x = cx / 256.f * size - ox, y = cy / 256.f * size - oy;
        if (size < 8) {
            Icon(iconDot, LEN(iconDot), x, y, 1, dot[kind == KIND_WARP]);
        } else {
            Icon(kind == KIND_SAVE ? iconSave : iconWarp, 7, x, y, k, NULL);
        }
    }
    if (g_WarpMapCursor[0]) { // the warp room picked: a frame that breathes
        const float x = (g_WarpMapCursor[1] + .5f) * size - ox;
        const float y = (g_WarpMapCursor[2] + .5f) * size - oy;
        const float r = floorf(size * .5f + (2.5f + 1.5f * sinf(t * 6)) * f);
        Tint(.04f, .03f, .05f, 1);
        Frame(x, y, r + f, 3 * f);
        Tint(1, .97f, .86f, 1);
        Frame(x, y, r, f);
    } else {
        // the colours of the kinds (map_hints.c), the last: the chosen one blinks
        static const u8 colors[][3] = {{255, 220, 32}, {255, 72, 64},
                                       {64, 224, 96}, {96, 200, 255},
                                       {255, 255, 255}};
        const MapHintSet* pins = MapHints_All();
        const MapHint* chosen = SelectedPin();
        for (int i = 0; i <= pins->count; i++) { // the chosen one last, on top
            const MapHint* h = i < pins->count ? &pins->hint[i] : chosen;
            const bool top = i == pins->count;
            if (!h || (!top && chosen && h->id == chosen->id) ||
                !MapHints_Shown(h, castle == 2, g_CastleMap)) {
                continue;
            }
            const int big = f * (top ? 2 : 1);
            Icon(iconPin, LEN(iconPin), (h->cx + h->px / 256.f) * size - ox,
                 (h->cy + h->py / 256.f) * size - oy - 4.5f * big, big,
                 colors[top && blink ? LEN(colors) - 1 : h->kind & 3]);
        }
    }
    if (!blink) {
        Icon(iconHero, LEN(iconHero), HeroX() * size - ox,
             HeroY() * size - oy - (size < 8 ? 4 : 6) * f, size < 32 ? f : f * 2,
             NULL);
    }
}

// ---- the frame ---------------------------------------------------------------

static void Paint(GLuint window) {
    static unsigned painted;
    const double t = HashRun() ? painted++ / 60. : SDL_GetTicks() / 1000.;
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glUseProgram(quadProgram);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glViewport(0, 0, W, H);
    glUniform2f(quadSize, W, H);
    SendCells();
    glActiveTexture(GL_TEXTURE0);

    viewX += (goX - viewX) * .2f;
    viewY += (goY - viewY) * .2f;
    const int size = Size(), ox = OffsetX(), oy = OffsetY();
    if (!Backed()) {
        Tint(0, 0, 0, 1);
        Fill(0, 0, W, H);
    } else {
        Sky(t); // covers all
        PaintedCastle(size, ox, oy);
        Windows(t, size, ox, oy);
        Hands(size, ox, oy);
        Bats(t, size, ox, oy);
    }
    Flush();
    DrawRooms(size, ox, oy, fbo);
    DrawMarks(t, size, ox, oy);
    Flush();

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, window);
    glViewport(0, 0, winW, winH);
    glUniform2f(quadSize, winW, winH);
    Tint(1, 1, 1, MIN(FullMap_Opacity(), 0x40) / 64.f);
    Quad(fboTex, 0, 0, W * U, H * U, 0, 1, 1, 0);
    Flush();
    Zooming(window);
}

// a part of a decoded file goes to the GPU: UPLOAD_BYTES a frame
static void Upload(File* f) {
    static const struct {
        GLenum inside, format, type;
    } kinds[] = {{GL_R8, GL_RED, GL_UNSIGNED_BYTE},
                 {GL_RGB5_A1, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1},
                 {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE}};
    const int depth = Depth(f);
    const int k = depth / 2;
    glActiveTexture(GL_TEXTURE0);
    if (!f->tex) {
        const GLenum wrap =
            !strncmp(f->name, "sky", 3) ? GL_MIRRORED_REPEAT : GL_CLAMP_TO_EDGE;
        glGenTextures(1, &f->tex);
        glBindTexture(GL_TEXTURE_2D, f->tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                        f->pixels ? GL_NEAREST : GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                        f->pixels || depth == 2 ? GL_NEAREST : GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, kinds[k].inside, f->w, f->h, 0,
                     kinds[k].format, kinds[k].type, NULL);
    }
    glBindTexture(GL_TEXTURE_2D, f->tex);
    const int rows = MIN(f->h - f->row, MAX(1, UPLOAD_BYTES / (f->w * depth)));
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, f->row, f->w, rows, kinds[k].format,
                    kinds[k].type, f->data + (size_t)f->row * f->w * depth);
    f->row += rows;
    if (f->row == f->h) {
        if (!f->pixels) {
            glGenerateMipmap(GL_TEXTURE_2D);
        }
        free(f->data);
        f->data = NULL;
        SDL_SetAtomicInt(&f->state, READY);
    }
}

// the map screen paints the window in this present; no map on the picture for
// a hint
static bool Paints(void) {
    return CastleView_On() && FullMap_Opacity() > 0 && !MapHints_Quiet();
}

// psyz asks before it draws the game picture: true when the map hides all of
// it. The sky (or black) fills the whole picture with alpha 1
static bool Covers(int w, int h) {
    return mapProgram && Paints() && FullMap_Opacity() >= 0x40 &&
           W * U >= w && H * U >= h; // false in the frame of a window resize
}

// Psyz owns the context: everything goes back as it was.
static void Underlay(int w, int h) {
    static const GLenum flags[] = {GL_BLEND, GL_SCISSOR_TEST, GL_DEPTH_TEST,
                                   GL_STENCIL_TEST, GL_CULL_FACE};
    File* upload = NULL;
    winW = w;
    winH = h;
    if (!maxTexture) {
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTexture);
    }
    for (int i = 0; i < FILES; i++) {
        File* f = &files[i];
        const int state = SDL_GetAtomicInt(&f->state);
        if (!f->name[0] || state == DECODING) {
            continue;
        }
        if (!f->want) {
            glDeleteTextures(1, &f->tex);
            free(f->data);
            free(f->alpha);
            f->name[0] = 0;
        } else if (state == DECODED && !upload) {
            upload = f;
        }
    }
    const bool paint = Paints();
    const bool ahead = CastleView_On() && MapHints_Quiet();
    if (!paint) {
        Commit(); // no map on screen: a zoom step needs no parts
    }
    // the programs are built with the first present of the game, not when the
    // map opens
    const bool setup = !mapProgram && CastleView_HasFiles();
    const bool resize = W && !broken && (texW != W || texH != H);
    if (!setup && !upload && !paint && !ahead && !(resize && mapProgram)) {
        return;
    }
    GLint program, array, buffer, active, texture[3], draw, view[4], blend[6];
    GLint align, length, unpack, box[4];
    GLboolean on[LEN(flags)];
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &array);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_VIEWPORT, view);
    glGetIntegerv(GL_SCISSOR_BOX, box);
    glGetIntegerv(GL_BLEND_SRC_RGB, &blend[0]);
    glGetIntegerv(GL_BLEND_DST_RGB, &blend[1]);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &blend[2]);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &blend[3]);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &blend[4]);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &blend[5]);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &align);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &length);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack);
    for (int i = 0; i < LEN(texture); i++) {
        glActiveTexture(GL_TEXTURE0 + i);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture[i]);
    }
    for (int i = 0; i < LEN(flags); i++) {
        on[i] = glIsEnabled(flags[i]);
        glDisable(flags[i]);
    }
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);

    if (setup) {
        glActiveTexture(GL_TEXTURE0);
        Setup();
    }
    if (upload) {
        Upload(upload);
    }
    if (resize && mapProgram && !broken) {
        Resize();
    }
    if (paint && !broken) {
        Paint(draw);
    } else if (ahead && !broken) {
        Ahead(draw);
    }

    for (int i = 0; i < LEN(texture); i++) {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, texture[i]);
    }
    for (int i = 0; i < LEN(flags); i++) {
        if (on[i]) {
            glEnable(flags[i]);
        } else {
            glDisable(flags[i]);
        }
    }
    glActiveTexture(active);
    glUseProgram(program);
    glBindVertexArray(array);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
    glViewport(view[0], view[1], view[2], view[3]);
    glScissor(box[0], box[1], box[2], box[3]);
    glBlendFuncSeparate(blend[0], blend[1], blend[2], blend[3]);
    glBlendEquationSeparate(blend[4], blend[5]);
    glPixelStorei(GL_UNPACK_ALIGNMENT, align);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, length);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, unpack);
}
