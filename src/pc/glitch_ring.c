// SPDX-License-Identifier: AGPL-3.0-or-later
// Two rings of recent frames for bug reports, from one GL readback:
// - the PNG ring (C96): 60 PNGs, one per 0.5 s, saved to recordings/glitch_*/;
// - the bug ring (C108): album_ring_secs at album_ring_fps, RGB565 at the
//   logical size in RAM, saved as one file recordings/ring_*.bin with the
//   debug values of every frame. tools/pc/ring_decode.py unpacks it.
#include <game.h>
#include "glitch_ring.h"
#include "pc.h"
#include <SDL3/SDL.h>
#ifndef __SWITCH__
#include <psyz/input.h>
#endif
#include <psyz/overlay.h>
#include <psyz/video.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <glad/glad.h>
#else
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <unistd.h>
#endif

enum {
    FRAME_COUNT = 60,
    SAMPLE_MS = 500,
    FRAME_W = 960,
    FRAME_H = 540,
    PIXEL_BYTES = FRAME_W * FRAME_H * 4,
    PNG_BYTES = PIXEL_BYTES + 64 * 1024,
    RING_BYTES = 6 * 1024 * 1024,
    // bug ring: a frame fits 432x240 (16:9 at 240 lines), 2 bytes a pixel
    BUG_W = 432,
    BUG_H = 240,
    BUG_SLOT = BUG_W * BUG_H * 2,
    BUG_BUDGET = 48 * 1024 * 1024, // Switch 1: under 50 MB
};

enum Job { IDLE, COLLECT, SAVE };
// The steps of a capture, timed for info.txt: the GL calls on the render
// thread, then the copy out of the mapped PBO on the worker.
enum Step { T_BLIT, T_READ, T_MAP, T_UNMAP, T_COPY, STEPS };

// One frame of the bug ring file. Little endian: every target is.
typedef struct {
    Uint32 frame; // g_Timer
    Uint32 ms;    // SDL_GetTicks
    Sint32 player_x, player_y; // stage pixels
    Sint32 camera_x, camera_y; // g_Tilemap scroll
    Uint16 w, h;
    Sint16 room, cell_x, cell_y; // -1 outside the game
    Uint8 stage, inverted;
    Uint8 game_state, engine_step; // g_GameState, g_GameEngineStep (v2)
    Uint16 pad; // pad 1 pressed word if the v2 header has the PAD1 tag
    char stage_name[8], aspect[8], character[8], lang[8];
} RingRecord;
_Static_assert(sizeof(RingRecord) == 72, "tools/pc/ring_decode.py RECORD");

typedef struct {
    char magic[8]; // "SOTNRING"
    Uint32 version, header_bytes, record_bytes;
    Uint16 fps, count, max_w, max_h;
    Uint32 format;     // 1: RGB565, w * h pixels after each record
    Uint32 capture_us; // game thread time per readback
    char game_version[32], platform[16];
} RingHeader;
_Static_assert(sizeof(RingHeader) == 84, "tools/pc/ring_decode.py HEADER");

typedef struct {
    Uint64 time;
    int w, h;
    bool png, bug;
    RingRecord meta;
} Sample;

typedef struct {
    Sample sample;
    Uint64 offset;
    size_t bytes;
} RingFrame;

typedef struct {
    Uint64 time;
    SDL_Time wall;
    unsigned stage;
    int room, x, y, aspect;
    bool home, persistent_pbo;
    Uint64 presents, shots, readback_ns, worst_ns;
    Uint64 step_ns[STEPS], step_n[STEPS], step_max[STEPS];
} SaveRequest;

extern int g_Lang;
static const char* sotn_version;

static Uint8 *pixels, *png, *ring;
static size_t ring_capacity;
static SDL_IOStream* png_io;
static SDL_Surface* surface;
static RingFrame frames[FRAME_COUNT];
static unsigned oldest, count;
static Uint64 write_offset, encoded, encode_ns;
static Sample png_sample; // the frame in pixels, for the worker

static Uint8* bug;
static RingRecord* bug_meta;
static unsigned bug_slots, bug_oldest, bug_count, bug_fps;
static Uint64 next_bug, bug_period;

static SDL_Thread* worker;
static SDL_Semaphore* wake;
static SDL_AtomicInt job, stop;
static bool tried, save_pending, saving;
static int menu_presents;
static SaveRequest request;
static GlitchNotice reply, notice;
static Uint64 notice_until;

