// SPDX-License-Identifier: AGPL-3.0-or-later
#include "equip_sort.h"
#undef NDEBUG
#include <assert.h>
#include <string.h>

static int32_t pos[EQS_MAX_CELLS];
static EqsView view;

static void CheckCells(const EqsRow* rows, int n) {
    const int moves[] = {-12, -2, -1, 1, 2, 12};
    int seen[EQS_MAX_CELLS] = {0};
    assert(view.kind[0] == EQS_CELL_ITEM);
    for (int i = 0; i < view.n; i++) {
        assert(pos[i] >= 0 && pos[i] < n);
        if (view.kind[i] == EQS_CELL_HEADER) {
            assert(!(i & 1) && view.kind[i + 1] == EQS_CELL_PAD);
        }
        if (view.kind[i] != EQS_CELL_ITEM) {
            assert(pos[i] == pos[0]);
            continue;
        }
        seen[pos[i]]++;
        for (unsigned m = 0; m < sizeof(moves) / sizeof(*moves); m++) {
            int fixed = Eqs_Fix(&view, i, i + moves[m]);
            assert(fixed >= 0 && fixed < view.n);
            assert(view.kind[fixed] == EQS_CELL_ITEM);
        }
    }
    for (int i = 0; i < n; i++) {
        assert(seen[rows[i].pos] == (rows[i].pinned || rows[i].count));
    }
}

