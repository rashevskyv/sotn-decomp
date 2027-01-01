// SPDX-License-Identifier: AGPL-3.0-or-later
// The side fog of rooms one map cell wide and the fog out of the doors of
// wider rooms (room_fog.h): when they are on, their data and the GP0 command
// that draws them in the ordering table.
#include <game.h>
#include <SDL3/SDL.h>
#include <psyz/gpu.h>
#include <psyz/video.h>
#include <math.h>
#include <stdio.h>
#ifdef _WIN32
#include <glad/glad.h>
#else
#include <GLES3/gl3.h>
#endif
#include "castle_view.h"
#include "room_fog.h"
#include "room_fog_doors.h"
#include "room_fog_glsl.h"
#include "room_light.h"
#include "save_light.h"

extern int g_Dithering; // sotn.ini, ini_keys.c

#define FOG_GP0 0x13 // a NOP on the PS1 GPU
#define STRIP_SLOT 2 // of Psyz_VideoSetPicture

enum { PART_STRIPS, PART_FOG, PART_DOORS };
// texture units; unit 0 is psyz's
enum {
    UNIT_NOISE = 1,
    UNIT_BALLS,
    UNIT_GROUND,
    UNIT_CLOUD,
    UNIT_SCENE,
    UNIT_TILES,
    UNIT_ATLAS,
    UNIT_GLASS, // the cube map of the save room's crystal
};
enum { GROUND_W = 16, GROUND_H = 64 * 16 }; // tiles of a room 1 x 64 cells
// a wide room has at most 6 doors (the table) and, with a door, 64 cells
enum { DOORS_MAX = 8, DOOR_CELLS = 128 };

typedef struct {
    O_TAG;
    u_long code[4]; // FOG_GP0 | part; L, T; the room's cell; frames in it
} FogPrim;

// the crystal's light and Alucard, for the fog of one frame buffer
typedef struct {
    SaveLightFog light;
    float trail[HERO_TRAIL][4]; // uTrail
    float hero[3];              // uHero
} Lamp;

typedef struct {
    int l, t;         // the room's top left corner in draw coordinates
    int left, top;    // its map cell
    u32 frames;       // since the room was loaded
    const Lamp* lamp; // NULL: no crystal
    const float* red; // s_Red of this frame buffer
    const float* door; // s_SideDoor of it
} Room;

// of the loaded room
static u8 s_Ground[GROUND_W * GROUND_H];
static int s_Rows;       // tile rows
static bool s_NewGround; // s_Ground is not on the GPU yet
static u32 s_Since;      // g_Timer at the load

// the doors of the loaded wide room
static FogPath s_Doors[DOORS_MAX];
// room px of the doorway's floor if a save room is behind it, else 0
static int s_DoorSave[DOORS_MAX];
static const FogDoor* s_DoorOf[DOORS_MAX];
static float s_Open[DOORS_MAX]; // 1: the way is open, 0: a door shuts it
static int s_DoorCount;
static u8 s_Tiles[DOOR_CELLS * 256]; // its collision values, a byte per tile
static int s_DoorW, s_DoorH;         // its size in tiles
static int s_DoorCell;               // its map cell: left | top << 8
static bool s_NewTiles;              // s_Tiles is not on the GPU yet
static u32 s_DoorSince;              // g_Timer at the load
// the doors in view, for one canvas pass
static struct {
    const FogPath* path;
    int seed;
    int box[4]; // x0, y0, x1, y1 in draw coordinates
    int save;   // s_DoorSave
    float open; // s_Open
    float puff[DOOR_PUFFS][4], shape[DOOR_PUFFS][4];
} s_View[DOORS_MAX];
static int s_Views;
static FogHero s_Hero;  // Alucard in the fog of the doors and of a save room
static u32 s_HeroFrame; // g_GameTimer of his last step
static Lamp s_Lamps[2]; // one for each frame buffer
// of a 1-cell room, for each frame buffer: the floor, room px, of the doorway
// at its left and right that has a save room behind it, 0: none
static float s_Red[2][2];
// the same for its red doors: StepSideDoors
static float s_SideDoor[2][4];

