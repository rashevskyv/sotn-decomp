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
#include <psyz/overlay.h>
#ifdef _WIN32
#include <glad/glad.h>
#else
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#endif

extern s32 g_WarpMapCursor[3];
enum { CAPTURE_SETTLE_FRAMES = 2, CAPTURE_TIMEOUT = 120 };
static MapHintView view;
static int framesLeft, settled;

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
        view = (MapHintView){0};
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
    framesLeft = fromMap ? CAPTURE_TIMEOUT : 0;
    settled = 0;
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
    // A recovered index may have lost its high-water mark. Leave orphaned
    // pictures alone even when their ids are missing from the index.
    do {
        if (pins.next_id > MAP_HINTS_ID_MAX) {
            return false;
        }
        PicturePath(path, pins.next_id);
        FILE* existing = fopen(path, "rb");
        if (!existing) {
            if (errno != ENOENT) return false;
            break;
        }
        fclose(existing);
        pins.next_id++;
    } while (true);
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
    if (g_GameState != Game_Play || g_GameEngineStep != Engine_Map ||
        g_WarpMapCursor[0] || Replay_IsPlaying() || Rewind_Busy()) {
        view = (MapHintView){0};
    }
    if (!requested) {
        return;
    }
    bool cancel = g_GameState != Game_Play || Replay_IsPlaying() || Rewind_Busy();
    bool ready = g_GameEngineStep == Engine_Normal && FullMap_FadeIdle();
    if (!cancel && framesLeft) {
        cancel = --framesLeft == 0;
        if (!ready) {
            settled = 0;
        }
        if (!cancel && (!ready || settled++ < CAPTURE_SETTLE_FRAMES)) {
            return;
        }
    }
    requested = false;
    if (cancel || !ready || !Capture()) {
        Failed();
        return;
    }
    Notify(MAP_HINT_SAVED, "Hint saved");
}

// The late overlay has already drawn the background and the two text lines.
// Upload only the selected picture. Psyz still owns the context and bindings.
static PsyzOverlayFrameCB previousPresent;
static GLuint texture, framebuffer;
static int pictureW, pictureH, dst[4], presents;
static bool upload, registered;

static void OnPresent(void) {
    if (previousPresent) {
        previousPresent();
    }
    if (!presents || !view.open || !pictureW || PortMenu_IsOpen()) {
        return;
    }
    presents--;
    int winW, winH;
    SDL_Window* window = SDL_GL_GetCurrentWindow();
    if (!window || !SDL_GetWindowSizeInPixels(window, &winW, &winH)) {
        return;
    }
    GLint read, draw, active, binding, alignment, length, unpack;
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &binding);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
    glGetIntegerv(GL_UNPACK_ROW_LENGTH, &length);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack);
    glDisable(GL_SCISSOR_TEST);
    if (upload) {
        if (!texture) {
            glGenTextures(1, &texture);
        }
        if (!framebuffer) {
            glGenFramebuffers(1, &framebuffer);
        }
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, pictureW, pictureH, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, texture, 0);
        upload = false;
    } else {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
    }
    if (framebuffer && glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) ==
                           GL_FRAMEBUFFER_COMPLETE) {
        glBlitFramebuffer(0, pictureH, pictureW, 0, dst[0], winH - dst[1] - dst[3],
                          dst[0] + dst[2], winH - dst[1], GL_COLOR_BUFFER_BIT,
                          dst[3] % pictureH ? GL_LINEAR : GL_NEAREST);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, read);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, draw);
    glActiveTexture(active);
    glBindTexture(GL_TEXTURE_2D, binding);
    glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, length);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, unpack);
    if (scissor) {
        glEnable(GL_SCISSOR_TEST);
    }
    for (GLenum error; (error = glGetError()) != GL_NO_ERROR;) {
        static bool logged;
        if (!logged) {
            fprintf(stderr, "[hints] viewer GL error 0x%x\n", error);
            logged = true;
        }
        pictureW = 0;
    }
}

void MapHints_SetPictureRect(int x, int y, int w, int h) {
    dst[0] = x;
    dst[1] = y;
    dst[2] = w;
    dst[3] = h;
    presents = 2;
}

static void LoadPicture(void) {
    if (!registered) {
        previousPresent = Psyz_OverlayFrameCB(OnPresent);
        registered = true;
    }
    pictureW = presents = 0;
    char path[96];
    PicturePath(path, view.pin->id);
    SDL_Surface* image = SDL_LoadPNG(path);
    if (!image) {
        return;
    }
    if (MapHints_InRange(image->w, 1, MAP_HINTS_PIC_W) &&
        MapHints_InRange(image->h, 1, MAP_HINTS_PIC_H) &&
        SDL_ConvertPixels(image->w, image->h, image->format, image->pixels,
                          image->pitch, SDL_PIXELFORMAT_RGBA32, pixels, image->w * 4)) {
        pictureW = image->w;
        pictureH = image->h;
        upload = true;
    }
    SDL_DestroySurface(image);
}

