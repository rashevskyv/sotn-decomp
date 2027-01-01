// SPDX-License-Identifier: AGPL-3.0-or-later
// Room stitch (sotn.ini room_stitch, off by default): two rooms side by
// side on the map play as one wide room, so the walk across their border
// has no fade and no room load.
//
// room_stitch = 1: the pairs of a list are tried at each stage load
// (RoomStitch_HookOverlay). The list is the built-in pairs (s_Builtin, seen
// in the game) and then the file stitch_pairs.json next to sotn.ini
// (tools/stitch_editor/stitch_editor.html writes it):
//   {"version": 1, "pairs": [{"stage": "no3", "a": 5, "b": 6,
//                             "enabled": true}, ...]}
// or the list alone. "stage" is the loaded module ("no0", or "no0_sat" with
// the Saturn rooms), "a" and "b" are room numbers of its room table in any
// order. An entry of the file replaces the built-in entry of the same
// rooms, so "enabled": false turns a built-in pair off. Other keys are
// ignored. The file is read again at every stage load.
// room_stitch = 2 (a test): every pair of side-by-side rooms of the same
// height is tried, on the loaded tables: first the pairs of two rooms of
// one map cell, then one such room with a longer room, then the rest. Only
// a pair with a room one map cell wide whose picture goes on in the other
// room is joined (ArtWhy): the other rooms fill the wide view alone.
// A room joins one neighbour only (no chain of three rooms): the first pair
// that merges keeps the room, a later pair with it is skipped ("in another
// pair").
//
// In both modes a pair merges only when every step below passes. Else both
// rooms stay as they are (the normal room change) and one line is logged:
// "[stitch] <stage> rooms A+B: skipped (<reason>)".
//
// A merged pair A+B (A on the left):
// - the two rows of a room table copy get the joined bounds, one tile
//   layer, A's entity layout, and the palette and graphics bank of the
//   room that has one (0 = the room keeps what the last room loaded);
// - the layers of A with the joined rect and A's columns then B's
//   (RoomStitch_TileLayer: LoadRoomLayer and the next-room preview);
// - entity lists of A's and B's records, B's moved right by A's width and
//   its slots and spawn flags moved clear of A's (RoomStitch_Layouts);
// - two graphics banks with VRAM rects apart: B's is loaded after A's
//   (RoomStitch_RoomGfx, RoomStitch_MenuGfx);
// - a teleport into the part that moved lands where it did in its own
//   room (RoomStitch_ArrivalDx).
// Rooms with stage entities that write fixed tile indexes are never joined
// (s_FixedTiles). Not seen by these checks: stage entities that set fixed
// camera bounds (e_lock_camera ...) or know a room by
// its left cell. In a merged room they see the wider room.
#include "room_stitch.h"
#include "edge_fill_table.h"
#include "ini_keys.h"
#include <stage.h> // LayoutEntity

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define JSMN_STATIC
#define JSMN_STRICT
#include "jsmn.h"

int g_RoomStitch = INI_DEFAULT_room_stitch;
int g_RoomStitchUsed = -1; // the value the loaded stage took (-1: none yet)

extern LayoutEntity** g_pStObjLayoutHorizontal; // set by each stage module
extern LayoutEntity** g_pStObjLayoutVertical;
extern bool (*g_PcStageLayerRenderer)(void); // a Saturn native stage
extern RoomBossTeleport g_RoomBossTeleports[];  // DRA 5087C.c
void LoadGfxAsync(s32 gfxId);
s32 TimeAttackController(TimeAttackEvents eventId, TimeAttackActions action);

// the host test (room_stitch_test.c) counts the results
#ifndef STITCH_NOTE
#define STITCH_NOTE(a, b, why)
#endif

#define MAX_PAIRS 64
#define REC 5  // u16 in a LayoutEntity record
#define TAIL 3 // slots a part entity may take after its own

typedef struct {
    s32 a, b, layer;   // the rooms, the tile layer index of the merged rows
    s32 dx, wb;        // px: B's left in the merged room, B's width
    u8 pal, gfx, gfx2; // the merged rows' palette and bank, B's extra bank
    RoomDef def;       // the merged layers
    LayerDef fg, bg;
    u16* tiles[2]; // the merged layouts of fg and bg
    u16 *h, *v;    // the merged entity lists
} Stitch;

static Stitch s_St[MAX_PAIRS];
static s32 s_Count;
static RoomHeader* s_Rooms; // the room table copy
static s32 s_RoomCount;
static char s_Stage[16];
static s32 s_RoomGfx; // the extra bank of the loaded room, for the menu

// a layer on its room's map cells, and two such layers alike
static bool OnCells(const LayerDef* l, const RoomHeader* r) {
    return l->rect.left == r->left && l->rect.top == r->top &&
           l->rect.right == r->right && l->rect.bottom == r->bottom;
}

