// SPDX-License-Identifier: AGPL-3.0-or-later
// Session state stays outside the rewind range. A game save holds only the
// playthrough id (saturn_items.c).
#include <game.h>
#include "pc.h"
#include "dra_bss.h"
#include "castle_view.h"
#include "map_hints.h"
#include "corridor.h"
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
static MapHintView view;
static FullMapArrows arrows;

static MapHintSet pins;
// The picture waiting to be saved: the room as it was when the map opened
// (shotReady), or the frame a request from play takes on the next vblank.
static MapHint shot;
static unsigned char room[MAP_HINTS_PIC_W * MAP_HINTS_PIC_H * 4];
static int createdId = -1; // the pin made from the shot of this map opening
static bool shotReady, uncover, requested, writable;
// The copy of the room frame on the GPU, from map open to map close.
static GLuint shotRb, shotFbo;
static int shoot; // presents left until the frame of the map-open step shows
static int loadedId = -1; // the pin whose picture the viewer holds
static char folder[64];
// The id of the playthrough, in the save tail (saturn_items.c). Zeros: none.
u8 g_Playthrough[8];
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
    char player[16], dir[64];
    snprintf(player, sizeof(player), "p%d", (int)g_PlayableCharacter);
    MapHints_Folder(dir, sizeof(dir), player,
                    (const unsigned char*)g_Status.saveName, g_Playthrough);
    if (strcmp(folder, dir)) {
        if (requested) {
            requested = false;
            Failed();
        }
        view = (MapHintView){0};
        shotReady = false;
        shoot = 0;
        loadedId = -1;
        strcpy(folder, dir);
        LoadIndex();
    }
}

// Not from rand() or g_randomNext: the game must run the same.
void MapHints_NewPlaythrough(void) {
    for (int i = 0; i < 8; i += 4) {
        u32 r = SDL_rand_bits() | 1; // never all zeros
        memcpy(g_Playthrough + i, &r, 4);
    }
}

// Before a card write. A save without an id gets one and takes a copy of the
// pins of its old name folder, which stays.
void MapHints_OnSave(void) {
    static const u8 none[8];
    if (memcmp(g_Playthrough, none, 8) || Replay_IsPlaying()) {
        return;
    }
    CheckFolder();
    if (!writable) {
        return; // unreadable now: try again at the next save
    }
    MapHints_NewPlaythrough();
    char dir[64];
    MapHints_Folder(dir, sizeof(dir), "", none, g_Playthrough);
    if (pins.count &&
        (!SDL_CreateDirectory(dir) || !MapHints_CopyFolder(&pins, folder, dir))) {
        fprintf(stderr, "[hints] %s not copied to %s\n", folder, dir);
        memset(g_Playthrough, 0, sizeof(g_Playthrough));
        Failed();
    }
}

// The pin of the hero's place now. 0 where there is no map.
static bool Here(MapHint* h) {
    if (g_GameState != Game_Play || !g_canRevealMap || g_StageId == STAGE_ST0) {
        return false;
    }
    *h = (MapHint){
        .inverted = !!(g_StageId & STAGE_INVERTEDCASTLE_FLAG),
        .cx = g_Tilemap.left + (Corridor_MapX() >> 8),
        .cy = g_Tilemap.top + (g_PlayerY >> 8),
        .px = Corridor_MapX() & 255, .py = g_PlayerY & 255,
        .stage = g_StageId,
        .room = g_LastRoom.active && g_LastRoom.stage == g_StageId ? g_LastRoom.room : 0,
        .game_time = g_Status.timerHours * 3600LL +
                     g_Status.timerMinutes * 60 + g_Status.timerSeconds,
        .wall_time = time(NULL),
    };
    return MapHints_InRange(h->cx, 0, MAP_HINTS_CELLS - 1) &&
           MapHints_InRange(h->cy, 0, MAP_HINTS_CELLS - 1);
}

// A new hint in a cell with a hint replaces it, so a full set still has room.
static bool Full(const MapHint* h) {
    bool replaces = false;
    for (int i = 0; i < pins.count; i++) {
        replaces |= MapHints_SameCell(&pins.hint[i], h);
    }
    if ((pins.count < MAP_HINTS_MAX || replaces) &&
        pins.next_id <= MAP_HINTS_ID_MAX) {
        return false;
    }
    Notify(MAP_HINT_FULL, "No free hints");
    return true;
}

