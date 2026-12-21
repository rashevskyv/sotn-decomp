// SPDX-License-Identifier: AGPL-3.0-or-later
// Browser build: the part of the JS bridge that is not an editor route
// (editor_net.c Web_Request). web/webdev.js calls these between two frames,
// while the game is parked in Web_WaitFrame; none of them may wait for a
// frame or open a data file. docs/WEBDEV.md lists the JS side.
#include <game.h>
#include "ini_keys.h"
#include "pc.h"
#include <emscripten.h>
#include <psyz/video.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern PfnEntityUpdate* PfnEntityUpdates; // sotn.c: the stage's table
void DestroyEntity(Entity* entity);
int RoomPatch_Get(int bg, int tx, int ty);
int RoomPatch_Set(int bg, int tx, int ty, int tile);
void RoomPatch_Clear(void);
int RoomPatch_Parse(const char* text);
const char* RoomPatch_Json(void);
int RoomPatch_Layer(void);
int RoomPatch_RoomLoads(void); // the lists of a room were made this often
// keeps an entity edit as a patch row; op 0: move, 1: copy, 2: delete
int RoomPatch_EntEdit(int op, int slot, int id, int nx, int ny, int to);
void RoomPatch_OnLayoutEntity(int slot, const u16* e);
// an entity edit as a patch row; rx, ry: room pixels
#define SCROLL_X g_Tilemap.scrollX.i.hi
#define SCROLL_Y g_Tilemap.scrollY.i.hi
static int Keep(int op, int slot, int rx, int ry, int to) {
    return RoomPatch_EntEdit(op, slot, g_Entities[slot].entityId, rx, ry, to);
}

// a growing text reply, valid until the next call
static char* s_out;
static int s_len, s_cap;
static void Putf(const char* fmt, ...) {
    va_list ap;
    int n;
    if (s_cap - s_len < 1024) {
        s_cap = s_cap * 2 + 4096;
        s_out = realloc(s_out, s_cap);
    }
    va_start(ap, fmt);
    n = vsnprintf(s_out + s_len, s_cap - s_len, fmt, ap);
    va_end(ap);
    s_len += n < s_cap - s_len ? n : 0;
}
static void PutString(const char* s) {
    Putf("\"");
    for (; *s; s++) {
        if ((u8)*s >= 32) {
            Putf(*s == '"' || *s == '\\' ? "\\%c" : "%c", *s);
        }
    }
    Putf("\"");
}

// --- sotn.ini keys, live -------------------------------------------------
#define KEY_NUMBER(key, target, def, min, max, rule, save, desc) {#key, desc, def},
#define KEY_CHOICE(key, target, def, rule, desc, ...) {#key, desc, def},
#define KEY_SKIP(...)
static const struct {
    const char* key;
    const char* desc;
    int def;
} s_keys[] = {PORT_INI_KEYS(KEY_NUMBER, KEY_CHOICE, KEY_SKIP, KEY_SKIP)};

// PortIni_Find gives a choice key min 0; a choice whose default is below it
// (buttons: -1, auto) takes the default as its minimum.
static int KeyMin(const char* key, const PortIniMenuKey* k) {
    int i;
    for (i = 0; k->names && i < LEN(s_keys); i++) {
        if (!strcmp(s_keys[i].key, key) && s_keys[i].def < k->min) {
            return s_keys[i].def;
        }
    }
    return k->min;
}

