// SPDX-License-Identifier: AGPL-3.0-or-later
// Touch controls: layout and fingers to pad bits (touch.h).
#include "touch.h"
#include <math.h>
#include <string.h>

#define FINGERS 10

typedef struct {
    long long id;
    float x, y;
    int used;
    int button; // index in buttons, -1: on none
    int seen;   // a free finger Touch_Free reported
    int lifted; // a free finger gone before Touch_Free saw it
} Finger;

static TouchButton buttons[TOUCH_BUTTONS];
static int n_buttons;
static float unit;
static Finger fingers[FINGERS];
static unsigned latched;

static void Add(float cx, float cy, float hw, float hh, int kind,
                unsigned bits, int mark0, int mark1) {
    const TouchButton b = {cx, cy, hw, hh, kind, bits, {mark0, mark1}};
    buttons[n_buttons++] = b;
}

void Touch_Layout(float x, float y, float w, float h, int size) {
    // 3x5 glyphs, the top row in the low bits
    enum {
        L = 071111,
        R = 055353,
        ONE = 072232,
        TWO = 071243,
        START = 013731,
        SELECT = 000700,
        MENU = 070707,
    };
    n_buttons = 0;
    const float u = (w < h ? w : h) * 0.165f * (float)size / 100.0f;
    unit = u;
    if (size <= 0) {
        return;
    }
    const float m = 0.2f * u;
    const float dx = x + m + 1.25f * u, dy = y + h - m - 1.25f * u;
    Add(dx, dy, 1.25f * u, 1.25f * u, TOUCH_DPAD, 0, 0, 0);
    const float fx = x + w - m - 1.45f * u, fy = y + h - m - 1.45f * u;
    const float r = 0.55f * u, o = 0.9f * u;
    Add(fx, fy - o, r, r, TOUCH_FACE, TOUCH_NORTH, 0, 0);
    Add(fx + o, fy, r, r, TOUCH_FACE, TOUCH_EAST, 0, 0);
    Add(fx, fy + o, r, r, TOUCH_FACE, TOUCH_SOUTH, 0, 0);
    Add(fx - o, fy, r, r, TOUCH_FACE, TOUCH_WEST, 0, 0);
    // the shoulders: above the D-pad and the face buttons, 1 over 2 upside
    // down, as on a pad (2 is the far one)
    const float sw = 0.65f * u, sh = 0.25f * u;
    const float y1 = fy - 1.45f * u - 0.1f * u - sh;
    const float y2 = y1 - 2 * sh - 0.1f * u;
    Add(x + m + sw, y2, sw, sh, TOUCH_KEY, TOUCH_L2, L, TWO);
    Add(x + m + sw, y1, sw, sh, TOUCH_KEY, TOUCH_L1, L, ONE);
    Add(x + w - m - sw, y2, sw, sh, TOUCH_KEY, TOUCH_R2, R, TWO);
    Add(x + w - m - sw, y1, sw, sh, TOUCH_KEY, TOUCH_R1, R, ONE);
    const float py = y + 0.35f * u, pw = 0.45f * u, ph = 0.2f * u;
    const float mid = x + w / 2;
    Add(mid - 1.05f * u, py, pw, ph, TOUCH_KEY, TOUCH_SELECT, SELECT, 0);
    Add(mid, py, pw, ph, TOUCH_KEY, TOUCH_MENU, MENU, 0);
    Add(mid + 1.05f * u, py, pw, ph, TOUCH_KEY, TOUCH_START, START, 0);
}

int Touch_Buttons(const TouchButton** out) {
    *out = buttons;
    return n_buttons;
}

// distance to the rounded rectangle, negative inside
static float Distance(const TouchButton* b, float x, float y) {
    const float r = b->hw < b->hh ? b->hw : b->hh;
    const float qx = fabsf(x - b->cx) - b->hw + r;
    const float qy = fabsf(y - b->cy) - b->hh + r;
    const float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    const float in = qx > qy ? qx : qy;
    return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
}