// A capture takes at least three presents. Each GL step starts only after
// the GPU signaled the fence of the step before (polled with timeout 0,
// never waited for): present N blits the window into the set's own
// renderbuffer, a later present reads it into the set's PBO, and a
// later one hands the PBO mapping to the worker. Each set stays busy until
// the worker has copied the pixels. A persistent mapping lasts until shutdown;
// the fallback maps and unmaps on every capture. The render thread never
// reads GPU memory. Three sets keep 30 fps captures while the worker spends
// ~60 ms on a PNG (Switch). The one FBO gets the set's renderbuffer before
// each blit and read: the driver tracks the renderbuffers, not the FBO.
enum { SETS = 3 };
enum { FREE, BLITTED, READ_ISSUED, READY, COLLECTING };
static GLuint fbo, color[SETS], pack[SETS];
static const Uint8* pack_map[SETS];
static GLsync fence[SETS];
static int step[SETS];
static Uint64 order[SETS]; // shots at the blit: the oldest set maps first
static bool used[SETS];    // the set did a capture: its GL work is warm
static bool fresh;         // this present touched a set that was not warm
static bool gl_saved;      // this present saved the GL state of the game
static GLint old_read_fb, old_draw_fb, old_pack;
static bool old_scissor;
static Sample samples[SETS];
static Sample collect;       // the mapped set's sample, for the worker
static const Uint8* mapped;  // the mapped PBO, read by the worker
static SDL_AtomicInt copied; // the worker is done with mapped
static bool gl_unavailable;
static Uint64 next_sample, presents, shots, readback_ns, worst_ns;
static Uint64 step_ns[STEPS], step_n[STEPS], step_max[STEPS];
static PsyzOverlayFrameCB previous_present;

static void Encode(void) {
    Uint64 start = SDL_GetTicksNS();
    Sample s = png_sample;
    size_t size = (size_t)s.w * s.h * 4;

    // The window's alpha channel is not part of the picture.
    for (size_t i = 3; i < size; i += 4) {
        pixels[i] = 255;
    }
    if (!surface || surface->w != s.w || surface->h != s.h) {
        SDL_DestroySurface(surface);
        surface = SDL_CreateSurfaceFrom(s.w, s.h, SDL_PIXELFORMAT_RGBA32,
                                        pixels, s.w * 4);
    }
    if (!surface || SDL_SeekIO(png_io, 0, SDL_IO_SEEK_SET) < 0 ||
        !SDL_SavePNG_IO(surface, png_io, false)) {
        return;
    }
    Sint64 bytes = SDL_TellIO(png_io);
    if (bytes <= 0 || (size_t)bytes >= PNG_BYTES || (size_t)bytes > ring_capacity) {
        return;
    }

    while (count == FRAME_COUNT ||
           (count && write_offset + bytes - frames[oldest].offset > ring_capacity)) {
        oldest = (oldest + 1) % FRAME_COUNT;
        count--;
    }
    size_t at = write_offset % ring_capacity;
    size_t first = SDL_min((size_t)bytes, ring_capacity - at);
    SDL_memcpy(ring + at, png, first);
    SDL_memcpy(ring, png + first, bytes - first);
    frames[(oldest + count++) % FRAME_COUNT] =
        (RingFrame){s, write_offset, (size_t)bytes};
    write_offset += bytes;
    encoded++;
    encode_ns += SDL_GetTicksNS() - start;
}

static int MakeDirectory(const char* path) {
#ifdef _WIN32
    return _mkdir(path);
#else
    return mkdir(path, 0777);
#endif
}

static void RemoveDirectory(const char* path) {
#ifdef _WIN32
    _rmdir(path);
#else
    rmdir(path);
#endif
}

static bool CreateFolder(char* path, size_t size) {
    if (!SDL_CreateDirectory("recordings")) {
        return false;
    }
    for (int i = 0; i < 60; i++) {
        SDL_DateTime dt;
        if (!SDL_TimeToDateTime(request.wall + i * (SDL_Time)SDL_NS_PER_SECOND,
                                &dt, true)) {
            return false;
        }
        snprintf(reply.folder, sizeof(reply.folder),
                 "glitch_%04d%02d%02d_%02d%02d%02d", dt.year, dt.month, dt.day,
                 dt.hour, dt.minute, dt.second);
        snprintf(path, size, "recordings/%s", reply.folder);
        if (!MakeDirectory(path)) {
            return true;
        }
        if (errno != EEXIST) {
            break;
        }
    }
    return false;
}

static bool WriteFrame(const char* path, const RingFrame* frame) {
    FILE* f = fopen(path, "wb");
    if (!f) {
        return false;
    }
    size_t at = frame->offset % ring_capacity;
    size_t first = SDL_min(frame->bytes, ring_capacity - at);
    bool ok = fwrite(ring + at, 1, first, f) == first &&
              fwrite(ring, 1, frame->bytes - first, f) == frame->bytes - first;
    return fclose(f) == 0 && ok;
}

