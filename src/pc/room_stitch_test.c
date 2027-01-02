// SPDX-License-Identifier: AGPL-3.0-or-later
// Host test of src/pc/room_stitch.c: the pair scan of every stage on the
// extracted PS1 tables (assets/st/<stage>: rooms.json, layers.json, the
// tilemaps and collisions, entity_layouts.json, graphics_banks.json), and
// on the Saturn _sat tables if their folder is given. It prints, for each
// stage, the merged pairs and the skipped ones with their reason, and
// checks that a merge keeps every entity record of both rooms and leaves
// the other rooms' rows as they were. Then the pair list of room_stitch = 1
// (the stitch_pairs.json parser, the built-in pairs, the three modes).
// Build: cmake --build <build> --target room_stitch_test
// Run:   room_stitch_test src/dra/5087C.c assets/st
//                         [build/<x>/saturn_stitches/assets]
// With --offline alone: only the tests that need no extracted data (the pair
// list parser, the fingerprint, ArrivalDx, the graphics bank overlap).
// With --json FILE first: also write every room and every pair with its
// check result (tools/stitch_editor/build_page.py --scan reads it).
#define _DEFAULT_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <unistd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int a, b;
    const char* why;
} Note;
static Note s_Notes[256];
static int s_NoteCount;
#define STITCH_NOTE(a, b, why)                                                 \
    (s_NoteCount < 256 ? (void)(s_Notes[s_NoteCount++] = (Note){a, b, why})   \
                       : (void)0)
#include "room_stitch.c"
#undef NDEBUG
#include <assert.h>

GameApi g_api;
Tilemap g_Tilemap;
Stages g_StageId;
LayoutEntity** g_pStObjLayoutHorizontal;
LayoutEntity** g_pStObjLayoutVertical;
bool (*g_PcStageLayerRenderer)(void);
void LoadGfxAsync(s32 gfxId) { (void)gfxId; }

// the boss door cells of src/dra/5087C.c, with the stage as a name; the
// stage under test gets id 1, the others 2
RoomBossTeleport g_RoomBossTeleports[64];
static struct {
    int x, y;
    char stage[16];
} s_Boss[64];
static int s_BossCount, s_Defeated; // s_Defeated: every boss is defeated
s32 TimeAttackController(TimeAttackEvents eventId, TimeAttackActions action) {
    (void)eventId;
    (void)action;
    return s_Defeated;
}

static void ReadBossCells(const char* dra) {
    FILE* f = fopen(dra, "r");
    char line[256], name[32];
    int on = 0, x, y;
    assert(f);
    while (fgets(line, sizeof(line), f)) {
        if (strstr(line, "RoomBossTeleport g_RoomBossTeleports[]")) {
            on = 1;
        } else if (on && strstr(line, "};")) {
            break;
        } else if (on && sscanf(line, " {%i, %i, STAGE_%31[A-Z0-9]", &x, &y,
                                name) == 3) {
            s_Boss[s_BossCount].x = x;
            s_Boss[s_BossCount].y = y;
            for (x = 0; name[x]; x++) {
                name[x] = tolower((unsigned char)name[x]);
            }
            snprintf(s_Boss[s_BossCount++].stage, 16, "%.15s", name);
        }
    }
    fclose(f);
    assert(s_BossCount > 20);
}

static void BossTable(const char* label) {
    int i;
    size_t n = strcspn(label, "_");
    for (i = 0; i < s_BossCount; i++) {
        g_RoomBossTeleports[i].x = s_Boss[i].x;
        g_RoomBossTeleports[i].y = s_Boss[i].y;
        g_RoomBossTeleports[i].stageId =
            strlen(s_Boss[i].stage) == n &&
                    !strncmp(s_Boss[i].stage, label, n)
                ? 1
                : 2;
        g_RoomBossTeleports[i].eventId = 1;
    }
    g_RoomBossTeleports[i].x = 0x80;
    g_StageId = !strncmp(label, "bo", 2) || !strncmp(label, "rbo", 3) ||
                        !strncmp(label, "mar", 3)
                    ? STAGE_BO0 // the hook skips a boss overlay
                    : 1;
}

// a small JSON reader: objects, arrays, strings, numbers, true/false/null
typedef struct J {
    char t; // '{', '[', 's' or 'n'
    double n;
    char* s;
    struct J** kid;
    char** key;
    int len;
} J;
static const char* P;

static void Ws(void) {
    while (*P && isspace((unsigned char)*P)) {
        P++;
    }
}

static char* Str(void) {
    const char* b = ++P;
    char* s;
    while (*P != '"') {
        P += *P == '\\' ? 2 : 1;
    }
    s = strndup(b, P - b);
    P++;
    return s;
}

static J* Parse(void) {
    J* j = calloc(1, sizeof(J));
    char close;
    Ws();
    if (*P == '{' || *P == '[') {
        close = *P == '{' ? '}' : ']';
        j->t = *P++;
        for (Ws(); *P != close; Ws()) {
            j->kid = realloc(j->kid, (j->len + 1) * sizeof(J*));
            j->key = realloc(j->key, (j->len + 1) * sizeof(char*));
            j->key[j->len] = NULL;
            if (j->t == '{') {
                j->key[j->len] = Str();
                Ws();
                P++; // ':'
            }
            j->kid[j->len++] = Parse();
            Ws();
            if (*P == ',') {
                P++;
            }
        }
        P++;
    } else if (*P == '"') {
        j->t = 's';
        j->s = Str();
    } else if (isalpha((unsigned char)*P)) {
        j->t = 'n';
        j->n = *P == 't';
        while (isalpha((unsigned char)*P)) {
            P++;
        }
    } else {
        j->t = 'n';
        j->n = strtod(P, (char**)&P);
    }
    return j;
}

static const J* Get(const J* o, const char* k) {
    int i;
    for (i = 0; o && o->t == '{' && i < o->len; i++) {
        if (!strcmp(o->key[i], k)) {
            return o->kid[i];
        }
    }
    return NULL;
}

static int Int(const J* o, const char* k) {
    const J* v = Get(o, k);
    return v ? (int)v->n : 0;
}

static void* ReadAll(const char* dir, const char* name, long* size) {
    char path[512];
    FILE* f;
    char* buf;
    long n;
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    if (!(f = fopen(path, "rb"))) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = malloc(n + 1);
    if (fread(buf, 1, n, f) != (size_t)n) {
        n = 0;
    }
    buf[n] = 0;
    fclose(f);
    if (size) {
        *size = n;
    }
    return buf;
}

