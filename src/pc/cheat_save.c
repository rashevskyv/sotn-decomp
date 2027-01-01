// SPDX-License-Identifier: AGPL-3.0-or-later
// A cheated game never overwrites a clean save (cheat_save.h).
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "cheat_save.h"

void Psyz_AdjustPath(char* dst, const char* src, int maxlen);

#define MARK 0x44       // MemcardHeader.reserve
#define INFO_NAME 0x200 // SaveInfo.name
#define INFO_CHAR 0x230 // SaveInfo.character
#define HEAD 0x238
#define SLOTS 15
#define DATE (MARK + 4)
#define COAT (MARK + 12) // "RS" 1: Richter wears the Saturn coat
#define LAST_LOAD "lastload.bin" // LastLoad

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

void RicCoat_Set(void* block, int on) {
    unsigned char* m = (unsigned char*)block + COAT;
    memset(m, 0, 3);
    if (on) {
        memcpy(m, "RS\1", 3);
    }
}

int RicCoat_Get(const void* block) {
    return memcmp((const char*)block + COAT, "RS\1", 3) == 0;
}

char g_SaveDate[2][SLOTS][17];

void SaveDate_Set(void* block) {
    unsigned char* d = (unsigned char*)block + DATE;
    time_t now = time(NULL);
    const struct tm* t = localtime(&now);
    memset(d, 0, 8);
    if (t) {
        const int year = t->tm_year + 1900;
        memcpy(d, "DT", 2);
        d[2] = year & 0xFF;
        d[3] = year >> 8;
        d[4] = t->tm_mon + 1;
        d[5] = t->tm_mday;
        d[6] = t->tm_hour;
        d[7] = t->tm_min;
    }
}

long long g_SaveKey[2][SLOTS];
unsigned char g_SaveLoaded[2][SLOTS];

long long SaveDate_Key(const void* block) {
    const unsigned char* d = (const unsigned char*)block + DATE;
    char text[17];
    SaveDate_Text(block, text);
    if (!text[0]) {
        return 0;
    }
    return (d[2] | d[3] << 8) * 100000000LL + d[4] * 1000000 + d[5] * 10000 +
           d[6] * 100 + d[7];
}

void SaveDate_Text(const void* block, char* out) {
    const unsigned char* d = (const unsigned char*)block + DATE;
    const int year = d[2] | d[3] << 8;
    out[0] = 0;
    if (!memcmp(d, "DT", 2) && year < 10000 && d[4] >= 1 && d[4] <= 12 &&
        d[5] >= 1 && d[5] <= 31 && d[6] < 24 && d[7] < 60) {
        snprintf(out, 17, "%02d.%02d.%04d %02d:%02d", d[5], d[4], year, d[6],
                 d[7]);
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

// The side file of the load times; the card is never written on a load.
typedef struct {
    int last;                   // port * 15 + block of the last load or save
    long long save[2 * SLOTS]; // the date of the save that was loaded
    long long load[2 * SLOTS]; // when; 0: not loaded since it was saved
} LastLoad;

static LastLoad ReadLoads(void) {
    LastLoad l;
    FILE* f = fopen(LAST_LOAD, "rb");
    if (!f || fread(&l, sizeof(l), 1, f) != 1) {
        memset(&l, 0, sizeof(l));
        l.last = -1;
    }
    if (f) {
        fclose(f);
    }
    return l;
}

static void WriteLoads(const LastLoad* l) {
    FILE* f = fopen(LAST_LOAD, "wb");
    if (f) {
        fwrite(l, sizeof(*l), 1, f);
        fclose(f);
    }
}

void SaveLast_Set(int port, const char* id, int block) {
    unsigned char head[HEAD], now[HEAD] = {0};
    char path[32];
    LastLoad l = ReadLoads();
    const int i = port * SLOTS + block;
    SlotPath(path, sizeof(path), port, id, block);
    if (!ReadHead(path, head)) {
        return;
    }
    SaveDate_Set(now);
    l.last = i;
    l.save[i] = SaveDate_Key(head);
    l.load[i] = SaveDate_Key(now);
    WriteLoads(&l);
}

void SaveLast_Saved(int port, int block) {
    LastLoad l = ReadLoads();
    l.last = port * SLOTS + block;
    l.load[l.last] = 0;
    WriteLoads(&l);
}

void SaveLast_Drop(int port, int block) {
    LastLoad l = ReadLoads();
    l.load[port * SLOTS + block] = 0;
    WriteLoads(&l);
}

int SaveLast_Get(void) { return ReadLoads().last; }

int SaveLast_Apply(int port, int block, char* date, long long* key) {
    const LastLoad l = ReadLoads();
    const int i = port * SLOTS + block;
    const long long t = l.load[i];
    if (!t || l.save[i] != *key) {
        return 0;
    }
    snprintf(date, 17, "%02d.%02d.%04d %02d:%02d", (int)(t / 10000 % 100),
             (int)(t / 1000000 % 100), (int)(t / 100000000 % 10000),
             (int)(t / 100 % 100), (int)(t % 100));
    *key = t;
    return 1;
}

// The Game Over checkpoint, port * 15 + block: the file of this playthrough's
// last save, else the file it was loaded from. -1: a new game, neither yet.
static int s_Checkpoint = -1;

void SaveCheckpoint_Set(int port, int block) {
    s_Checkpoint = port < 0 || block < 0 ? -1 : port * SLOTS + block;
}

int SaveRetry_Read(const char* id, void* block, int* port, int* slot) {
    char path[32];
    int best = s_Checkpoint, i;
    FILE* f;
    if (best < 0) {
        return 0;
    }
    SlotPath(path, sizeof(path), best / SLOTS, id, best % SLOTS);
    f = OpenCard(path);
    if (!f) {
        return 0;
    }
    i = fread(block, 1, 8192, f) == 8192;
    fclose(f);
    if (!i) {
        return 0;
    }
    *port = best / SLOTS;
    *slot = best % SLOTS;
    return 1;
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
