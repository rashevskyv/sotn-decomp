// SPDX-License-Identifier: AGPL-3.0-or-later
// perf_log (sotn.ini): find the short hitches. logs/perf.log (beside
// sotn.log) gets one line for each frame that is late (longer than 1.5 frame
// times: a missed vsync) or over (work plus glFinish above 16.67 ms), three
// lines every 5 s (sum, present, gpu), a line at
// each room entry with the load time and one when the Switch docks or
// undocks. Measured on the main thread, no allocation per frame. The lines go
// to one of two 64 KB buffers; a worker thread writes a full one to the card
// (open, append, sync, close, rotate), so the game thread never waits for the card.
// The file is open only during a write: on the Switch no one else can read a
// file that is open for writing (GET /perf). Over 2 MB the file becomes
// logs/perf.prev.log.
//
// One frame runs from one VSync callback to the next. Its phases, by the
// marks of the main loop (src/dra/42398.c), in frame order:
//   gfx     .. Wide_PutEnvs: the VSync callback's hooks, the rest of VSync,
//           LoadPendingGfx, ReadPads
//   draw    .. PortMenu_Present: PutDrawEnv, DrawOTag (OT to GL draws)
//   tail    .. the loop top (PortMenu_Freeze): port menu, palettes, sound
//   game    .. PerfLog_BeforeVSync: logic, entities, OT build, UpdateCd
//   acquire the first GL call on the window: the wait for a free window
//           buffer (psyz measures it; it is taken out of present and wait)
//   present .. the present's overlay call: blit or shader, HD over, map
//   ovl     the other overlay calls (map hints, glitch ring readback)
//   gpu     .. the end of glFinish (PsyzVideoStats.last_draw_time_us); with
//           gl_finish = 0 on the Switch: the time before the swap
//   wait    .. the VSync callback: swap and frame limiter
//   other   time between marks out of this order: loading loops, FMV and
//           rewind call VSync outside the main loop
// io (port file reads, io.c) and music (music file open) are parts of the
// phases above, not more time.
//
// work is the CPU time of the frame without its waits: frame - acquire -
// glFinish - swap - limiter sleep. 16.7 ms is the limit at 60 fps. The
// "present" line splits the present (psyz Psyz_PresentTimes); the "gpu" line
// has the GPU time of each pass by timer query (some frames late), times the
// ratio measured at the open. "serial": no timer, every 8th present ends each
// pass in a glFinish. "-": not measured. The queries run only with perf_log =
// 2 and in a benchmark: on the Switch each one needs a barrier that drains
// the GPU.
//
// sub: named parts inside the phases (pc.h PERF_SUB_*), exclusive time. The
// spike line lists those over 0.05 ms and the biggest; the summary has their
// averages. A frame over a second (HOME menu, console sleep, a stage load) is
// a "suspend" line with its phases, not a spike, and stays out of the
// statistics.
//
// A benchmark (PerfLog_Bench*) writes one row per section to its own file,
// through the same worker, with perf_log on or off.
#include <game.h>
#include "pc.h"
#include <SDL3/SDL.h>
#include <psyz/audio.h>
#include <psyz/overlay.h>
#include <psyz/video.h>
#include "glitch_ring.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#ifdef __SWITCH__
#include <unistd.h>
// libnx: <switch.h> does not mix with the psyz types
int appletGetOperationMode(void); // 0 handheld, 1 console (docked)
unsigned svcGetCurrentProcessorNumber(void);
#endif

#define LOG_PATH "logs/perf.log"
#define OLD_PATH "logs/perf.prev.log"
#define LOG_MAX (2L << 20)
#define OUT_CAP (64 << 10)
#define REC_CAP 4096
#define BENCH_CAP (192 << 10)
#define BENCH_WARMUP 30 // frames of a section left out of its averages
#define SUMMARY_SECS 5
#define SPIKE_LINES 20   // per summary window; the summary counts the rest
#define BIN_US 250       // histogram for the percentiles
#define BINS 400         // up to 100 ms; the max is exact
#define LATE_PERIODS 1.5 // over this many periods: a missed vsync
#define OVER_MS 16.67    // own work + GPU wait over this: too dear for 60 fps
#define SUSPEND_MS 1000

extern int g_PerfLog;
extern const char* const shader_names[]; // ini_keys.c
int PortMenu_Room(void);
int PortMenu_IsOpen(void);

static const char* const names[PERF_PHASES] = {
    "gfx",     "draw", "tail", "game", "acquire",
    "present", "ovl",  "gpu",  "wait", "other"};
static const char* const sub_names[PERF_SUBS] = {
    "rewind",  "sound",    "roommusic", "logic",  "render",   "prims",
    "cd",      "sync",     "map",       "satsfx", "palette",  "hit",
    "player",  "stage",    "satplay",   "hooks",  "maphints", "room",
    "loadgfx", "readpads", "pads",      "vblank", "replay",   "castleview",
    "editor",  "switch",   "haptic",    "ftp",    "ini",      "mappic"};