static bool Alike(const LayerDef* la, const LayerDef* lb, const RoomHeader* a,
                  const RoomHeader* b) {
    return la && lb && la->tileDef && la->tileDef == lb->tileDef &&
           OnCells(la, a) && OnCells(lb, b) &&
           la->rect.params == lb->rect.params &&
           la->zPriority == lb->zPriority && la->flags == lb->flags;
}

static bool NoLayer(const LayerDef* l) { return !l || !l->tileDef; }

// the longest run of rows open on both sides of the border
static s32 Seam(const LayerDef* fa, const LayerDef* fb, s32 wa, s32 wb, s32 h) {
    const u8* col = fa->tileDef->collision;
    s32 y, run = 0, best = 0;
    for (y = 0; y < h; y++) {
        run = !col[fa->layout[y * wa + wa - 1]] && !col[fb->layout[y * wb]]
                  ? run + 1
                  : 0;
        best = run > best ? run : best;
    }
    return best;
}

static u16* JoinTiles(const u16* la, const u16* lb, s32 wa, s32 wb, s32 h) {
    u16* out = malloc((wa + wb) * h * sizeof(u16));
    s32 y;
    if (!out) {
        return NULL;
    }
    for (y = 0; y < h; y++) {
        memcpy(out + y * (wa + wb), la + y * wa, wa * sizeof(u16));
        memcpy(out + y * (wa + wb) + wa, lb + y * wb, wb * sizeof(u16));
    }
    return out;
}

// Graphics banks (LoadPendingGfx): an entry's VRAM rect is x = xy >> 16,
// y = xy & 0xFFFF, w = wh >> 16 pixels of the bank's depth, h = wh & 0xFFFF.
static const GfxBank* Bank(const Overlay* o, u8 id) {
    const GfxBank* g = id && o->gfxBanks ? o->gfxBanks[id - 1] : NULL;
    return g && g->kind != GFX_BANK_NONE && (s32)g->kind != -1 ? g : NULL;
}

#define U32(p) ((u32)(uintptr_t)(p))
static void Rect(const GfxBank* g, const GfxEntry* e, s32* r) {
    s32 shift = g->kind == GFX_BANK_16BPP ? 0 : g->kind == GFX_BANK_8BPP ? 1 : 2;
    r[0] = U32(e->xy) >> 16;
    r[1] = U32(e->xy) & 0xFFFF;
    r[2] = r[0] + (s32)((U32(e->wh) >> 16) >> shift);
    r[3] = r[1] + (s32)(U32(e->wh) & 0xFFFF);
}

static bool BanksApart(const GfxBank* ga, const GfxBank* gb) {
    const GfxEntry *ea, *eb;
    s32 ra[4], rb[4];
    for (ea = ga->entries; U32(ea->xy) != 0xFFFFFFFF; ea++) {
        Rect(ga, ea, ra);
        for (eb = gb->entries; U32(eb->xy) != 0xFFFFFFFF; eb++) {
            Rect(gb, eb, rb);
            if (ea->xy == eb->xy && ea->wh == eb->wh && ea->data == eb->data) {
                continue; // the same upload in both banks
            }
            if (ra[0] < rb[2] && rb[0] < ra[2] && ra[1] < rb[3] &&
                rb[1] < ra[3]) {
                return false;
            }
        }
    }
    return true;
}

// A boss door cell (FindBossTeleport) of a boss not yet defeated. The
// room change runs it, and a merged room has no room change inside. The
// stage loads again after the fight, so the pair merges from then on.
static bool BossCell(const RoomHeader* r) {
    const RoomBossTeleport* t;
    for (t = g_RoomBossTeleports; t->x != 0x80; t++) {
        if (t->stageId == g_StageId && t->x >= r->left && t->x <= r->right &&
            t->y >= r->top && t->y <= r->bottom &&
            (t->eventId == TIMEATTACK_EVENT_INVALID ||
             !TimeAttackController(t->eventId, TIMEATTACK_GET_RECORD))) {
            return true;
        }
    }
    return false;
}

// a tile layer index used by a room other than a and b
static bool Shared(const Overlay* o, s32 n, s32 a, s32 b, s32 layer) {
    s32 i;
    for (i = 0; i < n; i++) {
        if (i != a && i != b && o->rooms[i].load.tilesetId != 0xFF &&
            o->rooms[i].load.tileLayoutId == layer) {
            return true;
        }
    }
    return false;
}

// Entity lists: LayoutEntity records of REC u16, a head record (key 0xFFFE)
// and a tail one (0xFFFF), sorted by x (key 0, horizontal) or y (key 1).
// The count between them, or -1.
static s32 Count(const u16* p, s32 key) {
    s32 n = 0;
    if (!p || p[key] != 0xFFFE) {
        return -1;
    }
    for (p += REC; p[key] != 0xFFFF; p += REC) {
        n++;
    }
    return n;
}