static bool WriteInfo(const char* path) {
    FILE* f = fopen(path, "w");
    if (!f) {
        return false;
    }
    Sample last = frames[(oldest + count - 1) % FRAME_COUNT].sample;
    fprintf(f, "version=%s\nstage=0x%02X\nroom=%d\ncell=%d,%d\naspect=%s\n"
               "resolution=%dx%d\nframes=%u\n",
            sotn_version, request.stage, request.room, request.x, request.y,
            g_AspectNames[request.aspect], last.w, last.h, count);
    fprintf(f, "render_ms_per_capture=%.3f\nrender_ms_per_present=%.4f\n"
               "worker_ms_per_png=%.3f\nring_bytes=%zu\n",
            request.readback_ns / (1000000.0 * request.shots),
            request.readback_ns / (1000000.0 * request.presents),
            encode_ns / (1000000.0 * encoded), ring_capacity);
    fprintf(f, "ring_pbo_mode=%s\n",
            request.persistent_pbo ? "persistent" : "transient");
    // Ms per call of each step, and the worst present of the render thread.
    static const char* const steps[STEPS] = {"blit", "read", "map", "unmap",
                                             "worker_copy"};
    for (int i = 0; i < STEPS; i++) {
        fprintf(f, "ring_ms_%s=%.3f\n", steps[i],
                request.step_n[i]
                    ? request.step_ns[i] / (1000000.0 * request.step_n[i])
                    : 0.0);
        fprintf(f, "ring_max_ms_%s=%.3f\n", steps[i],
                request.step_max[i] / 1000000.0);
    }
    fprintf(f, "ring_ms_worst_present=%.3f\n", request.worst_ns / 1000000.0);
    for (unsigned i = 0; i < count; i++) {
        Sample s = frames[(oldest + i) % FRAME_COUNT].sample;
        fprintf(f, "%02u.png %+.3f s %dx%d\n", i,
                ((double)s.time - request.time) / 1000.0, s.w, s.h);
    }
    bool ok = !ferror(f);
    return fclose(f) == 0 && ok;
}

static void Save(void) {
    static char message[32];
    char dir[64], path[80];
    unsigned written = 0;
    bool ok = false;

    reply = (GlitchNotice){"No recent frames", GLITCH_W_NONE, 0, ""};
    if (!count) {
        return;
    }
    if (CreateFolder(dir, sizeof(dir))) {
        for (; written < count; written++) {
            snprintf(path, sizeof(path), "%s/%02u.png", dir, written);
            if (!WriteFrame(path, &frames[(oldest + written) % FRAME_COUNT])) {
                remove(path);
                break;
            }
        }
        if (written == count) {
            snprintf(path, sizeof(path), "%s/info.txt", dir);
            ok = WriteInfo(path);
            if (!ok) {
                remove(path);
            }
        }
        if (!ok) {
            while (written) {
                snprintf(path, sizeof(path), "%s/%02u.png", dir, --written);
                remove(path);
            }
            RemoveDirectory(dir);
        }
    }
    if (!ok) {
        reply = (GlitchNotice){"Glitch save failed", GLITCH_W_FAILED, 0, ""};
        fprintf(stderr, "[glitch] save failed\n");
        return;
    }
    snprintf(message, sizeof(message), "Saved %u frames", count);
    reply.message = message;
    reply.word = GLITCH_W_SAVED;
    reply.count = count;
    fprintf(stderr, "[glitch] %s: %u frames\n", dir, count);
}

// The bug ring, oldest frame first, as one file. False: nothing written.
static bool SaveRing(char* name, size_t size) {
    char final[64], path[72];
    SDL_DateTime dt;
    Uint64 start = SDL_GetTicksNS();
    size_t bytes = 0;

    if (!bug_count || !SDL_CreateDirectory("recordings")) {
        return false;
    }
    if (request.home) {
        snprintf(name, size, "ring_home.bin");
    } else if (SDL_TimeToDateTime(request.wall, &dt, true)) {
        snprintf(name, size, "ring_%04d%02d%02d_%02d%02d%02d.bin", dt.year,
                 dt.month, dt.day, dt.hour, dt.minute, dt.second);
    } else {
        return false;
    }
    // Write <name>.tmp, rename it after a good close: a cut write (the game
    // closed from HOME) never leaves a half file under the final name.
    snprintf(final, sizeof(final), "recordings/%s", name);
    snprintf(path, sizeof(path), "%s.tmp", final);
    FILE* f = fopen(path, "wb");
    if (!f) {
        return false;
    }
    setvbuf(f, NULL, _IOFBF, 1 << 20);
    // V2 readers use header_bytes and skip unknown header extensions.
    static const char pad_tag[] = "PAD1";
    RingHeader h = {
        .magic = "SOTNRING",
        .version = 2,
        .header_bytes = sizeof(RingHeader) + sizeof(pad_tag) - 1,
        .record_bytes = sizeof(RingRecord),
        .fps = bug_fps,
        .count = bug_count,
        .max_w = BUG_W,
        .max_h = BUG_H,
        .format = 1,
        .capture_us = request.shots
                          ? (Uint32)(request.readback_ns / request.shots / 1000)
                          : 0,
#ifdef __SWITCH__
        .platform = "switch",
#elif defined(_WIN32)
        .platform = "windows",
#else
        .platform = "linux",
#endif
    };
    snprintf(h.game_version, sizeof(h.game_version), "%s", sotn_version);
    bool ok = fwrite(&h, sizeof(h), 1, f) == 1 &&
              fwrite(pad_tag, sizeof(pad_tag) - 1, 1, f) == 1;
    for (unsigned i = 0; ok && i < bug_count; i++) {
        unsigned at = (bug_oldest + i) % bug_slots;
        const RingRecord* r = &bug_meta[at];
        size_t n = (size_t)r->w * r->h;
        ok = fwrite(r, sizeof(*r), 1, f) == 1 &&
             fwrite(bug + (size_t)at * BUG_SLOT, 2, n, f) == n;
        bytes += sizeof(*r) + n * 2;
    }
    ok = fclose(f) == 0 && ok;
    if (ok) {
        remove(final); // the rename on Windows does not replace
        ok = rename(path, final) == 0;
    }
    if (!ok) {
        remove(path);
        fprintf(stderr, "[glitch] %s: write failed\n", final);
        return false;
    }
    fprintf(stderr, "[glitch] %s: %u frames, %zu bytes, %.0f ms\n", final,
            bug_count, bytes + h.header_bytes,
            (SDL_GetTicksNS() - start) / 1000000.0);
    return true;
}

