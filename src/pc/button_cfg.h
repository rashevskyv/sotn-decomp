// The button settings screen (src/dra/menu.c): a press picks the button of
// the row, a held bottom button leaves. No game headers: button_cfg_test.c.
#ifndef BUTTON_CFG_H
#define BUTTON_CFG_H

#define BTNCFG_ACTIONS 8
#define BTNCFG_HOLD 60 // frames of the bottom button: 1 s

typedef struct {
    int cfg[BTNCFG_ACTIONS]; // the draft: the button of an action, -1: none
    unsigned prev;           // the pad word of the last frame
    int hold;                // frames of the bottom button, <0: used up
} ButtonCfg;

enum {
    BTNCFG_IDLE,
    BTNCFG_SET,     // the row took the button
    BTNCFG_EASY,    // *easy: the action of the Easy spells row changed
    BTNCFG_REFUSED, // no action has it, or an action has no button
    BTNCFG_EXIT
};

// `held`: the pad word now, so the press that opened the screen is no input
static inline void ButtonCfg_Open(ButtonCfg* s, const int* cfg, unsigned held) {
    for (int a = 0; a < BTNCFG_ACTIONS; a++) {
        s->cfg[a] = cfg[a];
        for (int b = 0; b < a; b++) {
            if (s->cfg[b] == cfg[a]) {
                s->cfg[a] = -1;
            }
        }
    }
    s->prev = held;
    s->hold = 0;
}

// the pad was elsewhere: forget the bottom button; a held one is no press
static inline void ButtonCfg_Rearm(ButtonCfg* s) {
    s->prev = ~0u;
    s->hold = 0;
}

// every shown row has its button
static inline int ButtonCfg_Complete(const ButtonCfg* s, int rows) {
    for (int a = 0; a < rows; a++) {
        if (s->cfg[a] < 0) {
            return 0;
        }
    }
    return 1;
}

static inline int ButtonCfg_Pick(
    ButtonCfg* s, int button, int row, int rows, int* easy) {
    if (row >= rows) { // Easy spells: the action that has the button now
        // all 8: with the Pocket row hidden its button still chooses Pocket
        for (int a = 0; a < BTNCFG_ACTIONS; a++) {
            if (s->cfg[a] == button) {
                *easy = a;
                return BTNCFG_EASY;
            }
        }
        return BTNCFG_REFUSED;
    }
    for (int a = 0; a < BTNCFG_ACTIONS; a++) {
        if (s->cfg[a] == button) {
            s->cfg[a] = -1;
        }
    }
    s->cfg[row] = button;
    if (rows < BTNCFG_ACTIONS) { // the hidden 8th action has a free button
        unsigned used = 0;
        for (int a = 0; a < rows; a++) {
            used |= s->cfg[a] < 0 ? 0 : 1u << s->cfg[a];
        }
        int free_one = 0;
        while (used & (1u << free_one)) {
            free_one++;
        }
        s->cfg[BTNCFG_ACTIONS - 1] = free_one;
    }
    return BTNCFG_SET;
}

// One frame. `masks`: the pad bit of each button id; `south`: the bits of the
// bottom button. `row` == `rows` is the Easy spells row.
static inline int ButtonCfg_Frame(
    ButtonCfg* s, unsigned held, unsigned south, const short* masks, int row,
    int rows, int* easy) {
    unsigned tap = held & ~s->prev;
    s->prev = held;

    if (s->hold == 0 && (tap & south)) {
        s->hold = 1;
        return BTNCFG_IDLE;
    }
    if (s->hold != 0) {
        if (held & south) {
            if (s->hold < 0 || ++s->hold < BTNCFG_HOLD) {
                return BTNCFG_IDLE;
            }
            s->hold = -1;
            return ButtonCfg_Complete(s, rows) ? BTNCFG_EXIT : BTNCFG_REFUSED;
        }
        if (s->hold < 0) {
            s->hold = 0;
            return BTNCFG_IDLE;
        }
        s->hold = 0;
        tap = south; // a short press picks on release
    }
    for (int b = 0; b < BTNCFG_ACTIONS; b++) {
        if (tap & (unsigned short)masks[b]) {
            return ButtonCfg_Pick(s, b, row, rows, easy);
        }
    }
    return BTNCFG_IDLE;
}

#endif
