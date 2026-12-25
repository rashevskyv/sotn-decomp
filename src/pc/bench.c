// SPDX-License-Identifier: AGPL-3.0-or-later
// The speed test (port menu, Developer; --bench): warps through heavy scenes
// with each shader and gl_finish, plays fixed pad inputs and names each part
// for the perf log (PerfLog_Bench*). It runs with the player's own features:
// it changes only the shader, gl_finish, the castle map look, the invincible
// cheat, room_slide, glitch_ring, room_fog, room_light, the weapon and two
// castle flags (the corridor bosses).
// They are restored in memory, sotn.ini is locked while it runs, and it ends
// through the game's own soft reset (title, then file select), so the moved
// player cannot be saved.
#include <game.h>
#include <psyz/video.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "castle_view.h"
#include "glitch_ring.h"
#include "ini_keys.h"
#include "pc.h"
#include "room_fog.h"
#include "room_light.h"
#include <SDL3/SDL.h>

enum { WALK, MAP, PAUSE, SLASH, SLIDE };
enum { STAND, RIGHT, LEFT, JUMP, ATTACK, SWING, SELECT, START, ZOOMIN, ZOOMOUT, PANR, PANL };

// the scene sets of a variant (0: all scenes)
enum { OTHERS = 1, HEAVY = 2, TIMED = 4, FOG = 8, LIGHT = 16 };

enum { FIREBRAND = 111 }; // of g_EquipDefs

// the cell is where the warp arrives: it must stand there with no
// Cheat_WarpStand (the Switch has none)
static const struct {
    const char* name;
    int kind, stage, room, cx, cy;
    int sets;           // the variant sets that measure it too
    bool (*look)(void); // the room look that the scene measures
    int weapon;         // Alucard's; 0: what he has
} scenes[] = {
    {"outdoor", WALK, STAGE_NP3, 0, 2, 39},
    // a corridor door and back: two room slides
    {"slide", SLIDE, STAGE_NO0, 5, 26, 26},
    // NO3 5 and 6 as one room: merged with room_stitch 1 and 2
    {"stitch", WALK, STAGE_NO3, 5, 10, 39},
    // two big enemies hold the hero in room 11: no walk into room 12
    {"corridor", WALK, STAGE_NP3, 11, 20, 39, OTHERS | HEAVY | TIMED},
    {"garden", WALK, STAGE_ID_SATURN_15, 0, 6, 45, OTHERS | HEAVY | TIMED},
    {"saturn", SLIDE, STAGE_ID_SATURN_15, 1, 13, 44},
    {"map", MAP, 0, 0, 0, 0, OTHERS | HEAVY | TIMED},
    {"prison", WALK, STAGE_ID_SATURN_16, 0, 34, 35},
    {"marble", WALK, STAGE_NO0, 8, 50, 25, TIMED | LIGHT, RoomLight_On},
    {"rain", WALK, STAGE_NO1, 4, 61, 27},
    {"pause", PAUSE},
    // the console log shows stalls on many swings (with the glitch ring)
    {"attack", SLASH, STAGE_NO1, 9, 58, 24},
    // last, so the older steps keep their order. A room one cell wide with
    // the side fog, the map over it, and a save room
    {"fog", WALK, STAGE_NO0, 1, 27, 33, TIMED | FOG, RoomFog_On},
    {"fog map", MAP, 0, 0, 0, 0, TIMED | FOG},
    {"save", WALK, STAGE_NO1, 14, 60, 13, TIMED | FOG, RoomFog_On},
    // a wide room with the fog out of its doors
    {"doors", WALK, STAGE_NZ0, 18, 13, 34, TIMED | FOG, RoomFog_DoorsOn},
    // candle light: 3 candles, then 16, then the owner's slow room of 0.8.321,
    // then the fire sword: at stained glass, and against fire breath
    {"candles", WALK, STAGE_DAI, 8, 10, 22, TIMED | LIGHT, RoomLight_On},
    {"candles 16", WALK, STAGE_NO0, 0, 21, 36, TIMED | LIGHT, RoomLight_On},
    {"candles lab", WALK, STAGE_NZ0, 10, 16, 36, TIMED | LIGHT, RoomLight_On},
    {"candles sword", SLASH, STAGE_DAI, 11, 9, 22, TIMED | LIGHT, RoomLight_On,
     FIREBRAND},
    {"candles breath", SLASH, STAGE_DAI, 11, 5, 26, TIMED | LIGHT, RoomLight_On,
     FIREBRAND},
};

