// SPDX-License-Identifier: AGPL-3.0-or-later
// perf_log (sotn.ini): find the short hitches. logs/perf.log (beside
// sotn.log) gets one line for each frame longer than 1.5 frame times, a
// summary every 5 s and a line at each room entry with the load time.
// Main thread only, no allocation per frame. stdio keeps the lines in a
// 16 KB buffer that is written at each summary: an SD card write on each
// slow frame would make the next frame slow. Over 2 MB the file becomes
// logs/perf.prev.log.
//
// One frame runs from one VSync callback to the next. Its phases, by the
// marks of the main loop (src/dra/42398.c), in frame order:
//   gfx     .. Wide_PutEnvs: LoadPendingGfx, ReadPads
//   draw    .. PortMenu_Present: PutDrawEnv, DrawOTag (OT to GL draws)
//   tail    .. the loop top (PortMenu_Freeze): port menu, palettes, sound
//   game    .. PerfLog_BeforeVSync: logic, entities, OT build, UpdateCd
//   present .. the present's overlay call: blit, HD over, late draws
//   ovl     the other overlay calls (map hints, glitch ring readback)
//   gpu     .. the end of glFinish (PsyzVideoStats.last_draw_time_us)
//   wait    .. the VSync callback: swap and frame limiter (vsync wait)
//   other   time between marks out of this order: loading loops, FMV and
//           rewind call VSync outside the main loop
// io (port file reads, io.c) and music (music file open) are parts of the
// phases above, not more time.
//
// gpu holds the vsync wait under driver vsync on the Switch: the swap
// returns at once (wait stays near 0.15 ms) and gpu fills the frame up to
// 16.7 ms, also on a still screen with game 0.3 ms. Most likely the present
// waits for a free screen buffer, which comes at the vblank; which GL call
// blocks is inferred, not measured. The real GPU time shows only in a frame
// longer than one period: 0.4-1.6 ms in the 0.8.283 Switch 2 log. A true
// split needs a fence before the present blit inside psyz (sdl3_gl.c). The
// summary's "work" (frame - gpu - wait: CPU time of the frame) is the
// headroom to watch: 16.7 ms is the limit at 60 fps.
//
// sub: named parts inside the phases (pc.h PERF_SUB_*), exclusive time. The
// spike line lists those over 0.05 ms and the biggest; the summary has their
// averages. A frame blocked for over a second in gpu/wait (HOME menu, console
// sleep) is a "suspend" line, not a spike, and stays out of the statistics.
#include <game.h>
#include "pc.h"
#include <SDL3/SDL.h>
#include <psyz/overlay.h>
#include <psyz/video.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#ifdef __SWITCH__
#include <unistd.h>
#endif

#define LOG_PATH "logs/perf.log"
#define OLD_PATH "logs/perf.prev.log"
#define LOG_MAX (2L << 20)
#define SUMMARY_SECS 5
#define SPIKE_LINES 20 // per summary window; the summary counts the rest
#define BIN_US 250     // frame time histogram for p95 and p99
#define BINS 400       // up to 100 ms; the max is exact

extern int g_PerfLog;
int PortMenu_Room(void);

static const char* const names[PERF_PHASES] = {
    "gfx", "draw", "tail", "game", "present", "ovl", "gpu", "wait", "other"};
static const char* const sub_names[PERF_SUBS] = {
    "rewind",  "sound", "roommusic", "logic",  "render",  "prims",
    "cd",      "sync",  "map",       "satsfx", "palette", "hit",
    "player",  "stage", "satplay",   "hooks",  "maphints"};
#define SUB_DEPTH 8
#define SUSPEND_MS 1000 // a frame blocked this long: the system held the game
// the mark that comes before each mark in the main loop
static const signed char after[PERF_PHASES] = {
    [PERF_GFX] = PERF_WAIT,     [PERF_DRAW] = PERF_GFX,
    [PERF_TAIL] = PERF_DRAW,    [PERF_GAME] = PERF_TAIL,
    [PERF_PRESENT] = PERF_GAME, [PERF_OVL] = PERF_PRESENT,
    [PERF_GPU] = PERF_OVL,      [PERF_WAIT] = PERF_GPU,
    [PERF_OTHER] = -1};

