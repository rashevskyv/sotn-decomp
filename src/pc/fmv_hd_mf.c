// SPDX-License-Identifier: AGPL-3.0-or-later
// The decoder of the HD movies on Windows (fmv_hd.h): Media Foundation is part
// of Windows, so no ffmpeg. Its DLLs are loaded when a movie opens: a Windows N
// without them still starts, and plays the STR movies.
#ifdef _WIN32

#define COBJMACROS
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <SDL3/SDL_loadso.h>
#include <string.h>
#include "fmv_hd.h"

#define VIDEO ((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM)

static __typeof__(&MFStartup) pStartup;
static __typeof__(&MFShutdown) pShutdown;
static __typeof__(&MFCreateMediaType) pCreateMediaType;
static __typeof__(&MFCreateSourceReaderFromURL) pCreateReader;

static struct {
    IMFSourceReader* reader;
    IMFSample* sample; // the last picture
    int width, height;
    int rows;       // of the luma plane in a buffer: 1088 for 1080
    LONG stride;    // of a row in a buffer without its own
    LONGLONG first; // the time of the first picture, 100 ns
    bool com, started;
} mf;

static bool Load(void) {
    static SDL_SharedObject *plat, *readwrite;
    if (!plat) {
        plat = SDL_LoadObject("mfplat.dll");
    }
    if (!readwrite) {
        readwrite = SDL_LoadObject("mfreadwrite.dll");
    }
    if (!plat || !readwrite) {
        return false;
    }
    pStartup = (__typeof__(pStartup))SDL_LoadFunction(plat, "MFStartup");
    pShutdown = (__typeof__(pShutdown))SDL_LoadFunction(plat, "MFShutdown");
    pCreateMediaType = (__typeof__(pCreateMediaType))SDL_LoadFunction(
        plat, "MFCreateMediaType");
    pCreateReader = (__typeof__(pCreateReader))SDL_LoadFunction(
        readwrite, "MFCreateSourceReaderFromURL");
    return pStartup && pShutdown && pCreateMediaType && pCreateReader;
}

// the size and row order of the pictures the reader gives now
static bool Shape(int* width, int* height, double* step) {
    IMFMediaType* type;
    if (FAILED(IMFSourceReader_GetCurrentMediaType(mf.reader, VIDEO, &type))) {
        return false;
    }
    UINT64 size = 0, rate = 0;
    UINT32 stride;
    MFVideoArea area;
    IMFMediaType_GetUINT64(type, &MF_MT_FRAME_SIZE, &size);
    IMFMediaType_GetUINT64(type, &MF_MT_FRAME_RATE, &rate);
    *width = (int)(size >> 32);
    *height = mf.rows = (int)(UINT32)size;
    mf.stride =
        SUCCEEDED(IMFMediaType_GetUINT32(type, &MF_MT_DEFAULT_STRIDE, &stride))
            ? (LONG)stride
            : *width;
    // H.264 codes 1088 rows for 1080
    if (SUCCEEDED(IMFMediaType_GetBlob(type, &MF_MT_MINIMUM_DISPLAY_APERTURE,
                                       (UINT8*)&area, sizeof(area), NULL))) {
        *width = area.Area.cx;
        *height = area.Area.cy;
    }
    *step = (rate >> 32) && (UINT32)rate ? (double)(UINT32)rate / (rate >> 32)
                                         : 1.0 / 24;
    IMFMediaType_Release(type);
    return true;
}

void FmvHdDec_Close(void) {
    if (mf.sample) {
        IMFSample_Release(mf.sample);
    }
    if (mf.reader) {
        IMFSourceReader_Release(mf.reader);
    }
    if (mf.started) {
        pShutdown();
    }
    if (mf.com) {
        CoUninitialize();
    }
    memset(&mf, 0, sizeof(mf));
}