// The slot bands of the layouts: entities 64-159, the spare pool 160-191
// (AllocEntity, kept in place), 192-223 (candles, items), 224+ (pool).
static const struct {
    s16 lo, hi, move;
} s_Bands[] = {{0, 95, 1}, {96, 127, 0}, {128, 159, 1}, {160, 255, 0}};
#define BANDS 4

typedef struct {
    u8 slot[256]; // B's new slot for each old one
    s32 df;       // B's spawn flag shift
} Remap;

// a run of free slots from p to p + len (clamped to the last slot)
static bool Open(const u8* busy, s32 p, s32 len) {
    s32 i;
    for (i = p; i <= p + len && i < 256; i++) {
        if (busy[i]) {
            return false;
        }
    }
    return true;
}

// A's records keep their slots; each takes TAIL more for its parts. B's
// slots form clusters (gaps of TAIL or less): a cluster that meets a busy
// slot moves, as one piece with its gaps, to the first free run of its band.
static const char* Fit(const u16* ha, s32 na, const u16* hb, s32 nb,
                       Remap* m) {
    u8 busy[256] = {0}, has[256] = {0};
    s32 fl[2] = {256, 256}, fh[2] = {0, 0};
    s32 i, j, k, s, slot, flag, lo, hi, len, p, top;
    const u16* q;

    for (s = 0; s < 2; s++) {
        q = s ? hb : ha;
        for (i = 1; i <= (s ? nb : na); i++) {
            slot = q[i * REC + 3] & 0xFF;
            flag = q[i * REC + 3] >> 8;
            if (s) {
                has[slot] = 1;
            } else {
                memset(busy + slot, 1, (slot + TAIL < 256 ? TAIL + 1 : 256 - slot));
            }
            if (flag) {
                fl[s] = flag < fl[s] ? flag : fl[s];
                fh[s] = flag > fh[s] ? flag : fh[s];
            }
        }
    }
    for (i = 0; i < 256; i++) {
        m->slot[i] = i;
    }
    m->df = 0;
    for (k = 0; k < BANDS; k++) {
        top = s_Bands[k].hi;
        for (lo = s_Bands[k].lo; lo <= top; lo = hi + 1) {
            while (lo <= top && !has[lo]) {
                lo++;
            }
            if (lo > top) {
                break;
            }
            for (hi = lo, j = lo + 1; j <= top && j <= hi + TAIL + 1; j++) {
                hi = has[j] ? j : hi;
            }
            len = hi - lo + TAIL;
            p = lo;
            if (!Open(busy, p, len)) {
                if (!s_Bands[k].move) {
                    return "entity slots meet in the spare pool";
                }
                for (p = s_Bands[k].lo; p + len <= top && !Open(busy, p, len);
                     p++) {
                }
                if (p + len > top) {
                    return "no free entity slots";
                }
            }
            memset(busy + p, 1, (p + len < 256 ? len + 1 : 256 - p));
            for (j = lo; j <= hi; j++) {
                m->slot[j] = j - lo + p;
            }
        }
    }
    if (fh[0] && fh[1] && fl[1] <= fh[0] && fh[1] >= fl[0]) {
        m->df = fh[0] + 1 - fl[1];
        if (fh[1] + m->df > 255) {
            return "no free spawn flags";
        }
    }
    return NULL;
}

static u16* JoinList(const u16* pa, s32 na, const u16* pb, s32 nb, s32 key,
                     s32 dx, const Remap* m) {
    u16* out = malloc((na + nb + 2) * REC * sizeof(u16));
    u16 *e, t[REC];
    s32 i, j, slot, flag;

    if (!out) {
        return NULL;
    }

    memcpy(out, pa, (na + 1) * REC * sizeof(u16)); // the head and A
    e = out + (na + 1) * REC;
    for (i = 1; i <= nb; i++, e += REC) {
        memcpy(e, pb + i * REC, REC * sizeof(u16));
        slot = m->slot[e[3] & 0xFF];
        flag = e[3] >> 8;
        e[0] += dx;
        e[3] = (flag ? flag + m->df : 0) << 8 | slot;
    }
    memcpy(e, pa + (na + 1) * REC, REC * sizeof(u16)); // the tail
    // ponytail: insertion sort, the lists have a few dozen records
    for (i = 2; i <= na + nb; i++) {
        memcpy(t, out + i * REC, sizeof(t));
        for (j = i - 1; j >= 1 && out[j * REC + key] > t[key]; j--) {
            memcpy(out + (j + 1) * REC, out + j * REC, sizeof(t));
        }
        memcpy(out + (j + 1) * REC, t, sizeof(t));
    }
    return out;
}