static void SaveAll(void) {
    static char message[32];
    char name[40];
    if (!request.home) {
        Save();
    }
    if (SaveRing(name, sizeof(name))) {
        snprintf(message, sizeof(message), "Saved %u frames", bug_count);
        reply = (GlitchNotice){message, GLITCH_W_SAVED, bug_count, ""};
        snprintf(reply.folder, sizeof(reply.folder), "%s", name);
    } else if (request.home || bug_count) {
        reply = (GlitchNotice){"Glitch save failed", GLITCH_W_FAILED, 0, ""};
    }
}

static void Collect(void);

static int Worker(void* unused) {
    (void)unused;
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
    for (;;) {
        SDL_WaitSemaphore(wake);
        int work = SDL_GetAtomicInt(&job);
        if (work == COLLECT) {
            Collect();
        } else if (work == SAVE) {
            SaveAll();
        }
        SDL_SetAtomicInt(&job, IDLE);
        if (SDL_GetAtomicInt(&stop)) {
            return 0;
        }
    }
}

static void FreeStorage(void) {
    if (wake) {
        SDL_DestroySemaphore(wake);
    }
    SDL_DestroySurface(surface);
    if (png_io) {
        SDL_CloseIO(png_io);
    }
    free(ring);
    free(png);
    free(pixels);
    free(bug);
    free(bug_meta);
    wake = NULL;
    surface = NULL;
    png_io = NULL;
    ring = png = pixels = bug = NULL;
    bug_meta = NULL;
    bug_slots = 0;
}

// The bug ring: the frames of album_ring_secs; a lower rate when the budget
// or the memory is short.
static void StartBugRing(void) {
    int secs = SDL_clamp(g_AlbumRingSecs, 1, 30);
    for (int fps = SDL_clamp(g_AlbumRingFps, 0, 60); fps > 0; fps /= 2) {
        size_t slots = (size_t)fps * secs + 1; // and the current frame
        if (slots * BUG_SLOT > BUG_BUDGET) {
            continue;
        }
        bug = malloc(slots * BUG_SLOT);
        bug_meta = malloc(slots * sizeof(RingRecord));
        if (bug && bug_meta) {
            bug_slots = slots;
            bug_fps = fps;
            bug_period = SDL_NS_PER_SECOND / fps;
            fprintf(stderr, "[glitch] bug ring %d fps x %d s: %u frames, "
                            "%.1f MB\n", fps, secs, bug_slots,
                    slots * (BUG_SLOT + sizeof(RingRecord)) / 1048576.0);
            return;
        }
        free(bug);
        free(bug_meta);
        bug = NULL;
        bug_meta = NULL;
    }
    if (g_AlbumRingFps > 0) {
        fprintf(stderr, "[glitch] bug ring: no memory\n");
    }
}

static bool StartWorker(void) {
    tried = true;
    pixels = malloc(PIXEL_BYTES);
    png = malloc(PNG_BYTES);
    for (size_t cap = RING_BYTES; !ring && cap >= RING_BYTES / 4; cap /= 2) {
        ring = malloc(cap);
        if (ring) {
            ring_capacity = cap;
        }
    }
    if (png) {
        png_io = SDL_IOFromMem(png, PNG_BYTES);
    }
    wake = SDL_CreateSemaphore(0);
    if (pixels && png_io && ring && wake) {
        worker = SDL_CreateThread(Worker, "glitch-ring", NULL);
    }
    if (!worker) {
        fprintf(stderr, "[glitch] could not start capture worker\n");
        FreeStorage();
        return false;
    }
    StartBugRing();
    return true;
}

static void Submit(enum Job work) {
    SDL_SetAtomicInt(&job, work);
    SDL_SignalSemaphore(wake);
}