static J* ReadJson(const char* dir, const char* name) {
    char* text = ReadAll(dir, name, NULL);
    if (!text) {
        return NULL;
    }
    P = text;
    return Parse();
}

// the tile definitions of a stage by file name (only the collisions count)
static struct {
    char name[64];
    TileDefinition def;
} s_Defs[16];
static int s_DefCount;

static TileDefinition* Def(const char* dir, const char* name) {
    int i;
    J* j;
    for (i = 0; i < s_DefCount; i++) {
        if (!strcmp(s_Defs[i].name, name)) {
            return &s_Defs[i].def;
        }
    }
    assert(s_DefCount < 16 && (j = ReadJson(dir, name)));
    snprintf(s_Defs[s_DefCount].name, 64, "%s", name);
    s_Defs[s_DefCount].def.collision =
        ReadAll(dir, Get(j, "collisions")->s, NULL);
    assert(s_Defs[s_DefCount].def.collision);
    return &s_Defs[s_DefCount++].def;
}

static LayerDef s_NoLayer;

static LayerDef* Layer(const char* dir, const J* l) {
    LayerDef* d;
    if (!l || !Get(l, "data")) {
        return &s_NoLayer;
    }
    d = calloc(1, sizeof(LayerDef));
    d->layout = ReadAll(dir, Get(l, "data")->s, NULL);
    assert(d->layout);
    d->tileDef = Def(dir, Get(l, "tiledef")->s);
    d->rect.left = Int(l, "left");
    d->rect.top = Int(l, "top");
    d->rect.right = Int(l, "right");
    d->rect.bottom = Int(l, "bottom");
    d->rect.params = Int(l, "scrollMode") | Int(l, "hideOnMap") << 4 |
                     Int(l, "isSaveRoom") << 5 |
                     Int(l, "isLoadingRoom") << 6 | Int(l, "unusedFlag") << 7;
    d->zPriority = Int(l, "zPriority");
    d->flags = Int(l, "flags");
    return d;
}

// entity_layouts.json: lists of records with head and tail, in x order;
// yOrder is the place of a record in the y-sorted list
static int Layouts(const char* dir) {
    J* j = ReadJson(dir, "entity_layouts.json");
    const J *ents, *idx, *l, *e;
    u16 **h, **v;
    int i, k;

    g_pStObjLayoutHorizontal = g_pStObjLayoutVertical = NULL;
    if (!j) {
        return 0;
    }
    ents = Get(j, "entities");
    idx = Get(j, "indices");
    h = calloc(ents->len, sizeof(u16*));
    v = calloc(ents->len, sizeof(u16*));
    for (i = 0; i < ents->len; i++) {
        l = ents->kid[i];
        h[i] = calloc(l->len * REC, sizeof(u16));
        v[i] = calloc(l->len * REC, sizeof(u16));
        for (k = 0; k < l->len; k++) {
            u16 rec[REC];
            e = l->kid[k];
            rec[0] = (u16)Int(e, "x");
            rec[1] = (u16)Int(e, "y");
            rec[2] = 0;
            rec[3] = Int(e, "slot") | Int(e, "spawnId") << 8;
            rec[4] = Int(e, "params");
            memcpy(h[i] + k * REC, rec, sizeof(rec));
            memcpy(v[i] + Int(e, "yOrder") * REC, rec, sizeof(rec));
        }
    }
    g_pStObjLayoutHorizontal = calloc(idx->len, sizeof(LayoutEntity*));
    g_pStObjLayoutVertical = calloc(idx->len, sizeof(LayoutEntity*));
    for (i = 0; i < idx->len; i++) {
        g_pStObjLayoutHorizontal[i] = (LayoutEntity*)h[(int)idx->kid[i]->n];
        g_pStObjLayoutVertical[i] = (LayoutEntity*)v[(int)idx->kid[i]->n];
    }
    return 1;
}

// The stages without graphics_banks.json: the generated
// src/st/<stage>/gen/[us/]graphics_banks.h ("assets" -> "src" in dir).
static GfxBank** HeaderBanks(const char* dir) {
    static struct {
        char name[48];
        GfxBank* bank;
    } b[64];
    char path[512], line[256], name[48];
    const char* at = strstr(dir, "/assets/");
    GfxBank** out;
    FILE* f = NULL;
    int nb = 0, n = 0, i, k = 0, x, y, w, h;
    if (at) {
        snprintf(path, sizeof(path), "%.*s/src/%s/gen/us/graphics_banks.h",
                 (int)(at - dir), dir, at + 8);
        if (!(f = fopen(path, "r"))) {
            strcpy(strstr(path, "/us/"), "/graphics_banks.h");
            f = fopen(path, "r");
        }
    }
    if (!f) {
        return NULL;
    }
    out = calloc(64, sizeof(GfxBank*));
    while (fgets(line, sizeof(line), f)) {
        if (sscanf(line, "static u_long* %47[a-z0-9_][] = {", name) == 1) {
            assert(nb < 64);
            snprintf(b[nb].name, 48, "%s", name);
            b[nb++].bank = calloc(1, sizeof(GfxBank) + 64 * sizeof(GfxEntry));
            k = 0;
        } else if (strstr(line, "GFX_BANK_NONE,")) {
            b[nb - 1].bank->kind = GFX_BANK_NONE;
        } else if (strstr(line, "GFX_BANK_COMPRESSED,")) {
            b[nb - 1].bank->kind = GFX_BANK_COMPRESSED;
        } else if (sscanf(line, " GFX_ENTRY(%i, %i, %i, %i,", &x, &y, &w,
                          &h) == 4) {
            b[nb - 1].bank->entries[k].xy = (u_long*)(uintptr_t)(x << 16 | y); // Rect: x = xy >> 16
            b[nb - 1].bank->entries[k++].wh =
                (u_long*)(uintptr_t)(h | w << 16);
            b[nb - 1].bank->entries[k].xy = (u_long*)(uintptr_t)0xFFFFFFFF;
        } else if (strstr(line, "_gfxbank_") &&
                   sscanf(line, " %47[a-z0-9_],", name) == 1) {
            for (i = 0; i < nb && strcmp(b[i].name, name); i++) {
            }
            assert(i < nb && n < 64);
            out[n++] = b[i].bank;
        }
    }
    fclose(f);
    return out;
}