static const char* Lists(Stitch* s, const RoomHeader* A, const RoomHeader* B) {
    const u16 *ha, *hb, *va, *vb;
    s32 na, nb;
    Remap m;
    const char* why;

    if (!g_pStObjLayoutHorizontal || !g_pStObjLayoutVertical) {
        return "no entity tables";
    }
    ha = (const u16*)g_pStObjLayoutHorizontal[A->load.objLayoutId];
    hb = (const u16*)g_pStObjLayoutHorizontal[B->load.objLayoutId];
    va = (const u16*)g_pStObjLayoutVertical[A->load.objLayoutId];
    vb = (const u16*)g_pStObjLayoutVertical[B->load.objLayoutId];
    na = Count(ha, 0);
    nb = Count(hb, 0);
    if (na < 0 || nb < 0 || Count(va, 1) != na || Count(vb, 1) != nb) {
        return "an entity list has no head or the lists differ";
    }
    if ((why = Fit(ha, na, hb, nb, &m))) {
        return why;
    }
    s->h = JoinList(ha, na, hb, nb, 0, s->dx, &m);
    s->v = JoinList(va, na, vb, nb, 1, s->dx, &m);
    return s->h && s->v ? NULL : "out of memory";
}

static void Free(Stitch* s) {
    free(s->tiles[0]);
    free(s->tiles[1]);
    free(s->h);
    free(s->v);
    memset(s, 0, sizeof(*s));
}

// Every check of the pair, then the merged layers and lists in s.
static const char* Try(const Overlay* o, s32 n, s32 a, s32 b, Stitch* s) {
    const RoomHeader *A = &o->rooms[a], *B = &o->rooms[b];
    const RoomDef* da = &o->tileLayers[A->load.tileLayoutId];
    const RoomDef* db = &o->tileLayers[B->load.tileLayoutId];
    const LayerDef *fa = da->fg, *fb = db->fg;
    u8 ta = A->load.tilesetId, tb = B->load.tilesetId;
    u8 ga = A->load.objGfxId, gb = B->load.objGfxId;
    s32 wa = (A->right - A->left + 1) * 16, wb = (B->right - B->left + 1) * 16;
    s32 h = (A->bottom - A->top + 1) * 16;
    const char* why;

    memset(s, 0, sizeof(*s));
    if (NoLayer(fa) || NoLayer(fb)) {
        return "a room has no fg layer";
    }
    // 0x80 sends to another room, 0x20 and 0x40 are save and loading rooms
    if ((fa->rect.params | fb->rect.params) & 0xE0) {
        return "a save, loading or redirect room";
    }
    if (fa->tileDef != fb->tileDef) {
        return "the tile sets differ";
    }
    if (BossCell(A) || BossCell(B)) {
        return "a boss door cell, the boss is not defeated";
    }
    if (!OnCells(fa, A) || !OnCells(fb, B)) {
        return "a layer is not on its room's cells";
    }
    if (!Alike(fa, fb, A, B)) {
        return "the fg layer flags differ";
    }
    s->def.bg = da->bg;
    if (!(NoLayer(da->bg) && NoLayer(db->bg)) && da->bg != db->bg &&
        !Alike(da->bg, db->bg, A, B)) {
        return "the bg layers differ";
    }
    if (ta && tb && ta != tb) {
        return "the room palettes differ";
    }
    // a bank 0 room keeps the bank of the room it was entered from, so the
    // other room's bank is what it shows when entered across the border
    if (ga && gb && ga != gb) {
        if (!o->gfxBanks) {
            return "no graphics bank table";
        }
        if (!Bank(o, ga) || !Bank(o, gb)) { // an empty bank loads nothing
            ga = Bank(o, ga) ? ga : 0;
            gb = ga ? 0 : gb;
        } else if (!BanksApart(Bank(o, ga), Bank(o, gb))) {
            return "the object graphics overlap in VRAM";
        }
    }
    if (!Shared(o, n, a, b, A->load.tileLayoutId)) {
        s->layer = A->load.tileLayoutId;
    } else if (!Shared(o, n, a, b, B->load.tileLayoutId)) {
        s->layer = B->load.tileLayoutId;
    } else {
        return "both tile layers are used by other rooms";
    }
    if (Seam(fa, fb, wa, wb, h) < 3) {
        return "the border is closed";
    }
    s->a = a;
    s->b = b;
    s->dx = wa * 16;
    s->wb = wb * 16;
    s->pal = ta ? ta : tb;
    s->gfx = ga ? ga : gb;
    s->gfx2 = ga && gb && ga != gb ? gb : 0;
    if ((why = Lists(s, A, B))) {
        Free(s);
        return why;
    }
    s->fg = *fa;
    s->fg.rect.right = B->right;
    s->fg.layout = s->tiles[0] = JoinTiles(fa->layout, fb->layout, wa, wb, h);
    s->def.fg = &s->fg;
    if (!s->tiles[0]) {
        Free(s);
        return "out of memory";
    }
    if (!NoLayer(da->bg) && da->bg != db->bg) {
        s->bg = *da->bg;
        s->bg.rect.right = B->right;
        s->bg.layout = s->tiles[1] =
            JoinTiles(da->bg->layout, db->bg->layout, wa, wb, h);
        if (!s->tiles[1]) {
            Free(s);
            return "out of memory";
        }
        s->def.bg = &s->bg;
    }
    return NULL;
}