static bool StartPackBuffers(void) {
    SDL_zeroa(pack_map);
    glGenBuffers(SETS, pack);
#ifndef _WIN32
    if (SDL_GL_ExtensionSupported("GL_EXT_buffer_storage")) {
        PFNGLBUFFERSTORAGEEXTPROC storage =
            (PFNGLBUFFERSTORAGEEXTPROC)SDL_GL_GetProcAddress("glBufferStorageEXT");
        if (storage) {
            // Coherent GPU writes are visible to the worker after the read fence.
            const GLbitfield access =
                GL_MAP_READ_BIT | GL_MAP_PERSISTENT_BIT_EXT | GL_MAP_COHERENT_BIT_EXT;
            for (int i = 0; i < SETS; i++) {
                glBindBuffer(GL_PIXEL_PACK_BUFFER, pack[i]);
                storage(GL_PIXEL_PACK_BUFFER, PIXEL_BYTES, NULL,
                        access | GL_CLIENT_STORAGE_BIT_EXT);
                pack_map[i] = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0,
                                              PIXEL_BYTES, access);
                if (!pack_map[i]) {
                    break;
                }
            }
            if (pack_map[SETS - 1]) {
                return true;
            }
            // Deleting the buffers releases any mappings and immutable storage.
            glDeleteBuffers(SETS, pack);
            SDL_zeroa(pack);
            SDL_zeroa(pack_map);
            while (glGetError() != GL_NO_ERROR) {
            }
            glGenBuffers(SETS, pack);
        }
    }
#endif
    for (int i = 0; i < SETS; i++) {
        glBindBuffer(GL_PIXEL_PACK_BUFFER, pack[i]);
        glBufferData(GL_PIXEL_PACK_BUFFER, PIXEL_BYTES, NULL, GL_STREAM_READ);
    }
    return glGetError() == GL_NO_ERROR;
}

static bool StartReadback(void) {
    glGenFramebuffers(1, &fbo);
    glGenRenderbuffers(SETS, color);
    if (!fbo || !color[0]) {
        return false;
    }
    GLint old;
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &old);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    bool ok = true;
    for (int i = 0; i < SETS; i++) {
        glBindRenderbuffer(GL_RENDERBUFFER, color[i]);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, FRAME_W, FRAME_H);
        glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                  GL_RENDERBUFFER, color[i]);
        ok = ok && glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) ==
                       GL_FRAMEBUFFER_COMPLETE;
    }
    glBindRenderbuffer(GL_RENDERBUFFER, (GLuint)old);
    return ok && StartPackBuffers();
}

// Save the game's GL state before the first ring GL call of a present;
// presents without ring GL work skip the glGet calls.
static void TouchGl(int set) {
    fresh |= !used[set];
    if (gl_saved) {
        return;
    }
    gl_saved = true;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &old_read_fb);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &old_draw_fb);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &old_pack);
    old_scissor = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);
    // Drop errors the game renderer left, so only our own calls count.
    while (glGetError() != GL_NO_ERROR) {
    }
}

static void RestoreGl(void) {
    if (!gl_saved) {
        return;
    }
    gl_saved = false;
    glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)old_pack);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)old_read_fb);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)old_draw_fb);
    if (old_scissor) {
        glEnable(GL_SCISSOR_TEST);
    }
}

// The set's renderbuffer in the FBO, bound to target.
static void BindSet(GLenum target, int set) {
    glBindFramebuffer(target, fbo);
    glFramebufferRenderbuffer(target, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,
                              color[set]);
}

// A fence after the set's GL step. On a GL error the sample is dropped and
// the set is free again.
static bool Fence(int set, int next) {
    fence[set] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (fence[set] && glGetError() == GL_NO_ERROR) {
        step[set] = next;
        return true;
    }
    if (fence[set]) {
        glDeleteSync(fence[set]);
        fence[set] = NULL;
    }
    step[set] = FREE;
    return false;
}

static void Timed(enum Step s, Uint64 start) {
    Uint64 ns = SDL_GetTicksNS() - start;
    step_ns[s] += ns;
    step_n[s]++;
    step_max[s] = SDL_max(step_max[s], ns);
}

