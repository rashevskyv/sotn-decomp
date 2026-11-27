// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef PC_FMV_STR_H
#define PC_FMV_STR_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

enum {
    FMV_WIDTH = 320,
    FMV_HEIGHT = 240,
    FMV_CHUNK_BYTES = 2016,
    FMV_MAX_CHUNKS = 32,
};

typedef struct {
    FILE* file;
    size_t sectorSize;
} FmvStr;

typedef struct {
    uint32_t number;
    uint32_t size;
    uint8_t data[FMV_CHUNK_BYTES * FMV_MAX_CHUNKS];
} FmvStrFrame;

typedef enum {
    FMV_STR_INVALID = -1,
    FMV_STR_END,
    FMV_STR_FRAME,
} FmvStrResult;

bool FmvStr_Open(FmvStr* str, const char* path);
FmvStrResult FmvStr_Next(FmvStr* str, FmvStrFrame* frame);
bool FmvStr_NeedsXaTrack(const FmvStr* str);
bool FmvStr_WriteXaTrack(FmvStr* str, FILE* track);

#endif
