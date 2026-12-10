// SPDX-License-Identifier: AGPL-3.0-or-later
// A cheated game never overwrites a clean save (cheat_save.h).
#include <stdio.h>
#include <string.h>
#include "cheat_save.h"

void Psyz_AdjustPath(char* dst, const char* src, int maxlen);

#define MARK 0x44       // MemcardHeader.reserve
#define INFO_NAME 0x200 // SaveInfo.name
#define INFO_CHAR 0x230 // SaveInfo.character
#define HEAD 0x238
#define SLOTS 15

unsigned char g_SaveCheat[2][SLOTS];

int CheatSave_Marked(const void* block) {
    return memcmp((const char*)block + MARK, "CHT", 3) == 0;
}

int CheatSave_Origin(const void* block) {
    int o = ((const unsigned char*)block)[MARK + 3];
    return CheatSave_Marked(block) && o <= SLOTS ? o - 1 : -1;
}

void CheatSave_Set(void* block, int marked, int origin) {
    unsigned char* m = (unsigned char*)block + MARK;
    memset(m, 0, 4);
    if (marked) {
        memcpy(m, "CHT", 3);
        m[3] = origin + 1;
    }
}

static FILE* OpenCard(const char* path) {
    char host[0x200];
    Psyz_AdjustPath(host, path, sizeof(host));
    return fopen(host, "rb");
}

int CheatSave_Exists(const char* path) {
    FILE* f = OpenCard(path);
    if (f) {
        fclose(f);
    }
    return f != NULL;
}

// 1: head holds the start of a game save
static int ReadHead(const char* path, unsigned char* head) {
    FILE* f = OpenCard(path);
    size_t n;
    if (!f) {
        return 0;
    }
    n = fread(head, 1, HEAD, f);
    fclose(f);
    return n == HEAD && head[0] == 'S' && head[1] == 'C';
}

int CheatSave_IsClean(const char* path) {
    unsigned char head[HEAD];
    return ReadHead(path, head) && !CheatSave_Marked(head);
}

int CheatSave_MayWrite(const char* path, const void* block) {
    return !CheatSave_Marked(block) || !CheatSave_IsClean(path);
}

// as MakeMemcardPath (src/save_mgr.h)
static void SlotPath(char* path, int size, int port, const char* id, int slot) {
    char name[24];
    snprintf(name, sizeof(name), "%s", id);
    name[0x10] += slot / 10;
    name[0x11] += slot % 10;
    snprintf(path, size, "bu%d0:%s", port, name);
}

int CheatSave_Slot(int port, const char* id, int slot, const char* name,
                   int character, int canCreate, int* origin) {
    unsigned char head[HEAD];
    char path[32];
    int i, c;

    SlotPath(path, sizeof(path), port, id, slot);
    if (!CheatSave_IsClean(path)) {
        *origin = ReadHead(path, head) ? CheatSave_Origin(head) : -1;
        return slot;
    }
    *origin = slot;
    for (i = 0; i < SLOTS; i++) {
        SlotPath(path, sizeof(path), port, id, i);
        if (ReadHead(path, head) && CheatSave_Origin(head) == slot) {
            memcpy(&c, head + INFO_CHAR, sizeof(c));
            // 8: the letters of a save name
            if (c == character &&
                !strncmp((char*)head + INFO_NAME, name, 8)) {
                return i;
            }
        }
    }
    for (i = 0; canCreate && i < SLOTS; i++) {
        SlotPath(path, sizeof(path), port, id, i);
        if (!CheatSave_Exists(path)) {
            return i;
        }
    }
    return -1;
}
