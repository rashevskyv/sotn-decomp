// SPDX-License-Identifier: AGPL-3.0-or-later
#include <game.h>
#include "ini_keys.h"
#include <psyz/input.h>
#include <psyz/log.h>
#include <psyz/video.h>
#include "pc.h"
#include "room_stitch.h"
#include "rewind.h"
#include "simple_spells.h"
#include "kill_stats.h"
#include "bestiary.h"
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#include <direct.h>
#else
#include <sys/stat.h>
#endif

extern int g_QuickEnabled; // src/pc/quick_item.c

#define PAD_BUF_LEN 16

// Main recording header
#define RECORDING_MAGIC "SOTN"
#define LEGACY_RECORDING_VERSION 1
#define RECORDING_VERSION 2

// Records architecture and operating system the recorded was generated from
#define CHUNK_MAGIC_OS "OS  "

// Reproduce command line arguments passed as CLI parameters
#define CHUNK_MAGIC_PARA "PARA"

// Reproduce inital game state
#define CHUNK_MAGIC_INIT "INIT"

// Intervaled input + drift check
#define CHUNK_MAGIC_FRAM "FRAM"

#define RECORDINGS_DIR "recordings"

// sotn.ini auto_recording (0 = off, owner 2026-11-29): a normal start
// writes recordings/rec1.bin only when it is 1; --record always does
int g_AutoRecord = INI_DEFAULT_auto_recording;

extern bool g_IsQuitRequested;

typedef struct {
    s16 posXHi;
    s16 posYHi;
    u8 stageId;
    u8 servant;
    u8 subWeapon;
    u8 level;
    u16 hp;
    u16 hpMax;
    u16 mp;
    u16 mpMax;
    u16 hearts;
    u16 heartsMax;
    u32 exp;
    s32 gold;
    u32 randomNext;
    u32 gameStep;
    u32 gameState;
} DriftRecord;
STATIC_ASSERT(!(sizeof(DriftRecord) % 8), "must be aligned by 8");

typedef struct {
    s32 posX;
    s32 posY;
    s32 velocityX;
    s32 velocityY;
    s32 room;
    s32 roomLeft;
    s32 roomTop;
    s32 engineStep;
    u32 input;
    u32 modFingerprint;
    u16 step;
    u16 substep;
} DetailedRecord;
STATIC_ASSERT(sizeof(DetailedRecord) == 44, "replay frame layout");

typedef struct {
    s32 posX;
    s32 posY;
    u32 flags;
    u16 slot;
    u16 id;
    u16 step;
    u16 substep;
} EntityRecord;
STATIC_ASSERT(sizeof(EntityRecord) == 20, "replay entity layout");

typedef struct {
    s32 stage;
    s32 player;
    s32 scale;
    s32 wideScale;
    s32 aspect;
    u32 stageOwnsAssets;
    char stageName[64];
    char spawnPoint[64];
} RecordedParams;
STATIC_ASSERT(sizeof(RecordedParams) == 152, "replay parameter layout");

typedef struct {
    u32 randomNext;
    s32 playableCharacter;
    s32 playerX;
    s32 playerY;
    s32 stageId;
    s32 servant;
    u32 gameTimer;
    s32 gameClearFlag;
    u32 roomCount;
    u32 timer;
    s32 debugPlayer;
    s32 useDisk;
} InitScalars;
STATIC_ASSERT(!(sizeof(InitScalars) % 8), "must be aligned by 8");

enum ReplayMode {
    REPLAY_MODE_NONE,
    REPLAY_MODE_RECORD,
    REPLAY_MODE_REPLAY,
};

static enum ReplayMode mode = REPLAY_MODE_NONE;
static FILE* file = NULL;
static bool didDrift = false;
static bool exitAfterReplay = false;
static bool fastReplay = false;
static bool checkReplay = false;
static bool checkPassed = false;
static bool watchingDemo = false;
static bool demoAborted = false;

static unsigned frameCount = 0;
static long framCountFileOffset = 0;

static unsigned frameVersion = LEGACY_RECORDING_VERSION;
static long replayFrameEnd = 0;
static unsigned replayFrameCount = 0;
static unsigned replayFrameCursor = 0;
static bool recoverFrames = false;
static RecordedParams recordedParams;

static void WriteChunkHeader(
    FILE* f, const char magic[4], unsigned version, unsigned length) {
    fwrite(magic, 1, 4, f);
    fwrite(&version, sizeof(version), 1, f);
    fwrite(&length, sizeof(length), 1, f);
}

static bool ReadChunkHeader(
    FILE* f, char magic[4], unsigned* version, unsigned* length) {
    if (fread(magic, 1, 4, f) != 4) {
        return false;
    }
    if (fread(version, sizeof(*version), 1, f) != 1) {
        return false;
    }
    if (fread(length, sizeof(*length), 1, f) != 1) {
        return false;
    }
    return true;
}