static int Hit(float x, float y) {
    int best = -1;
    float d = 0.15f * unit; // a little outside still counts
    for (int i = 0; i < n_buttons; i++) {
        const float di = Distance(&buttons[i], x, y);
        if (di <= d) {
            d = di;
            best = i;
        }
    }
    return best;
}

// eight ways around the D-pad's centre, nothing near it
static unsigned Direction(const TouchButton* b, float x, float y) {
    const float dx = x - b->cx, dy = y - b->cy;
    unsigned bits = 0;
    if (dx * dx + dy * dy < 0.22f * 0.22f * b->hw * b->hw) {
        return 0;
    }
    if (fabsf(dx) > 0.414f * fabsf(dy)) { // tan 22.5
        bits |= dx < 0 ? TOUCH_LEFT : TOUCH_RIGHT;
    }
    if (fabsf(dy) > 0.414f * fabsf(dx)) {
        bits |= dy < 0 ? TOUCH_UP : TOUCH_DOWN;
    }
    return bits;
}

static unsigned Bits(const Finger* f) {
    if (!f->used || f->button < 0 || f->button >= n_buttons) {
        return 0;
    }
    const TouchButton* b = &buttons[f->button];
    if (b->kind == TOUCH_DPAD) {
        return Direction(b, f->x, f->y);
    }
    if (b->kind == TOUCH_FACE) {
        // one thumb rolls over the four; between two it holds both
        unsigned bits = 0;
        for (int i = 0; i < n_buttons; i++) {
            if (buttons[i].kind == TOUCH_FACE &&
                Distance(&buttons[i], f->x, f->y) <= 0.15f * unit) {
                bits |= buttons[i].bits;
            }
        }
        return bits;
    }
    return b->bits;
}

static Finger* Find(long long id) {
    for (int i = 0; i < FINGERS; i++) {
        if (fingers[i].used && !fingers[i].lifted && fingers[i].id == id) {
            return &fingers[i];
        }
    }
    return NULL;
}

void Touch_Down(long long id, float x, float y) {
    Finger* f = Find(id);
    for (int i = 0; !f && i < FINGERS; i++) {
        if (!fingers[i].used) {
            f = &fingers[i];
        }
    }
    if (!f) {
        return;
    }
    const Finger down = {id, x, y, 1, Hit(x, y), 0, 0};
    *f = down;
    latched |= Bits(f);
}

void Touch_Move(long long id, float x, float y) {
    Finger* f = Find(id);
    if (f) {
        f->x = x;
        f->y = y;
        latched |= Bits(f);
    }
}

void Touch_Lift(long long id) {
    Finger* f = Find(id);
    if (!f) {
        return;
    }
    if (f->button < 0 && !f->seen) {
        f->lifted = 1; // a quick tap still reaches the menu
    } else {
        f->used = 0;
    }
}

// The system took the finger back: it is no tap for the menu.
void Touch_Cancel(long long id) {
    Finger* f = Find(id);
    if (f) {
        f->used = 0;
    }
}

void Touch_Reset(void) {
    memset(fingers, 0, sizeof(fingers));
    latched = 0;
}

void Touch_Press(unsigned bits) { latched |= bits; }

unsigned Touch_Held(void) {
    unsigned bits = 0;
    for (int i = 0; i < FINGERS; i++) {
        bits |= Bits(&fingers[i]);
    }
    return bits;
}

unsigned Touch_Pad(void) {
    const unsigned bits = latched | Touch_Held();
    latched = 0;
    return bits;
}

int Touch_Free(int* x, int* y, int max) {
    int n = 0;
    for (int i = 0; i < FINGERS && n < max; i++) {
        Finger* f = &fingers[i];
        if (!f->used || f->button >= 0) {
            continue;
        }
        x[n] = (int)f->x;
        y[n] = (int)f->y;
        n++;
        f->seen = 1;
        if (f->lifted) {
            f->used = 0;
        }
    }
    return n;
}