// The values of the debug overlay (port_menu.c DrawOverlay) for this frame.
static void FillRecord(RingRecord* r) {
    static const char* const names[] = {"ALUCARD", "RICHTER", "MARIA",
                                        "MARIA_SS"};
    bool play = g_GameState == Game_Play;
    const char* stage = Castle_StageName(g_StageId);
    int x = PLAYER.posX.i.hi + g_Tilemap.scrollX.i.hi;
    int y = PLAYER.posY.i.hi + g_Tilemap.scrollY.i.hi;

    SDL_zerop(r);
    r->frame = g_Timer;
    r->ms = (Uint32)SDL_GetTicks();
    r->player_x = play ? x : 0;
    r->player_y = play ? y : 0;
    r->camera_x = play ? g_Tilemap.scrollX.i.hi : 0;
    r->camera_y = play ? g_Tilemap.scrollY.i.hi : 0;
    r->room = play ? PortMenu_Room() : -1;
    r->cell_x = play ? g_Tilemap.left + (x >> 8) : -1;
    r->cell_y = play ? g_Tilemap.top + (y >> 8) : -1;
    r->stage = g_StageId & 0xFF;
    r->inverted = (g_StageId & STAGE_INVERTEDCASTLE_FLAG) != 0;
    r->game_state = (Uint8)g_GameState;
    r->engine_step = (Uint8)g_GameEngineStep;
    r->pad = g_pads[0].pressed;
    if (stage[0] == '?') {
        snprintf(r->stage_name, sizeof(r->stage_name), "ST%02X", r->stage);
    } else {
        snprintf(r->stage_name, sizeof(r->stage_name), "%s", stage);
    }
    snprintf(r->aspect, sizeof(r->aspect), "%s", g_AspectNames[g_Aspect]);
    snprintf(r->character, sizeof(r->character), "%s",
             g_PlayableCharacter >= 0 && g_PlayableCharacter < 4
                 ? names[g_PlayableCharacter] : "?");
    snprintf(r->lang, sizeof(r->lang), "%s", g_Lang == 1 ? "uk" : g_Lang == 2 ? "es" : "en");
}

// Present N: blit the window into the set's rows of the renderbuffer.
static void TakeFrame(int set, Uint64 now, bool png_due, bool bug_due) {
    int win_w, win_h;
    SDL_Window* window = SDL_GL_GetCurrentWindow();
    if (!window || !SDL_GetWindowSizeInPixels(window, &win_w, &win_h)) {
        return;
    }
    PsyzRect p = Psyz_VideoGetPresentArea();
    PsyzRect frame = Psyz_VideoGetDrawArea();
    if (!Wide_GetScale() || g_IsMoviePlaying ||
        p.sx < 0 || p.sy < 0 || p.ex > win_w || p.ey > win_h) {
        // The video's non-native paths fit directly to the window.
        p = (PsyzRect){0, 0, win_w, win_h};
    }
    // The port overlay (minimap, debug lines, PAD) sits at the window edges,
    // also over the bars of a 4:3 view or a small SCALE: record the whole
    // window. A game row stays a recorded row while the size allows; a frame
    // only for the bug ring is blitted at its slot size.
    const int pic_h = p.ey - p.sy, rows = frame.ey - frame.sy;
    const int max_w = png_due ? FRAME_W : BUG_W;
    const int max_h = png_due ? FRAME_H : BUG_H;
    p = (PsyzRect){0, 0, win_w, win_h};
    if (win_w <= 0 || win_h <= 0 || pic_h <= 0 || rows <= 0) {
        return;
    }
    int h = SDL_min(rows * win_h / pic_h, SDL_min(win_h, max_h));
    h = SDL_min(h, max_w * win_h / win_w);
    int w = (win_w * h + win_h / 2) / win_h;
    if (w <= 0 || h <= 0 || w > FRAME_W) {
        return;
    }

    TouchGl(set);
    if (!fbo && !StartReadback()) {
        gl_unavailable = true;
        fprintf(stderr, "[glitch] GL readback unavailable\n");
        return;
    }
    Uint64 start = SDL_GetTicksNS();
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    BindSet(GL_DRAW_FRAMEBUFFER, set);
    // Flip the output while scaling it down to the logical frame size.
    glBlitFramebuffer(p.sx, win_h - p.ey, p.ex, win_h - p.sy,
                      0, h, w, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    if (Fence(set, BLITTED)) {
        order[set] = shots;
        samples[set] = (Sample){now, w, h, png_due, bug_due};
        if (bug_due) {
            FillRecord(&samples[set].meta);
        }
    }
    shots++;
    Timed(T_BLIT, start);
}

// The blit is done: read the set's renderbuffer into its PBO.
static void ReadSet(int set) {
    TouchGl(set);
    Uint64 start = SDL_GetTicksNS();
    BindSet(GL_READ_FRAMEBUFFER, set);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, pack[set]);
    glReadPixels(0, 0, samples[set].w, samples[set].h, GL_RGBA,
                 GL_UNSIGNED_BYTE, NULL);
    Fence(set, READ_ISSUED);
    Timed(T_READ, start);
}

// RGBA8 to RGB565 into the next bug ring slot, shrunk to fit BUG_W x BUG_H.
static void PackBugFrame(const Uint8* src, const Sample* sample) {
    int sw = sample->w, sh = sample->h;
    int dh = SDL_min(sh, BUG_H), dw = sw * dh / sh;
    if (dw > BUG_W) {
        dw = BUG_W;
        dh = sh * BUG_W / sw;
    }
    unsigned at;
    if (bug_count == bug_slots) {
        at = bug_oldest;
        bug_oldest = (bug_oldest + 1) % bug_slots;
    } else {
        at = (bug_oldest + bug_count++) % bug_slots;
    }
    Uint16* d = (Uint16*)(bug + (size_t)at * BUG_SLOT);
    for (int y = 0; y < dh; y++) {
        const Uint8* row = src + (size_t)(dh == sh ? y : y * sh / dh) * sw * 4;
        for (int x = 0; x < dw; x++) {
            const Uint8* p = row + (dw == sw ? x : x * sw / dw) * 4;
            *d++ = (Uint16)((p[0] >> 3) << 11 | (p[1] >> 2) << 5 | p[2] >> 3);
        }
    }
    bug_meta[at] = sample->meta;
    bug_meta[at].w = (Uint16)dw;
    bug_meta[at].h = (Uint16)dh;
}

