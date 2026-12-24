// SPDX-License-Identifier: AGPL-3.0-or-later
// The glitch ring (C96, C108): album_ring_secs at album_ring_fps, RGB565 at
// the logical size (at most BUG_W x BUG_H) in RAM, with the debug values of
// every frame. Nothing is encoded during play. L3 / F8 / the HOME menu save
// the ring on the worker thread as recordings/glitch_<time>/NNNN.png, oldest
// first, plus frames.json (the debug values, written last). The Server /ring
// page and tools/pc/ringview.py read these folders. While the worker saves,
// the ring takes no frames and the overlay shows "Saving frames...". Exit
// waits for the worker (GlitchRing_Shutdown). With zlib (Switch 1, Linux) a
// PNG is deflated at level 1: 2.7 ms a frame on a desktop PC. Windows and
// the Switch 2 keep SDL_SavePNG at level 6: 16 ms a frame on that PC. The old
// PNG ring measured 75-82 ms a level 6 PNG of this size on the Switch.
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
#ifdef SOTN_ZLIB // CMakeLists.txt: zlib found (Switch portlibs, Linux)
#include <zlib.h>
#endif

enum {
    // a frame fits 432x240 (16:9 at 240 lines), 2 bytes a pixel
    BUG_W = 432,
    BUG_H = 240,
    PIXEL_BYTES = BUG_W * BUG_H * 4, // one RGBA8 readback
    PNG_BYTES = PIXEL_BYTES + 64 * 1024, // a PNG of a frame that does not compress
    RAW_BYTES = BUG_H * (1 + BUG_W * 3), // PNG rows: filter byte, RGB
    BUG_SLOT = BUG_W * BUG_H * 2,
    BUG_BUDGET = 48 * 1024 * 1024, // Switch 1: under 50 MB
};

enum Job { IDLE, COLLECT, SAVE };
// The steps of a capture, timed for frames.json: the GL calls on the render
// thread, then the copy out of the mapped PBO on the worker.
enum Step { T_BLIT, T_READ, T_MAP, T_UNMAP, T_COPY, STEPS };

// The debug values of one frame. Saved to frames.json with these names.
typedef struct {
    Uint32 frame; // g_Timer
    Uint32 ms;    // SDL_GetTicks
    Sint32 player_x, player_y; // stage pixels
    Sint32 camera_x, camera_y; // g_Tilemap scroll
    Uint16 w, h;
    Sint16 room, cell_x, cell_y; // -1 outside the game
    Uint8 stage, inverted;
    Uint8 game_state, engine_step; // g_GameState, g_GameEngineStep
    Uint16 pad;                    // pad 1 pressed word
    char stage_name[8], aspect[8], character[8], lang[8];
} RingRecord;

typedef struct {
    int w, h;
    bool bug; // false: the frame is dropped (a save started)
    bool packed; // the buffer holds RGB565 (feedback), not RGBA8
    RingRecord meta;
} Sample;

typedef struct {
    SDL_Time wall;
    bool home, persistent_pbo;
    Uint64 presents, shots, readback_ns, worst_ns;
    Uint64 step_ns[STEPS], step_n[STEPS], step_max[STEPS];
} SaveRequest;

extern int g_Lang;
static const char* sotn_version;

static Uint8* pixels; // the worker's copy of one readback
static Uint8* png;    // one encoded frame (and its PNG rows), only while saving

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
// texture. With feedback_on the same present packs it to RGB565 by a draw
// into the words texture and copies that into the set's PBO by transform
// feedback; without it a later present
// reads it there with glReadPixels (the Switch 1 driver waits for all queued
// GPU work then). A later present hands the PBO mapping to the worker. Each
// set stays busy until
// the worker has copied the pixels. A persistent mapping lasts until shutdown;
// the fallback maps and unmaps on every capture. The render thread never
// reads GPU memory, but once in CheckFeedback. Three sets keep 30 fps captures.
// The one FBO gets the set's texture before each blit and read: the driver
// tracks the textures, not the FBO.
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
static GLint old_read_fb, old_draw_fb, old_pack; // old_pack -1: not touched
static bool old_scissor;
static Sample samples[SETS];
static Sample collect;       // the mapped set's sample, for the worker
static const Uint8* mapped;  // the mapped PBO, read by the worker
static SDL_AtomicInt copied; // the worker is done with mapped
static bool gl_unavailable;
static Uint64 presents, shots, readback_ns, worst_ns;
static Uint64 step_ns[STEPS], step_n[STEPS], step_max[STEPS];
static PsyzOverlayFrameCB previous_present;
static Uint64 frame_ns[T_READ + 1]; // the last present's T_BLIT and T_READ

