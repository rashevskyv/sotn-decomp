// SPDX-License-Identifier: AGPL-3.0-or-later
// The crystal of the save rooms as a lamp (save_light.h). The game half takes
// the faces and wires that src/dra/62DEC.c would draw. The GL half draws them
// behind and before Alucard with two GP0 commands, and draws the glass seen
// from the light into a cube map for the room's light.
#include <game.h>
#include <psyz/gpu.h>
#include <psyz/video.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "room_light.h" // before windows.h of glad
#ifdef _WIN32
#include <glad/glad.h> // its windows.h defines "near" and "far"
#else
#include <GLES3/gl3.h>
#endif
#include "castle_view.h"
#include "room_music.h"
#include "save_light.h"
#include "save_light_glsl.h"

extern int g_Dithering; // sotn.ini, ini_keys.c
extern int g_Sharp3d;

#define SAVE_GP0 0x14 // a NOP on the PS1 GPU
#define FACES 24
#define WIRES 18
#define SIDE 128    // px of a side of the cube map
#define ATLAS_W 256 // the ball's texture left, the coffin's right
#define ATLAS_H 128
#define GEM_FLOATS 7   // pos 2, uv 2, col 3
#define GLASS_FLOATS 9 // pos 3, uv 4, col 2
#define GEM_VERTS (FACES * 3 + WIRES * 6 + 6)
// the units of room_light.c and room_fog.c are lower
enum { UNIT_ATLAS = 11, UNIT_CUBE };

typedef struct {
    float v[3][3];  // turned, from the light: x right, y down, z away
    float uv[3][2]; // atlas px
    float nz, z;    // outward normal, order key
    float alpha, cubeAlpha;
    bool front, coffin, ahead; // ahead: before Alucard
} Face;

typedef struct {
    float x[2], y[2], grey[2]; // from the middle
    bool front;
} Wire;

typedef struct {
    bool began, mine;
    int shape, open, turn, y;
    int count; // faces offered since SaveLight_Begin
    float fast; // 1: the glass picture is sharp, 0: too fast, one even colour
    int faces, wires;
    Face face[FACES];
    Wire wire[WIRES];
    u16 clut[2], tpage; // of the two textures, 0: not seen
} Lamp;

typedef struct {
    bool mine;
    int faces, wires;
    Face face[FACES]; // far first
    Wire wire[WIRES];
    SaveLightLook look;
    float lod, spin;
} Frame;

typedef struct {
    O_TAG;
    u_long code[2]; // SAVE_GP0 | buf << 1 | group; the middle
} SavePrim;

typedef struct {
    const Frame* f;
    int group; // 0: behind Alucard, 1: before him
    float x, y;
} Part;

typedef struct {
    GLint blend[4], equation[2], vbo;
    GLboolean mask[4];
} State;

static Lamp s_Lamp = {.fast = 1};
static struct {
    Primitive* prim;
    int mode;
} s_Hid[FACES + WIRES];  // of the game's crystal; prim NULL: none
static Frame s_Frame[2]; // one for each frame buffer
static int s_Last;       // the buffer queued last
static u32 s_QueuedAt;   // g_Timer then
static bool s_Queued;
static int s_MidX, s_MidY; // draw coordinates, of the frame queued last

static u8 s_Atlas[ATLAS_W * ATLAS_H * 4];
static bool s_NewAtlas; // s_Atlas is not on the GPU yet
static u32 s_ReadKey[2], s_ReadAt;
static int s_Reads; // of this key

static bool s_Canvas = true; // false: psyz has no canvas for the last pass
static int s_Gl;             // 0: not made yet, 1: made, -1: it failed
static GLuint s_Gem, s_Glass, s_GemVao, s_GlassVao, s_Vbo, s_Fbo;
static GLuint s_AtlasTex, s_CubeTex;
static struct {
    GLint mid, size, amb, beat, fade, res, org, mark;
} s_GemAt;
static struct {
    GLint side, tint;
} s_GlassAt;