static void FreeAll(void) {
    s32 i;
    for (i = 0; i < s_Count; i++) {
        Free(&s_St[i]);
    }
    s_Count = 0;
    free(s_Rooms);
    s_Rooms = NULL;
    s_RoomCount = 0;
    s_RoomGfx = 0;
}

// the room right of a with the same top and bottom, or -1
static s32 RightOf(const Overlay* o, s32 n, s32 a) {
    const RoomHeader *A = &o->rooms[a], *R;
    s32 i;
    for (i = 0, R = o->rooms; i < n; i++, R++) {
        if (R->load.tilesetId != 0xFF && R->left == A->right + 1 &&
            R->top == A->top && R->bottom == A->bottom) {
            return i;
        }
    }
    return -1;
}

// The group of a pair in the scan of room_stitch = 2: the count of its rooms
// that are larger than one map cell (0: two 1x1 rooms, tried first).
static s32 RoomStitch_Rank(const RoomHeader* a, const RoomHeader* b) {
    return (a->left != a->right || a->top != a->bottom) +
           (b->left != b->right || b->top != b->bottom);
}

// ---- The pair list of room_stitch = 1 -----------------------------------
#define MAX_LIST 256
#define PAIRS_FILE_MAX (64 * 1024)
#define PAIRS_TOKENS 4096

typedef struct {
    char stage[12];
    s16 a, b;
    u8 on;
} PairEntry;

// pairs that were played in the game and look right
static const PairEntry s_Builtin[] = {
    {"no3", 5, 6, 1},
};
static PairEntry s_List[MAX_LIST];
static s32 s_ListCount;
static const char* s_PairsPath = "stitch_pairs.json"; // next to sotn.ini

// a later entry of the same rooms (in any order) replaces the earlier one
static void Put(const char* stage, s32 a, s32 b, s32 on) {
    PairEntry* e;
    for (e = s_List; e < s_List + s_ListCount; e++) {
        if (!strcmp(e->stage, stage) &&
            ((e->a == a && e->b == b) || (e->a == b && e->b == a))) {
            e->on = on;
            return;
        }
    }
    if (s_ListCount == MAX_LIST) {
        fprintf(stderr, "[stitch] %s %d+%d: skipped (the list is full, %d)\n",
                stage, a, b, MAX_LIST);
        return;
    }
    snprintf(e->stage, sizeof(e->stage), "%s", stage);
    e->a = a;
    e->b = b;
    e->on = on;
    s_ListCount++;
}

// the index after the value at i
static s32 SkipTok(const jsmntok_t* t, s32 n, s32 i) {
    s32 pending = 1;
    while (pending > 0 && i < n) {
        pending += t[i].size - 1;
        i++;
    }
    return i;
}

static bool Key(const char* js, const jsmntok_t* t, const char* s) {
    return t->type == JSMN_STRING && t->end - t->start == (s32)strlen(s) &&
           !memcmp(js + t->start, s, strlen(s));
}

// a room number 0..255, or -1
static s32 Num(const char* js, const jsmntok_t* t) {
    s32 i, v = 0, len = t->end - t->start;
    if (t->type != JSMN_PRIMITIVE || len < 1 || len > 3) {
        return -1;
    }
    for (i = 0; i < len; i++) {
        if (js[t->start + i] < '0' || js[t->start + i] > '9') {
            return -1;
        }
        v = v * 10 + js[t->start + i] - '0';
    }
    return v > 255 ? -1 : v;
}

// one {"stage", "a", "b", "enabled"} at token i: NULL (it is in the list),
// or why it is skipped
static const char* Entry(const char* js, const jsmntok_t* t, s32 n, s32 i) {
    char stage[sizeof(s_List[0].stage)] = "";
    s32 a = -1, b = -1, on = 1, k, len, keys = t[i].size;
    const jsmntok_t* v;

    if (t[i].type != JSMN_OBJECT) {
        return "not an object";
    }
    for (k = 0, i++; k < keys && i + 1 < n; k++, i = SkipTok(t, n, i)) {
        v = &t[i + 1];
        len = v->end - v->start;
        if (Key(js, &t[i], "stage")) {
            if (v->type != JSMN_STRING || len < 1 || len >= (s32)sizeof(stage) ||
                strspn(js + v->start, "abcdefghijklmnopqrstuvwxyz0123456789_") <
                    (size_t)len) {
                return "\"stage\" is not a stage name";
            }
            memcpy(stage, js + v->start, len);
            stage[len] = 0;
        } else if (Key(js, &t[i], "a")) {
            a = Num(js, v);
        } else if (Key(js, &t[i], "b")) {
            b = Num(js, v);
        } else if (Key(js, &t[i], "enabled")) {
            if (v->type != JSMN_PRIMITIVE ||
                (js[v->start] != 't' && js[v->start] != 'f')) {
                return "\"enabled\" is not true or false";
            }
            on = js[v->start] == 't';
        }
    }
    if (!stage[0] || a < 0 || b < 0 || a == b) {
        return "it needs \"stage\" and two room numbers \"a\" and \"b\"";
    }
    Put(stage, a, b, on);
    return NULL;
}