// The words texture holds the frame as RGB565, 8 pixels a texel (a uvec4),
// PACK_W texels a row (the 127 and 7 in pointsVertex).
enum {
    POINT_PIXELS = 32, // 4 texels
    PACK_W = 128,
    PACK_H = (BUG_W * BUG_H / 8 + PACK_W - 1) / PACK_W,
    PARTS = 32, // runs of each part in GlitchRing_Parts
};
static GLuint words_program, points_program, pack_vao, words_fbo, words_tex;
static GLint words_size;
// true: the GPU packs each frame into its buffer (a draw, then transform
// feedback); false (no pack pass, or the self-check failed): glReadPixels
static bool feedback_on = true;
static char feedback_check[48] = "not run";
static int shot_win_w, shot_win_h, shot_w, shot_h; // the last capture's blit

// one triangle over the viewport, wound to pass any face culling
static const char wordsVertex[] =
    "void main(){gl_Position=vec4(float((gl_VertexID&1)<<2)-1.,\n"
    " float((gl_VertexID&2)<<1)-1.,0.,1.);}\n";
// Texel k packs the pixels from 8 * k of the set, counted row by row from the
// top, as PackBugFrame does: the words are one tight w x h array. Past the
// last pixel it repeats.
static const char wordsFragment[] =
    "uniform sampler2D uSet;uniform ivec2 uSize;\n"
    "out uvec4 o;ivec2 at;\n"
    "uint One(){uvec3 p=uvec3(texelFetch(uSet,at,0).rgb*255.+.5);\n"
    " if(++at.x==uSize.x){at.x=0;if(++at.y==uSize.y)at=uSize-1;}\n"
    " return (p.r>>3)<<11|(p.g>>2)<<5|p.b>>3;}\n"
    "uint Two(){uint a=One();return a|One()<<16;}\n"
    "void main(){ivec2 f=ivec2(gl_FragCoord.xy);\n"
    " int i=min((f.y*128+f.x)*8,uSize.x*uSize.y-1);\n"
    " at.y=i/uSize.x;at.x=i-at.y*uSize.x;\n"
    " o.x=Two();o.y=Two();o.z=Two();o.w=Two();}\n";
// Point i gives the 4 texels from 4 * i to the feedback buffer.
static const char pointsVertex[] =
    "uniform highp usampler2D uWords;\n"
    "flat out uvec4 a,b,c,d;\n"
    "uvec4 T(int i){return texelFetch(uWords,ivec2(i&127,i>>7),0);}\n"
    "void main(){int i=gl_VertexID*4;\n"
    " a=T(i);b=T(i+1);c=T(i+2);d=T(i+3);gl_Position=vec4(0.);}\n";
// never runs (rasterizer discard); GLES links no program without one
static const char pointsFragment[] = "out vec4 o;void main(){o=vec4(0.);}\n";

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

// The frame files of dir, from 0000 up to the first gap, and frames.json.
static void RemoveFrames(const char* dir) {
    char path[80];
    snprintf(path, sizeof(path), "%s/frames.json", dir);
    remove(path);
    for (unsigned i = 0; i < 10000; i++) {
        snprintf(path, sizeof(path), "%s/%04u.png", dir, i);
        if (remove(path) != 0) {
            break;
        }
    }
}

// recordings/glitch_<time>/: the HOME menu saves get one too (home: 1 in
// frames.json); the folders are never overwritten.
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

#ifdef SOTN_ZLIB
static void Put32(Uint8* p, Uint32 v) {
    p[0] = (Uint8)(v >> 24);
    p[1] = (Uint8)(v >> 16);
    p[2] = (Uint8)(v >> 8);
    p[3] = (Uint8)v;
}

// A PNG chunk at p whose n data bytes are already at p + 8: the length, the
// type and the CRC around them. Its size.
static size_t PngChunk(Uint8* p, const char* type, Uint32 n) {
    Put32(p, n);
    SDL_memcpy(p + 4, type, 4);
    Put32(p + 8 + n, (Uint32)crc32(0, p + 4, n + 4));
    return n + 12;
}