void MapHints_Request(void) {
    MapHint h;
    if (!Here(&h)) {
        Notify(MAP_HINT_NO_MAP, "No map here");
        return;
    }
    if (requested || Replay_IsPlaying() || Rewind_Busy() ||
        g_GameEngineStep != Engine_Normal || !FullMap_FadeIdle()) {
        Failed();
        return;
    }
    CheckFolder();
    if (!writable) {
        Failed();
        return;
    }
    if (Full(&h)) {
        return;
    }
    RecordingWarning();
    shot = h;
    requested = true;
}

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

static void TakePicture(bool wait);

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
    TakePicture(true); // no open file is replaced or removed below
    SDL_Surface* image = SDL_CreateSurfaceFrom(
        h->w, h->h, SDL_PIXELFORMAT_RGBA32, room, h->w * 4);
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
        // One hint per cell: the new one replaces the old ones of its cell.
        static MapHintSet before;
        before = pins;
        MapHints_RemoveCell(&pins, h, -1);
        if (MapHints_Add(&pins, h) >= 0 && MapHints_WriteFile(&pins, folder)) {
            for (int i = 0; i < before.count; i++) {
                if (MapHints_SameCell(&before.hint[i], h)) {
                    char old[96];
                    PicturePath(old, before.hint[i].id);
                    remove(old);
                }
            }
            return true;
        }
        pins = before;
    }
    if (io) {
        remove(path);
    }
    return false;
}

static bool SetAspect(MapHint* h, int width, int height) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    int gcd = MapHints_Gcd(width, height);
    h->aspect_w = width / gcd;
    h->aspect_h = height / gcd;
    return h->aspect_w <= MAP_HINTS_ASPECT_MAX && h->aspect_h <= MAP_HINTS_ASPECT_MAX;
}

static void ReleaseShot(void) {
    shoot = 0;
    shotReady = false;
    if (shotFbo) {
        glDeleteFramebuffers(1, &shotFbo);
        glDeleteRenderbuffers(1, &shotRb);
        shotFbo = shotRb = 0;
    }
}

// In the present callback: the window holds the frame before the swap. Scales
// it into a small renderbuffer. No read to the CPU here.
static void CopyShot(void) {
    int winW, winH;
    SDL_Window* window = SDL_GL_GetCurrentWindow();
    if (!window || !SDL_GetWindowSizeInPixels(window, &winW, &winH)) {
        return;
    }
    PsyzRect p = Psyz_VideoGetPresentArea();
    if (!Wide_GetScale()) { // non-native paths fit the window (glitch_ring.c)
        p = (PsyzRect){0, 0, winW, winH};
    }
    int x0 = p.sx > 0 ? p.sx : 0, x1 = p.ex < winW ? p.ex : winW;
    int y0 = p.sy > 0 ? p.sy : 0, y1 = p.ey < winH ? p.ey : winH;
    if (!SetAspect(&shot, x1 - x0, y1 - y0) ||
        !MapHints_FitPicture(x1 - x0, y1 - y0, &shot.w, &shot.h)) {
        return;
    }
    Uint64 start = SDL_GetTicksNS();
    GLint read, draw, renderbuffer;
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &renderbuffer);
    glDisable(GL_SCISSOR_TEST);
    while (glGetError() != GL_NO_ERROR) {
    }
    glGenRenderbuffers(1, &shotRb);
    glGenFramebuffers(1, &shotFbo);
    glBindRenderbuffer(GL_RENDERBUFFER, shotRb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, shot.w, shot.h);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, shotFbo);
    glFramebufferRenderbuffer(
        GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, shotRb);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    bool complete = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) ==
                    GL_FRAMEBUFFER_COMPLETE;
    if (complete) { // flipped: the read back gets the top row first
        glBlitFramebuffer(x0, winH - y1, x1, winH - y0, 0, shot.h, shot.w, 0,
                          GL_COLOR_BUFFER_BIT, GL_LINEAR);
    }
    shotReady = complete && glGetError() == GL_NO_ERROR;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)read);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)draw);
    glBindRenderbuffer(GL_RENDERBUFFER, (GLuint)renderbuffer);
    if (scissor) {
        glEnable(GL_SCISSOR_TEST);
    }
    fprintf(stderr, "[hints] copy %dx%d -> %dx%d in %llu us, %s\n", x1 - x0,
            y1 - y0, shot.w, shot.h,
            (unsigned long long)((SDL_GetTicksNS() - start) / 1000),
            shotReady ? "ok" : "failed");
}

