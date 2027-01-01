// SPDX-License-Identifier: AGPL-3.0-or-later
// Light numbers: how dark each room is and how each kind of light source
// behaves. The built-in values are data/light/light.txt, baked into the
// program; light.txt next to sotn.ini goes over them. The /light page of the
// editor server changes and saves them.
//
//   # scope  what     numbers (more words after them are a comment)
//   *        candle   80 73 18 8 40    the whole game
//   save     room     55 100 60        all save rooms
//   09       room     65 95 35         one stage (hex g_StageId)
//   09:21,34 room     70 95 35         one room (map cell left,top)
//   09:21,34 at:672,1584 120           one source of the room (room px x,y):
//                                      own strength, % of its kind
//
// The room wins over save, save over the stage, the stage over *.
#include <game.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "light_tune.h"

#define PATH "light.txt"
#define MAX_TEXT (1 << 20)
#define MAX_ENTRIES 2048
#define LINE 64 // the longest line written

extern const struct BakedFile g_LightBaked[];
extern const int g_LightBakedCount;

struct Entry {
    // Key(), for TUNE_ONE plus x << 16 | y: its order is the order of the text
    u64 key;
    short v[5], base[5];
    bool hasBase; // a built-in line
};

unsigned char g_LightTuneHere[TUNE_KINDS];
bool g_LightTuneOff;
static struct Entry s_entries[MAX_ENTRIES];
static int s_count;
static bool s_loaded;
static struct {
    u64 id; // 0: empty
    LightTune tune;
} s_cache[4]; // a room slide asks for two rooms by turns
static const char* const s_names[TUNE_WHATS] = {
    "look",    "room",    "candle", "torch",  "lamp",
    "brazier", "tall",    "stick",  "triple", "candelabra",
    "lantern", "crystal", "rose",   "window", "hall",  "portal", "dark",
    "wall"};

int LightTune_What(const char* name) {
    int i;
    for (i = 0; i < TUNE_WHATS; i++) {
        if (!strcmp(name, s_names[i])) {
            return i;
        }
    }
    return -1;
}

const char* LightTune_Name(int what) { return s_names[what]; }

int LightTune_Count(int what) {
    return what == TUNE_ONE ? 1
           : what == TUNE_DARK ? 4
           : what == TUNE_LOOK || what == TUNE_ROOMVAL || what == TUNE_WALL
               ? 3
               : 5;
}

static short Clamp(int what, int i, long v) {
    int lo = 0, hi = 100;
    if (what == TUNE_ONE) {
        hi = 200;
    } else if (what == TUNE_DARK) {
        lo = i == 1; // the lit share of the view: not 0
    } else if (what == TUNE_WALL) {
        if (i == 1) {
            lo = 2; // the depth: P3 knows 16 px
            hi = 16;
        }
    } else if (
        (what == TUNE_ROOMVAL && i == 1) || (what == TUNE_LOOK && i == 2)) {
        hi = 150; // power, all light
    } else if (what >= TUNE_KIND0 && i == 0) {
        hi = 150; // strength
    } else if (what >= TUNE_KIND0 && i == 1) {
        lo = 30; // radius
        hi = 160;
    }
    return v < lo ? lo : v > hi ? hi : v;
}

static u64 Key(int scope, int stage, int left, int top, int what) {
    if (scope < TUNE_STAGE) {
        stage = 0;
    }
    if (scope < TUNE_ROOM) {
        left = top = 0;
    }
    return (u64)(unsigned)(scope << 25 | (stage & 255) << 17 |
                           (left & 63) << 11 | (top & 63) << 5 | what)
           << 32;
}

// the place of key in the sorted entries
static int Find(u64 key) {
    int lo = 0, hi = s_count;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (s_entries[mid].key < key) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo;
}

static bool Has(int i, u64 key) {
    return i < s_count && s_entries[i].key == key;
}