static FILE* file;
static char buf[16384];
static long file_size;
static bool failed, hooked;
static PsyzOverlayFrameCB previous_present;
static SDL_ThreadID main_thread;
static Uint64 freq, t_mark, t_frame, t_window, t_start;
static int last; // the last mark
static unsigned long long frame_no;
static double write_ms, last_write_ms; // the file write of this frame, last

// this frame
static Uint64 acc[PERF_PHASES];
static double io_ms, music_ms;
static unsigned long long io_bytes;
static int io_depth;
static Uint64 io_t0;
static Uint64 sub_acc[PERF_SUBS], t_sub;
static signed char sub_stack[SUB_DEPTH];
static int sub_depth;

// this summary window
static double win_ms[PERF_PHASES], win_io_ms, win_music_ms, sum_ms, max_ms;
static double win_sub_ms[PERF_SUBS], work_max_ms;
static unsigned long long win_io_bytes;
static unsigned hist[BINS];
static unsigned frames, spikes, presents;
static u32 timer0;

// since the last frame of normal play, for the room line
static Uint64 t_play;
static double load_worst_ms, load_io_ms;
static unsigned long long load_io_bytes;

static double Ms(Uint64 ticks) { return ticks * 1000.0 / freq; }

static void Line(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vfprintf(file, fmt, ap);
    va_end(ap);
    file_size += n > 0 ? n : 0;
}

static bool NormalPlay(void) {
    return g_GameState == Game_Play && g_GameStep == Play_Default &&
           g_GameEngineStep == Engine_Normal;
}

// stage id and name, room, the player's map cell, game state and step
static void Where(void) {
    Line("st %02X '%s' room %d ", g_StageId & 0xFF, Castle_StageName(g_StageId),
         PortMenu_Room());
    if (g_GameState == Game_Play) {
        Line(
            "cell %d,%d ",
            g_Tilemap.left + ((PLAYER.posX.i.hi + g_Tilemap.scrollX.i.hi) >> 8),
            g_Tilemap.top + ((PLAYER.posY.i.hi + g_Tilemap.scrollY.i.hi) >> 8));
    }
    Line("gs %d/%d eng %d", g_GameState, g_GameStep, g_GameEngineStep);
}

void PerfLog_Mark(int phase) {
    if (!file) {
        return;
    }
    Uint64 now = SDL_GetPerformanceCounter();
    acc[last == after[phase] ? phase : PERF_OTHER] += now - t_mark;
    t_mark = now;
    last = phase;
}

void PerfLog_BeforeVSync(void) { PerfLog_Mark(PERF_GAME); }

static void OnPresent(void) {
    PerfLog_Mark(PERF_PRESENT);
    presents++;
    if (previous_present) {
        previous_present();
    }
    PerfLog_Mark(PERF_OVL);
}

void PerfLog_IoBegin(void) {
    if (file && SDL_GetCurrentThreadID() == main_thread && !io_depth++) {
        io_t0 = SDL_GetPerformanceCounter();
    }
}

void PerfLog_IoEnd(long bytes) {
    // the depth also falls when perf_log went off during the read
    if (SDL_GetCurrentThreadID() == main_thread && io_depth && !--io_depth &&
        file) {
        io_ms += Ms(SDL_GetPerformanceCounter() - io_t0);
        io_bytes += bytes > 0 ? bytes : 0;
    }
}

// The time since the last sub mark goes to the open part, if any.
static void SubCharge(Uint64 now) {
    if (sub_depth > 0 && sub_depth <= SUB_DEPTH) {
        sub_acc[sub_stack[sub_depth - 1]] += now - t_sub;
    }
    t_sub = now;
}

void PerfLog_SubBegin(int sub) {
    if (!file || SDL_GetCurrentThreadID() != main_thread) {
        return;
    }
    SubCharge(SDL_GetPerformanceCounter());
    if (sub_depth < SUB_DEPTH) {
        sub_stack[sub_depth] = (signed char)sub;
    }
    sub_depth++;
}

