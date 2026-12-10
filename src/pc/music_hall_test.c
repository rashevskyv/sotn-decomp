// SPDX-License-Identifier: AGPL-3.0-or-later
// Run from the CMake data root's parent with SDL_AUDIODRIVER=dummy.
// Run as music_hall_test saturn or music_hall_test ps1 <sotn-xa.cue>.
#undef NDEBUG
#include "music_hall.h"
#include "game.h"
#include "sfx.h"
#include <SDL3/SDL.h>
#include <assert.h>
#include <psyz/audio.h>
#include <psyz/cd.h>
#include <stdio.h>
#include <string.h>

XaMusicConfig g_XaMusicConfigs[] = {
#include "gen/us/xa_music_config.h"
};

s16 g_PlayingXaBgmId;
s32 g_CurCdPos;
s16 g_CdVolume;
u8 g_MuteCd;
static u16 titleCommand;
static int saves, restores;

void PlaySfx(s16 id) {
    assert(id == SET_UNK_10 || id == SET_XA_PLAYBACK);
    titleCommand = id;
}
bool CdSoundCommandQueueEmpty(void) { return titleCommand == 0; }
bool func_80133950(void) { return titleCommand == 0; }
void SetCdVolume(s8 serial, s16 left, s16 right) {
    SsSetSerialVol(serial, left * 120, right * 120);
}
void MakeCdLoc(u32 address, CdlLOC* location) {
    location->minute = itob(address / (75 * 60));
    location->second = itob(address / 75 % 60);
    location->sector = itob(address % 75);
}

static void Tick(void) {
    if (titleCommand == SET_UNK_10) {
        g_PlayingXaBgmId = 0;
        saves++;
    } else if (titleCommand == SET_XA_PLAYBACK) {
        g_PlayingXaBgmId = MU_PRAYER - 0x300;
        restores++;
    }
    titleCommand = 0;
    MusicHall_Update();
    SDL_Delay(10);
}

static void WaitForPlayback(int number) {
    for (int i = 0; i < 200 && MusicHall_Elapsed() < 0.12; i++) {
        Tick();
    }
    assert(MusicHall_Current() == number);
    assert(MusicHall_Elapsed() >= 0.12);
    short samples[2048];
    bool heard = false;
    for (int i = 0; i < 100 && !heard; i++) {
        Tick();
        size_t frames = Psyz_CdPullSamples(samples, SDL_arraysize(samples) / 2);
        for (size_t j = 0; j < frames * 2; j++) {
            heard |= samples[j] != 0;
        }
    }
    assert(heard);
    printf(
        "Played %02d (%.3f s, decoded audio)\n", number, MusicHall_Elapsed());
}

static void FinishWav(void) {
    short samples[4096];
    const int chunk = SDL_arraysize(samples) / 2;
    int frames = (MusicHall_Length(MusicHall_Current()) + 1) * 44100;
    for (; frames > 0; frames -= chunk) {
        Psyz_CdPullSamples(samples, chunk);
    }
    Tick();
}

int main(int argc, char** argv) {
    assert(argc >= 2);
    bool saturn = !strcmp(argv[1], "saturn");
    assert((saturn && argc == 2) || (!strcmp(argv[1], "ps1") && argc == 3));
    assert(SDL_setenv_unsafe("SDL_AUDIODRIVER", "dummy", 1) == 0);
    assert(CdInit());
    if (!saturn) {
        assert(Psyz_CdSetDiskPath(argv[2]) == 0);
        MusicHall_SetPs1Available(true);
    }
    assert(Psyz_AudioInit() == 0);

    int count = MusicHall_TrackCount();
    assert(count == 43);
    assert(!MusicHall_GetTrack(0) && !MusicHall_GetTrack(count + 1));
    assert(MusicHall_GetSource(0) == MUSIC_HALL_UNAVAILABLE);
    assert(!MusicHall_Play(count + 1));
    for (int number = 1; number <= count; number++) {
        const MusicHallTrack* track = MusicHall_GetTrack(number);
        MusicHallSource source = MusicHall_GetSource(number);
        MusicHallSource want = saturn         ? MUSIC_HALL_SATURN
                               : track->ps1Id ? MUSIC_HALL_PS1
                                              : MUSIC_HALL_UNAVAILABLE;
        assert(track->number == number && *track->english && *track->japanese);
        assert(source == want);
        assert((MusicHall_Length(number) > 0) ==
               (source != MUSIC_HALL_UNAVAILABLE));
        printf("%02d  %s / %s  %.1f s\n", number, track->japanese,
               track->english, MusicHall_Length(number));
    }

    g_PlayingXaBgmId = MU_PRAYER - 0x300;
    g_CdVolume = 75;
    assert(MusicHall_Play(1));
    WaitForPlayback(1);
    MusicHall_Pause(true);
    double paused = MusicHall_Elapsed();
    for (int i = 0; i < 12; i++) {
        Tick();
    }
    assert(MusicHall_Elapsed() == paused);
    MusicHall_Pause(false);
    for (int i = 0; i < 25 && MusicHall_Elapsed() <= paused; i++) {
        Tick();
    }
    assert(MusicHall_Elapsed() > paused);
    assert(MusicHall_Previous());
    WaitForPlayback(43);
    assert(MusicHall_Next());
    WaitForPlayback(1);
    assert(MusicHall_Play(saturn ? 34 : 5));
    WaitForPlayback(saturn ? 34 : 5);
    MusicHall_Stop();
    Tick();
    assert(saves == 1 && restores == 1);
    assert(g_PlayingXaBgmId == MU_PRAYER - 0x300 && g_CdVolume == 75);
    assert(!MusicHall_Current() && MusicHall_Elapsed() == 0);

    MusicHall_SetPs1Available(false);
    assert(MusicHall_GetSource(1) ==
           (saturn ? MUSIC_HALL_SATURN : MUSIC_HALL_UNAVAILABLE));
    if (saturn) {
        assert(MusicHall_Play(14));
        WaitForPlayback(14);
        MusicHall_SetRepeat(true);
        FinishWav();
        assert(MusicHall_Current() == 14 && MusicHall_Elapsed() < 1);
        MusicHall_SetRepeat(false);
        FinishWav();
        assert(!MusicHall_Current() && MusicHall_Elapsed() == 0);
        Tick();
        assert(saves == 2 && restores == 2);
        puts("Repeat and automatic title restore passed");
    } else {
        assert(!MusicHall_Next() && !MusicHall_Previous());
    }
    Psyz_CdSetDiskPath(NULL);
    Psyz_AudioDestroy();
    SDL_Quit();
    return 0;
}
