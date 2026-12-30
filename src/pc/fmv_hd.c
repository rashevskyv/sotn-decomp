// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fmv_hd.h"

#ifdef SOTN_HD_MOVIES

#include "game.h"
#include <SDL3/SDL_timer.h>
#include <GLES3/gl3.h> // never built for Windows (CMakeLists.txt), so no glad
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libswscale/swscale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// the game keeps one core
enum { HD_THREADS = 3 };

static struct {
    AVFormatContext* file;
    AVCodecContext* codec;
    struct SwsContext* sws;
    AVFrame* frame;
    AVFrame* soft; // a picture of the video engine, copied to memory
    AVPacket* packet;
    uint8_t* rgba;
    int stream, width, height;
    double time; // of the picture in rgba, seconds
    bool dirty, eof;
    Uint64 spent, worst; // ns in FmvHd_Show
    unsigned shown;
    GLuint tex, fbo;
} hd;

void FmvHd_Close(void) {
    if (hd.shown) {
        fprintf(stderr, "[fmv] HD: %u pictures, %.1f ms each, %.1f ms worst\n",
                hd.shown, hd.spent / 1e6 / hd.shown, hd.worst / 1e6);
    }
    if (hd.tex) {
        glDeleteTextures(1, &hd.tex);
        glDeleteFramebuffers(1, &hd.fbo);
    }
    sws_freeContext(hd.sws);
    av_frame_free(&hd.frame);
    av_frame_free(&hd.soft);
    av_packet_free(&hd.packet);
    avcodec_free_context(&hd.codec);
    avformat_close_input(&hd.file);
    free(hd.rgba);
    memset(&hd, 0, sizeof(hd));
}

static bool Start(const char* path) {
    // "file:" or ffmpeg reads "sdmc:/..." as a protocol
    char url[1024];
    const AVCodec* dec = NULL;
    snprintf(url, sizeof(url), "file:%s", path);
    if (avformat_open_input(&hd.file, url, NULL, NULL) < 0 ||
        avformat_find_stream_info(hd.file, NULL) < 0) {
        return false;
    }
    hd.stream =
        av_find_best_stream(hd.file, AVMEDIA_TYPE_VIDEO, -1, -1, &dec, 0);
    if (hd.stream < 0 || !(hd.codec = avcodec_alloc_context3(dec)) ||
        avcodec_parameters_to_context(
            hd.codec, hd.file->streams[hd.stream]->codecpar) < 0) {
        return false;
    }
    // the video engine of the Switch (switch-ffmpeg); without it, threads
    const enum AVHWDeviceType tegra = av_hwdevice_find_type_by_name("nvtegra");
    if (tegra != AV_HWDEVICE_TYPE_NONE &&
        av_hwdevice_ctx_create(
            &hd.codec->hw_device_ctx, tegra, NULL, NULL, 0) >= 0) {
        hd.codec->thread_count = 1;
    } else {
        hd.codec->thread_count = HD_THREADS;
    }
    if (avcodec_open2(hd.codec, dec, NULL) < 0) {
        return false;
    }
    hd.width = hd.codec->width;
    hd.height = hd.codec->height;
    hd.frame = av_frame_alloc();
    hd.soft = av_frame_alloc();
    hd.packet = av_packet_alloc();
    hd.rgba = malloc((size_t)hd.width * hd.height * 4);
    hd.time = -1;
    return hd.width > 0 && hd.height > 0 && hd.frame && hd.soft && hd.packet &&
           hd.rgba;
}

bool FmvHd_Open(const char* path) {
    FILE* file = fopen(path, "rb"); // no HD file is the normal case: no log
    if (!file) {
        return false;
    }
    fclose(file);
    if (Start(path) && FmvHd_Show(0)) {
        fprintf(stderr, "[fmv] %s: %dx%d\n", path, hd.width, hd.height);
        return true;
    }
    fprintf(stderr, "[fmv] cannot play %s\n", path);
    FmvHd_Close();
    return false;
}

// the next picture into hd.frame; false: the end, or an error
static bool Decode(void) {
    for (;;) {
        int got = avcodec_receive_frame(hd.codec, hd.frame);
        if (got == 0) {
            return true;
        }
        if (got != AVERROR(EAGAIN)) {
            return false;
        }
        if (av_read_frame(hd.file, hd.packet) < 0) {
            avcodec_send_packet(hd.codec, NULL); // drain the threads
            continue;
        }
        if (hd.packet->stream_index == hd.stream) {
            avcodec_send_packet(hd.codec, hd.packet);
        }
        av_packet_unref(hd.packet);
    }
}

bool FmvHd_Show(double seconds) {
    const AVRational base = hd.file->streams[hd.stream]->time_base;
    const AVRational rate = hd.file->streams[hd.stream]->avg_frame_rate;
    const double step = rate.num && rate.den ? av_q2d(av_inv_q(rate)) : 1.0 / 24;
    bool fresh = false;
    const Uint64 begin = SDL_GetTicksNS();
    while (!hd.eof && (hd.time < 0 || hd.time + step <= seconds)) {
        if (!Decode()) {
            hd.eof = true; // hold the last picture to the end of the STR
            break;
        }
        const double t = hd.frame->best_effort_timestamp * av_q2d(base);
        hd.time = t > 0 ? t : 0;
        fresh = true;
        // the frame must stay: the next Decode() frees it
    }
    if (!fresh) {
        return hd.time >= 0;
    }
    const AVFrame* pic = hd.frame;
    if (pic->hw_frames_ctx) {
        av_frame_unref(hd.soft);
        if (av_hwframe_transfer_data(hd.soft, pic, 0) < 0) {
            return false;
        }
        pic = hd.soft;
    }
    if (hd.frame->width != hd.width || hd.frame->height != hd.height) {
        return false;
    }
    hd.sws = sws_getCachedContext(
        hd.sws, hd.width, hd.height, pic->format, hd.width, hd.height,
        AV_PIX_FMT_RGBA, SWS_FAST_BILINEAR, NULL, NULL, NULL);
    if (!hd.sws) {
        return false;
    }
    uint8_t* out[] = {hd.rgba};
    const int stride[] = {hd.width * 4};
    sws_scale(hd.sws, (const uint8_t* const*)pic->data, pic->linesize, 0,
              hd.height, out, stride);
    const Uint64 took = SDL_GetTicksNS() - begin;
    hd.spent += took;
    hd.worst = took > hd.worst ? took : hd.worst;
    hd.shown++;
    hd.dirty = true;
    return true;
}

bool FmvHd_Active(void) { return hd.rgba && hd.time >= 0; }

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
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, hd.width, hd.height, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, hd.fbo);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, hd.tex, 0);
    }
    glBindTexture(GL_TEXTURE_2D, hd.tex);
    if (hd.dirty) {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, hd.width, hd.height, GL_RGBA,
                        GL_UNSIGNED_BYTE, hd.rgba);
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
    glBindFramebuffer(GL_READ_FRAMEBUFFER, hd.fbo);
    // row 0 of the picture is its top: the destination goes downwards
    glBlitFramebuffer(cut, 0, hd.width - cut, hd.height, x, y + h, x + w, y,
                      GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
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