static const struct {
    const char* shader;
    int id, finish, gpu, set;
    int noring; // 1: the glitch ring is off
    int nofog;  // 1: room_fog is off
    int nolight; // 1: room_light is off
} variants[] = {
    // the measure of record: no GPU timers, they cost time themselves
    {"off", 0, 1, 0, 0},
    {"geom", 5, 1, 0, 0},
    // what explains the cost: with the timers
    {"off", 0, 1, 1, TIMED},
    {"geom", 5, 1, 1, TIMED},
    // what the ring costs
    {"geom", 5, 1, 0, TIMED, 1},
    // what the fog costs
    {"geom", 5, 1, 0, FOG, 0, 1},
    {"geom", 5, 1, 1, FOG, 0, 1},
    // what the candle light costs
    {"geom", 5, 1, 0, LIGHT, 0, 0, 1},
    {"geom", 5, 1, 1, LIGHT, 0, 0, 1},
    // the other shaders in the heaviest scenes
    {"scanlines", 1, 1, 0, OTHERS},
    {"lcd", 2, 1, 0, OTHERS},
    {"zfast", 3, 1, 0, OTHERS},
    {"easymode", 4, 1, 0, OTHERS},
    // gl_finish 0: the CPU and the GPU overlap (read fps and late)
    {"geom", 5, 0, 0, HEAVY},
    {NULL, -1, 0, 0, HEAVY}, // the player's shader
};

// frames: a quick run takes a quarter, but for the screen changes (fixed)
static const struct Seg {
    s16 input, frames, fixed;
    const char* section; // a new report row starts with this segment
} walk[] = {{STAND, 30}, {RIGHT, 60}, {LEFT, 60}, {JUMP, 30}, {ATTACK, 30}, {0}},
  // each part begins with a rest: a row leaves its first 30 frames out
  map[] = {{STAND, 30, 1, " open"}, {SELECT, 60, 1},
           {STAND, 30, 1, " still"}, {STAND, 60},
           {STAND, 30, 1, " zoom in"}, {ZOOMIN, 60, 1},
           {STAND, 30, 1, " scroll"}, {PANR, 60, 1}, {PANL, 60, 1},
           {STAND, 30, 1, " zoom out"}, {ZOOMOUT, 60, 1},
           {STAND, 30, 1, " close"}, {SELECT, 60, 1}, {0}},
  pause_[] = {{START, 90, 1}, {STAND, 60}, {START, 60, 1}, {0}},
  slash[] = {{SWING, 300}, {0}},
  // fixed: the walk must reach the edge
  slide[] = {{LEFT, 120, 1}, {STAND, 40, 1}, {RIGHT, 120, 1}, {STAND, 40, 1}, {0}};
static const struct Seg* const segs[] = {walk, map, pause_, slash, slide};

// the settings that cost time, as they run, for the report header
static const char* const costly[] = {
    "room_stitch", "room_edge", "room_edge_fade", "room_fill", "glitch_ring",
    "album_ring_fps", "controller_background", "hd_textures", "minimap",
    "minimap_v2", "castle_map", "shader", "scale", "aspect", "music_source",
    "room_reverb", "music_muffle", "rumble", "rumble_texture",
    "debug_audio_haptic", "glass_fx", "hud_liquid_motion", "editor", "rewind",
    "perf_log", "room_slide", "gl_finish", "log_sync", "room_fog",
    "room_light"};

// a scene with a warp
static int Warps(int s) {
    return scenes[s].kind != MAP && scenes[s].kind != PAUSE;
}