static void CaptureDriftRecord(DriftRecord* out) {
    out->posXHi = g_Entities[0].posX.i.hi;
    out->posYHi = g_Entities[0].posY.i.hi;
    out->stageId = (u8)g_StageId;
    out->servant = (u8)g_Servant;
    out->subWeapon = (u8)g_Status.subWeapon;
    out->level = (u8)g_Status.level;
    out->hp = (u16)g_Status.hp;
    out->hpMax = (u16)g_Status.hpMax;
    out->mp = (u16)g_Status.mp;
    out->mpMax = (u16)g_Status.mpMax;
    out->hearts = (u16)g_Status.hearts;
    out->heartsMax = (u16)g_Status.heartsMax;
    out->exp = g_Status.exp;
    out->gold = g_Status.gold;
    out->randomNext = g_randomNext;
    out->gameStep = g_GameStep;
    out->gameState = g_GameState;
}

static u32 ModFingerprint(void) {
    const s32 settings[] = {
        g_WideX,
        g_WideY,
        g_RoomStitch,
        g_SkipCdRooms,
        // a cheat ON (1) and ON FOR THIS SESSION (2) play the same
        g_JpCards,
        !!g_Cheat.refill,
        !!g_Cheat.invincible,
        !!g_Cheat.walls,
        !!g_Cheat.items,
        !!g_Cheat.map,
        g_Cheat.skipPrologue,
        g_Cheat.character,
    };
    u32 hash = 2166136261u;
    for (int i = 0; i < LEN(settings); i++) {
        hash = (hash ^ (u32)settings[i]) * 16777619u;
    }
    if (g_Cheat.maxLevel) { // only when on: older recordings keep their hash
        hash = (hash ^ 0x4C564Cu) * 16777619u;
    }
    // the Pocket button and spell inputs. Off with the Pocket on counts too:
    // the item is used on release, unlike in older recordings
    if (g_EasySpells || g_QuickEnabled) {
        // 0x4559: held + jump is High Jump and R3 is Sword Brothers
        hash = (hash ^ ((g_EasySpells ? 0x455900u : 0x455400u) + g_EasySpells)) *
               16777619u;
    }
    if (g_EasySpells && g_EasyButton != 7) {
        hash = (hash ^ (0x454200u + g_EasyButton)) * 16777619u;
    }
    if (g_Cheat.stat[STAT_LCK]) {
        hash = (hash ^ 0x4C434Bu) * 16777619u;
    }
    const u32 added[] = {
        !!g_Cheat.hp,
        !!g_Cheat.mp,
        !!g_Cheat.hearts,
        !!g_Cheat.stats,
        !!g_Cheat.stat[STAT_STR],
        !!g_Cheat.stat[STAT_CON],
        !!g_Cheat.stat[STAT_INT],
        !!g_Cheat.alucardLevel,
        !!g_Cheat.familiarLevel,
        g_Cheat.goldMult,
        g_Cheat.expMult,
        g_Cheat.familiarExpMult,
    };
    for (int i = 0; i < LEN(added); i++) {
        if (added[i]) {
            hash = (hash ^ (0x43000000u | i << 8 | added[i])) * 16777619u;
        }
    }
    if (g_BestiaryMode != BESTIARY_BUY) { // the Start menu's rows, the gold
        hash = (hash ^ (0x424500u + g_BestiaryMode)) * 16777619u;
    }
    if (g_NoPause) { // no freeze: the game runs on under the pick-up words
        hash = (hash ^ 0x4E5041u) * 16777619u;
    }
    if (g_RoomStitch) { // the pair list and the merge algorithm
        hash = (hash ^ RoomStitch_Fingerprint()) * 16777619u;
    }
    if (g_SkipCdRooms) { // 'skip wait v2': the rule of the skipped CD wait
        hash = (hash ^ 0x534B5732u) * 16777619u;
    }
    if (g_RoomSlide) { // the slide moves the view and the player: same rule
        hash = (hash ^ 0x534C44u) * 16777619u;
        hash = (hash ^ (u32)g_RoomSlideTime) * 16777619u;
    }
    // the side fog turns the slide and the dark corridor off in rooms one
    // cell wide
    if (g_RoomFog && g_WideX > 0) {
        hash = (hash ^ 0x464F47u) * 16777619u;
    }
    if (g_RoomStitch == 2) { // the auto scan: version of its algorithm
        hash = (hash ^ (0x53540000u | ROOM_STITCH_AUTO_VERSION)) * 16777619u;
    }
    { // room patch (room_patch.c): only when it holds rows (0: none)
        u32 RoomPatch_Hash(void);
        u32 patch = RoomPatch_Hash();
        if (patch) {
            hash = (hash ^ patch) * 16777619u;
        }
    }
    return hash;
}

