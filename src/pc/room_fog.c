// SPDX-License-Identifier: AGPL-3.0-or-later
// The side fog of rooms one map cell wide (room_fog.h): when it is on, its
// data and the GP0 command that draws it in the ordering table.
#include <game.h>
#include <SDL3/SDL.h>
#include <psyz/gpu.h>
#include <psyz/video.h>
#include <stdio.h>
#ifdef _WIN32
#include <glad/glad.h>
#else
#include <GLES3/gl3.h>
#endif
#include "castle_view.h"
#include "room_fog.h"
#include "room_fog_glsl.h"
#include "save_room_look.h"

#define FOG_GP0 0x13 // a NOP on the PS1 GPU
#define STRIP_SLOT 2 // of Psyz_VideoSetPicture

enum { PART_STRIPS, PART_FOG };
// texture units; unit 0 is psyz's
enum { UNIT_NOISE = 1, UNIT_BALLS, UNIT_GROUND, UNIT_CLOUD, UNIT_SCENE };
enum { GROUND_W = 16, GROUND_H = 64 * 16 }; // tiles of a room 1 x 64 cells

typedef struct {
    O_TAG;
    u_long code[4]; // FOG_GP0 | part; L, T; the room's cell; frames in it
} FogPrim;

typedef struct {
    int l, t;      // the room's top left corner in draw coordinates
    int left, top; // its map cell
    u32 frames;    // since the room was loaded
} Room;

// of the loaded room
static u8 s_Ground[GROUND_W * GROUND_H];
static int s_Rows;       // tile rows
static bool s_NewGround; // s_Ground is not on the GPU yet
static u32 s_Since;      // g_Timer at the load

static u8 s_Noise[256 * 256 * 4];
static int s_Gl; // 0: not made yet, 1: made, -1: it failed
static GLuint s_Cloud, s_Apply, s_Vao, s_Fbo;
static GLuint s_NoiseTex, s_BallsTex, s_GroundTex, s_CloudTex;
static int s_CloudW, s_CloudH;
static struct {
    GLint time, cam, lr, room, puff, mask, shift, rows;
} s_CloudAt;
static struct {
    GLint time, res, cam, lr, size;
} s_ApplyAt;

// bound to its unit
static GLuint Texture(int unit, GLint filter, GLint wrap) {
    GLuint tex = 0;

    glActiveTexture(GL_TEXTURE0 + unit);
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    return tex;
}

static void Sampler(GLuint program, const char* name, int unit) {
    glUniform1i(glGetUniformLocation(program, name), unit);
}