#define SETTLE 30     // frames of normal play after a warp or a switch
#define WAIT_CAP 1200 // frames: a wait that never ends stops the test
#define WARP_EST 90   // frames a warp takes, for the planned time only
#define RESET_PAD (PAD_START | PAD_SELECT | PAD_L1 | PAD_L2 | PAD_R1 | PAD_R2)
// title and file select: the first half without GPU timers, the second with
#define TITLE_START 280 // frames of "press start" before the first Start
#define FILE_MEASURE 300 // frames of the file select in the report
#define LIST_OPEN 200    // frames until the list of saves stands
#define LIST_MEASURE 80  // frames of the list, then of the fade over it
#define TITLE_EST 700    // frames of title and file select, for the plan

enum { OFF, PENDING, NEXT, SWITCH, READY, ARRIVE, RUN, QUIT, TITLE };
static int state, autostart, quick;
static const char* only; // --bench-scene
static int leave;        // --bench-exit
static int geom; // --bench-geom: shader geom only, finish 0 in all scenes too
static int var, scene, seg, t, settled, held, step, steps, done_timer;
static int stopped, docked;
static struct {
    int shader, finish, invincible, items, look, slide, ring, fog, light;
    u8 slogai[2]; // the two castle flags of the corridor bosses
    u32 hands[2];
} old;
static char path[40], line[48];
static int report_open;
static unsigned blank; // scenes already reported without their look

static int Skip(int s) {
    if (Warps(s)) {
        return SaturnStageMissing(scenes[s].stage);
    }
    return scenes[s].kind == MAP && !CastleView_HasFiles();
}

static int InMatrix(int v, int s) {
    const int set = geom && !variants[v].finish ? 0 : variants[v].set;
    if (geom && variants[v].id != 5) {
        return 0;
    }
    if (Skip(s) || (only && !strstr(scenes[s].name, only)) ||
        (set && !(scenes[s].sets & set))) {
        return 0;
    }
    // the player's shader: geom has its row already
    return variants[v].shader || old.shader != 5;
}

static const char* ShaderName(void) {
    PortIniMenuKey k;
    if (variants[var].shader) {
        return variants[var].shader;
    }
    return PortIni_Find("shader", &k) && old.shader >= 0 && old.shader <= k.max
               ? k.names[old.shader]
               : "own";
}

static int Frames(const struct Seg* g) {
    return quick && !g->fixed ? g->frames / 4 : g->frames;
}

static int Normal(void) {
    return !Cheat_WarpRefusal() && g_GameEngineStep == Engine_Normal;
}

static void Go(int s) {
    state = s;
    t = settled = 0;
}

static void Section(const char* what) {
    char name[64];
    snprintf(name, sizeof(name), "%s finish %d gpu %d %s%s%s", ShaderName(),
             variants[var].finish, variants[var].gpu,
             variants[var].noring  ? "noring "
             : variants[var].nofog ? "nofog "
             : variants[var].nolight ? "nolight "
                                     : "",
             scenes[scene].name, what);
    PerfLog_BenchSection(name);
    fprintf(stderr, "[bench] section: %s\n", name);
}

static void Log(const char* what) {
    int i, n = 0;
    fprintf(stderr, "[bench] %s: stage %02X room %d,%d player %d,%d hover %d",
            what, g_StageId, g_Tilemap.left, g_Tilemap.top,
            PLAYER.posX.i.hi + g_Tilemap.scrollX.i.hi,
            PLAYER.posY.i.hi + g_Tilemap.scrollY.i.hi, Cheat_Hovering());
    for (i = STAGE_ENTITY_START; i < TOTAL_ENTITY_COUNT && n < 8; i++) {
        const Entity* e = &g_Entities[i];
        if (e->entityId && e->hitPoints) {
            fprintf(stderr, " e%d %d,%d", i,
                    e->posX.i.hi + g_Tilemap.scrollX.i.hi,
                    e->posY.i.hi + g_Tilemap.scrollY.i.hi);
            n++;
        }
    }
    fprintf(stderr, "\n");
}

