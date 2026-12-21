// SPDX-License-Identifier: AGPL-3.0-or-later
// Room patch: tile edits of room layers. The browser build makes them live
// (docs/WEBDEV.md, webdev.tile.set) and exports them; every build loads
// room_patch.json next to sotn.ini, so a live tweak can become permanent.
// Unlike the apron (apron.c, graphics only) a patch changes the room layer
// itself: the collision follows the tile.
//
//   {"format": "sotn-room-patch", "version": 1,
//    "tiles": [[stage, layer, bg, tx, ty, tile, was], ...],
//    "entities": [...]}     written by the page, not read here yet
//
//   stage   the StageId number (g_StageId)
//   layer   the room layer index (the LoadRoomLayer argument)
//   bg      0: the foreground layer, 1: the first background layer
//   tx, ty  the cell, in tiles of that layer
//   tile    the new tile
//   was     the stock tile; a cell that holds another value is left alone
//           (the room data changed since the patch was made)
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

#define MAX_EDITS 4096
static Edit s_edits[MAX_EDITS];
static int s_count;
static int s_layer = -1; // the room layer on screen, -1: none or stitched

static u16* Cell(int bg, int tx, int ty) {
    u16* p = bg ? g_BgLayers[0].layout : g_Tilemap.fg;
    int w = (bg ? g_BgLayers[0].w : g_Tilemap.hSize) * 16;
    int h = (bg ? g_BgLayers[0].h : g_Tilemap.vSize) * 16;
    if (!p || tx < 0 || ty < 0 || tx >= w || ty >= h) {
        return NULL;
    }
    return &p[ty * w + tx];
}

static void Apply(void) {
    int i;
    if (s_layer < 0) {
        return;
    }
    for (i = 0; i < s_count; i++) {
        const Edit* e = &s_edits[i];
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

// Finds the "tiles" key: the word, a colon, then the bracket of the list.
// Returns the bracket, NULL: no such key.
static const char* FindTiles(const char* text) {
    const char* p = text;
    while ((p = strstr(p, "\"tiles\"")) != NULL) {
        p += 7;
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

// Reads the "tiles" rows of a patch text. Returns the edit count, -1: no
// "tiles" list. A second level of brackets holds the seven numbers of a row.
// A row with a value out of range is dropped. The old edits are forgotten
// (RoomPatch_Clear first to restore the cells of the room on screen).
int RoomPatch_Parse(const char* text) {
    const char* p = FindTiles(text);
    long v[7];
    int depth = 0, n = 0;
    if (!p) {
        return -1;
    }
    s_count = 0;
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
            if (depth == 2 && n == 7 && s_count < MAX_EDITS &&
                InRange(v[0], 0x7FFF) && InRange(v[1], 0x7FFF) &&
                InRange(v[3], 0x7FFF) && InRange(v[4], 0x7FFF) &&
                InRange(v[5], 0xFFFF) && InRange(v[6], 0xFFFF)) {
                Edit* e = &s_edits[s_count++];
                e->stage = v[0], e->layer = v[1], e->bg = v[2] != 0;
                e->tx = v[3], e->ty = v[4], e->tile = v[5], e->was = v[6];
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
            if (n < 7) {
                v[n] = x;
            }
            n++;
            p = end - 1;
        }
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
    if (!f) {
        return;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    text = size > 0 && size < (4 << 20) ? malloc(size + 1) : NULL;
    if (text && fread(text, 1, size, f) == (size_t)size) {
        text[size] = 0;
        fprintf(stderr, "[room_patch] room_patch.json: %d tiles\n",
                RoomPatch_Parse(text));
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
    s_count = 0;
}

// The patch as text (the file format above, without "entities"). The buffer
// is valid until the next call.
const char* RoomPatch_Json(void) {
    static char* out;
    int i, n;
    free(out);
    out = malloc(96 + s_count * 48);
    if (!out) {
        return "{}";
    }
    n = sprintf(out, "{\"format\":\"sotn-room-patch\",\"version\":1,\"tiles\":[");
    for (i = 0; i < s_count; i++) {
        const Edit* e = &s_edits[i];
        n += sprintf(out + n, "%s[%d,%d,%d,%d,%d,%d,%d]", i ? "," : "",
                     e->stage, e->layer, e->bg, e->tx, e->ty, e->tile, e->was);
    }
    sprintf(out + n, "]}");
    return out;
}

int RoomPatch_Layer(void) { return s_layer; }
int RoomPatch_Count(void) { return s_count; }

// A hash of the edit list (the order of the rows does not matter), 0: no
// edits. A patch changes the room, so a replay (replay.c) carries it.
u32 RoomPatch_Hash(void) {
    u32 sum = 0;
    int i;
    for (i = 0; i < s_count; i++) {
        const Edit* e = &s_edits[i];
        const u32 f[] = {(u16)e->stage, (u16)e->layer, e->bg, (u16)e->tx,
                         (u16)e->ty,    e->tile,       e->was};
        u32 h = 2166136261u;
        int k;
        for (k = 0; k < 7; k++) {
            h = (h ^ f[k]) * 16777619u;
        }
        sum += h;
    }
    return s_count ? sum | 1 : 0;
}
