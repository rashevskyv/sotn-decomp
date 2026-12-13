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
