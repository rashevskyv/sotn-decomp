// SPDX-License-Identifier: AGPL-3.0-or-later
#include <game.h>
#include "glitch_ring.h"
#include "pc.h"
#include <SDL3/SDL.h>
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
};

enum Job { IDLE, ENCODE, SAVE };

typedef struct {
    Uint64 time;
    int w, h;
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
    Uint64 presents, shots, readback_ns;
} SaveRequest;

int g_GlitchRing = 1;
static const char* ini_path;
static const char* sotn_version;

static Uint8 *pixels, *png, *ring;
static size_t ring_capacity;
static SDL_IOStream* png_io;
static SDL_Surface* surface;
static RingFrame frames[FRAME_COUNT];
static unsigned oldest, count;
static Uint64 write_offset, encoded, encode_ns;

static SDL_Thread* worker;
static SDL_Semaphore* wake;
static SDL_AtomicInt job, stop;
static bool tried, save_pending, saving;
static int menu_presents;
static Sample sample;
static SaveRequest request;
static GlitchNotice reply, notice;
static Uint64 notice_until;

static GLuint fbo, color, pack;
static GLsync fence;
static bool capture_failed, gl_unavailable;
static Uint64 next_sample, presents, shots, readback_ns;
static PsyzOverlayFrameCB previous_present;

void PortIni_WriteGlitchRing(void) {
    FILE* f = ini_path ? fopen(ini_path, "a") : NULL;
    if (f) {
        fprintf(f, "\n; Save recent frames for visual bug reports. 0 = off.\n"
                   "glitch_ring = %d\n", g_GlitchRing);
        fclose(f);
    }
}

// ponytail: every sotn.ini write must call PortIni_Save; move glitch_ring into wide.c ini_flags after C93/C95 merge.
void PortIni_Save(void) {
    Wide_SaveIni();
    PortIni_WriteGlitchRing();
}

void PortIni_Load(const char* path) {
    char line[256];
    FILE* f = fopen(path, "r");
    bool missing = !f && errno == ENOENT;

    ini_path = path;
    while (f && fgets(line, sizeof(line), f)) {
        int on;
        if (sscanf(line, " glitch_ring = %d", &on) == 1) {
            g_GlitchRing = on != 0;
        }
    }
    if (f) {
        fclose(f);
    }
    Wide_LoadIni(path);
    if (missing) {
        PortIni_WriteGlitchRing();
    }
}

static void Encode(void) {
    Uint64 start = SDL_GetTicksNS();
    size_t size = (size_t)sample.w * sample.h * 4;

    // The window's alpha channel is not part of the picture.
    for (size_t i = 3; i < size; i += 4) {
        pixels[i] = 255;
    }
    if (!surface || surface->w != sample.w || surface->h != sample.h) {
        SDL_DestroySurface(surface);
        surface = SDL_CreateSurfaceFrom(sample.w, sample.h, SDL_PIXELFORMAT_RGBA32,
                                        pixels, sample.w * 4);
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
        (RingFrame){sample, write_offset, (size_t)bytes};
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

    reply = (GlitchNotice){"NO RECENT FRAMES", ""};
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
        reply = (GlitchNotice){"GLITCH SAVE FAILED", ""};
        fprintf(stderr, "[glitch] save failed\n");
        return;
    }
    snprintf(message, sizeof(message), "SAVED %u FRAMES", count);
    reply.message = message;
    fprintf(stderr, "[glitch] %s: %u frames\n", dir, count);
}

static int Worker(void* unused) {
    (void)unused;
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW);
    for (;;) {
        SDL_WaitSemaphore(wake);
        int work = SDL_GetAtomicInt(&job);
        if (work == ENCODE) {
            Encode();
        } else if (work == SAVE) {
            Save();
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
    wake = NULL;
    surface = NULL;
    png_io = NULL;
    ring = png = pixels = NULL;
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
    return true;
}

static void Submit(enum Job work) {
    SDL_SetAtomicInt(&job, work);
    SDL_SignalSemaphore(wake);
}

static bool StartReadback(void) {
    glGenFramebuffers(1, &fbo);
    glGenRenderbuffers(1, &color);
    glGenBuffers(1, &pack);
    if (!fbo || !color || !pack) {
        return false;
    }
    GLint old;
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &old);
    glBindRenderbuffer(GL_RENDERBUFFER, color);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, FRAME_W, FRAME_H);
    glBindRenderbuffer(GL_RENDERBUFFER, (GLuint)old);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                              GL_RENDERBUFFER, color);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, pack);
    glBufferData(GL_PIXEL_PACK_BUFFER, PIXEL_BYTES, NULL, GL_STREAM_READ);
    return glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

