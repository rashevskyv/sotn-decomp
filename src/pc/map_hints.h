// SPDX-License-Identifier: AGPL-3.0-or-later
// Map screenshot hints: pins on the full map, each with a small picture.
// Pure C99 core: no SDL, GL or game headers.
#ifndef SOTN_MAP_HINTS_H
#define SOTN_MAP_HINTS_H

#include "full_map.h"
#include "minimap.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

enum {
    MAP_HINTS_ID_MAX = 999999, MAP_HINTS_ASPECT_MAX = 4096,
    MAP_HINTS_MAX = 48, MAP_HINTS_KINDS = 4, MAP_HINTS_CELLS = 64,
    MAP_HINTS_PIC_W = 432, MAP_HINTS_PIC_H = 240, MAP_HINTS_FIELDS = 15,
};

typedef struct MapHint {
    int id, inverted, cx, cy, px, py, stage, room, kind, w, h;
    int aspect_w, aspect_h;
    long long game_time, wall_time;
} MapHint;

typedef struct MapHintSet {
    MapHint hint[MAP_HINTS_MAX];
    int count, next_id;
} MapHintSet;

// "<character>_<16 hex digits>" from the 8 name bytes. 0 if out is too small.
static inline int MapHints_FolderKey(
    char* out, int size, const char* character, const unsigned char name[8]) {
    int n = snprintf(out, size > 0 ? (size_t)size : 0, "%s_", character);
    if (n < 0 || n + 17 > size) {
        return 0;
    }
    for (int i = 0; i < 8; i++) {
        snprintf(out + n + i * 2, 3, "%02x", name[i]);
    }
    return 1;
}

// The folder of a playthrough. An id of zeros (a save made before the ids) has
// the old folder of its character and name. 0 if out is too small.
static inline int MapHints_Folder(
    char* out, int size, const char* character, const unsigned char name[8],
    const unsigned char id[8]) {
    static const unsigned char none[8];
    char key[40];
    int has = memcmp(id, none, 8) != 0;
    if (!MapHints_FolderKey(
            key, sizeof(key), has ? "id" : character, has ? id : name)) {
        return 0;
    }
    int n = snprintf(out, size > 0 ? (size_t)size : 0, "hints/%s", key);
    return n >= 0 && n < size;
}

#define MAP_HINTS_HEADER "SOTNHINTS 1"

static inline int MapHints_FormatLine(char* out, int size, const MapHint* h) {
    return snprintf(out, size > 0 ? (size_t)size : 0,
                    "pin %d %d %d %d %d %d %d %d %d %d %d %d %d %lld %lld",
                    h->id, h->inverted, h->cx, h->cy, h->px, h->py, h->stage,
                    h->room, h->kind, h->w, h->h, h->aspect_w, h->aspect_h,
                    h->game_time, h->wall_time);
}

static inline int MapHints_InRange(int v, int lo, int hi) {
    return v >= lo && v <= hi;
}

// 1 and fills *h if the line is a valid pin, else 0 and *h is not changed.
static inline int MapHints_ParseLine(const char* line, MapHint* h) {
    long long v[MAP_HINTS_FIELDS];
    if (strncmp(line, "pin", 3) != 0) {
        return 0;
    }
    line += 3;
    for (int i = 0; i < MAP_HINTS_FIELDS; i++) {
        // Never let a short record borrow fields from the next line.
        if (*line != ' ' && *line != '\t') {
            return 0;
        }
        line += strspn(line, " \t");
        if (*line < '0' || *line > '9') {
            return 0;
        }
        char* end;
        errno = 0;
        v[i] = strtoll(line, &end, 10);
        if (errno == ERANGE || (i < 13 && v[i] > INT_MAX)) {
            return 0;
        }
        line = end;
    }
    line += strspn(line, " \t");
    if (*line && *line != '\n' && *line != '\r') {
        return 0;
    }
    MapHint t = {v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7],
                 v[8], v[9], v[10], v[11], v[12], v[13], v[14]};
    if (t.id > MAP_HINTS_ID_MAX || !MapHints_InRange(t.inverted, 0, 1) ||
        !MapHints_InRange(t.cx, 0, MAP_HINTS_CELLS - 1) ||
        !MapHints_InRange(t.cy, 0, MAP_HINTS_CELLS - 1) ||
        !MapHints_InRange(t.px, 0, 255) || !MapHints_InRange(t.py, 0, 255) ||
        !MapHints_InRange(t.kind, 0, MAP_HINTS_KINDS - 1) ||
        !MapHints_InRange(t.w, 1, MAP_HINTS_PIC_W) ||
        !MapHints_InRange(t.h, 1, MAP_HINTS_PIC_H) || t.aspect_w < 1 ||
        t.aspect_h < 1 || t.aspect_w > MAP_HINTS_ASPECT_MAX ||
        t.aspect_h > MAP_HINTS_ASPECT_MAX) {
        return 0;
    }
    *h = t;
    return 1;
}

