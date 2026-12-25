// SPDX-License-Identifier: AGPL-3.0-or-later
// Candle light in the rooms with a light (room_light.h). Two GP0 commands a
// frame. KEEP, between the walls and the figures: the normals from the wall
// picture and a copy of it. APPLY, after the figures: the light over the
// finished picture; a pixel that left the copy is a figure.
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
#include "hero_relief.h"
#include "room_light_glsl.h"
#include "save_light.h"
#include "light_tune.h"

extern s32 g_SlideSide; // 4CE2C.c: -1 none, else a room slide runs
_Static_assert((int)TUNE_CRYSTAL == LIGHT_KINDS, "the kinds of light_tune.h");

#define LIGHT_GP0 0x12 // a NOP on the PS1 GPU
#define FADE 15        // frames a light comes and goes
#define BUILDS 2       // visibility maps a frame at most
enum { ROOM_CELLS = 64, ROOM_TILES = ROOM_CELLS * 256 };

enum { PART_KEEP, PART_APPLY, PART_SKY, PARTS };
// texture units; unit 0 is psyz's. P4 and P5 read the first seven
enum {
    UNIT_SCENE = 1,
    UNIT_KEEP,
    UNIT_MAP,
    UNIT_DIF,
    UNIT_SPC,
    UNIT_GLOW,
    UNIT_WORK,  // the input of P2 and P3, the visibility of P4
    UNIT_GLASS, // P4: of the save crystal
    UNIT_DEPTH,
    UNIT_HERO,
    UNIT_SKY,
};
enum { TEX_H, TEX_LOC, TEX_MAP, TEX_DIF, TEX_SPC, TEX_GLOW, GRIDS };
// H, Loc, Map, the three of Gather, the copies, the read side of the copies
enum { FBO_H, FBO_LOC, FBO_MAP, FBO_LIGHT, FBO_KEEP, FBO_SKY, FBO_READ, FBOS };
enum { P1, P2, P3, P4, P5, PROGRAMS };

typedef struct {
    const LightSource* src; // NULL: free
    int x, y, fade;         // room px; 0..FADE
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
    float light[LIGHT_MAX][4], col[LIGHT_MAX][4], sway[LIGHT_MAX][3];
    struct {
        int x, y, w, h, pose; // draw coordinates; w 0: he is not there
        bool left;
    } hero;
} Frame;

