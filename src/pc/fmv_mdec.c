// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fmv_mdec.h"
#include <libpress.h>
#include <stdlib.h>
#include <string.h>

enum {
    MB_SIDE = 16,
    BLOCKS_PER_MB = 6,
    MB_ROWS = FMV_HEIGHT / MB_SIDE,
    MB_COLS = FMV_WIDTH / MB_SIDE,
    SDK_MAX_WORDS = UINT16_MAX,
    SDK_INPUT_BYTES = SDK_MAX_WORDS * 8 + 16,
};

struct FmvMdec {
    uint32_t bitstream[SDK_INPUT_BYTES / 4];
    uint32_t runlevel[SDK_MAX_WORDS + 1];
    uint32_t slice[MB_SIDE * FMV_HEIGHT * 3 / 4];
    uint32_t pixels[FMV_WIDTH * FMV_HEIGHT * 3 / 4];
};

FmvMdec* FmvMdec_Open(void) {
    FmvMdec* mdec = malloc(sizeof(*mdec));
    if (mdec) {
        DECDCTENV env;
        // The full SDK reset also resets callbacks owned by the game.
        DecDCTReset(1);
        DecDCTPutEnv(DecDCTGetEnv(&env));
    }
    return mdec;
}

void FmvMdec_Close(FmvMdec* mdec) {
    DecDCTReset(1);
    free(mdec);
}

static bool IsEndOfBlock(const uint8_t* code) {
    return code[0] == 0x00 && code[1] == 0xfe;
}

static bool RunlevelIsFrame(const uint32_t* runlevel, unsigned words) {
    const uint8_t* code = (const uint8_t*)(runlevel + 1);
    const uint8_t* end = code + words * 4;
    for (int block = 0; block < MB_ROWS * MB_COLS * BLOCKS_PER_MB; block++) {
        if (code == end || IsEndOfBlock(code)) {
            return false;
        }
        code += 2; // DC coefficient
        while (code != end && !IsEndOfBlock(code)) {
            code += 2;
        }
        if (code == end) {
            return false;
        }
        code += 2;
    }
    for (; code != end; code += 2) {
        if (!IsEndOfBlock(code)) {
            return false;
        }
    }
    return true;
}

const uint32_t* FmvMdec_Decode(FmvMdec* mdec, const FmvStrFrame* frame,
                               bool rgb24) {
    const unsigned words = frame->data[0] | (frame->data[1] << 8);
    const size_t sdkBytes = words * 8 + 16;
    if (!words || words % 32 || frame->size < 8 || frame->size > sdkBytes ||
        (frame->data[6] != 2 && frame->data[6] != 3)) {
        return NULL;
    }

    // DecDCTvlc infers its input limit from the run-level size in the header.
    memcpy(mdec->bitstream, frame->data, frame->size);
    memset((uint8_t*)mdec->bitstream + frame->size, 0, sdkBytes - frame->size);
    if (DecDCTvlc((u_long*)mdec->bitstream, (u_long*)mdec->runlevel) != 0 ||
        !RunlevelIsFrame(mdec->runlevel, words)) {
        return NULL;
    }

    const int bpp = rgb24 ? 3 : 2;
    const int rowBytes = MB_SIDE * bpp;
    const int stride = FMV_WIDTH * bpp;
    const uint8_t* slice = (const uint8_t*)mdec->slice;
    uint8_t* pixels = (uint8_t*)mdec->pixels;
    DecDCTin((u_long*)mdec->runlevel, rgb24);
    for (int col = 0; col < MB_COLS; col++) {
        DecDCTout((u_long*)mdec->slice, rowBytes * FMV_HEIGHT / 4);
        if (DecDCToutSync(0) != 0) {
            return NULL;
        }
        // MDEC emits a column of 16x16 blocks. Each block is row-major.
        for (int row = 0; row < FMV_HEIGHT; row++) {
            memcpy(pixels + row * stride + col * rowBytes,
                   slice + row * rowBytes, rowBytes);
        }
    }
    return mdec->pixels;
}