// The frame as a PNG in png: RGB rows without a filter, deflated at level 1
// (6x faster than SDL's level 6, files 20% larger on game frames; the
// filters Sub and Up were larger still). 0: failed.
static size_t EncodePng(const Uint16* px, int w, int h) {
    Uint8 *raw = png + PNG_BYTES, *d = raw, *p = png;
    for (int y = 0; y < h; y++) {
        *d++ = 0;
        for (int x = 0; x < w; x++, d += 3) {
            unsigned v = *px++; // 5, 6, 5 bits to 8: the top bits repeat
            d[0] = (Uint8)((v >> 11) << 3 | v >> 13);
            d[1] = (Uint8)(((v >> 5) & 63) << 2 | ((v >> 9) & 3));
            d[2] = (Uint8)((v & 31) << 3 | ((v >> 2) & 7));
        }
    }
    SDL_memcpy(p, "\x89PNG\r\n\x1a\n", 8);
    p += 8;
    Put32(p + 8, (Uint32)w);
    Put32(p + 12, (Uint32)h);
    SDL_memcpy(p + 16, "\x08\x02\0\0\0", 5); // 8 bits RGB, deflate, no interlace
    p += PngChunk(p, "IHDR", 13);
    uLongf n = PNG_BYTES - (p - png) - 24; // room for the IDAT frame and IEND
    if (compress2(p + 8, &n, raw, (uLong)(d - raw), 1) != Z_OK) {
        return 0;
    }
    p += PngChunk(p, "IDAT", (Uint32)n);
    p += PngChunk(p, "IEND", 0);
    return (size_t)(p - png);
}
#else
// The frame as a PNG in png: SDL converts it to RGBA and deflates it at
// level 6 (miniz). 0: failed.
static size_t EncodePng(const Uint16* px, int w, int h) {
    SDL_Surface* s =
        SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGB565, (void*)px, w * 2);
    SDL_IOStream* io = SDL_IOFromMem(png, PNG_BYTES);
    bool ok = s && io && SDL_SavePNG_IO(s, io, false);
    Sint64 bytes = io ? SDL_TellIO(io) : 0;
    if (io) {
        SDL_CloseIO(io);
    }
    SDL_DestroySurface(s);
    return ok && bytes > 0 && bytes < PNG_BYTES ? (size_t)bytes : 0;
}
#endif

// The frame writer: frame i of the save, RGB565, as dir/NNNN.png. The only
// code that knows the file format. One frame at a time is encoded into png;
// stdio writes it and reports a short write (a full SD card), which
// SDL_SavePNG would not.
static bool WriteFrame(const char* dir, unsigned i, const Uint16* px, int w,
                       int h) {
    char path[80];
    size_t bytes = EncodePng(px, w, h);
    if (!bytes) {
        return false;
    }
    snprintf(path, sizeof(path), "%s/%04u.png", dir, i);
    FILE* f = fopen(path, "wb");
    if (!f) {
        return false;
    }
    bool ok = fwrite(png, 1, bytes, f) == bytes;
    return fclose(f) == 0 && ok;
}

static const char* Platform(void) {
#ifdef __SWITCH__
    return "switch";
#elif defined(_WIN32)
    return "windows";
#else
    return "linux";
#endif
}