_Static_assert(PERF_SUBS == 30, "a name per sub");
#define SUB_DEPTH 8
// the mark that comes before each mark in the main loop
static const signed char after[PERF_PHASES] = {
    [PERF_GFX] = PERF_WAIT,     [PERF_DRAW] = PERF_GFX,
    [PERF_TAIL] = PERF_DRAW,    [PERF_GAME] = PERF_TAIL,
    [PERF_PRESENT] = PERF_GAME, [PERF_OVL] = PERF_PRESENT,
    [PERF_GPU] = PERF_OVL,      [PERF_WAIT] = PERF_GPU,
    [PERF_ACQUIRE] = -1,        [PERF_OTHER] = -1};

// what a frame adds to the window and to a benchmark section
enum {
    M_FRAME,
    M_WORK,
    M_COST, // work + finish
    M_ACQUIRE,
    M_PICTURE,
    M_UNDERLAY,
    M_OVERLAY,
    M_FINISH,
    M_SWAP,
    M_LIMIT,
    M_INPUT,
    M_BUFFER,
    M_SYNC,
    M_LOAD,
    M_LOADS,
    M_LOAD_KB,
    M_FLUSHES,
    M_STORE,
    M_STORES,
    M_LD_VRAM, // parts of M_LOAD
    M_LD_CANVAS,
    M_POINTS, // uploads drawn as points
    M_SAME,   // uploads skipped: VRAM had these pixels
    M_GPU_ST, // of M_STORES: read from the GPU, not from RAM
    M_RING,   // the glitch ring's GL calls
    METRICS
};
typedef struct {
    unsigned frames, late, over, inputs, presents, long_n;
    double long_ms; // the longest frame over SUSPEND_MS (benchmark)
    double sum[METRICS], max[METRICS];
    double gpu_sum[PSYZ_GPU_PASSES], gpu_max[PSYZ_GPU_PASSES];
    unsigned gpu_n[PSYZ_GPU_PASSES];
    unsigned hist[BINS], work_hist[BINS], cost_hist[BINS];
} PerfStats;

// --- writer: the only code that writes to the card (the tests cut it out)
static bool failed; // after the exit: no new log
static char out[2][OUT_CAP]; // one fills, the worker writes the other
static int out_cur;
static size_t out_len;
static char rec[REC_CAP]; // the line being built
static int rec_len;
static unsigned lines, dropped; // since the start
static char bench_text[BENCH_CAP], bench_out[BENCH_CAP], bench_path[256];
static size_t bench_len;
static bool bench_dirty;
static struct {
    const char* log;
    size_t log_len, bench_len;
} job;
static SDL_Thread* worker;
static SDL_Semaphore* wake;
static SDL_AtomicInt busy, quit;
static double card_ms;            // the last write
static SDL_AtomicInt write_fails; // a full card

// Open, write, sync, close (a HOME close loses what is only flushed). Returns
// the file size after the write.
static long Card(
    const char* path, const char* mode, const char* data, size_t len) {
    FILE* f;
    // on the Switch a GET that reads the file blocks the open: the worker
    // (never the game thread) tries again for 30 s
    for (int i = 0; !(f = fopen(path, mode)) && i < 300 && worker &&
                    !SDL_GetAtomicInt(&quit);
         i++) {
        SDL_Delay(100);
    }
    bool ok = f && fwrite(data, 1, len, f) == len;
    long size = f ? ftell(f) : 0;
#ifdef __SWITCH__
    if (f && !fflush(f)) {
        fsync(fileno(f));
    }
#endif
    if (f && fclose(f)) {
        ok = false;
    }
    if (!ok && !SDL_AddAtomicInt(&write_fails, 1)) {
        fprintf(stderr, "[perf] a write of %s failed: is the card full?\n",
                path);
    }
    return size;
}

static void DoJob(void) {
    Uint64 t0 = SDL_GetPerformanceCounter();
    if (job.log_len && Card(LOG_PATH, "a", job.log, job.log_len) > LOG_MAX) {
        remove(OLD_PATH);
        rename(LOG_PATH, OLD_PATH); // fails while GET /perf reads it: later
    }
    if (job.bench_len) {
        Card(bench_path, "w", bench_out, job.bench_len);
    }
    card_ms = (SDL_GetPerformanceCounter() - t0) * 1000.0 /
              SDL_GetPerformanceFrequency();
}

static int Worker(void* arg) {
    (void)arg;
    for (;;) {
        SDL_WaitSemaphore(wake);
        if (SDL_GetAtomicInt(&busy)) {
            DoJob();
            SDL_SetAtomicInt(&busy, 0);
        }
        if (SDL_GetAtomicInt(&quit)) {
            return 0;
        }
    }
}

// Hands the filled buffer to the worker; without threads it writes here.
// false: the worker still writes the last one, the buffer goes on filling.
static bool Submit(bool direct) {
    if (SDL_GetAtomicInt(&busy)) {
        return false;
    }
    if (!out_len && !bench_dirty) {
        return true;
    }
    job.log = out[out_cur];
    job.log_len = out_len;
    out_cur ^= 1;
    out_len = 0;
    job.bench_len = 0;
    if (bench_dirty) {
        memcpy(bench_out, bench_text, bench_len);
        job.bench_len = bench_len;
        bench_dirty = false;
    }
#ifndef __EMSCRIPTEN__
    if (!direct && !worker) {
        if (!wake) {
            wake = SDL_CreateSemaphore(0);
        }
        SDL_SetAtomicInt(&quit, 0);
        worker = wake ? SDL_CreateThread(Worker, "perf-log", NULL) : NULL;
    }
    if (!direct && worker) {
        SDL_SetAtomicInt(&busy, 1);
        SDL_SignalSemaphore(wake);
        return true;
    }
#endif
    DoJob();
    return true;
}

