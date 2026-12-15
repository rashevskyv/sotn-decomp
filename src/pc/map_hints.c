// SPDX-License-Identifier: AGPL-3.0-or-later
// Session state stays outside the rewind range. No hint data in game saves.
#include <game.h>
#include "pc.h"
#include "dra_bss.h"
#include "map_hints.h"
#include "rewind.h"
#include <SDL3/SDL.h>
#include <psyz/video.h>
#ifndef __SWITCH__
#include <psyz/input.h>
#endif
#include <time.h>

static MapHintSet pins;
static MapHint pending;
static bool requested, writable;
static char folder[64];
static unsigned char pixels[MAP_HINTS_PIC_W * MAP_HINTS_PIC_H * 4];
static MapHintNotice notice;
static Uint64 noticeUntil;

static void Notify(int word, const char* message) {
    notice = (MapHintNotice){word, message};
    noticeUntil = SDL_GetTicks() + 4500;
}

static void Failed(void) { Notify(MAP_HINT_FAILED, "Hint save failed"); }

const MapHintNotice* MapHints_Notice(void) {
    return SDL_GetTicks() < noticeUntil ? &notice : NULL;
}

static void RecordingWarning(void) {
    static bool warned;
    if (!warned && Replay_IsActive() && !Replay_IsPlaying()) {
        warned = true;
        fprintf(stderr, "[hints] recording active: this recording can drift on replay\n");
    }
}

static void LoadIndex(void) {
    char path[96], bad[96];
    snprintf(path, sizeof(path), "%s/index.txt", folder);
    int result = MapHints_ReadFile(&pins, path);
    writable = result == 1;
    if (!result && !Replay_IsPlaying() && !Rewind_Busy()) {
        snprintf(bad, sizeof(bad), "%s/index.bad", folder);
        writable = rename(path, bad) == 0;
        fprintf(stderr, "[hints] invalid %s, %s\n", path,
                writable ? "moved to index.bad" : "left in place");
    }
}

static void CheckFolder(void) {
    char player[16], key[40], dir[64];
    snprintf(player, sizeof(player), "p%d", (int)g_PlayableCharacter);
    MapHints_FolderKey(key, sizeof(key), player, (const unsigned char*)g_Status.saveName);
    snprintf(dir, sizeof(dir), "hints/%s", key);
    if (strcmp(folder, dir)) {
        if (requested) {
            requested = false;
            Failed();
        }
        strcpy(folder, dir);
        LoadIndex();
    }
}

static bool Request(bool fromMap) {
    if (g_GameState != Game_Play || !g_canRevealMap || g_StageId == STAGE_ST0) {
        Notify(MAP_HINT_NO_MAP, "No map here");
        return false;
    }
    if (requested || Replay_IsPlaying() || Rewind_Busy() ||
        (!fromMap && (g_GameEngineStep != Engine_Normal || !FullMap_FadeIdle()))) {
        Failed();
        return false;
    }
    CheckFolder();
    if (!writable) {
        Failed();
        return false;
    }
    if (pins.count >= MAP_HINTS_MAX || pins.next_id > MAP_HINTS_ID_MAX) {
        Notify(MAP_HINT_FULL, "No free hints");
        return false;
    }
    MapHint h = {
        .inverted = !!(g_StageId & STAGE_INVERTEDCASTLE_FLAG),
        .cx = g_Tilemap.left + (g_PlayerX >> 8),
        .cy = g_Tilemap.top + (g_PlayerY >> 8),
        .px = g_PlayerX & 255, .py = g_PlayerY & 255,
        .stage = g_StageId,
        .room = g_LastRoom.active && g_LastRoom.stage == g_StageId ? g_LastRoom.room : 0,
        .game_time = g_Status.timerHours * 3600LL +
                     g_Status.timerMinutes * 60 + g_Status.timerSeconds,
        .wall_time = time(NULL),
    };
    if (!MapHints_InRange(h.cx, 0, MAP_HINTS_CELLS - 1) ||
        !MapHints_InRange(h.cy, 0, MAP_HINTS_CELLS - 1)) {
        Notify(MAP_HINT_NO_MAP, "No map here");
        return false;
    }
    RecordingWarning();
    pending = h;
    requested = true;
    return true;
}

