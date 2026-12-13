// SPDX-License-Identifier: AGPL-3.0-or-later
// C224: in save rooms and in pause the music goes on, muffled, with a room
// reverb (psyz/cdroom.h). In a save room it comes from the save point side.
#include "room_music.h"
#include "dra.h"
#include "dra_bss.h"
#include "sfx.h"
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

void RoomMusic_KeepStageMusic(void) {
    s32 id = currentMusicId;
    if (stopMusicFlag || id <= 0x300) {
        id = g_StageMusicId ? g_StageMusicId : g_StagesLba[g_StageId].musicId;
    }
    if (g_PlayingXaBgmId != id - 0x300) {
        currentMusicId = id;
        PlaySfx(id);
    }
    stopMusicFlag = false;
}

void RoomMusic_Update(void) {
    bool play = g_GameState == Game_Play;
    bool pause = play && (PortMenu_IsOpen() ||
                          g_GameEngineStep == Engine_Menu ||
                          g_GameEngineStep == Engine_0x70);
    bool save = play && RoomMusic_InSaveRoom();
    HoldVoice(play && g_GameEngineStep == Engine_0x70 &&
              RoomMusic_VoiceHeld());
    Psyz_SpuSetCdRoom(
        save || pause,
        save && !pause
            ? RoomMusic_Pan(PLAYER.posX.i.hi, g_Settings.isSoundMono)
            : 0);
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