// the ids only: a pointer the light code holds keeps its values
static void Changed(void) {
    int i;
    for (i = 0; i < LEN(s_cache); i++) {
        s_cache[i].id = 0;
    }
}

static void Remove(int i) {
    s_count--;
    memmove(
        &s_entries[i], &s_entries[i + 1], (s_count - i) * sizeof(*s_entries));
}

static bool Put(u64 key, const long* v, bool base) {
    int i = Find(key), k, what = key >> 32 & 31;
    struct Entry* e = &s_entries[i];
    if (!Has(i, key)) {
        if (s_count == MAX_ENTRIES) {
            return false;
        }
        memmove(e + 1, e, (s_count - i) * sizeof(*e));
        memset(e, 0, sizeof(*e));
        e->key = key;
        s_count++;
    }
    for (k = 0; k < LightTune_Count(what); k++) {
        e->v[k] = Clamp(what, k, v[k]);
    }
    if (base) {
        memcpy(e->base, e->v, sizeof(e->v));
        e->hasBase = true;
    }
    Changed();
    return true;
}

// "*", "save", "09" or "09:21,34"
static bool Scope(
    const char* s, int* scope, int* left, int* top, unsigned* stage) {
    int n = 0;
    *stage = *left = *top = 0;
    if (!strcmp(s, "*")) {
        *scope = TUNE_ALL;
    } else if (!strcmp(s, "save")) {
        *scope = TUNE_SAVE;
    } else if (
        sscanf(s, "%2x:%d,%d%n", stage, left, top, &n) == 3 && n && !s[n]) {
        *scope = TUNE_ROOM;
    } else if (sscanf(s, "%2x%n", stage, &n) == 1 && !s[n]) {
        *scope = TUNE_STAGE;
    } else {
        return false;
    }
    return *stage < 256 && *left >= 0 && *left < 64 && *top >= 0 && *top < 64;
}

static void Parse(const char* text, bool base) {
    char line[128], at[16], name[16], *p, *end;
    int n, k, scope, left, top, what, used, x, y;
    unsigned stage;
    long v[5];
    u64 low;
    while (*text) {
        n = strcspn(text, "\n");
        snprintf(line, sizeof(line), "%.*s", n < 127 ? n : 127, text);
        text += n + (text[n] == '\n');
        used = 0;
        if (sscanf(line, " %15s %15s%n", at, name, &used) != 2 ||
            !Scope(at, &scope, &left, &top, &stage)) {
            continue; // comment or bad line
        }
        low = 0;
        n = 0;
        if (sscanf(name, "at:%d,%d%n", &x, &y, &n) == 2 && n && !name[n] &&
            scope == TUNE_ROOM && x >= 0 && x <= 0x7FFF && y >= 0 &&
            y <= 0x7FFF) {
            what = TUNE_ONE;
            low = (unsigned)x << 16 | y;
        } else if ((what = LightTune_What(name)) < 0 ||
                   ((what == TUNE_LOOK || what >= TUNE_DARK) &&
                    scope != TUNE_ALL)) {
            continue;
        }
        for (k = 0, p = line + used; k < LightTune_Count(what); k++, p = end) {
            v[k] = strtol(p, &end, 10);
            if (end == p) {
                break;
            }
        }
        // an older look has no "all light"
        if (what == TUNE_LOOK && k == 2) {
            v[k++] = 100;
        }
        if (k == LightTune_Count(what)) {
            Put(Key(scope, stage, left, top, what) | low, v, base);
        }
    }
}

static void Load(void) {
    char* text;
    FILE* f;
    long len;
    int i;
    if (s_loaded) {
        return;
    }
    s_loaded = true;
    for (i = 0; i < g_LightBakedCount; i++) {
        Parse(g_LightBaked[i].text, true);
    }
    // .tmp alone: the rename of a save failed
    if (!(f = fopen(PATH, "rb")) && !(f = fopen(PATH ".tmp", "rb"))) {
        return;
    }
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (len > 0 && len < MAX_TEXT && (text = calloc(1, len + 1))) {
        len = fread(text, 1, len, f);
        Parse(text, false);
        free(text);
        fprintf(stderr, "[light] %s loaded\n", PATH);
    }
    fclose(f);
}

