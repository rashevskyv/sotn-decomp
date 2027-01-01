// SPDX-License-Identifier: AGPL-3.0-or-later
#include <fcntl.h>
#include <unistd.h>
#include "castle_view.h"
#include "fmv_hd.h"
#include "fmv_mdec.h"
#include "pc.h"
#include "../dra/dra.h"
#include "../main/psxsdk/libspu/libspu_internal.h"
#include "../st/sel/sel.h"
#include <SDL3/SDL.h>
#include <psyz/audio.h>
#include <psyz/cd.h>
#include <psyz/system.h>
#include <psyz/video.h>

// The SDK aliases these to its console file API. The temporary CUE uses host files.
#undef open
#undef close

static const char* const movieNames[] = {
    "LOGO15XA.STR",
    "OPN_WS.STR",
    "TYK_WS.STR",
    "END_WS.STR",
};

// the HD pictures of a movie, when the file is there (fmv_hd.h)
static const char* const hdNames[] = {
    "LOGO_HD.mp4",
    "OPN_HD.mp4",
    "TYK_HD.mp4",
    "END_HD.mp4",
};

enum { FMV_FPS = 15 };

typedef struct {
    char trackPath[sizeof(SOTN_DATA_DIR) + 64];
    bool mounted;
    bool cdInputSaved;
    u16 cdMix, cdVolL, cdVolR; // the game's SPU CD input before the movie
} MovieAudio;

extern int g_HdMovies, g_MovieFilter; // ini_keys.c
void SetCdVolume(s8 s_num, s16 arg1, s16 arg2);
int Psyz_AudioIsPaused(void);

// The XA of a movie plays through the SPU CD input. The game fades its music
// out before the new-game movie (CdFadeOut: CD mix off, CD volume 0), so the
// movie had no sound. The movie opens the input at SoundInit's volume, as at
// boot, and gives the game its own CD input back at the end.
static void OpenCdInput(MovieAudio* audio) {
    audio->cdMix = _spu_RXX->rxx.spucnt & 1;
    audio->cdVolL = _spu_RXX->rxx.cd_vol.left;
    audio->cdVolR = _spu_RXX->rxx.cd_vol.right;
    audio->cdInputSaved = true;
    SsSetSerialAttr(SS_SERIAL_A, SS_MIX, SS_SON);
    SetCdVolume(SS_SERIAL_A, 0x78, 0x78);
}

static void StopAudio(MovieAudio* audio) {
    if (audio->cdInputSaved) {
        SsSetSerialAttr(SS_SERIAL_A, SS_MIX, audio->cdMix ? SS_SON : SS_SOFF);
        _spu_RXX->rxx.cd_vol.left = audio->cdVolL;
        _spu_RXX->rxx.cd_vol.right = audio->cdVolR;
    }
    if (audio->mounted) {
        CdControlF(CdlStop, NULL);
        if (Psyz_CdSetDiskPath(g_GameParams.diskPath) < 0) {
            fprintf(stderr, "[fmv] could not restore the game CD\n");
        }
    }
    if (audio->trackPath[0]) {
        remove(audio->trackPath);
    }
}

static FILE* OpenNewFile(const char* path) {
    int flags = O_WRONLY | O_CREAT | O_EXCL;
#ifdef _WIN32
    flags |= O_BINARY;
#endif
    int fd = open(path, flags, 0600);
    if (fd < 0) {
        return NULL;
    }
    FILE* file = fdopen(fd, "wb");
    if (!file) {
        close(fd);
        remove(path);
    }
    return file;
}

static bool PrepareAudio(MovieAudio* audio, FmvStr* str, const char* movie) {
    char cuePath[sizeof(SOTN_DATA_DIR) + 64];
    char trackName[64];
    unsigned long long stamp = SDL_GetPerformanceCounter();
    snprintf(cuePath, sizeof(cuePath), SOTN_DATA_DIR "/.fmv-%llx.cue", stamp);
    FILE* cue = OpenNewFile(cuePath);
    if (!cue) {
        return false;
    }

    bool ok = true;
    if (FmvStr_NeedsXaTrack(str)) {
        snprintf(trackName, sizeof(trackName), ".fmv-%llx.bin", stamp);
        snprintf(audio->trackPath, sizeof(audio->trackPath),
                 SOTN_DATA_DIR "/%s", trackName);
        FILE* track = OpenNewFile(audio->trackPath);
        if (track) {
            ok = FmvStr_WriteXaTrack(str, track);
            ok = fclose(track) == 0 && ok;
        } else {
            audio->trackPath[0] = '\0';
            ok = false;
        }
        movie = trackName;
    }
    ok = fprintf(cue,
                 "FILE \"%s\" BINARY\n"
                 "  TRACK 01 MODE2/2352\n"
                 "    INDEX 01 00:00:00\n",
                 movie) > 0 &&
         ok;
    ok = fclose(cue) == 0 && ok;

    if (ok) {
        // Keep the existing CD XA decoder and SPU mixer. SEL owns the drive
        // while the movie runs, so the normal game cue can be restored at exit.
        CdControlF(CdlStop, NULL);
        audio->mounted = true;
        ok = Psyz_CdSetDiskPath(cuePath) == 0;
    }
    remove(cuePath);
    return ok;
}