// --- the game ---

// false: no lamp; all is forgotten when the save room is left
static bool Alive(void) {
    if (!RoomMusic_InSaveRoom()) {
        // shape, open: Lit(), while a room slide fades the light of the old room
        s_Lamp = (Lamp){.shape = s_Lamp.shape, .open = s_Lamp.open, .fast = 1};
        s_Queued = false;
    }
    return s_Lamp.began;
}

// false: the game draws the crystal itself, as without the light
static bool Mine(void) { return RoomLight_On() && s_Gl >= 0 && s_Canvas; }

static void Hide(int i, Primitive* p) {
    if (i < LEN(s_Hid)) {
        s_Hid[i].prim = p;
        s_Hid[i].mode = p->drawMode;
    }
    p->drawMode = DRAW_HIDE;
}

void SaveLight_Show(void) {
    if (!Alive()) { // the prims are not the crystal's any more
        return;
    }
    for (int i = 0; i < LEN(s_Hid); i++) {
        if (s_Hid[i].prim) {
            s_Hid[i].prim->drawMode = s_Hid[i].mode;
            s_Hid[i].prim = NULL;
        }
    }
}

void SaveLight_Begin(int shape, int open, int turn, int y) {
    Lamp* l = &s_Lamp;
    const int speed = l->began ? (turn - l->turn) & 0xFFF : 0;
    // 2: the coffin flies apart. No set comes after it, so it must end still
    const float to = shape == 2 ? 1 : 1 - (speed - 16) / 96.f;
    const float fast = to < 0 ? 0 : to > 1 ? 1 : to;

    l->fast += fast - l->fast > .04f    ? .04f
               : fast - l->fast < -.04f ? -.04f
                                        : fast - l->fast;
    l->began = true;
    l->mine = Mine();
    l->shape = shape;
    l->open = open;
    l->turn = turn;
    l->y = y;
    l->count = l->faces = 0;
    memset(s_Hid, 0, FACES * sizeof(*s_Hid));
}

static float Clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

void SaveLight_Piece(
    const MATRIX* m, const SVECTOR v[3], bool front, Primitive* p) {
    Lamp* l = &s_Lamp;
    // ponytail: the face's number is its count, right while no face is left
    // out by nclip_otz (none is that far)
    const int i = l->count++;
    const int open = l->open;
    const bool coffin =
        l->shape == 1 || l->shape == 2 || (l->shape == 3 && open >= 0x40);
    const u8 uv[3][2] = {{p->u0, p->v0}, {p->u1, p->v1}, {p->u2, p->v2}};
    // the ball's texture: the coffin has it too outside the last save step
    const int half = !(p->u0 == 0xDB && p->v0 == 0xA8 && p->u1 == 0xBC);

    if (l->mine) {
        Hide(MIN(i, FACES - 1), p);
    }
    l->clut[half] = p->clut;
    l->tpage = p->tpage;
    if (l->faces >= FACES || (l->shape == 2 && open >= 0x7F)) {
        return;
    }
    Face* f = &l->face[l->faces++];
    float mid[3] = {0, 0, 0};
    for (int j = 0; j < 3; j++) {
        for (int k = 0; k < 3; k++) {
            f->v[j][k] = (m->m[k][0] * v[j].vx + m->m[k][1] * v[j].vy +
                          m->m[k][2] * v[j].vz) /
                         4096.f;
            mid[k] += f->v[j][k] / 3;
        }
        f->uv[j][0] = uv[j][0] - 0x80 + half * 128;
        f->uv[j][1] = uv[j][1] - 0x80;
    }
    float a[3], b[3], n[3];
    for (int k = 0; k < 3; k++) {
        a[k] = f->v[1][k] - f->v[0][k];
        b[k] = f->v[2][k] - f->v[0][k];
    }
    n[0] = a[1] * b[2] - a[2] * b[1];
    n[1] = a[2] * b[0] - a[0] * b[2];
    n[2] = a[0] * b[1] - a[1] * b[0];
    const float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    // outward: a front face, and only it, looks at the eye 256 px before the
    // light
    const bool facing =
        n[0] * mid[0] + n[1] * mid[1] + n[2] * (mid[2] + 256) < 0;
    f->nz = len ? (facing == front ? n[2] : -n[2]) / len : 0;
    f->z = mid[2];
    f->front = front;
    f->coffin = coffin;
    f->ahead = front && (coffin || (l->shape == 0 && open >= 0x10));
    f->alpha = 1;
    if (l->shape == 3) {
        f->alpha = Clamp01((coffin ? open - 0x40 : 0x40 - open) / 32.f);
    } else if (l->shape != 2 && open >= 0x40) {
        f->alpha = Clamp01((0x7F - open) / 63.f * 2); // standing out
    }
    f->cubeAlpha = f->alpha;
    if (l->shape == 2) {
        int fly = i * 4 - 0x5C + open;
        fly = fly < 0 ? 0 : fly > 0x7F ? 0x7F : fly;
        f->cubeAlpha = Clamp01((0x7F - fly) / 30.f);
    }
}

