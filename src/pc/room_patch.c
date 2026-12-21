// SPDX-License-Identifier: AGPL-3.0-or-later
// Room patch: tile edits of room layers. The browser build makes them live
// (docs/WEBDEV.md, webdev.tile.set) and exports them; every build loads
// room_patch.json next to sotn.ini, so a live tweak can become permanent.
// Unlike the apron (apron.c, graphics only) a patch changes the room layer
// itself: the collision follows the tile.
//
//   {"format": "sotn-room-patch", "version": 2,
//    "tiles": [[stage, layer, bg, tx, ty, tile, was], ...],
//    "entities": [[stage, layer, op, id, params, x, y, nx, ny], ...]}
//
//   stage   the StageId number (g_StageId)
//   layer   the room layer index (the LoadRoomLayer argument)
//   bg      0: the foreground layer, 1: the first background layer
//   tx, ty  the cell, in tiles of that layer
//   tile    the new tile
//   was     the stock tile; a cell that holds another value is left alone
//           (the room data changed since the patch was made)
//
//   op      0: move the entry to nx, ny; 1: add a copy of it at nx, ny;
//           2: delete it (nx, ny are 0)
//   id, params, x, y   the entry of the room's entity list that the row
//           means (room pixels). No such entry: the row is left out.
//   nx, ny  room pixels, inside the room
//
// Version 1 had no entity rows that a build reads (its "entities" held
// objects: they are skipped). "tiles" must be there; "entities" may miss.
//
// Two tables: the built-in rows (room_patch_builtin.h, made by
// tools/gen_room_patch.py from data/patches/, sotn.ini room_patch_builtin)
// and the rows of room_patch.json or of the browser page. The built-in rows
// go first; the keys of the other rows (was; id, params, x, y) mean the room
// after them. The tile rows write into the loaded layer, which can be the
// stock data in memory: the built-in tiles stay there until the stage loads
// again. So sotn.ini room_patch_builtin is read once at start (RoomPatch_Load)
// and a change at run time acts after a restart. The entity rows give
// InitRoomEntities a changed copy of the lists and write nothing into the
// stock lists. docs/WEBDEV_TRANSFER.md.
//
// A stitched room (room_stitch) has merged layers: no patch there.
// The edits join the replay fingerprint (RoomPatch_Hash).
#include <game.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    s16 stage, layer, tx, ty;
    u16 tile, was;
    u8 bg;
} Edit;

enum { ENT_MOVE, ENT_ADD, ENT_DELETE };
typedef struct {
    s16 stage, layer;
    u16 id, params;
    s16 x, y, nx, ny;
    u8 op;
    // The place of the entry of this row in the lists of the room on screen
    // (RoomPatch_EntEdit finds the row of a new entity by it): -1: none.
    s16 lx, ly;
} Ent;

int g_RoomPatchBuiltin = 1; // sotn.ini room_patch_builtin
static int s_builtin = 1;   // its value at start: the built-in tiles cannot be taken back

#ifndef ROOM_PATCH_BUILTIN_TILES // room_patch_test.c bakes its own rows
#include "room_patch_builtin.h"
#endif
#define T(stage, layer, bg, tx, ty, tile, was)                                 \
    {stage, layer, tx, ty, tile, was, bg},
#define E(stage, layer, op, id, params, x, y, nx, ny)                          \
    {stage, layer, id, params, x, y, nx, ny, op, -1, -1},
// one more row at the end: a table may not be empty
static const Edit s_baseEdits[] = {ROOM_PATCH_BUILTIN_TILES(T){0}};
static const Ent s_baseEnts[] = {ROOM_PATCH_BUILTIN_ENTS(E){0}};
#undef T
#undef E
#define ROWS(a) ((int)(sizeof(a) / sizeof(*(a))))
#define BASE_EDITS (s_builtin ? ROWS(s_baseEdits) - 1 : 0)
#define BASE_ENTS (s_builtin ? ROWS(s_baseEnts) - 1 : 0)

