// SPDX-License-Identifier: AGPL-3.0-or-later
// Native Windows glue: runs from the folder of sotn.exe, log file, default
// cue sheet and sotn.ini, the SDL rumble backend.
#include <game.h>
#include "glitch_ring.h"
#include "haptic.h"
#include <psyz/input.h>
#include <SDL3/SDL.h>
#include <direct.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

static bool FileExists(const char* path) {
    struct stat st;
    return stat(path, &st) == 0;
}

static void LogToStderr(void* userdata, int category, SDL_LogPriority priority,
                        const char* message) {
    (void)userdata;
    (void)category;
    (void)priority;
    fprintf(stderr, "%s\n", message);
}

// Called first in main(). Puts --disk sotn-xa.cue --ini sotn.ini before
// the user's arguments (--disk only when the cue is there), as run.sh does on
// Linux.
void Win_Init(int* argc, char*** argv) {
    _fmode = _O_BINARY; // fopen without b must not touch the bytes
    const char* base = SDL_GetBasePath(); // the folder of sotn.exe
    if (base) {
        _chdir(base); // data/, saves bu00/ and bu10/, sotn.ini live here
    }
    // a GUI program has no console: the log goes to sotn.log beside it
    remove("sotn.prev.log");
    // after a port menu RESTART the old process still holds sotn.log (and the
    // editor port) until it ends: wait for the rename, at most 6 s
    for (int t = 0; rename("sotn.log", "sotn.prev.log") != 0 &&
                    getenv("SOTN_RESTART_PID") && FileExists("sotn.log") && t < 60;
         t++) {
        SDL_Delay(100);
    }
    freopen("sotn.log", "w", stderr);
    freopen("sotn.out.log", "w", stdout);
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    SDL_SetLogOutputFunction(LogToStderr, NULL); // psyz logs via SDL_Log
    // Win32 cannot open a name with a trailing dot. The package holds
    // data/SD/XA_STR1. Write the cue once here, as switch.c does, if absent.
    const char* cue = "sotn-xa.cue";
    const char* xa = "data/SD/XA_STR1";
    bool audio = FileExists(cue);
    if (!audio && FileExists(xa)) {
        FILE* f = fopen(cue, "w");
        if (f) {
            fprintf(f, "FILE \"%s\" BINARY\n"
                       "  TRACK 01 MODE2/2352\n"
                       "    INDEX 01 00:00:00\n", xa);
            audio = fclose(f) == 0;
        }
    }
    fprintf(stderr, "[boot] cd audio %s -> %s: %s\n", cue, xa,
            audio ? "found" : "MISSING, music off");
    static char* args[64];
    int n = 0;
    args[n++] = (*argv)[0];
    if (audio) {
        args[n++] = "--disk";
        args[n++] = "sotn-xa.cue";
    }
    // always: PortIni_Load writes the defaults when sotn.ini is missing
    args[n++] = "--ini";
    args[n++] = "sotn.ini";
    for (int i = 1; i < *argc && n < 63; i++) {
        args[n++] = (*argv)[i];
    }
    args[n] = NULL;
    *argc = n;
    *argv = args;
}

// Called on every vsync: F8 saves the glitch ring. The rumble on HP loss is
// Haptic_OnHp (sotn.c); the SDL rumble backend is below.
void Win_OnFrame(void) {
    static bool f8_down;
    bool f8 = SDL_GetKeyboardState(NULL)[SDL_SCANCODE_F8];
    if (f8 && !f8_down && SDL_GetKeyboardFocus() && !PortMenu_IsOpen()) {
        bool mapped = false;
        for (int i = 0; i < PSYZ_PAD_BUTTONS; i++) {
            if (Psyz_PadsMap(PSYZ_INPUT_KEY, i, PSYZ_INPUT_QUERY) ==
                SDL_SCANCODE_F8) {
                mapped = true;
                break;
            }
        }
        if (!mapped) {
            GlitchRing_Save();
        }
    }
    f8_down = f8;
}

static float MaxOf(float a, float b) { return a > b ? a : b; }

void HapticBackend_Send(const HapticValue values[2]) {
    // SDL has a heavy (low) and a light (high) motor, no left/right pair:
    // low band to the heavy motor, high band to the light one. The RUMBLE
    // TEST keeps left = heavy, right = light, one motor at a time.
    float heavy = MaxOf(values[0].amp_low, values[1].amp_low);
    float light = MaxOf(values[0].amp_high, values[1].amp_high);
    if (g_HapticDebug.testing) {
        heavy = MaxOf(values[0].amp_low, values[0].amp_high);
        light = MaxOf(values[1].amp_low, values[1].amp_high);
    }
    const Uint16 low = (Uint16)(heavy * 65535.0f + 0.5f);
    const Uint16 high = (Uint16)(light * 65535.0f + 0.5f);
    // Refresh each frame. The short timeout also bounds rumble if frames stop.
    const Uint32 ms = low || high ? 50 : 0;
    int count = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&count);
    g_HapticDebug.init_result = ids ? 0 : (unsigned)-1;
    g_HapticDebug.handles = 0;
    g_HapticDebug.pad_id = -1;
    g_HapticDebug.style = 0;
    for (int i = 0; ids && i < count; i++) {
        SDL_Gamepad* pad = SDL_GetGamepadFromID(ids[i]);
        if (pad) {
            g_HapticDebug.handles++;
            g_HapticDebug.pad_id = (int)ids[i];
            g_HapticDebug.style = SDL_GetGamepadType(pad);
            g_HapticDebug.send_result =
                SDL_RumbleGamepad(pad, low, high, ms) ? 0 : (unsigned)-1;
            g_HapticDebug.send_count++;
        }
    }
    SDL_free(ids);
}