static bool StartAudio(void) {
    CdlLOC loc;
    u8 mode = CdlModeRT | CdlModeSF;
    u8 filter[] = {1, 1};
    CdIntToPos(0, &loc);
    return CdControlF(CdlSetmode, &mode) && CdControlF(CdlSetfilter, filter) &&
           CdControlF(CdlDemute, NULL) && CdControlF(CdlReadS, (u8*)&loc);
}

static bool PresentMovie(FmvStr* str, FmvStrFrame* frame, FmvMdec* mdec,
                         const StreamInfo* info, RECT* vram, u_long* saved) {
    MovieAudio audio = {0};
    const bool audioReady =
        PrepareAudio(&audio, str, movieNames[g_CurrentStream]);
    const uint32_t* pixels = FmvMdec_Decode(mdec, frame, info->isRGB24);
    const char* reason = "invalid video frame";
    if (!pixels) {
        StopAudio(&audio);
        fprintf(stderr, "[fmv] %s: %s\n", movieNames[g_CurrentStream], reason);
        return false;
    }

    DISPENV display, previous;
    GetDispEnv(&previous);
    PsyzAspectMode aspect = Psyz_VideoGetAspectMode();
    bool isHd = false;
    if (g_HdMovies && hdNames[g_CurrentStream]) {
        char hdPath[sizeof(SOTN_DATA_DIR) + 20];
        snprintf(hdPath, sizeof(hdPath), SOTN_DATA_DIR "/%s",
                 hdNames[g_CurrentStream]);
        isHd = FmvHd_Open(hdPath);
        if (isHd) {
            CastleView_Hook();
        }
    }
    SetDefDispEnv(&display, vram->x, vram->y, FMV_WIDTH, FMV_HEIGHT);
    display.isrgb24 = info->isRGB24;
    // Native canvas uploads clip to the game framebuffer in 16-bit words.
    // RGB24 needs 480 words for the full 320-pixel picture.
    Psyz_VideoSetResolution(PSYZ_DEFAULT_RESOLUTION);
    Psyz_VideoSetAspectMode(PSYZ_ASPECT_SQUARE);
    // The movie fills the window height in its own 4:3 shape (largest fit,
    // 4.5x at 1080p), not the integer scale of the screen before it (owner,
    // C81). Wide_OnFrame at the end gives the game its scale back; without
    // the wide view (scale = off) the game scale is this one.
    Psyz_VideoSetScale(0);
    LoadImage(vram, (u_long*)pixels);
    DrawSync(0);
    PutDispEnv(&display);
    SetDispMask(1);

    if (!audioReady || !StartAudio()) {
        fprintf(stderr, "[fmv] XA audio unavailable for %s\n",
                movieNames[g_CurrentStream]);
        StopAudio(&audio);
        audio = (MovieAudio){0};
    } else {
        OpenCdInput(&audio);
    }
    Uint64 start = SDL_GetTicksNS();
    Uint64 pausedAt = 0;
    bool resumeAudio = false;
    Uint64 nextLog = SDL_NS_PER_SECOND;
    Uint64 totalWork = 0, maxWork = 0;
    unsigned shown = 1, decoded = 0, dropped = 0;
    double maxDraw = 0;
    bool newFrame = true;
    bool finished = false;
    do {
        // movie_filter: 0 is the game's shader (-1), 1 off, then the built-ins.
        // Each frame: the menu changes it over a movie too
        Psyz_ShaderOverride = g_MovieFilter - 1;
        PortMenu_Draw(NULL);
        PortMenu_Present();
        VSync(0);
        if (newFrame) {
            PsyzVideoStats stats;
            if (Psyz_VideoStats(&stats) == 0 &&
                stats.last_draw_time_us > maxDraw) {
                maxDraw = stats.last_draw_time_us;
            }
            newFrame = false;
        }
        PortMenu_MenuPad(0);
        ReadPads();
        if (Psyz_QuitRequested()) {
            reason = "quit";
            break;
        }
        if (PortMenu_IsOpen()) {
            if (!pausedAt) {
                // The XA stops with the video while the menu is open.
                resumeAudio = !Psyz_AudioIsPaused();
                if (resumeAudio) {
                    Psyz_AudioPause();
                }
                pausedAt = SDL_GetTicksNS();
            }
            continue;
        }
        Uint64 now = SDL_GetTicksNS();
        if (pausedAt) {
            start += now - pausedAt;
            pausedAt = 0;
            if (resumeAudio) {
                Psyz_AudioUnpause();
                resumeAudio = false;
            }
        }
        if (g_pads[0].tapped & (PAD_START | PAD_CROSS)) {
            reason = "skipped";
            break;
        }

        // Absolute deadlines prevent render time and VSync rounding from
        // accumulating as drift. The XA decoder plays 2016 frames per packet.
        Uint64 elapsed = now - start;
        unsigned due = elapsed * FMV_FPS / SDL_NS_PER_SECOND + 1;
        if (due > info->frameCount) {
            reason = "end";
            finished = true;
            break;
        }
        // the STR keeps the sound and the length; with HD pictures its own
        // are not decoded. A broken or too slow HD video gives the screen back
        if (isHd && !FmvHd_Show((double)elapsed / SDL_NS_PER_SECOND)) {
            fprintf(stderr, "[fmv] %s: HD video off, the STR continues\n",
                    movieNames[g_CurrentStream]);
            FmvHd_Close();
            isHd = false;
        }
        if (!isHd && due > shown) {
            while (frame->number < due) {
                unsigned next = frame->number + 1;
                if (FmvStr_Next(str, frame) != FMV_STR_FRAME ||
                    frame->number != next) {
                    reason = "incomplete STR frame";
                    goto done;
                }
            }
            pixels = FmvMdec_Decode(mdec, frame, info->isRGB24);
            if (!pixels) {
                break;
            }
            LoadImage(vram, (u_long*)pixels);
            DrawSync(0);
            Uint64 work = SDL_GetTicksNS() - now;
            if (work > maxWork) {
                maxWork = work;
            }
            totalWork += work;
            decoded++;
            dropped += due - shown - 1;
            shown = due;
            newFrame = true;
        }
        if (elapsed >= nextLog && decoded) {
            fprintf(stderr,
                    "[fmv] %s frame %u/%u, work %.2f ms avg %.2f ms max, "
                    "present %.2f ms max, %u dropped\n",
                    movieNames[g_CurrentStream], shown, info->frameCount,
                    totalWork / (1e6 * decoded), maxWork / 1e6, maxDraw / 1000,
                    dropped);
            nextLog = (elapsed / SDL_NS_PER_SECOND + 1) * SDL_NS_PER_SECOND;
            totalWork = maxWork = 0;
            maxDraw = 0;
            decoded = 0;
        }
    } while (true);

done:
    Psyz_ShaderOverride = -1;
    FmvHd_Close();
    StopAudio(&audio);
    SetDispMask(0);
    ClearImage(vram, 0, 0, 0);
    DrawSync(0);
    VSync(0);

    // Restore the whole VRAM region while the display is still blank.
    LoadImage(vram, saved);
    DrawSync(0);
    Psyz_VideoSetAspectMode(aspect);
    if (previous.disp.w > 0) {
        PutDispEnv(&previous);
        Wide_InvalidateLayout();
        Wide_OnFrame();
        SetDispMask(1);
    }
    fprintf(stderr, "[fmv] %s at frame %u/%u: %s\n",
            movieNames[g_CurrentStream], shown, info->frameCount, reason);
    return finished;
}

