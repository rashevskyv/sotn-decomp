// SPDX-License-Identifier: AGPL-3.0-or-later
#ifdef __ANDROID__
#include <SDL3/SDL.h>
#include "android.h"
#endif
#include <game.h>
#include "pc.h"
#include "haptic.h"
#include "audio_haptic_debug.h"
#include "glitch_ring.h"
#include "ini_keys.h"
#include "spawn_point.h"
#include "rewind.h"
#include <psyz/overlay.h>
#include <psyz/video.h>
#include <assert.h>
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if !defined(__SWITCH__) && !defined(_WIN32)
#include <signal.h>
#include <unistd.h>
#endif

#ifdef USE_SATURN_MARIA
// index = g_PlayableCharacter: "smar" is PLAYER_MARIA_SATURN (3)
static const char* allowed_players[] = {"alu", "ric", "mar", "smar"};
#else
static const char* allowed_players[] = {"alu", "ric", "mar"};
#endif
static const char* allowed_tests[] = {"sndlib"};
#define PARSE_PARAM(param, allowed) parseStrParam(param, allowed, LEN(allowed))
static int parseIntParam(const char* param) {
    char* end;
    long i = strtol(param, &end, 10);
    if (end != param && *end == '\0' && i != LONG_MIN && i != LONG_MAX &&
        i >= 0) {
        return (int)i;
    }
    return -1;
}
static int parseStrParam(
    const char* param, const char* allowedValues[], int n) {
    long i;
    if (isdigit(param[0])) {
        i = strtol(param, NULL, 10);
        if (i != LONG_MIN && i != LONG_MAX && i >= 0) {
            return (int)i;
        }
    } else {
        for (i = 0; i < n; i++) {
            if (allowedValues[i] == NULL || allowedValues[i][0] == '\0') {
                continue;
            }
            if (!strcmp(param, allowedValues[i])) {
                return i;
            }
        }
    }
    return -1;
}
static void printHelp(void) {
    printf("Usage: ./sotn [OPTIONS]\n");
    printf("Options:\n");
    printf("  --disk <path>      file name of the second track\n");
    printf("  --stage <stage>    stage name or ID (e.g., nz0)\n");
    printf("  --player <name>    player name or ID (e.g. ric)\n");
    printf("  --demo <number>    play a specific Tactics demo\n");
    printf("  --scale <number>   game internal resolution integer scale "
           "(default 1)\n");
    printf("  --test <mode>      run automated tests\n");
    printf("         sndlib      test sound library\n");
    printf("  --record <path>    record controller input to a file\n");
    printf("  --replay <path>    replay controller input from a file\n");
    printf("  --spawn-point <name>  start at a named spawn point\n");
    printf("  --bench[-quick]       the speed test (bench.c) once play starts\n");
    printf("  --bench-geom          the speed test, shader geom only\n");
    printf("  --bench-1080          a 1920x1080 window, also handheld\n");
    printf("  --replay-and-exit  quit automatically once the replay or demo "
           "ends\n");
    printf("  --replay-check     verify a detailed recording and exit on "
           "the first difference\n");
    printf("  --replay-fast      disable frame limit during replay or demo\n");
    printf("  --editor           serve the tile editor page on port 8080\n");
    printf("  --wide <scale>     wide view at this integer scale "
           "(default 3, 0 = off)\n");
    printf("  --ini <file>       settings file as sotn.ini on the Switch\n");
    printf("  --dump-menu <lang> print every port menu row (en, uk, es), exit\n");
    printf("  --dump-menu-switch with --dump-menu: hide the PC-only rows\n");
    printf("  --menu-json <file> read the port menu layout from <file>, not menu.json\n");
    printf("  --menu-lang <file> read the port menu translation from <file>, not lang/<xx>/menu.json\n");
    printf("  --help             show this help message\n");
}
static void printAllowedParams(const char* allowedValues[], int n) {
    int i;
    bool first = true;

    printf("allowed params are: ");
    for (i = 0; i < n; i++) {
        if (allowedValues[i] == NULL || allowedValues[i][0] == '\0') {
            continue;
        }
        printf("%s%s", first ? "" : ", ", allowedValues[i]);
        first = false;
    }
    printf("\n");
}
// Ends what the port started: the editor sockets, the worker threads, the
// rumble, the Switch sockets. The quit of the port menu, Esc and the Switch
// applet exit end in psyz QuitPlatform + exit(0), so MainGame never returns
// then: QuitPlatform calls this as its destroy hook, before the GL context
// and SDL go. A Switch NRO returns into hbloader, where a thread left
// waiting would run on into the next homebrew (C165). Safe to call twice.
void Editor_Shutdown(void);
void Music_Shutdown(void);
void MusicHall_Shutdown(void);
void CastleView_Shutdown(void);
void SaturnSfx_Shutdown(void);
void MapHints_Shutdown(void);
void SwitchLog_Shutdown(void); // __SWITCH__
static PsyzOverlayDestroyCB s_PrevDestroy;
static void PortShutdown(void) {
    static bool done;
    if (done) {
        return;
    }
    done = true;
    Editor_Shutdown();
    Haptic_Shutdown();
    GlitchRing_Shutdown();
    MusicHall_Shutdown();
    Music_Shutdown();
    CastleView_Shutdown();
    PerfLog_Shutdown();
    SaturnSfx_Shutdown();
    MapHints_Shutdown();
    PortIni_Shutdown();
    fprintf(stderr, "[exit] port threads and sockets closed\n");
#ifdef __SWITCH__
    Nx_KeepAwake(false); // an exit in the middle of the speed test
    SwitchLog_Shutdown(); // last: the lines after this go straight to the card
#endif
}
static void OnPlatformQuit(void) {
    PortShutdown();
    if (s_PrevDestroy) {
        s_PrevDestroy();
    }
}