bool FmvHdDec_Open(const char* path, int* width, int* height, double* step) {
    WCHAR name[MAX_PATH], full[MAX_PATH];
    if (!Load() || !MultiByteToWideChar(CP_ACP, 0, path, -1, name, MAX_PATH) ||
        !GetFullPathNameW(name, MAX_PATH, full, NULL)) {
        return false;
    }
    // SDL may have set COM up already, in its own mode: that one serves too
    mf.com = SUCCEEDED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED));
    mf.started = SUCCEEDED(pStartup(MF_VERSION, MFSTARTUP_LITE));
    IMFMediaType* type = NULL;
    // NV12 of the decoder: FmvHdDec_Read makes the RGB
    const bool ok =
        mf.started && SUCCEEDED(pCreateReader(full, NULL, &mf.reader)) &&
        SUCCEEDED(IMFSourceReader_SetStreamSelection(
            mf.reader, (DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE)) &&
        SUCCEEDED(IMFSourceReader_SetStreamSelection(mf.reader, VIDEO, TRUE)) &&
        SUCCEEDED(pCreateMediaType(&type)) &&
        SUCCEEDED(IMFMediaType_SetGUID(
            type, &MF_MT_MAJOR_TYPE, &MFMediaType_Video)) &&
        SUCCEEDED(
            IMFMediaType_SetGUID(type, &MF_MT_SUBTYPE, &MFVideoFormat_NV12)) &&
        SUCCEEDED(IMFSourceReader_SetCurrentMediaType(
            mf.reader, VIDEO, NULL, type)) &&
        Shape(width, height, step);
    if (type) {
        IMFMediaType_Release(type);
    }
    mf.width = ok ? *width : 0;
    mf.height = ok ? *height : 0;
    return ok;
}

int FmvHdDec_Next(double* seconds) {
    IMFSample* sample = NULL;
    LONGLONG at = 0;
    do {
        DWORD flags = 0;
        if (FAILED(IMFSourceReader_ReadSample(
                mf.reader, VIDEO, 0, NULL, &flags, &at, &sample)) ||
            (flags & MF_SOURCE_READERF_ERROR)) {
            return -1;
        }
        if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
            int width, height;
            double step;
            if (!Shape(&width, &height, &step) || width != mf.width ||
                height != mf.height) {
                if (sample) {
                    IMFSample_Release(sample);
                }
                return -1;
            }
        }
        if (!sample && (flags & MF_SOURCE_READERF_ENDOFSTREAM)) {
            return 0;
        }
    } while (!sample);
    if (mf.sample) {
        IMFSample_Release(mf.sample);
    } else {
        mf.first = at;
    }
    mf.sample = sample;
    *seconds = (at - mf.first) / 1e7;
    return 1;
}

static uint8_t Clamp(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

// NV12 to BGRX as BT.601, limited range, as swscale does on the Switch. The
// movies have no colour tags: Media Foundation takes such a 1080p file as
// BT.709 and ignores MF_MT_YUV_MATRIX, so its own RGB has other colours.
static void Convert(uint8_t* to, const BYTE* luma, LONG pitch) {
    const BYTE* chroma = luma + (size_t)pitch * mf.rows;
    for (int y = 0; y < mf.height; y++, luma += pitch) {
        const BYTE* uv = chroma + (size_t)(y / 2) * pitch;
        for (int x = 0; x < mf.width; x++, to += 4) {
            const int c = 298 * (luma[x] - 16) + 128;
            const int u = uv[x & ~1] - 128, v = uv[x | 1] - 128;
            to[0] = Clamp((c + 516 * u) >> 8);
            to[1] = Clamp((c - 100 * u - 208 * v) >> 8);
            to[2] = Clamp((c + 409 * v) >> 8);
            to[3] = 255;
        }
    }
}

bool FmvHdDec_Read(uint8_t* pixels) {
    IMFMediaBuffer* buffer;
    IMF2DBuffer* flat = NULL;
    BYTE* data;
    LONG pitch;
    DWORD length;
    bool ok = false;
    if (FAILED(IMFSample_ConvertToContiguousBuffer(mf.sample, &buffer))) {
        return false;
    }
    if (SUCCEEDED(IMFMediaBuffer_QueryInterface(
            buffer, &IID_IMF2DBuffer, (void**)&flat)) &&
        SUCCEEDED(IMF2DBuffer_Lock2D(flat, &data, &pitch))) {
        Convert(pixels, data, pitch); // data: the top row
        IMF2DBuffer_Unlock2D(flat);
        ok = true;
    } else if (SUCCEEDED(IMFMediaBuffer_Lock(buffer, &data, NULL, &length))) {
        if (mf.stride >= mf.width &&
            length >= (DWORD)mf.stride * mf.rows * 3 / 2) {
            Convert(pixels, data, mf.stride);
            ok = true;
        }
        IMFMediaBuffer_Unlock(buffer);
    }
    if (flat) {
        IMF2DBuffer_Release(flat);
    }
    IMFMediaBuffer_Release(buffer);
    return ok;
}

#endif
