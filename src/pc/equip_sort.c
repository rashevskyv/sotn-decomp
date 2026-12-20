// SPDX-License-Identifier: AGPL-3.0-or-later
#include "equip_sort.h"
#include <stdlib.h>

enum { CAT_COUNT = 11, CAT_FOOD = 6, CAT_SHIELD = 9, CAT_MEDICINE = 10 };

typedef struct {
    const EqsRow* row;
    const char* name;
    int group, priority, score;
    int sign; // -1: a ranked item of a reversed sort
} SortItem;

static int FoldCell(unsigned char cell) {
    // Menu-cell encoding offsets ASCII by 0x20. Cell 0 is a space.
    if (cell >= 'a' - 0x20 && cell <= 'z' - 0x20) {
        return cell - ('a' - 'A');
    }
    return cell;
}

static int CompareNames(const char* a, const char* b) {
    while ((uint8_t)*a != 0xFF && (uint8_t)*b != 0xFF) {
        int difference = FoldCell(*a++) - FoldCell(*b++);
        if (difference) {
            return difference;
        }
    }
    return ((uint8_t)*b == 0xFF) - ((uint8_t)*a == 0xFF);
}

static int CompareItems(const void* av, const void* bv) {
    const SortItem* a = av;
    const SortItem* b = bv;
    // An unranked group (sign 1) has a priority above every ranked one, so
    // a ranked item and an unranked one compare in the stock order.
    const int sign = a->sign == b->sign ? a->sign : 1;
    if (a->priority != b->priority) {
        return sign * (a->priority - b->priority);
    }
    if (a->name && b->name) {
        int order = CompareNames(a->name, b->name);
        if (order) {
            return sign * order;
        }
    }
    if (a->score != b->score) {
        return sign * (b->score - a->score);
    }
    return a->row->id - b->row->id;
}

static SortItem SortKey(int mode, bool hand, const EqsRow* row,
                        const int* priority) {
    SortItem item = {.row = row, .sign = mode & EQS_REVERSE ? -1 : 1};
    int cat = row->cat;
    mode &= ~EQS_REVERSE;
    if (mode == EQS_NAME) {
        item.name = row->name;
        item.score = row->name ? 0 : -row->nameRank;
    } else if (mode == EQS_TYPE) {
        item.group = cat;
        item.priority = priority[cat];
        item.score = row->atk;
    } else if (hand && mode == EQS_ATTACK &&
               (cat == CAT_SHIELD || cat == CAT_FOOD || cat == CAT_MEDICINE)) {
        item.group = cat;
        item.priority = 1 + (cat == CAT_SHIELD ? 0 : cat == CAT_FOOD ? 1 : 2);
        item.score = row->atk;
        item.sign = 1;
    } else if (hand && mode == EQS_DEFENSE) {
        item.score = row->def;
        item.group = row->def > 0 ? EQS_POSITIVE
                     : row->def < 0 ? EQS_NEGATIVE : cat;
        item.priority = row->def > 0 ? 0
                        : row->def < 0 ? 1 : 2 + priority[cat];
        item.sign = row->def ? item.sign : 1;
    } else {
        item.score = mode == EQS_ATTACK ? row->atk : row->def;
        int low = hand && item.score >= 100 ? 100 : item.score / 10 * 10;
        item.group = item.score < 0 ? EQS_NEGATIVE : EQS_BUCKET + low;
        item.priority = -item.group;
    }
    return item;
}

static void AddCell(EqsView* out, int32_t* pos, int kind, int group, int item) {
    out->kind[out->n] = kind;
    out->group[out->n] = group;
    pos[out->n++] = item;
}

int Eqs_Build(int mode, bool hand, const EqsRow* rows, int nRows,
              const int32_t* catOrder, int32_t* pos, EqsView* out) {
    out->n = 0;
    const int reverse = mode & EQS_REVERSE;
    mode &= ~EQS_REVERSE;
    if (mode < EQS_TYPE || mode > EQS_DEFENSE || (!hand && mode == EQS_TYPE) ||
        nRows < 1 || nRows > EQS_MAX_CELLS) {
        return 0;
    }

    int priority[CAT_COUNT];
    for (int i = 0; i < CAT_COUNT; i++) {
        priority[i] = CAT_COUNT + i;
    }
    for (int i = 0; i < CAT_COUNT; i++) {
        int cat = catOrder ? catOrder[i] : i;
        if (cat >= 0 && cat < CAT_COUNT && priority[cat] >= CAT_COUNT) {
            priority[cat] = i;
        }
    }

    SortItem items[EQS_MAX_CELLS];
    int n = 0, pinned = -1;
    for (int i = 0; i < nRows; i++) {
        const EqsRow* row = &rows[i];
        if (row->pinned) {
            pinned = row->pos;
        } else if (row->count) {
            if (hand && row->cat >= CAT_COUNT) {
                return 0;
            }
            items[n++] = SortKey(mode | reverse, hand, row, priority);
        }
    }
    if (pinned < 0) {
        return 0;
    }
    if (!n) {
        AddCell(out, pos, EQS_CELL_ITEM, 0, pinned);
        return out->n;
    }

    qsort(items, n, sizeof(*items), CompareItems);
    const bool headers = items[0].group != items[n - 1].group;
    int needed = 2 + n;
    for (int first = 0, i = 1; i <= n; i++) {
        if (i == n || items[first].group != items[i].group) {
            needed += (headers ? 2 : 0) +
                      (mode != EQS_NAME && ((i - first) & 1));
            first = i;
        }
    }
    if (needed > EQS_MAX_CELLS) {
        return 0;
    }

    AddCell(out, pos, EQS_CELL_ITEM, 0, pinned);
    AddCell(out, pos, EQS_CELL_PAD, 0, pinned);
    for (int first = 0, i = 0; i < n; i++) {
        if (headers && first == i) {
            AddCell(out, pos, EQS_CELL_HEADER, items[i].group, pinned);
            AddCell(out, pos, EQS_CELL_PAD, 0, pinned);
        }
        AddCell(out, pos, EQS_CELL_ITEM, 0, items[i].row->pos);
        if (i + 1 == n || items[i].group != items[i + 1].group) {
            if (mode != EQS_NAME && ((i + 1 - first) & 1)) {
                AddCell(out, pos, EQS_CELL_PAD, 0, pinned);
            }
            first = i + 1;
        }
    }
    return out->n;
}

static bool IsItem(const EqsView* view, int cell) {
    return cell >= 0 && cell < view->n && view->kind[cell] == EQS_CELL_ITEM;
}

int Eqs_Fix(const EqsView* view, int prev, int cur) {
    if (IsItem(view, cur)) {
        return cur;
    }
    if (!IsItem(view, prev)) {
        prev = 0;
    }
    if (cur == prev - 1 || cur == prev + 1) {
        return prev;
    }

    const int direction = cur > prev ? 2 : -2;
    while (cur >= 0 && cur < view->n) {
        if (IsItem(view, cur)) {
            return cur;
        }
        if (IsItem(view, cur ^ 1)) {
            return cur ^ 1;
        }
        cur += direction;
    }
    return prev;
}
