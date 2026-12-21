// SPDX-License-Identifier: AGPL-3.0-or-later
// Host test of src/pc/edge_fill_table.h (sotn.ini room_edge = 3): the rows
// the generator wrote are well formed, each key is unique (two rows of one
// key would be two overlapping bands: the lookup takes the first and hides
// the other) and every row is found again by EdgeFill_Class.
// Run: cc -Isrc/pc -Iinclude src/pc/edge_fill_test.c && ./a.out
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "edge_fill_table.h"
#include "wide.h"

#define ROWS ((int)(sizeof(g_EdgeFillRows) / sizeof(*g_EdgeFillRows)))

int main(void) {
    int i, j, near = 0, seamless = 0, join = 0;

    assert(ROWS > 100);
    for (i = 0; i < ROWS; i++) {
        const EdgeFillRow* e = &g_EdgeFillRows[i];
        const char* c;
        int dark = -2, feather = -2;

        // a stage module name: "no1", "rno4", "no0_sat" ...
        assert(e->stage && e->stage[0] && strlen(e->stage) < 16);
        for (c = e->stage; *c; c++) {
            assert((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') ||
                   *c == '_');
        }
        assert(e->side <= 1);
        // the classes the generator emits; NONE is "not in the table"
        assert(e->cls == EDGE_FILL_NEAR || e->cls == EDGE_FILL_SEAMLESS ||
               e->cls == (EDGE_FILL_NEAR | EDGE_FILL_JOIN));
        // the lookup finds this very row
        assert(EdgeFill_Class(e->stage, e->room, e->side, e->row) == e->cls);
        // the drawing code has a band for it, and agrees with FULL
        assert(Wide_EdgeBand(e->cls, &dark, &feather) == !EDGE_FILL_FULL(e->cls));
        // a key beside the row (another side) is not this row's class unless
        // the table says so
        for (j = i + 1; j < ROWS; j++) {
            const EdgeFillRow* o = &g_EdgeFillRows[j];
            assert(!(o->room == e->room && o->side == e->side &&
                     o->row == e->row && !strcmp(o->stage, e->stage)));
        }
        near += e->cls == EDGE_FILL_NEAR;
        seamless += e->cls == EDGE_FILL_SEAMLESS;
        join += e->cls == (EDGE_FILL_NEAR | EDGE_FILL_JOIN);
    }
    // the table is sorted as the generator writes it (stage, room, side, row)
    for (i = 1; i < ROWS; i++) {
        const EdgeFillRow *a = &g_EdgeFillRows[i - 1], *b = &g_EdgeFillRows[i];
        const int s = strcmp(a->stage, b->stage);
        assert(s < 0 ||
               (s == 0 && (a->room < b->room ||
                           (a->room == b->room &&
                            (a->side < b->side ||
                             (a->side == b->side && a->row < b->row))))));
    }
    // a miss is NONE
    assert(EdgeFill_Class("zzz", 0, 0, 0) == EDGE_FILL_NONE);
    assert(EdgeFill_Class("", 0, 0, 0) == EDGE_FILL_NONE);
    assert(near && seamless && join);
    printf("edge fill table: %d rows (%d seamless, %d near, %d near+join), "
           "all keys unique\n", ROWS, seamless, near, join);
    return 0;
}