static bool Setup(void) {
    static const char vertex[] =
        "void main(){gl_Position="
        "vec4(vec2(gl_VertexID&1,gl_VertexID>>1)*4.-1.,0,1);}";
    static u8 balls[256 * 64];

    s_Cloud = CastleView_Program(vertex, FOG_CLOUD_GLSL);
    s_Apply = CastleView_Program(vertex, FOG_APPLY_GLSL);
    if (!s_Cloud || !s_Apply) {
        return false;
    }
    glUseProgram(s_Cloud);
    Sampler(s_Cloud, "uNoise", UNIT_NOISE);
    Sampler(s_Cloud, "uBalls", UNIT_BALLS);
    Sampler(s_Cloud, "uGround", UNIT_GROUND);
    s_CloudAt.time = glGetUniformLocation(s_Cloud, "uTime");
    s_CloudAt.cam = glGetUniformLocation(s_Cloud, "uCam");
    s_CloudAt.lr = glGetUniformLocation(s_Cloud, "uLR");
    s_CloudAt.room = glGetUniformLocation(s_Cloud, "uRoom");
    s_CloudAt.puff = glGetUniformLocation(s_Cloud, "uPuff");
    s_CloudAt.mask = glGetUniformLocation(s_Cloud, "uMask");
    s_CloudAt.shift = glGetUniformLocation(s_Cloud, "uShift");
    s_CloudAt.rows = glGetUniformLocation(s_Cloud, "uRows");
    glUseProgram(s_Apply);
    Sampler(s_Apply, "uNoise", UNIT_NOISE);
    Sampler(s_Apply, "uCloud", UNIT_CLOUD);
    Sampler(s_Apply, "uScene", UNIT_SCENE);
    s_ApplyAt.time = glGetUniformLocation(s_Apply, "uTime");
    s_ApplyAt.res = glGetUniformLocation(s_Apply, "uRes");
    s_ApplyAt.cam = glGetUniformLocation(s_Apply, "uCam");
    s_ApplyAt.lr = glGetUniformLocation(s_Apply, "uLR");
    s_ApplyAt.size = glGetUniformLocation(s_Apply, "uSize");

    RoomFog_Noise(s_Noise);
    s_NoiseTex = Texture(UNIT_NOISE, GL_LINEAR, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, 256, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, s_Noise);
    RoomFog_Balls(balls);
    s_BallsTex = Texture(UNIT_BALLS, GL_NEAREST, GL_CLAMP_TO_EDGE);
    glTexImage2D(
        GL_TEXTURE_2D, 0, GL_R8, 256, 64, 0, GL_RED, GL_UNSIGNED_BYTE, balls);
    s_GroundTex = Texture(UNIT_GROUND, GL_NEAREST, GL_CLAMP_TO_EDGE);
    s_CloudTex = Texture(UNIT_CLOUD, GL_NEAREST, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &s_Fbo);
    glGenVertexArrays(1, &s_Vao); // the triangle needs no buffer
    return true;
}

static bool Made(void) {
    if (!s_Gl) {
        s_Gl = Setup() ? 1 : -1;
        if (s_Gl < 0) {
            fprintf(stderr, "[room fog] the shaders do not build\n");
        }
    }
    return s_Gl > 0;
}

// Not at the first fog room: the player sees the stall there. A pass of one
// pixel with each program: the Switch driver compiles at the first draw. The
// caller restores the GL state, so only the draw framebuffer is bound here.
void RoomFog_Warm(void) {
    if (!RoomFog_Wanted() || !Made()) {
        return;
    }
    glActiveTexture(GL_TEXTURE0 + UNIT_CLOUD);
    glBindTexture(GL_TEXTURE_2D, s_CloudTex);
    glTexImage2D( // s_CloudW stays 0: SizeCloud() makes the real size
        GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, s_Fbo);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, s_CloudTex, 0);
    glViewport(0, 0, 1, 1);
    glBindVertexArray(s_Vao);
    glUseProgram(s_Cloud);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    // uCloud must not be the picture that the pass draws into
    glBindTexture(GL_TEXTURE_2D, s_NoiseTex);
    glUseProgram(s_Apply);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glActiveTexture(GL_TEXTURE0);
}

// the cloud texture at the canvas size
static bool SizeCloud(int w, int h) {
    if (w == s_CloudW && h == s_CloudH) {
        return true;
    }
    glActiveTexture(GL_TEXTURE0 + UNIT_CLOUD);
    glBindTexture(GL_TEXTURE_2D, s_CloudTex);
    glTexImage2D(
        GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glBindFramebuffer(GL_FRAMEBUFFER, s_Fbo);
    glFramebufferTexture2D(
        GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_CloudTex, 0);
    s_CloudW = w;
    s_CloudH = h;
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

static void Bind(int unit, GLuint tex) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, tex);
}