static u8 s_Noise[256 * 256 * 4];
static int s_Gl;          // 0: not made yet, 1: made, -1: it failed
static GLuint s_Cloud[2]; // 1: lit by the crystal (LAMP)
static GLuint s_Apply, s_Door, s_DoorApply, s_Vao, s_Fbo;
static GLuint s_NoiseTex, s_BallsTex, s_GroundTex, s_CloudTex;
static GLuint s_TilesTex, s_AtlasTex;
static int s_CloudW, s_CloudH;
static struct {
    GLint time, cam, puff, shape, floor, seed, edge, in, stir, hero, glow;
    GLint open, lights, light, lightCol;
} s_DoorAt;
static GLint s_DoorApplyRes;
static struct {
    GLint time, cam, lr, room, puff, mask, shift, rows;
    GLint lamp, col, soft, dark, trail, hero, spin; // of the lit one
    GLint red, door, lights, light, lightCol;
} s_CloudAt[2];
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

// the shapes of the collision values, made once
static const u8* Atlas(void) {
    static u8 atlas[256 * 256];
    static bool made;

    if (!made) {
        made = true;
        RoomFog_SolidAtlas(atlas);
    }
    return atlas;
}

static bool Setup(void) {
    static const char vertex[] =
        "void main(){gl_Position="
        "vec4(vec2(gl_VertexID&1,gl_VertexID>>1)*4.-1.,0,1);}";
    static u8 balls[256 * 64];
    static char lit[sizeof(FOG_CLOUD_GLSL) + 16];

    snprintf(lit, sizeof(lit), "#define LAMP\n%s", FOG_CLOUD_GLSL);
    s_Cloud[0] = CastleView_Program(vertex, FOG_CLOUD_GLSL);
    s_Cloud[1] = CastleView_Program(vertex, lit);
    s_Apply = CastleView_Program(vertex, FOG_APPLY_GLSL);
    s_Door = CastleView_Program(vertex, FOG_DOOR_GLSL);
    s_DoorApply = CastleView_Program(vertex, FOG_DOOR_APPLY_GLSL);
    if (!s_Cloud[0] || !s_Cloud[1] || !s_Apply || !s_Door || !s_DoorApply) {
        return false;
    }
    glUseProgram(s_Door);
    Sampler(s_Door, "uNoise", UNIT_NOISE);
    Sampler(s_Door, "uBalls", UNIT_BALLS);
    Sampler(s_Door, "uTiles", UNIT_TILES);
    Sampler(s_Door, "uAtlas", UNIT_ATLAS);
    s_DoorAt.time = glGetUniformLocation(s_Door, "uTime");
    s_DoorAt.cam = glGetUniformLocation(s_Door, "uCam");
    s_DoorAt.puff = glGetUniformLocation(s_Door, "uPuff");
    s_DoorAt.shape = glGetUniformLocation(s_Door, "uShape");
    s_DoorAt.floor = glGetUniformLocation(s_Door, "uFloor");
    s_DoorAt.seed = glGetUniformLocation(s_Door, "uSeed");
    s_DoorAt.edge = glGetUniformLocation(s_Door, "uEdge");
    s_DoorAt.in = glGetUniformLocation(s_Door, "uIn");
    s_DoorAt.stir = glGetUniformLocation(s_Door, "uStir");
    s_DoorAt.hero = glGetUniformLocation(s_Door, "uHero");
    s_DoorAt.glow = glGetUniformLocation(s_Door, "uGlow");
    s_DoorAt.open = glGetUniformLocation(s_Door, "uOpen");
    s_DoorAt.lights = glGetUniformLocation(s_Door, "uLights");
    s_DoorAt.light = glGetUniformLocation(s_Door, "uLight");
    s_DoorAt.lightCol = glGetUniformLocation(s_Door, "uLightCol");
    glUseProgram(s_DoorApply);
    Sampler(s_DoorApply, "uCloud", UNIT_CLOUD);
    Sampler(s_DoorApply, "uScene", UNIT_SCENE);
    s_DoorApplyRes = glGetUniformLocation(s_DoorApply, "uRes");
    for (int i = 0; i < 2; i++) { // the plain one has no lamp uniforms: -1
        const GLuint p = s_Cloud[i];

        glUseProgram(p);
        Sampler(p, "uNoise", UNIT_NOISE);
        Sampler(p, "uBalls", UNIT_BALLS);
        Sampler(p, "uGround", UNIT_GROUND);
        Sampler(p, "uGlass", UNIT_GLASS);
        s_CloudAt[i].time = glGetUniformLocation(p, "uTime");
        s_CloudAt[i].cam = glGetUniformLocation(p, "uCam");
        s_CloudAt[i].lr = glGetUniformLocation(p, "uLR");
        s_CloudAt[i].room = glGetUniformLocation(p, "uRoom");
        s_CloudAt[i].puff = glGetUniformLocation(p, "uPuff");
        s_CloudAt[i].mask = glGetUniformLocation(p, "uMask");
        s_CloudAt[i].shift = glGetUniformLocation(p, "uShift");
        s_CloudAt[i].rows = glGetUniformLocation(p, "uRows");
        s_CloudAt[i].lamp = glGetUniformLocation(p, "uLamp");
        s_CloudAt[i].col = glGetUniformLocation(p, "uLampCol");
        s_CloudAt[i].soft = glGetUniformLocation(p, "uSoftGlass");
        s_CloudAt[i].dark = glGetUniformLocation(p, "uDark");
        s_CloudAt[i].trail = glGetUniformLocation(p, "uTrail");
        s_CloudAt[i].hero = glGetUniformLocation(p, "uHero");
        s_CloudAt[i].spin = glGetUniformLocation(p, "uSpin");
        s_CloudAt[i].red = glGetUniformLocation(p, "uRed");
        s_CloudAt[i].door = glGetUniformLocation(p, "uDoor");
        s_CloudAt[i].lights = glGetUniformLocation(p, "uLights");
        s_CloudAt[i].light = glGetUniformLocation(p, "uLight");
        s_CloudAt[i].lightCol = glGetUniformLocation(p, "uLightCol");
    }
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
    s_TilesTex = Texture(UNIT_TILES, GL_NEAREST, GL_CLAMP_TO_EDGE);
    s_AtlasTex = Texture(UNIT_ATLAS, GL_NEAREST, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, 256, 256, 0, GL_RED, GL_UNSIGNED_BYTE,
                 Atlas());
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
    for (int i = 0; i < 2; i++) {
        glUseProgram(s_Cloud[i]);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    // uCloud must not be the picture that the pass draws into
    glBindTexture(GL_TEXTURE_2D, s_NoiseTex);
    glUseProgram(s_Apply);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glUseProgram(s_Door);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glUseProgram(s_DoorApply);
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

// The light of a save room behind a door, now: a far fire. Slow sines of
// unrelated periods, each a whole number of turns in 65536 frames, so no jump
// where the timer wraps; the green drifts it between red and orange
static void SaveGlow(float* flicker, float* green) {
    const float t = (float)(g_GameTimer & 0xFFFF) * (6.2831853f / 65536);

    *flicker = 1 + .16f * sinf(t * 263) + .1f * sinf(t * 617) +
               .06f * sinf(t * 1409);
    *green = .25f + .09f * sinf(t * 97);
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
    const Lamp* lamp = room->lamp;
    const int lit = lamp != NULL;

    if (lit) { // before the others: the active unit ends as without it
        glActiveTexture(GL_TEXTURE0 + UNIT_GLASS);
        glBindTexture(GL_TEXTURE_CUBE_MAP, lamp->light.cube);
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
    glUseProgram(s_Cloud[lit]);
    glUniform1f(s_CloudAt[lit].time, time);
    glUniform2f(s_CloudAt[lit].cam, camX, camY);
    glUniform2f(s_CloudAt[lit].lr, x, x + 256);
    glUniform2f(s_CloudAt[lit].room, x, y);
    glUniform4fv(s_CloudAt[lit].puff, FOG_PUFFS, puffs[0]);
    glUniform4uiv(s_CloudAt[lit].mask, FOG_BANDS, mask[0]);
    glUniform1i(s_CloudAt[lit].shift, shift);
    glUniform1i(s_CloudAt[lit].rows, s_Rows);
    float flicker, green;
    SaveGlow(&flicker, &green);
    glUniform4f(
        s_CloudAt[lit].red, room->red[0], room->red[1], flicker, green);
    glUniform4fv(s_CloudAt[lit].door, 1, room->door);
    if (!lit) {
        float light[6][4], col[6][3];
        // from the middle of the picture: the room can be screens tall
        const int lights =
            RoomLight_Near(128, pass->h / 2.f - y, 256, light, col, 6);
        glUniform1i(s_CloudAt[lit].lights, lights);
        glUniform4fv(s_CloudAt[lit].light, lights, light[0]);
        glUniform3fv(s_CloudAt[lit].lightCol, lights, col[0]);
    } else {
        const SaveLightFog* l = &lamp->light;
        const float gain = l->look.k * l->look.fade * l->look.power;

        // from draw coordinates to room px
        glUniform3f(s_CloudAt[lit].lamp, l->x - room->l, l->y - room->t,
                    l->look.radius);
        glUniform3f(s_CloudAt[lit].col, l->look.col[0] * gain,
                    l->look.col[1] * gain, l->look.col[2] * gain);
        glUniform1f(s_CloudAt[lit].soft, l->lod);
        glUniform1f(s_CloudAt[lit].dark, l->look.dark);
        glUniform1f(s_CloudAt[lit].spin, l->spin);
        glUniform4fv(s_CloudAt[lit].trail, HERO_TRAIL, lamp->trail[0]);
        glUniform3fv(s_CloudAt[lit].hero, 1, lamp->hero);
    }
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (lit) { // save_light.c draws into the cube again
        glActiveTexture(GL_TEXTURE0 + UNIT_GLASS);
        glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
        glActiveTexture(GL_TEXTURE0 + UNIT_SCENE);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, pass->target);
    glViewport(0, 0, pass->w * res, pass->h * res);
    glScissor(clip[0] * res, clip[1] * res, clip[2] * res, clip[3] * res);
    glUseProgram(s_Apply);
    glUniform1i(glGetUniformLocation(s_Apply, "uDots"), g_Dithering);
    glUniform1f(s_ApplyAt.time, time);
    glUniform1f(s_ApplyAt.res, (float)res);
    glUniform2f(s_ApplyAt.cam, camX, camY);
    glUniform2f(s_ApplyAt.lr, x, x + 256);
    glUniform2f(s_ApplyAt.size, (float)pass->w, (float)pass->h);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

// Psyz_VideoCanvasPass: the fog of the doors in view into the cloud at the
// game's size, then once over the canvas
static void DrawDoors(const PsyzCanvasPass* pass, void* user) {
    static const float zero[4];
    const Room* room = user;
    const int x = pass->x + room->l, y = pass->y + room->t; // the room there
    const int res = pass->res;
    int all[4] = {pass->w, pass->h, 0, 0}; // around the boxes: x0, y0, x1, y1

    for (int i = 0; i < s_Views; i++) {
        int* b = s_View[i].box;

        // from draw coordinates to the canvas, inside its clip
        b[0] = MAX(b[0] + pass->x, pass->clip[0]);
        b[1] = MAX(b[1] + pass->y, pass->clip[1]);
        b[2] = MIN(b[2] + pass->x, pass->clip[0] + pass->clip[2]);
        b[3] = MIN(b[3] + pass->y, pass->clip[1] + pass->clip[3]);
        if (b[0] < b[2] && b[1] < b[3]) {
            all[0] = MIN(all[0], b[0]);
            all[1] = MIN(all[1], b[1]);
            all[2] = MAX(all[2], b[2]);
            all[3] = MAX(all[3], b[3]);
        }
    }
    if (all[0] >= all[2]) {
        return;
    }
    if (Made() && !SizeCloud(pass->w, pass->h)) {
        s_Gl = -1;
        fprintf(stderr, "[room fog] no framebuffer %dx%d\n", pass->w, pass->h);
    }
    if (s_Gl < 0) {
        return;
    }
    Bind(UNIT_NOISE, s_NoiseTex);
    Bind(UNIT_BALLS, s_BallsTex);
    Bind(UNIT_CLOUD, s_CloudTex);
    Bind(UNIT_SCENE, pass->scene);
    Bind(UNIT_ATLAS, s_AtlasTex);
    Bind(UNIT_TILES, s_TilesTex);
    if (s_NewTiles) {
        s_NewTiles = false;
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, s_DoorW, s_DoorH, 0, GL_RED,
                     GL_UNSIGNED_BYTE, s_Tiles);
    }
    glBindVertexArray(s_Vao);

    glBindFramebuffer(GL_FRAMEBUFFER, s_Fbo);
    glViewport(0, 0, pass->w, pass->h);
    glScissor(all[0], all[1], all[2] - all[0], all[3] - all[1]);
    glClearBufferfv(GL_COLOR, 0, zero);
    glUseProgram(s_Door);
    glUniform1i(glGetUniformLocation(s_Door, "uDots"), g_Dithering);
    glUniform1f(s_DoorAt.time, (float)RoomFog_DoorTime(room->frames));
    glUniform2f(s_DoorAt.cam, (float)-x, (float)-y);
    glUniform3f(s_DoorAt.hero, (float)s_Hero.x, (float)s_Hero.y,
                (float)fmin(.7, .5 * HERO_FORCE / 60));
    // psyz leaves ONE, ONE_MINUS_SRC_ALPHA: two doors lie over each other
    glEnable(GL_BLEND);
    for (int i = 0; i < s_Views; i++) {
        const int* b = s_View[i].box;
        const FogPath* path = s_View[i].path;

        if (b[0] >= b[2] || b[1] >= b[3]) {
            continue;
        }
        glScissor(b[0], b[1], b[2] - b[0], b[3] - b[1]);
        glUniform4fv(s_DoorAt.puff, DOOR_PUFFS, s_View[i].puff[0]);
        glUniform4fv(s_DoorAt.shape, DOOR_PUFFS, s_View[i].shape[0]);
        glUniform2fv(s_DoorAt.floor, DOOR_COLS, path->floors[0]);
        float stir[DOOR_COLS][3];
        RoomFog_Stir(&s_Hero, path, stir);
        glUniform3fv(s_DoorAt.stir, DOOR_COLS, stir[0]);
        // no two rooms look alike
        glUniform1f(
            s_DoorAt.seed,
            (float)(s_View[i].seed + (room->left * 7 + room->top) % 31));
        glUniform1f(s_DoorAt.edge, (float)path->edge);
        glUniform1f(s_DoorAt.open, s_View[i].open);
        float light[6][4], col[6][3];
        const int lights = RoomLight_Near(
            (float)path->edge, path->floors[0][0] - 32, 96, light, col, 6);
        glUniform1i(s_DoorAt.lights, lights);
        glUniform4fv(s_DoorAt.light, lights, light[0]);
        glUniform3fv(s_DoorAt.lightCol, lights, col[0]);
        glUniform1f(s_DoorAt.in, (float)path->inw);
        if (s_View[i].save) {
            float flicker, green;
            SaveGlow(&flicker, &green);
            glUniform3f(s_DoorAt.glow, flicker, green, (float)s_View[i].save);
        } else {
            glUniform3f(s_DoorAt.glow, 0, 0, 0);
        }
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glDisable(GL_BLEND);

    glBindFramebuffer(GL_FRAMEBUFFER, pass->target);
    glViewport(0, 0, pass->w * res, pass->h * res);
    glScissor(all[0] * res, all[1] * res, (all[2] - all[0]) * res,
              (all[3] - all[1]) * res);
    glUseProgram(s_DoorApply);
    glUniform1i(s_DoorApplyRes, res);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

// The puffs of the doors near the view. No door in view: no canvas pass, it
// copies the canvas.
static void DoorFog(Room* room) {
    const double time = RoomFog_DoorTime(room->frames);
    // the view in room px; no puff is farther than DOOR_REACH from its path
    const int vx = -room->l - g_WideX - DOOR_REACH;
    const int vy = -room->t - 16 - DOOR_REACH;
    const int vw = 256 + 2 * (g_WideX + DOOR_REACH);
    const int vh = 256 + 2 * DOOR_REACH;

    s_Views = 0;
    for (int i = 0; i < s_DoorCount; i++) {
        const FogPath* path = &s_Doors[i];
        int* b = s_View[s_Views].box;

        if (path->x1 < vx || path->x0 > vx + vw || path->y1 < vy ||
            path->y0 > vy + vh) {
            continue;
        }
        RoomFog_DoorPuffs(path, i + 1, time, &s_Hero, s_View[s_Views].puff,
                          s_View[s_Views].shape, b);
        // inside the room, then in draw coordinates
        b[0] = MAX(b[0], 0) + room->l;
        b[1] = MAX(b[1], 0) + room->t;
        b[2] = MIN(b[2], s_DoorW * 16) + room->l;
        b[3] = MIN(b[3], s_DoorH * 16) + room->t;
        if (b[0] >= b[2] || b[1] >= b[3] || b[2] <= -g_WideX ||
            b[0] >= 256 + g_WideX || b[3] <= -16 || b[1] >= 256) {
            continue;
        }
        s_View[s_Views].path = path;
        s_View[s_Views].save = s_DoorSave[i];
        s_View[s_Views].open = s_Open[i];
        s_View[s_Views].seed = i + 1;
        s_Views++;
    }
    if (s_Views) {
        Psyz_VideoCanvasPass(DrawDoors, room);
    }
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
        .lamp = words[0] & 8 ? &s_Lamps[words[0] >> 2 & 1] : NULL,
        .red = s_Red[words[0] >> 2 & 1],
        .door = s_SideDoor[words[0] >> 2 & 1],
    };

    switch (words[0] & 3) {
    case PART_STRIPS:
        DrawStrips(room.l, room.t);
        break;
    case PART_FOG:
        Psyz_VideoCanvasPass(Draw, &room);
        break;
    default:
        // not the queued frame of a room that is gone
        if ((int)(words[2] & 0xFFFF) == s_DoorCell) {
            DoorFog(&room);
        }
    }
    return 4;
}

// Once a game frame, so he rests in the pause. His feet are 25 px under his
// position (g_SensorsFloor).
static void StepHero(void) {
    if (s_Hero.on && g_GameTimer == s_HeroFrame) {
        return;
    }
    // away for a while (a hidden room, another one): start anew
    if (g_GameTimer - s_HeroFrame > 4) {
        s_Hero = (FogHero){0};
    }
    s_HeroFrame = g_GameTimer;
    RoomFog_HeroStep(&s_Hero, PLAYER.posX.i.hi + g_Tilemap.scrollX.i.hi,
                     PLAYER.posY.i.hi + 25 + g_Tilemap.scrollY.i.hi,
                     g_Player.vram_flag & TOUCHING_GROUND);
}

// The crystal and Alucard of this frame, kept until the GL half runs. False:
// no lamp, or no picture of its glass yet.
static bool LampFrame(Lamp* lamp) {
    if (!SaveLight_Fog(&lamp->light)) {
        return false;
    }
    StepHero();
    memset(lamp->trail, 0, sizeof(lamp->trail));
    for (int i = 0; i < s_Hero.n; i++) {
        const double a = RoomFog_Age(s_Hero.clock - s_Hero.trail[i].t);

        lamp->trail[i][0] = (float)s_Hero.trail[i].x;
        lamp->trail[i][1] = (float)s_Hero.trail[i].y;
        lamp->trail[i][2] =
            (float)(a * RoomFog_Clamp(s_Hero.trail[i].dir, -1.5, 1.5));
        lamp->trail[i][3] = (float)(a * fmin(1.5, s_Hero.trail[i].v));
    }
    lamp->hero[0] = (float)s_Hero.x;
    lamp->hero[1] = (float)s_Hero.y;
    lamp->hero[2] = (float)RoomFog_Clamp(s_Hero.sx, -2, 2);
    return lamp->light.cube != 0;
}

// The red door (entity 5 in every stage) at the left (side 0) or right of this
// 1-cell room, in its screen row `row` (-1: any). NULL: none
static const Entity* SideDoor(int side, int row) {
    for (int k = STAGE_ENTITY_START; k < TOTAL_ENTITY_COUNT; k++) {
        const Entity* e = &g_Entities[k];
        const int ex = e->posX.i.hi + g_Tilemap.scrollX.i.hi;
        const int ey = e->posY.i.hi + g_Tilemap.scrollY.i.hi;

        if (e->entityId == 5 && e->step && abs(ex - side * 256) < 32 &&
            (row < 0 || ey >> 8 == row)) {
            return e;
        }
    }
    return NULL;
}

// The floor, room px, of the way out at the left (side 0) or right of this
// 1-cell room if a save room is behind it, else 0. The way: an open run of 4
// tiles in the edge column, or the red door (entity 5 in every stage) that
// shuts it
static float SaveSide(int side) {
    const int castle = g_StageId & STAGE_INVERTEDCASTLE_FLAG ? 1 : 0;
    const int x = g_Tilemap.left + (side ? 1 : -1);

    for (int i = 0; i < LEN(FOG_SAVE_CELLS); i++) {
        const int row = FOG_SAVE_CELLS[i].y - g_Tilemap.top;
        int way = 0;

        if (FOG_SAVE_CELLS[i].castle != castle || FOG_SAVE_CELLS[i].x != x ||
            row < 0 || row >= g_Tilemap.vSize) {
            continue;
        }
        for (int t = row * 16, run = 0; t < row * 16 + 16; t++) {
            const int tile = t * 16 + (side ? 15 : 0);

            run = g_Tilemap.tileDef->collision[g_Tilemap.fg[tile]] ? 0 : run + 1;
            if (run >= 4) {
                way = (t + 1) * 16;
            }
        }
        const Entity* e = SideDoor(side, row);

        if (e) {
            return (float)(e->posY.i.hi + g_Tilemap.scrollY.i.hi + 32);
        }
        if (way) {
            return (float)way;
        }
    }
    return 0;
}

// Of the red doors at the sides of this 1-cell room, for the shader: the floors
// (room px, 0: none) left and right, and how open each is. A door is open while
// it draws no frame (animCurFrame 0)
static void StepSideDoors(float* door) {
    static float open[2];
    static u32 last;
    const bool snap = g_Timer - s_Since < 16; // the door may not be up yet
    const bool step = last != g_GameTimer;

    last = g_GameTimer;
    for (int side = 0; side < 2; side++) {
        const Entity* e = SideDoor(side, -1);
        const float to = !e || !e->animCurFrame;

        if (snap) {
            open[side] = to;
        } else if (step) {
            open[side] = to > open[side] ? MIN(open[side] + 1 / 32.f, to)
                                         : MAX(open[side] - 1 / 32.f, to);
        }
        door[side] =
            e ? (float)(e->posY.i.hi + g_Tilemap.scrollY.i.hi + 32) : 0;
        door[2 + side] = open[side];
    }
}

// How open the way through each door of the wide room is. A red door puts solid
// tiles in its column while it is shut, so no column of them at the edge means
// open. Once a game frame, about a third of a second from one to the other
static void StepDoors(void) {
    static u32 last;
    const int w = g_Tilemap.hSize * 16;
    const bool snap = g_Timer - s_DoorSince < 16; // the door may not be up yet

    if (last == g_GameTimer && !snap) {
        return;
    }
    last = g_GameTimer;
    for (int i = 0; i < s_DoorCount; i++) {
        const FogDoor* d = s_DoorOf[i];
        const int row = d->y - g_Tilemap.top * 16;
        bool shut = false;

        for (int in = 0; in < 2 && !shut; in++) {
            const int col = d->side ? w - 1 - in : in;
            int solid = 0;

            for (int r = row; r < row + d->rows; r++) {
                solid += g_Tilemap.tileDef
                             ->collision[g_Tilemap.fg[r * w + col]] != 0;
            }
            // a red door is 4 tiles, a few openings are 5
            shut = solid >= 4;
        }
        // 32 frames, as long as a red door swings
        const float to = shut ? 0 : 1, step = snap ? 1 : 1 / 32.f;

        s_Open[i] = to > s_Open[i] ? MIN(s_Open[i] + step, to)
                                   : MAX(s_Open[i] - step, to);
    }
}

static void Add(void* ot, int part) {
    static FogPrim prims[2][3]; // one for each frame buffer
    const int buf = g_CurrentBuffer == &g_GpuBuffers[1];
    FogPrim* p = &prims[buf][part];
    const bool lit = part == PART_FOG && LampFrame(&s_Lamps[buf]);

    if (part == PART_DOORS) {
        StepDoors();
    }
    if (part == PART_FOG) {
        s_Red[buf][0] = SaveSide(0);
        s_Red[buf][1] = SaveSide(1);
        StepSideDoors(s_SideDoor[buf]);
    }

    // a replay or a restart sets g_Timer back
    if ((s32)(g_Timer - s_Since) < 0) {
        s_Since = g_Timer;
    }
    Psyz_GpuRegisterCommandHandler(FOG_GP0, FogGp0, NULL);
    setlen(p, 4);
    p->code[0] = FOG_GP0 << 24 | lit << 3 | buf << 2 | part;
    p->code[1] = (u16)(g_cameraOffsetX - g_Tilemap.scrollX.i.hi) |
                 (u32)(u16)(g_cameraOffsetY - g_Tilemap.scrollY.i.hi) << 16;
    p->code[2] = (g_Tilemap.left & 0xFF) | (g_Tilemap.top & 0xFF) << 8;
    p->code[3] = g_Timer - (part == PART_DOORS ? s_DoorSince : s_Since);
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
    s_Hero = (FogHero){0}; // no trail from the room before
    loaded = key;
    return true;
}

bool RoomFog_Wanted(void) { return g_RoomFog && g_WideX > 0; }

// the 1-cell room behind this door is a save room (FOG_SAVE_DOORS)
static bool SaveDoor(const FogDoor* d) {
    for (int i = 0; i < LEN(FOG_SAVE_DOORS); i++) {
        const FogDoor* s = &FOG_SAVE_DOORS[i];

        if (s->castle == d->castle && s->side == d->side && s->x == d->x &&
            s->y == d->y) {
            return true;
        }
    }
    return false;
}

// The doors of the loaded room, their tiles and the ways of their fog: all once
// a load. Returns how many doors it has.
static int Doors(void) {
    static u32 loaded;     // key; 0: none
    static const void* fg; // a new load at the same cell
    const int w = g_Tilemap.hSize, h = g_Tilemap.vSize;
    const int castle = g_StageId & STAGE_INVERTEDCASTLE_FLAG ? 1 : 0;
    const int left = g_Tilemap.left & 63, top = g_Tilemap.top & 63;
    const u32 key =
        1u << 31 | w << 19 | h << 13 | castle << 12 | left << 6 | top;
    const FogDoor* door[DOORS_MAX];
    int n = 0;

    if (key == loaded && fg == g_Tilemap.fg) {
        return s_DoorCount;
    }
    loaded = key;
    fg = g_Tilemap.fg;
    s_DoorCount = 0;
    if (w * h > DOOR_CELLS) {
        return 0;
    }
    // the table's order: the left doors of a room first, then from the top
    for (int i = 0; i < LEN(FOG_DOORS) && n < DOORS_MAX; i++) {
        const FogDoor* d = &FOG_DOORS[i];
        const int row = d->y - g_Tilemap.top * 16;

        if (d->castle == castle && d->x == g_Tilemap.left + (d->side ? w : 0) &&
            row >= 0 && row + d->rows <= h * 16) {
            s_DoorSave[n] = SaveDoor(d) ? (row + d->rows) * 16 : 0;
            s_DoorOf[n] = d;
            door[n++] = d;
        }
    }
    if (!n) {
        return 0;
    }
    for (int i = 0; i < w * h * 256; i++) {
        s_Tiles[i] = g_Tilemap.tileDef->collision[g_Tilemap.fg[i]];
    }
    // a red door shows only when it opens: the doorway is shut until then
    for (int i = 0; i < n; i++) {
        const int row = door[i]->y - g_Tilemap.top * 16;
        const int col = door[i]->side ? w * 16 - 1 : 0;

        for (int r = row; r < row + door[i]->rows; r++) {
            s_Tiles[r * w * 16 + col] = 0;
        }
    }
    const FogRoom room = {w * 256, h * 256, s_Tiles, Atlas()};
    for (int i = 0; i < n; i++) {
        const int y = (door[i]->y - g_Tilemap.top * 16) * 16;

        RoomFog_Trace(&room, door[i]->side ? 1 : -1, y, y + door[i]->rows * 16,
                      &s_Doors[i]);
    }
    s_DoorW = w * 16;
    s_DoorH = h * 16;
    s_DoorCell = (g_Tilemap.left & 0xFF) | (g_Tilemap.top & 0xFF) << 8;
    s_NewTiles = true;
    s_DoorSince = g_Timer;
    s_Hero = (FogHero){0};
    return s_DoorCount = n;
}

bool RoomFog_DoorsOn(void) {
    return RoomFog_Wanted() && s_Gl >= 0 && g_Tilemap.hSize > 1 &&
           g_Tilemap.tileDef && g_Tilemap.fg && g_StageId != STAGE_ST0 &&
           Doors() > 0;
}

void RoomFog_AddDoors(void* ot) {
    if (!RoomFog_DoorsOn()) {
        return;
    }
    // a replay or a restart sets g_Timer back
    if ((s32)(g_Timer - s_DoorSince) < 0) {
        s_DoorSince = g_Timer;
    }
    StepHero();
    Add(ot, PART_DOORS);
}

// It stays on behind the map, the pause and the dialogues. ST0 shifts the draw
// offset. Without the shaders: the old sides.
bool RoomFog_On(void) {
    return RoomFog_Wanted() && s_Gl >= 0 && g_Tilemap.hSize == 1 &&
           g_Tilemap.tileDef && g_Tilemap.fg && g_StageId != STAGE_ST0 &&
           Ready();
}