static void SetVideo(int shader, int finish) {
    Psyz_Shader = shader;
    g_GlFinish = finish;
    // a change: the renderer forgets that the last scene was too slow for it
    Psyz_VideoSetFinish(!finish);
    Psyz_VideoSetFinish(finish);
}

// restores the settings and starts the soft reset. The last section stays
// open: perf_log writes no row for a section with no frame.
static void End(const char* why) {
    char name[64];
    stopped = why != NULL;
    snprintf(name, sizeof(name), why ? "stopped: %s" : "reset", why);
    PerfLog_BenchSection(NULL);
    PerfLog_BenchGpuTimers(false);
    PerfLog_BenchSection(name);
    g_GlitchRing = old.ring;
    // title and file select; Finish puts the player's back
    SetVideo(geom ? 5 : 0, 1);
    g_Cheat.invincible = old.invincible;
    g_Cheat.items = old.items;
    g_CastleMapLook = old.look;
    g_RoomSlide = old.slide;
    g_RoomFog = old.fog;
    g_RoomLight = old.light;
    g_WarpTarget.active = 0; // a stop in a load must not warp the next game
    fprintf(stderr, "[bench] %s, back to the title\n", why ? why : "done");
    Go(QUIT);
}

// the last row, then the clocks: no measured frame pays for the read
static void CloseReport(void) {
    if (!report_open) {
        return;
    }
    report_open = 0;
    PerfLog_BenchSection(NULL);
    char checks[128];
    snprintf(checks, sizeof(checks), "self-check: point uploads %s, ring %s",
             Psyz_PointUploadsCheck(), GlitchRing_FeedbackCheck());
    fprintf(stderr, "[bench] %s\n", checks);
    PerfLog_BenchNote(checks);
#ifdef __SWITCH__
    char clocks[96];
    SwitchNx_Clocks(clocks, sizeof(clocks));
    fprintf(stderr, "[bench] end %s\n", clocks);
    PerfLog_BenchNote(clocks);
#endif
    char parts[96];
    snprintf(parts, sizeof(parts), "ring parts: %s", GlitchRing_Parts());
    fprintf(stderr, "[bench] %s\n", parts);
    PerfLog_BenchNote(parts);
    PerfLog_BenchClose();
}

// the pad is the player's again; the report closes with the "Done" text
static void Finish(int frames) {
#ifdef __SWITCH__
    Nx_KeepAwake(false);
#endif
    state = OFF;
    SetVideo(old.shader, old.finish);
    // in case the reset did not work and the player goes on and saves
    g_CastleFlags[SLO_GAI_DEFEATED] = old.slogai[0];
    g_CastleFlags[SLO_GAI_RETREATED] = old.slogai[1];
    memcpy(g_Status.equipment, old.hands, sizeof(old.hands));
    g_IniLocked = 0;
    done_timer = frames;
}