// graphics_banks.json: x is the low half of xy, as GFX_ENTRY writes it
static GfxBank** Banks(const char* dir) {
    J* j = ReadJson(dir, "graphics_banks.json");
    const J *banks, *b, *e;
    GfxBank** out;
    int i, k;
    if (!j || !(banks = Get(j, "banks"))) {
        return HeaderBanks(dir);
    }
    out = calloc(banks->len, sizeof(GfxBank*));
    for (i = 0; i < banks->len; i++) {
        b = banks->kid[i];
        e = Get(b, "entries");
        out[i] = calloc(
            1, sizeof(GfxBank) + ((e ? e->len : 0) + 1) * sizeof(GfxEntry));
        out[i]->kind = Int(b, "kind");
        for (k = 0; e && k < e->len; k++) {
            const J* x = e->kid[k];
            if (!Get(x, "name")) {
                break;
            }
            out[i]->entries[k].xy =
                (u_long*)(uintptr_t)(Int(x, "x") | Int(x, "y") << 16);
            out[i]->entries[k].wh = (u_long*)(uintptr_t)(
                Int(x, "height") | Int(x, "width") << 16);
            out[i]->entries[k].data = (u_long*)strdup(Get(x, "name")->s);
        }
        out[i]->entries[k].xy = (u_long*)(uintptr_t)0xFFFFFFFF;
    }
    return out;
}

static int s_Merged, s_Skipped, s_Stages;
static int s_Mode = 2; // room_stitch of the next Stage()
static int s_Quiet;    // the list tests print nothing
static FILE* s_Json;   // --json

// the second pass (every boss defeated) only counts
#include <stdarg.h>
static void Say(const char* fmt, ...) {
    va_list ap;
    if (s_Defeated || s_Quiet) {
        return;
    }
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
}

// the reasons of one stage and of all stages
typedef struct {
    const char* why;
    int n;
} Tally;
static Tally s_All[32];

static void Add(Tally* t, const char* why) {
    int i;
    for (i = 0; i < 32 && t[i].why && strcmp(t[i].why, why); i++) {
    }
    assert(i < 32);
    t[i].why = why;
    t[i].n++;
}

static bool HasRecord(const u16* list, const u16* rec, s32 dx) {
    const u16* p;
    for (p = list + REC; p[0] != 0xFFFF; p += REC) {
        if (p[0] == (u16)(rec[0] + dx) && p[1] == rec[1] && p[2] == rec[2] &&
            p[4] == rec[4]) {
            return true;
        }
    }
    return false;
}

static int BandOf(int slot) {
    int k;
    for (k = 0; k < BANDS; k++) {
        if (slot >= s_Bands[k].lo && slot <= s_Bands[k].hi) {
            return k;
        }
    }
    return -1;
}

// how many records of the list are rec moved by dx
static int KeyN(const u16* list, const u16* rec, s32 dx) {
    const u16* p;
    int n = 0;
    for (p = list + REC; p[0] != 0xFFFF; p += REC) {
        n += p[0] == (u16)(rec[0] + dx) && p[1] == rec[1] && p[2] == rec[2] &&
             p[4] == rec[4];
    }
    return n;
}

// the slot of the merged record of rec (a B record moved by dx), or -1
static int NewSlot(const u16* list, const u16* rec, s32 dx) {
    const u16* p;
    for (p = list + REC; p[0] != 0xFFFF; p += REC) {
        if (p[0] == (u16)(rec[0] + dx) && p[1] == rec[1] && p[2] == rec[2] &&
            p[4] == rec[4]) {
            return p[3] & 0xFF;
        }
    }
    return -1;
}

static void CheckMerge(const RoomHeader* orig, const Stitch* s) {
    const u16* ha =
        (const u16*)g_pStObjLayoutHorizontal[orig[s->a].load.objLayoutId];
    const u16* hb =
        (const u16*)g_pStObjLayoutHorizontal[orig[s->b].load.objLayoutId];
    s32 na = Count(ha, 0), nb = Count(hb, 0), i, k;

    // no record of A or B is lost
    assert(Count(s->h, 0) == na + nb && Count(s->v, 1) == na + nb);
    for (i = 1; i <= na; i++) {
        assert(HasRecord(s->h, ha + i * REC, 0));
    }
    for (i = 1; i <= nb; i++) {
        assert(HasRecord(s->h, hb + i * REC, s->dx));
    }
    // a moved B record shares no slot and no spawn flag with an A record
    for (i = 1; i <= na + nb; i++) {
        const u16* p = s->h + i * REC;
        if (p[0] < s->dx || HasRecord(hb, p, -s->dx) == false) {
            continue;
        }
        for (k = 1; k <= na; k++) {
            assert((ha[k * REC + 3] & 0xFF) != (p[3] & 0xFF));
            assert(!(p[3] >> 8) || (ha[k * REC + 3] >> 8) != (p[3] >> 8));
        }
    }
    // the part slots after a B record (TAIL) are clear of A's slots and of
    // A's own parts, and the other way round; a B record that moved stays in
    // its band; B's slots stay apart. Only records with a key of their own
    // (x, y, id, params) can be followed into the merged list.
    for (i = 1; i <= nb; i++) {
        int so = hb[i * REC + 3] & 0xFF, sn, sa;
        if (KeyN(hb, hb + i * REC, 0) != 1 ||
            KeyN(s->h, hb + i * REC, s->dx) != 1) {
            continue;
        }
        sn = NewSlot(s->h, hb + i * REC, s->dx);
        assert(sn >= 0 && BandOf(so) == BandOf(sn));
        for (k = 1; k <= na; k++) {
            sa = ha[k * REC + 3] & 0xFF;
            assert(sn + TAIL < sa || sa + TAIL < sn);
        }
        for (k = i + 1; k <= nb; k++) {
            if ((hb[k * REC + 3] & 0xFF) != so &&
                KeyN(hb, hb + k * REC, 0) == 1 &&
                KeyN(s->h, hb + k * REC, s->dx) == 1) {
                assert(NewSlot(s->h, hb + k * REC, s->dx) != sn);
            }
        }
    }
    assert(s->fg.rect.left == orig[s->a].left &&
           s->fg.rect.right == orig[s->b].right);
}