static void TakeFrame(Uint64 now) {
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
    int src_w = p.ex - p.sx, src_h = p.ey - p.sy;
    int h = SDL_min(frame.ey - frame.sy, FRAME_H);
    if (src_w <= 0 || src_h <= 0 || h <= 0) {
        return;
    }
    h = SDL_min(h, SDL_min(src_h, FRAME_W * src_h / src_w));
    int w = (src_w * h + src_h / 2) / src_h;
    if (w <= 0 || h <= 0 || w > FRAME_W) {
        return;
    }

    GLint read_fb, draw_fb, old_pack;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fb);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fb);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &old_pack);
    bool scissor = glIsEnabled(GL_SCISSOR_TEST);
    glDisable(GL_SCISSOR_TEST);
    // Drop errors the game renderer left, so only our own calls count.
    while (glGetError() != GL_NO_ERROR) {
    }
    capture_failed = false;
    if (!fbo && !StartReadback()) {
        gl_unavailable = true;
    } else {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
        // Flip the output while scaling it down to the logical frame size.
        glBlitFramebuffer(p.sx, win_h - p.ey, p.ex, win_h - p.sy,
                          0, h, w, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, pack);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        capture_failed = !fence || glGetError() != GL_NO_ERROR;
        sample = (Sample){now, w, h};
        shots++;
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)old_pack);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)read_fb);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)draw_fb);
    if (scissor) {
        glEnable(GL_SCISSOR_TEST);
    }
    if (gl_unavailable) {
        fprintf(stderr, "[glitch] GL readback unavailable\n");
    }
}

static void CollectFrame(void) {
    Uint64 start = SDL_GetTicksNS();
    GLenum ready = glClientWaitSync(fence, 0, 0);
    if (ready != GL_TIMEOUT_EXPIRED) {
        glDeleteSync(fence);
        fence = NULL;
        if (ready == GL_WAIT_FAILED || capture_failed) {
            capture_failed = false; // drop only this sample
        } else {
            GLint old;
            GLsizeiptr bytes = (GLsizeiptr)sample.w * sample.h * 4;
            glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &old);
            glBindBuffer(GL_PIXEL_PACK_BUFFER, pack);
            const void* src = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, bytes,
                                              GL_MAP_READ_BIT);
            if (src) {
                SDL_memcpy(pixels, src, bytes);
            }
            bool mapped = src && glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
            glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)old);
            if (mapped) {
                Submit(ENCODE);
            } else {
                capture_failed = false; // drop only this sample
            }
        }
    }
    readback_ns += SDL_GetTicksNS() - start;
}

static void ShowNotice(const char* message) {
    notice = (GlitchNotice){message, ""};
    notice_until = SDL_GetTicks() + 4500;
}

const GlitchNotice* GlitchRing_Notice(void) {
    return SDL_GetTicks() < notice_until ? &notice : NULL;
}

void GlitchRing_Save(void) {
    if (save_pending || saving) {
        return;
    }
    if (!worker) {
        ShowNotice(tried ? "GLITCH RING UNAVAILABLE" : "NO RECENT FRAMES");
        return;
    }
    if (!SDL_GetCurrentTime(&request.wall)) {
        ShowNotice("GLITCH SAVE FAILED");
        return;
    }
    bool playing = g_GameState == Game_Play;
    request.time = SDL_GetTicks();
    request.stage = g_StageId;
    request.room = playing ? PortMenu_Room() : -1;
    request.x = playing ? g_Tilemap.left + (g_PlayerX >> 8) : -1;
    request.y = playing ? g_Tilemap.top + (g_PlayerY >> 8) : -1;
    request.aspect = g_Aspect;
    save_pending = true;
}

void GlitchRing_MenuDrawn(void) {
    // Two draw pages can still show the last menu after it closes.
    menu_presents = 3;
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
    if (fence && idle) {
        CollectFrame();
        idle = SDL_GetAtomicInt(&job) == IDLE;
    }
    if (save_pending && !fence && idle) {
        request.presents = presents;
        request.shots = shots;
        request.readback_ns = readback_ns;
        save_pending = false;
        saving = true;
        Submit(SAVE);
        return;
    }
    if (!g_GlitchRing || PortMenu_IsOpen() || menu_visible || gl_unavailable) {
        next_sample = 0;
        return;
    }
    if (idle && !fence && now >= next_sample &&
        (worker || (!tried && StartWorker()))) {
        next_sample = next_sample && now - next_sample < SAMPLE_MS
                          ? next_sample + SAMPLE_MS
                          : now + SAMPLE_MS;
        Uint64 start = SDL_GetTicksNS();
        TakeFrame(now);
        readback_ns += SDL_GetTicksNS() - start;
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
            request.presents = presents;
            request.shots = shots;
            request.readback_ns = readback_ns;
            Save();
        }
    }
    if (fbo && SDL_GL_GetCurrentContext()) {
        if (fence) {
            glDeleteSync(fence);
        }
        glDeleteBuffers(1, &pack);
        glDeleteRenderbuffers(1, &color);
        glDeleteFramebuffers(1, &fbo);
    }
    if (worker) {
        FreeStorage();
    }
}