const LightTune* LightTune_At(int stage, int left, int top, bool save) {
    // the wider scope first: the narrower one goes over it
    static const int order[] = {TUNE_ALL, TUNE_STAGE, TUNE_SAVE, TUNE_ROOM};
    static int next;
    u64 id = (Key(TUNE_ROOM, stage, left, top, 0) >> 32) << 1 | save;
    u64 ones = Key(TUNE_ROOM, stage, left, top, TUNE_ONE);
    const short* v;
    LightTune* t;
    int i, w;
    Load();
    for (i = 0; i < LEN(s_cache); i++) {
        if (s_cache[i].id == id) {
            return &s_cache[i].tune;
        }
    }
    i = next++ % LEN(s_cache);
    s_cache[i].id = id;
    t = &s_cache[i].tune;
    memset(t, 0, sizeof(*t));
    for (w = 0; w < TUNE_WHATS; w++) {
        short* out = w == TUNE_LOOK      ? t->look
                     : w == TUNE_ROOMVAL ? t->room
                     : w == TUNE_DARK    ? t->dark
                     : w == TUNE_WALL    ? t->wall
                                         : t->kind[w - TUNE_KIND0];
        for (i = 0; i < LEN(order); i++) {
            if ((order[i] != TUNE_SAVE || save) &&
                (v = LightTune_Get(order[i], stage, left, top, w))) {
                memcpy(out, v, LightTune_Count(w) * sizeof(*out));
            }
        }
    }
    for (i = Find(ones); i < s_count && s_entries[i].key >> 32 == ones >> 32 &&
                         t->ones < LIGHT_ONES;
         i++) {
        short* out = t->one[t->ones++];
        out[0] = s_entries[i].key >> 16 & 0xFFFF;
        out[1] = s_entries[i].key & 0xFFFF;
        out[2] = s_entries[i].v[0];
    }
    return t;
}

int LightTune_One(const LightTune* t, int x, int y) {
    int i;
    for (i = 0; i < t->ones; i++) {
        if (abs(t->one[i][0] - x) <= 2 && abs(t->one[i][1] - y) <= 2) {
            return t->one[i][2];
        }
    }
    return 100;
}

// the entry of the source at x, y of the room, matched as LightTune_One does;
// -1: none
static int NearOne(int stage, int left, int top, int x, int y) {
    u64 ones = Key(TUNE_ROOM, stage, left, top, TUNE_ONE);
    int i;
    Load();
    for (i = Find(ones); i < s_count && s_entries[i].key >> 32 == ones >> 32;
         i++) {
        if (abs((int)(s_entries[i].key >> 16 & 0xFFFF) - x) <= 2 &&
            abs((int)(s_entries[i].key & 0xFFFF) - y) <= 2) {
            return i;
        }
    }
    return -1;
}

int LightTune_OneBase(int stage, int left, int top, int x, int y) {
    int i = NearOne(stage, left, top, x, y);
    return i >= 0 && s_entries[i].hasBase ? s_entries[i].base[0] : 100;
}

const char* LightTune_SetOne(
    int stage, int left, int top, int x, int y, long v) {
    u64 ones = Key(TUNE_ROOM, stage, left, top, TUNE_ONE);
    int i = NearOne(stage, left, top, x, y), n = 0, k;
    // 100 % with no built-in line says nothing
    if (v == 100 && (i < 0 || !s_entries[i].hasBase)) {
        if (i >= 0) {
            Remove(i);
            Changed();
        }
        return NULL;
    }
    if (i >= 0) {
        return Put(s_entries[i].key, &v, false) ? NULL : "too many values";
    }
    for (k = Find(ones); k < s_count && s_entries[k].key >> 32 == ones >> 32;
         k++) {
        n++;
    }
    return n < LIGHT_ONES && Put(ones | (unsigned)x << 16 | y, &v, false)
               ? NULL
               : "too many values";
}