#define MAX_EDITS 4096
#define MAX_ENTS 1024
static Edit s_edits[MAX_EDITS];
static Ent s_ents[MAX_ENTS];
static int s_count, s_entCount;
static int s_layer = -1; // the room layer on screen, -1: none or stitched
static int s_loads;      // the lists of a room were made this many times
// The list entry that made each live entity (its place: after all rows),
// for RoomPatch_EntEdit. Forgotten when the rows change under the room
// (RoomPatch_Parse, RoomPatch_Clear): the next load of the room sets it.
#define SLOTS 256 // TOTAL_ENTITY_COUNT
static struct {
    u16 id, params;
    s16 x, y;
    bool known;
    bool fresh; // x, y: the place of the list entry (the page did not move it)
} s_org[SLOTS];

static u16* Cell(int bg, int tx, int ty) {
    u16* p = bg ? g_BgLayers[0].layout : g_Tilemap.fg;
    int w = (bg ? g_BgLayers[0].w : g_Tilemap.hSize) * 16;
    int h = (bg ? g_BgLayers[0].h : g_Tilemap.vSize) * 16;
    if (!p || tx < 0 || ty < 0 || tx >= w || ty >= h) {
        return NULL;
    }
    return &p[ty * w + tx];
}

static void ApplyRows(const Edit* e, int count) {
    for (; count > 0; count--, e++) {
        u16* c;
        if (e->stage != g_StageId || e->layer != s_layer) {
            continue;
        }
        c = Cell(e->bg, e->tx, e->ty);
        if (c && *c == e->was) {
            *c = e->tile;
        }
    }
}

static void Apply(void) {
    if (s_layer >= 0) {
        ApplyRows(s_baseEdits, BASE_EDITS);
        ApplyRows(s_edits, s_count);
    }
}

// Finds a key ("\"tiles\""): the word, a colon, then the bracket of the
// list. Returns the bracket, NULL: no such key.
static const char* FindList(const char* text, const char* key) {
    const char* p = text;
    while ((p = strstr(p, key)) != NULL) {
        p += strlen(key);
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
            p++;
        }
        if (*p++ != ':') {
            continue;
        }
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
            p++;
        }
        if (*p == '[') {
            return p;
        }
    }
    return NULL;
}

static bool InRange(long v, long hi) { return v >= 0 && v <= hi; }

// A row with a value out of range is dropped, and a row over the list size.
static void AddTile(const long* v) {
    if (s_count < MAX_EDITS && InRange(v[0], 0x7FFF) && InRange(v[1], 0x7FFF) &&
        InRange(v[3], 0x7FFF) && InRange(v[4], 0x7FFF) &&
        InRange(v[5], 0xFFFF) && InRange(v[6], 0xFFFF)) {
        Edit* e = &s_edits[s_count++];
        e->stage = v[0], e->layer = v[1], e->bg = v[2] != 0;
        e->tx = v[3], e->ty = v[4], e->tile = v[5], e->was = v[6];
    }
}

// Places stay under 0x8000: the game reads a list place as s16, and 0xFFFE
// and 0xFFFF end a list. An id is 10 bits (the other bits are flags).
static void AddEnt(const long* v) {
    if (s_entCount < MAX_ENTS && InRange(v[0], 0x7FFF) &&
        InRange(v[1], 0x7FFF) && InRange(v[2], ENT_DELETE) &&
        v[3] != 0 && InRange(v[3], 0x3FF) && InRange(v[4], 0xFFFF) &&
        InRange(v[5], 0x7FFF) && InRange(v[6], 0x7FFF) &&
        InRange(v[7], 0x7FFF) && InRange(v[8], 0x7FFF)) {
        Ent* e = &s_ents[s_entCount++];
        e->lx = e->ly = -1;
        e->stage = v[0], e->layer = v[1], e->op = v[2];
        e->id = v[3], e->params = v[4];
        e->x = v[5], e->y = v[6], e->nx = v[7], e->ny = v[8];
    }
}

