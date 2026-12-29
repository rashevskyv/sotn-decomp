// SPDX-License-Identifier: AGPL-3.0-or-later
// HD pictures of a movie: OPN_HD.mp4 next to the STR replaces its pictures.
// The sound stays the XA of the STR.
#ifndef PC_FMV_HD_H
#define PC_FMV_HD_H

#include <stdbool.h>

// false: no such file, or a build without ffmpeg
bool FmvHd_Open(const char* path);
// decode up to this second of the movie; false: the file is broken
bool FmvHd_Show(double seconds);
void FmvHd_Close(void);

// The window underlay (castle_view.c owns the hooks of psyz)
bool FmvHd_Active(void);
bool FmvHd_Draw(int winW, int winH);

#endif
