// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fmv_hd.h"

#ifdef SOTN_HD_MOVIES

#include "game.h"
#include <SDL3/SDL_timer.h>
#include <psyz/video.h>
#ifdef _WIN32
#include <glad/glad.h>
// Media Foundation gives BGRX: a texture without alpha keeps the blit opaque
#define HD_TEXTURE GL_RGB8
#define HD_PIXELS GL_BGRA
#else
#include <GLES3/gl3.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libswscale/swscale.h>
#define HD_TEXTURE GL_RGBA8
#define HD_PIXELS GL_RGBA
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32 // on Windows the decoder is fmv_hd_mf.c

// the game keeps one core
enum { HD_THREADS = 3 };

static struct {
    AVFormatContext* file;
    AVCodecContext* codec;
    struct SwsContext* sws;
    AVFrame* frame; // the last picture
    AVFrame* next;
    AVFrame* soft; // a picture of the video engine, copied to memory
    AVPacket* packet;
    int stream, width, height;
} ff;

void FmvHdDec_Close(void) {
    sws_freeContext(ff.sws);
    av_frame_free(&ff.frame);
    av_frame_free(&ff.next);
    av_frame_free(&ff.soft);
    av_packet_free(&ff.packet);
    avcodec_free_context(&ff.codec);
    avformat_close_input(&ff.file);
    memset(&ff, 0, sizeof(ff));
}

bool FmvHdDec_Open(const char* path, int* width, int* height, double* step) {
    // "file:" or ffmpeg reads "sdmc:/..." as a protocol
    char url[1024];
    const AVCodec* dec = NULL;
    snprintf(url, sizeof(url), "file:%s", path);
    if (avformat_open_input(&ff.file, url, NULL, NULL) < 0 ||
        avformat_find_stream_info(ff.file, NULL) < 0) {
        return false;
    }
    ff.stream =
        av_find_best_stream(ff.file, AVMEDIA_TYPE_VIDEO, -1, -1, &dec, 0);
    if (ff.stream < 0 || !(ff.codec = avcodec_alloc_context3(dec)) ||
        avcodec_parameters_to_context(
            ff.codec, ff.file->streams[ff.stream]->codecpar) < 0) {
        return false;
    }
    ff.codec->thread_count = HD_THREADS;
#ifndef __SWITCH2__ // nvtegra drives the Tegra X1 only: do not touch another
    // the video engine of the Switch (switch-ffmpeg); without it, threads
    const enum AVHWDeviceType tegra = av_hwdevice_find_type_by_name("nvtegra");
    if (tegra != AV_HWDEVICE_TYPE_NONE &&
        av_hwdevice_ctx_create(
            &ff.codec->hw_device_ctx, tegra, NULL, NULL, 0) >= 0) {
        ff.codec->thread_count = 1;
    }
#endif
    if (avcodec_open2(ff.codec, dec, NULL) < 0) {
        return false;
    }
    const AVRational rate = ff.file->streams[ff.stream]->avg_frame_rate;
    *step = rate.num && rate.den ? av_q2d(av_inv_q(rate)) : 1.0 / 24;
    *width = ff.width = ff.codec->width;
    *height = ff.height = ff.codec->height;
    ff.frame = av_frame_alloc();
    ff.next = av_frame_alloc();
    ff.soft = av_frame_alloc();
    ff.packet = av_packet_alloc();
    return ff.frame && ff.next && ff.soft && ff.packet;
}

int FmvHdDec_Next(double* seconds) {
    for (;;) {
        int got = avcodec_receive_frame(ff.codec, ff.next);
        if (got == 0) {
            // a failed receive empties its frame: keep the picture apart
            av_frame_unref(ff.frame);
            av_frame_move_ref(ff.frame, ff.next);
            *seconds = ff.frame->best_effort_timestamp *
                       av_q2d(ff.file->streams[ff.stream]->time_base);
            return 1;
        }
        if (got != AVERROR(EAGAIN)) {
            return got == AVERROR_EOF ? 0 : -1;
        }
        got = av_read_frame(ff.file, ff.packet);
        if (got == AVERROR_EOF) {
            avcodec_send_packet(ff.codec, NULL); // drain the threads
            continue;
        }
        if (got < 0) {
            return -1;
        }
        if (ff.packet->stream_index == ff.stream) {
            avcodec_send_packet(ff.codec, ff.packet);
        }
        av_packet_unref(ff.packet);
    }
}