// --json: the rooms of a stage and each pair of the scan, tried alone (no
// "in another pair"), with the bosses alive (why) and defeated (why_done)
static void Candidates(const char* label, const Overlay* o, int n) {
    static int stages;
    const RoomHeader* r;
    const LayerDef* fg;
    const char* why[2];
    Stitch st;
    int i, k, b, d, first = 1;
    bool boss = g_StageId == STAGE_BO0;

    fprintf(s_Json, "%s{\"stage\":\"%s\",\"rooms\":[", stages++ ? ",\n" : "",
            label);
    for (i = 0, r = o->rooms; i < n; i++, r++) {
        bool door = r->load.tilesetId == 0xFF; // a way to another stage
        fg = door ? NULL : o->tileLayers[r->load.tileLayoutId].fg;
        k = fg && fg->tileDef ? fg->rect.params : 0;
        fprintf(s_Json,
                "%s{\"i\":%d,\"l\":%d,\"t\":%d,\"r\":%d,\"b\":%d,"
                "\"kind\":\"%s\",\"gfx\":%d,\"ents\":%d}",
                i ? "," : "", i, r->left, r->top, r->right, r->bottom,
                door       ? "exit"
                : k & 0x20 ? "save"
                : k & 0x40 ? "loading"
                : k & 0x80 ? "redirect"
                           : "",
                door ? 0 : r->load.objGfxId,
                door || !g_pStObjLayoutHorizontal
                    ? 0
                    : Count((const u16*)g_pStObjLayoutHorizontal
                                [r->load.objLayoutId],
                            0));
    }
    fprintf(s_Json, "],\"pairs\":[");
    for (i = 0; i < n; i++) {
        if (!Room(o, n, i) || (b = RightOf(o, n, i)) < 0) {
            continue;
        }
        for (d = 0; d < 2; d++) {
            s_Defeated = d;
            why[d] = boss ? "a boss stage" : Try(o, n, i, b, &st);
            if (!boss && !why[d]) {
                Free(&st);
            }
        }
        s_Defeated = 0;
        for (k = 0, d = 0; k < LEN(s_Builtin); k++) {
            d |= !strcmp(s_Builtin[k].stage, label) && s_Builtin[k].a == i &&
                 s_Builtin[k].b == b;
        }
        fprintf(s_Json, "%s{\"a\":%d,\"b\":%d", first ? "" : ",", i, b);
        first = 0;
        for (k = 0; k < 2; k++) {
            fprintf(s_Json, why[k] ? ",\"%s\":\"%s\"" : ",\"%s\":null",
                    k ? "why_done" : "why", why[k]);
        }
        fprintf(s_Json, ",\"builtin\":%s}", d ? "true" : "false");
    }
    fprintf(s_Json, "]}");
}

static void Stage(const char* dir, const char* label) {
    J *rooms, *layers;
    RoomHeader* rh;
    RoomDef* td;
    Overlay o;
    int i, n, k, pairs[64][2], np = 0;

    if (!(rooms = ReadJson(dir, "rooms.json")) ||
        !(layers = ReadJson(dir, "layers.json"))) {
        Say("%-9s no rooms.json or layers.json, not scanned\n", label);
        return;
    }
    s_DefCount = 0;
    n = rooms->len;
    rh = calloc(n + 1, sizeof(RoomHeader));
    for (i = 0; i < n; i++) {
        const J* r = rooms->kid[i];
        rh[i].left = Int(r, "left");
        rh[i].top = Int(r, "top");
        rh[i].right = Int(r, "right");
        rh[i].bottom = Int(r, "bottom");
        rh[i].load.tileLayoutId = Int(r, "layerId");
        rh[i].load.tilesetId = Int(r, "tileDefId") < 0 ? 0xFF : Int(r, "tileDefId");
        rh[i].load.objGfxId = Int(r, "entityGfxId");
        rh[i].load.objLayoutId = Int(r, "entityLayoutId");
    }
    rh[n].left = 0x40;
    td = calloc(layers->len, sizeof(RoomDef));
    for (i = 0; i < layers->len; i++) {
        td[i].fg = Layer(dir, Get(layers->kid[i], "fg"));
        td[i].bg = Layer(dir, Get(layers->kid[i], "bg"));
    }
    memset(&o, 0, sizeof(o));
    o.rooms = rh;
    o.tileLayers = td;
    o.gfxBanks = Banks(dir);
    Layouts(dir);
    g_api.o = o;

    s_NoteCount = 0;
    g_RoomStitch = s_Mode;
    BossTable(label);
    if (s_Json && !s_Defeated && !s_Quiet) {
        Candidates(label, &o, n);
    }
    RoomStitch_HookOverlay(label, &o);
    g_api.o = o;

    Say("%-9s merged %2d, skipped %2d", label, s_Count,
           s_NoteCount - s_Count);
    for (i = 0; i < s_NoteCount; i++) {
        if (s_Notes[i].why && !s_Defeated && !s_Quiet) {
            Add(s_All, s_Notes[i].why);
        } else if (!s_Notes[i].why) {
            pairs[np][0] = s_Notes[i].a;
            pairs[np++][1] = s_Notes[i].b;
        }
    }
    Say("\n");
    for (i = 0; s_Defeated && !s_Quiet && i < np; i++) { // pass 2: the list
        printf("  %s %d+%d", label, pairs[i][0], pairs[i][1]);
    }
    for (i = 0; i < np; i++) {
        const RoomHeader* a = &rh[pairs[i][0]];
        const RoomHeader* b = &rh[pairs[i][1]];
        Say("    merged  %d+%d  cells x %d-%d, y %d-%d\n", pairs[i][0],
               pairs[i][1], a->left, b->right, a->top, a->bottom);
    }
    for (i = 0; i < s_NoteCount; i++) {
        if (s_Notes[i].why) {
            Say("    skipped %d+%d  %s\n", s_Notes[i].a, s_Notes[i].b,
                   s_Notes[i].why);
        }
    }

    // a merge keeps both rooms' entities; the other rows are untouched
    assert(np == s_Count);
    for (i = 0; i < s_Count; i++) {
        CheckMerge(rh, &s_St[i]);
        assert(o.rooms[s_St[i].a].left == rh[s_St[i].a].left &&
               o.rooms[s_St[i].b].right == rh[s_St[i].b].right);
        assert(RoomStitch_TileLayer(s_St[i].layer) == &s_St[i].def);
    }
    for (k = 0; k < n; k++) {
        bool in = false;
        for (i = 0; i < s_Count; i++) {
            in |= k == s_St[i].a || k == s_St[i].b;
        }
        assert(in || !memcmp(&o.rooms[k], &rh[k], sizeof(RoomHeader)));
    }
    assert(s_Count || o.rooms == rh);
    s_Merged += s_Count;
    s_Skipped += s_NoteCount - s_Count;
    s_Stages++;
}

static int Cmp(const void* a, const void* b) {
    return strcmp(*(char* const*)a, *(char* const*)b);
}

