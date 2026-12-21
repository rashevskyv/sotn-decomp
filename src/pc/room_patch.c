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
static bool s_loaded;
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

// Reads the "tiles" rows of a patch text. Returns the edit count, -1: no
// "tiles" list. A second level of brackets holds the seven numbers of a row.
int RoomPatch_Parse(const char* text) {
    const char* p = strstr(text, "\"tiles\"");
    long v[7];
    int depth = 0, n = 0;
    if (!p || !(p = strchr(p, '['))) {
        return -1;
    }
    s_count = 0;
    for (; *p; p++) {
        if (*p == '[') {
            depth++;
            n = 0;
        } else if (*p == ']') {
            if (depth == 2 && n == 7 && s_count < MAX_EDITS) {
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
            if (n < 7) {
                v[n] = x;
            }
            n++;
            p = end - 1;
        }
    }
    s_loaded = true;
    Apply();
    return s_count;
}

static void Load(void) {
    FILE* f = fopen("room_patch.json", "rb");
    char* text;
    long size;
    s_loaded = true;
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
    if (!s_loaded) {
        Load();
    }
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