int g_ArgC; // the arguments of this run, for the port menu RESTART
char** g_ArgV;
static bool wide_set; // --wide or --ini picked the view
static const char* dump_menu_lang; // --dump-menu <lang>: print the menu, exit
static bool dump_menu_switch;      // --dump-menu-switch: no PC-only rows
static bool parseArgs(
    struct InitGameParams* outParams, int argc, char* argv[]) {
    assert(!!outParams);
    outParams->diskPath = NULL;
    outParams->testMode = NO_TEST;
    outParams->stage = -1;
    outParams->stageName = NULL;
    outParams->stageOwnsAssets = false;
    outParams->player = -1;
    outParams->demo = -1;
    outParams->scale = 1;
    outParams->recordPath = NULL;
    outParams->replayPath = NULL;
    outParams->spawnPoint = NULL;
    outParams->exitAfterReplay = false;
    outParams->replayBoundlessFramerate = false;
    outParams->checkReplay = false;
    outParams->rewindTest = 0;

    // --menu-json is read first: the "defaults" must be known when --ini loads
    for (int i = 1; i + 1 < argc; i++) {
        if (strcmp(argv[i], "--menu-json") == 0) {
            void PortMenu_SetJsonPath(const char* path);
            PortMenu_SetJsonPath(argv[i + 1]);
        }
    }
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0) {
            printHelp();
            exit(0);
        }
        if (strcmp(argv[i], "--disk") == 0 && i + 1 < argc) {
            outParams->diskPath = argv[++i];
        } else if (strcmp(argv[i], "--stage") == 0 && i + 1 < argc) {
            const char* stage = argv[++i];
            outParams->stage = parseIntParam(stage);
            if (outParams->stage < 0) {
                outParams->stageName = stage;
                static const int saturnStages[] = {
                    STAGE_ID_SATURN_15,
                    STAGE_ID_SATURN_16,
                    STAGE_ID_SATURN_WARP,
                    STAGE_ID_REVERSE_SATURN_15,
                    STAGE_ID_REVERSE_SATURN_16,
                };
                for (int j = 0; j < LEN(saturnStages); j++) {
                    if (!strcmp(stage, SaturnStageOverlay(saturnStages[j]))) {
                        outParams->stage = saturnStages[j];
                        outParams->stageOwnsAssets = true;
                    }
                }
            }
        } else if (strcmp(argv[i], "--player") == 0 && i + 1 < argc) {
            outParams->player = PARSE_PARAM(argv[++i], allowed_players);
            if (outParams->player < 0) {
                printf("player '%s' is invalid or not recognized\n", argv[i]);
                printAllowedParams(allowed_players, LEN(allowed_players));
                return false;
            }
        } else if (strcmp(argv[i], "--demo") == 0 && i + 1 < argc) {
            outParams->demo = parseIntParam(argv[++i]);
            if (outParams->demo < 0) {
                printf("invalid demo index %s\n", argv[i]);
                return false;
            }
        } else if (strcmp(argv[i], "--scale") == 0 && i + 1 < argc) {
            outParams->scale = parseIntParam(argv[++i]);
            if (outParams->scale < 1 || outParams->scale > 8) {
                printf("invalid resolution scale %s\n", argv[i]);
                return false;
            }
        } else if (strcmp(argv[i], "--test") == 0 && i + 1 < argc) {
            outParams->testMode = PARSE_PARAM(argv[++i], allowed_tests) + 1;
            if (outParams->testMode < 0) {
                printf("test '%s' is invalid or not recognized\n", argv[i]);
                printAllowedParams(allowed_tests, LEN(allowed_tests));
                return false;
            }
        } else if (strcmp(argv[i], "--record") == 0 && i + 1 < argc) {
            outParams->recordPath = argv[++i];
        } else if (strcmp(argv[i], "--replay") == 0 && i + 1 < argc) {
            outParams->replayPath = argv[++i];
        } else if (strcmp(argv[i], "--spawn-point") == 0 && i + 1 < argc) {
            outParams->spawnPoint = argv[++i];
            if (SpawnPoint_StageForName(outParams->spawnPoint) < 0) {
                printf(
                    "spawn point '%s' is invalid or not recognized\n", argv[i]);
                return false;
            }
        } else if (strcmp(argv[i], "--bench") == 0) {
            Bench_Auto(BENCH_FULL);
        } else if (strcmp(argv[i], "--bench-quick") == 0) {
            Bench_Auto(BENCH_QUICK);
        } else if (strcmp(argv[i], "--bench-geom") == 0) {
            Bench_Auto(BENCH_GEOM);
        } else if (strcmp(argv[i], "--bench-scene") == 0 && i + 1 < argc) {
            Bench_Only(argv[++i]);
        } else if (strcmp(argv[i], "--bench-exit") == 0) {
            Bench_Exit();
        } else if (strcmp(argv[i], "--bench-1080") == 0) {
            Psyz_Front1080 = 1; // before the window exists
        } else if (strcmp(argv[i], "--replay-and-exit") == 0) {
            outParams->exitAfterReplay = true;
        } else if (strcmp(argv[i], "--replay-check") == 0) {
            outParams->checkReplay = true;
        } else if (strcmp(argv[i], "--rewind-test") == 0 && i + 1 < argc) {
            outParams->rewindTest = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--replay-fast") == 0) {
            outParams->replayBoundlessFramerate = true;
        } else if (strcmp(argv[i], "--editor") == 0) {
            g_EditorOn = 1;
        } else if (strcmp(argv[i], "--wide") == 0 && i + 1 < argc) {
            Wide_Config(atoi(argv[++i]));
            wide_set = true;
        } else if (strcmp(argv[i], "--ini") == 0 && i + 1 < argc) {
            PortMenu_LoadIniDefaults(); // menu.json "defaults", then sotn.ini
            PortIni_Load(argv[++i]); // the Switch sotn.ini, for tests
            wide_set = true;
        } else if (strcmp(argv[i], "--dump-menu") == 0 && i + 1 < argc) {
            dump_menu_lang = argv[++i];
        } else if (strcmp(argv[i], "--dump-menu-switch") == 0) {
            dump_menu_switch = true;
        } else if (strcmp(argv[i], "--menu-json") == 0 && i + 1 < argc) {
            i++; // read above
        } else if (strcmp(argv[i], "--menu-lang") == 0 && i + 1 < argc) {
            void PortMenu_SetLangPath(const char* path);
            PortMenu_SetLangPath(argv[++i]);
        } else {
            printf("argument %s not recognized", argv[i]);
            return false;
        }
    }
    if (outParams->checkReplay && !outParams->replayPath) {
        fprintf(stderr, "--replay-check requires --replay <path>\n");
        return false;
    }
    return true;
}