static void CaptureDetailedRecord(DetailedRecord* out) {
    out->posX = PLAYER.posX.val;
    out->posY = PLAYER.posY.val;
    out->velocityX = PLAYER.velocityX;
    out->velocityY = PLAYER.velocityY;
    out->room = g_LastRoom.active && g_LastRoom.stage == g_StageId
                    ? g_LastRoom.room
                    : -1;
    out->roomLeft = g_Tilemap.left;
    out->roomTop = g_Tilemap.top;
    out->engineStep = g_GameEngineStep;
    out->input = g_pads[0].pressed;
    out->modFingerprint = ModFingerprint();
    out->step = PLAYER.step;
    out->substep = PLAYER.step_s;
}

static unsigned CaptureEntities(EntityRecord* records) {
    unsigned count = 0;
    for (unsigned i = 0; i < TOTAL_ENTITY_COUNT; i++) {
        const Entity* entity = &g_Entities[i];
        if (entity->entityId != 0) {
            records[count++] = (EntityRecord){
                entity->posX.val, entity->posY.val, entity->flags, i,
                entity->entityId, entity->step, entity->step_s};
        }
    }
    return count;
}

static bool Drift(
    const char* field, int slot, int64_t expected, int64_t actual) {
    if (slot < 0) {
        WARNF("replay drift at frame %u: %s expected=%" PRId64
              " actual=%" PRId64,
              replayFrameCursor, field, expected, actual);
    } else {
        WARNF("replay drift at frame %u: entity[%d].%s expected=%" PRId64
              " actual=%" PRId64,
              replayFrameCursor, slot, field, expected, actual);
    }
    return false;
}