static Slot s_Slot[LIGHT_MAX]; // the index is its layer of vis
static Frame s_Frame[2];       // one for each frame buffer
static u8 s_Stone[ROOM_TILES], s_Depth[ROOM_TILES];
static int s_DepthW, s_DepthH; // of the loaded room, in tiles
static bool s_NewDepth;
static bool s_Sky;              // a far picture shows between the front tiles
static int s_Room;              // counts the loads
static int s_UpW, s_UpH;        // of the depth on the GPU
static const LightTune* s_Tune; // the numbers of the room on screen
static float s_Dark;
static int s_Fresh; // frames after a cut: a new light starts at full power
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
static struct {
    GLint res, off, clip;
} s_1;
static GLint s_2Inv;
static struct {
    GLint inv, off, org, tiles, skyOk, res;
} s_3;
static struct {
    GLint strength, shine, relief, faint, gem, soft;
    GLint keepOk, res, off, org, n, light, col, sway, hero;
} s_4;
static struct {
    GLint keepOk, res, off, dark;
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

static void Sampler(GLuint program, const char* name, int unit) {
    glUniform1i(glGetUniformLocation(program, name), unit);
}

static GLint At(int part, const char* name) {
    return glGetUniformLocation(s_Program[part], name);
}

static bool Setup(void) {
    static const char* const source[PROGRAMS] = {
        ROOM_LIGHT_P1, ROOM_LIGHT_P2, ROOM_LIGHT_P3, ROOM_LIGHT_P4,
        ROOM_LIGHT_P5};
    static const GLenum three[] = {
        GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1, GL_COLOR_ATTACHMENT2};

    for (int i = 0; i < PROGRAMS; i++) {
        s_Program[i] = CastleView_Program(ROOM_LIGHT_VS, source[i]);
        if (!s_Program[i]) {
            return false;
        }
    }
    glUseProgram(s_Program[P1]);
    Sampler(s_Program[P1], "uScene", UNIT_SCENE);
    s_1.res = At(P1, "uRes");
    s_1.off = At(P1, "uOff");
    s_1.clip = At(P1, "uClip");
    glUseProgram(s_Program[P2]);
    Sampler(s_Program[P2], "uH", UNIT_WORK);
    s_2Inv = At(P2, "uInv");
    glUseProgram(s_Program[P3]);
    Sampler(s_Program[P3], "uLoc", UNIT_WORK);
    Sampler(s_Program[P3], "uDepth", UNIT_DEPTH);
    glUniform1f(At(P3, "uK"), 1.2f);
    s_3.inv = At(P3, "uInv");
    s_3.off = At(P3, "uOff");
    s_3.org = At(P3, "uOrg");
    s_3.tiles = At(P3, "uTiles");
    s_3.skyOk = At(P3, "uSkyOk");
    s_3.res = At(P3, "uRes");
    Sampler(s_Program[P3], "uScene", UNIT_SCENE);
    Sampler(s_Program[P3], "uSky", UNIT_SKY);
    glUseProgram(s_Program[P4]);
    Sampler(s_Program[P4], "uScene", UNIT_SCENE);
    Sampler(s_Program[P4], "uKeep", UNIT_KEEP);
    Sampler(s_Program[P4], "uMap", UNIT_MAP);
    Sampler(s_Program[P4], "uVis", UNIT_WORK);
    Sampler(s_Program[P4], "uGlass", UNIT_GLASS);
    Sampler(s_Program[P4], "uHero", UNIT_HERO);
    s_4.strength = At(P4, "uStrength");
    s_4.shine = At(P4, "uShine");
    s_4.relief = At(P4, "uRelief");
    s_4.faint = At(P4, "uFar");
    s_4.gem = At(P4, "uGem");
    s_4.soft = At(P4, "uSoftGlass");
    s_4.keepOk = At(P4, "uKeepOk");
    s_4.res = At(P4, "uRes");
    s_4.off = At(P4, "uOff");
    s_4.org = At(P4, "uOrg");
    s_4.n = At(P4, "uN");
    s_4.light = At(P4, "uL");
    s_4.col = At(P4, "uC");
    s_4.sway = At(P4, "uS");
    s_4.hero = At(P4, "uHeroAt");
    glUseProgram(s_Program[P5]);
    Sampler(s_Program[P5], "uScene", UNIT_SCENE);
    Sampler(s_Program[P5], "uKeep", UNIT_KEEP);
    Sampler(s_Program[P5], "uMap", UNIT_MAP);
    Sampler(s_Program[P5], "uDif", UNIT_DIF);
    Sampler(s_Program[P5], "uSpc", UNIT_SPC);
    Sampler(s_Program[P5], "uGlow", UNIT_GLOW);
    s_5.keepOk = At(P5, "uKeepOk");
    s_5.res = At(P5, "uRes");
    s_5.off = At(P5, "uOff");
    s_5.dark = At(P5, "uDark");

    for (int i = 0; i < GRIDS; i++) {
        const bool mips = i == TEX_H || i == TEX_LOC;
        s_Tex[i] =
            Texture(GL_TEXTURE_2D, mips ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST,
                    mips ? GL_LINEAR : GL_NEAREST);
    }
    s_KeepTex = Texture(GL_TEXTURE_2D, GL_NEAREST, GL_NEAREST);
    s_SkyTex = Texture(GL_TEXTURE_2D, GL_NEAREST, GL_NEAREST);
    s_DepthTex = Texture(GL_TEXTURE_2D, GL_NEAREST, GL_NEAREST);
    s_HeroTex = Texture(GL_TEXTURE_2D, GL_NEAREST, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, RELIEF_SIZE, RELIEF_SIZE, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    s_VisTex = Texture(GL_TEXTURE_2D_ARRAY, GL_LINEAR, GL_LINEAR);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_R8, LIGHT_CELLS, LIGHT_CELLS,
                 LIGHT_MAX, 0, GL_RED, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffers(FBOS, s_Fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, s_Fbo[FBO_LIGHT]);
    glDrawBuffers(3, three);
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

static void Alloc(GLuint tex, int w, int h) {
    Bind(UNIT_WORK, tex);
    glTexImage2D(
        GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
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
    static const int fbo[GRIDS] = {
        FBO_H, FBO_LOC, FBO_MAP, FBO_LIGHT, FBO_LIGHT, FBO_LIGHT};
    bool ok = true;

    if (w == s_W && h == s_H && res == s_Res) {
        return true;
    }
    s_GridW = (w + 31) & ~15; // one tile more than the canvas
    s_GridH = (h + 31) & ~15;
    for (int i = 0; i < GRIDS; i++) {
        Alloc(s_Tex[i], s_GridW, s_GridH);
        Attach(fbo[i], i >= TEX_DIF ? i - TEX_DIF : 0, s_Tex[i]);
    }
    for (int i = FBO_H; i <= FBO_LIGHT; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, s_Fbo[i]);
        ok = ok && Complete();
    }
    Alloc(s_KeepTex, w * res, h * res);
    Attach(FBO_KEEP, 0, s_KeepTex);
    ok = ok && Complete();
    Alloc(s_SkyTex, w, h);
    Attach(FBO_SKY, 0, s_SkyTex);
    ok = ok && Complete();
    s_W = w;
    s_H = h;
    s_Res = res;
    s_KeptId = s_SkyId = 0;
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

// the whole grid of one own target
static void Target(int fbo) {
    glBindFramebuffer(GL_FRAMEBUFFER, s_Fbo[fbo]);
    glViewport(0, 0, s_GridW, s_GridH);
    glScissor(0, 0, s_GridW, s_GridH);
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

// Psyz_VideoCanvasPass at KEEP: the walls are on the canvas
static void DrawKeep(const PsyzCanvasPass* pass, void* user) {
    const Frame* f = user;
    const int res = pass->res;
    const int x = pass->x + f->l, y = pass->y + f->t; // the room there
    // the grid stays on the room's tiles, so the relief does not crawl
    const float ox = (float)((x & 15) - 16), oy = (float)((y & 15) - 16);

    if (!Ready(pass)) {
        return;
    }
    Bind(UNIT_SCENE, pass->scene);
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

    Target(FBO_H);
    glUseProgram(s_Program[P1]);
    glUniform1f(s_1.res, (float)res);
    glUniform2f(s_1.off, ox, oy);
    glUniform4f(s_1.clip, pass->clip[0] * res, pass->clip[1] * res,
                (pass->clip[0] + pass->clip[2]) * res,
                (pass->clip[1] + pass->clip[3]) * res);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    Bind(UNIT_WORK, s_Tex[TEX_H]);
    glGenerateMipmap(GL_TEXTURE_2D);

    Target(FBO_LOC);
    glUseProgram(s_Program[P2]);
    glUniform2f(s_2Inv, 1.f / s_GridW, 1.f / s_GridH);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    Bind(UNIT_WORK, s_Tex[TEX_LOC]);
    glGenerateMipmap(GL_TEXTURE_2D);

    Target(FBO_MAP);
    Bind(UNIT_SKY, s_SkyTex);
    glUseProgram(s_Program[P3]);
    glUniform1i(
        s_3.skyOk,
        s_SkyId == f->id && !memcmp(s_SkyClip, pass->clip, sizeof(s_SkyClip)));
    glUniform1i(s_3.res, res);
    glUniform2f(s_3.inv, 1.f / s_GridW, 1.f / s_GridH);
    glUniform2f(s_3.off, ox, oy);
    glUniform2f(s_3.org, (float)x, (float)y);
    glUniform2f(s_3.tiles, (float)s_UpW, (float)s_UpH);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    Copy(pass, FBO_KEEP, res);
    s_KeptId = f->id;
    memcpy(s_KeptClip, pass->clip, sizeof(s_KeptClip));
}

// Psyz_VideoCanvasPass at APPLY: the figures are on the canvas too
static void DrawApply(const PsyzCanvasPass* pass, void* user) {
    static const float zero[4];
    static const float flat[4] = {128 / 255.f, 128 / 255.f, .25f, 1};
    const Frame* f = user;
    const int res = pass->res;
    const int x = pass->x + f->l, y = pass->y + f->t;
    const float ox = (float)((x & 15) - 16), oy = (float)((y & 15) - 16);

    if (!Ready(pass)) {
        return;
    }
    // first: it draws into a target of its own
    float soft = 0;
    const GLuint glass =
        f->gem < 0 ? 0 : SaveLight_Cube((int)(f - s_Frame), &soft);
    glActiveTexture(GL_TEXTURE0 + UNIT_GLASS);
    glBindTexture(GL_TEXTURE_CUBE_MAP, glass);
    // no copy of this frame: all wall, never a frame without the light
    const bool kept = s_KeptId == f->id &&
                      !memcmp(s_KeptClip, pass->clip, sizeof(s_KeptClip));
    if (!kept) {
        Target(FBO_MAP);
        glClearBufferfv(GL_COLOR, 0, flat);
    }
    Bind(UNIT_SCENE, pass->scene);
    Bind(UNIT_KEEP, s_KeepTex);
    Bind(UNIT_MAP, s_Tex[TEX_MAP]);
    Bind(UNIT_DIF, s_Tex[TEX_DIF]);
    Bind(UNIT_SPC, s_Tex[TEX_SPC]);
    Bind(UNIT_GLOW, s_Tex[TEX_GLOW]);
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
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    Bind(UNIT_HERO, s_HeroTex);
    if (f->hero.w && f->hero.pose != s_HeroUp) {
        s_HeroUp = f->hero.pose;
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, f->hero.w, f->hero.h, GL_RGBA,
                        GL_UNSIGNED_BYTE, s_Hero[s_HeroUp & 1]);
    }
    glBindVertexArray(s_Vao);

    Target(FBO_LIGHT);
    if (f->n) {
        glUseProgram(s_Program[P4]);
        glUniform1f(s_4.strength, f->strength);
        glUniform1f(s_4.shine, f->shine);
        glUniform1f(s_4.relief, f->relief);
        glUniform1f(s_4.faint, f->faint);
        glUniform1i(s_4.gem, glass ? f->gem : -1);
        glUniform1f(s_4.soft, soft);
        glUniform1i(s_4.keepOk, kept);
        glUniform1i(s_4.res, res);
        glUniform2f(s_4.off, ox, oy);
        glUniform2f(s_4.org, (float)x, (float)y);
        glUniform1i(s_4.n, f->n);
        glUniform4fv(s_4.light, f->n, f->light[0]);
        glUniform4fv(s_4.col, f->n, f->col[0]);
        glUniform3fv(s_4.sway, f->n, f->sway[0]);
        glUniform4f(
            s_4.hero, (float)(pass->x + f->hero.x),
            (float)(pass->y + f->hero.y),
            (float)(f->hero.left ? -f->hero.w : f->hero.w), (float)f->hero.h);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    } else {
        for (int i = 0; i < 3; i++) {
            glClearBufferfv(GL_COLOR, i, zero);
        }
    }

    glBindFramebuffer(GL_FRAMEBUFFER, pass->target);
    glViewport(0, 0, pass->w * res, pass->h * res);
    glScissor(pass->clip[0] * res, pass->clip[1] * res, pass->clip[2] * res,
              pass->clip[3] * res);
    glUseProgram(s_Program[P5]);
    glUniform1i(s_5.keepOk, kept);
    glUniform1i(s_5.res, res);
    glUniform2f(s_5.off, ox, oy);
    glUniform1f(s_5.dark, f->dark);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glActiveTexture(GL_TEXTURE0);
}

static int LightGp0(const u_long* words, int n, void* user) {
    Frame* f = &s_Frame[words[0] >> 2 & 1];

    static void (* const draw[PARTS])(
        const PsyzCanvasPass*, void*) = {DrawKeep, DrawApply, DrawSky};

    Psyz_VideoCanvasPass(draw[words[0] & 3], f);
    return 1;
}

bool RoomLight_Wanted(void) { return g_RoomLight; }

// not after a room that never came to RoomLight_Add (a Saturn stage)
bool RoomLight_On(void) { return s_On && g_Timer - s_OnAt <= 1; }

// Not at the first lit room: the player sees the stall there. One frame of one
// light on a canvas of its own: the Switch driver compiles at the first draw.
// The caller restores the GL state.
void RoomLight_Warm(void) {
    static Frame f = {.n = 1, .id = -1, .gem = -1};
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
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(2, tex);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
}

bool RoomLight_Front(int order, int flags) {
    return s_On && order >= 0x79 && !(flags & LAYER_SEMI_TRANS);
}

// the darkness of this room; 0: a room without a light
static float RoomDark(void) {
    float x, y;

    return Light_RoomLit(g_StageId, g_Tilemap.left & 63, g_Tilemap.top & 63) ||
                   SaveLight_Lamp(&x, &y)
               ? s_Tune->room[0] / 100.f
               : 0;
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

    if (key == loaded && fg == g_Tilemap.fg && stage == g_StageId) {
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
        }
    }
    // a cut shows the new room as it will stay, with no change after it
    if (g_SlideSide == -1) {
        s_Dark = RoomDark();
        s_Fresh = FADE;
    }
    was_left = left;
    was_top = top;
    // the back layer is a wall of this room, not a far picture: it moves with
    // the room (func_800F0940), or it is the back of the hall of NO2 and RNO2
    const bool hall = bg->scrollKind == 3;
    const bool wall =
        (bg->flags & LAYER_SHOW) && !(bg->flags & LAYER_WRAP_BG) &&
        bg->w == g_Tilemap.hSize && bg->h == g_Tilemap.vSize &&
        (bg->scrollKind == 1 || hall);
    for (int i = 0; i < w * h; i++) {
        const int tile = g_Tilemap.fg[i];

        s_Stone[i] = Light_Stone(g_Tilemap.tileDef->collision[tile]);
        front[i] = tile != 0;
        // the hall moves at half speed: its few empty tiles have no fixed place
        back[i] = wall && (hall || bg->layout[i]);
    }
    Light_Depth(s_Stone, front, back, wall, w, h, s_Depth);
    // ponytail: not for a far picture behind holes in the back wall
    // the far picture also shows through clear pixels of a front tile
    s_Sky = !wall && ((bg->flags & LAYER_SHOW) || memchr(s_Depth, 0, w * h));
    s_DepthW = w;
    s_DepthH = h;
    s_NewDepth = true;
    s_Room++;
}

// the save crystal: a light without a candle
static const LightSource s_Crystal = {
    .kind = TUNE_CRYSTAL, .col = {1, .9f, .72f}};

// a light of this frame at x, y of the room: its slot, or a new one
static void Light(const LightSource* src, int x, int y, int* builds) {
    Slot* slot = NULL;
    Slot* spare = NULL;

    for (int k = 0; k < LIGHT_MAX && !slot; k++) {
        Slot* s = &s_Slot[k];

        if (s->src == src && !s->seen && abs(s->x - x) <= 2 &&
            abs(s->y - y) <= 2) {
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
        slot->x = x;
        slot->y = y;
        Light_Vis(s_Stone, g_Tilemap.hSize * 16, g_Tilemap.vSize * 16, x, y,
                  slot->vis);
        slot->dirty = true;
        slot->fade = s_Fresh ? FADE : 0;
    }
    if (src == &s_Crystal) { // it rises some px with the coffin
        slot->x = x;
        slot->y = y;
    }
    slot->seen = true;
    g_LightTuneHere[src->kind]++;
}

// the live lights of the room: their slots come and go
static void Lights(void) {
    int builds = 0;
    float gx, gy;

    for (int i = 0; i < LIGHT_MAX; i++) {
        s_Slot[i].seen = false;
    }
    if (SaveLight_Lamp(&gx, &gy)) {
        Light(&s_Crystal, (int)gx, (int)gy, &builds);
    }
    // ponytail: the first 16 candles by entity order, not the nearest ones;
    // entities live near the view only, so more than 16 is not expected
    for (int i = STAGE_ENTITY_START; i < TOTAL_ENTITY_COUNT; i++) {
        const Entity* e = &g_Entities[i];
        const LightSource* src;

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

// this frame's numbers for the GPU
static void Fill(Frame* f) {
    // the flames move at 15 Hz, as on the PS1
    const double time = (g_GameTimer / 4) / 15.0;

    f->strength = s_Tune->room[1] / 100.f;
    f->faint = s_Tune->room[2] / 100.f;
    f->relief = s_Tune->look[0] / 100.f * 2.5f;
    f->shine = s_Tune->look[1] / 100.f;
    f->gem = -1;
    f->n = 0;
    for (int i = 0; i < LIGHT_MAX; i++) {
        const Slot* s = &s_Slot[i];

        if (!s->fade) {
            continue;
        }
        const short* v = s_Tune->kind[s->src->kind];
        const LightKind own = {v[0], v[1], v[2], v[3], v[4]};
        const LightKind* kind = &own;
        static const float warm[3] = {1, .72f, .38f};
        LightNow now = {.x = s->x, .y = s->y, .sway = {0, 0, 1}};

        if (s->src == &s_Crystal) { // GEM_GAIN, GEM_REACH of the mock-up
            now.k = 1.2f * SaveLight_Pulse(kind->flicker / 100);
            now.radius = 1.4f * kind->radius;
            if (s->seen) {
                f->gem = f->n;
            }
        } else {
            Light_Flame((float)s->x, (float)s->y, i, kind, time, &now);
        }
        f->light[f->n][0] = now.x;
        f->light[f->n][1] = now.y;
        f->light[f->n][2] = now.k * s->fade / FADE * kind->strength / 100;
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
    const float dark = RoomDark();
    s_Dark = dark > s_Dark ? MIN(s_Dark + 1 / 32.f, dark)
                           : MAX(s_Dark - 1 / 32.f, dark);
    for (int i = 0; i < LIGHT_MAX; i++) {
        fading |= s_Slot[i].fade > 0;
    }
    if ((s_Dark == 0 && !fading) || g_LightTuneOff) {
        return false;
    }
    Frame* f = &s_Frame[buf];
    Fill(f);
    f->hero.w = 0;                 // RoomLight_Hero comes after
    f->id = id = id % 0x10000 + 1; // never 0 (no copy) or -1 (the warm-up)
    f->dark = s_Dark;
    f->room = s_Room;
    f->l = (s16)(g_cameraOffsetX - g_Tilemap.scrollX.i.hi);
    f->t = (s16)(g_cameraOffsetY - g_Tilemap.scrollY.i.hi);
    Psyz_GpuRegisterCommandHandler(LIGHT_GP0, LightGp0, NULL);
    // SKY: under the front tiles, which LightFrontTiles may draw at 0x78
    const int slot[PARTS] = {
        0x79, 0xC1, MAX(MIN(g_Tilemap.order, 0x78) - 1, 0)};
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
    const bool was = s_On;

    s_On = Add(ot);
    s_OnAt = g_Timer;
    if (s_On || was) {
        Halos(s_On);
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