// The text of stitch_pairs.json into the list. NULL, or why the whole text
// is refused (then the list is as it was). A wrong entry is skipped with a
// line.
static const char* ParsePairs(const char* js, s32 len) {
    jsmn_parser p;
    jsmntok_t* t;
    const char *why = NULL, *bad;
    s32 n, i = 0, k, count;

    if (len > PAIRS_FILE_MAX) {
        return "the file is too big (limit 65536 bytes)";
    }
    if (!(t = malloc(PAIRS_TOKENS * sizeof(jsmntok_t)))) {
        return "out of memory";
    }
    jsmn_init(&p);
    n = jsmn_parse(&p, js, len, t, PAIRS_TOKENS);
    if (n == JSMN_ERROR_NOMEM) {
        why = "too many items";
    } else if (n < 1) {
        why = "not valid JSON";
    } else if (t[0].type == JSMN_OBJECT) { // {"pairs": [...]}
        for (i = 1, k = 0; k < t[0].size && i < n && !Key(js, &t[i], "pairs");
             k++) {
            i = SkipTok(t, n, i);
        }
        i++;
        if (k == t[0].size || i >= n) {
            why = "no \"pairs\" list";
        }
    }
    if (!why && t[i].type != JSMN_ARRAY) {
        why = "the pairs are not a list";
    }
    if (!why) {
        count = t[i].size;
        for (i++, k = 0; k < count && i < n; k++, i = SkipTok(t, n, i)) {
            if ((bad = Entry(js, t, n, i))) {
                fprintf(stderr, "[stitch] stitch_pairs.json: pair %d skipped "
                                "(%s)\n", k + 1, bad);
            }
        }
    }
    free(t);
    return why;
}

// ---- The replay fingerprint ---------------------------------------------
// Bump when the merge rules change: a replay depends on the merged rooms.
#define STITCH_ALGO 2

// The effective pair list (the built-in pairs and the file, as LoadList left
// them) and the algorithm version, for ModFingerprint (replay.c).
u32 RoomStitch_Fingerprint(void) {
    u32 hash = 2166136261u;
    const PairEntry* e;
    const char* c;
    hash = (hash ^ STITCH_ALGO) * 16777619u;
    if (g_RoomStitch != 1) { // mode 2 scans: no list
        return hash;
    }
    for (e = s_List; e < s_List + s_ListCount; e++) {
        for (c = e->stage; *c; c++) {
            hash = (hash ^ (u8)*c) * 16777619u;
        }
        hash = (hash ^ (u32)e->a) * 16777619u;
        hash = (hash ^ (u32)e->b) * 16777619u;
        hash = (hash ^ e->on) * 16777619u;
    }
    return hash;
}

// the built-in pairs, then the file over them
static void LoadList(void) {
    FILE* f;
    char* text;
    const char* why;
    s32 len, i;

    s_ListCount = 0;
    for (i = 0; i < LEN(s_Builtin); i++) {
        Put(s_Builtin[i].stage, s_Builtin[i].a, s_Builtin[i].b,
            s_Builtin[i].on);
    }
    if (!(f = fopen(s_PairsPath, "rb"))) {
        fprintf(stderr, "[stitch] stitch_pairs.json: no file, the built-in "
                        "pairs only\n");
        return;
    }
    if (!(text = malloc(PAIRS_FILE_MAX + 1))) {
        fclose(f);
        fprintf(stderr, "[stitch] stitch_pairs.json: out of memory, the "
                        "file is ignored\n");
        return;
    }
    len = fread(text, 1, PAIRS_FILE_MAX + 1, f);
    fclose(f);
    if ((why = ParsePairs(text, len))) {
        fprintf(stderr, "[stitch] stitch_pairs.json: %s, the file is "
                        "ignored\n", why);
    }
    free(text);
}