void SaveLight_Wires(void) {
    s_Lamp.mine = Mine();
    s_Lamp.wires = 0;
    memset(s_Hid + FACES, 0, WIRES * sizeof(*s_Hid));
}

void SaveLight_Wire(Primitive* p, bool front) {
    Lamp* l = &s_Lamp;

    if (l->mine) {
        Hide(FACES + l->wires, p);
    }
    if (l->wires < WIRES) {
        // .5: the middle of the pixel, the middle of the screen is x 128
        l->wire[l->wires++] = (Wire){
            .x = {p->x0 + .5f - 128, p->x1 + .5f - 128},
            .y = {p->y0 + .5f - l->y, p->y1 + .5f - l->y},
            .grey = {p->r0 / 255.f, p->r1 / 255.f},
            .front = front,
        };
    }
}

// --- the light ---

bool SaveLight_Lamp(float* x, float* y) {
    if (!Alive()) {
        return false;
    }
    *x = (float)(128 + g_Tilemap.scrollX.i.hi);
    *y = (float)(s_Lamp.y + g_Tilemap.scrollY.i.hi);
    return true;
}

// The light stays while the ball shatters round it and until the coffin has
// closed over it. On the way the coffin's faces shade it (the cube map) and
// cover the glow, so it goes out unseen, under them. None after that, also not
// when the coffin flies apart. It comes back with the ball after a save that
// did not happen
static float Lit(void) {
    switch (s_Lamp.shape) {
    case 0:
        return 1;
    case 1:
        return s_Lamp.open > 0;
    case 3:
        return Clamp01((0x40 - s_Lamp.open) / 32.f);
    }
    return 0;
}

float SaveLight_Pulse(float flicker) {
    const int f = g_GameTimer & 127;
    const float e = f > 120 ? (f - 120) / 8.f : expf(-f / 16.f);

    return (1 + flicker * (1.1f * e - .12f)) * Lit();
}

