// SPDX-License-Identifier: AGPL-3.0-or-later
// HD pictures of a movie: OPN_HD.mp4 next to the STR replaces its pictures.
// The sound stays the XA of the STR.
#ifndef PC_FMV_HD_H
#define PC_FMV_HD_H

#include <stdbool.h>
#include <stdint.h>

// false: no such file, one that does not decode, or a build without a decoder
bool FmvHd_Open(const char* path);
// decode towards this second of the movie, for a bounded time; false: the file
// is broken, or the decoder is too slow to keep up
bool FmvHd_Show(double seconds);
void FmvHd_Close(void);

// The window underlay (castle_view.c owns the hooks of psyz)
bool FmvHd_Active(void);
bool FmvHd_Draw(int winW, int winH);

// The decoder under them: ffmpeg in fmv_hd.c, Media Foundation in
// fmv_hd_mf.c on Windows. step: seconds from one picture to the next
bool FmvHdDec_Open(const char* path, int* width, int* height, double* step);
// 1: the next picture, at *seconds; 0: the end; -1: the file is broken
int FmvHdDec_Next(double* seconds);
// that picture in width*height*4 bytes: BGRX on Windows, else RGBA
bool FmvHdDec_Read(uint8_t* pixels);
void FmvHdDec_Close(void);

#endif
