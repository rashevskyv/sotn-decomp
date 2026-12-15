// SPDX-License-Identifier: AGPL-3.0-or-later
// Record the next operation before entering Psyz/SDL without editing either.
#include <SDL3/SDL.h>
#include "switch_preflight.h"

bool __real_SDL_Init(SDL_InitFlags flags);
bool __real_SDL_InitSubSystem(SDL_InitFlags flags);
SDL_GLContext __real_SDL_GL_CreateContext(SDL_Window* window);

bool __wrap_SDL_Init(SDL_InitFlags flags) {
    static int recorded;
    if (!recorded) { recorded = 1; Switch_PreflightStage("sdl_init"); }
    return __real_SDL_Init(flags);
}
SDL_GLContext __wrap_SDL_GL_CreateContext(SDL_Window* window) {
    static int recorded;
    if (!recorded) { recorded = 1; Switch_PreflightStage("gl_init"); }
    return __real_SDL_GL_CreateContext(window);
}
bool __wrap_SDL_InitSubSystem(SDL_InitFlags flags) {
    static int recorded;
    if (!recorded && (flags & SDL_INIT_AUDIO)) {
        recorded = 1; Switch_PreflightStage("audio_init");
    }
    return __real_SDL_InitSubSystem(flags);
}
