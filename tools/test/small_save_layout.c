// SPDX-License-Identifier: AGPL-3.0-or-later
// Stand-ins for the two card slots and the text renderer. run.py supplies
// the actual compact layout from select.c.
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned char u8;
typedef int s32;

#define CH(c) (c)
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define LEN(a) (sizeof(a) / sizeof((a)[0]))
#define LANG_ROW(group, row, stock) (stock)
#define LANG_CELL(cell) (cell)

enum { PLAYER_RICHTER = 1, PLAYER_MARIA, PLAYER_MARIA_SATURN };
enum { SAVE_FLAG_CLEAR = 1, SAVE_FLAG_REPLAY = 2 };

static struct {
    char name[1][9];
    int character[1], stage[1], kind[1];
    int level[1], playHours[1], playMinutes[1], playSeconds[1];
    int gold[1], nRoomsExplored[1];
} g_SaveSummary[] = {{.name = {"MAXFILES"},
                     .character = {PLAYER_RICHTER},
                     .level = {999},
                     .playHours = {99},
                     .playMinutes = {59},
                     .playSeconds = {59},
                     .gold = {99999999},
                     .nRoomsExplored = {1890}}};
static const int g_SaveCheat[1][1] = {{1}};
static const struct {
    const u8* line1;
    const u8* line2;
} stage_names[] = {{(const u8*)"Black Marble\xff", (const u8*)"Gallery\xff"}};
static const char* words[665];
static const char* zone;
static const bool g_Lang = true;

static const char* Lang_Port(int id) { return words[id]; }
static const char* Lang_Zone(int stage) { return zone; }

static void DrawSelectSerif(const u8* str, s32 count, s32 x, s32 y, s32 color) {
    if (count) {
        printf("%d %d %d %d\n", x, y - 3, count * 8, 11);
    }
}

static void PortMenu_BoxedCell(s32 x, s32 y, u8 cell, unsigned color) {
    printf("%d %d 10 11\n", x - 1, y);
}

#include "small_save_impl.h"

int main(int argc, char** argv) {
    const int ids[] = {45, 46, 657, 658, 659, 660, 661, 662, 663, 664};
    if (argc != LEN(ids) + 4) {
        return 1;
    }
    g_SaveSummary[0].kind[0] = atoi(argv[1]);
    if (*(argv[2] + 1)) {
        zone = argv[2];
    }
    for (int i = 0; i < LEN(ids); i++) {
        words[ids[i]] = argv[i + 4];
    }
    DrawSmallSave(0, 0, atoi(argv[3]));
    return 0;
}