// Psyz_VideoCanvasPass: the cloud at the game's size, then over the canvas
static void Draw(const PsyzCanvasPass* pass, void* user) {
    static float puffs[FOG_PUFFS][4];
    static uint32_t mask[FOG_BANDS][4];
    const Room* room = user;
    const float time = 100 + 1.9f * room->frames / 60;
    const float x = (float)(pass->x + room->l);
    const float y = (float)(pass->y + room->t);
    const float camX = room->left * 256 - x, camY = room->top * 256 - y;
    const int res = pass->res;
    // A big display can show more rows than a room of one screen has: there
    // the picture stays black.
    const int y0 = MAX(pass->clip[1], (int)y);
    const int y1 = MIN(pass->clip[1] + pass->clip[3], (int)y + s_Rows * 16);
    const int clip[4] = {pass->clip[0], y0, pass->clip[2], y1 - y0};

    if (Made() && !SizeCloud(pass->w, pass->h)) {
        s_Gl = -1;
        fprintf(stderr, "[room fog] no framebuffer %dx%d\n", pass->w, pass->h);
    }
    if (s_Gl < 0 || y0 >= y1) {
        return;
    }
    Bind(UNIT_NOISE, s_NoiseTex);
    Bind(UNIT_BALLS, s_BallsTex);
    Bind(UNIT_GROUND, s_GroundTex);
    Bind(UNIT_CLOUD, s_CloudTex);
    Bind(UNIT_SCENE, pass->scene);
    if (s_NewGround) {
        s_NewGround = false;
        glActiveTexture(GL_TEXTURE0 + UNIT_GROUND);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, GROUND_W, s_Rows, 0, GL_RED,
                     GL_UNSIGNED_BYTE, s_Ground);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    }
    RoomFog_Puffs(s_Noise, time, x, x + 256, camY, pass->h, puffs);
    const int shift = RoomFog_Masks(puffs, pass->h, mask);
    glBindVertexArray(s_Vao);

    glBindFramebuffer(GL_FRAMEBUFFER, s_Fbo);
    glViewport(0, 0, pass->w, pass->h);
    glScissor(clip[0], clip[1], clip[2], clip[3]);
    glUseProgram(s_Cloud);
    glUniform1f(s_CloudAt.time, time);
    glUniform2f(s_CloudAt.cam, camX, camY);
    glUniform2f(s_CloudAt.lr, x, x + 256);
    glUniform2f(s_CloudAt.room, x, y);
    glUniform4fv(s_CloudAt.puff, FOG_PUFFS, puffs[0]);
    glUniform4uiv(s_CloudAt.mask, FOG_BANDS, mask[0]);
    glUniform1i(s_CloudAt.shift, shift);
    glUniform1i(s_CloudAt.rows, s_Rows);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindFramebuffer(GL_FRAMEBUFFER, pass->target);
    glViewport(0, 0, pass->w * res, pass->h * res);
    glScissor(clip[0] * res, clip[1] * res, clip[2] * res, clip[3] * res);
    glUseProgram(s_Apply);
    glUniform1f(s_ApplyAt.time, time);
    glUniform1f(s_ApplyAt.res, (float)res);
    glUniform2f(s_ApplyAt.cam, camX, camY);
    glUniform2f(s_ApplyAt.lr, x, x + 256);
    glUniform2f(s_ApplyAt.size, (float)pass->w, (float)pass->h);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

// The room's corridor goes on beside it: the left half of the picture touches
// its left side, the right half its right side.
static void DrawStrips(int l, int t) {
    const int h = s_Rows * 16;

    for (int side = 0; side < 2; side++) {
        const int x = l + (side ? 256 : -FOG_STRIP);
        const short rect[4] = {x, t, x + FOG_STRIP, t + h};
        const float map[4] = {side ? -FOG_STRIP : 0, 0, 2 * FOG_STRIP, h};

        Psyz_VideoDrawPicture(STRIP_SLOT, rect, map);
    }
}

static int FogGp0(const u_long* words, int n, void* user) {
    Room room = {
        .l = (s16)words[1],
        .t = (s16)(words[1] >> 16),
        .left = words[2] & 0xFF,
        .top = words[2] >> 8 & 0xFF,
        .frames = words[3],
    };

    if ((words[0] & 1) == PART_STRIPS) {
        DrawStrips(room.l, room.t);
    } else {
        Psyz_VideoCanvasPass(Draw, &room);
    }
    return 4;
}

