// SPDX-License-Identifier: AGPL-3.0-or-later
// C224: the music goes on, quieter and muffled (psyz/cdroom.h), in a save room
// he walks into, in a teleport chamber, in pause and on the full map, at the
// volumes of the settings. In a save room it comes from the door he came
// through, in a chamber from its door. A save room or a chamber also has a room
// reverb on all sound. A load or a start inside a save room stays silent, as on
// PS1 (62DEC.c).
#include "room_music.h"
#include "dra.h"
#include "dra_bss.h"
#include "pc.h"
#include "sfx.h"
#include <psyz/audio.h>
#include <psyz/cdroom.h>

void func_80131FCC(void);
void func_80133FCC(void);
void ExecCdSoundCommands(void);
int PortMenu_IsOpen(void);

bool RoomMusic_XaIsOneShot(void) {
    return g_PlayingXaBgmId != 0 && D_80139014 == 2;
}

bool RoomMusic_VoiceHeld(void) {
    return RoomMusic_XaIsOneShot() ||
           (RoomMusic_InQueue(g_CdSoundCommandQueue, g_CdSoundCommandQueuePos,
                              CD_SOUND_COMMAND_START_XA) &&
            g_XaMusicConfigs[g_QueuedXaBgmId].unk230 == 2);
}

// The ST0 / Richter pause: US PS1 mutes the CD, so a voice line is not heard.
// Here it also stands still and goes on after the pause: the CD input of the
// SPU holds, and the XA length timer D_8013AEF4 (vsyncs) moves with it
static void HoldVoice(bool on) {
    static bool held;
    static s32 last;
    const s32 now = VSync(-1);
    if (held) {
        D_8013AEF4 += now - last;
    }
    held = on;
    last = now;
    Psyz_SpuSetCdHold(on);
}

static int s_EntrySide = 1; // of the save room

void RoomMusic_KeepStageMusic(void) {
    s32 id = currentMusicId;
    s_EntrySide = RoomMusic_EntrySide(g_PlayerX);
    if (stopMusicFlag || id <= 0x300) {
        id = g_StageMusicId ? g_StageMusicId : g_StagesLba[g_StageId].musicId;
    }
    if (g_PlayingXaBgmId != id - 0x300) {
        currentMusicId = id;
        PlaySfx(id);
    }
    stopMusicFlag = false;
}

static bool s_KeepOnReload;
static s32 s_ChamberSeen;     // stage and cell of the chamber that was served
static bool s_ChamberStarted; // its track was started there

void RoomMusic_BeforeReload(void) {
    s_KeepOnReload = RoomMusic_InSaveRoom() && !stopMusicFlag;
    // the reload mutes all: a chamber starts its track again
    s_ChamberSeen = 0;
    s_ChamberStarted = false;
}

bool RoomMusic_TakeReload(void) {
    bool keep = s_KeepOnReload;
    s_KeepOnReload = false;
    return keep;
}

// the side of the door of the teleport chamber he is in, 0: he is in none
static int TeleportDoorSide(void) {
    int sides = 0;
    if (g_StageId != STAGE_WRP && g_StageId != STAGE_RWRP &&
        (int)g_StageId != STAGE_ID_SATURN_WARP) {
        return 0;
    }
    for (RoomHeader* r = g_api.o.rooms; r->left != 0x40; r++) {
        sides |= RoomMusic_Neighbour(
            g_Tilemap.left, g_Tilemap.right, g_Tilemap.top, r->left, r->top,
            r->right, r->bottom);
    }
    return RoomMusic_DoorSide(sides);
}

// A teleport chamber has no area music: the quiet wind plays once on entering
// and goes on from chamber to chamber. It stops when he leaves, and the area
// music he came with comes back
static void ChamberMusic(bool chamber) {
    static s32 before; // currentMusicId when the wind was started here
    if (!chamber) {
        // after a stage change the wind is not ours
        if (s_ChamberStarted && currentMusicId == SE_INTRO_WIND_QUIET &&
            (s_ChamberSeen >> 16) - 1 == g_StageId) {
            PlaySfx(SET_STOP_MUSIC);
            currentMusicId = before;
        }
        s_ChamberStarted = false;
        s_ChamberSeen = 0;
        return;
    }
    // once a visit, after a load and its fade out: the fade of the way out
    // does not start it again. Music off here: nothing starts
    const s32 here =
        (g_StageId + 1) << 16 | g_Tilemap.left << 8 | g_Tilemap.top;
    if (g_RoomMix.teleport_music && g_RoomMix.teleport &&
        s_ChamberSeen != here && g_GameStep == Play_Default && !g_IsUsingCd &&
        !g_CdSoundCommandQueuePos) {
        s_ChamberSeen = here;
        // chamber to chamber: the wind goes on, it is not started again
        if (currentMusicId != SE_INTRO_WIND_QUIET) {
            before = currentMusicId;
            PlaySfx(SET_STOP_MUSIC);
            currentMusicId = SE_INTRO_WIND_QUIET;
            PlaySfx(SE_INTRO_WIND_QUIET);
            stopMusicFlag = false;
        }
        s_ChamberStarted = true;
    }
}

