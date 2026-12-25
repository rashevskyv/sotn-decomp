// SPDX-License-Identifier: AGPL-3.0-or-later
// The game half of the /light page (light_page.h). Nothing runs while no page
// asks, but the list of the sources at a room load.
#include <game.h>
#include <psyz/gpu.h>
#include <psyz/video.h>
#include <stdlib.h>
#include <string.h>
#include "room_light.h" // before windows.h of glad
#ifdef _WIN32
#include <glad/glad.h>
#else
#include <GLES3/gl3.h>
#endif
#include "light_page.h"
#include "light_tune.h"
#include "save_light.h"

#define PAGE_GP0 0x15 // a NOP on the PS1 GPU
#define SOURCES 64
#define HEAD 16 // bytes before the pixels

typedef struct {
    O_TAG;
    u_long code[1]; // PAGE_GP0 | buf
} PagePrim;

static LightDot s_Dot[SOURCES];
static int s_Dots, s_Stage, s_Left, s_Top; // of the listed room
static bool s_Want;
static s16 s_Head[2][HEAD / 2]; // for each frame buffer
static u8* s_Picture;
static int s_Size;

void LightPage_List(const u16* list) {
    s_Dots = 0;
    s_Stage = g_StageId;
    s_Left = g_Tilemap.left & 63;
    s_Top = g_Tilemap.top & 63;
    // records of x, y, id, slot, params between x 0xFFFE and x 0xFFFF
    if (list[0] != 0xFFFE) {
        return;
    }
    for (list += 5; list[0] != 0xFFFF && s_Dots < SOURCES; list += 5) {
        const LightSource* src;

        if ((list[2] & 0x3FF) != 1 || // E_BREAKABLE in every stage
            !(src = Light_Find(g_StageId, list[4] >> 12))) {
            continue;
        }
        s_Dot[s_Dots++] = (LightDot){
            (s16)list[0] + src->dx, (s16)list[1] + src->dy, src->kind};
    }
}

int LightPage_Sources(const LightDot** out) {
    static LightDot all[SOURCES + 1];
    float x, y;
    int n = 0;

    if (s_Stage == g_StageId && s_Left == (g_Tilemap.left & 63) &&
        s_Top == (g_Tilemap.top & 63)) {
        n = s_Dots;
        memcpy(all, s_Dot, n * sizeof(*all));
    }
    if (SaveLight_Lamp(&x, &y)) {
        all[n++] = (LightDot){(int)x, (int)y, TUNE_CRYSTAL};
    }
    *out = all;
    return n;
}

void LightPage_Want(void) { s_Want = true; }

// Psyz_VideoCanvasPass after the whole game picture: one px a game px.
// ponytail: glReadPixels waits for the GPU, so a frame with a picture may be
// late; fences and a PBO as in glitch_ring.c if the page must not disturb
static void Grab(const PsyzCanvasPass* pass, void* user) {
    static GLuint fbo, color;
    static int w, h;
    const bool resize = pass->w != w || pass->h != h;
    GLint pack = 0;

    if (!fbo) {
        glGenFramebuffers(1, &fbo);
        glGenRenderbuffers(1, &color);
    }
    w = pass->w;
    h = pass->h;
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    if (resize) {
        glBindRenderbuffer(GL_RENDERBUFFER, color);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, w, h);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                  GL_RENDERBUFFER, color);
    }
    u8* picture = malloc(HEAD + w * h * 4);
    if (picture) {
        u8* px = picture + HEAD;
        s16 head[HEAD / 2];

        memcpy(head, user, sizeof(head));
        head[0] = w;
        head[1] = h;
        head[2] += pass->x;
        head[3] += pass->y;
        memcpy(picture, head, sizeof(head));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, pass->target);
        glScissor(0, 0, w, h); // the scissor test clips a blit
        glBlitFramebuffer(0, 0, w * pass->res, h * pass->res, 0, 0, w, h,
                          GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, pack);
        // RGBA to RGB in place
        for (int i = 0; i < w * h; i++) {
            px[i * 3] = px[i * 4];
            px[i * 3 + 1] = px[i * 4 + 1];
            px[i * 3 + 2] = px[i * 4 + 2];
        }
        free(s_Picture); // nobody took it
        s_Picture = picture;
        s_Size = HEAD + w * h * 3;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, pass->target);
}

static int PageGp0(const u_long* words, int n, void* user) {
    Psyz_VideoCanvasPass(Grab, s_Head[words[0] & 1]);
    return 1;
}

void LightPage_Add(void* ot) {
    static PagePrim prims[2]; // for each frame buffer

    if (!s_Want) {
        return;
    }
    s_Want = false;
    const int buf = g_CurrentBuffer == &g_GpuBuffers[1];
    s16* head = s_Head[buf];
    head[2] = g_cameraOffsetX - g_Tilemap.scrollX.i.hi;
    head[3] = g_cameraOffsetY - g_Tilemap.scrollY.i.hi;
    head[4] = g_StageId;
    head[5] = g_Tilemap.left & 63;
    head[6] = g_Tilemap.top & 63;

    Psyz_GpuRegisterCommandHandler(PAGE_GP0, PageGp0, NULL);
    PagePrim* p = &prims[buf];
    setlen(p, 1);
    p->code[0] = PAGE_GP0 << 24 | buf;
    // the last slot, and the first prim in it: it draws after all of them
    addPrim((OT_TYPE*)ot + OTSIZE - 1, p);
}

void* LightPage_Take(int* size) {
    void* picture = s_Picture;

    s_Picture = NULL;
    *size = s_Size;
    return picture;
}