// The copy into room[], for the PNG.
static bool ReadShot(void) {
    Uint64 start = SDL_GetTicks();
    GLint read, pack, alignment, length;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack);
    glGetIntegerv(GL_PACK_ALIGNMENT, &alignment);
    glGetIntegerv(GL_PACK_ROW_LENGTH, &length);
    while (glGetError() != GL_NO_ERROR) {
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, shotFbo);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glReadPixels(0, 0, shot.w, shot.h, GL_RGBA, GL_UNSIGNED_BYTE, room);
    bool ok = glGetError() == GL_NO_ERROR;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)read);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)pack);
    glPixelStorei(GL_PACK_ALIGNMENT, alignment);
    glPixelStorei(GL_PACK_ROW_LENGTH, length);
    for (int i = 0; i < shot.w * shot.h; i++) {
        room[i * 4 + 3] = 255; // the window's alpha is not the picture's
    }
    fprintf(stderr, "[hints] read %dx%d in %llu ms, %s\n", shot.w, shot.h,
            (unsigned long long)(SDL_GetTicks() - start), ok ? "ok" : "failed");
    return ok;
}

// A request from play: reads the displayed game frame into room[], shrunk;
// sets the sizes of *h.
static bool Grab(MapHint* h) {
    int w = 0, ht = 0;
    PsyzRect p = Psyz_VideoGetPresentArea();
    // Psyz blits the whole canvas into this rectangle, even when its
    // edges are outside the window. Do not clip it to the display.
    if (!SetAspect(h, p.ex - p.sx, p.ey - p.sy)) {
        return false;
    }
    Uint64 start = SDL_GetTicks();
    unsigned char* rgb = Psyz_VideoAllocCapturedFrame(&w, &ht);
    Uint64 readMs = SDL_GetTicks() - start;
    bool ok = rgb && w > 0 && ht > 0 &&
              MapHints_Shrink(rgb, w, ht, room, &h->w, &h->h);
    free(rgb);
    fprintf(stderr, "[hints] read %dx%d in %llu ms, %s\n", w, ht,
            (unsigned long long)readMs, ok ? "ok" : "failed");
    return ok;
}

static bool Save(MapHint* h) {
    Uint64 start = SDL_GetTicks();
    bool saved = SavePicture(h);
    fprintf(stderr, "[hints] write %dx%d in %llu ms, %s\n", h->w, h->h,
            (unsigned long long)(SDL_GetTicks() - start), saved ? "ok" : "failed");
    if (!saved) {
        Failed();
    }
    return saved;
}

static void OnPresent(void);
static PsyzOverlayFrameCB previousPresent;

static void HookPresent(void) {
    static bool hooked;
    if (!hooked) {
        previousPresent = Psyz_OverlayFrameCB(OnPresent);
        hooked = true;
    }
}

// Called in the step that opens the map, before the map draws. clean: no screen
// fade ran in this step. A main loop turn is: build the frame, present (VSync),
// PutDispEnv, DrawOTag, PortMenu_Present. So the present in a turn shows the
// frame built one turn before: the present of this turn shows the previous
// frame, the next one the frame built now. The port overlay is the last one
// submitted, whatever the frame: it stays empty until the copy
// (MapHints_Quiet).
void MapHints_MapOpening(bool clean) {
    ReleaseShot();
    createdId = -1;
    if (!clean) {
        fprintf(stderr, "[hints] screen fade at map open, no picture\n");
    } else if (!Replay_IsPlaying() && !Rewind_Busy() && Here(&shot)) {
        CheckFolder();
        HookPresent();
        shoot = 2;
    }
}

bool MapHints_Quiet(void) { return shoot > 0; }

void MapHints_OnFrame(void) {
    if (g_GameState == Game_Play) {
        CheckFolder();
    }
    bool map = g_GameState == Game_Play && g_GameEngineStep == Engine_Map &&
               !Replay_IsPlaying() && !Rewind_Busy();
    if (!map) {
        ReleaseShot();
        createdId = -1;
        arrows = (FullMapArrows){0};
    }
    if (!map || g_WarpMapCursor[0]) {
        view = (MapHintView){0};
    }
    if (!requested) {
        return;
    }
    requested = false;
    if (g_GameState != Game_Play || Replay_IsPlaying() || Rewind_Busy() ||
        g_GameEngineStep != Engine_Normal || !FullMap_FadeIdle() || !Grab(&shot)) {
        Failed();
        return;
    }
    Save(&shot);
}

