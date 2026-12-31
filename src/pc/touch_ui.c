// SPDX-License-Identifier: AGPL-3.0-or-later
// Touch controls on the screen: SDL finger events and the drawing. On Android
// always; elsewhere only with SOTN_TOUCH=1 (the mouse is the finger). Hidden
// while a gamepad is connected.
#include <game.h>
#include <SDL3/SDL.h>
#include <psyz/overlay.h>
#include <psyz/overlay_sdl3.h>
#if defined(_MSC_VER) || defined(__MINGW32__) || defined(__APPLE__)
#include <glad/glad.h>
#else
#include <GLES3/gl3.h>
#endif
#include "ini_keys.h"
#include "touch.h"
#include "touch_ui.h"

extern int g_TouchSize, g_TouchOpacity; // ini_keys.c, percent
unsigned CastleView_Program(const char* vertex, const char* fragment);

static const char vertex[] =
    "uniform vec4 uBox;uniform vec2 uSize;out vec2 vAt;\n"
    "void main(){\n"
    "vec2 c=vec2(float(gl_VertexID&1),float(gl_VertexID>>1))*2.-1.;\n"
    "vAt=c*uBox.zw;vec2 p=uBox.xy+vAt;\n"
    "gl_Position=vec4(p.x/uSize.x*2.-1.,1.-p.y/uSize.y*2.,0.,1.);}";
// a rounded box with a rim; the D-pad's cross or up to two 3x5 glyphs
static const char fragment[] =
    "uniform vec4 uBox;uniform int uCross,uDown;uniform ivec2 uMark;\n"
    "uniform float uAlpha;in vec2 vAt;out vec4 o;\n"
    "void main(){\n"
    "float r=min(uBox.z,uBox.w);vec2 q=abs(vAt)-uBox.zw+r;\n"
    "float d=length(max(q,0.))+min(max(q.x,q.y),0.)-r;\n"
    "if(d>0.)discard;\n"
    "bool ink=d>-max(2.,r*.07);\n"
    "vec2 a=abs(vAt)/uBox.zw;\n"
    "if(uCross!=0)ink=ink||(min(a.x,a.y)<.16&&max(a.x,a.y)<.72);\n"
    "int n=uMark.y!=0?2:(uMark.x!=0?1:0);\n"
    "float cell=uBox.w*.22;\n"
    "vec2 g=floor(vAt/cell+vec2(float(n*4-1),5.)*.5);\n"
    "if(n>0&&g.y>=0.&&g.y<5.&&g.x>=0.&&g.x<float(n*4-1)){\n"
    "int gx=int(g.x),m=gx<4?uMark.x:uMark.y;\n"
    "if(gx%4<3&&((m>>(int(g.y)*3+gx%4))&1)!=0)ink=true;}\n"
    "float fill=uDown!=0?.6:.0;\n"
    "vec3 c=ink?vec3(1.):vec3(fill);\n"
    "o=vec4(c,uAlpha*(ink?1.:(uDown!=0?.8:.45)));}";

static SDL_Window* window;
static PsyzOverlayEventCB_SDL3 next_event;
static PsyzOverlayFrameCB next_frame;

static void OnEvent(const SDL_Event* e) {
    int w, h;
    switch (e->type) {
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
        if (SDL_GetWindowSizeInPixels(window, &w, &h)) {
            (e->type == SDL_EVENT_FINGER_DOWN ? Touch_Down : Touch_Move)(
                (long long)e->tfinger.fingerID, e->tfinger.x * w,
                e->tfinger.y * h);
        }
        break;
    case SDL_EVENT_FINGER_UP:
        Touch_Lift((long long)e->tfinger.fingerID);
        break;
    case SDL_EVENT_FINGER_CANCELED:
        Touch_Cancel((long long)e->tfinger.fingerID);
        break;
    case SDL_EVENT_DID_ENTER_FOREGROUND: // the lifts may be lost
        Touch_Reset();
        break;
    case SDL_EVENT_KEY_DOWN:
        if (e->key.scancode == SDL_SCANCODE_AC_BACK && !e->key.repeat) {
            Touch_Press(TOUCH_MENU); // the back button: the port menu
        }
        break;
    default:
        break;
    }
    if (next_event) {
        next_event(e);
    }
}