const char* Bench_Start(void) {
    const char* why = Cheat_WarpRefusal();
    const char* mode = "pc";
    char head[2048];
    int v, s, n = 0, frames = 0;

    if (why) {
        return why;
    }
#ifdef __SWITCH__
    // no key is pressed in the test: the console could go to sleep
    Nx_KeepAwake(true);
    docked = Nx_Docked();
    mode = docked           ? "docked"
           : Psyz_Front1080 ? "handheld_1080"
                            : "handheld";
#endif
    snprintf(path, sizeof(path), "logs/bench_%s.txt", mode);
    old.shader = Psyz_Shader; // InMatrix reads it
    steps = 0;
    frames = TITLE_EST;
    for (v = 0; v < LEN(variants); v++) {
        for (s = 0; s < LEN(scenes); s++) {
            const struct Seg* g;
            if (!InMatrix(v, s)) {
                continue;
            }
            steps++;
            frames += SETTLE + (Warps(s) ? WARP_EST : 0);
            for (g = segs[scenes[s].kind]; g->frames; g++) {
                frames += Frames(g);
            }
        }
    }
    old.finish = g_GlFinish;
    old.invincible = g_Cheat.invincible;
    old.items = g_Cheat.items;
    old.look = g_CastleMapLook;
    old.slide = g_RoomSlide;
    old.ring = g_GlitchRing;
    old.fog = g_RoomFog;
    old.light = g_RoomLight;
    old.slogai[0] = g_CastleFlags[SLO_GAI_DEFEATED];
    old.slogai[1] = g_CastleFlags[SLO_GAI_RETREATED];
    memcpy(old.hands, g_Status.equipment, sizeof(old.hands));
    g_IniLocked = 1; // no save (the web editor) keeps a test value
    g_Cheat.invincible = 2;
    g_RoomSlide = 1;
    g_RoomFog = 1;
    g_RoomLight = 1;
    blank = 0;
    g_CastleMapLook = CASTLE_MAP_LIVING;
    n = snprintf(head, sizeof(head),
                 "sotn " SOTN_VERSION " speed test, %s%s, window %dx%d, "
                 "%d steps, about %d s\n",
                 mode, geom ? " (geom)" : quick ? " (quick)" : "",
                 (int)Psyz_VideoGetDisplaySize().w,
                 (int)Psyz_VideoGetDisplaySize().h, steps, frames / 60);
    for (s = 0; s < LEN(costly); s++) {
        PortIniMenuKey k;
        if (!PortIni_Find(costly[s], &k)) {
            n += snprintf(head + n, sizeof(head) - n, "%s=? ", costly[s]);
            continue;
        }
        if (k.names && *k.number >= 0 && *k.number <= k.max) {
            n += snprintf(head + n, sizeof(head) - n, "%s=%s ", costly[s],
                          k.names[*k.number]);
        } else {
            n += snprintf(head + n, sizeof(head) - n, "%s=%d ", costly[s],
                          *k.number);
        }
    }
    n += snprintf(head + n, sizeof(head) - n, "\n");
#ifdef __SWITCH__
    char clocks[96];
    SwitchNx_Clocks(clocks, sizeof(clocks));
    n += snprintf(head + n, sizeof(head) - n, "%s\n", clocks);
#endif
    for (s = 0; s < LEN(scenes); s++) {
        if (Skip(s)) {
            n += snprintf(head + n, sizeof(head) - n, "%s: skipped: %s\n",
                          scenes[s].name,
                          scenes[s].kind == MAP ? "no painted map"
                                                : "stage not installed");
        }
    }
    fprintf(stderr, "[bench] %s", head);
    PerfLog_BenchOpen(path, head);
    report_open = 1;
    var = scene = step = held = done_timer = 0;
    scene = -1;
    Go(NEXT);
    return NULL;
}

void Bench_Auto(int kind) {
    autostart = 1;
    quick = kind == BENCH_QUICK;
    geom = kind == BENCH_GEOM;
    state = PENDING;
}

// --bench-scene <text>: only the scenes with it in their name
void Bench_Only(const char* text) {
    only = text;
    state = PENDING;
}

// --bench-exit: the program ends after the report (Switch: then Kefir Hub
// starts, so its FTP is back without a person; without it, the loader)
void Bench_Exit(void) {
    leave = 1;
    state = PENDING;
}

int Bench_Running(void) { return state > PENDING; }

const char* Bench_Line(void) {
    if (state > PENDING && state < QUIT) {
        snprintf(line, sizeof(line), "BENCH %02d/%02d %-9s f%d", step, steps,
                 ShaderName(), variants[var].finish);
        return line;
    }
    if (done_timer) {
        snprintf(line, sizeof(line), "Done: %s", path);
        return line;
    }
    return NULL;
}

