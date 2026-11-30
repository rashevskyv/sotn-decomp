// HUD liquid simulator: the hearts liquid of the Switch HUD in a window on
// the PC, with the code of the game (src/dra/hud_liquid.h) and its pad motion
// (src/pc/pad_motion.h): tilt and shake a pad with an accelerometer (a
// DualSense, a Switch Pro Controller), or use the keys.
// Keys: Left/Right tilt, Space shake, Up/Down hearts, F full, M motion on/off,
// Esc quit. Build: tools/hud_liquid_sim/build.sh.
// --shot out.bmp: no window; a scripted run (calm, shaken, colour change,
// motion off), four moments side by side in a BMP: a check for the agents.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

typedef unsigned char u8;
typedef unsigned short u16;
typedef short s16;
typedef int s32;
typedef unsigned int u32;
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define CLAMP(x, a, b) ((x) < (a) ? (a) : (x) > (b) ? (b) : (x))
#define HUD_FLASK_W 26
#define HUD_FLASK_H 23
// as the game's rsin: sin x 4096, 4096 a turn
static s32 rsin(s32 a) { return (s32)lround(sin(a * 2 * M_PI / 4096) * 4096); }
#include "hud_liquid.h"
#include "pad_motion.h"

#define S 14 // screen pixels a HUD pixel
#define W (HUD_FLASK_W * S + 32)
#define H (HUD_FLASK_H * S + 32 + 72)

static void Draw(SDL_Renderer* r, int ox, const u16* img, const u16* pal,
                 const char* l1, const char* l2, const char* l3) {
    int x, y, k, v;
    SDL_FRect f = {(float)ox, 0, W, H};

    SDL_SetRenderDrawColor(r, 22, 22, 30, 255);
    SDL_RenderFillRect(r, &f);
    for (y = 0; y < HUD_FLASK_H; y++) {
        for (x = 0; x < HUD_FLASK_W; x++) {
            k = img[y * 7 + x / 4] >> (x % 4 * 4) & 15;
            if (!k) {
                continue;
            }
            v = pal[k];
            SDL_SetRenderDrawColor(r, (v & 31) << 3 | (v & 31) >> 2,
                                   (v >> 5 & 31) << 3 | (v >> 5 & 31) >> 2,
                                   (v >> 10 & 31) << 3 | (v >> 10 & 31) >> 2,
                                   255);
            f = (SDL_FRect){(float)(ox + 16 + x * S), (float)(16 + y * S), S, S};
            SDL_RenderFillRect(r, &f);
        }
    }
    SDL_SetRenderDrawColor(r, 220, 220, 220, 255);
    y = HUD_FLASK_H * S + 36;
    SDL_RenderDebugText(r, ox + 16, y, l1);
    SDL_RenderDebugText(r, ox + 16, y + 14, l2);
    SDL_RenderDebugText(r, ox + 16, y + 28, l3);
}

int main(int argc, char** argv) {
    static u16 img[7 * HUD_FLASK_H], pal[16];
    static const char* colour[4] = {"normal", "full", "red", "orange"};
    const char* shot = argc > 2 && !strcmp(argv[1], "--shot") ? argv[2] : NULL;
    const bool* keys;
    SDL_Window* win = NULL;
    SDL_Renderer* ren;
    SDL_Surface* surf = NULL;
    SDL_Event e;
    char l1[64], l2[64], l3[64];
    int h = 40, m = 80, cost = 5, on = 1, t, n, c, pad, shake, ox, run = 1;
    Uint64 next = 0;

    if (shot) { // no window: draw into a picture of four moments
        surf = SDL_CreateSurface(W * 4, H, SDL_PIXELFORMAT_XRGB8888);
        ren = surf ? SDL_CreateSoftwareRenderer(surf) : NULL;
    } else if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD) ||
               !SDL_CreateWindowAndRenderer("HUD liquid", W, H, 0, &win, &ren)) {
        ren = NULL;
    }
    if (!ren) {
        fprintf(stderr, "hud_liquid_sim: %s\n", SDL_GetError());
        return 1;
    }
    for (t = 0; run; t++) {
        pad = shake = 0;
        if (shot) { // calm, shaken and rocked, red, motion off
            shake = t >= 70 && t < 140 ? 120 : 0;
            pad = t >= 70 && t < 140 ? (t / 8 % 2 ? 200 : -200) : 0;
            h = t >= 150 ? 8 : 40;
            on = t < 230;
            run = t < 239;
        } else {
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_EVENT_QUIT) {
                    run = 0;
                } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                    switch (e.key.key) {
                    case SDLK_ESCAPE: run = 0; break;
                    case SDLK_UP: h = MIN(m, h + 4); break;
                    case SDLK_DOWN: h = h > 4 ? h - 4 : 0; break;
                    case SDLK_F: h = m; break;
                    case SDLK_M: on ^= 1; break;
                    }
                }
            }
            pad = Pad_Motion(&shake);
            keys = SDL_GetKeyboardState(NULL);
            pad = CLAMP(pad + (keys[SDL_SCANCODE_RIGHT] ? 200 : 0) -
                            (keys[SDL_SCANCODE_LEFT] ? 200 : 0),
                        -256, 256);
            shake += keys[SDL_SCANCODE_SPACE] ? 120 : 0;
        }
        n = (h * 560 + m) / (m * 2);
        n = h && !n ? 1 : n;
        c = h == m ? 1 : h < cost * 2 ? 2 : h < cost * 3 ? 3 : 0;
        Hud_LiquidFrame(img, pal, h, n, c, on ? pad : 0, on ? shake : 0, t, 0,
                        on);
        snprintf(l1, sizeof l1, "hearts %d/%d %s  motion %s", h, m, colour[c],
                 on ? "ON" : "OFF");
        snprintf(l2, sizeof l2, "tilt %d  shake %d  foam %d", pad, shake,
                 g_HudFoam);
        if (g_PadG > 0.0f) {
            snprintf(l3, sizeof l3, "pad |a| %.2f", g_PadG);
        } else {
            snprintf(l3, sizeof l3, "no pad: Left/Right, Space");
        }
        if (shot) {
            ox = t == 60 ? 0 : t == 120 ? 1 : t == 200 ? 2 : t == 238 ? 3 : -1;
            if (ox >= 0) {
                Draw(ren, ox * W, img, pal, l1, l2, l3);
            }
            continue;
        }
        Draw(ren, 0, img, pal, l1, l2, l3);
        SDL_RenderPresent(ren);
        // 60 frames a second, as the game
        next = next ? next + 16666667 : SDL_GetTicksNS();
        if (next > SDL_GetTicksNS()) {
            SDL_DelayNS(next - SDL_GetTicksNS());
        } else {
            next = SDL_GetTicksNS();
        }
    }
    if (shot) {
        SDL_RenderPresent(ren);
        if (!SDL_SaveBMP(surf, shot)) {
            fprintf(stderr, "hud_liquid_sim: %s\n", SDL_GetError());
            return 1;
        }
    }
    SDL_Quit();
    return 0;
}
