// SPDX-License-Identifier: AGPL-3.0-or-later
// Candle light in the rooms with a light (room_light.h). Two GP0 commands a
// frame. KEEP, between the walls and the figures: a copy of the wall picture,
// and a third of the stone map (the relief of the walls). APPLY, after the
// figures: the light over the finished picture; a pixel that left the copy is
// a figure. The stone map lies on the room, not on the screen: it stays right
// while the camera moves and the next one is not ready.
#include <game.h>
#include <psyz/gpu.h>
#include <psyz/video.h>
#include <stdio.h>
#include "room_light.h" // before windows.h of glad: it has its own "far"
#ifdef _WIN32
#include <glad/glad.h>
#else
#include <GLES3/gl3.h>
#endif
#include "castle_view.h"
#include "glass_light.h"
#include "hero_relief.h"
#include "room_light_glsl.h"
#include "save_light.h"
#include "light_tune.h"
#include "light_page.h"

extern int g_Dithering; // sotn.ini, ini_keys.c

extern s32 g_SlideSide; // 4CE2C.c: -1 none, else a room slide runs
_Static_assert((int)TUNE_CRYSTAL == LIGHT_KINDS, "the kinds of light_tune.h");

#define LIGHT_GP0 0x12 // a NOP on the PS1 GPU
#define FADE 15        // frames a light comes and goes
#define BUILDS 2       // visibility maps a frame at most
#define MAP_PARTS 3    // frames a stone map takes
#define FIELD 4        // px of a texel of the light field, as in P4
enum { ROOM_CELLS = 64, ROOM_TILES = ROOM_CELLS * 256 };
// the points of the view that Cover() asks; SEE: a visibility cell this lit
// sees its flame
enum { GRID_X = 32, GRID_Y = 18, SEE = 192 };

enum { PART_KEEP, PART_APPLY, PART_SKY, PARTS };
// texture units; unit 0 is psyz's
enum {
    UNIT_SCENE = 1,
    UNIT_KEEP,
    UNIT_MAP,
    UNIT_FIELD,                 // four of them
    UNIT_WORK = UNIT_FIELD + 4, // the input of P2 and P3, the visibility
    UNIT_GLASS,                 // of the save crystal
    UNIT_DEPTH,
    UNIT_HERO,
    UNIT_SKY,
    UNIT_RAYS, // three of glass_light.c
};
// the stone map is twice there: one shows while the other is made
enum {
    TEX_H,
    TEX_LOC,
    TEX_MAP,
    TEX_FIELD = TEX_MAP + 2,
    GRIDS = TEX_FIELD + 4
};
// the targets of the first grids, of the field, the copies, their read side
enum {
    FBO_H,
    FBO_LOC,
    FBO_MAP,
    FBO_FIELD = FBO_MAP + 2,
    FBO_KEEP,
    FBO_SKY,
    FBO_READ,
    FBOS
};
enum { P1, P2, P3, P4, P5, PROGRAMS };

typedef struct {
    const LightSource* src; // NULL: free
    int x, y, fade;         // room px; 0..FADE
    int mx, my;             // where vis is made from
    bool seen, dirty;       // dirty: vis is not on the GPU
    u8 vis[LIGHT_CELLS * LIGHT_CELLS];
} Slot;

typedef struct {
    O_TAG;
    u_long code[1]; // LIGHT_GP0 | buf << 2 | part
} LightPrim;

typedef struct {
    int n, id;
    int gem; // the light of the save crystal, -1: none
    float strength, shine, relief, faint;
    int l, t; // the room's corner in draw coordinates
    int room; // s_Room of this frame
    float dark;
    float dcol[3];  // the colour of the dark
    float wall[3];  // front stone: lit part, depth px, part darker
    float vol;      // relief in the dark
    float glow[GLASS_WINS][3]; // window panes
    int glows;
    float gate[3]; // a teleport disc: middle, its layer of vis, LIGHT_ALL: none
    bool still;    // the stone map stays as it is
    float light[LIGHT_ALL][4], col[LIGHT_ALL][4], sway[LIGHT_ALL][3];
    struct {
        int x, y, w, h, pose; // draw coordinates; w 0: he is not there
        bool left;
    } hero;
} Frame;

static Slot s_Slot[LIGHT_MAX]; // the index is its layer of vis
static Fire s_Fire[FIRE_MAX];
// the map of fire i of s_Fire: layer LIGHT_MAX + i of uVis
static struct {
    int x, y, reach; // room px it is from; reach 0: none
    bool open, dirty; // open: x, y is not in stone; dirty: not on the GPU
    u8 vis[LIGHT_CELLS * LIGHT_CELLS];
} s_FireMap[FIRE_MAX];
static Frame s_Frame[2]; // one for each frame buffer
static u8 s_Stone[ROOM_TILES], s_Depth[ROOM_TILES];
static int s_DepthW, s_DepthH; // of the loaded room, in tiles
static bool s_NewDepth;
static bool s_Sky;              // a far picture shows between the front tiles
static bool s_Native;           // the loaded room is of Saturn planes
static int s_Room;              // counts the loads
static int s_UpW, s_UpH;        // of the depth on the GPU
static const LightTune* s_Tune; // the numbers of the room on screen
static float s_Dark;
static float s_Cov, s_Mean[3]; // of Cover(), eased
static int s_Fresh; // frames after a cut: lights and darkness come at once
static bool s_On;
static u32 s_OnAt; // g_Timer then
// the last two poses of Alucard: a queued frame may still need the older one
static u8 s_Hero[2][RELIEF_SIZE * RELIEF_SIZE * 4];

static int s_Gl; // 0: not made yet, 1: made, -1: it failed
static GLuint s_Program[PROGRAMS], s_Vao, s_Fbo[FBOS];
static GLuint s_Tex[GRIDS], s_KeepTex, s_DepthTex, s_VisTex, s_HeroTex,
    s_SkyTex;
static int s_HeroUp; // the pose on the GPU
static int s_W, s_H, s_Res, s_GridW, s_GridH;
static int s_KeptId, s_KeptClip[4]; // the last KEEP
static int s_SkyId, s_SkyClip[4];   // the last SKY
static int s_Map;                   // 0 or 1: the stone map that shows
static int s_MapRoom;               // and its room; 0: none
static int s_Part;                  // of the other map: the next part
static int s_At[3][2]; // room px of texel 0: of the two maps, of H and Loc
static struct {
    GLint res, off, clip, skyOk;
} s_1;
static GLint s_2Inv;
static struct {
    GLint inv, org, tiles;
} s_3;
static struct {
    GLint map, off, org, n, light, col, sway;
    GLint strength, faint, gem, soft, gate;
} s_Lit[2]; // P4 and P5
static struct {
    GLint keepOk, res, inv, dark, hero, shine, relief, rays, slant;
    GLint dcol, wall, vol, glows, glow;
} s_5;

static void Bind(int unit, GLuint tex) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, tex);
}

static GLuint Texture(GLenum target, GLint min, GLint mag) {
    GLuint tex = 0;

    glActiveTexture(GL_TEXTURE0 + UNIT_WORK);
    glGenTextures(1, &tex);
    glBindTexture(target, tex);
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, min);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, mag);
    glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return tex;
}

static GLint At(int part, const char* name) {
    return glGetUniformLocation(s_Program[part], name);
}

static void Sampler(int part, const char* name, int unit) {
    glUniform1i(At(part, name), unit);
}