// Adds the pin and returns its id, or -1 when the set is full or ids run out.
static inline int MapHints_Add(MapHintSet* s, const MapHint* h) {
    if (s->count >= MAP_HINTS_MAX || s->next_id > MAP_HINTS_ID_MAX) {
        return -1;
    }
    s->hint[s->count] = *h;
    s->hint[s->count].id = s->next_id++;
    return s->hint[s->count++].id;
}

static inline int MapHints_Remove(MapHintSet* s, int id) {
    for (int i = 0; i < s->count; i++) {
        if (s->hint[i].id == id) {
            memmove(&s->hint[i], &s->hint[i + 1],
                    (size_t)(s->count - i - 1) * sizeof(MapHint));
            s->count--;
            return 1;
        }
    }
    return 0;
}

// One hint per map cell. The cell key is (inverted, cx, cy): the same cell of
// the same castle. The stage, room and pixel position do not count.
static inline int MapHints_SameCell(const MapHint* a, const MapHint* b) {
    return a->inverted == b->inverted && a->cx == b->cx && a->cy == b->cy;
}

// Removes every pin in the cell of *c except the pin keep (an id, -1: none).
// Returns how many were removed.
static inline int MapHints_RemoveCell(MapHintSet* s, const MapHint* c, int keep) {
    int n = 0;
    for (int i = s->count - 1; i >= 0; i--) {
        if (s->hint[i].id != keep && MapHints_SameCell(&s->hint[i], c)) {
            memmove(&s->hint[i], &s->hint[i + 1],
                    (size_t)(s->count - i - 1) * sizeof(MapHint));
            s->count--;
            n++;
        }
    }
    return n;
}

static inline int MapHints_PicName(char* out, int size, int id) {
    return MapHints_InRange(id, 0, MAP_HINTS_ID_MAX) && size >= 11 &&
           snprintf(out, size, "%06d.png", id) == 10;
}

// Loads a whole file text. Needs the header line; bad lines are skipped.
// Returns the number of pins kept, or -1 if the header is missing.
static inline int MapHints_Load(MapHintSet* s, const char* text) {
    size_t hl = strlen(MAP_HINTS_HEADER);
    const char* p;
    memset(s, 0, sizeof(*s));
    if (strncmp(text, MAP_HINTS_HEADER, hl) != 0 ||
        (text[hl] != 0 && text[hl] != 10 && text[hl] != 13)) {
        return -1;
    }
    p = strchr(text, '\n');
    if (p && strncmp(p + 1, "next ", 5) == 0 && p[6] >= '0' && p[6] <= '9') {
        char* end;
        long n = strtol(p + 6, &end, 10);
        if (n <= MAP_HINTS_ID_MAX + 1 && (!*end || *end == '\r' || *end == '\n')) {
            s->next_id = (int)n;
        }
    }
    for (; p && s->count < MAP_HINTS_MAX;
         p = strchr(p + 1, 10)) {
        MapHint h;
        if (MapHints_ParseLine(p + 1, &h)) {
            int i = 0;
            while (i < s->count && s->hint[i].id != h.id) {
                i++;
            }
            if (i < s->count) {
                continue;
            }
            s->hint[s->count++] = h;
            if (h.id >= s->next_id) {
                s->next_id = h.id + 1;
            }
        }
    }
    // Old data may hold several pins in one cell: the last one saved stays.
    for (int i = s->count - 1; i > 0; i--) {
        MapHint keep = s->hint[i];
        i -= MapHints_RemoveCell(s, &keep, keep.id);
    }
    return s->count;
}