// [{"key":..,"value":..,"min":..,"max":..,"names":[..]|null,"help":..}]
EMSCRIPTEN_KEEPALIVE const char* Web_IniJson(void) {
    PortIniMenuKey k;
    int i, j, n = 0;
    s_len = 0;
    Putf("[");
    for (i = 0; i < LEN(s_keys); i++) {
        if (!PortIni_Find(s_keys[i].key, &k) || !k.number) {
            continue;
        }
        Putf("%s{\"key\":\"%s\",\"value\":%d,\"min\":%d,\"max\":%d,\"names\":",
             n++ ? "," : "", s_keys[i].key, *k.number, KeyMin(s_keys[i].key, &k), k.max);
        if (k.names) {
            for (j = 0; j <= k.max; j++) {
                Putf(j ? "," : "[");
                PutString(k.names[j]);
            }
            Putf("]");
        } else {
            Putf("null");
        }
        Putf(",\"help\":");
        PutString(s_keys[i].desc);
        Putf("}");
    }
    Putf("]");
    return s_out;
}

// Sets a key as the port menu does (clamped) and saves sotn.ini. Returns
// the new value, INT_MIN: no such key. Some keys act at the next stage load
// or start (docs/INI.md).
EMSCRIPTEN_KEEPALIVE int Web_IniSet(const char* key, int value) {
    PortIniMenuKey k;
    int min;
    if (!PortIni_Find(key, &k) || !k.number) {
        return INT_MIN;
    }
    min = KeyMin(key, &k);
    *k.number = value < min ? min : value > k.max ? k.max : value;
    PortIni_Save();
    return *k.number;
}

// --- one undo list for tile and entity edits -----------------------------
enum { UNDO_TILE, UNDO_MOVE, UNDO_SPAWN };
static struct {
    int kind, a, b, c, d, stage, layer;
    int sx, sy; // the scroll at the edit
    int loads;  // RoomPatch_RoomLoads at the edit
} s_undo[1024];
static int s_undoCount;
static void Remember(int kind, int a, int b, int c, int d) {
    if (s_undoCount == LEN(s_undo)) {
        memmove(s_undo, s_undo + 1, sizeof(s_undo) - sizeof(*s_undo));
        s_undoCount--;
    }
    s_undo[s_undoCount].kind = kind;
    s_undo[s_undoCount].a = a, s_undo[s_undoCount].b = b;
    s_undo[s_undoCount].c = c, s_undo[s_undoCount].d = d;
    s_undo[s_undoCount].sx = SCROLL_X, s_undo[s_undoCount].sy = SCROLL_Y;
    s_undo[s_undoCount].loads = RoomPatch_RoomLoads();
    s_undo[s_undoCount].stage = g_StageId;
    s_undo[s_undoCount++].layer = RoomPatch_Layer();
}

// --- tiles of the room on screen -----------------------------------------
EMSCRIPTEN_KEEPALIVE int Web_TileGet(int bg, int tx, int ty) {
    return RoomPatch_Get(bg, tx, ty);
}
// Returns the tile before, -1: refused.
EMSCRIPTEN_KEEPALIVE int Web_TileSet(int bg, int tx, int ty, int tile) {
    int old = RoomPatch_Set(bg, tx, ty, tile & 0xFFFF);
    if (old >= 0 && old != (tile & 0xFFFF)) {
        Remember(UNDO_TILE, bg, tx, ty, old);
    }
    return old;
}
EMSCRIPTEN_KEEPALIVE const char* Web_PatchJson(void) { return RoomPatch_Json(); }
EMSCRIPTEN_KEEPALIVE int Web_PatchLoad(const char* text) {
    RoomPatch_Clear(); // the cells of the old patch get their stock tiles
    s_undoCount = 0;
    return RoomPatch_Parse(text);
}
EMSCRIPTEN_KEEPALIVE void Web_PatchClear(void) {
    RoomPatch_Clear();
    s_undoCount = 0;
}

// --- entities ------------------------------------------------------------
static Entity* Slot(int slot) {
    return slot >= 0 && slot < TOTAL_ENTITY_COUNT && g_Entities[slot].entityId
               ? &g_Entities[slot]
               : NULL;
}