// Reads the rows of a list (p: its bracket). A second level of brackets
// holds the `width` numbers of a row; a row of another length is dropped.
static void ReadRows(const char* p, int width, void (*add)(const long* v)) {
    long v[9];
    int depth = 0, n = 0;
    for (; *p; p++) {
        if (*p == '"') { // a string: its brackets and minus signs are no data
            for (p++; *p && *p != '"'; p++) {
                p += *p == '\\' && p[1];
            }
            if (!*p) {
                break;
            }
        } else if (*p == '[') {
            depth++;
            n = 0;
        } else if (*p == ']') {
            if (depth == 2 && n == width) {
                add(v);
            }
            if (--depth == 0) {
                break;
            }
        } else if (depth == 2 && (*p == '-' || (*p >= '0' && *p <= '9'))) {
            char* end;
            long x = strtol(p, &end, 10);
            if (end == p) { // a bare '-'
                continue;
            }
            if (n < width) {
                v[n] = x;
            }
            n++;
            p = end - 1;
        }
    }
}

// Reads the rows of a patch text. Returns the tile edit count, -1: no
// "tiles" list (not a patch: nothing changes). The old rows are forgotten
// (RoomPatch_Clear first to restore the cells of the room on screen). The
// tile rows show at once, the entity rows at the next load of the room; until
// then RoomPatch_EntEdit keeps no row.
int RoomPatch_Parse(const char* text) {
    const char* p = FindList(text, "\"tiles\"");
    if (!p) {
        return -1;
    }
    s_count = s_entCount = 0;
    memset(s_org, 0, sizeof(s_org));
    ReadRows(p, 7, AddTile);
    if ((p = FindList(text, "\"entities\"")) != NULL) {
        ReadRows(p, 9, AddEnt);
    }
    Apply();
    return s_count;
}