static void Folder(const char* root, const char* suffix) {
    DIR* d = opendir(root);
    struct dirent* e;
    char *names[128], dir[512], label[32];
    int n = 0, i;
    assert(d);
    while ((e = readdir(d))) {
        if (e->d_name[0] != '.' && e->d_type == DT_DIR) {
            assert(n < 128);
            names[n++] = strdup(e->d_name);
        }
    }
    closedir(d);
    qsort(names, n, sizeof(char*), Cmp);
    for (i = 0; i < n; i++) {
        snprintf(dir, sizeof(dir), "%s/%s", root, names[i]);
        snprintf(label, sizeof(label), "%s%s", names[i], suffix);
        Stage(dir, label);
    }
}

static void Run(int argc, char** argv) {
    s_Stages = s_Merged = s_Skipped = 0;
    Folder(argv[2], "");
    if (argc > 3) {
        Folder(argv[3], "_sat");
    }
}

// ---- the pair list of room_stitch = 1 ------------------------------------
static const PairEntry* Listed(const char* stage, int a, int b) {
    int i;
    for (i = 0; i < s_ListCount; i++) {
        if (!strcmp(s_List[i].stage, stage) && s_List[i].a == a &&
            s_List[i].b == b) {
            return &s_List[i];
        }
    }
    return NULL;
}

static const char* Text(const char* js) { return ParsePairs(js, strlen(js)); }

static void WriteFile(const char* path, const char* text) {
    FILE* f = fopen(path, "wb");
    assert(f && fputs(text, f) >= 0 && !fclose(f));
}

// the parser: text into the list, no stage data
static void ParserTests(void) {
    // what stitch_editor.html exports: a version, and a mark the game ignores
    static const char page[] =
        "{\n \"version\": 1,\n \"pairs\": [\n"
        "  {\"stage\": \"no3\", \"a\": 5, \"b\": 6, \"enabled\": false},\n"
        "  {\"stage\": \"cat\", \"a\": 13, \"b\": 14, \"enabled\": true},\n"
        "  {\"stage\": \"no0_sat\", \"a\": 14, \"b\": 25, \"enabled\": true,"
        " \"want\": true}\n ]\n}\n";
    char* big;
    int i;

    s_ListCount = 0;
    assert(!Text(page) && s_ListCount == 3);
    assert(Listed("no3", 5, 6) && !Listed("no3", 5, 6)->on);
    assert(Listed("cat", 13, 14)->on && Listed("no0_sat", 14, 25)->on);

    // the list alone; "enabled" is true when it is not there
    s_ListCount = 0;
    assert(!Text("[{\"stage\":\"are\",\"a\":1,\"b\":2}]"));
    assert(s_ListCount == 1 && Listed("are", 1, 2)->on);
    // the same rooms again, in the other order: the later entry wins
    assert(!Text("[{\"stage\":\"are\",\"b\":1,\"a\":2,\"enabled\":false}]"));
    assert(s_ListCount == 1 && !Listed("are", 1, 2)->on);
    assert(!Text("[]") && !Text("{\"pairs\":[]}") && s_ListCount == 1);

    // a wrong entry is skipped, the others are taken
    s_ListCount = 0;
    assert(!Text("[{\"stage\":\"are\",\"a\":1},"           // no b
                 "{\"stage\":\"are\",\"a\":3,\"b\":3},"     // one room
                 "{\"stage\":\"are\",\"a\":-1,\"b\":3},"    // no room number
                 "{\"stage\":\"are\",\"a\":\"1\",\"b\":3}," // a string
                 "{\"stage\":\"are\",\"a\":1,\"b\":256},"   // past 255
                 "{\"stage\":\"ARE 1\",\"a\":1,\"b\":2},"   // no stage name
                 "{\"stage\":\"a_very_long_stage\",\"a\":1,\"b\":2},"
                 "{\"stage\":7,\"a\":1,\"b\":2},"
                 "{\"a\":1,\"b\":2},"
                 "{\"stage\":\"are\",\"a\":1,\"b\":2,\"enabled\":1},"
                 "7, \"x\", [1, 2],"
                 "{\"stage\":\"lib\",\"a\":1,\"b\":2,\"x\":{\"y\":[1,{}]}}]"));
    assert(s_ListCount == 1 && Listed("lib", 1, 2));

    // a broken text is refused whole: the list stays as it was
    assert(Text("") && Text("{") &&
           Text("[{\"stage\":\"are\",\"a\":1,\"b\":2}"));
    assert(Text("7") && Text("\"pairs\"") && Text("{\"pairs\":7}"));
    assert(Text("{\"version\":1}"));
    assert(s_ListCount == 1);
    // past the size limit; then more items than the parser takes
    big = malloc(PAIRS_FILE_MAX + 2);
    memset(big, ' ', PAIRS_FILE_MAX + 1);
    big[0] = '[';
    big[PAIRS_FILE_MAX] = ']';
    big[PAIRS_FILE_MAX + 1] = 0;
    assert(Text(big));
    big[PAIRS_FILE_MAX - 1] = ']';
    big[PAIRS_FILE_MAX] = 0;
    assert(!Text(big));
    for (i = 1; i < PAIRS_FILE_MAX - 8; i += 3) {
        memcpy(big + i, "{},", 3);
    }
    assert(Text(big) && s_ListCount == 1);
    free(big);
    // the list is full: the entries past it are not taken
    s_ListCount = 0;
    for (i = 0; i < MAX_LIST + 4; i++) {
        Put("are", i % 250, 251 + i / 250, 1);
    }
    assert(s_ListCount == MAX_LIST);
}

// the replay fingerprint follows the list: the file, the version, the mode
static void FingerprintTests(void) {
    char file[64];
    u32 h0, h1, h2;
    snprintf(file, sizeof(file), "/tmp/stitch_fp_test_%d.json", (int)getpid());
    s_PairsPath = file;
    g_RoomStitch = 1;
    WriteFile(file, "[{\"stage\":\"cat\",\"a\":13,\"b\":14}]");
    s_Quiet = 1;
    LoadList();
    h0 = RoomStitch_Fingerprint();
    LoadList();
    assert(RoomStitch_Fingerprint() == h0); // the same file, the same value
    WriteFile(file, "[{\"stage\":\"cat\",\"a\":13,\"b\":14,"
                    "\"enabled\":false}]");
    LoadList();
    h1 = RoomStitch_Fingerprint();
    WriteFile(file, "[{\"stage\":\"cat\",\"a\":12,\"b\":13}]");
    LoadList();
    h2 = RoomStitch_Fingerprint();
    assert(h1 != h0 && h2 != h0 && h2 != h1);
    g_RoomStitch = 2; // the scan has no list
    assert(RoomStitch_Fingerprint() != h0);
    LoadList();
    assert(RoomStitch_Fingerprint() == RoomStitch_Fingerprint());
    remove(file);
    s_PairsPath = "stitch_pairs.json";
    s_Quiet = 0;
    g_RoomStitch = 2;
}