// Rooms with an entity that writes g_Tilemap.fg at indexes made for the width
// of its own room. In a joined room those are other tiles: the no4 wall broke
// and its flag was set, but the way stayed closed (issue 53).
static const struct {
    char stage[5]; // the part before "_sat"
    u8 room;
} s_FixedTiles[] = {
    {"no4", 8},   // EntityBreakableWall
    {"no4", 15},  // the bridge of the Skeleton Ape
    {"no1", 11},  // func_us_801C0B9C
    {"are", 2},   // EntityBreakableCeilingSecret
    {"are", 4},   // EntityCavernDoor
    {"are", 5},   // EntityBossDoors
    {"rare", 2},  // EntityBreakableFloorSecret
    {"rare", 5},  // EntityBossDoors
    {"cat", 13},  // EntitySecretWall
    {"cat", 27},  // EntitySecretWall
    {"rcat", 13}, // EntitySecretWall
    {"rcat", 27}, // EntitySecretWall
    {"rdai", 1},  // EntitySpikes (SPIKES_TILE_WIDTH)
};
static bool FixedTiles(const char* name, s32 room) {
    size_t i, k = strcspn(name, "_");
    for (i = 0; i < LEN(s_FixedTiles); i++) {
        if (s_FixedTiles[i].room == room &&
            strlen(s_FixedTiles[i].stage) == k &&
            !strncmp(s_FixedTiles[i].stage, name, k)) {
            return true;
        }
    }
    return false;
}

// One pair of the scan or of the list. why: NULL, or the reason it is not
// tried. 1: merged.
static s32 Pair(const char* name, const Overlay* o, s32 n, s32 a, s32 b,
                u8* used, const char* why) {
    if (why) {
    } else if (used[a] || used[b]) {
        why = "in another pair";
    } else if (FixedTiles(name, a) || FixedTiles(name, b)) {
        why = "an entity writes tiles for the width of its own room";
    } else if (s_Count == MAX_PAIRS) {
        why = "too many pairs";
    } else {
        why = Try(o, n, a, b, &s_St[s_Count]);
    }
    STITCH_NOTE(a, b, why);
    if (why) {
        fprintf(
            stderr, "[stitch] %s rooms %d+%d: skipped (%s)\n", name, a, b, why);
        return 0;
    }
    used[a] = used[b] = 1;
    s_Count++;
    return 1;
}

static bool Room(const Overlay* o, s32 n, s32 i) {
    return i < n && o->rooms[i].load.tilesetId != 0xFF;
}

// room_stitch = 2: NULL when the picture goes on over the border of room a
// and room b to its right: one of them is one map cell wide and the art
// table of the side strips has every map row of its side there as seamless
static const char* ArtWhy(const char* name, const Overlay* o, s32 a, s32 b) {
    const char* why = "both rooms are longer than one screen";
    const RoomHeader* r;
    s32 k, y;

    for (k = 0; k < 2; k++) { // the right side of a, the left side of b
        r = &o->rooms[k ? b : a];
        if (r->left != r->right) {
            continue; // not in the table
        }
        why = "the picture does not go on over the border";
        for (y = r->top; y <= r->bottom; y++) {
            if (!EDGE_FILL_FULL(EdgeFill_Class(name, k ? b : a, !k, y))) {
                break;
            }
        }
        if (y > r->bottom) {
            return NULL;
        }
    }
    return why;
}

