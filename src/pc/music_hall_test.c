// SPDX-License-Identifier: AGPL-3.0-or-later
// Run from the CMake data root's parent with SDL_AUDIODRIVER=dummy.
// Modes: saturn, ps1 <sotn-xa.cue>, legacy, enhanced, quality <seconds>.
#undef NDEBUG
#include "music_hall.h"
#include "saturn_music.h"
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
    [SATURN_MUSIC_END - 0x300 - 1] = {0},
};

int g_MusicFiles;
#ifdef USE_SATURN_MARIA
s32 g_PlayableCharacter;
Entity g_Entities[TOTAL_ENTITY_COUNT];
#endif
s16 g_PlayingXaBgmId;
u8 g_SeqPlayingId;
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

// dra/sound.c: the XA timers
bool CdSound_XaProgress(int id, int* pos, int* loopStart, int* len) {
    (void)id;
    *pos = 60, *loopStart = 120, *len = 600;
    return g_PlayingXaBgmId != 0;
}
void PerfLog_Music(double ms) { (void)ms; } // perf_log.c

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

static bool DecodeSomeAudio(void) {
    short samples[2048];
    for (int i = 0; i < 120; i++) {
        size_t frames = Psyz_CdPullSamples(samples, SDL_arraysize(samples) / 2);
        for (size_t j = 0; j < frames * 2; j++) {
            if (samples[j]) {
                return true;
            }
        }
        SDL_Delay(10);
    }
    return false;
}

static void CheckStageMusic(void) {
    const struct {
        s16 id;
        const char* title;
    } routes[] = {
        {SATURN_GARDEN_MUSIC, "Vampire Killer rmx 1"},
        {SATURN_REVERSE_PRISON_MUSIC, "Vampire Killer rmx 2"},
        {SATURN_MARIA_MUSIC, "Vampire Killer rmx 2"},
        {SATURN_REVERSE_GARDEN_MUSIC, "Beginning remix 1"},
        {SATURN_BOSS_MUSIC, "Bloody Tears remix 2"},
        {SATURN_RICHTER_MUSIC, "Bloody Tears remix 1"},
        {SATURN_LIBRARIAN_MUSIC, "Master Librarian"},
        {SATURN_PRISON_A_MUSIC, "Chaconne c-moll A"},
        {SATURN_PRISON_B_MUSIC, "Chaconne c-moll B"},
    };
    u_char mode = CdlModeRT | CdlModeSF;
    CdControl(CdlSetmode, &mode, NULL);
    CdDeMute();

    { // the music overlay: no file, the XA plays, the Music Hall's title
        char line[64];
        const int files = g_MusicFiles;
        g_MusicFiles = 0;
        const s16 xa = g_PlayingXaBgmId;
        g_PlayingXaBgmId = 0;
        assert(!MusicHall_OverlayText(line, sizeof(line)));
        assert(Music_Start(MU_PRAYER, 1) == 0);
        assert(!MusicHall_OverlayText(line, sizeof(line))); // silence
        g_PlayingXaBgmId = MU_PRAYER - 0x300;
        assert(MusicHall_OverlayText(line, sizeof(line)));
        assert(!strcmp(line, "332 [PS1] Prayer"));
        g_PlayingXaBgmId = 0;
        g_SeqPlayingId = MU_SEQ_LIBRARIAN & 0xFF;
        assert(MusicHall_OverlayText(line, sizeof(line)));
        assert(!strcmp(line, "202 [SEQ] Master Librarian"));
        g_SeqPlayingId = 0;
        g_PlayingXaBgmId = xa;
        g_MusicFiles = files;
    }
    for (size_t i = 0; i < SDL_arraysize(routes); i++) {
        s16 track = routes[i].id;
        assert(Music_SelectSaturn(track, MU_PRAYER));
        assert(Music_Start(track, 1) > 0);
        CdControl(CdlReadN, NULL, NULL);
        assert(DecodeSomeAudio());
        s32 id;
        assert(!strcmp(Music_NowFile(&id), routes[i].title) && id == track);
        char line[64], want[64]; // the music overlay
        const char *source, *title;
        assert(Music_Now(&source, &title) == track);
        snprintf(want, sizeof(want), "%03X [%s] %s", track, source,
                 routes[i].title);
        assert(MusicHall_OverlayText(line, sizeof(line)));
        assert(!strcmp(line, want) && strcmp(source, "PS1"));
        CdStop();
        printf("Gameplay audio %03X: %s\n", track, routes[i].title);
    }
    Music_SaturnStageEntry(true, false, false);
    assert(Music_PrisonTrack() == SATURN_PRISON_A_MUSIC);
    Music_SaturnStageEntry(true, false, false);
    assert(Music_PrisonTrack() == SATURN_PRISON_A_MUSIC);
    Music_SaturnStageEntry(false, true, true);
    assert(Music_LibraryCardArrival());
    Music_SaturnStageEntry(false, true, false);
    assert(Music_LibraryCardArrival());
    Music_SaturnStageEntry(true, false, false);
    assert(!Music_LibraryCardArrival());
    assert(Music_PrisonTrack() == SATURN_PRISON_B_MUSIC);
}