// the two textures of the crystal out of the VRAM
static void ReadAtlas(void) {
    static u16 page[32 * ATLAS_H], clut[2][16];
    static u8 atlas[sizeof(s_Atlas)];
    const u32 key[2] = {s_Lamp.clut[0] | (u32)s_Lamp.clut[1] << 16,
                        s_Lamp.tpage};

    // At a new texture, and some more times in case the room still loads it.
    // Not for ever: a read can wait for the GPU.
    if (!s_Lamp.tpage) {
        return;
    }
    if (memcmp(key, s_ReadKey, sizeof(key))) {
        memcpy(s_ReadKey, key, sizeof(key));
        s_Reads = 0;
    } else if (s_Reads == 4 || g_Timer - s_ReadAt < 30) {
        return;
    }
    s_Reads++;
    s_ReadAt = g_Timer;
    // u and v are 0x80..0xFF of a 4 bit page
    RECT r = {(s_Lamp.tpage & 15) * 64 + 32,
              (s_Lamp.tpage >> 4 & 1) * 256 + 128, 32, ATLAS_H};
    StoreImage(&r, (u_long*)page);
    for (int h = 0; h < 2; h++) {
        if (s_Lamp.clut[h]) {
            const int id = g_ClutIds[s_Lamp.clut[h]];
            RECT c = {(id & 0x3F) * 16, id >> 6, 16, 1};
            StoreImage(&c, (u_long*)clut[h]);
        }
    }
    DrawSync(0); // the data is in the buffers only after it
    memset(atlas, 0, sizeof(atlas));
    for (int h = 0; h < 2; h++) {
        if (!s_Lamp.clut[h]) {
            continue;
        }
        for (int i = 0; i < ATLAS_H * 128; i++) {
            const int x = i % 128, y = i / 128;
            const u16 c = clut[h][page[y * 32 + x / 4] >> (x & 3) * 4 & 15];
            u8* out = &atlas[(y * ATLAS_W + h * 128 + x) * 4];

            for (int k = 0; k < 3; k++) {
                const int v = c >> k * 5 & 31;
                out[k] = v * 8 + v / 4;
            }
            out[3] = c ? 255 : 0;
        }
    }
    if (memcmp(atlas, s_Atlas, sizeof(atlas))) {
        memcpy(s_Atlas, atlas, sizeof(atlas));
        s_NewAtlas = true;
    }
}

// --- GL ---

static GLuint Texture(int unit, GLenum target, GLint min, GLint mag) {
    GLuint tex = 0;

    glActiveTexture(GL_TEXTURE0 + unit);
    glGenTextures(1, &tex);
    glBindTexture(target, tex);
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, min);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, mag);
    glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return tex;
}

// psyz keeps its blend state: all is put back as it was
static State Save(void) {
    static const GLenum what[] = {GL_BLEND_SRC_RGB, GL_BLEND_DST_RGB,
                                  GL_BLEND_SRC_ALPHA, GL_BLEND_DST_ALPHA};
    State s;

    for (int i = 0; i < 4; i++) {
        glGetIntegerv(what[i], &s.blend[i]);
    }
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &s.equation[0]);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &s.equation[1]);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &s.vbo);
    glGetBooleanv(GL_COLOR_WRITEMASK, s.mask);
    return s;
}

static void Restore(const State* s) {
    glBlendFuncSeparate(s->blend[0], s->blend[1], s->blend[2], s->blend[3]);
    glBlendEquationSeparate(s->equation[0], s->equation[1]);
    glBindBuffer(GL_ARRAY_BUFFER, s->vbo);
    glColorMask(s->mask[0], s->mask[1], s->mask[2], s->mask[3]);
    glDisable(GL_BLEND);
}

static void Attribute(int at, int size, int stride, int off) {
    glEnableVertexAttribArray(at);
    glVertexAttribPointer(at, size, GL_FLOAT, GL_FALSE, stride * sizeof(float),
                          (const void*)(off * sizeof(float)));
}