#define CHECK_FIELD(field)                                                     \
    do {                                                                       \
        if (a->field != b->field) {                                             \
            return Drift(#field, slot, b->field, a->field);                     \
        }                                                                      \
    } while (0)

static bool DriftRecordsMatch(const DriftRecord* a, const DriftRecord* b) {
    const int slot = -1;
    CHECK_FIELD(posXHi);
    CHECK_FIELD(posYHi);
    CHECK_FIELD(stageId);
    CHECK_FIELD(servant);
    CHECK_FIELD(subWeapon);
    CHECK_FIELD(level);
    CHECK_FIELD(hp);
    CHECK_FIELD(hpMax);
    CHECK_FIELD(mp);
    CHECK_FIELD(mpMax);
    CHECK_FIELD(hearts);
    CHECK_FIELD(heartsMax);
    CHECK_FIELD(exp);
    CHECK_FIELD(gold);
    CHECK_FIELD(randomNext);
    CHECK_FIELD(gameStep);
    CHECK_FIELD(gameState);
    return true;
}

static bool DetailedRecordsMatch(
    const DetailedRecord* a, const DetailedRecord* b) {
    const int slot = -1;
    CHECK_FIELD(modFingerprint);
    CHECK_FIELD(input);
    CHECK_FIELD(posX);
    CHECK_FIELD(posY);
    CHECK_FIELD(velocityX);
    CHECK_FIELD(velocityY);
    CHECK_FIELD(step);
    CHECK_FIELD(substep);
    CHECK_FIELD(room);
    CHECK_FIELD(roomLeft);
    CHECK_FIELD(roomTop);
    CHECK_FIELD(engineStep);
    return true;
}

static bool EntityRecordsMatch(const EntityRecord* a, const EntityRecord* b) {
    const int slot = b->slot;
    CHECK_FIELD(slot);
    CHECK_FIELD(id);
    CHECK_FIELD(posX);
    CHECK_FIELD(posY);
    CHECK_FIELD(step);
    CHECK_FIELD(substep);
    CHECK_FIELD(flags);
    return true;
}
#undef CHECK_FIELD

static void WriteOsChunk(FILE* f) {
    char osName[8] = {0};
    char arch[8] = {0};

#if defined(_WIN32)
    strncpy(osName, "Windows", sizeof(osName));
#elif defined(__APPLE__)
    strncpy(osName, "macOS", sizeof(osName));
#elif defined(__linux__)
    strncpy(osName, "Linux", sizeof(osName));
#else
    strncpy(osName, "Unknown", sizeof(osName));
#endif

#if defined(__x86_64__) || defined(_M_X64)
    strncpy(arch, "x86_x64", sizeof(arch));
#elif defined(__i386__) || defined(_M_IX86)
    strncpy(arch, "i386", sizeof(arch));
#elif defined(__aarch64__) || defined(_M_ARM64)
    strncpy(arch, "ARM64", sizeof(arch));
#elif defined(__arm__) || defined(_M_ARM)
    strncpy(arch, "ARM", sizeof(arch));
#elif defined(__riscv)
    strncpy(arch, "RISC-V", sizeof(arch));
#else
    strncpy(arch, "Unknown", sizeof(arch));
#endif

    WriteChunkHeader(f, CHUNK_MAGIC_OS, 1, sizeof(osName) + sizeof(arch));
    fwrite(osName, 1, sizeof(osName), f);
    fwrite(arch, 1, sizeof(arch), f);
}

static void WriteParamChunk(FILE* f, const struct InitGameParams* params) {
    if (frameVersion == RECORDING_VERSION) {
        int Wide_GetScale(void);
        RecordedParams state = {0};
        state.stage = params->stage;
        state.player = params->player;
        state.scale = params->scale;
        state.wideScale = Wide_GetScale();
        state.aspect = g_Aspect;
        state.stageOwnsAssets = params->stageOwnsAssets;
        if (params->stageName) {
            snprintf(state.stageName, sizeof(state.stageName), "%s",
                     params->stageName);
        }
        if (params->spawnPoint) {
            snprintf(state.spawnPoint, sizeof(state.spawnPoint), "%s",
                     params->spawnPoint);
        }
        WriteChunkHeader(f, CHUNK_MAGIC_PARA, RECORDING_VERSION, sizeof(state));
        fwrite(&state, sizeof(state), 1, f);
        return;
    }
    s32 stage = params->stage;
    s32 player = params->player;
    WriteChunkHeader(f, CHUNK_MAGIC_PARA, 1, sizeof(stage) + sizeof(player));
    fwrite(&stage, sizeof(stage), 1, f);
    fwrite(&player, sizeof(player), 1, f);
}

static bool ApplyParaChunk(FILE* f, unsigned version, unsigned length) {
    s32 stage;
    s32 player;

    if (version == RECORDING_VERSION) {
        RecordedParams* state = &recordedParams;
        if (length != sizeof(*state) || fread(state, sizeof(*state), 1, f) != 1 ||
            !memchr(state->stageName, 0, sizeof(state->stageName)) ||
            !memchr(state->spawnPoint, 0, sizeof(state->spawnPoint)) ||
            state->scale < 1 || state->scale > 8 ||
            state->aspect < 0 || state->aspect >= WIDE_ASPECTS) {
            return false;
        }
        g_GameParams.stage = state->stage;
        g_GameParams.player = state->player;
        g_GameParams.scale = state->scale;
        g_GameParams.stageOwnsAssets = state->stageOwnsAssets != 0;
        g_GameParams.stageName = *state->stageName ? state->stageName : NULL;
        g_GameParams.spawnPoint = *state->spawnPoint ? state->spawnPoint : NULL;
        g_Aspect = state->aspect;
        Wide_Config(state->wideScale);
        return true;
    }
    if (length < sizeof(stage) + sizeof(player) ||
        fread(&stage, sizeof(stage), 1, f) != 1 ||
        fread(&player, sizeof(player), 1, f) != 1) {
        return false;
    }

    g_GameParams.stage = stage;
    g_GameParams.player = player;

    return true;
}

static void WriteInitChunk(FILE* f) {
    InitScalars scalars;
    unsigned statusSize = sizeof(PlayerStatus);
    unsigned castleMapSize = sizeof(g_CastleMap);
    unsigned settingsSize = sizeof(GameSettings);
    unsigned navSize = sizeof(MenuNavigation);
    unsigned length;

    scalars.randomNext = g_randomNext;
    scalars.playableCharacter = g_PlayableCharacter;
    scalars.playerX = g_PlayerX;
    scalars.playerY = g_PlayerY;
    scalars.stageId = g_StageId;
    scalars.servant = g_Servant;
    scalars.gameTimer = g_GameTimer;
    scalars.gameClearFlag = g_GameClearFlag;
    scalars.roomCount = g_RoomCount;
    scalars.timer = g_Timer;
    scalars.debugPlayer = g_DebugPlayer;
    scalars.useDisk = g_UseDisk;

    length =
        sizeof(scalars) + sizeof(unsigned) + statusSize + sizeof(unsigned) +
        castleMapSize + sizeof(unsigned) + settingsSize + sizeof(unsigned) +
        navSize + sizeof(g_BestiaryBought);

    WriteChunkHeader(f, CHUNK_MAGIC_INIT, 1, length);
    fwrite(&scalars, sizeof(scalars), 1, f);

    fwrite(&statusSize, sizeof(statusSize), 1, f);
    fwrite(&g_Status, statusSize, 1, f);

    fwrite(&castleMapSize, sizeof(castleMapSize), 1, f);
    fwrite(g_CastleMap, castleMapSize, 1, f);

    fwrite(&settingsSize, sizeof(settingsSize), 1, f);
    fwrite(&g_Settings, settingsSize, 1, f);

    fwrite(&navSize, sizeof(navSize), 1, f);
    fwrite(&g_MenuNavigation, navSize, 1, f);

    // optional tail: older recordings end above, older builds skip it
    fwrite(&g_BestiaryBought, sizeof(g_BestiaryBought), 1, f);
}

static bool ApplyInitChunk(FILE* f, unsigned length) {
    InitScalars scalars;
    unsigned blobSize;
    long chunkEnd = ftell(f) + (long)length;

    if (fread(&scalars, sizeof(scalars), 1, f) != 1) {
        goto fail;
    }
    g_randomNext = scalars.randomNext;
    g_PlayableCharacter = scalars.playableCharacter;
    g_PlayerX = scalars.playerX;
    g_PlayerY = scalars.playerY;
    g_Servant = scalars.servant;
    g_GameTimer = scalars.gameTimer;
    g_GameClearFlag = scalars.gameClearFlag;
    g_RoomCount = scalars.roomCount;
    g_Timer = scalars.timer;
    g_DebugPlayer = scalars.debugPlayer;
    g_UseDisk = scalars.useDisk;

    if (fread(&blobSize, sizeof(blobSize), 1, f) != 1) {
        goto fail;
    }
    if (blobSize == sizeof(PlayerStatusPs1)) {
        // a replay of 0.8.60 or older: no Saturn items (saturn_items.c)
        PlayerStatusPs1 old;
        if (fread(&old, blobSize, 1, f) != 1) {
            goto fail;
        }
        Status_FromPs1(&g_Status, &old, NULL);
    } else if (blobSize != sizeof(PlayerStatus) ||
               fread(&g_Status, blobSize, 1, f) != 1) {
        goto fail;
    }

    // after the status (the old format zeroes the id): a recording shows
    // nobody's map hints
    MapHints_NewPlaythrough();
    KillStats_Reset();

    if (fread(&blobSize, sizeof(blobSize), 1, f) != 1 ||
        blobSize != sizeof(g_CastleMap)) {
        goto fail;
    }
    if (fread(g_CastleMap, blobSize, 1, f) != 1) {
        goto fail;
    }

    if (fread(&blobSize, sizeof(blobSize), 1, f) != 1 ||
        blobSize != sizeof(GameSettings)) {
        goto fail;
    }
    if (fread(&g_Settings, blobSize, 1, f) != 1) {
        goto fail;
    }

    if (fread(&blobSize, sizeof(blobSize), 1, f) != 1 ||
        blobSize != sizeof(MenuNavigation)) {
        goto fail;
    }
    if (fread(&g_MenuNavigation, blobSize, 1, f) != 1) {
        goto fail;
    }

    // after KillStats_Reset, which forgets the purchase
    if (ftell(f) + (long)sizeof(g_BestiaryBought) <= chunkEnd &&
        fread(&g_BestiaryBought, sizeof(g_BestiaryBought), 1, f) != 1) {
        goto fail;
    }

    return ftell(f) <= chunkEnd;

fail:
    return false;
}

#define FRAM_FRAME_LEN (PAD_BUF_LEN + sizeof(DriftRecord))

static bool LoadFramChunk(FILE* f, long fileEnd, unsigned length) {
    long payloadStart = ftell(f);
    long available = fileEnd - payloadStart;
    if (payloadStart < 0 || available < (long)sizeof(replayFrameCount) ||
        fread(&replayFrameCount, sizeof(replayFrameCount), 1, f) != 1) {
        return false;
    }
    if (checkReplay &&
        (!length || (uint64_t)available != length || !replayFrameCount)) {
        ERRORF("replay check requires a finalized, nonempty recording");
        return false;
    }
    recoverFrames = length == 0 || length > (uint64_t)available;
    replayFrameEnd = recoverFrames ? fileEnd : payloadStart + length;
    if (frameVersion == LEGACY_RECORDING_VERSION) {
        unsigned availableFrames = (replayFrameEnd - ftell(f)) / FRAM_FRAME_LEN;
        if (recoverFrames || replayFrameCount > availableFrames) {
            replayFrameCount = availableFrames;
        }
        recoverFrames = false;
    }
    replayFrameCursor = 0;
    return recoverFrames ? ftell(f) < replayFrameEnd : replayFrameCount != 0;
}

static bool ParseChunks(FILE* f, long fileEnd) {
    char magic[4];
    unsigned version;
    unsigned length;
    bool gotInit = false;
    bool gotParams = false;

    while (ReadChunkHeader(f, magic, &version, &length)) {
        long start = ftell(f);
        if (!memcmp(magic, CHUNK_MAGIC_FRAM, 4) && version == frameVersion) {
            return (!checkReplay || (gotInit && gotParams)) &&
                   LoadFramChunk(f, fileEnd, length);
        }
        if (start < 0 || start > fileEnd ||
            length > (uint64_t)(fileEnd - start)) {
            return false;
        }
        if (memcmp(magic, CHUNK_MAGIC_INIT, 4) == 0 && version == 1) {
            gotInit = ApplyInitChunk(f, length);
            if (!gotInit) {
                return false;
            }
        } else if (memcmp(magic, CHUNK_MAGIC_PARA, 4) == 0 &&
                   version == frameVersion) {
            gotParams = ApplyParaChunk(f, version, length);
            if (!gotParams) {
                return false;
            }
        } else if (memcmp(magic, CHUNK_MAGIC_OS, 4) != 0) {
            WARNF("unrecognized recording chunk '%.4s' v%u, skipping %u bytes",
                  magic, version, length);
        }
        if (fseek(f, start + length, SEEK_SET) != 0) {
            return false;
        }
    }
    return false;
}

static long recordedPadOffset = -1;
static u16 recordedPadButtons;

bool Replay_IsPlaying(void) { return mode == REPLAY_MODE_REPLAY; }
bool Replay_IsActive(void) { return mode != REPLAY_MODE_NONE; }

static void RecordWriteFailed(void) {
    ERRORF("recording write failed after %u frames", frameCount);
    fclose(file);
    file = NULL;
    mode = REPLAY_MODE_NONE;
    recordedPadOffset = -1;
}

void Replay_RecordMenuButtons(u16 clear, u16 add) {
    if (mode != REPLAY_MODE_RECORD || recordedPadOffset < 0 || Rewind_Busy()) {
        return;
    }

    // VSync captures the SIO bytes for the next ReadPads. That read decides
    // which PS1 buttons the controller's face buttons give in this menu.
    // Save the decision in the same frame so playback needs no SDL pad.
    long offset = recordedPadOffset;
    recordedPadOffset = -1;
    u16 buttons = (recordedPadButtons & ~clear) | add;
    if (buttons == recordedPadButtons) {
        return;
    }
    u16 wire = ~buttons;
    const u8 bytes[] = {wire >> 8, wire & 0xFF};
    long end = ftell(file);
    if (end < 0 || fseek(file, offset + 2, SEEK_SET) ||
        fwrite(bytes, 1, sizeof(bytes), file) != sizeof(bytes) ||
        fseek(file, end, SEEK_SET)) {
        RecordWriteFailed();
    }
}

// intervaled PAD0 input + drift detection record
static void RecordFrame(void) {
    char frame[PAD_BUF_LEN] = {0};
    Psyz_PadsGet(0, frame, sizeof(frame));
    recordedPadOffset = frame[0] == 0 ? ftell(file) : -1;
    recordedPadButtons = ~((u8)frame[2] << 8 | (u8)frame[3]);
    fwrite(frame, 1, sizeof(frame), file);

    DriftRecord drift;
    CaptureDriftRecord(&drift);
    fwrite(&drift, sizeof(drift), 1, file);

    if (frameVersion == RECORDING_VERSION) {
        DetailedRecord state;
        EntityRecord entities[TOTAL_ENTITY_COUNT];
        CaptureDetailedRecord(&state);
        unsigned count = CaptureEntities(entities);
        fwrite(&state, sizeof(state), 1, file);
        fwrite(&count, sizeof(count), 1, file);
        fwrite(entities, sizeof(*entities), count, file);
    }

    // ensure frame gets written in the event the game crashes right after
    if (fflush(file) != 0 || ferror(file)) {
        RecordWriteFailed();
        return;
    }
    frameCount++;
}

static bool ReadReplayFrame(void) {
    char pad[PAD_BUF_LEN];
    DriftRecord expected;
    DetailedRecord expectedState;
    EntityRecord expectedEntities[TOTAL_ENTITY_COUNT];
    unsigned expectedCount = 0;

    if (fread(pad, 1, sizeof(pad), file) != sizeof(pad) ||
        fread(&expected, sizeof(expected), 1, file) != 1) {
        return false;
    }
    if (frameVersion == RECORDING_VERSION &&
        (fread(&expectedState, sizeof(expectedState), 1, file) != 1 ||
         fread(&expectedCount, sizeof(expectedCount), 1, file) != 1 ||
         expectedCount > TOTAL_ENTITY_COUNT ||
         fread(expectedEntities, sizeof(*expectedEntities), expectedCount,
               file) != expectedCount)) {
        return false;
    }
    if (ftell(file) > replayFrameEnd) {
        return false;
    }

    if (!didDrift) {
        DriftRecord live;
        CaptureDriftRecord(&live);
        didDrift = !DriftRecordsMatch(&live, &expected);
        if (!didDrift && frameVersion == RECORDING_VERSION) {
            DetailedRecord state;
            EntityRecord entities[TOTAL_ENTITY_COUNT];
            CaptureDetailedRecord(&state);
            unsigned count = CaptureEntities(entities);
            didDrift = !DetailedRecordsMatch(&state, &expectedState);
            if (!didDrift && count != expectedCount) {
                didDrift = !Drift("entities.count", -1, expectedCount, count);
            }
            for (unsigned i = 0; !didDrift && i < count; i++) {
                didDrift = !EntityRecordsMatch(&entities[i], &expectedEntities[i]);
            }
        }
    }
    if (checkReplay && didDrift) {
        g_IsQuitRequested = true;
    } else {
        Psyz_PadsSet(0, pad, sizeof(pad));
    }
    return true;
}

static void ReplayEnded(void) {
    if (exitAfterReplay) {
        g_IsQuitRequested = true;
    } else if (fastReplay) {
        fastReplay = false;
        Psyz_VideoSetVsyncMode(PSYZ_VSYNC_AUTO);
    }
}

static void ReplayFrame(void) {
    if ((checkReplay && didDrift) || checkPassed) {
        return;
    }
    if (recoverFrames ? ftell(file) < replayFrameEnd
                      : replayFrameCursor < replayFrameCount) {
        if (!ReadReplayFrame()) {
            ERRORF("could not read replay frame %u", replayFrameCursor);
            didDrift = true;
            replayFrameCursor = replayFrameCount;
            recoverFrames = false;
            ReplayEnded();
            return;
        }
        replayFrameCursor++;
    }
    if (!recoverFrames && replayFrameCursor == replayFrameCount &&
        checkReplay && !didDrift) {
        checkPassed = ftell(file) == replayFrameEnd;
        if (checkPassed) {
            INFOF("replay check passed: %u frames", replayFrameCursor);
        } else {
            ERRORF("replay has data after the last declared frame");
            didDrift = true;
        }
        ReplayEnded();
    } else if (recoverFrames ? ftell(file) >= replayFrameEnd
                             : replayFrameCursor >= replayFrameCount) {
        ReplayEnded();
    }
}

static void DemoFrame(void) {
    static bool demoStarted = false;

    if (g_GameState == Game_GameOver) {
        if (!demoAborted) {
            demoAborted = true;
            ERRORF("demo ended early: the player died during playback");
        }
        ReplayEnded();
        return;
    }
    if (g_DemoMode == Demo_PlaybackInit || g_DemoMode == Demo_Playback) {
        demoStarted = true;
        return;
    }
    if (!demoStarted) {
        return;
    }
    ReplayEnded();
}

static bool StartReplay(const struct InitGameParams* params) {
    char magic[4];
    unsigned version;
    long fileEnd;

    file = fopen(params->replayPath, "rb");
    if (!file) {
        ERRORF("failed to open '%s' for replay", params->replayPath);
        return false;
    }
    if (fread(magic, 1, 4, file) != 4 || memcmp(magic, RECORDING_MAGIC, 4) ||
        fread(&version, sizeof(version), 1, file) != 1) {
        ERRORF("'%s' is not a valid recording file", params->replayPath);
        goto fail;
    }
    if (version != LEGACY_RECORDING_VERSION && version != RECORDING_VERSION) {
        ERRORF("'%s' has unsupported recording version %u", params->replayPath,
               version);
        goto fail;
    }
    checkReplay = params->checkReplay;
    if (checkReplay && version == LEGACY_RECORDING_VERSION) {
        ERRORF("recording version 1 supports playback; replay check requires "
               "a detailed recording made with --record");
        goto fail;
    }
    frameVersion = version;
    if (fseek(file, 0, SEEK_END) != 0 || (fileEnd = ftell(file)) < 8 ||
        fseek(file, 8, SEEK_SET) != 0 || !ParseChunks(file, fileEnd)) {
        ERRORF("'%s' has invalid or incomplete recording chunks",
               params->replayPath);
        goto fail;
    }
    exitAfterReplay = params->exitAfterReplay || checkReplay;
    fastReplay = params->replayBoundlessFramerate;
    if (fastReplay) {
        Psyz_VideoSetVsyncMode(PSYZ_VSYNC_LIMITLESS);
    }
    mode = REPLAY_MODE_REPLAY;
    return true;

fail:
    fclose(file);
    file = NULL;
    return false;
}

// Rotate the default recordings. rec4.bin is deleted, existing recordings are
// shifted up by one (rec1 -> rec2, ...), recordings/rec1.bin is free to use.
static void RotateRecordings(void) {
    const int rotationCount = 4;
    char oldPath[256];
    char newPath[256];
    int i;

#if defined(_WIN32)
    _mkdir(RECORDINGS_DIR);
#else
    mkdir(RECORDINGS_DIR, 0755);
#endif
    snprintf(oldPath, sizeof(oldPath), "%s/rec%d.bin", RECORDINGS_DIR,
             rotationCount);
    remove(oldPath);

    for (i = rotationCount - 1; i >= 1; i--) {
        snprintf(oldPath, sizeof(oldPath), "%s/rec%d.bin", RECORDINGS_DIR, i);
        snprintf(
            newPath, sizeof(newPath), "%s/rec%d.bin", RECORDINGS_DIR, i + 1);
        rename(oldPath, newPath);
    }
}

static void StartRecording(const struct InitGameParams* params) {
    char defaultPath[64];
    const char* path;

    if (params->recordPath) {
        path = params->recordPath;
    } else {
        RotateRecordings();
        snprintf(
            defaultPath, sizeof(defaultPath), "%s/rec1.bin", RECORDINGS_DIR);
        path = defaultPath;
    }
    file = fopen(path, "wb");
    if (!file) {
        WARNF("failed to open '%s' for recording", path);
        return;
    }
#if defined(__APPLE__) || defined(__linux__)
    int fd = fileno(file);
    if (fd >= 0) {
        // make fflush non-blocking, useful for very slow drives
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    }
#endif
    // Keep automatic diagnostic recordings small. --record opts into the
    // full entity snapshots used by replay check.
    frameVersion =
        params->recordPath ? RECORDING_VERSION : LEGACY_RECORDING_VERSION;
    // The SDL backend can close the process directly on a window quit.
    if (frameVersion == RECORDING_VERSION && atexit(Replay_Reset) != 0) {
        ERRORF("failed to register recording finalization");
        fclose(file);
        file = NULL;
        return;
    }
    fwrite(RECORDING_MAGIC, 1, 4, file);
    fwrite(&frameVersion, sizeof(frameVersion), 1, file);

    WriteOsChunk(file);
    WriteParamChunk(file, params);
    WriteInitChunk(file);

    // A zero payload length marks an unfinished recording.
    WriteChunkHeader(file, CHUNK_MAGIC_FRAM, frameVersion, 0);
    framCountFileOffset = ftell(file);
    unsigned placeholderFrameCount = 0;
    fwrite(&placeholderFrameCount, sizeof(placeholderFrameCount), 1, file);
    fflush(file);

    mode = REPLAY_MODE_RECORD;
}

bool Replay_Init(const struct InitGameParams* params) {
    didDrift = false;
    checkPassed = false;
    if (params->replayPath) {
        return StartReplay(params);
    } else if (params->demo >= 0) {
        watchingDemo = true;
        exitAfterReplay = params->exitAfterReplay;
        fastReplay = params->replayBoundlessFramerate;
        if (fastReplay) {
            Psyz_VideoSetVsyncMode(PSYZ_VSYNC_LIMITLESS);
        }
    } else if (params->recordPath || g_AutoRecord) {
        // sotn.ini is read before this (Win_Init, Switch_Init, --ini)
        StartRecording(params);
    }
    return true;
}

void Replay_Reset(void) {
    if (mode == REPLAY_MODE_RECORD) {
        if (file) {
            long end = ftell(file);
            long payloadLength = end - framCountFileOffset;
            if (payloadLength >= (long)sizeof(frameCount) &&
                (uint64_t)payloadLength <= UINT_MAX &&
                fseek(file, framCountFileOffset - (long)sizeof(unsigned),
                      SEEK_SET) == 0) {
                unsigned length = payloadLength;
                fwrite(&length, sizeof(length), 1, file);
                fwrite(&frameCount, sizeof(frameCount), 1, file);
            }
            fclose(file);
            file = NULL;
        }
        frameCount = 0;
    } else if (mode == REPLAY_MODE_REPLAY) {
        if (file) {
            fclose(file);
            file = NULL;
        }
        replayFrameCount = 0;
        replayFrameCursor = 0;
        exitAfterReplay = false;
        fastReplay = false;
    } else if (watchingDemo) {
        watchingDemo = false;
        exitAfterReplay = false;
        fastReplay = false;
    }
    mode = REPLAY_MODE_NONE;
    recordedPadOffset = -1;
}

void Replay_OnFrame(void) {
    if (Rewind_Busy()) {
        return; // the rewind replays its own pad log (rewind.c)
    }
    if (mode == REPLAY_MODE_RECORD) {
        RecordFrame();
    } else if (mode == REPLAY_MODE_REPLAY) {
        ReplayFrame();
    } else if (watchingDemo) {
        DemoFrame();
    }
}

// The drift records of this frame in one block, for the rewind test
// (rewind.c): at most REPLAY_STATE_MAX bytes
typedef struct {
    DriftRecord drift;
    DetailedRecord detail;
    unsigned count;
    EntityRecord entities[TOTAL_ENTITY_COUNT];
} FrameState;
STATIC_ASSERT(sizeof(FrameState) <= 5248, "REPLAY_STATE_MAX of rewind.c");

unsigned Replay_CaptureState(void* out) {
    FrameState* s = out;
    CaptureDriftRecord(&s->drift);
    CaptureDetailedRecord(&s->detail);
    s->count = CaptureEntities(s->entities);
    return sizeof(*s);
}

bool Replay_StatesMatch(
    const void* expected, const void* actual, unsigned frame) {
    const FrameState* e = expected;
    const FrameState* a = actual;
    unsigned cursor = replayFrameCursor;
    bool ok;
    replayFrameCursor = frame; // the frame Drift() prints
    ok = DriftRecordsMatch(&a->drift, &e->drift) &&
         DetailedRecordsMatch(&a->detail, &e->detail);
    if (ok && a->count != e->count) {
        ok = Drift("entities.count", -1, e->count, a->count);
    }
    for (unsigned i = 0; ok && i < a->count; i++) {
        ok = EntityRecordsMatch(&a->entities[i], &e->entities[i]);
    }
    replayFrameCursor = cursor;
    return ok;
}

bool Replay_DidDrift(void) { return didDrift; }

bool Replay_CheckPassed(void) { return checkPassed; }

bool Replay_DemoAborted(void) { return demoAborted; }