bool Fmv_Play(void) {
    const unsigned stream = g_CurrentStream;
    FmvStr str;
    if (!g_IsMoviePlaying || stream >= LEN(movieNames)) {
        g_IsMoviePlaying = 0;
        return false;
    }

    char path[sizeof(SOTN_DATA_DIR) + 20];
    snprintf(path, sizeof(path), SOTN_DATA_DIR "/%s", movieNames[stream]);
    if (!FmvStr_Open(&str, path)) {
        fprintf(stderr, "[fmv] missing or invalid STR: %s\n", path);
        g_IsMoviePlaying = 0;
        return false;
    }

    const StreamInfo* info = g_Streams[stream];
    RECT vram = {0, 0, info->isRGB24 ? FMV_WIDTH * 3 / 2 : FMV_WIDTH,
                 FMV_HEIGHT};
    FmvStrFrame* frame = malloc(sizeof(*frame));
    FmvMdec* mdec = FmvMdec_Open();
    u_long* saved = malloc(vram.w * vram.h * sizeof(uint16_t));
    bool finished = false;
    if (frame && mdec && saved && FmvStr_Next(&str, frame) == FMV_STR_FRAME &&
        frame->number == 1) {
        DrawSync(0);
        StoreImage(&vram, saved);
        DrawSync(0);
        fprintf(stderr, "[fmv] %s: %u frames at %d fps\n", movieNames[stream],
                info->frameCount, FMV_FPS);
        finished = PresentMovie(&str, frame, mdec, info, &vram, saved);
    } else {
        fprintf(stderr, "[fmv] could not start %s\n", path);
    }
    free(saved);
    if (mdec) {
        FmvMdec_Close(mdec);
    }
    free(frame);
    fclose(str.file);
    g_IsMoviePlaying = 0;
    return finished;
}