// binds the VAO, the array buffer and units of its own; the caller restores
static bool Setup(void) {
    s_Gem = CastleView_Program(SAVE_LIGHT_GEM_VS, SAVE_LIGHT_GEM_FS);
    s_Glass = CastleView_Program(SAVE_LIGHT_GLASS_VS, SAVE_LIGHT_GLASS_FS);
    if (!s_Gem || !s_Glass) {
        return false;
    }
    glUseProgram(s_Gem);
    glUniform1i(glGetUniformLocation(s_Gem, "uTex"), UNIT_ATLAS);
    s_GemAt.mid = glGetUniformLocation(s_Gem, "uMid");
    s_GemAt.size = glGetUniformLocation(s_Gem, "uSize");
    s_GemAt.amb = glGetUniformLocation(s_Gem, "uAmb");
    s_GemAt.beat = glGetUniformLocation(s_Gem, "uBeat");
    s_GemAt.fade = glGetUniformLocation(s_Gem, "uFade");
    s_GemAt.res = glGetUniformLocation(s_Gem, "uRes");
    s_GemAt.org = glGetUniformLocation(s_Gem, "uOrg");
    s_GemAt.mark = glGetUniformLocation(s_Gem, "uMark");
    glUseProgram(s_Glass);
    glUniform1i(glGetUniformLocation(s_Glass, "uTex"), UNIT_ATLAS);
    s_GlassAt.side = glGetUniformLocation(s_Glass, "uSide");
    s_GlassAt.tint = glGetUniformLocation(s_Glass, "uTint");

    s_AtlasTex = Texture(UNIT_ATLAS, GL_TEXTURE_2D, GL_NEAREST, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, ATLAS_W, ATLAS_H, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, s_Atlas);
    s_NewAtlas = false;
    s_CubeTex = Texture(
        UNIT_CUBE, GL_TEXTURE_CUBE_MAP, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR);
    static u8 white[SIDE * SIDE * 4];
    memset(white, 0xFF, sizeof(white));
    for (int side = 0; side < 6; side++) {
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + side, 0, GL_RGBA8, SIDE,
                     SIDE, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    }
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
#ifdef GL_TEXTURE_CUBE_MAP_SEAMLESS // desktop GL; GLES3 always is
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
#endif
    glGenFramebuffers(1, &s_Fbo);
    glGenBuffers(1, &s_Vbo);
    glGenVertexArrays(1, &s_GemVao);
    glGenVertexArrays(1, &s_GlassVao);
    glBindBuffer(GL_ARRAY_BUFFER, s_Vbo);
    glBindVertexArray(s_GemVao);
    Attribute(0, 2, GEM_FLOATS, 0);
    Attribute(1, 2, GEM_FLOATS, 2);
    Attribute(2, 3, GEM_FLOATS, 4);
    glBindVertexArray(s_GlassVao);
    Attribute(0, 3, GLASS_FLOATS, 0);
    Attribute(1, 4, GLASS_FLOATS, 3);
    Attribute(2, 2, GLASS_FLOATS, 7);
    return true;
}

static bool Made(void) {
    if (!s_Gl) {
        s_Gl = Setup() ? 1 : -1;
        if (s_Gl < 0) {
            fprintf(stderr, "[save light] the shaders do not build\n");
        }
    }
    return s_Gl > 0;
}

static void BindAtlas(void) {
    glActiveTexture(GL_TEXTURE0 + UNIT_ATLAS);
    glBindTexture(GL_TEXTURE_2D, s_AtlasTex);
    if (s_NewAtlas) {
        s_NewAtlas = false;
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, ATLAS_W, ATLAS_H, GL_RGBA,
                        GL_UNSIGNED_BYTE, s_Atlas);
    }
}

static float* Put(float* out, float x, float y, float u, float v, float tone,
                  int kind, float alpha) {
    const float vertex[GEM_FLOATS] = {x, y, u, v, tone, (float)kind, alpha};

    memcpy(out, vertex, sizeof(vertex));
    return out + GEM_FLOATS;
}

// the wires of one group, one game px wide
static float* PutWires(float* out, const Part* part) {
    static const int corner[6] = {0, 1, 2, 2, 1, 3};

    for (int i = 0; i < part->f->wires; i++) {
        const Wire* w = &part->f->wire[i];

        if (w->front != part->group) {
            continue;
        }
        const float dx = w->x[1] - w->x[0], dy = w->y[1] - w->y[0];
        const float len = dx || dy ? sqrtf(dx * dx + dy * dy) : 1;
        const float nx = -dy / len / 2, ny = dx / len / 2;
        for (int j = 0; j < 6; j++) {
            const int c = corner[j], end = c >> 1, s = c & 1 ? -1 : 1;

            out = Put(out, w->x[end] + s * nx, w->y[end] + s * ny, -1, -1,
                      w->grey[end], 1, 1);
        }
    }
    return out;
}