// The late overlay has already drawn the background and the two text lines.
// Upload only the selected picture. Psyz still owns the context and bindings.
static GLuint texture, framebuffer;
static int pictureW, pictureH, dst[4], presents;
static bool upload;

static void OnPresent(void) {
    if (previousPresent) {
        previousPresent();
    }
    TakePicture(false);
    if (shoot && !--shoot) {
        CopyShot(); // before the preview blit
    }
    if (!presents || !view.pin || !pictureW || PortMenu_IsOpen()) {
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
        loadedId = -1; // load the picture again
    }
}

bool MapHints_PictureReady(void) { return pictureW != 0; }

void MapHints_SetPictureRect(int x, int y, int w, int h) {
    dst[0] = x;
    dst[1] = y;
    dst[2] = w;
    dst[3] = h;
    presents = 2;
}

// A thread decodes the PNG (70-127 ms on the Switch) into pixels[]; OnPresent
// takes the result. pictureW is 0 while it runs, so nothing else reads pixels[].
// The newest request wins (a count, not the pin id: ids repeat).
static SDL_Thread* decoder;
static SDL_AtomicInt decoded;
static bool decoding;
static int wanted, job; // picture requests: the newest, the thread's
static int jobW, jobH;  // 0: no picture
static char jobPath[96];

static int DecodePicture(void* unused) {
    (void)unused;
    SDL_Surface* image = SDL_LoadPNG(jobPath);
    jobW = 0;
    if (image && MapHints_InRange(image->w, 1, MAP_HINTS_PIC_W) &&
        MapHints_InRange(image->h, 1, MAP_HINTS_PIC_H) &&
        SDL_ConvertPixels(image->w, image->h, image->format, image->pixels,
                          image->pitch, SDL_PIXELFORMAT_RGBA32, pixels,
                          image->w * 4)) {
        jobW = image->w;
        jobH = image->h;
    }
    SDL_DestroySurface(image);
    SDL_SetAtomicInt(&decoded, 1);
    return 0;
}

static void StartDecode(void) {
    job = wanted;
    PicturePath(jobPath, loadedId);
    SDL_SetAtomicInt(&decoded, 0);
    decoding = true;
#ifndef __EMSCRIPTEN__
    decoder = SDL_CreateThread(DecodePicture, "hint picture", NULL);
#endif
    if (!decoder) {
        DecodePicture(NULL);
    }
}

// wait: a frame-hash run and DeletePin take the result at once
static void TakePicture(bool wait) {
    while (decoding && (wait || SDL_GetAtomicInt(&decoded))) {
        SDL_WaitThread(decoder, NULL); // NULL: no thread
        decoder = NULL;
        decoding = false;
        if (job != wanted) {
            StartDecode();
        } else if (jobW) {
            pictureW = jobW;
            pictureH = jobH;
            upload = true;
        }
    }
}

void MapHints_Shutdown(void) {
    if (decoding) {
        SDL_WaitThread(decoder, NULL);
        decoder = NULL;
        decoding = false;
    }
}

static void LoadPicture(void) {
    static int hashRun = -1;
    HookPresent();
    if (view.pin->id == loadedId) {
        return; // the texture or pixels[] hold it
    }
    loadedId = view.pin->id;
    pictureW = presents = 0;
    wanted++;
    if (hashRun < 0) {
        hashRun = SDL_getenv("PSYZ_FRAME_HASH") != NULL;
    }
    if (!decoding) { // else TakePicture starts the newest when this one ends
        StartDecode();
    }
    if (hashRun) {
        TakePicture(true); // the same frames in each run
    }
}

static bool Allowed(void) {
    return g_GameState == Game_Play && g_GameEngineStep == Engine_Map &&
           !g_WarpMapCursor[0] && !PortMenu_IsOpen() && !Replay_IsPlaying() &&
           !Rewind_Busy() && g_canRevealMap;
}

static bool Shown(const MapHint* h) {
    return MapHints_Shown(h, g_FullMapView.inverted, g_CastleMap);
}

static void SelectPin(int id) {
    view.pin = NULL;
    view.ask = false;
    for (int i = 0; i < pins.count; i++) {
        const MapHint* h = &pins.hint[i];
        if (h->id == id && Shown(h)) {
            view.pin = h;
            MapHints_Follow();
            uncover = true;
            PERF_PART(PERF_SUB_MAPPIC, LoadPicture());
            return;
        }
    }
    view.open = false;
}