static bool Setup(void) {
    static const char* const source[PROGRAMS] = {
        ROOM_LIGHT_P1, ROOM_LIGHT_P2, ROOM_LIGHT_P3, ROOM_LIGHT_P4,
        ROOM_LIGHT_P5};
    static const GLenum four[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1,
                                  GL_COLOR_ATTACHMENT2, GL_COLOR_ATTACHMENT3};

    for (int i = 0; i < PROGRAMS; i++) {
        s_Program[i] = CastleView_Program(ROOM_LIGHT_VS, source[i]);
        if (!s_Program[i]) {
            return false;
        }
    }
    glUseProgram(s_Program[P1]);
    Sampler(P1, "uScene", UNIT_SCENE);
    Sampler(P1, "uSky", UNIT_SKY);
    s_1.res = At(P1, "uRes");
    s_1.off = At(P1, "uOff");
    s_1.clip = At(P1, "uClip");
    s_1.skyOk = At(P1, "uSkyOk");
    glUseProgram(s_Program[P2]);
    Sampler(P2, "uH", UNIT_WORK);
    s_2Inv = At(P2, "uInv");
    glUseProgram(s_Program[P3]);
    Sampler(P3, "uLoc", UNIT_WORK);
    Sampler(P3, "uDepth", UNIT_DEPTH);
    glUniform1f(At(P3, "uK"), 1.2f);
    s_3.inv = At(P3, "uInv");
    s_3.org = At(P3, "uOrg");
    s_3.tiles = At(P3, "uTiles");
    for (int i = 0; i < 2; i++) {
        const int part = P4 + i;

        glUseProgram(s_Program[part]);
        Sampler(part, "uMap", UNIT_MAP);
        Sampler(part, "uVis", UNIT_WORK);
        Sampler(part, "uGlass", UNIT_GLASS);
        s_Lit[i].map = At(part, "uMapOff");
        s_Lit[i].off = At(part, "uOff");
        s_Lit[i].org = At(part, "uOrg");
        s_Lit[i].n = At(part, "uN");
        s_Lit[i].light = At(part, "uL");
        s_Lit[i].col = At(part, "uC");
        s_Lit[i].sway = At(part, "uS");
        s_Lit[i].strength = At(part, "uStrength");
        s_Lit[i].faint = At(part, "uFar");
        s_Lit[i].gem = At(part, "uGem");
        s_Lit[i].soft = At(part, "uSoftGlass");
        s_Lit[i].gate = At(part, "uGate");
    }
    Sampler(P5, "uScene", UNIT_SCENE);
    Sampler(P5, "uKeep", UNIT_KEEP);
    Sampler(P5, "uF0", UNIT_FIELD);
    Sampler(P5, "uF1", UNIT_FIELD + 1);
    Sampler(P5, "uF2", UNIT_FIELD + 2);
    Sampler(P5, "uF3", UNIT_FIELD + 3);
    Sampler(P5, "uHero", UNIT_HERO);
    Sampler(P5, "uLit", UNIT_RAYS);
    Sampler(P5, "uAir", UNIT_RAYS + 1);
    Sampler(P5, "uSky", UNIT_RAYS + 2);
    s_5.keepOk = At(P5, "uKeepOk");
    s_5.res = At(P5, "uRes");
    s_5.inv = At(P5, "uInv");
    s_5.dark = At(P5, "uDark");
    s_5.hero = At(P5, "uHeroAt");
    s_5.shine = At(P5, "uShine");
    s_5.relief = At(P5, "uRelief");
    s_5.rays = At(P5, "uRays");
    s_5.slant = At(P5, "uSlant");
    s_5.dcol = At(P5, "uDarkCol");
    s_5.wall = At(P5, "uWall");
    s_5.vol = At(P5, "uVol");
    s_5.glows = At(P5, "uGlows");
    s_5.glow = At(P5, "uGlow");

    for (int i = 0; i < GRIDS; i++) {
        const bool mips = i <= TEX_LOC;

        s_Tex[i] = Texture(GL_TEXTURE_2D,
                           mips             ? GL_LINEAR_MIPMAP_NEAREST
                           : i >= TEX_FIELD ? GL_LINEAR
                                            : GL_NEAREST,
                           mips || i >= TEX_FIELD ? GL_LINEAR : GL_NEAREST);
        if (mips) { // P2 and P3 read no smaller one
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 4);
        }
    }
    s_KeepTex = Texture(GL_TEXTURE_2D, GL_NEAREST, GL_NEAREST);
    s_SkyTex = Texture(GL_TEXTURE_2D, GL_NEAREST, GL_NEAREST);
    s_DepthTex = Texture(GL_TEXTURE_2D, GL_NEAREST, GL_NEAREST);
    s_HeroTex = Texture(GL_TEXTURE_2D, GL_NEAREST, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, RELIEF_SIZE, RELIEF_SIZE, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    s_VisTex = Texture(GL_TEXTURE_2D_ARRAY, GL_LINEAR, GL_LINEAR);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_R8, LIGHT_CELLS, LIGHT_CELLS,
                 LIGHT_ALL, 0, GL_RED, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffers(FBOS, s_Fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, s_Fbo[FBO_FIELD]);
    glDrawBuffers(4, four);
    glGenVertexArrays(1, &s_Vao); // the triangle needs no buffer
    return true;
}

static bool Made(void) {
    if (!s_Gl) {
        s_Gl = Setup() ? 1 : -1;
        if (s_Gl < 0) {
            fprintf(stderr, "[room light] the shaders do not build\n");
        }
    }
    return s_Gl > 0;
}

static void Alloc(GLuint tex, int w, int h, bool half) {
    Bind(UNIT_WORK, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, half ? GL_RGBA16F : GL_RGBA8, w, h, 0,
                 GL_RGBA, half ? GL_HALF_FLOAT : GL_UNSIGNED_BYTE, NULL);
}

static void Attach(int fbo, int i, GLuint tex) {
    glBindFramebuffer(GL_FRAMEBUFFER, s_Fbo[fbo]);
    glFramebufferTexture2D(
        GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + i, GL_TEXTURE_2D, tex, 0);
}