// the faces of one group that look at the eye or away, far first
static float* PutFaces(float* out, const Part* part, bool front) {
    const Frame* f = part->f;
    const float glint = f->look.power * f->look.glass * 1.3f;

    for (int i = 0; i < f->faces; i++) {
        const Face* face = &f->face[i];

        if (face->ahead != part->group || face->front != front) {
            continue;
        }
        const int kind = face->coffin ? (front ? 4 : 5) : (front ? 2 : 3);
        const float n = face->nz < 0 ? -face->nz : 0;
        const float tone = 1 + glint * powf(n, 12);
        for (int j = 0; j < 3; j++) {
            const float* v = face->v[j];

            out = Put(out, v[0] * 256 / (v[2] + 256), v[1] * 256 / (v[2] + 256),
                      face->uv[j][0], face->uv[j][1], tone, kind, face->alpha);
        }
    }
    return out;
}

// Psyz_VideoCanvasPass: one group over the canvas
static void Draw(const PsyzCanvasPass* pass, void* user) {
    static float data[GEM_VERTS * GEM_FLOATS];
    static const float glow[6][2] = {
        {-1, -1}, {1, -1}, {-1, 1}, {-1, 1}, {1, -1}, {1, 1}};
    const Part* part = user;
    const Frame* f = part->f;
    const float dark = f->look.dark;
    float* end = data;
    int glowAt = -1; // first vertex of the glow

    if (part->group) { // the wires, then the faces that look at the eye
        if (f->mine) {
            end = PutWires(end, part);
            end = PutFaces(end, part, true);
        }
    } else { // the back faces, the glow at the light, the rest, the wires
        if (f->mine) {
            end = PutFaces(end, part, false);
        }
        glowAt = (int)(end - data) / GEM_FLOATS;
        for (int i = 0; i < 6; i++) {
            end = Put(end, 20 * glow[i][0], 20 * glow[i][1], glow[i][0],
                      glow[i][1], 1, 6, 1);
        }
        if (f->mine) {
            end = PutFaces(end, part, true);
            end = PutWires(end, part);
        }
    }
    if (end == data) {
        return;
    }
    const State state = Save();
    if (Made()) {
        const int count = (int)(end - data) / GEM_FLOATS;

        BindAtlas();
        glUseProgram(s_Gem);
        glUniform1i(glGetUniformLocation(s_Gem, "uDots"), g_Dithering);
        glUniform2f(s_GemAt.mid, pass->x + part->x, pass->y + part->y);
        glUniform2f(s_GemAt.size, (float)pass->w, (float)pass->h);
        glUniform3f(s_GemAt.amb, 1 - dark + dark * .30f, 1 - dark + dark * .33f,
                    1 - dark + dark * .46f);
        glUniform1f(s_GemAt.beat, f->look.beat);
        glUniform1f(s_GemAt.fade, f->look.fade);
        glUniform2f(s_GemAt.res, pass->sx, pass->sy);
        glUniform2f(s_GemAt.org, (float)pass->ox, (float)pass->oy);
        glBindVertexArray(s_GemVao);
        glBindBuffer(GL_ARRAY_BUFFER, s_Vbo);
        glBufferData(GL_ARRAY_BUFFER, count * GEM_FLOATS * sizeof(float), data,
                     GL_STREAM_DRAW);
        glUniform1i(s_GemAt.mark, 0);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFuncSeparate(GL_ONE, GL_SRC_ALPHA, GL_ZERO, GL_ONE);
        glDrawArrays(GL_TRIANGLES, 0, count);
        // the room's light must not light the crystal again: alpha says so
        glDisable(GL_BLEND);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
        glUniform1i(s_GemAt.mark, 1);
        // the glow's mark first: its partial share (dithering off) must not
        // lie over the full mark of the glass and the coffin
        if (glowAt < 0) {
            glDrawArrays(GL_TRIANGLES, 0, count);
        } else {
            glDrawArrays(GL_TRIANGLES, glowAt, 6);
            glDrawArrays(GL_TRIANGLES, 0, glowAt);
            glDrawArrays(GL_TRIANGLES, glowAt + 6, count - glowAt - 6);
        }
    }
    Restore(&state);
    glActiveTexture(GL_TEXTURE0);
}