static int Next(int dir) {
    if (!view.pin) { // nothing selected: the pin nearest the hero first
        int cx = g_Tilemap.left + (Corridor_MapX() >> 8);
        int cy = g_Tilemap.top + (g_PlayerY >> 8);
        int id = -1, bd = 0;
        for (int i = 0; i < pins.count; i++) {
            const MapHint* h = &pins.hint[i];
            int d = (h->cx - cx) * (h->cx - cx) + (h->cy - cy) * (h->cy - cy);
            if (Shown(h) && (id < 0 || d < bd || (d == bd && h->id < id))) {
                id = h->id;
                bd = d;
            }
        }
        return id;
    }
    return MapHints_Next(&pins, view.pin ? view.pin->id : -1, dir,
                         g_FullMapView.inverted, g_CastleMap);
}

// The D-pad: the jump of the warp map (FullMap_Jump) over the shown pins,
// from the selected pin, else from the hero's cell. Nothing selected
// and none that way: the first pin. Pins of one cell: L1/R1 reaches the others.
static void JumpPin(unsigned dir) {
    short cell[MAP_HINTS_MAX][2];
    int id[MAP_HINTS_MAX], n = 0;
    int ux = dir & PAD_LEFT ? -1 : dir & PAD_RIGHT ? 1 : 0;
    int uy = ux ? 0 : dir & PAD_UP ? -1 : 1;
    int cx = view.pin ? view.pin->cx
                      : g_Tilemap.left + (Corridor_MapX() >> 8);
    int cy = view.pin ? view.pin->cy : g_Tilemap.top + (g_PlayerY >> 8);
    for (int i = 0; i < pins.count; i++) {
        if (Shown(&pins.hint[i])) {
            cell[n][0] = pins.hint[i].cx;
            cell[n][1] = pins.hint[i].cy;
            id[n++] = pins.hint[i].id;
        }
    }
    int best = FullMap_Jump(cell, n, cx, cy, ux, uy);
    if (best >= 0) {
        SelectPin(id[best]);
    } else if (!view.pin) {
        SelectPin(Next(1));
    }
}

void MapHints_Follow(void) {
    if (view.pin) {
        CastleView_Follow(view.pin->cx + view.pin->px / 256.f,
                          view.pin->cy + view.pin->py / 256.f);
        FullMap_FollowRoom(&g_FullMapView, view.pin->cx, view.pin->cy);
    }
}

static void DeletePin(void) {
    int id = view.pin->id, next = id;
    MapHint cell = *view.pin;
    static MapHintSet before;
    char path[96];
    // the next hint of another cell (the cell is cleared whole)
    for (int k = 0; k < pins.count; k++) {
        next = MapHints_Next(&pins, next, 1, g_FullMapView.inverted, g_CastleMap);
        const MapHint* n = NULL;
        for (int i = 0; i < pins.count; i++) {
            if (pins.hint[i].id == next) {
                n = &pins.hint[i];
            }
        }
        if (!n || !MapHints_SameCell(n, &cell)) {
            break;
        }
    }
    before = pins;
    PicturePath(path, id);
    TakePicture(true); // an open file cannot be renamed on the Switch
    view.ask = false;
    // Keep the picture recoverable until the updated index is on disk.
    char tmp[96];
    snprintf(tmp, sizeof(tmp), "%s/delete.tmp", folder);
    bool moved = writable && rename(path, tmp) == 0;
    if (!writable || (!moved && errno != ENOENT)) {
        Failed();
        return;
    }
    MapHints_RemoveCell(&pins, &cell, -1);
    if (!MapHints_WriteFile(&pins, folder)) {
        if (moved) rename(tmp, path);
        LoadIndex();
        Failed();
        next = id;
    } else {
        if (moved) remove(tmp);
        for (int i = 0; i < before.count; i++) { // pictures of the other pins
            if (before.hint[i].id != id &&
                MapHints_SameCell(&before.hint[i], &cell)) {
                PicturePath(path, before.hint[i].id);
                remove(path);
            }
        }
    }
    SelectPin(next);
}

bool MapHints_Busy(void) { return view.open; }

const MapHintSet* MapHints_All(void) { return &pins; }