// Worker: copy the mapped PBO once, in order, to pixels (it is free: the
// job was IDLE), then pack the bug frame and encode the PNG from the copy.
static void Collect(void) {
    Uint64 start = SDL_GetTicksNS();
    Sample s = collect;
    SDL_memcpy(pixels, mapped, (size_t)s.w * s.h * 4);
    SDL_SetAtomicInt(&copied, 1);
    if (s.bug) {
        PackBugFrame(pixels, &s);
    }
    Timed(T_COPY, start);
    if (s.png) {
        png_sample = s;
        Encode();
    }
}

// The read fence has signaled. Give the worker the mapping for this set.
static void SubmitSet(int set) {
    Sample* s = &samples[set];
    s->bug = s->bug && bug && !saving;
    step[set] = FREE;
    if (!s->png && !s->bug) {
        used[set] = true;
        return;
    }
    mapped = pack_map[set];
    if (!mapped) {
        TouchGl(set);
        Uint64 start = SDL_GetTicksNS();
        glBindBuffer(GL_PIXEL_PACK_BUFFER, pack[set]);
        mapped = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0,
                                  (GLsizeiptr)s->w * s->h * 4, GL_MAP_READ_BIT);
        Timed(T_MAP, start);
    }
    if (mapped) {
        step[set] = COLLECTING;
        collect = *s;
        SDL_SetAtomicInt(&copied, 0);
        Submit(COLLECT);
    }
}

// The next step of each set whose last step the GPU has finished. Nothing
// here waits for the GPU or reads GPU memory.
static void Advance(void) {
    int oldest_set = -1;
    for (int i = 0; i < SETS; i++) {
        if (step[i] == COLLECTING && SDL_GetAtomicInt(&copied)) {
            if (!pack_map[i]) {
                TouchGl(i);
                Uint64 start = SDL_GetTicksNS();
                glBindBuffer(GL_PIXEL_PACK_BUFFER, pack[i]);
                glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
                Timed(T_UNMAP, start);
            }
            mapped = NULL;
            step[i] = FREE;
            used[i] = true;
        }
        GLenum ready = fence[i] ? glClientWaitSync(fence[i], 0, 0)
                                : GL_TIMEOUT_EXPIRED;
        if (ready != GL_TIMEOUT_EXPIRED) {
            glDeleteSync(fence[i]);
            fence[i] = NULL;
            if (ready == GL_WAIT_FAILED) {
                step[i] = FREE; // the sample is dropped
            } else if (step[i] == BLITTED) {
                ReadSet(i);
            } else {
                step[i] = READY;
            }
        }
        if (step[i] != FREE && step[i] != COLLECTING &&
            (oldest_set < 0 || order[i] < order[oldest_set])) {
            oldest_set = i;
        }
    }
    // Submit the oldest set once it is READY and the worker is idle.
    // A waiting save goes first.
    if (oldest_set >= 0 && step[oldest_set] == READY && !mapped &&
        !save_pending && SDL_GetAtomicInt(&job) == IDLE) {
        SubmitSet(oldest_set);
    }
}

static void ShowNotice(const char* message, int word) {
    notice = (GlitchNotice){message, word, 0, ""};
    notice_until = SDL_GetTicks() + 4500;
}

const GlitchNotice* GlitchRing_Notice(void) {
    return SDL_GetTicks() < notice_until ? &notice : NULL;
}

// The timing stats for info.txt and the ring header, as of now.
static void CopyStats(void) {
    request.persistent_pbo = pack_map[0] != NULL;
    request.presents = presents;
    request.shots = shots;
    request.readback_ns = readback_ns;
    request.worst_ns = worst_ns;
    SDL_memcpy(request.step_ns, step_ns, sizeof(step_ns));
    SDL_memcpy(request.step_n, step_n, sizeof(step_n));
    SDL_memcpy(request.step_max, step_max, sizeof(step_max));
}

static void StartSave(void) {
    CopyStats();
    save_pending = false;
    saving = true;
    Submit(SAVE);
}