// the box of the crystal's polygons, in draw coordinates, for the sharp
// picture; x, y: the middle. Both groups: one picture
static void Box(const Frame* f, int x, int y, short out[4]) {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;

    for (int i = 0; i < f->faces; i++) {
        for (int j = 0; j < 3; j++) {
            const float* v = f->face[i].v[j];
            const float k = 256 / (v[2] + 256);

            x0 = fminf(x0, v[0] * k);
            x1 = fmaxf(x1, v[0] * k);
            y0 = fminf(y0, v[1] * k);
            y1 = fmaxf(y1, v[1] * k);
        }
    }
    out[0] = (short)(x + floorf(x0) - 1);
    out[1] = (short)(y + floorf(y0) - 1);
    out[2] = (short)(x + ceilf(x1) + 1);
    out[3] = (short)(y + ceilf(y1) + 1);
}

static int SaveGp0(const u_long* words, int n, void* user) {
    Part part = {
        .f = &s_Frame[words[0] >> 1 & 1],
        .group = words[0] & 1,
        .x = (s16)words[1],
        .y = (s16)(words[1] >> 16),
    };

    if (g_Sharp3d) {
        short box[4];
        Box(part.f, (int)part.x, (int)part.y, box);
        s_Canvas = Psyz_VideoSharpPass(Draw, &part, box) != 0;
    } else {
        s_Canvas = Psyz_VideoCanvasPass(Draw, &part) != 0;
    }
    return 2;
}

static int FarFirst(const void* a, const void* b) {
    const float d = ((const Face*)b)->z - ((const Face*)a)->z;

    return (d > 0) - (d < 0);
}

static float Lod(float fast) { return 1.3f + (5.5f - 1.3f) * (1 - fast); }

void SaveLight_Add(OT_TYPE* ot, int buf, const SaveLightLook* look) {
    static SavePrim prims[2][2]; // for each frame buffer and group

    if (!Alive()) {
        return;
    }
    // first: its DrawSync can still draw a queued frame
    ReadAtlas();
    Frame* f = &s_Frame[buf];
    f->mine = s_Lamp.mine;
    f->faces = s_Lamp.faces;
    f->wires = s_Lamp.wires;
    memcpy(f->face, s_Lamp.face, f->faces * sizeof(Face));
    memcpy(f->wire, s_Lamp.wire, f->wires * sizeof(Wire));
    qsort(f->face, f->faces, sizeof(Face), FarFirst);
    f->look = *look;
    f->lod = Lod(s_Lamp.fast);
    f->spin = 1 - s_Lamp.fast;
    s_Last = buf;
    s_Queued = true;
    s_QueuedAt = g_Timer;
    s_MidX = 128 + g_cameraOffsetX;
    s_MidY = s_Lamp.y + g_cameraOffsetY;

    Psyz_GpuRegisterCommandHandler(SAVE_GP0, SaveGp0, NULL);
    for (int group = 0; group < 2; group++) {
        SavePrim* p = &prims[buf][group];

        setlen(p, 2);
        p->code[0] = SAVE_GP0 << 24 | buf << 1 | group;
        p->code[1] = (u16)s_MidX | (u32)(u16)s_MidY << 16;
        addPrim(ot + g_unkGraphicsStruct.g_zEntityCenter + (group ? 4 : -4), p);
    }
}