bool FmvHdDec_Read(uint8_t* pixels) {
    const AVFrame* pic = ff.frame;
    if (pic->width != ff.width || pic->height != ff.height) {
        return false;
    }
    if (pic->hw_frames_ctx) {
        av_frame_unref(ff.soft);
        if (av_hwframe_transfer_data(ff.soft, pic, 0) < 0) {
            return false;
        }
        pic = ff.soft;
    }
    ff.sws = sws_getCachedContext(
        ff.sws, ff.width, ff.height, pic->format, ff.width, ff.height,
        AV_PIX_FMT_RGBA, SWS_FAST_BILINEAR, NULL, NULL, NULL);
    if (!ff.sws) {
        return false;
    }
    uint8_t* out[] = {pixels};
    const int stride[] = {ff.width * 4};
    sws_scale(ff.sws, (const uint8_t* const*)pic->data, pic->linesize, 0,
              ff.height, out, stride);
    return true;
}

#endif

// one call decodes for about this long: the movie loop must reach its pad,
// present and quit again
#define HD_BUDGET_NS (60 * SDL_NS_PER_MS)
// seconds behind the sound: over this and not gaining, the decoder is too slow
#define HD_LATE 0.5

static struct {
    uint8_t* pixels;
    int width, height;
    double late;       // behind the sound after the last FmvHd_Show, seconds
    double time, step; // of the picture in pixels, and between two, seconds
    bool dirty, eof;
    Uint64 spent, worst; // ns in FmvHd_Show
    unsigned shown;
    GLuint tex, fbo, low; // low: the mip level that the screen shader reads
    int lod;
} hd;

// a filtered movie has the lines of the game, which set the scan lines
enum { FILTER_LINES = 240 };

void FmvHd_Close(void) {
    if (hd.shown) {
        fprintf(stderr, "[fmv] HD: %u pictures, %.1f ms each, %.1f ms worst\n",
                hd.shown, hd.spent / 1e6 / hd.shown, hd.worst / 1e6);
    }
    if (hd.tex) {
        glDeleteTextures(1, &hd.tex);
        glDeleteFramebuffers(1, &hd.fbo);
        glDeleteFramebuffers(1, &hd.low);
    }
    FmvHdDec_Close();
    free(hd.pixels);
    memset(&hd, 0, sizeof(hd));
}

bool FmvHd_Open(const char* path) {
    FILE* file = fopen(path, "rb"); // no HD file is the normal case: no log
    if (!file) {
        return false;
    }
    fclose(file);
    if (FmvHdDec_Open(path, &hd.width, &hd.height, &hd.step) && hd.width > 0 &&
        hd.height > 0 &&
        (hd.pixels = malloc((size_t)hd.width * hd.height * 4))) {
        hd.time = -1;
        if (FmvHd_Show(0)) {
            fprintf(stderr, "[fmv] %s: %dx%d\n", path, hd.width, hd.height);
            return true;
        }
    }
    fprintf(stderr, "[fmv] cannot play %s\n", path);
    FmvHd_Close();
    return false;
}

bool FmvHd_Show(double seconds) {
    bool fresh = false;
    const Uint64 begin = SDL_GetTicksNS();
    while (!hd.eof && (hd.time < 0 || hd.time + hd.step <= seconds)) {
        double t;
        const int got = FmvHdDec_Next(&t);
        if (got < 0) {
            return false;
        }
        if (!got) {
            hd.eof = true; // hold the last picture to the end of the STR
            break;
        }
        hd.time = t > 0 ? t : 0;
        fresh = true;
        if (SDL_GetTicksNS() - begin >= HD_BUDGET_NS) {
            break; // the rest of the backlog is for the next calls
        }
    }
    // Two calls in a row: after one long stall (a window drag, the HOME
    // button) a fast decoder is far behind too, but it gains and stays.
    const double late = hd.eof ? 0 : seconds - hd.time;
    if (hd.late > HD_LATE && late >= hd.late) {
        fprintf(stderr, "[fmv] HD: too slow, %.1f s behind\n", late);
        return false;
    }
    hd.late = late;
    if (!fresh) {
        return hd.time >= 0;
    }
    if (!FmvHdDec_Read(hd.pixels)) {
        return false;
    }
    const Uint64 took = SDL_GetTicksNS() - begin;
    hd.spent += took;
    hd.worst = took > hd.worst ? took : hd.worst;
    hd.shown++;
    hd.dirty = true;
    return true;
}

