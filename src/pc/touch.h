// SPDX-License-Identifier: AGPL-3.0-or-later
// Touch controls: layout and fingers to pad bits. No SDL, no GL (touch_ui.c).
// All coordinates are window pixels, y down.
#ifndef SOTN_TOUCH_H
#define SOTN_TOUCH_H

// pad bits of the game (psxsdk/libetc.h), by position
enum {
    TOUCH_L2 = 1 << 0,
    TOUCH_R2 = 1 << 1,
    TOUCH_L1 = 1 << 2,
    TOUCH_R1 = 1 << 3,
    TOUCH_NORTH = 1 << 4,
    TOUCH_EAST = 1 << 5,
    TOUCH_SOUTH = 1 << 6,
    TOUCH_WEST = 1 << 7,
    TOUCH_SELECT = 1 << 8,
    TOUCH_MENU = 3 << 9, // L3+R3: the port menu
    TOUCH_START = 1 << 11,
    TOUCH_UP = 1 << 12,
    TOUCH_RIGHT = 1 << 13,
    TOUCH_DOWN = 1 << 14,
    TOUCH_LEFT = 1 << 15,
};

enum { TOUCH_DPAD, TOUCH_FACE, TOUCH_KEY }; // what a finger on it does

typedef struct {
    float cx, cy, hw, hh; // centre and half size; the corners are round
    int kind;
    unsigned bits;  // 0 for the D-pad: its direction gives them
    int mark[2];    // 3x5 glyphs, bit y*3+x; 0: none
} TouchButton;

#define TOUCH_BUTTONS 12

// The safe area and the size in percent. size 0: no buttons (a gamepad is
// connected), every finger is free.
void Touch_Layout(float x, float y, float w, float h, int size);
int Touch_Buttons(const TouchButton** out);

void Touch_Down(long long id, float x, float y);
void Touch_Move(long long id, float x, float y);
void Touch_Lift(long long id);
void Touch_Cancel(long long id);
void Touch_Reset(void);
void Touch_Press(unsigned bits); // held for one read (the back button)

unsigned Touch_Pad(void);  // once a frame: held, and pressed since the last
unsigned Touch_Held(void); // for drawing
// Fingers that are on no button (the port menu's taps and drags). Once a frame.
int Touch_Free(int* x, int* y, int max);

#endif
