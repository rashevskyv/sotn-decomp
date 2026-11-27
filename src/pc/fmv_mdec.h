// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef PC_FMV_MDEC_H
#define PC_FMV_MDEC_H

#include "fmv_str.h"

typedef struct FmvMdec FmvMdec;

FmvMdec* FmvMdec_Open(void);
const uint32_t* FmvMdec_Decode(FmvMdec* mdec, const FmvStrFrame* frame,
                               bool rgb24);
void FmvMdec_Close(FmvMdec* mdec);

#endif