// Reads room_patch.json (next to sotn.ini). Called once at boot, after the
// INI is read (main.c).
void RoomPatch_Load(void) {
    FILE* f = fopen("room_patch.json", "rb");
    char* text;
    long size;
    s_builtin = g_RoomPatchBuiltin != 0; // read once: see the top of this file
    if (BASE_EDITS + BASE_ENTS) {
        fprintf(stderr, "[room_patch] built in: %d tiles, %d entity rows\n",
                BASE_EDITS, BASE_ENTS);
    }
    if (!f) {
        return;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    text = size > 0 && size < (4 << 20) ? malloc(size + 1) : NULL;
    if (text && fread(text, 1, size, f) == (size_t)size) {
        int tiles;
        text[size] = 0;
        tiles = RoomPatch_Parse(text);
        fprintf(stderr, "[room_patch] room_patch.json: %d tiles, %d entity "
                        "rows\n", tiles, s_entCount);
    }
    free(text);
    fclose(f);
}

// Called at the end of LoadRoomLayer (apron.c); -1 for a stitched room.
void RoomPatch_OnRoomLayer(s32 layerIndex) {
    s_layer = layerIndex;
    Apply();
}

// The tile of a cell of the room on screen, -1: no such cell.
int RoomPatch_Get(int bg, int tx, int ty) {
    u16* c = Cell(bg, tx, ty);
    return c ? *c : -1;
}

// Writes a tile now and keeps the edit. Returns the tile before, -1: refused
// (no such cell, a stitched room, the list is full).
int RoomPatch_Set(int bg, int tx, int ty, int tile) {
    u16* c = Cell(bg, tx, ty);
    Edit* e;
    int i, old;
    if (!c || s_layer < 0) {
        return -1;
    }
    old = *c;
    for (i = 0; i < s_count; i++) {
        e = &s_edits[i];
        if (e->stage == g_StageId && e->layer == s_layer &&
            e->bg == (bg != 0) && e->tx == tx && e->ty == ty) {
            break;
        }
    }
    if (i == s_count) {
        if (s_count == MAX_EDITS) {
            return -1;
        }
        e = &s_edits[s_count++];
        e->stage = g_StageId, e->layer = s_layer, e->bg = bg != 0;
        e->tx = tx, e->ty = ty, e->was = old;
    }
    e->tile = tile;
    *c = tile;
    if (e->tile == e->was) { // back to stock: no edit
        *e = s_edits[--s_count];
    }
    return old;
}

// Drops every edit; the cells of the room on screen get their stock tiles.
void RoomPatch_Clear(void) {
    int i;
    for (i = 0; i < s_count; i++) {
        const Edit* e = &s_edits[i];
        u16* c = e->stage == g_StageId && e->layer == s_layer
                     ? Cell(e->bg, e->tx, e->ty)
                     : NULL;
        if (c && *c == e->tile) {
            *c = e->was;
        }
    }
    s_count = s_entCount = 0;
    memset(s_org, 0, sizeof(s_org));
}

static u32 BaseHash(void);

// The rows of the file or the page as text (the file format above; the
// built-in rows are not in it, "base" names them: tools/gen_room_patch.py
// --add takes the file only on the same built-in rows). The buffer is valid
// until the next call.
const char* RoomPatch_Json(void) {
    static char* out;
    int i, n;
    free(out);
    out = malloc(160 + s_count * 48 + s_entCount * 64);
    if (!out) {
        return "{}";
    }
    n = sprintf(out, "{\"format\":\"sotn-room-patch\",\"version\":2,"
                     "\"base\":%u,\"tiles\":[", (unsigned)BaseHash());
    for (i = 0; i < s_count; i++) {
        const Edit* e = &s_edits[i];
        n += sprintf(out + n, "%s[%d,%d,%d,%d,%d,%d,%d]", i ? "," : "",
                     e->stage, e->layer, e->bg, e->tx, e->ty, e->tile, e->was);
    }
    n += sprintf(out + n, "],\"entities\":[");
    for (i = 0; i < s_entCount; i++) {
        const Ent* e = &s_ents[i];
        n += sprintf(out + n, "%s[%d,%d,%d,%d,%d,%d,%d,%d,%d]", i ? "," : "",
                     e->stage, e->layer, e->op, e->id, e->params, e->x, e->y,
                     e->nx, e->ny);
    }
    sprintf(out + n, "]}");
    return out;
}

int RoomPatch_Layer(void) { return s_layer; }
int RoomPatch_Count(void) { return s_count; }
int RoomPatch_EntCount(void) { return s_entCount; }

static u32 HashTiles(const Edit* e, int count) {
    u32 sum = 0;
    for (; count > 0; count--, e++) {
        const u32 f[] = {(u16)e->stage, (u16)e->layer, e->bg, (u16)e->tx,
                         (u16)e->ty,    e->tile,       e->was};
        u32 h = 2166136261u;
        int k;
        for (k = 0; k < 7; k++) {
            h = (h ^ f[k]) * 16777619u;
        }
        sum += h;
    }
    return sum;
}

// seed: the place of the first row among all entity rows (their order
// decides the slots of added entries, so it is hashed)
static u32 HashEnts(const Ent* e, int count, u32 seed) {
    u32 sum = 0;
    for (; count > 0; count--, e++) {
        const u32 f[] = {
            seed++,     (u16)e->stage, (u16)e->layer, e->op,      e->id,
            e->params,  (u16)e->x,     (u16)e->y,     (u16)e->nx, (u16)e->ny};
        u32 h = 0x454E5453u; // not the seed of a tile row
        int k;
        for (k = 0; k < 10; k++) {
            h = (h ^ f[k]) * 16777619u;
        }
        sum += h;
    }
    return sum;
}

// The hash of the built-in rows in use, 0: none (gen_room_patch.py makes the
// same number from data/patches/).
static u32 BaseHash(void) {
    if (!(BASE_EDITS + BASE_ENTS)) {
        return 0;
    }
    return (HashTiles(s_baseEdits, BASE_EDITS) +
            HashEnts(s_baseEnts, BASE_ENTS, 0)) |
           1;
}

// A hash of every row in use: the built-in rows and the rows of the file or
// the page. 0: no rows. The order of the tile rows does not matter. A patch
// changes the room, so a replay (replay.c) carries it.
u32 RoomPatch_Hash(void) {
    if (!(BASE_EDITS + BASE_ENTS + s_count + s_entCount)) {
        return 0;
    }
    return (HashTiles(s_baseEdits, BASE_EDITS) + HashTiles(s_edits, s_count) +
            HashEnts(s_baseEnts, BASE_ENTS, 0) +
            HashEnts(s_ents, s_entCount, BASE_ENTS)) |
           1;
}

// --- entity lists ---------------------------------------------------------
// A room has two lists of the same entries (LayoutEntity: x, y, id, slot,
// params), one sorted by x and one by y, each between a head entry (0xFFFE)
// and an end entry (0xFFFF). The game makes an entity from an entry when the
// view comes near it (st/create_entity.h). So the rows change a copy of the
// lists, not the live entities, and the stock lists stay as they are.
#define REC 5         // u16 words of an entry
#define MAX_LIST 512  // entries of a room list, the head and the end included
#define LIST_SLOTS 96 // an entry owns entity 64 + slot; 160 and up are spare
#define SLOT_TAIL 3   // slots after its own for the parts of an entity
static u16 s_list[2][MAX_LIST * REC]; // the changed copies: by x, by y

static bool EntHere(const Ent* e) {
    return e->stage == g_StageId && e->layer == s_layer;
}

static int CountHere(const Ent* e, int count) {
    int n = 0;
    for (; count > 0; count--, e++) {
        n += EntHere(e);
    }
    return n;
}

// Copies a list. key: the word that is sorted (0: x, 1: y). Returns the
// entry count without the head and the end, -1: no plain list (some rooms
// start with a table of random lists) or too long.
static int CopyList(u16* dst, const u16* src, int key) {
    int n;
    if (!src || src[key] != 0xFFFE) {
        return -1;
    }
    for (n = 1; src[n * REC + key] != 0xFFFF; n++) {
        if (n == MAX_LIST - 1) {
            return -1;
        }
    }
    memcpy(dst, src, (n + 1) * REC * sizeof(u16));
    return n - 1;
}

// The lowest slot that no entry of the list owns or may take for its parts
// (SLOT_TAIL slots after its own, as room_stitch.c), with SLOT_TAIL free
// slots after it. -1: none.
static int FreeSlot(const u16* list, int n) {
    bool busy[LIST_SLOTS + SLOT_TAIL] = {false};
    int i, k, run = 0;
    for (i = 1; i <= n; i++) {
        int slot = list[i * REC + 3] & 0xFF;
        for (k = 0; slot < LIST_SLOTS && k <= SLOT_TAIL; k++) {
            busy[slot + k] = true;
        }
    }
    for (i = 0; i < LIST_SLOTS; i++) {
        run = busy[i] ? 0 : run + 1;
        if (run == SLOT_TAIL + 1) {
            return i - SLOT_TAIL;
        }
    }
    return -1;
}

// Applies the rows of one table to a list of n entries (list[0] is the
// head). The keys of the rows mean the entries as they are before the call.
// A row with no such entry, with a place outside the room, or an added entry
// with no room or no slot left is left out. Returns the new entry count.
static int ApplyEnts(u16* list, int n, const Ent* rows, int count) {
    static u16 kx[MAX_LIST], ky[MAX_LIST];
    static bool dead[MAX_LIST];
    int w = g_Tilemap.hSize * 256, h = g_Tilemap.vSize * 256;
    int i, k, slot, old = n;
    for (i = 1; i <= n; i++) {
        kx[i] = list[i * REC], ky[i] = list[i * REC + 1];
        dead[i] = false;
    }
    for (; count > 0; count--, rows++) {
        u16* e = NULL;
        if (!EntHere(rows) ||
            (rows->op != ENT_DELETE && (rows->nx >= w || rows->ny >= h))) {
            continue;
        }
        // a copy may take a deleted entry: the page moves an entity, copies
        // it, then deletes the first one. Twins (the same id, params and
        // place): the one with the lowest slot word, so that the list by x
        // and the list by y change the same entry.
        for (i = 1, k = 0; i <= old; i++) {
            e = &list[i * REC];
            if ((!dead[i] || rows->op == ENT_ADD) &&
                (e[2] & 0x3FF) == rows->id &&
                e[4] == rows->params && kx[i] == (u16)rows->x &&
                ky[i] == (u16)rows->y &&
                (!k || e[3] < list[k * REC + 3])) {
                k = i;
            }
        }
        if (!k) {
            continue;
        }
        e = &list[k * REC];
        i = k;
        if (rows->op == ENT_DELETE) {
            dead[i] = true;
            continue;
        }
        if (rows->op == ENT_ADD) {
            // a copy: the same id word and params, its own slot, no "made
            // once" flag (the high byte of the slot word)
            if (n + 3 > MAX_LIST || (slot = FreeSlot(list, n)) < 0) {
                continue;
            }
            dead[++n] = false;
            memcpy(&list[n * REC], e, REC * sizeof(u16));
            e = &list[n * REC];
            e[3] = slot;
        }
        e[0] = rows->nx, e[1] = rows->ny;
    }
    for (i = 1, k = 0; i <= n; i++) {
        if (!dead[i]) {
            memmove(&list[++k * REC], &list[i * REC], REC * sizeof(u16));
        }
    }
    return k;
}

// a stable sort by the key word, as the game compares it (u16)
static void SortList(u16* list, int n, int key) {
    u16 t[REC];
    int i, j;
    for (i = 2; i <= n; i++) {
        memcpy(t, &list[i * REC], sizeof(t));
        for (j = i; j > 1 && list[(j - 1) * REC + key] > t[key]; j--) {
            memcpy(&list[j * REC], &list[(j - 1) * REC], sizeof(t));
        }
        memcpy(&list[j * REC], t, sizeof(t));
    }
}

// InitRoomEntities (st/create_entity.h), after LoadRoomLayer: the two entity
// lists of the room. A room with rows gets changed copies; any other room,
// and a stitched room, keeps its lists.
void RoomPatch_Layouts(u16** h, u16** v) {
    u16** list[2] = {h, v};
    u16 end[REC];
    int k, n[2];
    memset(s_org, 0, sizeof(s_org));
    s_loads++;
    for (k = 0; k < s_entCount; k++) {
        s_ents[k].lx = s_ents[k].ly = -1; // until the lists hold the row
    }
    if (s_layer < 0 || !(CountHere(s_baseEnts, BASE_ENTS) +
                         CountHere(s_ents, s_entCount))) {
        return;
    }
    for (k = 0; k < 2; k++) {
        if ((n[k] = CopyList(s_list[k], *list[k], k)) < 0) {
            return;
        }
    }
    for (k = 0; k < s_entCount; k++) { // the entry of a row: at its new place
        if (EntHere(&s_ents[k]) && s_ents[k].op != ENT_DELETE) {
            s_ents[k].lx = s_ents[k].nx, s_ents[k].ly = s_ents[k].ny;
        }
    }
    for (k = 0; k < 2; k++) {
        memcpy(end, &s_list[k][(n[k] + 1) * REC], sizeof(end));
        n[k] = ApplyEnts(s_list[k], n[k], s_baseEnts, BASE_ENTS);
        n[k] = ApplyEnts(s_list[k], n[k], s_ents, s_entCount);
        SortList(s_list[k], n[k], k);
        memcpy(&s_list[k][(n[k] + 1) * REC], end, sizeof(end));
        *list[k] = s_list[k];
    }
}

// CreateEntityFromLayout: the list entry that made the entity in `slot`.
// NULL: the entity has no entry (the page spawned it).
void RoomPatch_OnLayoutEntity(int slot, const u16* e) {
    if (slot < 0 || slot >= SLOTS) {
        return;
    }
    s_org[slot].known = s_org[slot].fresh = e != NULL;
    if (e) {
        s_org[slot].id = e[2] & 0x3FF, s_org[slot].params = e[4];
        s_org[slot].x = e[0], s_org[slot].y = e[1];
    }
}

static void DropRow(Ent* r) {
    memmove(r, r + 1, (char*)&s_ents[--s_entCount] - (char*)r);
}

// The page changed the live entity in `slot` (`id`: its id now): keeps the
// edit as a row. ENT_MOVE: to nx, ny (room pixels). ENT_ADD: the entity in
// slot `to` is a copy of it at nx, ny. ENT_DELETE. Returns 1: kept, 0: not
// (no list entry made that entity, a stitched room, a place out of range, the
// list is full): the change is live only. A row shows in the lists at the
// next load of the room.
int RoomPatch_EntEdit(int op, int slot, int id, int nx, int ny, int to) {
    Ent* r = NULL;
    int i;
    if (s_layer < 0 || slot < 0 || slot >= SLOTS || !s_org[slot].known ||
        s_org[slot].id != id ||
        (op != ENT_DELETE && !(InRange(nx, 0x7FFF) && InRange(ny, 0x7FFF))) ||
        (op == ENT_ADD && (to < 0 || to >= SLOTS))) {
        return 0;
    }
    if (op != ENT_DELETE && (nx >= g_Tilemap.hSize * 256 ||
                             ny >= g_Tilemap.vSize * 256)) {
        return 0; // the lists would leave the row out
    }
    // The row of this entity, if any. The page moved the entity: it is at
    // the row's new place (nx, ny). The game made it from the list (the room
    // loaded, or it came back into view): it is at the place of the entry
    // that the lists hold for the row (lx, ly). Not both: a moved entity can
    // stand on the stock place of another one. Twin rows are the same room:
    // the first one.
    for (i = 0; i < s_entCount; i++) {
        const Ent* e = &s_ents[i];
        if (EntHere(e) && e->id == s_org[slot].id &&
            e->params == s_org[slot].params &&
            (s_org[slot].fresh
                 ? e->lx == s_org[slot].x && e->ly == s_org[slot].y
                 : e->op != ENT_DELETE && e->nx == s_org[slot].x &&
                       e->ny == s_org[slot].y)) {
            r = &s_ents[i];
            break;
        }
    }
    if (r && r->op == ENT_DELETE) { // the game made it again: it is not deleted
        r->op = ENT_MOVE, r->nx = s_org[slot].x, r->ny = s_org[slot].y;
    }
    if (!r || op == ENT_ADD) {
        Ent* e;
        int kx = r ? r->x : s_org[slot].x, ky = r ? r->y : s_org[slot].y;
        if (r && r->op == ENT_MOVE && r->nx == r->x && r->ny == r->y) {
            DropRow(r); // that was the row of a deleted entry: nothing left
        }
        if (s_entCount == MAX_ENTS) {
            return 0;
        }
        e = &s_ents[s_entCount++];
        e->stage = g_StageId, e->layer = s_layer, e->op = ENT_MOVE;
        e->id = s_org[slot].id, e->params = s_org[slot].params;
        // the key: the place of the entry before the rows of this table
        e->x = kx, e->y = ky;
        e->nx = s_org[slot].x, e->ny = s_org[slot].y;
        // a new move or delete row: the list still holds the entry
        e->lx = op == ENT_ADD ? -1 : s_org[slot].x;
        e->ly = op == ENT_ADD ? -1 : s_org[slot].y;
        r = e;
    }
    if (op == ENT_ADD) {
        r->op = ENT_ADD, r->nx = nx, r->ny = ny;
        s_org[to] = s_org[slot];
        s_org[to].x = nx, s_org[to].y = ny, s_org[to].fresh = false;
        return 1;
    }
    if (op == ENT_DELETE) {
        s_org[slot].known = false;
        r->op = r->op == ENT_ADD ? ENT_MOVE : ENT_DELETE; // a copy: no row
        r->nx = r->op == ENT_MOVE ? r->x : 0;
        r->ny = r->op == ENT_MOVE ? r->y : 0;
    } else {
        r->nx = nx, r->ny = ny;
        s_org[slot].x = nx, s_org[slot].y = ny, s_org[slot].fresh = false;
    }
    if (r->op == ENT_MOVE && r->nx == r->x && r->ny == r->y) {
        // back in its place (or a deleted copy): no edit
        DropRow(r);
    }
    return 1;
}

// How many times the lists of a room were made (a room load). An undo of an
// entity edit from before a load means nothing (web_bridge.c).
int RoomPatch_RoomLoads(void) { return s_loads; }