static void Draw(void) {
    static GLuint program, vao;
    static int failed;
    static GLint at_box, at_size, at_cross, at_down, at_mark, at_alpha;
    const TouchButton* b;
    const int n = Touch_Buttons(&b);
    int w, h;
    if (!n || failed || !SDL_GetWindowSizeInPixels(window, &w, &h)) {
        return;
    }
    if (!program) {
        program = CastleView_Program(vertex, fragment);
        if (!program) {
            failed = 1;
            return;
        }
        glGenVertexArrays(1, &vao);
        at_box = glGetUniformLocation(program, "uBox");
        at_size = glGetUniformLocation(program, "uSize");
        at_cross = glGetUniformLocation(program, "uCross");
        at_down = glGetUniformLocation(program, "uDown");
        at_mark = glGetUniformLocation(program, "uMark");
        at_alpha = glGetUniformLocation(program, "uAlpha");
        fprintf(stderr, "[touch] controls drawn on %dx%d\n", w, h);
    }
    GLint old_program, old_vao, view[4], blend_f[4];
    glGetIntegerv(GL_CURRENT_PROGRAM, &old_program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &old_vao);
    glGetIntegerv(GL_VIEWPORT, view);
    glGetIntegerv(GL_BLEND_SRC_RGB, &blend_f[0]);
    glGetIntegerv(GL_BLEND_DST_RGB, &blend_f[1]);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &blend_f[2]);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &blend_f[3]);
    const GLboolean blend = glIsEnabled(GL_BLEND);
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);

    glViewport(0, 0, w, h);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(
        GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    glUseProgram(program);
    glBindVertexArray(vao);
    glUniform2f(at_size, (float)w, (float)h);
    glUniform1f(at_alpha, (float)g_TouchOpacity / 100.0f);
    const unsigned held = Touch_Held();
    for (int i = 0; i < n; i++) {
        glUniform4f(at_box, b[i].cx, b[i].cy, b[i].hw, b[i].hh);
        glUniform1i(at_cross, b[i].kind == TOUCH_DPAD);
        // the D-pad lights with any way
        glUniform1i(at_down, b[i].kind == TOUCH_DPAD
                                 ? (held & 0xF000) != 0
                                 : (held & b[i].bits) == b[i].bits);
        glUniform2i(at_mark, b[i].mark[0], b[i].mark[1]);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    glBindVertexArray((GLuint)old_vao);
    glUseProgram((GLuint)old_program);
    glViewport(view[0], view[1], view[2], view[3]);
    glBlendFuncSeparate(blend_f[0], blend_f[1], blend_f[2], blend_f[3]);
    if (!blend) {
        glDisable(GL_BLEND);
    }
    if (scissor) {
        glEnable(GL_SCISSOR_TEST);
    }
}

static void OnPresent(void) {
    if (next_frame) {
        next_frame();
    }
    Draw();
}

static int Wanted(void) {
#ifdef __ANDROID__
    return 1;
#else
    static int on = -1;
    if (on < 0) {
        const char* e = SDL_getenv("SOTN_TOUCH");
        on = e && *e == '1';
    }
    return on;
#endif
}

bool TouchUi_Frame(void) {
    static int pad_was;
    if (!Wanted()) {
        return false;
    }
    if (!window) {
        window = SDL_GL_GetCurrentWindow();
        if (!window) {
            return false;
        }
#ifndef __ANDROID__
        SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "1");
#endif
        next_event = Psyz_OverlayEvent_SDL3(OnEvent);
        next_frame = Psyz_OverlayFrameCB(OnPresent);
    }
    const int pad = SDL_HasGamepad();
    if (pad != pad_was) {
        pad_was = pad;
        Touch_Reset();
        fprintf(stderr, "[touch] gamepad %d\n", pad);
    }
    SDL_Rect safe;
    if (SDL_GetWindowSafeArea(window, &safe)) {
        const float k = SDL_GetWindowPixelDensity(window);
        Touch_Layout(safe.x * k, safe.y * k, safe.w * k, safe.h * k,
                     pad ? 0 : g_TouchSize);
    }
    return true;
}