static inline int MapHints_FormatFile(const MapHintSet* s, FILE* f) {
    if (fprintf(f, MAP_HINTS_HEADER "\nnext %d\n", s->next_id) < 0) {
        return 0;
    }
    for (int i = 0; i < s->count; i++) {
        char line[256];
        int n = MapHints_FormatLine(line, sizeof(line), &s->hint[i]);
        if (n < 0 || n >= (int)sizeof(line) || fprintf(f, "%s\n", line) < 0) {
            return 0;
        }
    }
    return 1;
}

// 1: loaded or missing, 0: invalid data, -1: I/O error. Never replace an
// unreadable file with the empty set.
static inline int MapHints_ReadFile(MapHintSet* s, const char* path) {
    char text[16384 + 1];
    memset(s, 0, sizeof(*s));
    FILE* f = fopen(path, "rb");
    if (!f) {
        return errno == ENOENT ? 1 : -1;
    }
    size_t n = fread(text, 1, sizeof(text) - 1, f);
    int error = ferror(f);
    if (fclose(f) || error) {
        return -1;
    }
    if (n == sizeof(text) - 1 || memchr(text, 0, n)) {
        return 0;
    }
    text[n] = 0;
    return MapHints_Load(s, text) >= 0;
}

static inline int MapHints_WriteFile(const MapHintSet* s, const char* dir) {
    char tmp[256], path[256], old[256];
    if (strlen(dir) + sizeof("/index.tmp") > sizeof(tmp)) {
        return 0;
    }
    snprintf(tmp, sizeof(tmp), "%s/index.tmp", dir);
    snprintf(path, sizeof(path), "%s/index.txt", dir);
    FILE* f = fopen(tmp, "wb");
    if (!f) {
        return 0;
    }
    int ok = MapHints_FormatFile(s, f) && !fflush(f) && !ferror(f);
    if (fclose(f) || !ok) {
        remove(tmp);
        return 0;
    }
    if (!rename(tmp, path)) {
        return 1;
    }
    // FAT may refuse replacement. Move the old file aside so a failed
    // second rename cannot discard it.
    if (errno == EEXIST || errno == EACCES) {
        snprintf(old, sizeof(old), "%s/index.bak", dir);
        if (!rename(path, old)) {
            if (!rename(tmp, path)) {
                remove(old);
                return 1;
            }
            rename(old, path);
        }
    }
    remove(tmp);
    return 0;
}

// 1 if the file is copied or there is none. Never replaces a file.
static inline int MapHints_CopyFile(const char* from, const char* to) {
    FILE* have = fopen(to, "rb");
    if (have) {
        return !fclose(have);
    }
    FILE* in = fopen(from, "rb");
    if (!in) {
        return errno == ENOENT;
    }
    FILE* out = fopen(to, "wb");
    char block[4096];
    size_t n;
    int ok = out != NULL;
    while (ok && (n = fread(block, 1, sizeof(block), in)) > 0) {
        ok = fwrite(block, 1, n, out) == n;
    }
    ok = ok && !ferror(in);
    fclose(in);
    if (out && (fclose(out) || !ok)) {
        remove(to);
        ok = 0;
    }
    return ok;
}

// The pictures of the pins, then the index, into the existing folder to.
// from stays as it is.
static inline int MapHints_CopyFolder(
    const MapHintSet* s, const char* from, const char* to) {
    for (int i = 0; i < s->count; i++) {
        char name[16], a[256], b[256];
        if (!MapHints_PicName(name, sizeof(name), s->hint[i].id) ||
            snprintf(a, sizeof(a), "%s/%s", from, name) >= (int)sizeof(a) ||
            snprintf(b, sizeof(b), "%s/%s", to, name) >= (int)sizeof(b) ||
            !MapHints_CopyFile(a, b)) {
            return 0;
        }
    }
    return MapHints_WriteFile(s, to);
}

// A pin shows in its own castle, on a cell the player has visited. castleMap:
// g_CastleMap; the bit of a bought map does not count.
static inline int MapHints_Shown(
    const MapHint* h, int inverted, const unsigned char* castleMap) {
    return h->inverted == inverted &&
           (Minimap_CellBits(castleMap + (inverted ? 0x400 : 0), h->cx, h->cy) &
            1);
}

static inline int MapHints_Before(const MapHint* a, const MapHint* b) {
    if (a->cy != b->cy) {
        return a->cy < b->cy;
    }
    return a->cx != b->cx ? a->cx < b->cx : a->id < b->id;
}

