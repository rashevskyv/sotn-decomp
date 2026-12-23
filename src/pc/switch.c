// SPDX-License-Identifier: AGPL-3.0-or-later
// Nintendo Switch glue: boot log, optional CD audio, the vibration pad.
#include <game.h>
#include "ini_keys.h"
#include "haptic.h"
#include "glitch_ring.h"
#include "switch_preflight.h"
#include <libcd.h>
#include <sfx.h>
#include <psyz/audio.h>
#include <psyz/video.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>


void SwitchNx_InitAppletEvents(void);
bool SwitchLog_Open(FILE* stream, const char* path); // switch_log.c
void SwitchLog_Async(void);
void SaturnSfx_Close(void); // saturn_sfx.c
void SwitchNx_InitHomeSave(void);
bool SwitchNx_TakeAudioResume(void);
bool CdSoundCommandQueueEmpty(void);
bool Io_FileExists(const char* filename);
int Psyz_AudioIsPaused(void);
extern s16 g_PlayingXaBgmId;

static bool FileExists(const char* path) {
    struct stat st;
    return stat(path, &st) == 0;
}

static int s_PreflightContinue;
int Switch_ShouldExit(void) { return !s_PreflightContinue; }

// Called first in main(). Returns the cue sheet for CD audio, or NULL.
const char* Switch_Init(void) {
    int SwitchNx_RomfsInit(void);
    int romfs_result;
    bool stdout_ok, stderr_ok;
    mkdir(SWITCH_DIR, 0755);
    chdir(SWITCH_DIR); // memory card saves go to bu00/ and bu10/ here
    // one file per stream: the Switch FS refuses a second open for write
    // Both go through a ring in memory (switch_log.c), direct until the first
    // frame.
    stdout_ok = SwitchLog_Open(stdout, SWITCH_DIR "/sotn.out.log") ||
                freopen(SWITCH_DIR "/sotn.out.log", "w", stdout) != NULL;
    // keep the log of the previous run: a fetch after a restart still has it
    remove(SWITCH_DIR "/sotn.prev.log");
    rename(SWITCH_DIR "/sotn.log", SWITCH_DIR "/sotn.prev.log");
    stderr_ok = SwitchLog_Open(stderr, SWITCH_DIR "/sotn.log") ||
                freopen(SWITCH_DIR "/sotn.log", "w", stderr) != NULL;
    if (stdout_ok) setvbuf(stdout, NULL, _IONBF, 0);
    // Keep boot diagnostics through aborts until the first frame.
    if (stderr_ok) setvbuf(stderr, NULL, _IONBF, 0);
    Switch_PreflightEarly(SWITCH_DIR, SOTN_VERSION, 0);
    // rewind = 0 is a built-in Switch default (ini_keys.c); menu.json
    // "defaults" and sotn.ini can change it
    PortMenu_LoadIniDefaults();
    PortIni_Load(SWITCH_DIR "/sotn.ini");
    PortIni_Flush(); // a first run wrote it: the preflight looks for the file
    romfs_result = SwitchNx_RomfsInit();
    s_PreflightContinue = Switch_Preflight(SWITCH_DIR, g_LangNext,
                                           romfs_result == 0 && FileExists("romfs:/common"),
                                           stdout_ok && stderr_ok, SOTN_VERSION, 0);
    if (!s_PreflightContinue) return NULL;
    atexit(Switch_PreflightEnd);
    SwitchNx_InitAppletEvents();
    SwitchNx_InitHomeSave();
    fprintf(stderr, "[boot] romfs (HD pictures): %s (0x%x)\n",
            romfs_result == 0 ? "ok" : "NOT MOUNTED, no HD pictures", romfs_result);
    fprintf(stderr, "[boot] data dir %s: %s\n", SOTN_DATA_DIR,
            Io_FileExists(SOTN_DATA_DIR "/DRA.BIN") ? "ok" : "DRA.BIN MISSING");
    // XA_STR1 is a raw-sector slice of the disc; with SetCdPos(0) a game
    // sector is a sector inside it. Own cue name, rewritten every boot, so an
    // old full-disc sotn.cue can not take its place.
    const char* cue = SWITCH_DIR "/sotn-xa.cue";
    const char* xa = "data/SD/XA_STR1";
    bool ok = FileExists(SOTN_DATA_DIR "/SD/XA_STR1");
    if (!ok && FileExists(SOTN_DATA_DIR "/SD/XA_STR1.")) {
        xa = "data/SD/XA_STR1."; // the extractor keeps the ISO 9660 dot
        ok = true;
    }
    FILE* f = ok ? fopen(cue, "w") : NULL;
    if (f) {
        fprintf(f, "FILE \"%s\" BINARY\n"
                   "  TRACK 01 MODE2/2352\n"
                   "    INDEX 01 00:00:00\n", xa);
        ok = fclose(f) == 0;
    } else {
        ok = false;
    }
    fprintf(stderr, "[boot] cd audio %s -> %s: %s\n", cue, xa,
            ok ? "found" : "MISSING, music off");
    return ok ? cue : NULL;
}

