// cc -std=c99 -Wall -Wextra -Werror src/pc/button_cfg_test.c && ./a.out
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include "button_cfg.h"

// square, circle, cross, triangle, R2, L1, R1, L2 (g_ButtonMask)
static const short masks[8] = {0x80, 0x20, 0x40, 0x10, 0x02, 0x04, 0x08, 0x01};
enum { SQUARE = 0x80, CIRCLE = 0x20, SOUTH = 0x40, R1 = 0x08, UP = 0x1000 };

static ButtonCfg s;
static int easy;

static int Frame(unsigned held, int row, int rows) {
    return ButtonCfg_Frame(&s, held, SOUTH, masks, row, rows, &easy);
}

static void Open(unsigned held) {
    static const int cfg[8] = {0, 1, 2, 3, 4, 5, 6, 7};
    ButtonCfg_Open(&s, cfg, held);
}

int main(void) {
    // the press that opened the screen is nothing, short or long
    Open(SOUTH);
    for (int i = 0; i < 200; i++) {
        assert(Frame(SOUTH, 0, 8) == BTNCFG_IDLE);
    }
    assert(Frame(0, 0, 8) == BTNCFG_IDLE && s.cfg[0] == 0);

    // a press takes the button, its old row is empty; again: no change
    assert(Frame(CIRCLE, 0, 8) == BTNCFG_SET);
    assert(s.cfg[0] == 1 && s.cfg[1] == -1 && !ButtonCfg_Complete(&s, 8));
    assert(Frame(CIRCLE, 0, 8) == BTNCFG_IDLE); // still held
    Frame(0, 0, 8);
    assert(Frame(CIRCLE, 0, 8) == BTNCFG_SET && s.cfg[0] == 1);
    Frame(0, 0, 8);

    // the d-pad is no button
    assert(Frame(UP, 1, 8) == BTNCFG_IDLE && s.cfg[1] == -1);
    Frame(0, 1, 8);

    // an empty row: a hold does not leave, and its release picks nothing
    assert(Frame(SOUTH, 1, 8) == BTNCFG_IDLE);
    for (int i = 2; i < BTNCFG_HOLD; i++) {
        assert(Frame(SOUTH, 1, 8) == BTNCFG_IDLE);
    }
    assert(Frame(SOUTH, 1, 8) == BTNCFG_REFUSED);
    assert(Frame(SOUTH, 1, 8) == BTNCFG_IDLE);
    assert(Frame(0, 1, 8) == BTNCFG_IDLE && s.cfg[1] == -1);

    // an empty row held on: the draft is dropped, once
    for (int i = 1; i < BTNCFG_UNDO; i++) {
        assert(Frame(SOUTH, 1, 8) != BTNCFG_CANCEL);
    }
    assert(Frame(SOUTH, 1, 8) == BTNCFG_CANCEL);
    assert(Frame(SOUTH, 1, 8) == BTNCFG_IDLE);
    assert(Frame(0, 1, 8) == BTNCFG_IDLE && s.cfg[1] == -1);

    // a short press of the bottom button picks on release
    assert(Frame(SOUTH, 1, 8) == BTNCFG_IDLE && s.cfg[1] == -1);
    assert(Frame(0, 1, 8) == BTNCFG_SET && s.cfg[1] == 2 && s.cfg[2] == -1);

    // complete again: the hold leaves once and picks nothing
    assert(Frame(SQUARE, 2, 8) == BTNCFG_SET && s.cfg[2] == 0);
    assert(s.cfg[0] == 1 && ButtonCfg_Complete(&s, 8));
    Frame(0, 2, 8);
    for (int i = 1; i < BTNCFG_HOLD; i++) {
        assert(Frame(SOUTH, 3, 8) == BTNCFG_IDLE);
    }
    assert(Frame(SOUTH, 3, 8) == BTNCFG_EXIT);
    assert(Frame(0, 3, 8) == BTNCFG_IDLE && s.cfg[3] == 3);

    // Easy spells: the action of the button, nothing emptied
    Open(0);
    easy = 7;
    assert(Frame(R1, 8, 8) == BTNCFG_EASY && easy == 6);
    assert(ButtonCfg_Complete(&s, 8));
    Frame(0, 8, 8);
    // 7 rows: the hidden 8th button still chooses the Pocket action
    assert(Frame(0x01, 7, 7) == BTNCFG_EASY && easy == 7);
    Frame(0, 7, 7);
    // 7 rows: taking the hidden button empties no shown row
    assert(Frame(0x01, 0, 7) == BTNCFG_SET && ButtonCfg_Complete(&s, 7));
    assert(s.cfg[0] == 7 && s.cfg[7] == 0); // the freed one

    // a saved clash opens as an empty row
    static const int clash[8] = {0, 0, 2, 3, 4, 5, 6, 7};
    ButtonCfg_Open(&s, clash, 0);
    assert(s.cfg[0] == 0 && s.cfg[1] == -1);

    // the port menu over the screen: a hold under way picks nothing, and a
    // button still down after it is no press
    Open(0);
    Frame(SOUTH, 0, 8);
    ButtonCfg_Rearm(&s);
    assert(Frame(0, 0, 8) == BTNCFG_IDLE && s.cfg[0] == 0);
    ButtonCfg_Rearm(&s);
    assert(Frame(CIRCLE, 0, 8) == BTNCFG_IDLE && s.cfg[0] == 0);

    puts("button_cfg ok");
    return 0;
}