bool FmvHd_Active(void) { return hd.pixels && hd.time >= 0; }

bool FmvHd_Draw(int winW, int winH) {
    if (!FmvHd_Active() || winW <= 0 || winH <= 0) {
        return false;
    }
    GLint readFbo, tex, unit;
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
    if (!hd.tex) {
        glGenTextures(1, &hd.tex);
        glGenFramebuffers(1, &hd.fbo);
        glBindTexture(GL_TEXTURE_2D, hd.tex);
        glTexImage2D(GL_TEXTURE_2D, 0, HD_TEXTURE, hd.width, hd.height, 0,
                     HD_PIXELS, GL_UNSIGNED_BYTE, NULL);
        glGenerateMipmap(GL_TEXTURE_2D); // a level exists before it is attached
        glBindFramebuffer(GL_READ_FRAMEBUFFER, hd.fbo);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, hd.tex, 0);
        // one linear blit from the full picture to FILTER_LINES would shimmer:
        // the screen shader reads the smallest level that still has them
        while (hd.height >> (hd.lod + 1) >= FILTER_LINES) {
            hd.lod++;
        }
        glGenFramebuffers(1, &hd.low);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, hd.low);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, hd.tex, hd.lod);
    }
    glBindTexture(GL_TEXTURE_2D, hd.tex);
    if (hd.dirty) {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, hd.width, hd.height, HD_PIXELS,
                        GL_UNSIGNED_BYTE, hd.pixels);
        glGenerateMipmap(GL_TEXTURE_2D);
        hd.dirty = false;
    }
    // The screen shape: the window, at most that of the movie, or 4:3 when set.
    // A narrower screen than the movie cuts its sides, never squashes it.
    const double movie = (double)hd.width / hd.height;
    double shape = (double)winW / winH;
    shape = g_Aspect == ASPECT_4_3 ? 4.0 / 3 : shape > movie ? movie : shape;
    int w = winW, h = (int)(winW / shape + .5);
    if (h > winH) {
        h = winH;
        w = (int)(winH * shape + .5);
    }
    int cut = (int)((hd.width - hd.height * shape) / 2 + .5);
    cut = cut > 0 ? cut : 0;
    const int x = (winW - w) / 2, y = (winH - h) / 2;
    glDisable(GL_SCISSOR_TEST);
    const int left = cut >> hd.lod;
    if (!Psyz_ShaderPicture(hd.low, left, 0, (hd.width >> hd.lod) - 2 * left,
                            hd.height >> hd.lod,
                            (int)(FILTER_LINES * shape + .5), FILTER_LINES, x,
                            y, w, h)) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, hd.fbo);
        // row 0 of the picture is its top: the destination goes downwards
        glBlitFramebuffer(cut, 0, hd.width - cut, hd.height, x, y + h, x + w,
                          y, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
    glActiveTexture(GL_TEXTURE0); // a preset may leave another unit active
    glBindTexture(GL_TEXTURE_2D, tex);
    glActiveTexture(unit);
    if (scissor) {
        glEnable(GL_SCISSOR_TEST);
    }
    return true;
}

#else

bool FmvHd_Open(const char* path) {
    (void)path;
    return false;
}
bool FmvHd_Show(double seconds) {
    (void)seconds;
    return false;
}
void FmvHd_Close(void) {}
bool FmvHd_Active(void) { return false; }
bool FmvHd_Draw(int winW, int winH) {
    (void)winW;
    (void)winH;
    return false;
}

#endif