static bool Complete(void) {
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

// the grid and the copy at the canvas size
static bool Size(int w, int h, int res) {
    bool ok = true;

    if (w == s_W && h == s_H && res == s_Res) {
        return true;
    }
    // a tile more, and the last texel is never on the canvas: a flat wall for
    // what the camera uncovers before the next map
    s_GridW = (w + 32) & ~15;
    s_GridH = (h + 32) & ~15;
    for (int i = 0; i < TEX_FIELD; i++) {
        Alloc(s_Tex[i], s_GridW, s_GridH, false);
        Attach(FBO_H + i, 0, s_Tex[i]);
        ok = ok && Complete();
    }
    // half floats: the geom shader of psyz draws to them on every platform too
    for (int i = 0; i < 4; i++) {
        Alloc(s_Tex[TEX_FIELD + i], s_GridW / FIELD, s_GridH / FIELD, true);
        Attach(FBO_FIELD, i, s_Tex[TEX_FIELD + i]);
    }
    ok = ok && Complete();
    Alloc(s_KeepTex, w * res, h * res, false);
    Attach(FBO_KEEP, 0, s_KeepTex);
    ok = ok && Complete();
    Alloc(s_SkyTex, w, h, false);
    Attach(FBO_SKY, 0, s_SkyTex);
    ok = ok && Complete();
    s_W = w;
    s_H = h;
    s_Res = res;
    s_KeptId = s_SkyId = s_MapRoom = 0;
    return ok;
}

static bool Ready(const PsyzCanvasPass* pass) {
    if (Made() && !Size(pass->w, pass->h, pass->res)) {
        s_Gl = -1;
        fprintf(
            stderr, "[room light] no framebuffer %dx%d\n", pass->w, pass->h);
    }
    return s_Gl > 0;
}

// a row of the grid: y and h in its px; to: px of a texel
static void Target(int fbo, int y, int h, int to) {
    glBindFramebuffer(GL_FRAMEBUFFER, s_Fbo[fbo]);
    glViewport(0, 0, s_GridW / to, s_GridH / to);
    glScissor(0, y / to, s_GridW / to, h / to);
}

// the draw area of the scene, one game px = to px; psyz draws on after it
static void Copy(const PsyzCanvasPass* pass, int fbo, int to) {
    const int res = pass->res;
    const int x0 = pass->clip[0], y0 = pass->clip[1];
    const int x1 = x0 + pass->clip[2], y1 = y0 + pass->clip[3];

    glBindFramebuffer(GL_READ_FRAMEBUFFER, s_Fbo[FBO_READ]);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, pass->scene, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_Fbo[fbo]);
    glScissor(x0 * to, y0 * to, (x1 - x0) * to, (y1 - y0) * to);
    glBlitFramebuffer(x0 * res, y0 * res, x1 * res, y1 * res, x0 * to, y0 * to,
                      x1 * to, y1 * to, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    // psyz does not set the viewport again
    glBindFramebuffer(GL_FRAMEBUFFER, pass->target);
    glViewport(0, 0, pass->w * res, pass->h * res);
    glActiveTexture(GL_TEXTURE0);
}

// Psyz_VideoCanvasPass at SKY: the front tiles are not on the canvas yet
static void DrawSky(const PsyzCanvasPass* pass, void* user) {
    const Frame* f = user;

    if (Ready(pass)) {
        Copy(pass, FBO_SKY, 1);
        s_SkyId = f->id;
        memcpy(s_SkyClip, pass->clip, sizeof(s_SkyClip));
    }
}

// a wall without relief, until the first stone map of a room is there
static void Flat(const Frame* f) {
    static const float flat[4] = {128 / 255.f, 128 / 255.f, .25f, 1};

    Target(FBO_MAP + s_Map, 0, s_GridH, 1);
    glClearBufferfv(GL_COLOR, 0, flat);
    s_MapRoom = f->room;
    s_Part = 0;
}

// the next part of the hidden stone map; after the last one it shows
static void Stone(const PsyzCanvasPass* pass, const Frame* f, int x, int y) {
    const int hidden = !s_Map;

    if (!s_Part) {
        // the grid stays on the room's tiles, so the relief does not crawl
        const int ox = (x & 15) - 16, oy = (y & 15) - 16;

        s_At[2][0] = ox - x;
        s_At[2][1] = oy - y;
        Target(FBO_H, 0, s_GridH, 1);
        Bind(UNIT_SCENE, pass->scene);
        Bind(UNIT_SKY, s_SkyTex);
        glUseProgram(s_Program[P1]);
        glUniform1i(s_1.res, pass->res);
        glUniform1i(
            s_1.skyOk, s_SkyId == f->id &&
                           !memcmp(s_SkyClip, pass->clip, sizeof(s_SkyClip)));
        glUniform2f(s_1.off, (float)ox, (float)oy);
        glUniform4f(s_1.clip, (float)pass->clip[0], (float)pass->clip[1],
                    (float)(pass->clip[0] + pass->clip[2]),
                    (float)(pass->clip[1] + pass->clip[3]));
        glDrawArrays(GL_TRIANGLES, 0, 3);
        Bind(UNIT_WORK, s_Tex[TEX_H]);
        glGenerateMipmap(GL_TEXTURE_2D);

        Target(FBO_LOC, 0, s_GridH, 1);
        glUseProgram(s_Program[P2]);
        glUniform2f(s_2Inv, 1.f / s_GridW, 1.f / s_GridH);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        Bind(UNIT_WORK, s_Tex[TEX_LOC]);
        glGenerateMipmap(GL_TEXTURE_2D);
    } else {
        const int half = s_GridH / 2;

        Target(FBO_MAP + hidden, (s_Part - 1) * half, half, 1);
        Bind(UNIT_WORK, s_Tex[TEX_LOC]);
        glUseProgram(s_Program[P3]);
        glUniform2f(s_3.inv, 1.f / s_GridW, 1.f / s_GridH);
        glUniform2f(s_3.org, (float)-s_At[2][0], (float)-s_At[2][1]);
        glUniform2f(s_3.tiles, (float)s_UpW, (float)s_UpH);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    if (++s_Part == MAP_PARTS) {
        s_Part = 0;
        s_Map = hidden;
        memcpy(s_At[hidden], s_At[2], sizeof(s_At[2]));
    }
}

// Psyz_VideoCanvasPass at KEEP: the walls are on the canvas
static void DrawKeep(const PsyzCanvasPass* pass, void* user) {
    const Frame* f = user;
    int parts = 1;

    if (!Ready(pass)) {
        return;
    }
    Bind(UNIT_DEPTH, s_DepthTex);
    // not for the queued frame of a room that is gone: it keeps its own
    if (s_NewDepth && f->room == s_Room) {
        s_NewDepth = false;
        s_UpW = s_DepthW;
        s_UpH = s_DepthH;
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, s_DepthW, s_DepthH, 0, GL_RED,
                     GL_UNSIGNED_BYTE, s_Depth);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    }
    glBindVertexArray(s_Vao);
    if (s_MapRoom != f->room) {
        // a new room shows at once as it stays. Not a fire in a dark corner of
        // the game: it fades in, and a hitch in a fight is worse
        Flat(f);
        parts = f->dark > 0 ? MAP_PARTS : 1;
    } else if (f->still) {
        parts = 0;
    }
    while (parts--) {
        Stone(pass, f, pass->x + f->l, pass->y + f->t);
    }
    Copy(pass, FBO_KEEP, pass->res);
    s_KeptId = f->id;
    memcpy(s_KeptClip, pass->clip, sizeof(s_KeptClip));
}

// what P4 and P5 share; x, y: the room on the canvas
static void Lit(int part, const Frame* f, int x, int y, int gem, float soft) {
    glUseProgram(s_Program[part]);
    glUniform1i(glGetUniformLocation(s_Program[part], "uDots"), g_Dithering);
    part -= P4;
    glUniform2f(s_Lit[part].map, (float)(s_At[s_Map][0] + x),
                (float)(s_At[s_Map][1] + y));
    glUniform2f(
        s_Lit[part].off, (float)((x & 15) - 16), (float)((y & 15) - 16));
    glUniform2f(s_Lit[part].org, (float)x, (float)y);
    glUniform1f(s_Lit[part].strength, f->strength);
    glUniform1f(s_Lit[part].faint, f->faint);
    glUniform1i(s_Lit[part].gem, gem);
    glUniform1f(s_Lit[part].soft, soft);
    glUniform3fv(s_Lit[part].gate, 1, f->gate);
    glUniform1i(s_Lit[part].n, f->n);
    if (f->n) {
        glUniform4fv(s_Lit[part].light, f->n, f->light[0]);
        glUniform4fv(s_Lit[part].col, f->n, f->col[0]);
        glUniform3fv(s_Lit[part].sway, f->n, f->sway[0]);
    }
}

// Psyz_VideoCanvasPass at APPLY: the figures are on the canvas too
static void DrawApply(const PsyzCanvasPass* pass, void* user) {
    const Frame* f = user;
    const int res = pass->res;
    const int x = pass->x + f->l, y = pass->y + f->t;

    if (!Ready(pass)) {
        return;
    }
    // first: they draw into targets of their own
    float soft = 0;
    const int buf = f == &s_Frame[1];
    const GLuint glass = f->gem < 0 ? 0 : SaveLight_Cube(buf, &soft);
    GlassLit lit = {0};
    // the frame of the warm-up (id -1) is not one of s_Frame
    const bool rays =
        f->id != -1 && GlassLight_Draw(buf, pass->w, pass->h, x, y, &lit);
    Bind(UNIT_RAYS, lit.lit);
    Bind(UNIT_RAYS + 1, lit.air);
    Bind(UNIT_RAYS + 2, lit.sky);
    const int gem = glass ? f->gem : -1;
    glActiveTexture(GL_TEXTURE0 + UNIT_GLASS);
    glBindTexture(GL_TEXTURE_CUBE_MAP, glass);
    // no copy of this frame: all wall, never a frame without the light
    const bool kept = s_KeptId == f->id &&
                      !memcmp(s_KeptClip, pass->clip, sizeof(s_KeptClip));
    if (s_MapRoom != f->room) {
        Flat(f);
    }
    Bind(UNIT_SCENE, pass->scene);
    Bind(UNIT_KEEP, s_KeepTex);
    Bind(UNIT_MAP, s_Tex[TEX_MAP + s_Map]);
    for (int i = 0; i < 4; i++) {
        Bind(UNIT_FIELD + i, s_Tex[TEX_FIELD + i]);
    }
    glActiveTexture(GL_TEXTURE0 + UNIT_WORK);
    glBindTexture(GL_TEXTURE_2D_ARRAY, s_VisTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (int i = 0; i < LIGHT_MAX; i++) {
        if (s_Slot[i].dirty) {
            s_Slot[i].dirty = false;
            glTexSubImage3D(
                GL_TEXTURE_2D_ARRAY, 0, 0, 0, i, LIGHT_CELLS, LIGHT_CELLS, 1,
                GL_RED, GL_UNSIGNED_BYTE, s_Slot[i].vis);
        }
    }
    for (int i = 0; i < FIRE_MAX; i++) {
        if (s_FireMap[i].dirty) {
            s_FireMap[i].dirty = false;
            glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, LIGHT_MAX + i,
                            LIGHT_CELLS, LIGHT_CELLS, 1, GL_RED,
                            GL_UNSIGNED_BYTE, s_FireMap[i].vis);
        }
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    Bind(UNIT_HERO, s_HeroTex);
    if (f->hero.w && f->hero.pose != s_HeroUp) {
        s_HeroUp = f->hero.pose;
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, f->hero.w, f->hero.h, GL_RGBA,
                        GL_UNSIGNED_BYTE, s_Hero[s_HeroUp & 1]);
    }
    glBindVertexArray(s_Vao);

    Target(FBO_FIELD, 0, s_GridH, FIELD);
    Lit(P4, f, x, y, gem, soft);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindFramebuffer(GL_FRAMEBUFFER, pass->target);
    glViewport(0, 0, pass->w * res, pass->h * res);
    glScissor(pass->clip[0] * res, pass->clip[1] * res, pass->clip[2] * res,
              pass->clip[3] * res);
    Lit(P5, f, x, y, gem, soft);
    glUniform1i(s_5.keepOk, kept);
    glUniform1i(s_5.res, res);
    glUniform2f(s_5.inv, 1.f / s_GridW, 1.f / s_GridH);
    glUniform1f(s_5.dark, f->dark);
    glUniform1f(s_5.shine, f->shine);
    glUniform1f(s_5.relief, f->relief);
    glUniform1i(s_5.rays, !rays ? 0 : lit.sky ? 2 : 1);
    glUniform2fv(s_5.slant, 1, lit.slant);
    glUniform3fv(s_5.dcol, 1, f->dcol);
    glUniform3fv(s_5.wall, 1, f->wall);
    glUniform1f(s_5.vol, f->vol);
    glUniform1i(s_5.glows, f->glows);
    glUniform3fv(s_5.glow, GLASS_WINS, f->glow[0]);
    glUniform4f(
        s_5.hero, (float)(pass->x + f->hero.x), (float)(pass->y + f->hero.y),
        (float)(f->hero.left ? -f->hero.w : f->hero.w), (float)f->hero.h);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glActiveTexture(GL_TEXTURE0);
}

static int LightGp0(const u_long* words, int n, void* user) {
    const int part = words[0] & 3;
    Frame* f = &s_Frame[words[0] >> 2 & 1];

    static void (* const draw[PARTS])(
        const PsyzCanvasPass*, void*) = {DrawKeep, DrawApply, DrawSky};

    // only the first part of a stone map reads the sky
    if (part != PART_SKY || !s_Part || s_MapRoom != f->room) {
        Psyz_VideoCanvasPass(draw[part], f);
    }
    return 1;
}

bool RoomLight_Wanted(void) { return g_RoomLight; }

// not after a frame that never came to RoomLight_Add (game over, movies)
bool RoomLight_On(void) { return s_On && g_Timer - s_OnAt <= 1; }

// Not at the first lit room: the player sees the stall there. One frame of one
// light on a canvas of its own: the Switch driver compiles at the first draw.
// The caller restores the GL state.
void RoomLight_Warm(void) {
    // dark: all parts of the stone map
    static Frame f = {.n = 1,
                      .id = -1,
                      .gem = -1,
                      .room = -1,
                      .dark = 1,
                      .gate = {0, 0, LIGHT_ALL}};
    GLuint tex[2], fbo;

    if (!RoomLight_Wanted() || !Made()) {
        return;
    }
    GLint read = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGenTextures(2, tex);
    for (int i = 0; i < 2; i++) {
        Bind(UNIT_WORK, tex[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, NULL);
    }
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(
        GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[1], 0);
    const PsyzCanvasPass pass = {
        .scene = tex[0],
        .target = fbo,
        .w = 16,
        .h = 16,
        .res = 1,
        .clip = {0, 0, 1, 1},
    };
    DrawKeep(&pass, &f);
    DrawApply(&pass, &f);
    SaveLight_Warm();
    GlassLight_Warm();
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(2, tex);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
}

bool RoomLight_Front(int order, int flags) {
    return s_On && order >= 0x79 && !(flags & LAYER_SEMI_TRANS);
}

// A new room: its depth and stone. The lights of the old one stay where they
// are on the screen, for the room slide.
static void Load(void) {
    static u32 loaded; // key; 0: none
    static const void* fg;
    static int stage;
    static int was_left, was_top;
    static u8 front[ROOM_TILES], back[ROOM_TILES];
    const int w = g_Tilemap.hSize * 16, h = g_Tilemap.vSize * 16;
    const int castle = g_StageId & STAGE_INVERTEDCASTLE_FLAG ? 1 : 0;
    const int left = g_Tilemap.left & 63, top = g_Tilemap.top & 63;
    const u32 key = 1u << 31 | g_Tilemap.hSize << 20 | g_Tilemap.vSize << 13 |
                    castle << 12 | left << 6 | top;
    const BgLayer* bg = g_BgLayers;
    // a Saturn stage, once the planes of this room are loaded
    const PcNativeLayer* plane =
        g_PcStageNativeLayer ? g_PcStageNativeLayer(0) : NULL;

    if (key == loaded && fg == g_Tilemap.fg && stage == g_StageId &&
        s_Native == (plane != NULL)) {
        return;
    }
    loaded = key;
    fg = g_Tilemap.fg;
    stage = g_StageId;
    // the old lights go at once, unless a room slide keeps them on the screen
    for (int i = 0; i < LIGHT_MAX; i++) {
        if (g_SlideSide == -1) {
            s_Slot[i].fade = 0;
            s_Slot[i].src = NULL;
        } else {
            s_Slot[i].x += (was_left - left) * 256;
            s_Slot[i].y += (was_top - top) * 256;
            s_Slot[i].mx += (was_left - left) * 256;
            s_Slot[i].my += (was_top - top) * 256;
        }
    }
    for (int i = 0; i < FIRE_MAX; i++) {
        s_FireMap[i].reach = 0; // of the stone of the old room
        if (g_SlideSide == -1) {
            s_Fire[i].k = 0;
        } else {
            s_Fire[i].x += (was_left - left) * 256;
            s_Fire[i].y += (was_top - top) * 256;
        }
    }
    // a cut shows the new room as it will stay, with no change after it
    if (g_SlideSide == -1) {
        s_Fresh = FADE;
    }
    was_left = left;
    was_top = top;
    // the back layer is a wall of this room, not a far picture: it moves with
    // the room (func_800F0940), or it is the back of the hall of NO2 and RNO2
    const bool hall = bg->scrollKind == 3;
    bool wall =
        (bg->flags & LAYER_SHOW) && !(bg->flags & LAYER_WRAP_BG) &&
        bg->w == g_Tilemap.hSize && bg->h == g_Tilemap.vSize &&
        (bg->scrollKind == 1 || hall);
    // A Saturn stage draws its own planes, not these layers: 0 the front, 2
    // the wall behind it. Only the collision is g_Tilemap's. Copies: the
    // stage answers each call in one struct
    PcNativeLayer fore = {0}, rear = {0};
    bool hole = false; // the sky shows in the back wall

    s_Native = plane != NULL;
    if (s_Native) {
        fore = *plane;
        if ((plane = g_PcStageNativeLayer(2))) {
            rear = *plane;
        }
        wall = rear.map != NULL;
    }
    for (int i = 0; i < w * h; i++) {
        const int tile = g_Tilemap.fg[i];

        s_Stone[i] = Light_Stone(g_Tilemap.tileDef->collision[tile]);
        front[i] = tile != 0;
        // the hall moves at half speed: its few empty tiles have no fixed place
        back[i] = !s_Native && wall && (hall || bg->layout[i]);
        if (s_Native) {
            const int x = i % w, y = i / w;
            // 31 * 31: chars a page (SATURN_STAGE_PAGE_CHARS)
            const int cells =
                wall ? Light_Cells(rear.map, rear.w, rear.h, rear.visible,
                                   rear.pages * 31 * 31, rear.narrow, x, y)
                     : 0;

            front[i] =
                Light_Cells(fore.map, fore.w, fore.h, fore.visible,
                            fore.pages * 31 * 31, fore.narrow, x, y) != 0;
            back[i] = cells != 0;
            hole |= cells != 2;
        }
    }
    Light_Depth(s_Stone, front, back, wall, w, h, s_Depth);
    // ponytail: not for a far picture behind holes in the back wall
    // the far picture also shows through clear pixels of a front tile.
    // Saturn: only the ordinary rooms (front plane below 0x79) draw a sky
    s_Sky = s_Native
                ? hole && g_Tilemap.order < 0x79
                : !wall && ((bg->flags & LAYER_SHOW) ||
                            memchr(s_Depth, 0, w * h));
    s_DepthW = w;
    s_DepthH = h;
    s_NewDepth = true;
    s_Room++;
    GlassLight_Load(s_Stone);
}

// the save crystal: a light without a candle
static const LightSource s_Crystal = {
    .kind = TUNE_CRYSTAL, .col = {1, .9f, .72f}};

// The teleport disc (EntityWarpRoom, EntityRWarpRoom, the Saturn pad) is eight
// small lights in a ring, each of the colour of the rim there.
// ponytail: one vis map, from the middle of the disc (the mock-up has eight)
#define WARP_ENTITY 22 // E_WARP of wrp.h, rwrp.h and the Saturn table
#define RING 44        // px from the middle
static const LightSource s_Portal = {.kind = TUNE_PORTAL, .col = {1, 1, 1}};
static float s_Rim[8][3]; // the colours of the ring
static float s_Beat;      // its brightness, -1..1
static bool s_Still;      // the white of the warp rises over the disc

// a light of this frame at x, y of the room: its slot, or a new one
static void Light(const LightSource* src, int x, int y, int* builds) {
    Slot* slot = NULL;
    Slot* spare = NULL;

    for (int k = 0; k < LIGHT_MAX && !slot; k++) {
        Slot* s = &s_Slot[k];

        // one teleport disc a room: its slot follows it, or the ring is twice
        if (s->src == src && !s->seen &&
            (src == &s_Portal || (abs(s->x - x) <= 2 && abs(s->y - y) <= 2))) {
            slot = s;
        } else if (!spare && !s->seen && !s->fade) {
            spare = s;
        }
    }
    if (!slot) {
        if (!spare || *builds == BUILDS) {
            return;
        }
        ++*builds;
        slot = spare;
        slot->src = src;
        slot->x = slot->mx = x;
        slot->y = slot->my = y;
        Light_Vis(s_Stone, g_Tilemap.hSize * 16, g_Tilemap.vSize * 16, x, y,
                  LIGHT_REACH, true, slot->vis);
        slot->dirty = true;
        slot->fade = s_Fresh ? FADE : 0;
    }
    // the crystal rises with the coffin, the disc moves: the map follows
    if (src == &s_Crystal || src == &s_Portal) {
        slot->x = x;
        slot->y = y;
        if (abs(slot->mx - x) > 2 || abs(slot->my - y) > 2) {
            slot->mx = x;
            slot->my = y;
            Light_Vis(s_Stone, g_Tilemap.hSize * 16, g_Tilemap.vSize * 16, x,
                      y, LIGHT_REACH, true, slot->vis);
            slot->dirty = true;
        }
    }
    slot->seen = true;
    g_LightTuneHere[src->kind]++;
}

// the middle and the colours of the disc are on its own primitives
static void Portal(const Entity* e, int* builds) {
    const Primitive* p = &g_PrimBuf[e->primIndex];
    const int x = p->x2 + g_Tilemap.scrollX.i.hi;
    const int y = p->y2 + g_Tilemap.scrollY.i.hi;

    // a stone map made now would take the white for a wall, and darken it
    s_Still = !(e->ext.warpRoom.primFade->drawMode & DRAW_HIDE);
    s_Beat = (p->r2 - 0xD0) / 16.f; // the middle pulses with the colours
    for (int j = 0; j < 8; j++, p = p->next->next) { // 16 sectors
        const float top = MAX(MAX(p->r0, p->g0), MAX(p->b0, 1));
        s_Rim[j][0] = p->r0 / top;
        s_Rim[j][1] = p->g0 / top;
        s_Rim[j][2] = p->b0 / top;
    }
    Light(&s_Portal, x, y, builds);
}

// the live lights of the room: their slots come and go
static void Lights(void) {
    // warp.c of WRP and RWRP, and the sixth room (pc.h STAGE_ID_SATURN_WARP)
    const bool warp = (g_StageId & ~STAGE_INVERTEDCASTLE_FLAG) == STAGE_WRP ||
                      g_StageId == 0x4E;
    int builds = 0;
    float gx, gy;

    for (int i = 0; i < LIGHT_MAX; i++) {
        s_Slot[i].seen = false;
    }
    s_Still = false;
    if (SaveLight_Lamp(&gx, &gy)) {
        Light(&s_Crystal, (int)gx, (int)gy, &builds);
    }
    // ponytail: the first 16 candles by entity order, not the nearest ones;
    // entities live near the view only, so more than 16 is not expected
    for (int i = STAGE_ENTITY_START; i < TOTAL_ENTITY_COUNT; i++) {
        const Entity* e = &g_Entities[i];
        const LightSource* src;

        if (warp && e->entityId == WARP_ENTITY && e->step &&
            (e->flags & FLAG_HAS_PRIMS)) {
            Portal(e, &builds);
            continue;
        }
        if (e->entityId != 1 || !e->step || // E_BREAKABLE in every stage
            !(src = Light_Find(g_StageId, e->params >> 12))) {
            continue;
        }
        Light(src, e->posX.i.hi + g_Tilemap.scrollX.i.hi + src->dx,
              e->posY.i.hi + g_Tilemap.scrollY.i.hi + src->dy, &builds);
    }
    s_Fresh -= s_Fresh > 0;
    for (int i = 0; i < LIGHT_MAX; i++) {
        Slot* s = &s_Slot[i];

        if (s->seen && s->fade < FADE) {
            s->fade++;
        } else if (!s->seen && s->fade > 0) {
            s->fade--;
        }
    }
}

// What burns, but does not say so (or says so and does not burn). Everything
// else that hurts with fire is a fire where it hurts: Fires().
// ACID, PALE: the two vertical beams of the Lesser Demon
// SPARK: what the Will-o'-Wisp bursts into
enum { WARM, BLUE, GREEN, ACID, PALE, SPARK, RED, ORB }; // ORB + relic id
// size: no fire; a column up its primitives; where its primitives are
// SPARKS: tiles that fly out of it and go out
enum { NONE = 0, SPARKS = 253, BEAM = 254, PRIMS = 255 };
#define HERO(character) (0xF0 + (character)) // "stage" of the slots below 64
typedef struct {
    u8 stage, id, from, to; // the steps in which it burns
    s16 params;             // -1: any
    s8 dy;
    u8 size, hue;
} FireRule;
static const FireRule s_FireRules[] = {
    // attacks
    {STAGE_NZ0, 0x42, 1, 2, -1, 0, 10, WARM}, // Slogra
    {STAGE_NP3, 0x50, 1, 2, -1, 0, 10, WARM},
    {STAGE_RCHI, 0x18, 1, 2, -1, 0, 10, WARM},
    {STAGE_NZ0, 0x45, 1, 1, -1, 0, 8, WARM}, // Gaibon
    {STAGE_NP3, 0x53, 1, 1, -1, 0, 8, WARM},
    {STAGE_RCHI, 0x1B, 1, 1, -1, 0, 8, WARM},
    {STAGE_NZ0, 0x46, 1, 1, 0, 0, 14, WARM},
    {STAGE_NP3, 0x54, 1, 1, 0, 0, 14, WARM},
    {STAGE_RCHI, 0x1C, 1, 1, 0, 0, 14, WARM},
    {STAGE_NZ1, 0x38, 1, 1, -1, 0, 16, WARM},      // harpy
    {STAGE_RNZ0, 0x25, 1, 255, -1, 0, 14, BLUE},   // Lesser Demon
    // his summoning beam (step 14) and the pillar of his spit (steps 4, 5)
    {STAGE_LIB, 0x1F, 14, 14, -1, 0, BEAM, PALE},
    {STAGE_LIB, 0x20, 4, 5, -1, 0, BEAM, ACID},
    {STAGE_RNZ0, 0x23, 14, 14, -1, 0, BEAM, PALE},
    {STAGE_RNZ0, 0x24, 4, 5, -1, 0, BEAM, ACID},
    {STAGE_ARE, 0x38, 1, 255, -1, 0, PRIMS, WARM}, // Armor Lord, Guardian
    {STAGE_NO1, 0x4C, 1, 255, -1, 0, PRIMS, WARM},
    {STAGE_RNO0, 0x23, 1, 255, -1, 0, PRIMS, BLUE},
    {STAGE_CAT, 0x41, 1, 255, -1, 0, PRIMS, WARM}, // Lossoth
    {STAGE_CAT, 0x42, 1, 255, 2, 0, 12, WARM},
    {STAGE_CAT, 0x48, 1, 255, 1, 0, 8, WARM}, // the spoon of a Gremlin
    {STAGE_CHI, 0x1F, 1, 255, 1, 0, 8, WARM},
    {STAGE_RNZ0, 0x35, 1, 255, 1, 0, 8, WARM},
    {STAGE_NO1, 0x55, 3, 3, -1, 0, 14, WARM}, // a barrel, once thrown
    {STAGE_NO4, 0x58, 3, 3, -1, 0, 14, WARM},
    {STAGE_RNO4, 0x49, 2, 255, -1, 0, 20, WARM}, // a bomb, once it bursts
    {STAGE_RNZ1, 0x42, 2, 255, -1, 0, 20, WARM},
    // holy water: its hitbox comes and goes
    {STAGE_BO6, 0x08, 1, 255, -1, -14, 14, BLUE},
    {HERO(PLAYER_RICHTER), 0x08, 2, 2, -1, -20, 14, BLUE},
    {HERO(PLAYER_ALUCARD), 0x17, 1, 1, -1, -14, 12, GREEN},
    // e_bone_pillar.c: the falling spike ball hurts with "fire"
    {HERO(PLAYER_ALUCARD), 0x43, 0, 0, -1, 0, NONE, WARM},
    // the blue flames of the big skulls
    {STAGE_NZ1, 0x32, 1, 255, -1, 0, 14, BLUE}, // Skull Lord
    {STAGE_RTOP, 0x26, 1, 255, -1, 0, 14, BLUE},
    {STAGE_NZ1, 0x44, 1, 255, -1, 0, 8, BLUE}, // Phantom Skull
    // torches and tables
    {STAGE_ARE, 0x16, 1, 255, -1, -4, 8, BLUE},
    {STAGE_RARE, 0x26, 1, 255, -1, 4, 8, BLUE},
    {STAGE_BO2, 0x22, 1, 255, -1, -4, 8, BLUE},
    {STAGE_RBO0, 0x16, 1, 255, -1, 4, 8, BLUE},
    {STAGE_LIB, 0x3D, 1, 1, 0, -10, 8, WARM},
    {STAGE_RLIB, 0x29, 1, 1, 0, 10, 8, GREEN},
    {STAGE_NZ0, 0x36, 1, 1, -1, -18, 10, BLUE},
    {STAGE_RNZ0, 0x29, 1, 1, -1, 18, 10, BLUE},
    {STAGE_TOP, 0x1E, 3, 255, -1, 0, 16, WARM}, // the lamps of the lions
    {STAGE_RTOP, 0x1F, 3, 255, -1, 0, 16, WARM},
    // the Saturn ghosts of the Prison: Specter and Wisp (E_MOD_*, stage16.h)
    {0x4D, 0x23, 1, 255, -1, 0, 10, BLUE},
    {0x4D, 0x25, 1, 255, -1, 0, 6, BLUE},
    {0x4D, 0x28, 1, 255, -1, 0, SPARKS, SPARK}, // E_MOD_WISP_BURST
};

// a weapon part with the fire of its weapon, but no flame of its own
static bool OnlyHot(const Entity* e) {
    const int item = e->ext.weapon.equipId, part = e->entityId & 0xF;

    return e->entityId >= 0xE0 &&
           (item == 214 || part == 10 || // shield spells
            (!part && (item == 15 || item == 213 || item == 188)));
}

// A vertical beam: up to three fires up the height its primitives show, counted
// from the lower end, so they stay put while the top grows and shrinks. 64 px
// apart: Fire_Step joins nearer ones (FIRE_JOIN).
static int Beam(const Entity* e, int hue, FireSource* src, int n, int max) {
    int left = 0x7FFF, right = -0x7FFF, top = 240, bottom = 0;

    if (!(e->flags & FLAG_HAS_PRIMS)) {
        return n;
    }
    for (const Primitive* p = &g_PrimBuf[e->primIndex]; p; p = p->next) {
        const int y0 = MAX(p->y0, 0), y1 = MIN(p->y2, 240);

        if (!(p->drawMode & DRAW_HIDE) && y0 < y1) {
            top = MIN(top, y0);
            bottom = MAX(bottom, y1);
            left = MIN(left, MIN(p->x0, p->x1));
            right = MAX(right, MAX(p->x0, p->x1));
        }
    }
    for (int i = 0; i < 3 && n < max && top < bottom; i++) {
        const int y = bottom - 24 - i * 64;

        if (i && y < top) {
            break;
        }
        src[n++] = (FireSource){
            .x = g_Tilemap.scrollX.i.hi + (left + right) / 2.f,
            .y = g_Tilemap.scrollY.i.hi + MAX(y, (top + bottom) / 2 - i * 64),
            .size = MIN(8 + (right - left) / 8, 14), // the wider, the brighter
            .hue = hue,
        };
    }
    return n;
}

// Attacks, magic and torches that burn. true: one of them shows.
static bool Fires(void) {
    enum { SOURCES = 64, FAR = 100 }; // px outside the picture
    FireSource src[SOURCES];
    int n = 0;
    bool any = false;

    for (int i = 1; i < TOTAL_ENTITY_COUNT && n < SOURCES; i++) {
        const Entity* e = &g_Entities[i];
        const bool stage = i >= STAGE_ENTITY_START;
        const int w = e->hitboxWidth, h = e->hitboxHeight;
        const float roomX = g_Tilemap.scrollX.i.hi;
        const float roomY = g_Tilemap.scrollY.i.hi;
        const FireRule* rule = s_FireRules;

        if (!e->entityId || !e->step || abs(e->posX.i.hi - 128) > 220 + FAR ||
            abs(e->posY.i.hi - 128) > 128 + FAR) {
            continue;
        }
        // a dropped weapon or armour (id 10 in every stage) and a dropped
        // subweapon (a prize drop, items 14 to 22) shine blue. Steps 6 and 7:
        // the subweapon Alucard lets go of, with its round glow
        const int item = e->params & 0x7FFF;
        const bool lies = e->step >= 2 && e->step <= 4;

        // the Rebound Stone lights its way: up to three points of its trail of
        // lines, in Alucard's and Richter's tables
        const int stone = g_PlayableCharacter == PLAYER_ALUCARD   ? 0x14
                          : g_PlayableCharacter == PLAYER_RICHTER ? 0x2A
                                                                  : -1;

        if (!stage && e->entityId == stone && (e->flags & FLAG_HAS_PRIMS)) {
            const PrimLineG2* line[16];
            int m = 0;

            for (const Primitive* p = &g_PrimBuf[e->primIndex]; p && m < 16;
                 p = p->next) {
                if (!(p->drawMode & DRAW_HIDE)) {
                    line[m++] = (const PrimLineG2*)p;
                }
            }
            for (int k = 0; k < m && n < SOURCES; k += (m + 2) / 3) {
                src[n++] = (FireSource){
                    roomX + (line[k]->x0 + line[k]->x1) / 2.f,
                    roomY + (line[k]->y0 + line[k]->y1) / 2.f, 6, BLUE};
            }
            continue;
        }
        if (stage &&
            ((e->entityId == 10 && lies) ||
             (e->entityId == 3 && ((lies && item >= 14 && item <= 22) ||
                                   ((e->step == 6 || e->step == 7) &&
                                    e->step_s))))) {
            src[n++] = (FireSource){
                roomX + e->posX.i.hi, roomY + e->posY.i.hi, 8, BLUE};
            continue;
        }
        // a relic's orb (entity 11 in every stage) shines in its own colour
        // until Alucard takes it: step 5 starts the banner
        if (stage && e->entityId == 11 && e->step < 5 && item < NUM_RELICS) {
            src[n++] = (FireSource){
                roomX + e->posX.i.hi, roomY + e->posY.i.hi, 8, ORB + item};
            continue;
        }
        while (
            rule < s_FireRules + LEN(s_FireRules) &&
            (rule->id != e->entityId ||
             rule->stage != (stage ? g_StageId : HERO(g_PlayableCharacter)))) {
            rule++;
        }
        if (rule == s_FireRules + LEN(s_FireRules)) {
            const bool fire = e->attackElement & ELEMENT_FIRE;
            // ice and thunder shine blue where they are drawn as light
            const bool cold =
                stage && (e->attackElement & (ELEMENT_THUNDER | ELEMENT_ICE)) &&
                (e->blendMode & BLEND_ADD);
            // EntityExplosion and EntityIntenseExplosion: the flames of a
            // death, by their pictures: the ids differ in the boss stages
            const bool big = e->animSet == ANIMSET_DRA(5);
            const bool burst = stage && (big || e->animSet == ANIMSET_DRA(2)) &&
                               (e->blendMode & BLEND_ADD);

            if (burst) {
                src[n++] = (FireSource){
                    .x = roomX + e->posX.i.hi,
                    .y = roomY + e->posY.i.hi,
                    .size = big ? 12 : 8,
                    .hue = WARM,
                    .burst = true,
                };
                continue;
            }
            // a hitbox as big as the screen is no flame: Hydro Storm
            if (e->hitboxState && (fire || cold) && w && h && w + h < 200 &&
                (stage || !OnlyHot(e))) {
                src[n++] = (FireSource){
                    .x = roomX + e->posX.i.hi +
                         (e->facingLeft ? -e->hitboxOffX : e->hitboxOffX),
                    .y = roomY + e->posY.i.hi + e->hitboxOffY,
                    .size = MAX(sqrtf(w * h), 6),
                    // the Hellfire Beast's pillars are drawn white and blue
                    .hue = !fire || e->attackElement & ELEMENT_HOLY ||
                                   (stage && g_StageId == STAGE_CAT &&
                                    e->entityId == 0x34)
                               ? BLUE
                               : WARM,
                };
            }
            continue;
        }
        if (!rule->size || e->step < rule->from || e->step > rule->to ||
            (rule->params >= 0 && rule->params != e->params)) {
            continue;
        }
        if (rule->size == SPARKS) {
            if (e->flags & FLAG_HAS_PRIMS) {
                // all tiles have one colour and fly at about one speed: the
                // first says how bright they are and how far they are
                const Primitive* p = &g_PrimBuf[e->primIndex];

                src[n++] = Spark_Source(
                    roomX + e->posX.i.hi, roomY + e->posY.i.hi, rule->hue,
                    hypotf(p->x0 - e->posX.i.hi, p->y0 - e->posY.i.hi),
                    MAX(p->r0, MAX(p->g0, p->b0)) / 248.f);
            }
            continue;
        }
        if (rule->size == BEAM) {
            n = Beam(e, rule->hue, src, n, SOURCES);
            continue;
        }
        if (rule->size != PRIMS) {
            src[n++] = (FireSource){
                roomX + e->posX.i.hi, roomY + e->posY.i.hi + rule->dy,
                rule->size, rule->hue};
            continue;
        }
        if (!(e->flags & FLAG_HAS_PRIMS)) {
            continue;
        }
        for (const Primitive* p = &g_PrimBuf[e->primIndex]; p && n < SOURCES;
             p = p->next) {
            const int wide = abs(p->x1 - p->x0), high = abs(p->y2 - p->y0);

            if (!(p->drawMode & DRAW_HIDE) && wide && high) {
                src[n++] = (FireSource){
                    .x = roomX + (p->x0 + p->x1 + p->x2 + p->x3) / 4.f,
                    .y = roomY + (p->y0 + p->y1 + p->y2 + p->y3) / 4.f,
                    .size = sqrtf(wide * high) / 2,
                    .hue = rule->hue,
                };
            }
        }
    }
    // the red doors glow (entity 5 in every stage), a few px into the room.
    // Last: they never take a slot before a fire does
    for (int i = STAGE_ENTITY_START; i < TOTAL_ENTITY_COUNT && n < SOURCES;
         i++) {
        const Entity* e = &g_Entities[i];

        if (e->entityId == 5 && e->step && abs(e->posX.i.hi - 128) <= 200 &&
            abs(e->posY.i.hi - 128) <= 128 + FAR) {
            const float x = g_Tilemap.scrollX.i.hi + e->posX.i.hi;

            src[n++] = (FireSource){
                x + (x < g_Tilemap.hSize * 128 ? 10 : -10),
                g_Tilemap.scrollY.i.hi + e->posY.i.hi, 6, RED};
        }
    }
    float was[FIRE_MAX];

    for (int i = 0; i < FIRE_MAX; i++) {
        was[i] = s_Fire[i].k;
    }
    Fire_Step(s_Fire, src, n);
    for (int i = 0; i < FIRE_MAX; i++) {
        // a new fire in the place of a dead one: its map is its own
        if (was[i] <= .125f && s_Fire[i].k == .25f) {
            s_FireMap[i].reach = 0;
        }
        any |= s_Fire[i].k > 0;
    }
    return any;
}

// The map of fire i, and at: where its light starts. That is where the fire
// last was in the open: a flame that licks into a platform does not light what
// is above it. An explosion rises through ledges and ceilings: its light stays
// under the first stone. One that was never in the open starts where it is: a
// door or an orb is set in its wall (Light_Vis), a flame shows only what is
// near a face. False: no light, the fire went deep into stone
static bool FireMap(int i, float at[2]) {
    const Fire* fire = &s_Fire[i];
    const int tw = g_Tilemap.hSize * 16, th = g_Tilemap.vSize * 16;
    int x = (int)fire->x, y = (int)fire->y;
    bool open = !(x >= 0 && y >= 0 && x < tw * 16 && y < th * 16 &&
                  s_Stone[y / 16 * tw + x / 16]);
    // as far as the shader asks: its radius and the soft edge, in steps of 8.
    // Sparks fly apart and their radius grows: their map is the whole one
    const int reach =
        fire->hue == SPARK
            ? LIGHT_REACH
            : MIN(((int)(48 + fire->size * 2.7f) + 7) & ~7, LIGHT_REACH);

    at[0] = fire->x;
    at[1] = fire->y;
    const bool was = s_FireMap[i].reach && s_FireMap[i].open;
    // ponytail: the held place is the slot's, not the explosion's: a second burst
    // that joins or follows it behind stone lights from the old place too, and
    // one that leaves its group starts anew, with no memory of the stone
    const bool hold =
        was && (fire->burst
                    ? Light_Crosses(s_Stone, tw, th, s_FireMap[i].x,
                                    s_FireMap[i].y, x, y)
                    : !open && abs(x - s_FireMap[i].x) <= 32 &&
                          abs(y - s_FireMap[i].y) <= 32);
    if (hold) {
        x = s_FireMap[i].x;
        y = s_FireMap[i].y;
        at[0] = x;
        at[1] = y;
        open = true;
    } else if (!open && was) {
        return false;
    }
    // ponytail: with many fires each one has its turn, every 2nd or 3rd frame,
    // and waits with its map: 3 maps a frame at most for fires that move
    int live = 0;
    for (int j = 0; j < FIRE_MAX; j++) {
        live += s_Fire[j].k > 0;
    }
    const bool turn = (g_Timer + i) % ((live + 1) / 2) == 0;
    // far from its map (it came out of thick stone): a new one now, or the old
    // side would light for a frame more
    const bool none = !s_FireMap[i].reach || s_FireMap[i].open != open ||
                      abs(x - s_FireMap[i].x) > 32 ||
                      abs(y - s_FireMap[i].y) > 32;
    const bool old = s_FireMap[i].reach != reach ||
                     abs(x - s_FireMap[i].x) > 3 || abs(y - s_FireMap[i].y) > 3;
    if (none || (old && turn)) {
        s_FireMap[i].x = x;
        s_FireMap[i].y = y;
        s_FireMap[i].reach = reach;
        s_FireMap[i].open = open;
        Light_Vis(s_Stone, tw, th, x, y, reach, fire->hue >= RED,
                  s_FireMap[i].vis);
        s_FireMap[i].dirty = true;
    } else if (old) { // no further from its map than a map may be off
        at[0] = s_FireMap[i].x + fminf(fmaxf(at[0] - s_FireMap[i].x, -3), 3);
        at[1] = s_FireMap[i].y + fminf(fmaxf(at[1] - s_FireMap[i].y, -3), 3);
    }
    return true;
}

// behind the candles in the list, so a candle keeps its place
static void FillFires(Frame* f) {
    static const float color[][3] = {
        [WARM] = {1, .6f, .25f},
        [BLUE] = {.45f, .65f, 1},
        [GREEN] = {.5f, 1, .55f},
        // the spit pillar: the greens of its palette (PAL_LESSER_DEMON + 4)
        [ACID] = {.55f, 1, .15f},
        // the summoning beam: the mean of its own vertex colours
        [PALE] = {1, .93f, .98f},
        // the Wisp's palette: cyan; it turns blue below
        [SPARK] = {.4f, .8f, 1},
        [RED] = {1, .22f, .16f},
        // the bright colours of each orb's icon, a bit paler
        [ORB + RELIC_SOUL_OF_BAT] = {1, .45f, .43f},
        [ORB + RELIC_FIRE_OF_BAT] = {1, .66f, .45f},
        [ORB + RELIC_ECHO_OF_BAT] = {1, .8f, .4f},
        [ORB + RELIC_FORCE_OF_ECHO] = {.85f, .85f, 1},
        [ORB + RELIC_SOUL_OF_WOLF] = {.93f, 1, .39f},
        [ORB + RELIC_POWER_OF_WOLF] = {.55f, 1, .45f},
        [ORB + RELIC_SKILL_OF_WOLF] = {.46f, .9f, 1},
        [ORB + RELIC_FORM_OF_MIST] = {.48f, .59f, 1},
        [ORB + RELIC_POWER_OF_MIST] = {.73f, .54f, 1},
        [ORB + RELIC_GAS_CLOUD] = {1, .55f, .86f},
        [ORB + RELIC_CUBE_OF_ZOE] = {1, .51f, .41f},
        [ORB + RELIC_SPIRIT_ORB] = {1, .85f, .86f},
        [ORB + RELIC_GRAVITY_BOOTS] = {1, .66f, .5f},
        [ORB + RELIC_LEAP_STONE] = {.9f, .8f, 1},
        [ORB + RELIC_HOLY_SYMBOL] = {1, .74f, .76f},
        [ORB + RELIC_FAERIE_SCROLL] = {.92f, 1, .52f},
        [ORB + RELIC_JEWEL_OF_OPEN] = {.3f, 1, 1},
        [ORB + RELIC_MERMAN_STATUE] = {1, .82f, .35f},
        [ORB + RELIC_BAT_CARD] = {1, .75f, .57f},
        [ORB + RELIC_GHOST_CARD] = {1, .75f, .57f},
        [ORB + RELIC_FAERIE_CARD] = {1, .75f, .57f},
        [ORB + RELIC_DEMON_CARD] = {1, .75f, .57f},
        [ORB + RELIC_SWORD_CARD] = {1, .75f, .57f},
        [ORB + RELIC_JP_0] = {1, .75f, .57f},
        [ORB + RELIC_JP_1] = {1, .75f, .57f},
        [ORB + RELIC_HEART_OF_VLAD] = {.73f, 1, .97f},
        [ORB + RELIC_TOOTH_OF_VLAD] = {.32f, 1, .47f},
        [ORB + RELIC_RIB_OF_VLAD] = {.3f, .97f, 1},
        [ORB + RELIC_RING_OF_VLAD] = {.37f, 1, .34f},
        [ORB + RELIC_EYE_OF_VLAD] = {.34f, 1, .7f},
    };

    for (int i = 0; i < FIRE_MAX; i++) {
        const Fire* fire = &s_Fire[i];
        const float size = fire->size;
        const bool door = fire->hue == RED;
        const LightKind kind = {.radius = 40 + size * 2,
                                .sway = 4,
                                // doors and orbs: a calm glow, not a flame
                                .flicker = fire->hue >= RED ? FIRE_FLICKER / 3
                                                            : FIRE_FLICKER};
        LightNow now;
        float at[2];

        if (fire->k <= 0) {
            s_FireMap[i].reach = 0;
            continue;
        }
        if (!FireMap(i, at)) {
            continue;
        }
        Light_Flame(at[0], at[1], LIGHT_MAX + i, &kind,
                    (g_GameTimer / 4) / 15.0, &now);
        f->light[f->n][0] = now.x;
        f->light[f->n][1] = now.y;
        f->light[f->n][2] =
            now.k * fire->k * (1 - fire->faded) * Fire_Power(size) *
            (door ? .7f : 1);
        // sparks reach further as they fly apart, to the end of their map
        f->light[f->n][3] =
            fire->hue == SPARK
                ? fminf(now.radius + fire->reach, LIGHT_REACH - size * .7f)
                : now.radius;
        memcpy(f->col[f->n], color[fire->hue], sizeof(color[0]));
        // the sparks turn from cyan to deep blue as they go out
        if (fire->hue == SPARK) {
            f->col[f->n][0] *= 1 - fire->faded;
            f->col[f->n][1] *= 1 - fire->faded;
        }
        // its map, and in the fraction its size / 128 (48 at most, Fire_Step)
        f->col[f->n][3] = LIGHT_MAX + i + size / 128;
        memcpy(f->sway[f->n], now.sway, sizeof(now.sway));
        f->n++;
    }
}

// the eight lights of the disc of slot layer s, v: the numbers of its kind
static void Ring(Frame* f, int s, const short* v) {
    static const float warm[3] = {1, .72f, .38f};
    const float k = (1 + v[4] / 100.f * .35f * s_Beat) * 1.5f / 8 *
                    s_Slot[s].fade / FADE * v[0] / 100;

    f->gate[0] = s_Slot[s].x;
    f->gate[1] = s_Slot[s].y;
    f->gate[2] = s;
    // opposite ones in turn: who takes only the first of them (room_fog.c)
    // still gets a round ring
    static const u8 turn[8] = {0, 4, 2, 6, 1, 5, 3, 7};
    for (int j = 0; j < 8 && f->n < LIGHT_MAX; j++, f->n++) {
        const float a = turn[j] * 0.7853982f; // 45 degrees
        f->light[f->n][0] = f->gate[0] + RING * cosf(a);
        f->light[f->n][1] = f->gate[1] - RING * sinf(a);
        f->light[f->n][2] = k;
        f->light[f->n][3] = v[1];
        for (int c = 0; c < 3; c++) {
            const float rim = 1 + (s_Rim[turn[j]][c] - 1) * v[3] / 100;
            f->col[f->n][c] = rim + (warm[c] - rim) * v[2] / 100;
            f->sway[f->n][c] = c == 2; // no sway
        }
        f->col[f->n][3] = (float)s;
    }
}

// this frame's numbers for the GPU
static void Fill(Frame* f) {
    // the flames move at 15 Hz, as on the PS1
    const double time = (g_GameTimer / 4) / 15.0;

    f->strength = s_Tune->room[1] / 100.f * s_Tune->look[2] / 100.f;
    f->faint = s_Tune->room[2] / 100.f;
    f->relief = s_Tune->look[0] / 100.f * 2.5f;
    f->shine = s_Tune->look[1] / 100.f;
    f->gem = -1;
    f->gate[2] = LIGHT_ALL;
    f->n = 0;
    // the ring of the disc first, so that it is whole
    for (int i = 0; i < LIGHT_MAX; i++) {
        if (s_Slot[i].fade && s_Slot[i].src == &s_Portal) {
            Ring(f, i, s_Tune->kind[TUNE_PORTAL]);
        }
    }
    // the entries of f->light from LIGHT_MAX on are for the fires
    for (int i = 0; i < LIGHT_MAX && f->n < LIGHT_MAX; i++) {
        const Slot* s = &s_Slot[i];

        if (!s->fade || s->src == &s_Portal) {
            continue;
        }
        const short* v = s_Tune->kind[s->src->kind];
        const LightKind own = {v[0], v[1], v[2], v[3], v[4]};
        const LightKind* kind = &own;
        static const float warm[3] = {1, .72f, .38f};
        LightNow now = {.x = s->x, .y = s->y, .sway = {0, 0, 1}};
        int one = 100; // the crystal has no strength of its own

        if (s->src == &s_Crystal) { // GEM_GAIN, GEM_REACH of the mock-up
            now.k = 1.2f * SaveLight_Pulse(kind->flicker / 100);
            now.radius = 1.4f * kind->radius;
            if (s->seen) {
                f->gem = f->n;
            }
        } else {
            Light_Flame((float)s->x, (float)s->y, i, kind, time, &now);
            one = LightTune_One(s_Tune, s->x, s->y);
        }
        f->light[f->n][0] = now.x;
        f->light[f->n][1] = now.y;
        f->light[f->n][2] =
            now.k * s->fade / FADE * kind->strength / 100 * one / 100;
        f->light[f->n][3] = now.radius;
        for (int c = 0; c < 3; c++) {
            f->col[f->n][c] =
                s->src->col[c] + (warm[c] - s->src->col[c]) * kind->warm / 100;
            f->sway[f->n][c] = now.sway[c];
        }
        f->col[f->n][3] = (float)i;
        f->n++;
    }
}

// the ball or the coffin of this frame: the light hid the game's own
static void Crystal(void* ot, int buf, const Frame* f) {
    SaveLightLook look = {
        .col = {1, 1, 1},
        .beat = SaveLight_Pulse(s_Tune->kind[TUNE_CRYSTAL][4] / 100.f),
        .power = f->strength,
        .dark = f->dark,
        .glass = s_Tune->kind[TUNE_CRYSTAL][3] / 100.f,
    };
    float x, y;

    if (!SaveLight_Lamp(&x, &y)) {
        return;
    }
    if (f->gem >= 0) { // else no slot is free yet: it is there, but dark
        look.fade = (float)s_Slot[(int)f->col[f->gem][3]].fade / FADE;
        look.k = f->light[f->gem][2] / look.fade; // a slot in the list has some
        look.radius = f->light[f->gem][3];
        memcpy(look.col, f->col[f->gem], sizeof(look.col));
    }
    SaveLight_Add(ot, buf, &look);
}

// the flat glow that the wall torches of NZ0 and NZ1 draw themselves: the
// candle light takes its place
static void Halos(bool hide) {
    for (int i = STAGE_ENTITY_START; i < TOTAL_ENTITY_COUNT; i++) {
        const Entity* e = &g_Entities[i];

        if (e->entityId == 1 && e->step && (e->flags & FLAG_HAS_PRIMS) &&
            Light_Find(g_StageId, e->params >> 12)) {
            Primitive* prim = &g_PrimBuf[e->primIndex];
            prim->drawMode = (prim->drawMode & ~DRAW_HIDE) |
                             (hide ? DRAW_HIDE : DRAW_DEFAULT);
        }
    }
}

// the lights of the last lit frame, for RoomLight_Near
static struct {
    float light[LIGHT_ALL][4], col[LIGHT_ALL][4];
    int n;
    u32 at; // g_Timer then
} s_Near;

int RoomLight_Near(float x, float y, float reach, float (*light)[4],
                   float (*col)[3], int max) {
    int n = 0;

    if (g_Timer - s_Near.at > 2) {
        return 0;
    }
    for (int i = 0; i < s_Near.n && n < max; i++) {
        const float* l = s_Near.light[i];

        if (l[2] > 0 && hypotf(l[0] - x, l[1] - y) < l[3] + reach) {
            memcpy(light[n], l, sizeof(light[n]));
            memcpy(col[n], s_Near.col[i], sizeof(col[n]));
            n++;
        }
    }
    return n;
}

// The lights of the view (method 4 of the mock-up,
// research/web/lighting/ambient.html): the part of it that sees one, 0..1, and
// the mean colour of those in it or near it. Windows and fires do not count.
static float Cover(float mean[3]) {
    const float x0 = g_Tilemap.scrollX.i.hi - WIDE_X;
    const float y0 = g_Tilemap.scrollY.i.hi - WIDE_Y;
    const float w = 256 + 2 * WIDE_X, h = 240 + 2 * WIDE_Y;
    static const float warm[3] = {1, .72f, .38f};
    float hit[GRID_Y][GRID_X] = {{0}};
    float all = 0, sum = 0;

    mean[0] = mean[1] = mean[2] = 0;
    for (int i = 0; i < LIGHT_MAX; i++) {
        const Slot* s = &s_Slot[i];

        if (!s->fade) {
            continue;
        }
        const short* v = s_Tune->kind[s->src->kind];
        const float k = (float)s->fade / FADE, r = v[1];

        if (s->x >= x0 - 64 && s->x <= x0 + w + 64 && s->y >= y0 - 64 &&
            s->y <= y0 + h + 64) {
            for (int c = 0; c < 3; c++) {
                mean[c] +=
                    k * (s->src->col[c] + (warm[c] - s->src->col[c]) * v[2] / 100);
            }
            all += k;
        }
        for (int gy = 0; gy < GRID_Y; gy++) {
            const float dy = y0 + (gy + .5f) * h / GRID_Y - s->y;

            for (int gx = 0; gx < GRID_X; gx++) {
                const float dx = x0 + (gx + .5f) * w / GRID_X - s->x;

                if (hit[gy][gx] >= k || dx * dx + dy * dy > r * r) {
                    continue;
                }
                const int cx = (int)(dx + LIGHT_REACH) / LIGHT_CELL;
                const int cy = (int)(dy + LIGHT_REACH) / LIGHT_CELL;

                if (cx < LIGHT_CELLS && cy < LIGHT_CELLS &&
                    s->vis[cy * LIGHT_CELLS + cx] >= SEE) {
                    hit[gy][gx] = k;
                }
            }
        }
    }
    // no light near: twice AMB_DARK of the mock-up, so no colour comes in
    static const float none[3] = {.60f, .66f, .92f};
    for (int c = 0; c < 3; c++) {
        mean[c] = all > 0 ? mean[c] / all : none[c];
    }
    for (int gy = 0; gy < GRID_Y; gy++) {
        for (int gx = 0; gx < GRID_X; gx++) {
            sum += hit[gy][gx];
        }
    }
    return sum / (GRID_X * GRID_Y);
}

// how dark the room is now, and the colour of its dark: a little less and of
// the colour of the lights where they cover the view
static float Darkness(float col[3]) {
    static const float amb[3] = {.30f, .33f, .46f}; // AMB_DARK of the mock-up
    float mean[3];
    const float cov = Cover(mean);
    // after a cut as it stays, else it changes softly (0.3 s)
    const float k = s_Fresh ? 1 : .054f;

    s_Cov += (cov - s_Cov) * k;
    const float f = MIN(s_Cov * 100 / s_Tune->dark[1], 1);
    for (int c = 0; c < 3; c++) {
        s_Mean[c] += (mean[c] - s_Mean[c]) * k;
        col[c] =
            amb[c] + (.5f * s_Mean[c] - amb[c]) * f * s_Tune->dark[2] / 100;
    }
    return MAX(s_Tune->room[0] - s_Tune->dark[0] * f, 0) / 100;
}

static bool Add(void* ot) {
    static LightPrim prims[2][PARTS]; // for each frame buffer and part
    static int id;
    const int buf = g_CurrentBuffer == &g_GpuBuffers[1];
    bool fading = false;

    memset(g_LightTuneHere, 0, sizeof(g_LightTuneHere));
    // ST0 shifts the draw offset. A hidden layer keeps its lit picture
    if (!RoomLight_Wanted() || s_Gl < 0 || !(g_Tilemap.flags & LAYER_SHOW) ||
        !g_Tilemap.tileDef || !g_Tilemap.fg || g_StageId == STAGE_ST0 ||
        g_Tilemap.hSize * g_Tilemap.vSize > ROOM_CELLS) {
        return false;
    }
    // the save rooms of 4CE2C.c
    s_Tune =
        LightTune_At(g_StageId, g_Tilemap.left & 63, g_Tilemap.top & 63,
                     (D_8003C708.flags & LAYOUT_RECT_PARAMS_UNKNOWN_20) != 0);
    Load();
    Lights();
    fading = Fires();
    float dcol[3];
    const float dark = Darkness(dcol);
    s_Dark = s_Fresh         ? dark
             : dark > s_Dark ? MIN(s_Dark + 1 / 32.f, dark)
                             : MAX(s_Dark - 1 / 32.f, dark);
    for (int i = 0; i < LIGHT_MAX; i++) {
        fading |= s_Slot[i].fade > 0;
    }
    if ((s_Dark == 0 && !fading) || g_LightTuneOff) {
        return false;
    }
    Frame* f = &s_Frame[buf];
    Fill(f);
    FillFires(f);
    GlassLight_Fill(buf, s_Tune);
    memcpy(s_Near.light, f->light, sizeof(s_Near.light));
    memcpy(s_Near.col, f->col, sizeof(s_Near.col));
    s_Near.n = f->n;
    s_Near.at = g_Timer;
    f->hero.w = 0;                 // RoomLight_Hero comes after
    f->id = id = id % 0x10000 + 1; // never 0 (no copy) or -1 (the warm-up)
    f->dark = s_Dark;
    memcpy(f->dcol, dcol, sizeof(f->dcol));
    f->still = s_Still;
    f->wall[0] = s_Tune->wall[0] / 100.f;
    f->wall[1] = s_Tune->wall[1];
    f->wall[2] = s_Tune->wall[2] / 100.f;
    f->vol = s_Tune->dark[3] / 100.f;
    f->glows = GlassLight_Panes(f->glow);
    f->room = s_Room;
    f->l = (s16)(g_cameraOffsetX - g_Tilemap.scrollX.i.hi);
    f->t = (s16)(g_cameraOffsetY - g_Tilemap.scrollY.i.hi);
    Psyz_GpuRegisterCommandHandler(LIGHT_GP0, LightGp0, NULL);
    // SKY: under the front tiles, which LightFrontTiles may draw at 0x78. A
    // Saturn stage has its sky at 0x20 and the wall behind at 0x40
    const int slot[PARTS] = {
        0x79, 0xC1, s_Native ? 0x3F : MAX(MIN(g_Tilemap.order, 0x78) - 1, 0)};
    for (int part = 0; part < (s_Sky ? PARTS : PART_SKY); part++) {
        LightPrim* p = &prims[buf][part];

        setlen(p, 1);
        p->code[0] = LIGHT_GP0 << 24 | buf << 2 | part;
        addPrim((OT_TYPE*)ot + slot[part], p);
    }
    Crystal(ot, buf, f);
    return true;
}

void RoomLight_Add(void* ot) {
    LightPage_Add(ot); // the /light page asks for a picture
    const bool was = s_On;

    s_On = Add(ot);
    s_OnAt = g_Timer;
    if (s_On || was) {
        Halos(s_On);
    }
    if (!s_On && was) {
        SaveLight_Show();
    }
}

// RenderEntities, after RoomLight_Add: this frame's picture of Alucard, as it
// lies in his sprite sheet (w, h, pivot, palette numbers), and its place.
// ponytail: whatever is drawn over him takes his relief there; a mask of the
// later sprites if a weapon ever looks wrong
void RoomLight_Hero(const u8* sprite, int x, int y, bool left) {
    static const u8* last;
    static int pose;
    const int w = sprite[0], h = sprite[1];

    if (!s_On || w > RELIEF_SIZE || h > RELIEF_SIZE) {
        return;
    }
    if (sprite != last) {
        last = sprite;
        pose++;
        Relief_Hero(sprite + 4, w, h, s_Hero[pose & 1]);
    }
    Frame* f = &s_Frame[g_CurrentBuffer == &g_GpuBuffers[1]];
    f->hero.x = x;
    f->hero.y = y;
    f->hero.w = w;
    f->hero.h = h;
    f->hero.left = left;
    f->hero.pose = pose;
}
