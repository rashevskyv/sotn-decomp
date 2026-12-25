// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef PC_H
#define PC_H

#define LEN(x) ((s32)(sizeof(x) / sizeof(*(x))))

const char* SaturnStageOverlay(int stageId);

enum CustomStageId {
    STAGE_ID_SATURN_15 = 0x4C,
    STAGE_ID_SATURN_16 = 0x4D,
    STAGE_ID_SATURN_WARP = 0x4E, // the sixth warp room (Saturn WARP.PRG)
    STAGE_ID_REVERSE_SATURN_15 = 0x6C,
    STAGE_ID_REVERSE_SATURN_16 = 0x6D,
    STAGE_ID_USER_MOD_FIRST = 0x51,
};

#ifndef PLATFORM_PSYZ
#define PLATFORM_PSYZ
#endif

#include <stdio.h>
#include <types.h>
#include <psyz/log.h>
#include <psyz/types.h>

#define DISP_WIDTH 256
#define DISP_HEIGHT 256

#define VRAM_W 1024
#define VRAM_H 512
#define VRAM_STRIDE 2048

enum TestMode {
    NO_TEST,
    TEST_SNDLIB,
};
struct InitGameParams {
    const char* diskPath;
    enum TestMode testMode;
    int stage;
    const char* stageName;
    bool stageOwnsAssets;
    int player;
    int demo;
    int scale;
    const char* recordPath;
    const char* replayPath;
    const char* spawnPoint;
    bool exitAfterReplay;
    bool replayBoundlessFramerate;
    bool checkReplay;
    int rewindTest; // --rewind-test: seconds, 0 = off (rewind.c)
};

struct FileOpenRead {
    const char* filename;
    FILE* file;
    size_t length;
    void* param;
};

struct FileAsString {
    const char* filename;
    const char* content;
    size_t length;
    void* param;
};

typedef struct FileUseContent {
    const char* filename;
    void* content;
    size_t length;
    void* param;
} FileLoad;

extern struct InitGameParams g_GameParams;
bool Fmv_Play(void);
int Wide_GetScale(void);
void Wide_InvalidateLayout(void);
void Wide_RequestRoomRebuild(void);
bool Wide_RoomRebuildPending(void);
void Wide_ClearRoomRebuild(void);
bool Cheat_ReloadLastRoom(void);
bool Cheat_ReloadLastStage(void);
bool Cheat_InBossStage(void); // a boss overlay or Dracula's arena (cheats.c)
void Cheat_WarpStand(void); // after Cheat_Warp: land on a floor (cheats.c)
bool Cheat_Equip(int hand, int item); // false: its weapon did not load
bool Cheat_RoomReloadActive(void);
bool Cheat_StageReloadActive(void);
void Cheat_StageReloadArrive(void);
s32 Cheat_TakeRoomReloadFacing(void);
bool InitGame(struct InitGameParams* params);
void MainGame(void);
void ResetGame(void);

// Controller input record/replay (src/pc/replay.c)
bool Replay_Init(const struct InitGameParams* params);
void Replay_Reset(void);
void Replay_OnFrame(void);
bool Replay_IsPlaying(void);
bool Replay_IsActive(void); // playing or recording
void Replay_RecordMenuButtons(u16 clear, u16 add);
bool Replay_DidDrift(void);
bool Replay_CheckPassed(void);
bool Replay_DemoAborted(void);

bool PcLoadStageChr(const char* path);

bool FileOpenRead(
    bool (*cb)(const struct FileOpenRead*), const char* filename, void* param);
int FileReadToBuf(const char* filename, void* dst, int offset, size_t maxlen);
bool Io_FileExists(const char* filename);
bool SaturnStageHere(int stageId);
bool SaturnStageMissing(int stageId);
s32 SaturnMariaPrgHere(void);
s32 SaturnMariaLoadPrg(void);
bool Saturn_Installed(void); // sim_pc.c
bool FileAsString(bool (*cb)(const struct FileAsString* file),
                  const char* filename, void* param);