static void Add(void* ot, int part) {
    static FogPrim prims[2][2]; // one for each frame buffer
    FogPrim* p = &prims[g_CurrentBuffer == &g_GpuBuffers[1]][part];

    // a replay or a restart sets g_Timer back
    if ((s32)(g_Timer - s_Since) < 0) {
        s_Since = g_Timer;
    }
    Psyz_GpuRegisterCommandHandler(FOG_GP0, FogGp0, NULL);
    setlen(p, 4);
    p->code[0] = FOG_GP0 << 24 | part;
    p->code[1] = (u16)(g_cameraOffsetX - g_Tilemap.scrollX.i.hi) |
                 (u32)(u16)(g_cameraOffsetY - g_Tilemap.scrollY.i.hi) << 16;
    p->code[2] = (g_Tilemap.left & 0xFF) | (g_Tilemap.top & 0xFF) << 8;
    p->code[3] = g_Timer - s_Since;
    addPrim((OT_TYPE*)ot, p);
}

void RoomFog_AddStrips(void* ot) { Add(ot, PART_STRIPS); }

void RoomFog_Add(void* ot) { Add(ot, PART_FOG); }

// The picture and the ground of this room are loaded. All at once, so the look
// does not change inside a room.
static bool Ready(void) {
    static u32 loaded, failed; // keys; 0: none
    static u8 solid[GROUND_W * GROUND_H];
    const int castle = g_StageId & STAGE_INVERTEDCASTLE_FLAG ? 1 : 0;
    const int left = g_Tilemap.left & 63, top = g_Tilemap.top & 63;
    const int rows = g_Tilemap.vSize * 16;
    // not the stage: a loading room is in two, and its fog must not jump. The
    // height: NO3 and NP3 have rooms of two heights at one cell
    const u32 key =
        1u << 31 | g_Tilemap.vSize << 13 | castle << 12 | left << 6 | top;
    char name[32];
    SDL_Surface* s;
    bool ok;

    if (key == loaded) {
        return true;
    }
    if (key == failed) {
        return false;
    }
    loaded = 0; // a failed load can leave the slot half new
    snprintf(name, sizeof(name), "fog_%d_%d_%d", castle, left, top);
    s = CastleView_Picture(name);
    // it first draws the queued frame, which still needs the old room
    // The NO3 shaft is the upper half of the NP3 one: its picture is taller.
    ok = s && rows <= GROUND_H && s->w == 2 * FOG_STRIP && s->h >= rows * 16 &&
         Psyz_VideoSetPicture(STRIP_SLOT, s->pixels, s->w, rows * 16);
    SDL_DestroySurface(s);
    if (!ok) {
        failed = key;
        fprintf(stderr, "[room fog] picture %s not loaded\n", name);
        return false;
    }
    for (int i = 0; i < GROUND_W * rows; i++) {
        solid[i] = g_Tilemap.tileDef->collision[g_Tilemap.fg[i]] != 0;
    }
    RoomFog_Ground(solid, GROUND_W, rows, s_Ground);
    s_Rows = rows;
    s_NewGround = true;
    s_Since = g_Timer;
    loaded = key;
    return true;
}

bool RoomFog_Wanted(void) { return g_RoomFog && g_WideX > 0; }

// It stays on behind the map, the pause and the dialogues. ST0 shifts the draw
// offset; a save room keeps its own look. Without the shaders: the old sides.
bool RoomFog_On(void) {
    return RoomFog_Wanted() && s_Gl >= 0 && g_Tilemap.hSize == 1 &&
           g_Tilemap.tileDef && g_Tilemap.fg && g_StageId != STAGE_ST0 &&
           !SaveLook_On() && Ready();
}