// the arrival x after a teleport: into B (normal castle) +dx, into A of the
// inverted castle -wb, else 0
static void ArrivalTests(void) {
    s_Count = 1;
    s_St[0].a = 3;
    s_St[0].b = 4;
    s_St[0].dx = 512;
    s_St[0].wb = 256;
    assert(RoomStitch_ArrivalDx(4, 0) == 512);
    assert(RoomStitch_ArrivalDx(3, 0) == 0);
    assert(RoomStitch_ArrivalDx(3, 1) == -256);
    assert(RoomStitch_ArrivalDx(4, 1) == 0);
    assert(RoomStitch_ArrivalDx(9, 0) == 0 && RoomStitch_ArrivalDx(9, 1) == 0);
    s_Count = 0;
    assert(RoomStitch_ArrivalDx(4, 0) == 0 && RoomStitch_ArrivalDx(3, 1) == 0);
}

typedef struct {
    GfxBankKind kind;
    GfxEntry e[4];
} TestBank;

static void SetUp(GfxEntry* e, u32 x, u32 y, u32 w, u32 h, const void* data) {
    e->xy = (u_long*)(uintptr_t)(x << 16 | y); // Rect: x = xy >> 16
    e->wh = (u_long*)(uintptr_t)(h | w << 16);
    e->data = (u_long*)data;
}

// the rectangle of an upload in 16 bit VRAM words, and the overlap of banks
static void BankTests(void) {
    static const char d1[] = "one", d2[] = "two";
    TestBank a = {GFX_BANK_4BPP}, b = {GFX_BANK_4BPP};
    s32 r[4];
    int i;

    for (i = 1; i < 4; i++) { // the end marks
        a.e[i].xy = b.e[i].xy = (u_long*)(uintptr_t)0xFFFFFFFF;
    }
    // width shifts: 4 bpp w/4, 8 bpp w/2, 16 bpp w
    SetUp(&a.e[0], 10, 20, 64, 8, d1);
    Rect((GfxBank*)&a, &a.e[0], r);
    assert(r[0] == 10 && r[1] == 20 && r[2] == 26 && r[3] == 28);
    a.kind = GFX_BANK_8BPP;
    Rect((GfxBank*)&a, &a.e[0], r);
    assert(r[2] == 42 && r[3] == 28);
    a.kind = GFX_BANK_16BPP;
    Rect((GfxBank*)&a, &a.e[0], r);
    assert(r[2] == 74 && r[3] == 28);

    // [10,26) x [20,28) against 4 bpp B: touching apart, one word in: overlap
    a.kind = GFX_BANK_4BPP;
    SetUp(&b.e[0], 26, 20, 64, 8, d2);
    assert(BanksApart((GfxBank*)&a, (GfxBank*)&b));
    SetUp(&b.e[0], 25, 20, 64, 8, d2);
    assert(!BanksApart((GfxBank*)&a, (GfxBank*)&b));
    SetUp(&b.e[0], 10, 28, 64, 8, d2); // below: apart
    assert(BanksApart((GfxBank*)&a, (GfxBank*)&b));
    // the same upload in both banks is no overlap
    SetUp(&b.e[0], 10, 20, 64, 8, d1);
    assert(BanksApart((GfxBank*)&a, (GfxBank*)&b));
    SetUp(&b.e[0], 10, 20, 64, 8, d2); // same place, other data
    assert(!BanksApart((GfxBank*)&a, (GfxBank*)&b));
    // identical entries skipped, one overlapping pair in the lists
    SetUp(&a.e[0], 10, 20, 64, 8, d1);
    SetUp(&a.e[1], 100, 100, 16, 16, d1);
    SetUp(&b.e[0], 10, 20, 64, 8, d1);
    SetUp(&b.e[1], 200, 200, 16, 16, d2);
    assert(BanksApart((GfxBank*)&a, (GfxBank*)&b));
    SetUp(&b.e[2], 108, 100, 16, 16, d2); // 4 bpp: [108,112) hits [100,104)? no
    assert(BanksApart((GfxBank*)&a, (GfxBank*)&b));
    SetUp(&b.e[2], 102, 110, 16, 16, d2); // [102,106) x [110,126): hit
    assert(!BanksApart((GfxBank*)&a, (GfxBank*)&b));
}

// Broken and hostile texts: no crash, no read past the text (build with
// -fsanitize=address to see that), a refused text leaves the list as it was.
static unsigned ListHash(void) {
    unsigned h = 17;
    int i;
    for (i = 0; i < s_ListCount; i++) {
        h = h * 31 + (unsigned char)s_List[i].stage[0] + s_List[i].a * 7 +
            s_List[i].b * 13 + s_List[i].on;
    }
    return h + s_ListCount;
}

// the text in a block of exactly len bytes: a read past it is caught
static const char* Exact(const char* js, int len) {
    char* c = malloc(len ? len : 1);
    const char* why;
    memcpy(c, js, len);
    why = ParsePairs(c, len);
    free(c);
    return why;
}