// frames.json: the save, its timing and the debug values of every frame.
static bool WriteJson(const char* dir, Uint64 save_ns) {
    static const char* const steps[STEPS] = {"blit", "read", "map", "unmap",
                                             "worker_copy"};
    char path[80];
    snprintf(path, sizeof(path), "%s/frames.json", dir);
    FILE* f = fopen(path, "w");
    if (!f) {
        return false;
    }
    fprintf(f,
            "{\"version\":1,\"game_version\":\"%s\",\"platform\":\"%s\","
            "\"fps\":%u,\"count\":%u,\"max_w\":%d,\"max_h\":%d,\"home\":%d,\n",
            sotn_version, Platform(), bug_fps, bug_count, BUG_W, BUG_H,
            request.home);
    fprintf(f,
            "\"stats\":{\"capture_us\":%u,\"render_ms_per_present\":%.4f,"
            "\"save_ms\":%.0f,\"pbo_mode\":\"%s\",\"worst_present_ms\":%.3f",
            request.shots
                ? (unsigned)(request.readback_ns / request.shots / 1000)
                : 0,
            request.presents
                ? request.readback_ns / (1000000.0 * request.presents)
                : 0.0,
            save_ns / 1000000.0,
            request.persistent_pbo ? "persistent" : "transient",
            request.worst_ns / 1000000.0);
    // Ms per call of each step, and its worst call.
    for (int i = 0; i < STEPS; i++) {
        fprintf(f, ",\"ms_%s\":%.3f,\"max_ms_%s\":%.3f", steps[i],
                request.step_n[i]
                    ? request.step_ns[i] / (1000000.0 * request.step_n[i])
                    : 0.0,
                steps[i], request.step_max[i] / 1000000.0);
    }
    fprintf(f, "},\n\"frames\":[\n");
    for (unsigned i = 0; i < bug_count; i++) {
        const RingRecord* r = &bug_meta[(bug_oldest + i) % bug_slots];
        fprintf(f,
                "{\"frame\":%u,\"ms\":%u,\"w\":%u,\"h\":%u,\"stage\":%u,"
                "\"stage_name\":\"%s\",\"inverted\":%u,\"room\":%d,"
                "\"cell_x\":%d,\"cell_y\":%d,\"player_x\":%d,\"player_y\":%d,"
                "\"camera_x\":%d,\"camera_y\":%d,\"game_state\":%u,"
                "\"engine_step\":%u,\"pad\":%u,\"aspect\":\"%s\","
                "\"character\":\"%s\",\"lang\":\"%s\"}%s\n",
                r->frame, r->ms, r->w, r->h, r->stage, r->stage_name,
                r->inverted, r->room, r->cell_x, r->cell_y, r->player_x,
                r->player_y, r->camera_x, r->camera_y, r->game_state,
                r->engine_step, r->pad, r->aspect, r->character, r->lang,
                i + 1 < bug_count ? "," : "");
    }
    fprintf(f, "]}\n");
    bool ok = !ferror(f);
    return fclose(f) == 0 && ok;
}

// The ring, oldest frame first, encoded in place: no capture runs while
// saving, and the worker does one job at a time.
static void Save(void) {
    static char message[32];
    char dir[64];
    Uint64 start = SDL_GetTicksNS();
    unsigned written = 0;
    bool ok = false;

    reply = (GlitchNotice){"No recent frames", GLITCH_W_NONE, 0, ""};
    if (!bug_count) {
        return;
    }
    png = malloc(PNG_BYTES + RAW_BYTES);
    if (png && CreateFolder(dir, sizeof(dir))) {
        for (; written < bug_count; written++) {
            unsigned at = (bug_oldest + written) % bug_slots;
            if (!WriteFrame(dir, written, (const Uint16*)(bug + (size_t)at * BUG_SLOT),
                            bug_meta[at].w, bug_meta[at].h)) {
                break;
            }
        }
        // frames.json last: a folder without it is not complete.
        ok = written == bug_count && WriteJson(dir, SDL_GetTicksNS() - start);
        if (!ok) {
            RemoveFrames(dir);
            RemoveDirectory(dir);
        }
    }
    free(png);
    png = NULL;
    if (!ok) {
        reply = (GlitchNotice){"Glitch save failed", GLITCH_W_FAILED, 0, ""};
        fprintf(stderr, "[glitch] save failed\n");
        return;
    }
    snprintf(message, sizeof(message), "Saved %u frames", bug_count);
    reply.message = message;
    reply.word = GLITCH_W_SAVED;
    reply.count = bug_count;
    fprintf(stderr, "[glitch] %s: %u frames, %.0f ms\n", dir, bug_count,
            (SDL_GetTicksNS() - start) / 1000000.0);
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
    free(pixels);
    free(bug);
    free(bug_meta);
    wake = NULL;
    pixels = bug = NULL;
    bug_meta = NULL;
    bug_slots = 0;
}

// The ring: the frames of album_ring_secs; a lower rate when the budget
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
    wake = SDL_CreateSemaphore(0);
    if (pixels && wake) {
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

// The game's pack binding is read only on a present that changes it.
static void BindPack(int set) {
    if (old_pack < 0) {
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &old_pack);
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, pack[set]);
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
                BindPack(i);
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
        BindPack(i);
        glBufferData(GL_PIXEL_PACK_BUFFER, PIXEL_BYTES, NULL, GL_STREAM_READ);
    }
    return glGetError() == GL_NO_ERROR;
}