int Main(int argc, char* argv[]) {
    struct InitGameParams params;
    g_ArgC = argc; // as given: Win_Init adds --disk and --ini to its own copy
    g_ArgV = argv;
#if !defined(__SWITCH__) && !defined(_WIN32)
    if (getenv("SOTN_RESTART_PID")) { // port menu RESTART: the old process ends first
        int i, pid = atoi(getenv("SOTN_RESTART_PID"));
        for (i = 0; i < 50 && pid > 0 && kill(pid, 0) == 0; i++) {
            usleep(100000);
        }
    }
#endif
#ifdef __SWITCH__
    const char* Switch_Init(void);
    int Switch_ShouldExit(void);
    const char* cue = Switch_Init();
    if (Switch_ShouldExit()) return 0;
#elif defined(_WIN32)
    void Win_Init(int* argc, char*** argv);
    Win_Init(&argc, &argv);
#elif defined(__ANDROID__)
    Android_Init(&argc, &argv);
#endif
    fprintf(stderr, "[boot] sotn-native %s\n", SOTN_VERSION);
    if (!parseArgs(&params, argc, argv)) {
        printHelp();
        return -1;
    }
    {
        void PortMenu_ShaderStart(void); // the RetroArch preset of sotn.ini
        PortMenu_ShaderStart();
    }
    {
        void RoomPatch_Load(void); // room_patch.c: room_patch.json, once
        RoomPatch_Load();
    }
    if (dump_menu_lang) { // no window, no game data: the menu text only
        int PortMenu_DumpMenu(const char* lang, bool switch_rows);
        return PortMenu_DumpMenu(dump_menu_lang, dump_menu_switch);
    }
#ifdef __SWITCH__
    if (!params.diskPath) {
        params.diskPath = cue;
    }
#endif
    // the ini key spawn: a named test point (spawn_point.c), as
    // --spawn-point; on the PC too (cen-maria-boss: the Maria fight)
    if (!params.spawnPoint && g_IniSpawn[0]) {
        bool ok = SpawnPoint_StageForName(g_IniSpawn) >= 0;
        fprintf(stderr, "[boot] spawn %s: %s\n", g_IniSpawn,
                ok ? "ok" : "unknown name, normal start");
        if (ok) {
            params.spawnPoint = g_IniSpawn;
        }
    }
    // 16:9 at scale 3 when no option and no sotn.ini set the view; the demo,
    // replay and test runs keep the stock view their inputs were made with
    int Wide_GetScale(void);
    if (!wide_set && !Wide_GetScale() && params.demo < 0 &&
        !params.replayPath && params.testMode == NO_TEST) {
        Wide_Config(3);
    }
    if (params.stage < 0 && params.spawnPoint != NULL) {
        params.stage = SpawnPoint_StageForName(params.spawnPoint);
    }
    {
        bool Io_DataPresent(void);
        if (!Io_DataPresent()) {
            static const char msg[] =
                "Game data not found: " SOTN_DATA_DIR "/BIN/F_TITLE0.BIN\n"
                "Put the files of your own Castlevania: Symphony of the Night "
                "disc (PS1, USA, SLUS-00067) in the folder \"" SOTN_DATA_DIR
                "\" next to the program.\nSee README.md.";
            fprintf(stderr, "[boot] %s\n", msg);
#ifdef __SWITCH__
            { void Switch_PreflightFailure(const char* message); Switch_PreflightFailure("game data became unavailable after preflight"); }
#endif
#ifdef _WIN32
            {
                int __stdcall MessageBoxA(void*, const char*, const char*,
                                          unsigned);
                MessageBoxA(NULL, msg, "sotn-native", 0x10);
            }
#endif
#ifdef __ANDROID__
            {
                char text[1024];
                snprintf(text, sizeof(text),
                         "Game data not found.\n\nCopy the data folder that "
                         "the Data Maker made from your own disc into\n"
                         "%s/data\n\nThen start the game again.",
                         SDL_GetAndroidExternalStoragePath());
                SDL_ShowSimpleMessageBox(
                    SDL_MESSAGEBOX_ERROR, "sotn-native", text, NULL);
            }
#endif
            return -1;
        }
    }
    Balance_Apply();
    if (!InitGame(&params)) {
#ifdef __SWITCH__
        { void Switch_PreflightFailure(const char* message); Switch_PreflightFailure("INIT_FAIL: screen, audio, or game initialization failed"); }
        fprintf(stderr, "[preflight] INIT_FAIL: screen or sound initialization failed. Send sotn.log and sotn.prev.log.\n");
        fflush(stderr);
#endif
#ifdef __ANDROID__
        SDL_ShowSimpleMessageBox(
            SDL_MESSAGEBOX_ERROR, "sotn-native",
            "The game could not start. It needs OpenGL ES 3.\n\n"
            "The reason is in sotn.log, in the folder of the game data.",
            NULL);
#endif
        return -1;
    }
#ifdef __SWITCH__
    { void Switch_PreflightStage(const char* stage); Switch_PreflightStage("assets_loaded"); }
#endif
    Lang_Init();
    {
        // HD pictures: PNG files (or their .hdt, tools/hdtex_pack.py), the
        // language pack before common
        extern int g_Lang, g_HdTextures, g_HdDump, g_HdStats, g_HdEsFiles;
        fprintf(stderr, "[hd] settings: hd_textures %d hd_dump %d\n",
                g_HdTextures, g_HdDump);
        if (g_HdTextures) {
            // Each language pack is read from inside the program first
            // (CMakeLists.txt: the NRO RomFS on the Switch, linked-in files
            // elsewhere), then from data/HD/<lang>. The first one wins per
            // picture: a loose file never replaces one of the pack inside.
            // A public build has no language pack inside: the Data Maker
            // writes the folder.
#ifdef __SWITCH__
            // es draws its own words with the English letter sheets
            // the es pictures (tools/lang/es/hd_textures.py) come before en
            if (g_Lang == PCLANG_ES) {
                g_HdEsFiles = Psyz_HdTexAddDir("romfs:/es");
                g_HdEsFiles += Psyz_HdTexAddDir("data/HD/es");
            }
            Psyz_HdTexAddDir(g_Lang == PCLANG_UK ? "romfs:/uk" : "romfs:/en");
            Psyz_HdTexAddDir(g_Lang == PCLANG_UK ? "data/HD/uk" : "data/HD/en");
            Psyz_HdTexAddDir("romfs:/common");
#else
            int Sotn_HdAddEmbedded(const char* lang);
            if (g_Lang == PCLANG_ES) { // Spanish pictures before en
                g_HdEsFiles = Sotn_HdAddEmbedded("es");
                g_HdEsFiles += Psyz_HdTexAddDir("data/HD/es");
            }
            Sotn_HdAddEmbedded(g_Lang == PCLANG_UK ? "uk" : "en");
            Psyz_HdTexAddDir(g_Lang == PCLANG_UK ? "data/HD/uk" : "data/HD/en");
            Sotn_HdAddEmbedded("common");
#endif
            // gameplay backgrounds, an experiment (owner, 2026-11-21): only
            // when this folder is there; they draw in play too
            Psyz_HdTexAddPlayDir("data/textures/play");
            // the two dialogue portrait slots (48x72, 8 bpp): HD in play too
            Psyz_HdTexAllow(0, 256, 24, 72, 8);
            Psyz_HdTexAllow(32, 256, 24, 72, 8);
            // BO6 reserves the original pair beside its dialogue text.
            Psyz_HdTexAllow(256, 256, 24, 72, 8);
            Psyz_HdTexAllow(288, 256, 24, 72, 8);
            // LIB loads them at X 64/96 (st/lib/cutscene.c)
            Psyz_HdTexAllow(64, 256, 24, 72, 8);
            Psyz_HdTexAllow(96, 256, 24, 72, 8);
            // Alucard's portrait of the Start menu (F_GAME page, 64x96, 8 bpp)
            Psyz_HdTexAllow(768, 384, 32, 96, 8);
            // the stage-name banners and the ST0 title card (128x128, 4 bpp)
            Psyz_HdTexAllow(64, 256, 32, 128, 4);
            // The palette-independent relic/Garden atlas (relic_title_hd.h).
            Psyz_HdTexAllow(62, 0x130, 1, 64, 4);
            // the HUD digits, both rows (tools/hud_digits.py)
            Psyz_HdTexAllow(968, 280, 20, 16, 4);
            // the pick-up banners of EntityLevelUpAnimation: Life, Heart,
            // Level, relic (26x24 words sampled of the 4 bpp picture)
            {
                int by;
                for (by = 256; by <= 328; by += 24) {
                    if (!Psyz_HdTexAllow(800, by, 26, 24, 4)) {
                        fprintf(stderr, "[hd] allow table full: banner y %d\n", by);
                    }
                }
            }
        }
        if (g_HdDump) {
            Psyz_HdTexDump("data/textures/dump");
        }
        Psyz_HdTexStats(g_HdStats);
    }
    Buttons_Update();
    GlitchRing_Init(SOTN_VERSION);
    fprintf(stderr, "[haptic] boot: rumble %s strength %d panel %d\n",
            Haptic_ModeName(g_RumbleEnabled), g_RumbleStrength,
            g_DebugAudioHaptic);
    Haptic_Init();
    s_PrevDestroy = Psyz_OverlayDestroyCB(OnPlatformQuit);
    atexit(PortShutdown); // an exit() that skips QuitPlatform (sim_pc.c)
    MainGame();
    PortShutdown();
    ResetGame();
    if (params.checkReplay && !Replay_CheckPassed()) {
        return EXIT_FAILURE;
    }
    if (params.rewindTest > 0 && Rewind_TestFailed()) {
        return EXIT_FAILURE;
    }
    if (params.replayPath && Replay_DidDrift()) {
        return -1;
    }
    if (Replay_DemoAborted()) {
        return -1;
    }
    return 0;
}

#ifdef __ANDROID__
#include <SDL3/SDL_main.h> // main is SDL_main: SDLActivity calls it
// A returned SDL_main leaves the process alive, and the next start of the app
// then closes at once (SDLActivity mSDLMainFinished): end the process.
int main(int argc, char* argv[]) { exit(Main(argc, argv)); }
#else
int main(int argc, char* argv[]) { return Main(argc, argv); }
#endif