static bool Allowed(void) {
    return g_GameState == Game_Play && g_GameEngineStep == Engine_Map &&
           !g_WarpMapCursor[0] && !PortMenu_IsOpen() && !Replay_IsPlaying() &&
           !Rewind_Busy() && g_canRevealMap;
}

static void SelectPin(int id) {
    view.pin = NULL;
    view.ask = false;
    for (int i = 0; i < pins.count; i++) {
        const MapHint* h = &pins.hint[i];
        if (h->id == id && h->inverted == g_FullMapView.inverted) {
            view.pin = h;
            FullMap_FollowRoom(&g_FullMapView, h->cx, h->cy);
            if (view.open) {
                LoadPicture();
            }
            return;
        }
    }
    view.open = false;
}

static int Next(int dir) {
    return MapHints_Next(&pins, view.pin ? view.pin->id : -1, dir,
                         g_FullMapView.inverted);
}

static void DeletePin(void) {
    int id = view.pin->id, next = Next(1);
    char path[96];
    PicturePath(path, id);
    view.ask = false;
    // Keep the picture recoverable until the updated index is on disk.
    char tmp[96];
    snprintf(tmp, sizeof(tmp), "%s/delete.tmp", folder);
    bool moved = writable && rename(path, tmp) == 0;
    if (!writable || (!moved && errno != ENOENT)) {
        Failed();
        return;
    }
    MapHints_Remove(&pins, id);
    if (!MapHints_WriteFile(&pins, folder)) {
        if (moved) rename(tmp, path);
        LoadIndex();
        Failed();
        next = id;
    } else if (moved) {
        remove(tmp);
    }
    SelectPin(next);
}

bool MapHints_Busy(void) { return view.open; }

int MapHints_MapStep(void) {
    if (!Allowed()) {
        return 0;
    }
    u16 tap = g_pads[0].tapped;
    u16 confirm = PortMenu_ConfirmEast() ? PAD_CIRCLE : PAD_CROSS;
    u16 back = PortMenu_ConfirmEast() ? PAD_CROSS : PAD_CIRCLE;
    if (view.open && (tap & (PAD_START | PAD_SELECT | PAD_TRIANGLE | back))) {
        if (view.ask && (tap & back)) {
            view.ask = false;
        } else {
            view.open = view.ask = false;
        }
        return 1;
    }
    if (view.ask) {
        if (tap & confirm) {
            RecordingWarning();
            DeletePin();
        }
        return 1;
    }
    if (tap & (PAD_L1 | PAD_R1)) {
        SelectPin(Next(tap & PAD_L1 ? -1 : 1));
    } else if (tap & PAD_SQUARE) { // west
        if (!view.open) {
            return Request(true) ? 2 : 0;
        }
        view.ask = true;
    } else if (!view.open && (tap & confirm)) {
        if (!view.pin) {
            SelectPin(Next(1)); // the bar offers Open before any L1/R1
        }
        if (view.pin) {
            RecordingWarning();
            view.open = true;
            LoadPicture();
        }
    }
    return view.open;
}

const MapHintView* MapHints_View(void) {
    if (!Allowed()) {
        return NULL;
    }
    view.total = 0;
    view.number = 1;
    for (int i = 0; i < pins.count; i++) {
        const MapHint* h = &pins.hint[i];
        if (h->inverted == g_FullMapView.inverted) {
            view.total++;
            if (view.pin && MapHints_Before(h, view.pin)) {
                view.number++;
            }
        }
    }
    return &view;
}

static void PinTile(int x, int y, int size, int r, int g, int b) {
    TILE* tile = &g_CurrentBuffer->tiles[g_GpuUsage.tile++];
    SetTile(tile);
    SetSemiTrans(tile, false);
    setRGB0(tile, r, g, b);
    setXY0(tile, x, y);
    setWH(tile, size, size);
    AddPrim(&g_CurrentBuffer->ot[OTSIZE - 1], tile);
}

void MapHints_DrawMap(void) {
    static const u8 colors[][3] = {
        {255, 220, 32}, {255, 72, 64}, {64, 224, 96}, {96, 200, 255}, {255, 255, 255}};
    // First in the ordering table draws last, including coincident pins.
    for (int i = view.pin ? -1 : 0; i < pins.count; i++) {
        const MapHint* h = i < 0 ? view.pin : &pins.hint[i];
        if (i >= 0 && h == view.pin) {
            continue;
        }
        int x, y, size, k = g_FullMapView.scale;
        if (!MapHints_PinRect(&g_FullMapView, h, &x, &y, &size)) {
            continue;
        }
        if (g_GpuUsage.tile + 2 > MAX_TILE_COUNT) {
            break;
        }
        const u8* c = colors[h == view.pin && (g_MapCursorTimer & 16)
                                 ? MAP_HINTS_KINDS : h->kind];
        PinTile(x + k, y + k, size - 2 * k, c[0], c[1], c[2]);
        PinTile(x, y, size, 16, 12, 32);
    }
}