void MapHints_Request(void) { Request(false); }

#ifndef __SWITCH__
void MapHints_CheckHotkey(void) {
    static bool down;
    bool f7 = SDL_GetKeyboardState(NULL)[SDL_SCANCODE_F7];
    bool tap = f7 && !down;
    down = f7;
    if (!tap || !SDL_GetKeyboardFocus() || PortMenu_IsOpen() || Replay_IsPlaying()) {
        return;
    }
    for (int i = 0; i < PSYZ_PAD_BUTTONS; i++) {
        if (Psyz_PadsMap(PSYZ_INPUT_KEY, i, PSYZ_INPUT_QUERY) == SDL_SCANCODE_F7) {
            return;
        }
    }
    MapHints_Request();
}
#endif

static void PicturePath(char path[96], int id) {
    char name[16];
    MapHints_PicName(name, sizeof(name), id);
    snprintf(path, 96, "%s/%s", folder, name);
}

static bool SavePicture(MapHint* h) {
    char path[96];
    if (!SDL_CreateDirectory("hints") || !SDL_CreateDirectory(folder)) {
        return false;
    }
    PicturePath(path, pins.next_id);
    SDL_Surface* image = SDL_CreateSurfaceFrom(
        h->w, h->h, SDL_PIXELFORMAT_RGBA32, pixels, h->w * 4);
    if (!image) {
        return false;
    }
    SDL_IOStream* io = SDL_IOFromFile(path, "wb");
    bool saved = io && SDL_SavePNG_IO(image, io, false);
    if (io && !SDL_CloseIO(io)) {
        saved = false;
    }
    SDL_DestroySurface(image);
    if (saved) {
        int id = MapHints_Add(&pins, h);
        if (id >= 0) {
            if (MapHints_WriteFile(&pins, folder)) {
                return true;
            }
            MapHints_Remove(&pins, id);
        }
    }
    if (io) {
        remove(path);
    }
    return false;
}

static bool Capture(void) {
    int w = 0, h = 0;
    PsyzRect p = Psyz_VideoGetPresentArea();
    // Psyz blits the whole canvas into this rectangle, even when its
    // edges are outside the window. Do not clip it to the display.
    int width = p.ex - p.sx, height = p.ey - p.sy;
    if (width <= 0 || height <= 0) {
        return false;
    }
    int gcd = MapHints_Gcd(width, height);
    pending.aspect_w = width / gcd;
    pending.aspect_h = height / gcd;
    if (pending.aspect_w > MAP_HINTS_ASPECT_MAX ||
        pending.aspect_h > MAP_HINTS_ASPECT_MAX) {
        return false;
    }
    Uint64 start = SDL_GetTicks();
    unsigned char* rgb = Psyz_VideoAllocCapturedFrame(&w, &h);
    Uint64 readMs = SDL_GetTicks() - start;
    bool ok = rgb && w > 0 && h > 0 &&
              MapHints_Shrink(rgb, w, h, pixels, &pending.w, &pending.h);
    free(rgb);
    start = SDL_GetTicks();
    bool saved = ok && SavePicture(&pending);
    fprintf(stderr, "[hints] %dx%d / %d -> %dx%d read %llu ms write %llu ms %s\n",
            w, h, ok ? w / pending.w : 0, pending.w, pending.h,
            (unsigned long long)readMs, (unsigned long long)(SDL_GetTicks() - start),
            saved ? "ok" : "failed");
    return saved;
}

void MapHints_OnFrame(void) {
    if (g_GameState == Game_Play) {
        CheckFolder();
    }
    if (!requested) {
        return;
    }
    requested = false;
    if (g_GameState != Game_Play || Replay_IsPlaying() || Rewind_Busy() ||
        g_GameEngineStep != Engine_Normal || !FullMap_FadeIdle() || !Capture()) {
        Failed();
        return;
    }
    Notify(MAP_HINT_SAVED, "Hint saved");
}