// the faces as the light sees them: uv not swapped
static int GlassData(const Frame* f, float* out) {
    for (int i = 0; i < f->faces; i++) {
        const Face* face = &f->face[i];

        for (int j = 0; j < 3; j++) {
            const float vertex[GLASS_FLOATS] = {
                face->v[j][0],  face->v[j][1],   face->v[j][2],
                face->uv[j][0], face->uv[j][1],  j == 0,
                j == 1,         face->cubeAlpha, face->coffin};

            memcpy(out, vertex, sizeof(vertex));
            out += GLASS_FLOATS;
        }
    }
    return f->faces * 3;
}

unsigned SaveLight_Cube(int buf, float* lod) {
    static float data[FACES * 3 * GLASS_FLOATS];
    static const float white[4] = {1, 1, 1, 1};
    const Frame* f = &s_Frame[buf];
    GLint program = 0, vao = 0, unit = 0;

    *lod = f->lod;
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
    const State state = Save();
    const bool made = Made();
    if (made) {
        const int count = GlassData(f, data);

        // not bound while it is drawn into
        glActiveTexture(GL_TEXTURE0 + UNIT_CUBE);
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
        BindAtlas();
        glUseProgram(s_Glass);
        glUniform1f(s_GlassAt.tint, f->look.glass / .7f);
        glBindVertexArray(s_GlassVao);
        glBindBuffer(GL_ARRAY_BUFFER, s_Vbo);
        glBufferData(GL_ARRAY_BUFFER, count * GLASS_FLOATS * sizeof(float),
                     data, GL_STREAM_DRAW);
        glBindFramebuffer(GL_FRAMEBUFFER, s_Fbo);
        glViewport(0, 0, SIDE, SIDE);
        glDisable(GL_SCISSOR_TEST);
        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFunc(GL_ZERO, GL_SRC_COLOR);
        for (int side = 0; side < 6; side++) {
            glFramebufferTexture2D(
                GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                GL_TEXTURE_CUBE_MAP_POSITIVE_X + side, s_CubeTex, 0);
            glClearBufferfv(GL_COLOR, 0, white);
            glUniform1i(s_GlassAt.side, side);
            glDrawArrays(GL_TRIANGLES, 0, count);
        }
        glEnable(GL_SCISSOR_TEST);
        glActiveTexture(GL_TEXTURE0 + UNIT_CUBE);
        glBindTexture(GL_TEXTURE_CUBE_MAP, s_CubeTex);
        glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    }
    Restore(&state);
    glUseProgram(program);
    glBindVertexArray(vao);
    glActiveTexture(unit);
    return made ? s_CubeTex : 0;
}

// Not at the first save room: the player sees the stall there. The Switch
// driver compiles at the first draw. The caller restores the GL state.
void SaveLight_Warm(void) {
    static const float zero[3 * GLASS_FLOATS];

    if (!Made()) {
        return;
    }
    GLint vbo = 0;
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, s_Vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(zero), zero, GL_STREAM_DRAW);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_Fbo);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_CUBE_MAP_POSITIVE_X, s_CubeTex, 0);
    glViewport(0, 0, 1, 1);
    glUseProgram(s_Gem);
    glBindVertexArray(s_GemVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glUseProgram(s_Glass);
    glBindVertexArray(s_GlassVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glActiveTexture(GL_TEXTURE0);
}

bool SaveLight_Fog(SaveLightFog* out) {
    if (!Alive() || !s_Queued || s_QueuedAt != g_Timer) {
        return false;
    }
    out->x = (float)s_MidX;
    out->y = (float)s_MidY;
    out->cube = s_Gl > 0 ? s_CubeTex : 0;
    out->lod = s_Frame[s_Last].lod;
    out->spin = s_Frame[s_Last].spin;
    out->look = s_Frame[s_Last].look;
    return true;
}