// The game's state that a feedback draw changes, on texture unit 0; TouchGl
// has the framebuffers and the scissor. Nothing in the game or psyz uses
// sampler objects, transform feedback or rasterizer discard, so FeedbackDraw
// leaves those at their defaults. Depth and stencil: its target has none.
typedef struct {
    GLint program, vao, unit, texture, viewport[4];
    GLboolean mask[4], blend;
} DrawState;

static DrawState SaveDraw(void) {
    DrawState s;
    glGetIntegerv(GL_CURRENT_PROGRAM, &s.program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &s.vao);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &s.unit);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &s.texture);
    glGetIntegerv(GL_VIEWPORT, s.viewport);
    glGetBooleanv(GL_COLOR_WRITEMASK, s.mask);
    s.blend = glIsEnabled(GL_BLEND);
    return s;
}

static void RestoreDraw(DrawState s) {
    glBindTexture(GL_TEXTURE_2D, (GLuint)s.texture);
    glActiveTexture((GLenum)s.unit);
    glBindVertexArray((GLuint)s.vao);
    glUseProgram((GLuint)s.program);
    glViewport(s.viewport[0], s.viewport[1], s.viewport[2], s.viewport[3]);
    glColorMask(s.mask[0], s.mask[1], s.mask[2], s.mask[3]);
    if (s.blend) {
        glEnable(GL_BLEND);
    }
}

// The set's texture, w x h from the top row, as RGB565 into the words. The
// words texture is not bound for sampling by wordsFragment: no loop.
static void WordsDraw(int set, int w, int h) {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, words_fbo);
    glViewport(0, 0, PACK_W,
               ((w * h + 7) / 8 + PACK_W - 1) / PACK_W);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDisable(GL_BLEND);
    glUseProgram(words_program);
    glUniform2i(words_size, w, h);
    glBindVertexArray(pack_vao);
    glBindTexture(GL_TEXTURE_2D, color[set]);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

// The words into the set's PBO, which is not mapped or mapped persistently.
static void PointsDraw(int set, int w, int h) {
    // the words are still on their FBO: sampling them there is a loop
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glUseProgram(points_program);
    glBindVertexArray(pack_vao);
    glBindTexture(GL_TEXTURE_2D, words_tex);
    glEnable(GL_RASTERIZER_DISCARD);
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, pack[set]);
    glBeginTransformFeedback(GL_POINTS);
    glDrawArrays(GL_POINTS, 0, (w * h + POINT_PIXELS - 1) / POINT_PIXELS);
    glEndTransformFeedback();
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0); // and the generic
    glDisable(GL_RASTERIZER_DISCARD);
}

// Call between SaveDraw and RestoreDraw.
static void FeedbackDraw(int set, int w, int h) {
    WordsDraw(set, w, h);
    PointsDraw(set, w, h);
}

// 0: failed. feedback: the program writes a, b, c, d to the feedback buffer.
static GLuint Program(const char* vertex, const char* fragment,
                      bool feedback) {
    const char* version = (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION);
    const char* source[2] = {
        version && strstr(version, "ES")
            ? "#version 300 es\nprecision highp float;precision highp int;"
              "precision highp sampler2D;precision highp usampler2D;\n"
            : "#version 330 core\n"};
    const GLuint program = glCreateProgram();
    char log[512] = "";
    GLint ok = 0;
    for (int i = 0; i < 2; i++) {
        const GLuint shader =
            glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
        source[1] = i ? fragment : vertex;
        glShaderSource(shader, 2, source, NULL);
        glCompileShader(shader);
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            glGetShaderInfoLog(shader, sizeof(log), NULL, log);
            fprintf(stderr, "[glitch] shader: %s\n", log);
        }
        glAttachShader(program, shader);
        glDeleteShader(shader);
    }
    if (feedback) {
        static const char* const out[] = {"a", "b", "c", "d"};
        glTransformFeedbackVaryings(program, 4, out, GL_INTERLEAVED_ATTRIBS);
    }
    glLinkProgram(program);
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        glGetProgramInfoLog(program, sizeof(log), NULL, log);
        fprintf(stderr, "[glitch] program: %s\n", log);
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

// The programs and the words target. Call between SaveDraw and RestoreDraw.
static bool StartFeedback(void) {
    words_program = Program(wordsVertex, wordsFragment, false);
    points_program = Program(pointsVertex, pointsFragment, true);
    if (!words_program || !points_program) {
        return false;
    }
    // the samplers stay at their default, unit 0
    words_size = glGetUniformLocation(words_program, "uSize");
    glGenVertexArrays(1, &pack_vao);
    glGenTextures(1, &words_tex);
    glBindTexture(GL_TEXTURE_2D, words_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32UI, PACK_W, PACK_H, 0,
                 GL_RGBA_INTEGER, GL_UNSIGNED_INT, NULL);
    glGenFramebuffers(1, &words_fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, words_fbo);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, words_tex, 0);
    return glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) ==
           GL_FRAMEBUFFER_COMPLETE;
}