// [{"slot","id","x","y" (screen),"rx","ry" (room pixels),"params","hp",
//   "step","enemy","hit":[state,offX,offY,w,h],"left","flags","anim","z"}]
EMSCRIPTEN_KEEPALIVE const char* Web_EntJson(void) {
    int k, n = 0;
    s_len = 0;
    Putf("[");
    for (k = 0; k < TOTAL_ENTITY_COUNT; k++) {
        const Entity* e = &g_Entities[k];
        if (!e->entityId) {
            continue;
        }
        Putf("%s{\"slot\":%d,\"id\":%d,\"x\":%d,\"y\":%d,\"rx\":%d,\"ry\":%d,"
             "\"params\":%d,\"hp\":%d,\"step\":%d,\"enemy\":%d,"
             "\"hit\":[%d,%d,%d,%d,%d],\"left\":%d,\"flags\":%u,\"anim\":%d,"
             "\"z\":%d}",
             n++ ? "," : "", k, e->entityId, e->posX.i.hi, e->posY.i.hi,
             e->posX.i.hi + g_Tilemap.scrollX.i.hi,
             e->posY.i.hi + g_Tilemap.scrollY.i.hi, e->params, e->hitPoints,
             e->step, e->enemyId, e->hitboxState, e->hitboxOffX, e->hitboxOffY,
             e->hitboxWidth, e->hitboxHeight, e->facingLeft, (u32)e->flags,
             e->animSet, e->zPriority);
    }
    Putf("]");
    return s_out;
}

// x, y: screen pixels (as "x", "y" of Web_EntJson). Slot 0 is the player.
// Returns 0: no entity, 1: moved, 2: moved and kept as a patch row (an
// entity of the room's list; Web_EntDelete and Web_EntClone: the same).
EMSCRIPTEN_KEEPALIVE int Web_EntMove(int slot, int x, int y) {
    Entity* e = Slot(slot);
    if (!e) {
        return 0;
    }
    Remember(UNDO_MOVE, slot, e->posX.i.hi, e->posY.i.hi, e->entityId);
    e->posX.i.hi = x;
    e->posY.i.hi = y;
    return 1 + Keep(0, slot, x + SCROLL_X, y + SCROLL_Y, 0);
}

EMSCRIPTEN_KEEPALIVE int Web_EntDelete(int slot) {
    Entity* e = slot >= STAGE_ENTITY_START ? Slot(slot) : NULL;
    int kept;
    if (!e) {
        return 0; // the player and its own entities stay
    }
    kept = Keep(2, slot, 0, 0, 0);
    DestroyEntity(e);
    return 1 + kept;
}

// A new stage entity, made as the room layout makes one: id, place and
// params; its update function starts it. Returns the slot, -1: no free slot
// or no stage table. id must be an entity of the loaded stage.
static int Spawn(int id, PfnEntityUpdate update, int x, int y, int params) {
    int k;
    if (id <= 0 || !update) {
        return -1;
    }
    for (k = STAGE_ENTITY_START; k < 192; k++) {
        Entity* e = &g_Entities[k];
        if (!e->entityId) {
            DestroyEntity(e);
            e->entityId = id;
            e->pfnUpdate = update;
            e->posX.i.hi = x;
            e->posY.i.hi = y;
            e->params = params;
            RoomPatch_OnLayoutEntity(k, NULL); // no list entry made it
            Remember(UNDO_SPAWN, k, id, 0, 0);
            return k;
        }
    }
    return -1;
}
// The stage tables (EntityUpdates[]) have no length symbol, and a read past
// the end calls a wild pointer. So id may not exceed the highest id of a live
// stage entity: that slot ran, so the table reaches at least that far.
// ponytail: exact bound needs a table length per stage (60 stage files).
EMSCRIPTEN_KEEPALIVE int Web_EntSpawn(int id, int x, int y, int params) {
    int k, top = 0;
    for (k = STAGE_ENTITY_START; k < TOTAL_ENTITY_COUNT; k++) {
        if (g_Entities[k].entityId > top && g_Entities[k].entityId < 0x100) {
            top = g_Entities[k].entityId;
        }
    }
    return Spawn(id, PfnEntityUpdates && id > 0 && id <= top
                         ? PfnEntityUpdates[id - 1]
                         : NULL,
                 x, y, params);
}
// A fresh copy of a live entity (same id, update function and params). The
// copy of an entity of the room's list is kept as a patch row. Returns the
// slot of the copy (+ 256 when it is kept), -1: no copy.
EMSCRIPTEN_KEEPALIVE int Web_EntClone(int slot, int x, int y) {
    Entity* e = Slot(slot);
    int k = e ? Spawn(e->entityId, e->pfnUpdate, x, y, e->params) : -1;
    if (k >= 0) {
        k += 256 * Keep(1, slot, x + SCROLL_X, y + SCROLL_Y, k);
    }
    return k;
}