void PerfLog_SubEnd(int sub) {
    (void)sub; // the stack knows it; begin and end come in pairs
    if (!file || SDL_GetCurrentThreadID() != main_thread || !sub_depth) {
        return; // also when perf_log went on inside the part
    }
    SubCharge(SDL_GetPerformanceCounter());
    sub_depth--;
}

void PerfLog_Music(double ms) {
    if (file && SDL_GetCurrentThreadID() == main_thread) {
        music_ms += ms;
    }
}

void PerfLog_Flush(void) {
    if (file) {
        fflush(file);
    }
}

static void ResetWindow(Uint64 now) {
    memset(win_ms, 0, sizeof(win_ms));
    memset(win_sub_ms, 0, sizeof(win_sub_ms));
    memset(hist, 0, sizeof(hist));
    win_io_ms = win_music_ms = sum_ms = max_ms = work_max_ms = 0;
    win_io_bytes = 0;
    frames = spikes = presents = 0;
    timer0 = g_Timer;
    t_window = now;
}

static void Open(Uint64 now) {
    SDL_CreateDirectory("logs");
    file = fopen(LOG_PATH, "a");
    if (!file) {
        fprintf(stderr, "[perf] cannot open " LOG_PATH "\n");
        failed = true;
        return;
    }
    setvbuf(file, buf, _IOFBF, sizeof(buf));
    fseek(file, 0, SEEK_END);
    file_size = ftell(file);
    freq = SDL_GetPerformanceFrequency();
    main_thread = SDL_GetCurrentThreadID();
    if (!hooked) { // stays: other hooks may chain after this one
        previous_present = Psyz_OverlayFrameCB(OnPresent);
        hooked = true;
    }
    if (!t_start) {
        t_start = now;
    }
    t_mark = t_frame = t_play = now;
    last = PERF_WAIT;
    memset(acc, 0, sizeof(acc));
    memset(sub_acc, 0, sizeof(sub_acc));
    sub_depth = 0;
    io_ms = music_ms = 0;
    io_bytes = 0;
    ResetWindow(now);

    PsyzVideoStats vs = {0};
    Psyz_VideoStats(&vs);
    SDL_Time time = 0;
    SDL_DateTime dt = {0};
    SDL_GetCurrentTime(&time);
    SDL_TimeToDateTime(time, &dt, true);
    Line("start %04d-%02d-%02d %02d:%02d:%02d %s: target %.2f ms, spike over "
         "%.2f ms, %s\n",
         dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second,
         SDL_GetPlatform(), vs.target_frame_time_us / 1000,
         vs.target_frame_time_us * 1.5 / 1000,
         vs.using_driver_vsync ? "driver vsync (gpu holds the vsync wait)"
                               : "frame limiter");
    fprintf(stderr, "[perf] logging slow frames to " LOG_PATH "\n");
}

static void Rotate(void) {
    fclose(file);
    remove(OLD_PATH);
    rename(LOG_PATH, OLD_PATH); // may fail while GET /perf reads it: append
    file = fopen(LOG_PATH, "a");
    if (!file) {
        failed = true;
        return;
    }
    setvbuf(file, buf, _IOFBF, sizeof(buf));
    fseek(file, 0, SEEK_END);
    file_size = ftell(file);
}

static void Phases(const double* ms, double scale) {
    for (int i = 0; i < PERF_PHASES; i++) {
        Line(" %s %.2f", names[i], ms[i] * scale);
    }
}

// the parts of this frame over 0.05 ms and the biggest, at the line's end
static void Subs(const double* sub) {
    int top = -1;
    Line(" | sub");
    for (int i = 0; i < PERF_SUBS; i++) {
        if (sub[i] >= 0.05) {
            Line(" %s %.2f", sub_names[i], sub[i]);
            if (top < 0 || sub[i] > sub[top]) {
                top = i;
            }
        }
    }
    Line(" | top sub %s\n", top < 0 ? "none" : sub_names[top]);
}