// Two patterns through the feedback draw into PBO 0, read through the mapping
// made before the first GPU write: a driver that moves the storage then, or a
// cache that is not coherent, shows here. Once, with the worker idle.
static void CheckFeedback(void) {
    enum { W = 431, H = 33 }; // odd, and not a multiple of a point's pixels
    if (!pack_map[0]) {
        // nothing to check with: glReadPixels, as before
        snprintf(feedback_check, sizeof(feedback_check), "no persistent map");
        feedback_on = false;
        return;
    }
    const Uint16* got = (const Uint16*)pack_map[0];
    int wrong = 0;
    bool retried = false;
    for (int pass = 0; pass < 2; pass++) {
        Uint8* p = pixels;
        for (int i = 0; i < W * H; i++, p += 4) {
            const int v = pass ? ~i : i;
            p[0] = (Uint8)(v * 37);
            p[1] = (Uint8)(v * 11 + v / W);
            p[2] = (Uint8)(v / 7);
            p[3] = 255;
        }
        glBindTexture(GL_TEXTURE_2D, color[0]);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, W, H, GL_RGBA,
                        GL_UNSIGNED_BYTE, pixels);
        FeedbackDraw(0, W, H);
        glFinish();
        int bad = 0;
        for (int again = 0; again < 2; again++) {
            bad = 0;
            p = pixels;
            for (int i = 0; i < W * H; i++, p += 4) {
                bad += got[i] != (Uint16)((p[0] >> 3) << 11 |
                                          (p[1] >> 2) << 5 | p[2] >> 3);
            }
            if (!bad) {
                break;
            }
            SDL_Delay(2); // nouveau: the GPU cache goes out after the fence
            retried = true;
        }
        wrong += bad;
    }
    if (wrong) {
        snprintf(feedback_check, sizeof(feedback_check),
                 "%d of %d values wrong", wrong, 2 * W * H);
        feedback_on = false;
    } else {
        snprintf(feedback_check, sizeof(feedback_check), "ok%s",
                 retried ? " after a retry" : "");
    }
}

static bool StartReadback(void) {
    glGenFramebuffers(1, &fbo);
    glGenTextures(SETS, color);
    if (!fbo || !color[0]) {
        return false;
    }
    const DrawState old = SaveDraw();
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    bool ok = true;
    for (int i = 0; i < SETS; i++) {
        glBindTexture(GL_TEXTURE_2D, color[i]);
        // one level, or texelFetch reads an incomplete texture
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, BUG_W, BUG_H, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, NULL);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, color[i], 0);
        ok = ok && glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) ==
                       GL_FRAMEBUFFER_COMPLETE;
    }
    ok = ok && StartPackBuffers();
    if (ok && pack_map[0] && !StartFeedback()) {
        snprintf(feedback_check, sizeof(feedback_check), "no pack pass");
        feedback_on = false;
    } else if (ok) {
        CheckFeedback();
    }
    fprintf(stderr, "[glitch] feedback check: %s\n", feedback_check);
    RestoreDraw(old);
    // the check's errors must not drop the first sample
    while (glGetError() != GL_NO_ERROR) {
    }
    return ok;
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
    old_pack = -1;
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
    if (old_pack >= 0) {
        glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)old_pack);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)old_read_fb);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)old_draw_fb);
    if (old_scissor) {
        glEnable(GL_SCISSOR_TEST);
    }
}

// The set's texture in the FBO, bound to target.
static void BindSet(GLenum target, int set) {
    glBindFramebuffer(target, fbo);
    glFramebufferTexture2D(target, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           color[set], 0);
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
    if (s <= T_READ) { // the render thread's steps
        frame_ns[s] += ns;
    }
}

const char* GlitchRing_FeedbackCheck(void) { return feedback_check; }