// ponytail: a stage load frees the buffers of the last stage while
// g_Tilemap may still point at them; the new stage loads a room before it
// draws again. Keep them one load longer if a draw in between shows up.
void RoomStitch_HookOverlay(const char* name, Overlay* o) {
    s32 a, b, i, k, n, skipped = 0;
    const PairEntry* e;
    u8* used;
    Stitch* s;

    FreeAll();
    snprintf(s_Stage, sizeof(s_Stage), "%s", name);
    g_RoomStitchUsed = g_RoomStitch; // the port menu shows a change as pending
    if (!g_RoomStitch || !o->rooms || !o->tileLayers) {
        return;
    }
    if (g_PcStageLayerRenderer) {
        fprintf(stderr, "[stitch] %s: skipped (a Saturn native stage)\n", name);
        return;
    }
    // a boss overlay: the arena rooms and the boss scripts are not checked
    if ((g_StageId >= STAGE_BO7 && g_StageId <= STAGE_BO0) ||
        (g_StageId >= STAGE_RBO8 && g_StageId <= STAGE_RBO0)) {
        fprintf(stderr, "[stitch] %s: skipped (a boss stage)\n", name);
        return;
    }
    for (n = 0; o->rooms[n].left != 0x40; n++) {
    }
    if (!(used = calloc(n, 1))) {
        fprintf(stderr, "[stitch] %s: skipped (out of memory)\n", name);
        return;
    }
    if (g_RoomStitch == 1) {
        LoadList();
        for (e = s_List; e < s_List + s_ListCount; e++) {
            if (strcmp(e->stage, name)) {
                // the same stage with its other room table: "no0" in the
                // list, "no0_sat" loaded (the Saturn files are installed)
                k = strcspn(name, "_");
                if (e->on && k == (s32)strcspn(e->stage, "_") &&
                    !strncmp(e->stage, name, k)) {
                    fprintf(stderr,
                            "[stitch] %s rooms %d+%d: skipped (the list "
                            "names the room table %s, the game loaded %s)\n",
                            name, e->a, e->b, e->stage, name);
                }
                continue;
            }
            a = e->a;
            b = e->b;
            if (!e->on) {
                fprintf(stderr, "[stitch] %s rooms %d+%d: off in the list\n",
                        name, a, b);
            } else if (!Room(o, n, a) || !Room(o, n, b)) {
                skipped += !Pair(name, o, n, a, b, used, "no such room");
            } else if (RightOf(o, n, a) == b) {
                skipped += !Pair(name, o, n, a, b, used, NULL);
            } else {
                skipped += !Pair(
                    name, o, n, b, a, used,
                    RightOf(o, n, b) == a
                        ? NULL
                        : "the rooms are not side by side at one height");
            }
        }
    } else {
        // A room joins one neighbour only, so the order decides who wins a
        // room with two candidates: first the pairs of two rooms of one
        // map cell, then one such room with a longer room, then the rest;
        // room table order inside each group (RoomStitch_Rank).
        for (k = 0; k < 3; k++) {
            for (a = 0; a < n; a++) {
                if (Room(o, n, a) && (b = RightOf(o, n, a)) >= 0 &&
                    RoomStitch_Rank(&o->rooms[a], &o->rooms[b]) == k) {
                    skipped += !Pair(
                        name, o, n, a, b, used, ArtWhy(name, o, a, b));
                }
            }
        }
    }
    free(used);
    if (s_Count) {
        s_RoomCount = n;
        s_Rooms = malloc((n + 1) * sizeof(RoomHeader));
        if (!s_Rooms) {
            fprintf(stderr, "[stitch] %s: skipped (out of memory)\n", name);
            FreeAll();
            return;
        }
        memcpy(s_Rooms, o->rooms, (n + 1) * sizeof(RoomHeader));
        for (i = 0; i < s_Count; i++) {
            s = &s_St[i];
            for (k = 0; k < 2; k++) {
                RoomHeader* r = &s_Rooms[k ? s->b : s->a];
                r->left = o->rooms[s->a].left;
                r->right = o->rooms[s->b].right;
                r->load.tileLayoutId = s->layer;
                r->load.objLayoutId = o->rooms[s->a].load.objLayoutId;
                r->load.tilesetId = s->pal;
                r->load.objGfxId = s->gfx;
            }
            fprintf(stderr,
                    "[stitch] %s rooms %d+%d: merged, %dx%d px, banks %d+%d\n",
                    name, s->a, s->b, s->dx + s->wb,
                    (s->fg.rect.bottom - s->fg.rect.top + 1) * 256, s->gfx,
                    s->gfx2);
        }
        o->rooms = s_Rooms;
    }
    fprintf(stderr, "[stitch] %s: %d merged, %d skipped\n", name, s_Count,
            skipped);
}

const RoomDef* RoomStitch_TileLayer(s32 index) {
    s32 i;
    for (i = 0; i < s_Count; i++) {
        if (s_St[i].layer == index) {
            return &s_St[i].def;
        }
    }
    return &g_api.o.tileLayers[index];
}

void RoomStitch_Layouts(u16** h, u16** v) {
    s32 i;
    for (i = 0; i < s_Count; i++) {
        if (g_Tilemap.fg == s_St[i].fg.layout) {
            *h = s_St[i].h;
            *v = s_St[i].v;
            return;
        }
    }
}

s32 RoomStitch_ArrivalDx(s32 room, s32 inverted) {
    s32 i;
    for (i = 0; i < s_Count; i++) {
        // the arrival x of the inverted castle counts from the right edge
        if (!inverted && room == s_St[i].b) {
            return s_St[i].dx;
        }
        if (inverted && room == s_St[i].a) {
            return -s_St[i].wb;
        }
    }
    return 0;
}

void RoomStitch_RoomGfx(const RoomLoadDef* def) {
    uintptr_t at = (uintptr_t)(def - 1), lo = (uintptr_t)s_Rooms;
    s32 i, room;
    s_RoomGfx = 0;
    if (!s_Rooms || at < lo || at >= lo + s_RoomCount * sizeof(RoomHeader)) {
        return;
    }
    room = (s32)((at - lo) / sizeof(RoomHeader));
    for (i = 0; i < s_Count; i++) {
        if ((room == s_St[i].a || room == s_St[i].b) && s_St[i].gfx2) {
            s_RoomGfx = s_St[i].gfx2 + 0x7FFF;
            LoadGfxAsync(s_RoomGfx);
        }
    }
}

void RoomStitch_MenuGfx(void) {
    if (s_RoomGfx) {
        LoadGfxAsync(s_RoomGfx);
    }
}