static void Spike(double ms, double target, const double* ph,
                  const double* sub) {
    int top = PERF_GFX; // the biggest phase that is work, not the wait
    for (int i = 0; i < PERF_PHASES; i++) {
        if (i != PERF_WAIT && ph[i] > ph[top]) {
            top = i;
        }
    }
    int entities = 0, hd_draws = 0, hd_uploads = 0;
    for (int i = 0; i < TOTAL_ENTITY_COUNT; i++) {
        entities += g_Entities[i].entityId != 0;
    }
    Psyz_HdTexGetStats(&hd_draws, &hd_uploads); // filled with hd_stats off too
    unsigned prims =
        g_GpuUsage.gt4 + g_GpuUsage.g4 + g_GpuUsage.gt3 + g_GpuUsage.line +
        g_GpuUsage.sp16 + g_GpuUsage.tile + g_GpuUsage.sp;
    Line("spike t=%.3f f=%llu step %u frame %.2f ms x%.1f busy %.2f | ",
         Ms(t_frame - t_start) / 1000, frame_no, (unsigned)g_Timer, ms,
         ms / target, ms - ph[PERF_WAIT]);
    Where();
    Line(" |");
    Phases(ph, 1);
    Line(" | io %.2f ms %llu B music %.2f ms log %.2f ms | prims %u ent %d hd "
         "%d up %d | top %s",
         io_ms, io_bytes, music_ms, write_ms, prims, entities, hd_draws,
         hd_uploads, names[top]);
    Subs(sub);
}

// The lines to the card. On the Switch also fsync, as log_sync does for
// sotn.log: a HOME close loses what is only flushed. Its time is a field of
// its own (log), not a phase of the next frame.
static void Write(void) {
    Uint64 t0 = SDL_GetPerformanceCounter();
    fflush(file);
#ifdef __SWITCH__
    fsync(fileno(file));
#endif
    last_write_ms = Ms(SDL_GetPerformanceCounter() - t0);
}

static void Summary(Uint64 now) {
    double secs = Ms(now - t_window) / 1000;
    unsigned p95 = 0, p99 = 0, seen = 0;
    for (int i = 0; i < BINS; i++) {
        seen += hist[i];
        if (!p95 && seen * 100 >= frames * 95) {
            p95 = (i + 1) * BIN_US;
        }
        if (!p99 && seen * 100 >= frames * 99) {
            p99 = (i + 1) * BIN_US;
        }
    }
    Line("sum t=%.1f %.1f s | ", Ms(now - t_start) / 1000, secs);
    Where();
    Line(" | fps present %.1f step %.1f | frame avg %.2f p95 %.2f p99 %.2f "
         "max %.2f ms, %u spikes (%u not logged) | avg",
         presents / secs, (u32)(g_Timer - timer0) / secs, sum_ms / frames,
         p95 / 1000.0, p99 / 1000.0, max_ms, spikes,
         spikes > SPIKE_LINES ? spikes - SPIKE_LINES : 0);
    Phases(win_ms, 1.0 / frames);
    Line(" | io %.1f ms %llu B music %.1f ms | log %.1f ms | work avg %.2f max "
         "%.2f ms | avg sub",
         win_io_ms, win_io_bytes, win_music_ms, last_write_ms,
         (sum_ms - win_ms[PERF_GPU] - win_ms[PERF_WAIT]) / frames, work_max_ms);
    for (int i = 0; i < PERF_SUBS; i++) {
        Line(" %s %.2f", sub_names[i], win_sub_ms[i] / frames);
    }
    Line("\n");
    Write();
    if (file && file_size > LOG_MAX) {
        Rotate();
    }
    ResetWindow(now);
}

// the first stage room after a load, and each room change (port_menu.c)
void PerfLog_OnRoom(void) {
    if (!file) {
        return;
    }
    Uint64 now = SDL_GetPerformanceCounter();
    Line("room t=%.3f ", Ms(now - t_start) / 1000);
    Where();
    Line(" | load %.1f ms since play (worst frame %.2f ms), io %.1f ms %llu "
         "B\n",
         Ms(now - t_play), load_worst_ms, load_io_ms + io_ms,
         load_io_bytes + io_bytes);
}

