// SPDX-License-Identifier: AGPL-3.0-or-later
// The panel of the second display: the game thread draws a small RGBA picture
// (bytes R,G,B,A), the Android UI thread shows it (SecondScreen.java).
#ifndef SECOND_SCREEN_H
#define SECOND_SCREEN_H

void SecondScreen_Frame(void);          // game thread, once a frame
void SecondScreen_Open(int w, int h);   // UI thread: picture size, shown now
void SecondScreen_Close(void);          // UI thread
// UI thread: copies a picture newer than serial into rgba (w*h*4 bytes) and
// returns its serial, else returns serial.
int SecondScreen_Copy(void* rgba, int serial);
void SecondScreen_Tap(int x, int y);    // UI thread: picture pixels
int SecondScreen_Enabled(void);         // UI thread: the second_screen setting

#endif