static void FuzzTests(void) {
    static const char page[] =
        "{\"version\":1,\"pairs\":[{\"stage\":\"no3\",\"a\":5,\"b\":6,"
        "\"enabled\":false},{\"stage\":\"cat\",\"a\":13,\"b\":14},"
        "{\"stage\":\"x\",\"a\":1,\"b\":2,\"w\":\"q\\\"\\\\u00e9\"}]}";
    const int n = (int)strlen(page);
    char mut[sizeof(page)];
    char* big;
    unsigned seed = 12345, h;
    int i, k, len;

    // empty, and every proper cut of a good text: refused, list unchanged
    s_ListCount = 0;
    Put("are", 1, 2, 1);
    h = ListHash();
    assert(Exact("", 0) && ListHash() == h);
    for (i = 0; i < n; i++) {
        assert(Exact(page, i) && ListHash() == h);
    }
    assert(!Exact(page, n) && s_ListCount == 4);

    // the same rooms 300 times in both orders: one entry, the last word
    big = malloc(300 * 80 + 16);
    strcpy(big, "[");
    for (i = 0; i < 300; i++) {
        sprintf(big + strlen(big),
                "%s{\"stage\":\"are\",\"a\":%d,\"b\":%d,\"enabled\":%s}",
                i ? "," : "", i & 1 ? 2 : 1, i & 1 ? 1 : 2,
                i % 3 ? "true" : "false");
    }
    strcat(big, "]");
    s_ListCount = 0;
    assert(!Exact(big, (int)strlen(big)) && s_ListCount == 1);
    assert(Listed("are", 1, 2)->on == (299 % 3 ? 1 : 0));
    // 300 different pairs: the list is full at MAX_LIST, no more
    strcpy(big, "[");
    for (i = 0; i < 300; i++) {
        sprintf(big + strlen(big), "%s{\"stage\":\"are\",\"a\":%d,\"b\":%d}",
                i ? "," : "", i % 250, 250 + i / 250 + 1);
    }
    strcat(big, "]");
    s_ListCount = 0;
    assert(!Exact(big, (int)strlen(big)) && s_ListCount == MAX_LIST);
    free(big);

    // wrong types and shapes: skipped or refused
    s_ListCount = 0;
    assert(!Text("[{\"stage\":null,\"a\":1,\"b\":2},"
                 "{\"stage\":\"are\",\"a\":true,\"b\":2},"
                 "{\"stage\":\"are\",\"a\":1.5,\"b\":2},"
                 "{\"stage\":\"are\",\"a\":1e2,\"b\":2},"
                 "{\"stage\":\"are\",\"a\":\"\",\"b\":2},"
                 "{\"stage\":\"are\",\"a\":{},\"b\":2},"
                 "{\"stage\":\"are\",\"a\":[1],\"b\":2},"
                 "{\"stage\":[\"are\"],\"a\":1,\"b\":2},"
                 "{\"stage\":\"are\",\"a\":99999999999999999999,\"b\":2},"
                 "{\"stage\":\"are\",\"a\":0x10,\"b\":2},"
                 "{\"stage\":\"are\",\"a\":1,\"b\":2,\"enabled\":\"true\"},"
                 "{\"stage\":\"are\",\"a\":1,\"b\":2,\"enabled\":null},"
                 "{\"stage\":\"\",\"a\":1,\"b\":2},"
                 "[], {}, null, true, 3, \"s\"]"));
    assert(s_ListCount == 0);
    assert(Text("null") && Text("true") && Text("123") && Text("[[]") &&
           Text("{\"pairs\":null}") && Text("{\"pairs\":{}}") &&
           Text("{\"pairs\":\"x\"}") && Text("{}") && Text("{\"a\":[]}"));
    assert(!Text("[[]]") && !Text("[null]") && s_ListCount == 0);
    // the first "pairs" list is the one that counts
    assert(!Text("{\"pairs\":[{\"stage\":\"are\",\"a\":1,\"b\":2}],"
                 "\"pairs\":[{\"stage\":\"lib\",\"a\":3,\"b\":4}]}"));
    assert(s_ListCount == 1 && Listed("are", 1, 2) && !Listed("lib", 3, 4));
    // a stage name of 11 characters fits (12 with the NUL), 12 does not
    s_ListCount = 0;
    assert(!Text("[{\"stage\":\"abcdefghijk\",\"a\":1,\"b\":2},"
                 "{\"stage\":\"abcdefghijkl\",\"a\":1,\"b\":2}]"));
    assert(s_ListCount == 1);

    // an embedded NUL, bytes over 127, a deep nest: whatever the answer, no
    // crash (the check is that the run goes on, ASan sees the rest)
    (void)ParsePairs("[{\"stage\":\"are\",\"a\":1,\"b\":2}\0]", 31);
    (void)Text("[\xff\xfe\x80]");
    big = malloc(20001);
    memset(big, '[', 20000);
    big[20000] = 0;
    assert(Text(big));
    memset(big, '{', 20000);
    assert(Text(big));
    free(big);

    // a seeded storm of damaged copies of a good text
    for (k = 0; k < 20000; k++) {
        len = n;
        memcpy(mut, page, n);
        seed = seed * 1103515245u + 12345u;
        for (i = (seed >> 16) % 4; i >= 0; i--) {
            seed = seed * 1103515245u + 12345u;
            mut[(seed >> 8) % n] = (char)(seed >> 20);
        }
        seed = seed * 1103515245u + 12345u;
        if (seed >> 30) {
            len = (seed >> 8) % n;
        }
        s_ListCount = 0;
        Put("are", 1, 2, 1);
        h = ListHash();
        if (Exact(mut, len)) {
            assert(ListHash() == h);
        }
    }
}

// The modes on real tables: no3 5+6 is the built-in pair, cat 13+14 passes
// the checks, rlib 12+11 and 11+10 share room 11.
static void ModeTests(const char* st) {
    char no3[512], cat[512], rlib[512], file[64];
    snprintf(no3, sizeof(no3), "%s/no3", st);
    snprintf(cat, sizeof(cat), "%s/cat", st);
    snprintf(rlib, sizeof(rlib), "%s/rlib", st);
    snprintf(
        file, sizeof(file), "/tmp/stitch_pairs_test_%d.json", (int)getpid());
    s_Quiet = 1;
    s_Defeated = 0;

    s_PairsPath = "/no/such/dir/stitch_pairs.json";
    s_Mode = 0; // off
    Stage(no3, "no3");
    assert(s_Count == 0 && s_NoteCount == 0);
    s_Mode = 1; // no file: the built-in pair, and no other
    Stage(no3, "no3");
    assert(s_Count == 1 && s_NoteCount == 1);
    assert(s_St[0].a == 5 && s_St[0].b == 6);
    Stage(cat, "cat");
    assert(s_Count == 0 && s_NoteCount == 0);
    s_Mode = 2; // the scan finds more than the list
    Stage(cat, "cat");
    assert(s_Count == 1 && s_St[0].a == 16 && s_St[0].b == 19);

    s_Mode = 1;
    s_PairsPath = file;
    // the file adds a pair (rooms in any order) and turns the built-in off
    WriteFile(
        file, "{\"version\":1,\"pairs\":["
              "{\"stage\":\"no3\",\"a\":6,\"b\":5,\"enabled\":false},"
              "{\"stage\":\"cat\",\"a\":19,\"b\":16,\"enabled\":true}]}");
    Stage(no3, "no3");
    assert(s_Count == 0 && s_NoteCount == 0);
    Stage(cat, "cat");
    assert(s_Count == 1 && s_St[0].a == 16 && s_St[0].b == 19);
    // pairs that fail: skipped with a reason, the built-in pair still merges
    WriteFile(file, "[{\"stage\":\"no3\",\"a\":2,\"b\":7},"    // other heights
                    "{\"stage\":\"no3\",\"a\":0,\"b\":200},"   // no room 200
                    "{\"stage\":\"no3\",\"a\":5,\"b\":4},"     // 4 is higher
                    "{\"stage\":\"no3\",\"a\":22,\"b\":16}]"); // a loading room
    Stage(no3, "no3");
    assert(s_Count == 1 && s_St[0].a == 5 && s_NoteCount == 5);
    assert(!s_Notes[0].why && s_Notes[1].why && s_Notes[3].why);
    assert(!strcmp(s_Notes[2].why, "no such room"));
    assert(!strcmp(s_Notes[4].why, "a save, loading or redirect room"));
    // a secret wall writes its tiles at fixed indexes (issue 53): not joined
    WriteFile(file, "[{\"stage\":\"cat\",\"a\":13,\"b\":14}]");
    Stage(cat, "cat");
    assert(s_Count == 0 && s_NoteCount == 1);
    assert(FixedTiles("no4", 8) && FixedTiles("no4_sat", 8));
    assert(!FixedTiles("no4", 9) && !FixedTiles("rno4", 8));
    // one room in two pairs: the first pair takes it
    WriteFile(file, "[{\"stage\":\"rlib\",\"a\":11,\"b\":10,\"want\":true},"
                    "{\"stage\":\"rlib\",\"a\":12,\"b\":11}]");
    Stage(rlib, "rlib");
    assert(s_Count == 1 && s_St[0].a == 11 && s_NoteCount == 2);
    assert(!strcmp(s_Notes[1].why, "in another pair"));
    // a pair of the other room table of the stage (cat_sat): a log line only
    WriteFile(file, "[{\"stage\":\"cat_sat\",\"a\":16,\"b\":19}]");
    Stage(cat, "cat");
    assert(s_Count == 0 && s_NoteCount == 0);
    // a broken file: the built-in pairs only
    WriteFile(file, "[{\"stage\":\"cat\",\"a\":16,\"b\":19},");
    Stage(cat, "cat");
    assert(s_Count == 0);
    Stage(no3, "no3");
    assert(s_Count == 1 && s_St[0].a == 5 && s_St[0].b == 6);
    remove(file);
    s_Quiet = 0;
    s_Mode = 2;
}