// perf_log.c: frame phases (frame order) and counters, main thread only. A
// mark ends its phase.
enum {
    PERF_GFX,
    PERF_DRAW,
    PERF_TAIL,
    PERF_GAME,
    PERF_ACQUIRE, // no mark: psyz times the wait for the window buffer
    PERF_PRESENT,
    PERF_OVL,
    PERF_GPU,
    PERF_WAIT,
    PERF_OTHER,
    PERF_PHASES
};
// Named parts inside the phases, for the spike line. A part nested in another
// one is taken out of the outer part's time.
enum {
    PERF_SUB_REWIND, // Rewind_OnFrame (tail)
    PERF_SUB_SOUND,  // the sound commands: SPU key on/off, audio lock (tail)
    PERF_SUB_MUSIC,  // "roommusic": RoomMusic_Update (game)
    PERF_SUB_LOGIC,  // UpdateGame: state handlers, entity update (game)
    PERF_SUB_RENDER, // RenderTilemap, RenderEntities (game)
    PERF_SUB_PRIMS,  // RenderPrimitives (game)
    PERF_SUB_CD,     // UpdateCd (game)
    PERF_SUB_SYNC,   // the OT end and DrawSync(0): VRAM readbacks (game)
    PERF_SUB_MAP,    // func_800F2120 at Play_Reset: the map in VRAM (logic)
    PERF_SUB_SATSFX, // saturn_sfx.c: audio device open, WAV load (logic)
    PERF_SUB_PALETTE, // func_800EA7CC: palette steps (tail)
    PERF_SUB_HIT,     // RunMainEngine: g_api.o.HitDetection (logic)
    PERF_SUB_PLAYER,  // RunMainEngine: the player and its entities (logic)
    PERF_SUB_STAGE,   // RunMainEngine: room position, stage entities (logic)
    PERF_SUB_SATPLAY, // saturn_sfx.c Play: gain copy, stream put (logic)
    PERF_SUB_HOOKS,   // sotn.c GameLoopCallback: port hooks (gfx)
    PERF_SUB_MAPHINTS, // MapHints_OnFrame (hooks)
    PERF_SUB_ROOM,     // "room": RunMainEngine loads or changes a room (logic)
    PERF_SUB_LOADGFX,  // LoadPendingGfx after VSync (gfx)
    PERF_SUB_READPADS, // ReadPads after VSync (gfx)
    PERF_SUB_PADS,     // psyz: the event pump and the pad poll of VSync()
    PERF_SUB_VBLANK,   // psyz: Psyz_KernelVBlank, VSyncHandler, sound (gfx)
    PERF_SUB_REPLAY,   // Replay_OnFrame (hooks)
    PERF_SUB_CASTLEVIEW, // CastleView_OnFrame (hooks)
    PERF_SUB_EDITOR,     // Editor_OnFrame (hooks)
    PERF_SUB_SWITCH,     // Switch_OnFrame (hooks)
    PERF_SUB_HAPTIC,     // rumble and audio haptics (hooks)
    PERF_SUB_FTP,        // Ftp_OnFrame (inside editor)
    PERF_SUB_INI,        // PortIni_Save: the ini write
    PERF_SUB_MAPPIC,     // map_hints.c LoadPicture
    PERF_SUBS
};
void PerfLog_SubBegin(int sub);
void PerfLog_SubEnd(int sub);
// a named part of the frame; the decomp files define it as plain `call`
// for the PS1 build
#define PERF_PART(sub, call)                                                   \
    do {                                                                       \
        PerfLog_SubBegin(sub);                                                 \
        call;                                                                  \
        PerfLog_SubEnd(sub);                                                   \
    } while (0)
void PerfLog_Mark(int phase);
void PerfLog_Frame(void);
void PerfLog_OnRoom(void);
void PerfLog_IoBegin(void);
void PerfLog_IoEnd(long bytes);
void PerfLog_Music(double ms);
void PerfLog_Flush(void);
void PerfLog_Shutdown(void);
// A benchmark report in its own file (truncated), with perf_log on or off.
// Section ends the running section (writes its row) and starts one; NULL
// only ends it.
void PerfLog_BenchOpen(const char* path, const char* header);
void PerfLog_BenchSection(const char* name);
void PerfLog_BenchClose(void);
// A line of its own in the benchmark's report
void PerfLog_BenchNote(const char* line);
// The benchmark's GPU queries off and on (on after BenchOpen), for an A/B step
void PerfLog_BenchGpuTimers(bool on);

// bench.c: the speed test
const char* Bench_Start(void); // NULL, or why it can not start (WhyWord)
enum { BENCH_FULL, BENCH_QUICK, BENCH_GEOM };
void Bench_Auto(int kind); // --bench, --bench-quick, --bench-geom
void Bench_Only(const char* scene); // --bench-scene
void Bench_Exit(void);              // --bench-exit
int Bench_Running(void);
int Bench_Pad(u16* pad);    // 1: the test drives the pad
const char* Bench_Line(void); // the text on the screen, or NULL
#ifdef __SWITCH__
int Nx_Docked(void); // switch_nx.c
void Nx_KeepAwake(bool on);
void SwitchNx_Clocks(char* out, int size); // switch_nx.c: "clocks: ..."
int SwitchNx_Relaunch(int argc, char** argv); // the next program
#endif
extern int g_GlFinish;

bool FileUseContent(bool (*cb)(const struct FileUseContent* file, void* param),
                    const char* filename, void* param);

typedef struct {
    const void* pcAddr; // equivalent of symbol address on PC
    unsigned psxAddr;   // equivalent of symbol address on PSX
    unsigned size;      // symbol size in bytes
} CutsceneSymbolRange;

void CutscenePcAlloc(const CutsceneSymbolRange* symbols, int count);
u8* CutsceneAddrToPc(u32 psxAddr);

#endif