// the pad word of frame t of a segment; the map scroll has no button
static u16 Input(int input) {
    switch (input) {
    case RIGHT:
        return PAD_RIGHT;
    case LEFT:
        return PAD_LEFT;
    case JUMP:
        return t % 30 < 12 ? g_Settings.buttonMask[2] : 0;
    case ATTACK:
        return t % 20 < 4 ? g_Settings.buttonMask[0] : 0;
    case SWING:
        return t % 8 < 4 ? g_Settings.buttonMask[0] : 0;
    case SELECT:
        return t < 4 ? PAD_SELECT : 0;
    case START:
        return t < 4 ? PAD_START : 0;
    case ZOOMIN:
        return t % 5 == 0 && t < 15 ? PAD_R2 : 0;
    case ZOOMOUT:
        return t % 5 == 0 && t < 15 ? PAD_L2 : 0;
    case PANR:
        CastleView_PanFrame(3, 0);
        break;
    case PANL:
        CastleView_PanFrame(-3, 0);
        break;
    }
    return 0;
}

// Once a frame from PortMenu_Pad. 0: the test is off, *pad is the player's.
int Bench_Pad(u16* pad) {
    const u16 real = *pad;
    if (state == OFF) {
        if (done_timer && !--done_timer) {
            CloseReport(); // a stop: "stopped: ..." has its frames
            if (leave) {
#ifdef __SWITCH__
                char* hub = "sdmc:/switch/kefir-hub.nro";
                if (!access(hub, F_OK)) {
                    fprintf(stderr, "[bench] next: %s, rc %d\n", hub,
                            SwitchNx_Relaunch(1, &hub));
                }
#endif
                SDL_Event e = {.type = SDL_EVENT_QUIT};
                SDL_PushEvent(&e);
            }
        }
        return 0;
    }
    if (state == PENDING) {
        // --bench: the spawn point has placed the player after a second
        settled = Normal() ? settled + 1 : 0;
        if (settled < 60) {
            // nobody is there to start the game
            if (leave && ++t > 3 * WAIT_CAP) {
                fprintf(stderr, "[bench] not started: %s\n",
                        Cheat_WarpRefusal() ?: "no normal play");
                state = OFF;
                done_timer = 1;
            }
            return 0;
        }
        autostart = 0;
        if (Bench_Start()) {
            return 0;
        }
    }
    *pad = 0;
    if (state == QUIT) {
        // 42398.c: the six buttons, then Start on top of them
        if (g_GameState == Game_Title || t > WAIT_CAP) {
            if (stopped || g_GameState != Game_Title) {
                Finish(600);
            } else {
                seg = 0;
                PerfLog_BenchSection("title");
                Go(TITLE);
            }
        } else {
            *pad = t++ % 180 < 2 ? RESET_PAD & ~PAD_START : RESET_PAD;
        }
        return 1;
    }
    if (state == TITLE) {
        // Start until the file select is open: its loads have no fixed length
        if (!seg && g_GameState == Game_MainMenu) {
            PerfLog_BenchSection("file select");
            seg = 1;
            t = 0;
        } else if (!seg && t >= TITLE_START && (t - TITLE_START) % 90 < 4) {
            *pad = PAD_START;
            if (t == TITLE_START) {
                PerfLog_BenchGpuTimers(false);
                PerfLog_BenchSection("title menu");
            }
        } else if (t == (seg ? FILE_MEASURE : TITLE_START) / 2) {
            PerfLog_BenchGpuTimers(true);
            PerfLog_BenchSection(seg ? "file select gpu" : "title gpu");
        } else if (seg && t >= FILE_MEASURE) {
            // MainMenu (select.c): 0x30 opens the list, 260 is the fade after a
            // save is chosen. Held there: no save is loaded
            const int k = t - FILE_MEASURE - LIST_OPEN;
            if (t == FILE_MEASURE) {
                PerfLog_BenchSection("save list open");
                g_GameEngineStep = 0x30;
            } else if (k == 0) {
                PerfLog_BenchSection("save list");
            } else if (k == LIST_MEASURE) {
                PerfLog_BenchSection("save list fade");
            }
            if (k >= LIST_MEASURE) {
                g_GameStep = 6;
                g_GameEngineStep = 260;
            }
        }
        // the program ends after the list: the menu cannot go on from there
        if (++t >= (!seg    ? WAIT_CAP
                    : leave ? FILE_MEASURE + LIST_OPEN + 2 * LIST_MEASURE
                            : FILE_MEASURE)) {
            CloseReport();
            Finish(leave ? 1 : 600);
        }
        return 1;
    }
    held = (real & (PAD_START | PAD_SELECT)) == (PAD_START | PAD_SELECT)
               ? held + 1
               : 0;
    if (held >= 60) {
        End("by the player");
        return 1;
    }
    if (g_GameState == Game_GameOver || g_GameState == Game_Title ||
        g_GameState == Game_MainMenu || g_Player.status & PLAYER_STATUS_DEAD) {
        End("the hero died or left the game");
        return 1;
    }
#ifdef __SWITCH__
    if (Nx_Docked() != docked) {
        End("docked/handheld changed");
        return 1;
    }
#endif
    switch (state) {
    case NEXT:
        do {
            if (++scene == LEN(scenes)) {
                scene = 0;
                var++;
            }
        } while (var < LEN(variants) && !InMatrix(var, scene));
        if (var == LEN(variants)) {
            var = 0;
            End(NULL);
            break;
        }
        step++;
        PerfLog_BenchSection(NULL);
        PerfLog_BenchGpuTimers(variants[var].gpu);
        g_GlitchRing = variants[var].noring ? 0 : old.ring;
        g_RoomFog = !variants[var].nofog;
        g_RoomLight = !variants[var].nolight;
        Section(" switch"); // its first frame has the shader compile
        SetVideo(variants[var].id < 0 ? old.shader : variants[var].id,
                 variants[var].finish);
        Go(SWITCH);
        break;
    case SWITCH:
        if (++t >= SETTLE) {
            Go(Warps(scene) ? READY : RUN);
            seg = 0;
            // the map names its rows by segment
            if (state == RUN && scenes[scene].kind != MAP) {
                Section("");
            }
        }
        break;
    case READY:
        if (!Cheat_WarpRefusal() && g_GameEngineStep == Engine_Normal) {
            const char* why;
            const u32 held = scenes[scene].weapon ?: old.hands[0];
            if (g_PlayableCharacter == PLAYER_ALUCARD &&
                g_Status.equipment[0] != held && !Cheat_Equip(0, held)) {
                PerfLog_BenchNote("a weapon did not load");
            }
            Section(" enter");
            srand(1); // the same enemies in every variant (game_handlers.c)
            g_randomNext = 0x4D2;
            // the fight in the corridor, for any save
            g_CastleFlags[SLO_GAI_DEFEATED] = 0;
            g_CastleFlags[SLO_GAI_RETREATED] = 0;
            why = Cheat_Warp(scenes[scene].stage, scenes[scene].room,
                             scenes[scene].cx, scenes[scene].cy);
            if (why) {
                End(why);
                break;
            }
            Go(ARRIVE);
        } else if (++t > WAIT_CAP) {
            End("the game stays busy");
        }
        break;
    case ARRIVE:
        settled = Normal() && !g_WarpTarget.active ? settled + 1 : 0;
        if (settled >= SETTLE) {
            Log("arrived");
            // a missing picture must not give a good number
            if (scenes[scene].look && !variants[var].nofog &&
                !variants[var].nolight &&
                !scenes[scene].look() && !(blank >> scene & 1)) {
                char note[64];
                blank |= 1u << scene;
                snprintf(note, sizeof(note),
                         "%s: the look is off, its rows show nothing",
                         scenes[scene].name);
                fprintf(stderr, "[bench] %s\n", note);
                PerfLog_BenchNote(note);
            }
            Go(RUN);
            Section(scenes[scene].kind == WALK ? " walk" : "");
        } else if (++t > WAIT_CAP) {
            End("the warp did not arrive");
        }
        break;
    case RUN: {
        const struct Seg* g = &segs[scenes[scene].kind][seg];
        if (!t && g->section) {
            Section(g->section); // its row starts with its first input
        }
        *pad = Input(g->input);
        if (++t >= Frames(g)) {
            Log("segment end");
            t = 0;
            seg++;
            if (!g[1].frames) {
                Go(NEXT);
            }
        }
        break;
    }
    }
    return 1;
}