static void Request(bool home) {
    if (save_pending || saving) {
        return;
    }
    if (!worker) {
        if (!home) {
            ShowNotice(tried ? "Glitch ring unavailable" : "No recent frames",
                       tried ? GLITCH_W_UNAVAILABLE : GLITCH_W_NONE);
        }
        return;
    }
    if (!SDL_GetCurrentTime(&request.wall)) {
        ShowNotice("Glitch save failed", GLITCH_W_FAILED);
        return;
    }
    bool playing = g_GameState == Game_Play;
    request.time = SDL_GetTicks();
    request.stage = g_StageId;
    request.room = playing ? PortMenu_Room() : -1;
    request.x = playing ? g_Tilemap.left + (g_PlayerX >> 8) : -1;
    request.y = playing ? g_Tilemap.top + (g_PlayerY >> 8) : -1;
    request.aspect = g_Aspect;
    request.home = home;
    // Start at once: the HOME menu may suspend the game before a present.
    if (SDL_GetAtomicInt(&job) == IDLE) {
        StartSave();
    } else {
        save_pending = true;
    }
}

void GlitchRing_Save(void) { Request(false); }

#ifndef __SWITCH__
// F8 saves the rings on desktop builds unless it is mapped to a pad button.
void GlitchRing_CheckHotkey(void) {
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
#endif

void GlitchRing_SaveHome(void) {
    if (g_AlbumRingHome) {
        Request(true);
    }
}

void GlitchRing_MenuDrawn(void) {
    // Two draw pages can still show the last menu after it closes.
    menu_presents = 3;
}

// The free set to capture this present into, or -1.
static int Due(Uint64 now, bool menu_visible, bool* png_due, bool* bug_due) {
    bool idle = SDL_GetAtomicInt(&job) == IDLE;
    if (save_pending && idle) {
        StartSave();
        return -1;
    }
    if (!g_GlitchRing || PortMenu_IsOpen() || menu_visible || gl_unavailable ||
        saving) {
        next_sample = next_bug = 0;
        return -1;
    }
    int set = 0;
    while (set < SETS && step[set] != FREE) {
        set++;
    }
    if (set == SETS || (!worker && (tried || !StartWorker()))) {
        return -1;
    }
    Uint64 now_ns = SDL_GetTicksNS();
    // Only the worker uses pixels, and it gets a frame only when idle.
    *png_due = now >= next_sample;
    // A present a little early still takes the frame: 30 fps on 60 Hz.
    *bug_due = bug && now_ns + bug_period / 4 >= next_bug;
    if (!*png_due && !*bug_due) {
        return -1;
    }
    if (*png_due) {
        next_sample = next_sample && now - next_sample < SAMPLE_MS
                          ? next_sample + SAMPLE_MS
                          : now + SAMPLE_MS;
    }
    if (*bug_due) {
        next_bug = next_bug && now_ns < next_bug + bug_period
                       ? next_bug + bug_period
                       : now_ns + bug_period;
    }
    return set;
}

static void OnPresent(void) {
    if (previous_present) {
        previous_present();
    }
    presents++;
    bool menu_visible = menu_presents > 0;
    menu_presents -= menu_visible;
    bool idle = SDL_GetAtomicInt(&job) == IDLE;
    Uint64 now = SDL_GetTicks();

    if (saving && idle) {
        // Copy the reply before another job can reuse its storage.
        static char message[32];
        snprintf(message, sizeof(message), "%s", reply.message);
        notice = reply;
        notice.message = message;
        notice_until = now + 4500;
        saving = false;
    }
    // Due() is not timed: it can start the worker and allocate the rings.
    fresh = false;
    Uint64 start = SDL_GetTicksNS();
    Advance();
    Uint64 ns = SDL_GetTicksNS() - start;
    bool png_due = false, bug_due = false;
    int set = Due(now, menu_visible, &png_due, &bug_due);
    start = SDL_GetTicksNS();
    if (set >= 0) {
        TakeFrame(set, now, png_due, bug_due);
    }
    RestoreGl();
    ns += SDL_GetTicksNS() - start;
    readback_ns += ns;
    // The first pass of each set (GL objects made, driver warm-up) is not
    // counted in the worst present.
    if (!fresh && ns > worst_ns) {
        worst_ns = ns;
    }
}

void GlitchRing_Init(const char* version) {
    sotn_version = version;
    if (g_GlitchRing) {
        StartWorker();
    }
    previous_present = Psyz_OverlayFrameCB(OnPresent);
}

void GlitchRing_Shutdown(void) {
    Psyz_OverlayFrameCB(previous_present);
    if (worker) {
        SDL_SetAtomicInt(&stop, 1);
        SDL_SignalSemaphore(wake);
        SDL_WaitThread(worker, NULL);
        if (save_pending) {
            CopyStats();
            SaveAll();
        }
    }
    if (fbo && SDL_GL_GetCurrentContext()) {
        for (int i = 0; i < SETS; i++) {
            glDeleteSync(fence[i]);
        }
        glDeleteBuffers(SETS, pack); // Releases the mappings after the worker joins.
        SDL_zeroa(pack);
        SDL_zeroa(pack_map);
        mapped = NULL;
        glDeleteRenderbuffers(SETS, color);
        glDeleteFramebuffers(1, &fbo);
        fbo = 0;
    }
    if (worker) {
        FreeStorage();
        worker = NULL; // a second call (main.c PortShutdown) does nothing
        fprintf(stderr, "[exit] glitch ring worker joined\n");
    }
}