static void WaitForPlayback(int number) {
    for (int i = 0; i < 200 && MusicHall_Elapsed() < 0.12; i++) {
        Tick();
    }
    assert(MusicHall_Current() == number);
    assert(MusicHall_Elapsed() >= 0.12);
    assert(DecodeSomeAudio());
    printf(
        "Played %02d (%.3f s, decoded audio)\n", number, MusicHall_Elapsed());
}

static void FinishFile(void) {
    short samples[4096];
    double previous = MusicHall_Elapsed();
    for (int i = 0; i < 2500; i++) {
        Psyz_CdPullSamples(samples, SDL_arraysize(samples) / 2);
        MusicHall_Update();
        double position = MusicHall_Elapsed();
        if (!MusicHall_Current() || position < previous) {
            return;
        }
        previous = position;
        SDL_Delay(1); // give the Vorbis decoder time to publish PCM
    }
    assert(!"end of the music file was not observed");
}

int main(int argc, char** argv) {
    assert(argc >= 2);
    bool saturn = !strcmp(argv[1], "saturn");
    bool ps1 = !strcmp(argv[1], "ps1");
    bool legacy = !strcmp(argv[1], "legacy");
    bool enhanced = !strcmp(argv[1], "enhanced");
    bool quality = !strcmp(argv[1], "quality");
    assert(((saturn || enhanced || legacy) && argc == 2) ||
           ((ps1 || quality) && argc == 3));
    assert(SDL_setenv_unsafe("SDL_AUDIODRIVER", "dummy", 1) == 0);
    assert(CdInit());
    if (ps1) {
        assert(Psyz_CdSetDiskPath(argv[2]) == 0);
        MusicHall_SetPs1Available(true);
    }
    assert(Psyz_AudioInit() == 0);
    g_MusicFiles = enhanced || quality;

    if (quality) {
        assert(MusicHall_Play(34));
        double delta = MusicHall_Length(34) - SDL_atof(argv[2]);
        assert(delta > -0.05 && delta < 0.05);
        WaitForPlayback(34);
        MusicHall_Stop();
        Psyz_AudioDestroy();
        SDL_Quit();
        return 0;
    }

    int count = MusicHall_TrackCount();
    assert(count == 45);
    assert(!MusicHall_GetTrack(0) && !MusicHall_GetTrack(count + 1));
    assert(!MusicHall_Play(count + 1));
    for (int number = 1; number <= count; number++) {
        const MusicHallTrack* track = MusicHall_GetTrack(number);
        MusicHallSource source = MusicHall_GetSource(number);
        MusicHallSource want = MUSIC_HALL_UNAVAILABLE;
        if ((saturn || enhanced) && !track->ps1Id) {
            want = MUSIC_HALL_SATURN;
        } else if ((ps1 && track->ps1Id) || (enhanced && number == 1)) {
            want = MUSIC_HALL_PS1;
        } else if (legacy && (number == 34 || number == 37 || number == 41)) {
            want = MUSIC_HALL_SATURN;
        }
        assert(track->number == number && *track->english && *track->japanese);
        assert(source == want);
        assert((MusicHall_Length(number) > 0) ==
               (source != MUSIC_HALL_UNAVAILABLE));
        printf("%02d  %s / %s  %.1f s\n", number, track->japanese,
               track->english, MusicHall_Length(number));
    }

    int first = ps1 || enhanced ? 1 : 34;
    g_PlayingXaBgmId = MU_PRAYER - 0x300;
    g_CdVolume = 75;
    MusicHall_StopTrack();
    MusicHall_Stop(); // leaving without playing leaves the title music alone
    assert(!titleCommand);
    assert(MusicHall_Play(first));
    MusicHall_Update();
    assert(titleCommand == SET_UNK_10);
    MusicHall_StopTrack(); // while the save is still queued
    assert(titleCommand == SET_UNK_10);
    assert(MusicHall_Play(first));
    WaitForPlayback(first);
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

    if (saturn || ps1) {
        assert(MusicHall_Previous());
        WaitForPlayback(ps1 ? 43 : 45);
        assert(MusicHall_Next());
        WaitForPlayback(first);
        assert(MusicHall_Play(ps1 ? 5 : 36));
        WaitForPlayback(ps1 ? 5 : 36);
    }
    if (legacy) {
        assert(MusicHall_Play(37));
        WaitForPlayback(37);
        assert(MusicHall_Play(41));
        WaitForPlayback(41);
    }
    if (saturn) {
        for (int track = 34; track <= count; track++) {
            const MusicHallTrack* entry = MusicHall_GetTrack(track);
            if (entry->ps1Id) {
                continue;
            }
            if (track >= 44) {
                assert(entry->ukrainian && entry->spanish);
            }
            assert(MusicHall_Play(track));
            WaitForPlayback(track);
        }
    }
    if (enhanced) {
        assert(MusicHall_Length(1) != MusicHall_GetTrack(1)->saturnSeconds);
        assert(MusicHall_Play(34));
        WaitForPlayback(34);
        assert(MusicHall_Length(34) == 2.0); // the short HD FLAC test fixture
        g_MusicFiles = 0;
        assert(MusicHall_Play(34));
        assert(MusicHall_Length(34) == MusicHall_GetTrack(34)->saturnSeconds);
        WaitForPlayback(34);
    }
    MusicHall_Pause(true);
    MusicHall_StopTrack();
    Tick();
    assert(!MusicHall_Current() && MusicHall_Elapsed() == 0);
    assert(saves == 1 && restores == 0 && !g_PlayingXaBgmId);
    assert(MusicHall_Play(first));
    WaitForPlayback(first);
    MusicHall_StopTrack();
    MusicHall_Stop();
    Tick();
    assert(saves == 1 && restores == 1);
    assert(g_PlayingXaBgmId == MU_PRAYER - 0x300 && g_CdVolume == 75);
    assert(!MusicHall_Current() && MusicHall_Elapsed() == 0);

    if (saturn || enhanced) {
        g_MusicFiles = enhanced;
        assert(MusicHall_Play(34));
        WaitForPlayback(34);
        MusicHall_SetRepeat(true);
        FinishFile();
        assert(MusicHall_Current() == 34 && MusicHall_Elapsed() < 1);
        MusicHall_SetRepeat(false);
        FinishFile();
        assert(!MusicHall_Current() && MusicHall_Elapsed() == 0);
        Tick();
        assert(saves == 2 && restores == 1 && !g_PlayingXaBgmId);
        assert(MusicHall_Play(34));
        WaitForPlayback(34);
        MusicHall_Stop();
        Tick();
        assert(saves == 2 && restores == 2);
        puts("Repeat, natural finish and title restore on exit passed");
    }
    if (saturn) {
        CheckStageMusic();
    }
    MusicHall_SetPs1Available(false);
    if (ps1) {
        assert(!Music_SelectSaturn(SATURN_RICHTER_MUSIC, MU_DRACULAS_CASTLE));
        assert(!MusicHall_Next() && !MusicHall_Previous());
    }
    void Music_Shutdown(void);
    Music_Shutdown();
    Psyz_CdSetDiskPath(NULL);
    Psyz_AudioDestroy();
    SDL_Quit();
    return 0;
}