// the VSync callback (sotn.c GameLoopCallback): the frame ends here
void PerfLog_Frame(void) {
    Uint64 now = SDL_GetPerformanceCounter();
    if (!g_PerfLog || failed) {
        if (file) {
            fclose(file);
            file = NULL;
        }
        return;
    }
    if (!file) {
        Open(now);
        return;
    }
    PsyzVideoStats vs = {0};
    Psyz_VideoStats(&vs);
    // glFinish ended last_draw_time_us after the previous VSync
    Uint64 fin = t_frame + (Uint64)(vs.last_draw_time_us * freq / 1e6);
    if (last == PERF_OVL && fin > t_mark && fin <= now) {
        acc[PERF_GPU] += fin - t_mark;
        t_mark = fin;
        last = PERF_GPU;
    }
    PerfLog_Mark(PERF_WAIT);

    SubCharge(now); // an open part's time so far is this frame's

    double ms = Ms(now - t_frame), ph[PERF_PHASES], sub[PERF_SUBS];
    double target = vs.target_frame_time_us > 0 ? vs.target_frame_time_us / 1000
                                                : 1000 / 59.94;
    for (int i = 0; i < PERF_PHASES; i++) {
        ph[i] = Ms(acc[i]);
    }
    for (int i = 0; i < PERF_SUBS; i++) {
        sub[i] = Ms(sub_acc[i]);
    }
    Uint64 frame_ticks = now - t_frame;
    t_frame = now;
    frame_no++;
    if (ph[PERF_GPU] + ph[PERF_WAIT] > SUSPEND_MS) {
        // the HOME menu or console sleep held the game in the present: no
        // spike, and the summary window leaves this time out
        Line("suspend t=%.3f f=%llu %.1f s (gpu %.1f wait %.1f) | ",
             Ms(now - t_start) / 1000, frame_no, ms / 1000,
             ph[PERF_GPU] / 1000, ph[PERF_WAIT] / 1000);
        Where();
        Line("\n");
        t_window += frame_ticks;
    } else {
        for (int i = 0; i < PERF_PHASES; i++) {
            win_ms[i] += ph[i];
        }
        for (int i = 0; i < PERF_SUBS; i++) {
            win_sub_ms[i] += sub[i];
        }
        frames++;
        sum_ms += ms;
        max_ms = SDL_max(max_ms, ms);
        work_max_ms =
            SDL_max(work_max_ms, ms - ph[PERF_GPU] - ph[PERF_WAIT]);
        hist[SDL_min((int)(ms * 1000 / BIN_US), BINS - 1)]++;
        win_io_ms += io_ms;
        win_io_bytes += io_bytes;
        win_music_ms += music_ms;
        if (ms > target * 1.5 && ++spikes <= SPIKE_LINES) {
            Spike(ms, target, ph, sub);
        }
    }
    if (NormalPlay()) {
        t_play = now;
        load_worst_ms = load_io_ms = 0;
        load_io_bytes = 0;
    } else {
        load_worst_ms = SDL_max(load_worst_ms, ms);
        load_io_ms += io_ms;
        load_io_bytes += io_bytes;
    }
    memset(acc, 0, sizeof(acc));
    memset(sub_acc, 0, sizeof(sub_acc));
    io_ms = music_ms = 0;
    io_bytes = 0;
    write_ms = 0;
    if (now - t_window >= SUMMARY_SECS * freq) {
        Summary(now);
        Uint64 t1 = SDL_GetPerformanceCounter();
        acc[PERF_OTHER] += t1 - t_mark; // the next frame: not its gfx phase
        t_mark = t_sub = t1;
        write_ms = last_write_ms;
    }
}

// at exit (main.c PortShutdown)
void PerfLog_Shutdown(void) {
    if (file) {
        Write();
        fclose(file);
        file = NULL;
    }
    failed = true; // no new file after this
}