void GlitchRing_FrameUs(unsigned* blit_us, unsigned* read_us) {
    *blit_us = (unsigned)(frame_ns[T_BLIT] / 1000);
    *read_us = (unsigned)(frame_ns[T_READ] / 1000);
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

// The whole window, flipped and scaled down to the capture's size.
static void Blit(int set) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    BindSet(GL_DRAW_FRAMEBUFFER, set);
    glBlitFramebuffer(0, 0, shot_win_w, shot_win_h, 0, shot_h, shot_w, 0,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

// Present N: blit the window into the set's rows of the texture, and with
// feedback_on pack them into its PBO at once.
static void TakeFrame(int set) {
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
    // window. A game row stays a recorded row while the slot size allows.
    const int pic_h = p.ey - p.sy, rows = frame.ey - frame.sy;
    if (win_w <= 0 || win_h <= 0 || pic_h <= 0 || rows <= 0) {
        return;
    }
    int h = SDL_min(rows * win_h / pic_h, SDL_min(win_h, BUG_H));
    h = SDL_min(h, BUG_W * win_h / win_w);
    int w = (win_w * h + win_h / 2) / win_h;
    if (w <= 0 || h <= 0 || w > BUG_W) {
        return;
    }

    TouchGl(set);
    if (!fbo && !StartReadback()) {
        gl_unavailable = true;
        fprintf(stderr, "[glitch] GL readback unavailable\n");
        return;
    }
    Uint64 start = SDL_GetTicksNS();
    shot_win_w = win_w;
    shot_win_h = win_h;
    shot_w = w;
    shot_h = h;
    Blit(set);
    const bool packed = feedback_on;
    samples[set] = (Sample){w, h, true, packed};
    FillRecord(&samples[set].meta);
    if (packed) {
        Timed(T_BLIT, start);
        start = SDL_GetTicksNS();
        const DrawState old = SaveDraw();
        FeedbackDraw(set, w, h);
        RestoreDraw(old);
    }
    if (Fence(set, packed ? READ_ISSUED : BLITTED)) {
        order[set] = shots;
    }
    shots++;
    Timed(packed ? T_READ : T_BLIT, start);
}

// The blit is done: read the set's texture into its PBO.
static void ReadSet(int set) {
    TouchGl(set);
    Uint64 start = SDL_GetTicksNS();
    BindSet(GL_READ_FRAMEBUFFER, set);
    BindPack(set);
    glReadPixels(0, 0, samples[set].w, samples[set].h, GL_RGBA,
                 GL_UNSIGNED_BYTE, NULL);
    Fence(set, READ_ISSUED);
    Timed(T_READ, start);
}

// The next bug ring slot, with the sample's values and this size.
static Uint16* NextSlot(const Sample* sample, int w, int h) {
    unsigned at;
    if (bug_count == bug_slots) {
        at = bug_oldest;
        bug_oldest = (bug_oldest + 1) % bug_slots;
    } else {
        at = (bug_oldest + bug_count++) % bug_slots;
    }
    bug_meta[at] = sample->meta;
    bug_meta[at].w = (Uint16)w;
    bug_meta[at].h = (Uint16)h;
    return (Uint16*)(bug + (size_t)at * BUG_SLOT);
}

// RGBA8 to RGB565 into the next bug ring slot, shrunk to fit BUG_W x BUG_H.
static void PackBugFrame(const Uint8* src, const Sample* sample) {
    int sw = sample->w, sh = sample->h;
    int dh = SDL_min(sh, BUG_H), dw = sw * dh / sh;
    if (dw > BUG_W) {
        dw = BUG_W;
        dh = sh * BUG_W / sw;
    }
    Uint16* d = NextSlot(sample, dw, dh);
    for (int y = 0; y < dh; y++) {
        const Uint8* row = src + (size_t)(dh == sh ? y : y * sh / dh) * sw * 4;
        for (int x = 0; x < dw; x++) {
            const Uint8* p = row + (dw == sw ? x : x * sw / dw) * 4;
            *d++ = (Uint16)((p[0] >> 3) << 11 | (p[1] >> 2) << 5 | p[2] >> 3);
        }
    }
}

// Worker: copy the mapped PBO once, in order. Packed: straight into the ring
// slot (TakeFrame's sizes fit it). Else to pixels (it is free: the job was
// IDLE), then pack the ring frame from the copy.
static void Collect(void) {
    Uint64 start = SDL_GetTicksNS();
    Sample s = collect;
    if (s.packed) {
        SDL_memcpy(NextSlot(&s, s.w, s.h), mapped, (size_t)s.w * s.h * 2);
        SDL_SetAtomicInt(&copied, 1);
    } else {
        SDL_memcpy(pixels, mapped, (size_t)s.w * s.h * 4);
        SDL_SetAtomicInt(&copied, 1);
        PackBugFrame(pixels, &s);
    }
    Timed(T_COPY, start);
}

// The read fence has signaled. Give the worker the mapping for this set.
static void SubmitSet(int set) {
    Sample* s = &samples[set];
    s->bug = s->bug && bug && !saving;
    step[set] = FREE;
    if (!s->bug) {
        used[set] = true;
        return;
    }
    mapped = pack_map[set];
    if (!mapped) {
        TouchGl(set);
        Uint64 start = SDL_GetTicksNS();
        BindPack(set);
        mapped = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0,
                                  (GLsizeiptr)s->w * s->h * (s->packed ? 2 : 4),
                                  GL_MAP_READ_BIT);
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
                BindPack(i);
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

// Each part PARTS times between two glFinish, on a free set: the worker reads
// only the PBO of a set that is COLLECTING.
const char* GlitchRing_Parts(void) {
    static char text[64];
    int set = 0;
    while (set < SETS && step[set] != FREE) {
        set++;
    }
    if (!shot_w || gl_unavailable || !feedback_on || set == SETS) {
        return "-";
    }
    TouchGl(set);
    const DrawState old = SaveDraw();
    double ms[3];
    Blit(set); // the first one after a swap waits for the next window buffer
    for (int part = 0; part < 3; part++) {
        glFinish();
        const Uint64 start = SDL_GetTicksNS();
        for (int i = 0; i < PARTS; i++) {
            if (part == 0) {
                Blit(set);
            } else if (part == 1) {
                WordsDraw(set, shot_w, shot_h);
            } else {
                PointsDraw(set, shot_w, shot_h);
            }
        }
        glFinish();
        ms[part] = (SDL_GetTicksNS() - start) / (1000000.0 * PARTS);
    }
    RestoreDraw(old);
    RestoreGl();
    snprintf(text, sizeof(text), "blit %.2f pack %.2f feedback %.2f ms", ms[0],
             ms[1], ms[2]);
    return text;
}

static void ShowNotice(const char* message, int word) {
    notice = (GlitchNotice){message, word, 0, ""};
    notice_until = SDL_GetTicks() + 4500;
}

// "Saving frames..." until the worker is done, then the result for 4.5 s.
const GlitchNotice* GlitchRing_Notice(void) {
    static const GlitchNotice busy = {"Saving frames...", GLITCH_W_SAVING, 0, ""};
    if (saving || save_pending) {
        return &busy;
    }
    return SDL_GetTicks() < notice_until ? &notice : NULL;
}

// The timing stats for frames.json, as of now.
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
// F8 saves the ring on desktop builds unless it is mapped to a pad button.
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
static int Due(bool menu_visible) {
    bool idle = SDL_GetAtomicInt(&job) == IDLE;
    if (save_pending && idle) {
        StartSave();
        return -1;
    }
    if (!g_GlitchRing || PortMenu_IsOpen() || menu_visible || gl_unavailable ||
        saving) {
        next_bug = 0;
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
    // A present a little early still takes the frame: 30 fps on 60 Hz.
    if (!bug || now_ns + bug_period / 4 < next_bug) {
        return -1;
    }
    next_bug = next_bug && now_ns < next_bug + bug_period
                   ? next_bug + bug_period
                   : now_ns + bug_period;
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
    // Due() is not timed: it can start the worker and allocate the ring.
    fresh = false;
    SDL_zeroa(frame_ns);
    Uint64 start = SDL_GetTicksNS();
    Advance();
    Uint64 ns = SDL_GetTicksNS() - start;
    int set = Due(menu_visible);
    start = SDL_GetTicksNS();
    if (set >= 0) {
        TakeFrame(set);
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
            Save();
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
        glDeleteTextures(SETS, color);
        glDeleteProgram(words_program);
        glDeleteProgram(points_program);
        glDeleteTextures(1, &words_tex);
        glDeleteFramebuffers(1, &words_fbo);
        glDeleteVertexArrays(1, &pack_vao);
        glDeleteFramebuffers(1, &fbo);
        fbo = 0;
    }
    if (worker) {
        FreeStorage();
        worker = NULL; // a second call (main.c PortShutdown) does nothing
        fprintf(stderr, "[exit] glitch ring worker joined\n");
    }
}