static void OfflineTests(void) {
    ParserTests();
    FuzzTests();
    FingerprintTests();
    ArrivalTests();
    BankTests();
    printf("pair list, fingerprint, arrival, banks: ok\n");
}

// room_stitch = 2 order: the group of a pair (RoomStitch_Rank) puts the pairs
// of two 1x1 rooms first. Rooms 0 (long) 1 (1x1) 2 (1x1) in a row: the table
// order tries 0+1 first, the group order 1+2 first, and it is always the
// same order (no data needed).
static void RankTests(void) {
    RoomHeader t[3];
    int k, a, order[2], n = 0;

    memset(t, 0, sizeof(t));
    t[0].left = 2, t[0].right = 3, t[0].top = t[0].bottom = 5; // 2 cells long
    t[1].left = t[1].right = 4, t[1].top = t[1].bottom = 5;
    t[2].left = t[2].right = 5, t[2].top = t[2].bottom = 5;
    assert(RoomStitch_Rank(&t[1], &t[2]) == 0); // 1x1 + 1x1
    assert(RoomStitch_Rank(&t[0], &t[1]) == 1); // long + 1x1
    assert(RoomStitch_Rank(&t[1], &t[0]) == 1);
    assert(RoomStitch_Rank(&t[0], &t[0]) == 2); // long + long
    t[2].bottom = 6; // a room one cell wide and two high is larger too
    assert(RoomStitch_Rank(&t[1], &t[2]) == 1);
    t[2].bottom = 5;
    for (k = 0; k < 3; k++) { // the loop of RoomStitch_HookOverlay
        for (a = 0; a < 2; a++) {
            if (RoomStitch_Rank(&t[a], &t[a + 1]) == k) {
                order[n++] = a;
            }
        }
    }
    assert(n == 2 && order[0] == 1 && order[1] == 0); // 1+2 first, then 0+1
}

// room_stitch = 2 joins only where the art goes on, and never two rooms
// longer than one screen (ArtWhy; the cells of the real rooms, no data)
static void ArtTests(void) {
    static RoomHeader lib[14], no1[14];
    Overlay o;

    memset(&o, 0, sizeof(o));
    lib[10] = (RoomHeader){53, 21, 54, 21};
    lib[11] = (RoomHeader){55, 21, 55, 21};
    lib[12] = (RoomHeader){56, 21, 58, 21};
    o.rooms = lib;
    assert(ArtWhy("lib", &o, 10, 11) && ArtWhy("lib", &o, 11, 12));
    no1[8] = (RoomHeader){60, 24, 62, 24};
    no1[9] = (RoomHeader){57, 24, 59, 24};
    no1[11] = (RoomHeader){57, 23, 58, 23};
    no1[12] = (RoomHeader){59, 23, 59, 23};
    o.rooms = no1;
    assert(ArtWhy("no1", &o, 9, 8));
    assert(!ArtWhy("no1", &o, 11, 12));
}

int main(int argc, char** argv) {
    int i;
    RankTests();
    ArtTests();
    if (argc == 2 && !strcmp(argv[1], "--rank")) { // offline: no data needed
        puts("room_stitch_test rank ok");
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "--offline")) {
        OfflineTests();
        return 0;
    }
    if (argc > 2 && !strcmp(argv[1], "--json")) {
        assert((s_Json = fopen(argv[2], "w")));
        fprintf(s_Json, "[");
        argc -= 2;
        argv += 2;
    }
    if (argc < 3) {
        fprintf(stderr,
                "usage: %s [--json FILE] src/dra/5087C.c assets/st "
                "[saturn_stitches/assets]\n",
                argv[0]);
        return 2;
    }
    ReadBossCells(argv[1]);
    Run(argc, argv);
    if (s_Json) {
        fprintf(s_Json, "]\n");
        assert(!fclose(s_Json));
        s_Json = NULL;
    }
    printf("\n%d stages: %d pairs merged, %d skipped\n", s_Stages, s_Merged,
           s_Skipped);
    for (i = 0; i < 32 && s_All[i].why; i++) {
        printf("  %3d  %s\n", s_All[i].n, s_All[i].why);
    }
    assert(s_Stages && s_Merged);
    s_Defeated = 1;
    Run(argc, argv);
    printf("\nwith every boss defeated: %d pairs merged, %d skipped\n",
           s_Merged, s_Skipped);
    ModeTests(argv[2]);
    OfflineTests();
    printf("pair list: modes ok\n");
    return 0;
}