// Joins the worker and writes all that is left, on this thread.
static void Drain(void) {
    if (worker) {
        SDL_SetAtomicInt(&quit, 1);
        SDL_SignalSemaphore(wake);
        SDL_WaitThread(worker, NULL);
        worker = NULL;
    }
    Submit(true);
}

// Builds a log line; it enters the buffer whole at its '\n', or is dropped.
static void Line(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(rec + rec_len, REC_CAP - rec_len, fmt, ap);
    va_end(ap);
    if (n > 0) {
        rec_len = SDL_min(rec_len + n, REC_CAP - 1);
    }
    if (rec_len == REC_CAP - 1) {
        rec[rec_len - 1] = '\n'; // cut
    }
    if (rec_len && rec[rec_len - 1] == '\n') {
        if (out_len + rec_len <= OUT_CAP) {
            memcpy(out[out_cur] + out_len, rec, rec_len);
            out_len += rec_len;
            lines++;
        } else {
            dropped++;
        }
        rec_len = 0;
    }
}
// --- writer end

static bool running; // frames are measured: the log or a benchmark
static bool logging; // logs/perf.log is open
static bool hooked;
static PsyzOverlayFrameCB previous_present;
static SDL_ThreadID main_thread;
static Uint64 freq, t_mark, t_frame, t_window, t_start;
static int last; // the last mark
static unsigned long long frame_no;
static int op_mode = -1;
static bool after_suspend;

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
static PerfStats win;
static double win_ms[PERF_PHASES], win_sub_ms[PERF_SUBS];
static double win_io_ms, win_music_ms;
static unsigned long long win_io_bytes;
static unsigned spikes;
static u32 timer0;
static PsyzPresentTimes last_pt; // the state of the last present

// the benchmark
static bool bench_on, section_on;
static bool bench_gpu = true; // PerfLog_BenchGpuTimers
static int level;             // g_PerfLog the timers are set for
static char section[64];
static PerfStats bench;
static unsigned section_seen;
static double section_first_ms;

// since the last frame of normal play, for the room line
static Uint64 t_play;
static double load_worst_ms, load_io_ms;
static unsigned long long load_io_bytes;

static double Ms(Uint64 ticks) { return ticks * 1000.0 / freq; }

static const char* ModeName(void) {
#ifdef __SWITCH__
    return appletGetOperationMode() ? "docked" : "handheld";
#else
    return "pc";
#endif
}

// version, mode, shader and sizes: on every summary line
static const char* Tag(const PsyzPresentTimes* p) {
    static char s[160];
    snprintf(s, sizeof(s),
             "v%s %s shader %s window %dx%d res %dx canvas %dx%d gl_finish %d",
             SOTN_VERSION, ModeName(), shader_names[p->shader], p->window_w,
             p->window_h, p->internal_res, p->canvas_w, p->canvas_h, p->finish);
    return s;
}

static const char* TimerNote(void) {
    static char s[96];
    char measured[64] = "";
    if (last_pt.gpu_measured && last_pt.gpu_measured != last_pt.gpu_ratio) {
        snprintf(measured, sizeof(measured), " (measured %.2f, not used)",
                 last_pt.gpu_measured);
    }
    if (last_pt.gpu_timer == 1) {
        snprintf(
            s, sizeof(s), "yes, ratio %.2f%s", last_pt.gpu_ratio, measured);
    } else if (last_pt.gpu_timer == 2) {
        snprintf(s, sizeof(s), "no, serial every 8th present%s", measured);
    } else {
        snprintf(s, sizeof(s), "off (perf_log 2)");
    }
    return s;
}