// Takes back the last tile or entity edit. 1: done, 0: nothing to undo,
// -1: the edit belongs to another room (go there first), or it is an entity
// edit from before the room loaded again (dropped: no undo for it).
EMSCRIPTEN_KEEPALIVE int Web_Undo(void) {
    int kind, a, b, c, d;
    Entity* e;
    if (!s_undoCount) {
        return 0;
    }
    if (s_undo[s_undoCount - 1].stage != g_StageId ||
        s_undo[s_undoCount - 1].layer != RoomPatch_Layer()) {
        return -1;
    }
    s_undoCount--;
    kind = s_undo[s_undoCount].kind;
    a = s_undo[s_undoCount].a, b = s_undo[s_undoCount].b;
    c = s_undo[s_undoCount].c, d = s_undo[s_undoCount].d;
    if (kind != UNDO_TILE && s_undo[s_undoCount].loads != RoomPatch_RoomLoads()) {
        return -1; // the room loaded again: the slots and rows mean other things
    }
    if (kind == UNDO_TILE) {
        RoomPatch_Set(a, b, c, d);
    } else if ((e = Slot(a)) != NULL) {
        int rx = b + s_undo[s_undoCount].sx, ry = c + s_undo[s_undoCount].sy;
        if (kind == UNDO_MOVE && e->entityId == d) {
            // b, c: the screen place at the edit; the view can have moved
            e->posX.i.hi = rx - SCROLL_X;
            e->posY.i.hi = ry - SCROLL_Y;
            Keep(0, a, rx, ry, 0);
        } else if (kind == UNDO_SPAWN && e->entityId == b) {
            Keep(2, a, 0, 0, 0); // the row of a copy goes
            DestroyEntity(e);
        }
    }
    return 1;
}
EMSCRIPTEN_KEEPALIVE int Web_UndoCount(void) { return s_undoCount; }

// --- the rest ------------------------------------------------------------
// Loads the room again at the same place (the port menu does it for
// room_stitch). 0: not possible now.
EMSCRIPTEN_KEEPALIVE int Web_ReloadRoom(void) { return Cheat_ReloadLastRoom(); }
// Where the game picture is: "draw" is the area in game pixels (the PS1
// frame starts at 0,0), "present" the same area in window pixels;
// [left, top, right, bottom] each, "display" the window size.
EMSCRIPTEN_KEEPALIVE const char* Web_ViewJson(void) {
    PsyzRect d = Psyz_VideoGetDrawArea(), p = Psyz_VideoGetPresentArea();
    PsyzSize s = Psyz_VideoGetDisplaySize();
    s_len = 0;
    Putf("{\"draw\":[%d,%d,%d,%d],\"present\":[%d,%d,%d,%d],\"display\":[%d,%d]}",
         d.sx, d.sy, d.ex, d.ey, p.sx, p.sy, p.ex, p.ey, s.w, s.h);
    return s_out;
}
// the PS1 pad word of pad 1 in this frame (the input recorder)
EMSCRIPTEN_KEEPALIVE int Web_Pad(void) { return g_pads[0].pressed; }