// A voice on the CD input (the XA rows after the last music track), playing or
// queued: it takes sfx_volume, not music_volume. Queued counts, so the 0.37 s
// ramp of the CD target is done before the voice starts
static bool CdVoice(void) {
    const int last_music = MU_MOONLIGHT_NOCTURNE - 0x300;
    return g_PlayingXaBgmId > last_music ||
           (RoomMusic_InQueue(g_CdSoundCommandQueue, g_CdSoundCommandQueuePos,
                              CD_SOUND_COMMAND_START_XA) &&
            g_QueuedXaBgmId > last_music);
}

// skip_cd_rooms: frames at the door, -1 no skip; frames of the new track, -1
// not yet (room_music.h)
static int s_SkipLeave = -1, s_SkipArrive = -1;

void RoomMusic_SkipStart(void) {
    s_SkipLeave = 0;
    s_SkipArrive = -1;
}

// a game frame at the door: the port menu does not count it
bool RoomMusic_SkipWait(void) {
    if (!RoomMusic_SkipWaits(s_SkipLeave)) {
        return false;
    }
    s_SkipLeave++;
    return true;
}

bool RoomMusic_SkipAtDoor(void) { return RoomMusic_SkipWaits(s_SkipLeave); }

// The gain of a skip. The fade in starts when the stage is in play and its
// track no longer waits in the CD queue: a stage with no music is not muted.
// No state outlives its place: a rewind or a quit ends the skip.
static int SkipGain(void) {
    if (s_SkipLeave < 0) {
        return 256;
    }
    if (g_GameState != Game_Play ||
        (RoomMusic_SkipWaits(s_SkipLeave) &&
         g_GameStep != Play_PrepareNextStage)) {
        s_SkipLeave = -1;
        return 256;
    }
    if (s_SkipArrive >= 0) {
        if (++s_SkipArrive >= ROOM_MUSIC_SKIP_FADE_IN) {
            s_SkipLeave = -1;
        }
    } else if (!RoomMusic_SkipWaits(s_SkipLeave) &&
               g_GameStep == Play_Default &&
               g_GameEngineStep != Engine_Init &&
               !RoomMusic_InQueue(g_CdSoundCommandQueue,
                                  g_CdSoundCommandQueuePos,
                                  CD_SOUND_COMMAND_START_XA)) {
        s_SkipArrive = 0;
    }
    return RoomMusic_SkipGain(s_SkipLeave, s_SkipArrive);
}

void RoomMusic_Update(void) {
    bool play = g_GameState == Game_Play;
    bool pause = play && RoomMusic_IsPause(
                             PortMenu_IsOpen(),
                             g_GameEngineStep == Engine_Menu ||
                                 g_GameEngineStep == Engine_0x70);
    bool map = play && g_GameEngineStep == Engine_Map;
    bool in_save = play && RoomMusic_InSaveRoom();
    // stopMusicFlag: silent since a load; the exit track must start clear
    bool save = in_save && !stopMusicFlag;
    int door = play ? TeleportDoorSide() : 0;
    if (play) {
        ChamberMusic(door != 0);
    }
    HoldVoice(play && g_GameEngineStep == Engine_0x70 &&
              RoomMusic_VoiceHeld());
    const RoomSound mix = RoomMusic_Mix(
        &g_RoomMix, pause, map, save, door != 0, in_save || door != 0,
        door != 0 ? door : s_EntrySide, g_Settings.isSoundMono);
    // the skip fade is one more factor: the CD input carries the XA, the
    // music files and (Psyz_CdRoomProcess) the Saturn librarian theme
    Psyz_SpuSetCdRoom(RoomMusic_CdVolume(mix.volume * SkipGain() / 256,
                                         CdVoice(), g_MusicVolume,
                                         Psyz_AudioSfxVolume),
                      mix.muffle, mix.pan, mix.reverb, g_Settings.isSoundMono);
}

// The game logic and the SFX stand still; the XA loop timers and the CD
// command queue go on, so the track does not run out while the menu is open
void RoomMusic_FrozenTick(void) {
    if (g_SoundInitialized) {
        func_80133FCC();
        ExecCdSoundCommands();
        func_80131FCC();
        Music_LogLoop();
    }
}