const short* LightTune_Get(int scope, int stage, int left, int top, int what) {
    u64 key = Key(scope, stage, left, top, what);
    int i;
    Load();
    i = Find(key);
    return Has(i, key) ? s_entries[i].v : NULL;
}

const char* LightTune_Set(
    int scope, int stage, int left, int top, int what, const long* v) {
    Load();
    return Put(Key(scope, stage, left, top, what), v, false)
               ? NULL
               : "too many values";
}

const short* LightTune_Base(int scope, int stage, int left, int top, int what) {
    u64 key = Key(scope, stage, left, top, what);
    int i;
    Load();
    i = Find(key);
    return Has(i, key) && s_entries[i].hasBase ? s_entries[i].base : NULL;
}

// back to the built-in numbers, or away
static void Back(int i) {
    if (s_entries[i].hasBase) {
        memcpy(s_entries[i].v, s_entries[i].base, sizeof(s_entries[i].v));
    } else {
        Remove(i);
    }
    Changed();
}

void LightTune_Reset(int scope, int stage, int left, int top, int what) {
    u64 key = Key(scope, stage, left, top, what);
    int i;
    Load();
    i = Find(key);
    if (Has(i, key)) {
        Back(i);
    }
}

void LightTune_ResetOne(int stage, int left, int top, int x, int y) {
    int i = NearOne(stage, left, top, x, y);
    if (i >= 0) {
        Back(i);
    }
}

// The text of all entries, or only of those that are not built in; *lines gets
// the number of entries written.
static const char* Format(bool changed, int* lines) {
    static char text[(MAX_ENTRIES + 1) * LINE];
    int i, k, n;
    n = sprintf(text, "# scope  what        numbers\n");
    *lines = 0;
    for (i = 0; i < s_count; i++) {
        const struct Entry* e = &s_entries[i];
        unsigned high = e->key >> 32, low = e->key;
        int scope = high >> 25, what = high & 31;
        int stage = high >> 17 & 255;
        char at[16], name[16];
        if (changed && e->hasBase && !memcmp(e->v, e->base, sizeof(e->v))) {
            continue;
        }
        if (scope == TUNE_ALL) {
            strcpy(at, "*");
        } else if (scope == TUNE_SAVE) {
            strcpy(at, "save");
        } else if (scope == TUNE_STAGE) {
            snprintf(at, sizeof(at), "%02X", stage);
        } else {
            snprintf(at, sizeof(at), "%02X:%d,%d", stage, high >> 11 & 63,
                     high >> 5 & 63);
        }
        if (what == TUNE_ONE) {
            snprintf(name, sizeof(name), "at:%u,%u", low >> 16, low & 0xFFFF);
        }
        n += sprintf(text + n, "%-8s %-11s", at,
                     what == TUNE_ONE ? name : s_names[what]);
        for (k = 0; k < LightTune_Count(what); k++) {
            n += sprintf(text + n, " %d", e->v[k]);
        }
        n += sprintf(text + n, "\n");
        ++*lines;
    }
    return text;
}

const char* LightTune_Text(void) {
    int lines;
    Load();
    return Format(false, &lines);
}

const char* LightTune_Save(void) {
    const char* text;
    int lines;
    size_t len;
    FILE* f;
    Load();
    text = Format(true, &lines);
    if (!lines) {
        remove(PATH ".tmp");
        remove(PATH);
        return NULL;
    }
    len = strlen(text);
    f = fopen(PATH ".tmp", "wb");
    if (!f || fwrite(text, 1, len, f) != len) {
        if (f) {
            fclose(f);
        }
        return "can not write the file";
    }
    if (fclose(f) != 0) {
        return "can not write the file";
    }
    remove(PATH); // rename over a file fails on some file systems
    if (rename(PATH ".tmp", PATH) != 0) {
        return "can not rename the file";
    }
    return NULL;
}
