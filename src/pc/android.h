// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SOTN_ANDROID_H
#define SOTN_ANDROID_H

void Android_Init(int* argc, char*** argv);
void Android_Frame(void); // once a frame: audio focus
// sotn.ini pad_letters (ini_keys.c), the letters of the built-in pad: 0 auto,
// 1 Nintendo, 2 Xbox. Read when a pad is opened: a change acts at the next start.
int PadLetters_Get(void);

#endif