static void Switch_ResumeCreditsAudio(void) {
    if (g_PlayingXaBgmId != MU_STAFF_CREDITS - 0x300 ||
        !CdSoundCommandQueueEmpty()) {
        return;
    }

    const bool wasPaused = Psyz_AudioIsPaused();
    // The Switch audio driver keeps its audren queue across sleep. Reopen it
    // while keeping the emulated SPU and the current CD filter and volume.
    SaturnSfx_Close(); // it would keep the old device open
    Psyz_AudioDestroy();

    u_char position[8];
    bool restarted = false;
    if (CdControl(CdlGetlocL, NULL, position) &&
        CdControlF(CdlSetloc, position)) {
        Music_Loop(); // keep the cursor if an enhanced music file is active
        restarted = CdControlF(CdlReadN, NULL);
    }

    if (Psyz_AudioInit() != 0) {
        fprintf(stderr, "[audio] Switch credits resume: device reopen failed\n");
        return;
    }
    if (wasPaused) {
        Psyz_AudioPause();
    }
    fprintf(stderr, "[audio] Switch credits resume: CD read %s\n",
            restarted ? "restarted" : "failed");
}

// Called on every vsync: the vibration pad and touch. The rumble on HP loss
// is Haptic_OnHp (sotn.c).
void Switch_OnFrame(void) {
    static bool first_frame = true;
    if (first_frame) {
        first_frame = false;
        fprintf(stderr, "[boot] first frame\n");
        Switch_PreflightStage("first_frame");
        if (!g_LogSync) {
            // A line goes into the ring at its end and a thread writes the
            // card: fflush and printf cost a memcpy on this thread.
            fflush(stderr);
            setvbuf(stderr, NULL, _IOLBF, 1024);
            SwitchLog_Async();
        }
    }
    if (SwitchNx_TakeAudioResume()) {
        Switch_ResumeCreditsAudio();
    }
    void SwitchNx_UpdateVibration(void);
    SwitchNx_UpdateVibration();

    // touch for the port menu map (switch_nx.c reads libnx)
    int SwitchNx_Touches(float* x, float* y, int max);
    float tx[2], ty[2];
    extern s32 g_WarpMapCursor[3]; // the warp map takes touch too
    int x[2], y[2], n = (PortMenu_IsOpen() || g_WarpMapCursor[0] ||
                           (g_GameState == Game_Play && g_GameEngineStep == Engine_Map))
                            ? SwitchNx_Touches(tx, ty, 2) : 0;
    PsyzSize d = Psyz_VideoGetDisplaySize();
    for (int i = 0; i < n; i++) {
        // touch is 1280x720 screen pixels; the display may differ
        x[i] = (int)(tx[i] * d.w / 1280);
        y[i] = (int)(ty[i] * d.h / 720);
    }
    PortMenu_Touch(n, x, y);
}