// The id of the pin after (direction > 0) or before (< 0) the pin current,
// among the shown pins, sorted by cy, cx, id. It wraps around.
// An unknown current starts at the first (or last) pin. -1 if none.
static inline int MapHints_Next(
    const MapHintSet* s, int current, int direction, int inverted,
    const unsigned char* castleMap) {
    const MapHint *cur = 0, *first = 0, *last = 0, *best = 0;
    for (int i = 0; i < s->count; i++) {
        if (s->hint[i].id == current &&
            MapHints_Shown(&s->hint[i], inverted, castleMap)) {
            cur = &s->hint[i];
        }
    }
    for (int i = 0; i < s->count; i++) {
        const MapHint* h = &s->hint[i];
        if (!MapHints_Shown(h, inverted, castleMap)) {
            continue;
        }
        if (!first || MapHints_Before(h, first)) {
            first = h;
        }
        if (!last || MapHints_Before(last, h)) {
            last = h;
        }
        if (cur && direction > 0 && MapHints_Before(cur, h) &&
            (!best || MapHints_Before(h, best))) {
            best = h;
        }
        if (cur && direction <= 0 && MapHints_Before(h, cur) &&
            (!best || MapHints_Before(best, h))) {
            best = h;
        }
    }
    if (!best) {
        best = direction > 0 ? first : last;
    }
    return best ? best->id : -1;
}

// The pin square on the 256x240 map frame. 0 if it is not fully inside the
// clip, or if the pin belongs to the other castle.
static inline int MapHints_PinRect(
    const FullMapView* v, const MapHint* h, int* x, int* y, int* size) {
    int s = 5 * v->scale;
    int px = FullMap_Point(v, FullMap_RoomX(h->cx, h->inverted), 0) - s / 2;
    int py = FullMap_Point(v, FullMap_RoomY(h->cy, h->inverted), 1) - s / 2;
    *x = px;
    *y = py;
    *size = s;
    return h->inverted == v->inverted && px >= FULL_MAP_CLIP_INSET &&
           py >= FULL_MAP_CLIP_INSET &&
           px + s <= FULL_MAP_W - FULL_MAP_CLIP_INSET &&
           py + s <= FULL_MAP_H - FULL_MAP_CLIP_INSET;
}

// The size of the GPU copy of a w x h frame: at most 432x240, aspect kept.
static inline int MapHints_FitPicture(int w, int h, int* ow, int* oh) {
    if (w < 1 || h < 1) {
        return 0;
    }
    *oh = h < MAP_HINTS_PIC_H ? h : MAP_HINTS_PIC_H;
    *ow = (int)(((long long)w * *oh + h / 2) / h);
    if (*ow > MAP_HINTS_PIC_W) {
        *ow = MAP_HINTS_PIC_W;
        *oh = (int)((long long)h * MAP_HINTS_PIC_W / w);
    }
    return *ow > 0 && *oh > 0;
}

// Box filter with an integer factor: at least h/240 (rounded up, so the result
// is at most 240 high), more if the result would be wider than 432.
// rgb: 3 bytes per pixel, top row first. out: room for 432*240*4 bytes.
static inline int MapHints_Shrink(const unsigned char* rgb, int w, int h,
                                  unsigned char* out, int* ow, int* oh) {
    int f = (h + MAP_HINTS_PIC_H - 1) / MAP_HINTS_PIC_H;
    if (f < 1) {
        f = 1;
    }
    while (w / f > MAP_HINTS_PIC_W) {
        f++;
    }
    *ow = w / f;
    *oh = h / f;
    if (*ow < 1 || *oh < 1) {
        return 0;
    }
    for (int y = 0; y < *oh; y++) {
        for (int x = 0; x < *ow; x++) {
            long sum[3] = {0, 0, 0};
            for (int j = 0; j < f; j++) {
                for (int i = 0; i < f; i++) {
                    const unsigned char* p =
                        rgb + ((y * f + j) * w + x * f + i) * 3;
                    sum[0] += p[0];
                    sum[1] += p[1];
                    sum[2] += p[2];
                }
            }
            unsigned char* o = out + (y * *ow + x) * 4;
            o[0] = (unsigned char)(sum[0] / (f * f));
            o[1] = (unsigned char)(sum[1] / (f * f));
            o[2] = (unsigned char)(sum[2] / (f * f));
            o[3] = 255;
        }
    }
    return 1;
}