// West on the map: saves the room picture taken when the map opened. One pin
// per opening; a second press selects it again.
static void SetHint(void) {
    for (int i = 0; i < pins.count; i++) {
        if (pins.hint[i].id == createdId) {
            SelectPin(createdId);
            return;
        }
    }
    if (!shotReady) {
        return; // no picture of this opening: the bar does not offer it
    }
    if (!writable) {
        Failed();
        return;
    }
    if (Full(&shot)) {
        return;
    }
    RecordingWarning();
    if (!ReadShot()) {
        Failed();
        return;
    }
    MapHint h = shot;
    if (Save(&h)) {
        createdId = pins.hint[pins.count - 1].id;
        SelectPin(createdId);
    }
}

void MapHints_UncoverPin(int right, int bottom) {
    int x, y, size;
    // once per selection, so the stick can still pan; no pan at zoom 1x
    if (!uncover || !view.pin) {
        return;
    }
    uncover = false;
    if (MapHints_PinRect(&g_FullMapView, view.pin, &x, &y, &size) &&
        x < right && y < bottom) {
        FullMap_Pan(&g_FullMapView, right - x, 0);
        if (MapHints_PinRect(&g_FullMapView, view.pin, &x, &y, &size) &&
            x < right && y < bottom) {
            FullMap_Pan(&g_FullMapView, 0, bottom - y);
        }
    }
}

// 1: the press was used here and the map stays; 0: the map may close on it.
int MapHints_MapStep(void) {
    if (!Allowed()) {
        return 0;
    }
    u16 tap = g_pads[0].tapped;
    unsigned dir = FullMap_Arrows(
        &arrows,
        g_pads[0].pressed & (PAD_LEFT | PAD_RIGHT | PAD_UP | PAD_DOWN));
    u16 confirm = PortMenu_ConfirmEast() ? PAD_CIRCLE : PAD_CROSS;
    u16 back = PortMenu_ConfirmEast() ? PAD_CROSS : PAD_CIRCLE;
    if (tap & (PAD_START | PAD_SELECT | back)) {
        if (view.ask && (tap & back)) {
            view.ask = false;
            return 1;
        }
        view.ask = false;
        if (view.open) {
            view.open = false;
            return 1;
        }
        return 0;
    }
    if (tap & PAD_TRIANGLE) { // north: delete the selected pin, else close
        if (!view.pin) {
            return 0;
        }
        if (view.ask) {
            RecordingWarning();
            DeletePin();
        } else {
            view.ask = true;
        }
        return 1;
    }
    if (tap & (PAD_L1 | PAD_R1)) {
        SelectPin(Next(tap & PAD_L1 ? -1 : 1));
    } else if (dir) {
        JumpPin(dir);
    } else if (!view.open && (tap & PAD_SQUARE)) { // west
        view.ask = false;
        SetHint();
    } else if (!view.open && (tap & confirm)) {
        view.ask = false;
        if (!view.pin) {
            SelectPin(Next(1)); // the bar offers Open before any L1/R1
        }
        if (view.pin) {
            RecordingWarning();
            view.open = true;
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
    view.can_set = shotReady;
    for (int i = 0; i < pins.count; i++) {
        const MapHint* h = &pins.hint[i];
        if (Shown(h)) {
            view.total++;
            if (view.pin && MapHints_Before(h, view.pin)) {
                view.number++;
            }
        }
    }
    return &view;
}

static void PinTile(int x, int y, int w, int h, const u8* c) {
    TILE* tile = &g_CurrentBuffer->tiles[g_GpuUsage.tile++];
    SetTile(tile);
    SetSemiTrans(tile, false);
    setRGB0(tile, c[0], c[1], c[2]);
    setXY0(tile, x, y);
    setWH(tile, w, h);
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
        if (!Shown(h) ||
            !MapHints_PinRect(&g_FullMapView, h, &x, &y, &size)) {
            continue;
        }
        if (g_GpuUsage.tile + 4 > MAX_TILE_COUNT) {
            break;
        }
        if (h == view.pin) { // a blinking square with a dark rim
            static const u8 rim[] = {16, 12, 32};
            const u8* c = colors[g_MapCursorTimer & 16 ? MAP_HINTS_KINDS
                                                       : h->kind];
            PinTile(x + k, y + k, size - 2 * k, size - 2 * k, c);
            PinTile(x, y, size, size, rim);
        } else { // an outline: the room keeps its map colour
            const u8* c = colors[h->kind];
            PinTile(x, y, size, k, c);
            PinTile(x, y + size - k, size, k, c);
            PinTile(x, y + k, k, size - 2 * k, c);
            PinTile(x + size - k, y + k, k, size - 2 * k, c);
        }
    }
}