int main(void) {
    const int32_t order[] = {9, 3, 0, 1, 2, 4, 5, 6, 7, 8, 10};
    EqsRow rows[] = {
        {.pos = 0, .id = 30, .cat = 0, .count = 1, .atk = -30},
        {.pos = 1, .id = 0, .cat = 3, .pinned = 1},
        {.pos = 2, .id = 48, .cat = 1, .count = 1, .atk = 100, .def = -4},
        {.pos = 3, .id = 62, .cat = 6, .count = 1, .atk = 100, .def = 0},
        {.pos = 4, .id = 81, .cat = 9, .count = 1, .def = 5},
        {.pos = 5, .id = 90, .cat = 10, .count = 1, .atk = 50, .def = 0},
        {.pos = 6, .id = 80, .cat = 9, .count = 1, .atk = 0, .def = -15},
        {.pos = 7, .id = 1, .cat = 3, .atk = 5},
    };
    EqsRow original[8];
    memcpy(original, rows, sizeof(rows));

    assert(Eqs_Build(EQS_TYPE, true, rows, 8, order, pos, &view));
    assert(pos[0] == 1 && view.kind[1] == EQS_CELL_PAD);
    assert(view.group[2] == 9 && pos[4] == 6 && pos[5] == 4);
    assert(view.group[6] == 0 && view.kind[9] == EQS_CELL_PAD);
    assert(Eqs_Fix(&view, 0, 2) == 4 && Eqs_Fix(&view, 8, 9) == 8);
    CheckCells(rows, 8);

    assert(Eqs_Build(EQS_ATTACK, true, rows, 8, order, pos, &view));
    assert(view.group[2] == 200 && pos[4] == 2);
    assert(view.group[6] == EQS_NEGATIVE && pos[8] == 0);
    assert(view.group[10] == 9 && view.group[14] == 6 && view.group[18] == 10);
    CheckCells(rows, 8);

    assert(Eqs_Build(EQS_DEFENSE, true, rows, 8, order, pos, &view));
    assert(view.group[2] == EQS_POSITIVE && pos[4] == 4);
    assert(view.group[6] == EQS_NEGATIVE && pos[8] == 2 && pos[9] == 6);
    assert(view.group[10] == 0 && view.group[14] == 6 && view.group[18] == 10);
    CheckCells(rows, 8);

    // Reversed: the ranked groups turn round, shields, food, medicine and the
    // categories of 0 defense stay last; equal scores keep the id order.
    const int rev = EQS_REVERSE;
    assert(Eqs_Build(EQS_ATTACK | rev, true, rows, 8, order, pos, &view));
    assert(view.group[2] == EQS_NEGATIVE && pos[4] == 0);
    assert(view.group[6] == 200 && pos[8] == 2);
    assert(view.group[10] == 9 && view.group[14] == 6 && view.group[18] == 10);
    CheckCells(rows, 8);
    assert(Eqs_Build(EQS_DEFENSE | rev, true, rows, 8, order, pos, &view));
    assert(view.group[2] == EQS_NEGATIVE && pos[4] == 6 && pos[5] == 2);
    assert(view.group[6] == EQS_POSITIVE && pos[8] == 4);
    assert(view.group[10] == 0 && view.group[14] == 6 && view.group[18] == 10);
    CheckCells(rows, 8);
    assert(Eqs_Build(EQS_TYPE | rev, true, rows, 8, order, pos, &view));
    assert(view.group[2] == 10 && pos[4] == 5 && view.group[14] == 0);
    assert(view.group[18] == 9 && pos[20] == 6 && pos[21] == 4);
    CheckCells(rows, 8);
    assert(memcmp(rows, original, sizeof(rows)) == 0);

    EqsRow body[] = {
        {.pos = 0, .id = 0, .pinned = 1},
        {.pos = 1, .id = 1, .count = 1, .atk = 9, .def = -24, .nameRank = 3},
        {.pos = 2, .id = 2, .count = 1, .atk = 10, .def = 25, .nameRank = 1},
        {.pos = 3, .id = 3, .count = 1, .atk = 0, .def = 10, .nameRank = 2},
    };
    assert(Eqs_Build(EQS_DEFENSE, false, body, 4, NULL, pos, &view));
    assert(view.group[2] == 120 && view.group[6] == 110 &&
           view.group[10] == EQS_NEGATIVE);
    assert(Eqs_Build(EQS_ATTACK, false, body, 4, NULL, pos, &view));
    assert(view.group[2] == 110 && view.group[6] == 100);
    assert(Eqs_Build(EQS_NAME, false, body, 4, NULL, pos, &view) == 5);
    assert(pos[2] == 2 && pos[3] == 3 && pos[4] == 1);
    assert(Eqs_Build(EQS_DEFENSE | rev, false, body, 4, NULL, pos, &view));
    assert(view.group[2] == EQS_NEGATIVE && view.group[6] == 110 &&
           view.group[10] == 120);
    assert(Eqs_Build(EQS_NAME | rev, false, body, 4, NULL, pos, &view) == 5);
    assert(pos[2] == 1 && pos[3] == 3 && pos[4] == 2);

    // "Iron ball", "iron Shield", "Iron": a space cell must not stop the sort.
    body[1].name = "\x29\x52\x4F\x4E\x00\x42\x41\x4C\x4C\xFF";
    body[2].name = "\x49\x52\x4F\x4E\x00\x33\x48\x49\x45\x4C\x44\xFF";
    body[3].name = "\x29\x52\x4F\x4E\xFF";
    assert(Eqs_Build(EQS_NAME, false, body, 4, NULL, pos, &view) == 5);
    assert(pos[2] == 3 && pos[3] == 1 && pos[4] == 2);
    assert(Eqs_Build(EQS_NAME | rev, false, body, 4, NULL, pos, &view) == 5);
    assert(pos[2] == 2 && pos[3] == 1 && pos[4] == 3);
    assert(Eqs_Build(EQS_DEFENSE, false, body, 2, NULL, pos, &view) == 4);
    assert(view.kind[2] == EQS_CELL_ITEM && view.kind[3] == EQS_CELL_PAD);
    assert(Eqs_Build(EQS_DEFENSE, false, body, 1, NULL, pos, &view) == 1);

    EqsRow full[EQS_MAX_CELLS] = {{.pinned = 1}};
    for (int i = 1; i < EQS_MAX_CELLS; i++) {
        full[i] = (EqsRow){.pos = i, .id = i, .cat = i % 11, .count = 1,
                           .atk = i % 140 - 30, .def = i % 21 - 15};
    }
    for (int mode = EQS_TYPE; mode <= EQS_DEFENSE; mode++) {
        assert(Eqs_Build(mode, true, full, 173, order, pos, &view));
        CheckCells(full, 173);
        assert(Eqs_Build(mode | rev, true, full, 173, order, pos, &view));
        CheckCells(full, 173);
    }
    pos[0] = -1;
    assert(!Eqs_Build(EQS_TYPE, true, full, EQS_MAX_CELLS, order, pos, &view));
    assert(view.n == 0 && pos[0] == -1);
    return 0;
}