static inline int MapHints_Gcd(int a, int b) {
    while (b) {
        int r = a % b;
        a = b;
        b = r;
    }
    return a;
}

// The viewer in the view box x0,y0..x1,y1 (exclusive right/bottom): the picture
// on top, a caption line, then the hint bar at the bottom (both line_h high).
// The picture keeps aspect_w:aspect_h, is as big as fits, in whole multiples of
// aspect_w x aspect_h when it can, and is centred. rect = x, y, w, h.
static inline int MapHints_ViewerLayout(
    int x0, int y0, int x1, int y1, int line_h, int aspect_w, int aspect_h,
    int rect[4], int* caption_y, int* bar_y) {
    int by = y1 - line_h, cy = by - line_h;
    int aw = x1 - x0, ah = cy - y0, w, h, k;
    *bar_y = by;
    *caption_y = cy;
    rect[0] = rect[1] = rect[2] = rect[3] = 0;
    if (aw < 1 || ah < 1 || aspect_w < 1 || aspect_h < 1) {
        return 0;
    }
    int gcd = MapHints_Gcd(aspect_w, aspect_h);
    aspect_w /= gcd;
    aspect_h /= gcd;
    k = aw / aspect_w < ah / aspect_h ? aw / aspect_w : ah / aspect_h;
    if (k >= 1) {
        w = aspect_w * k;
        h = aspect_h * k;
    } else if ((long long)aw * aspect_h <= (long long)ah * aspect_w) { // tiny view: exact fit
        w = aw;
        h = (long long)aw * aspect_h / aspect_w;
    } else {
        h = ah;
        w = (long long)ah * aspect_w / aspect_h;
    }
    if (w < 1 || h < 1) {
        return 0;
    }
    rect[0] = x0 + (aw - w) / 2;
    rect[1] = y0 + (ah - h) / 2;
    rect[2] = w;
    rect[3] = h;
    return 1;
}

// The preview of the selected pin: the top left ninth of the view box (a third
// of its width by a third of its height), aspect kept. rect = x, y, w, h.
static inline int MapHints_PreviewRect(
    int x0, int y0, int x1, int y1, int aspect_w, int aspect_h, int rect[4]) {
    int w = (x1 - x0) / 3, h = (y1 - y0) / 3;
    if (w < 1 || h < 1 || aspect_w < 1 || aspect_h < 1) {
        return 0;
    }
    if ((long long)w * aspect_h <= (long long)h * aspect_w) {
        h = (long long)w * aspect_h / aspect_w;
    } else {
        w = (long long)h * aspect_w / aspect_h;
    }
    rect[0] = x0 + 2;
    rect[1] = y0 + 2;
    rect[2] = w;
    rect[3] = h;
    return w > 0 && h > 0;
}

#ifdef PLATFORM_PSYZ
enum {
    MAP_HINT_W_BASE = 720,
    MAP_HINT_SAVED = MAP_HINT_W_BASE, MAP_HINT_FULL, MAP_HINT_NO_MAP,
    MAP_HINT_FAILED, MAP_HINT_HINT, MAP_HINT_VIEW, MAP_HINT_NEW,
    MAP_HINT_DELETE, MAP_HINT_ASK, MAP_HINT_CLOSE, MAP_HINT_CANCEL,
};
typedef struct {
    int word;
    const char* message;
} MapHintNotice;

typedef struct {
    const MapHint* pin;
    int number, total;
    bool open, ask, can_set; // can_set: a room picture waits
} MapHintView;

int MapHints_MapStep(void);
void MapHints_MapOpening(bool clean);
bool MapHints_Quiet(void);
void MapHints_UncoverPin(int right, int bottom);
bool MapHints_Busy(void);
void MapHints_DrawMap(void);
void MapHints_Follow(void); // the map zoomed: keep the selected pin in view
const MapHintView* MapHints_View(void);
const MapHintSet* MapHints_All(void); // every pin of this playthrough
void MapHints_SetPictureRect(int x, int y, int w, int h);
bool MapHints_PictureReady(void); // false while its thread decodes
void MapHints_OnFrame(void);
void MapHints_Request(void);
void MapHints_CheckHotkey(void);
const MapHintNotice* MapHints_Notice(void);
#endif

#endif