static const char* TimerName(int timer) {
    return timer == 1 ? "query" : timer == 2 ? "serial" : "none";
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
    if (!running) {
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
    if (previous_present) {
        previous_present();
    }
    PerfLog_Mark(PERF_OVL);
}

void PerfLog_IoBegin(void) {
    if (running && SDL_GetCurrentThreadID() == main_thread && !io_depth++) {
        io_t0 = SDL_GetPerformanceCounter();
    }
}

void PerfLog_IoEnd(long bytes) {
    // the depth also falls when perf_log went off during the read
    if (SDL_GetCurrentThreadID() == main_thread && io_depth && !--io_depth &&
        running) {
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
    if (!running || SDL_GetCurrentThreadID() != main_thread) {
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
    if (!running || SDL_GetCurrentThreadID() != main_thread || !sub_depth) {
        return; // also when perf_log went on inside the part
    }
    SubCharge(SDL_GetPerformanceCounter());
    sub_depth--;
}

void PerfLog_Music(double ms) {
    if (running && SDL_GetCurrentThreadID() == main_thread) {
        music_ms += ms;
    }
}

// waits for the worker's write, 200 ms at most
static void WaitWriter(void) {
    for (int i = 0; i < 200 && SDL_GetAtomicInt(&busy); i++) {
        SDL_Delay(1);
    }
}

// the editor reads the file (editor_net.c): all lines go to the card now
void PerfLog_Flush(void) {
    if (logging) {
        WaitWriter();
        Submit(false);
        WaitWriter();
    }
}

static void ResetWindow(Uint64 now) {
    memset(&win, 0, sizeof(win));
    memset(win_ms, 0, sizeof(win_ms));
    memset(win_sub_ms, 0, sizeof(win_sub_ms));
    win_io_ms = win_music_ms = 0;
    win_io_bytes = 0;
    spikes = 0;
    timer0 = g_Timer;
    t_window = now;
}

// what piled up in psyz while no one read it
static void DropPsyzTimes(void) {
    unsigned a, b;
    int core;
    Psyz_PresentTimes(&last_pt);
    Psyz_VSyncTimes(&a, &b);
    Psyz_AudioPerf(&a, &core);
    Psyz_AudioLongestGapUs();
}

static void Start(Uint64 now) {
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
    DropPsyzTimes();
    running = true;
}

// GPU passes: the benchmark, and perf_log = 2 (on the Switch each query
// drains the GPU)
static bool WantGpu(void) {
    return bench_on ? bench_gpu : logging && g_PerfLog >= 2;
}

static void Timers(void) { Psyz_GpuTimers(WantGpu()); }

// The GPU timer against the clock (once; 20 ms or more). Its time is not the
// frame's: every start mark moves past it.
static void Calibrate(void) {
    Uint64 t0 = SDL_GetPerformanceCounter();
    Timers();
    if (WantGpu()) {
        Psyz_GpuTimerCalibrate();
    }
    Psyz_PresentTimes(&last_pt);
    Uint64 dt = SDL_GetPerformanceCounter() - t0;
    t_mark += dt;
    t_frame += dt;
    t_sub += dt;
    t_window += dt;
    t_play += dt;
}

static void LogOpen(void) {
    Drain();
    SDL_CreateDirectory("logs");
    logging = true;
    level = g_PerfLog;
    Calibrate();
    ResetWindow(t_frame);
    op_mode = -1;

    PsyzVideoStats vs = {0};
    Psyz_VideoStats(&vs);
    SDL_Time time = 0;
    SDL_DateTime dt = {0};
    SDL_GetCurrentTime(&time);
    SDL_TimeToDateTime(time, &dt, true);
#ifdef __SWITCH__
    const char* barrier = last_pt.gpu_barrier ? "yes" : "no";
#else
    const char* barrier = "n/a";
#endif
    char clocks[96] = "";
#ifdef __SWITCH__
    SwitchNx_Clocks(clocks, sizeof(clocks));
#endif
    Line("start %04d-%02d-%02d %02d:%02d:%02d %s v%s %s perf_log %d: target "
         "%.2f ms, late over %.2f ms, over: work+finish over %.2f ms, %s | GL "
         "%s, %s, barrier %s | gpu timer: %s | %s\n",
         dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second,
         SDL_GetPlatform(), SOTN_VERSION, ModeName(), g_PerfLog,
         vs.target_frame_time_us / 1000,
         vs.target_frame_time_us * LATE_PERIODS / 1000, OVER_MS,
         vs.using_driver_vsync ? "driver vsync" : "frame limiter",
         last_pt.gl_renderer ? last_pt.gl_renderer : "?",
         last_pt.gl_version ? last_pt.gl_version : "?", barrier, TimerNote(),
         clocks);
    Submit(false);
    fprintf(stderr, "[perf] logging slow frames to " LOG_PATH "\n");
}

static void LogClose(void) {
    Drain();
    logging = false;
    rec_len = 0;
}

static void Add(
    PerfStats* s, const double* v, const PsyzPresentTimes* p, double target) {
    unsigned samples = 0;
    for (int i = 0; i < PSYZ_GPU_PASSES; i++) {
        if (p->gpu_n[i]) {
            double ms = p->gpu_us[i] / 1000.0;
            s->gpu_sum[i] += ms;
            s->gpu_n[i] += p->gpu_n[i];
            samples += p->gpu_n[i];
            s->gpu_max[i] = SDL_max(s->gpu_max[i], ms / p->gpu_n[i]);
        }
    }
    if (s == &bench && p->gpu_timer == 2 && samples) {
        return; // a serial sample waits for the GPU: no normal frame time
    }
    s->frames++;
    s->presents += p->presents;
    s->late += v[M_FRAME] > target * LATE_PERIODS;
    s->over += v[M_COST] > OVER_MS;
    s->inputs += v[M_INPUT] > 0;
    for (int i = 0; i < METRICS; i++) {
        s->sum[i] += v[i];
        s->max[i] = SDL_max(s->max[i], v[i]);
    }
    s->hist[SDL_min((int)(v[M_FRAME] * 1000 / BIN_US), BINS - 1)]++;
    s->work_hist[SDL_clamp((int)(v[M_WORK] * 1000 / BIN_US), 0, BINS - 1)]++;
    s->cost_hist[SDL_clamp((int)(v[M_COST] * 1000 / BIN_US), 0, BINS - 1)]++;
}

static double Percentile(const unsigned* hist, unsigned frames, int pct) {
    unsigned seen = 0;
    for (int i = 0; i < BINS; i++) {
        seen += hist[i];
        if (seen * 100 >= frames * pct) {
            return (i + 1) * BIN_US / 1000.0;
        }
    }
    return 0;
}

static double Avg(const PerfStats* s, int m) {
    return s->frames ? s->sum[m] / s->frames : 0;
}

static double GpuAvg(const PerfStats* s, int pass) {
    return s->gpu_n[pass] ? s->gpu_sum[pass] / s->gpu_n[pass] : 0;
}

// "avg/max (samples)" of a GPU pass; "-": not measured
static const char* GpuText(const PerfStats* s, int pass) {
    static char text[PSYZ_GPU_PASSES][32];
    if (!s->gpu_n[pass]) {
        return "-";
    }
    snprintf(text[pass], sizeof(text[pass]), "%.2f/%.2f (%u)", GpuAvg(s, pass),
             s->gpu_max[pass], s->gpu_n[pass]);
    return text[pass];
}

static void Phases(const double* ms, double scale) {
    for (int i = 0; i < PERF_PHASES; i++) {
        Line(" %s %.2f", names[i], ms[i] * scale);
    }
}

// the parts of this frame over 0.05 ms and the biggest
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
    Line(" | top sub %s", top < 0 ? "none" : sub_names[top]);
}

static void Spike(
    const double* v, double target, const double* ph, const double* sub) {
    int top = PERF_GFX; // the biggest phase that is work, not a wait
    for (int i = 0; i < PERF_PHASES; i++) {
        if (i != PERF_WAIT && i != PERF_ACQUIRE && ph[i] > ph[top]) {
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
    Line("spike t=%.3f f=%llu step %u frame %.2f ms x%.1f work %.2f "
         "work+finish %.2f%s%s | ",
         Ms(t_frame - t_start) / 1000, frame_no, (unsigned)g_Timer, v[M_FRAME],
         v[M_FRAME] / target, v[M_WORK], v[M_COST],
         v[M_FRAME] > target * LATE_PERIODS ? " late" : "",
         v[M_COST] > OVER_MS ? " over" : "");
    Where();
    // 1: the port menu freezes the game
    Line(" menu %d", PortMenu_IsOpen());
    Line(" |");
    Phases(ph, 1);
    Line(" | io %.2f ms %llu B music %.2f ms | prims %u ent %d hd %d up %d | "
         "top %s",
         io_ms, io_bytes, music_ms, prims, entities, hd_draws, hd_uploads,
         names[top]);
    Line(" | picture %.2f underlay %.2f overlay %.2f finish %.2f swap %.2f "
         "limit %.2f flush %.0f load %.0f/%.0f KB %.2f buffer %.2f sync %.2f",
         v[M_PICTURE], v[M_UNDERLAY], v[M_OVERLAY], v[M_FINISH], v[M_SWAP],
         v[M_LIMIT], v[M_FLUSHES], v[M_LOADS], v[M_LOAD_KB], v[M_LOAD],
         v[M_BUFFER], v[M_SYNC]);
    Line(" store %.0f x %.2f points %.0f same %.0f gpuread %.0f ring %.2f",
         v[M_STORES], v[M_STORE], v[M_POINTS], v[M_SAME], v[M_GPU_ST],
         v[M_RING]);
    Subs(sub);
    Line(" | %s\n", Tag(&last_pt));
}

static void Summary(Uint64 now) {
    double secs = Ms(now - t_window) / 1000;
    double t = Ms(now - t_start) / 1000;
    unsigned n = win.frames ? win.frames : 1;

    Line("sum t=%.1f %.1f s | %s | ", t, secs, Tag(&last_pt));
    Where();
    Line(" | fps present %.1f step %.1f | frame avg %.2f p95 %.2f p99 %.2f "
         "max %.2f ms, %u late, %u over, %u spikes (%u not logged), %u lines "
         "dropped, %d write failures | work avg %.2f p99 %.2f max %.2f ms | "
         "work+finish avg %.2f p95 %.2f p99 %.2f max %.2f ms | avg",
         win.presents / secs, (u32)(g_Timer - timer0) / secs,
         Avg(&win, M_FRAME), Percentile(win.hist, win.frames, 95),
         Percentile(win.hist, win.frames, 99), win.max[M_FRAME], win.late,
         win.over, spikes, spikes > SPIKE_LINES ? spikes - SPIKE_LINES : 0,
         dropped, SDL_GetAtomicInt(&write_fails), Avg(&win, M_WORK),
         Percentile(win.work_hist, win.frames, 99), win.max[M_WORK],
         Avg(&win, M_COST), Percentile(win.cost_hist, win.frames, 95),
         Percentile(win.cost_hist, win.frames, 99), win.max[M_COST]);
    Phases(win_ms, 1.0 / n);
    Line(" | io %.1f ms %llu B music %.1f ms | log %.1f ms on its thread | "
         "avg sub",
         win_io_ms, win_io_bytes, win_music_ms, card_ms);
    for (int i = 0; i < PERF_SUBS; i++) {
        Line(" %s %.2f", sub_names[i], win_sub_ms[i] / n);
    }
    Line("\n");

    char pad[32] = "-";
    if (win.inputs) {
        snprintf(pad, sizeof(pad), "%.2f/%.2f ms",
                 win.sum[M_INPUT] / win.inputs, win.max[M_INPUT]);
    }
#define PAIR(m) Avg(&win, m), win.max[m]
    Line("present t=%.1f | %s | ms avg/max: acquire %.2f/%.2f picture "
         "%.2f/%.2f underlay %.2f/%.2f overlay %.2f/%.2f finish %.2f/%.2f "
         "swap %.2f/%.2f limit %.2f/%.2f | flushes %.1f/%.0f buffer "
         "%.2f/%.2f | loads %.1f/%.0f %.0f/%.0f KB %.2f/%.2f ms | store "
         "%.2f/%.0f %.2f/%.2f ms | sync "
         "%.2f/%.2f | pad to swap %s\n",
         t, Tag(&last_pt), PAIR(M_ACQUIRE), PAIR(M_PICTURE), PAIR(M_UNDERLAY),
         PAIR(M_OVERLAY), PAIR(M_FINISH), PAIR(M_SWAP), PAIR(M_LIMIT),
         PAIR(M_FLUSHES), PAIR(M_BUFFER), PAIR(M_LOADS), PAIR(M_LOAD_KB),
         PAIR(M_LOAD), PAIR(M_STORES), PAIR(M_STORE), PAIR(M_SYNC), pad);
#undef PAIR

    Line("gpu t=%.1f | %s | %s ratio %.2f | ms avg/max (samples): game %s "
         "picture %s underlay %s rest %s",
         t, Tag(&last_pt), TimerName(last_pt.gpu_timer), last_pt.gpu_ratio,
         GpuText(&win, PSYZ_GPU_GAME), GpuText(&win, PSYZ_GPU_PICTURE),
         GpuText(&win, PSYZ_GPU_MAP), GpuText(&win, PSYZ_GPU_REST));
    unsigned slowest = 0;
    int audio_core = -1;
    Psyz_AudioPerf(&slowest, &audio_core);
#ifdef __SWITCH__
    Line(
        " | core main %u audio %d", svcGetCurrentProcessorNumber(), audio_core);
#endif
    // gap: time between callback starts, about one buffer (23 ms on Switch);
    // far above that, the sound had a hole
    Line(" | audio callback max %.2f ms gap max %.2f ms\n", slowest / 1000.0,
         Psyz_AudioLongestGapUs() / 1000.0);
    Submit(false);
    ResetWindow(now);
}

// the first stage room after a load, and each room change (port_menu.c)
void PerfLog_OnRoom(void) {
    if (!logging) {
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

static void BenchPrint(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(bench_text + bench_len, BENCH_CAP - bench_len, fmt, ap);
    va_end(ap);
    if (n > 0) {
        bench_len = SDL_min(bench_len + n, BENCH_CAP - 1);
    }
}

static void BenchRow(void) {
    const PerfStats* s = &bench;
    const PsyzPresentTimes* p = &last_pt;
    char canvas[16], window[16];
    snprintf(canvas, sizeof(canvas), "%dx%d", p->canvas_w, p->canvas_h);
    snprintf(window, sizeof(window), "%dx%d", p->window_w, p->window_h);
    double cost99 = Percentile(s->cost_hist, s->frames, 99);
    BenchPrint("%-56s %-9s %3d %3d %9s %9s %6u %5.1f %4u %4u", section,
               shader_names[p->shader], p->finish, p->internal_res, canvas,
               window, s->frames,
               s->sum[M_FRAME] > 0 ? s->frames * 1000.0 / s->sum[M_FRAME] : 0,
               s->late, s->over);
    BenchPrint(
        " %6.2f %6.2f %6.2f %7.2f %8.2f %8.2f %8.2f", Avg(s, M_FRAME),
        Percentile(s->hist, s->frames, 95), Percentile(s->hist, s->frames, 99),
        s->max[M_FRAME], Avg(s, M_WORK),
        Percentile(s->work_hist, s->frames, 99), s->max[M_WORK]);
    BenchPrint(" %6.2f %6.2f %6.2f %8.2f %7.2f %6.2f %6.2f %6s",
               Percentile(s->cost_hist, s->frames, 95), cost99, s->max[M_COST],
               s->frames ? OVER_MS - cost99 : 0, Avg(s, M_ACQUIRE),
               Avg(s, M_FINISH), Avg(s, M_SWAP), TimerName(p->gpu_timer));
    for (int i = 0; i < PSYZ_GPU_PASSES; i++) {
        BenchPrint(" %18s", GpuText(s, i));
    }
    BenchPrint(" %7.1f %5.0f %6.2f %4u %8.0f", Avg(s, M_FLUSHES),
               s->sum[M_LOADS], section_first_ms, s->long_n, s->long_ms);
    // vsyncs with no new frame: right with finish 0 too, where "late" is not
    BenchPrint(" %6.0f %6.2f %6.2f %6.2f %6.2f %6.0f %6.0f %7.0f %6.2f %8.2f",
               SDL_max(0, SDL_round(s->sum[M_FRAME] * 60 / 1000) - s->frames),
               Avg(s, M_LOAD), s->max[M_LOAD], Avg(s, M_LD_VRAM),
               Avg(s, M_LD_CANVAS), s->sum[M_POINTS], s->sum[M_SAME],
               s->sum[M_GPU_ST], Avg(s, M_RING), s->max[M_RING]);
    // the present callback (the glitch ring is in it) and the finish
    BenchPrint(" %7.2f %8.2f %8.2f\n", Avg(s, M_OVERLAY), s->max[M_OVERLAY],
               s->max[M_FINISH]);
}

void PerfLog_BenchSection(const char* name) {
    if (!bench_on) {
        return;
    }
    if (section_on && (section_seen || bench.long_n)) {
        BenchRow();
        bench_dirty = true;
        Submit(false); // busy: PerfLog_Frame tries again
    }
    section_on = name != NULL;
    if (name) {
        snprintf(section, sizeof(section), "%s", name);
        memset(&bench, 0, sizeof(bench));
        section_seen = 0;
        section_first_ms = 0;
    }
}

void PerfLog_BenchOpen(const char* path, const char* header) {
    PerfLog_BenchClose();
    if (!running) {
        Start(SDL_GetPerformanceCounter());
    }
    Drain();
    SDL_CreateDirectory("logs");
    snprintf(bench_path, sizeof(bench_path), "%s", path);
    bench_len = 0;
    bench_on = true;
    bench_gpu = true;
    section_on = false;
    Calibrate();
    size_t len = header ? strlen(header) : 0;
    if (len) {
        BenchPrint("%s%s", header, header[len - 1] == '\n' ? "" : "\n");
    }
    BenchPrint("v%s %s | gpu timer: %s | ms; gpu avg/max (samples), -: not "
               "measured | late: over %.1f periods; over: work+finish (wf) "
               "over %.2f ms; headroom: %.2f - wf p99 (fin 1: CPU and GPU in "
               "turn; fin 0: CPU only, read fps and late; switch and enter "
               "rows: too few frames) | first: worst of the "
               "first %d frames, left out elsewhere | long: frames over %d ms, "
               "left out, and the longest\n",
               SOTN_VERSION, ModeName(), TimerNote(), LATE_PERIODS, OVER_MS,
               OVER_MS, BENCH_WARMUP, SUSPEND_MS);
    BenchPrint("%-56s %-9s %3s %3s %9s %9s %6s %5s %4s %4s", "name", "shader",
               "fin", "res", "canvas", "window", "frames", "fps", "late",
               "over");
    BenchPrint(" %6s %6s %6s %7s %8s %8s %8s", "avg", "p95", "p99", "worst",
               "work_avg", "work_p99", "work_max");
    BenchPrint(" %6s %6s %6s %8s %7s %6s %6s %6s", "wf_p95", "wf_p99", "wf_max",
               "headroom", "acquire", "finish", "swap", "gpu");
    BenchPrint(" %18s %18s %18s %18s %7s %5s %6s %4s %8s", "game", "picture",
               "underlay", "rest", "flushes", "loads", "first", "long",
               "longest");
    BenchPrint(" %6s %6s %6s %6s %6s %6s %6s %7s %6s %8s", "missed", "load",
               "ld_max", "vram", "canvas", "points", "same", "gpuread", "ring",
               "ring_max");
    BenchPrint(" %7s %8s %8s\n", "ovl", "ovl_max", "fin_max");
    bench_dirty = true;
    Submit(false);
}

void PerfLog_BenchNote(const char* line) {
    if (bench_on) {
        BenchPrint("%s\n", line);
        bench_dirty = true;
    }
}

void PerfLog_BenchGpuTimers(bool on) {
    bench_gpu = on;
    Timers();
}

void PerfLog_BenchClose(void) {
    if (!bench_on) {
        return;
    }
    PerfLog_BenchSection(NULL);
    bench_on = false;
    Timers();
    Submit(false);
}

// the VSync callback (sotn.c GameLoopCallback): the frame ends here
void PerfLog_Frame(void) {
    Uint64 now = SDL_GetPerformanceCounter();
    bool want_log = g_PerfLog && !failed;
    if (!want_log && logging) {
        LogClose();
        Timers();
    }
    if (bench_dirty) {
        Submit(false);
    }
    if (!want_log && !bench_on) {
        running = false;
        return;
    }
    if (!running) {
        Start(now);
        if (want_log) {
            LogOpen();
        }
        return;
    }
    if (want_log && !logging) {
        LogOpen();
        return;
    }
    if (logging && g_PerfLog != level) { // 1 <-> 2 in play
        level = g_PerfLog;
        Calibrate();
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

    PsyzPresentTimes* p = &last_pt;
    Psyz_PresentTimes(p);
    unsigned pads_us, vblank_us;
    Psyz_VSyncTimes(&pads_us, &vblank_us);

    double ms = Ms(now - t_frame), ph[PERF_PHASES], sub[PERF_SUBS];
    double target = vs.target_frame_time_us > 0 ? vs.target_frame_time_us / 1000
                                                : 1000 / 59.94;
    for (int i = 0; i < PERF_PHASES; i++) {
        ph[i] = Ms(acc[i]);
    }
    for (int i = 0; i < PERF_SUBS; i++) {
        sub[i] = Ms(sub_acc[i]);
    }
    // the part of VSync() after the callback and the event pump: psyz times it
    // (the pump runs before the callback: its time is in the wait phase)
    sub[PERF_SUB_PADS] += (pads_us + p->events_us) / 1000.0;
    sub[PERF_SUB_VBLANK] += vblank_us / 1000.0;
    // the wait for a window buffer is a phase of its own
    double acquire = p->acquire_us / 1000.0;
    double in_present = SDL_min(acquire, ph[PERF_PRESENT]);
    ph[PERF_PRESENT] -= in_present;
    ph[PERF_WAIT] -= SDL_min(acquire - in_present, ph[PERF_WAIT]);
    ph[PERF_ACQUIRE] = acquire;

    unsigned ring_blit, ring_read;
    GlitchRing_FrameUs(&ring_blit, &ring_read);
    double v[METRICS] = {
        [M_FRAME] = ms,
        [M_ACQUIRE] = acquire,
        [M_PICTURE] = p->picture_us / 1000.0,
        [M_UNDERLAY] = p->underlay_us / 1000.0,
        [M_OVERLAY] = p->overlay_us / 1000.0,
        [M_FINISH] = p->finish_us / 1000.0,
        [M_SWAP] = p->swap_us / 1000.0,
        [M_LIMIT] = p->limit_us / 1000.0,
        [M_INPUT] = p->input_us / 1000.0,
        [M_BUFFER] = p->buffer_us / 1000.0,
        [M_SYNC] = p->sync_us / 1000.0,
        [M_LOAD] = p->load_us / 1000.0,
        [M_LOADS] = p->loads,
        [M_LOAD_KB] = p->load_bytes / 1024.0,
        [M_FLUSHES] = p->flushes,
        [M_STORE] = p->store_us / 1000.0,
        [M_STORES] = p->stores,
        [M_LD_VRAM] = p->load_vram_us / 1000.0,
        [M_LD_CANVAS] = p->load_canvas_us / 1000.0,
        [M_POINTS] = p->load_points,
        [M_SAME] = p->load_same,
        [M_GPU_ST] = p->stores - p->stores_ram,
        [M_RING] = (ring_blit + ring_read) / 1000.0,
    };
    v[M_WORK] = ms - v[M_ACQUIRE] - v[M_FINISH] - v[M_SWAP] - v[M_LIMIT];
    v[M_COST] = v[M_WORK] + v[M_FINISH];

    Uint64 frame_ticks = now - t_frame;
    t_frame = now;
    frame_no++;

    if (logging) {
        int mode = 0;
#ifdef __SWITCH__
        mode = appletGetOperationMode();
#endif
        if (op_mode >= 0 && mode != op_mode) {
            Line("mode t=%.3f %s window %dx%d\n", Ms(now - t_start) / 1000,
                 ModeName(), p->window_w, p->window_h);
        }
        op_mode = mode;
    }

    // the next frame is the resume work (switch.c, editor_net.c): also one
    bool suspended = ms > SUSPEND_MS || after_suspend;
    after_suspend = ms > SUSPEND_MS;
    if (suspended) {
        // the HOME menu, console sleep or a long load: no spike, and the
        // summary window leaves this time out
        if (logging) {
            Line("suspend t=%.3f f=%llu %.1f s | ", Ms(now - t_start) / 1000,
                 frame_no, ms / 1000);
            Where();
            Line(" |");
            Phases(ph, 1);
            Line(" | io %.2f ms %llu B music %.2f ms", io_ms, io_bytes,
                 music_ms);
            Subs(sub);
            Line("\n");
        }
        t_window += frame_ticks;
        if (section_on && ms > SUSPEND_MS) {
            bench.long_n++;
            bench.long_ms = SDL_max(bench.long_ms, ms);
        }
    } else {
        if (logging) {
            Add(&win, v, p, target);
            for (int i = 0; i < PERF_PHASES; i++) {
                win_ms[i] += ph[i];
            }
            for (int i = 0; i < PERF_SUBS; i++) {
                win_sub_ms[i] += sub[i];
            }
            win_io_ms += io_ms;
            win_io_bytes += io_bytes;
            win_music_ms += music_ms;
            if ((ms > target * LATE_PERIODS || v[M_COST] > OVER_MS) &&
                ++spikes <= SPIKE_LINES) {
                Spike(v, target, ph, sub);
            }
        }
        if (section_on) {
            if (section_seen++ < BENCH_WARMUP) {
                section_first_ms = SDL_max(section_first_ms, ms);
            } else {
                Add(&bench, v, p, target);
            }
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
    if (logging && now - t_window >= SUMMARY_SECS * freq) {
        Summary(now);
        Uint64 t1 = SDL_GetPerformanceCounter();
        acc[PERF_OTHER] += t1 - t_mark; // the next frame: not its gfx phase
        t_mark = t_sub = t1;
    }
}

// at exit (main.c PortShutdown)
void PerfLog_Shutdown(void) {
    PerfLog_BenchClose();
    Drain();
    if (logging) {
        Line("end: %u lines, %u dropped\n", lines + 1, dropped);
        Drain();
    }
    logging = running = false;
    failed = true; // no new file after this
}
