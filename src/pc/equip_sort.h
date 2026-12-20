// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef EQUIP_SORT_H
#define EQUIP_SORT_H

#include <stdbool.h>
#include <stdint.h>

enum { EQS_MANUAL, EQS_TYPE, EQS_NAME, EQS_ATTACK, EQS_DEFENSE };
// mode | EQS_REVERSE: the ranked items the other way round (Name from Z,
// Attack and Defense from the lowest, Type from the last category); the
// groups a key does not rank (hand Attack: shields, food, medicine; hand
// Defense: the categories of 0) stay last, in their order
#define EQS_REVERSE 0x10
enum { EQS_CELL_ITEM, EQS_CELL_HEADER, EQS_CELL_PAD };
// Hand categories are keys 0..10. Other keys label stat buckets.
enum { EQS_POSITIVE = 98, EQS_NEGATIVE, EQS_BUCKET };
#define EQS_MAX_CELLS 240 // MenuHandleCursorInput counts cells in a byte.

typedef struct {
    uint8_t pos, id, cat, pinned, count, nameRank;
    int16_t atk, def;
    const char* name; // English menu cells, or NULL to use nameRank.
} EqsRow;

typedef struct {
    uint8_t kind[EQS_MAX_CELLS];
    int16_t group[EQS_MAX_CELLS];
    int n;
} EqsView;

// The source order is read-only. Failure leaves viewPos intact.
int Eqs_Build(int mode, bool hand, const EqsRow* rows, int nRows,
              const int32_t* catOrder, int32_t* viewPos, EqsView* out);
int Eqs_Fix(const EqsView* view, int prev, int cur);

#endif
