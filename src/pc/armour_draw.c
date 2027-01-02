// SPDX-License-Identifier: AGPL-3.0-or-later
// The Axe Knight's glints follow the flames (armour_glint.h says how a piece is relit). He is drawn as ever. Over
// each part of him go only the dots that the relit piece has otherwise: the part's own quad made into a rectangle of
// such dots, all four corners on one texel of that part with the number wanted. So no VRAM of our own, and a hit flash
// or a fade colours those dots too. A relit piece comes from s_Light, relit pictures of the game's art: built in from a
// local file, or read from data/ARMOUR_LIGHT.BIN, which Data Maker makes from the player's own disc. Without them
// armour_glint.h makes the piece from what the game has loaded. Nothing of his art is kept in the repository.
#include <game.h>
#include <math.h>
#include <psyz/video.h>
#include <string.h>

#include "armour_draw.h"
#include "armour_glint.h"
#include "pc.h"
#include "room_light.h"

// s_Light: per piece w, h, row, then 16 pictures of w * h numbers as drawn, turn 0 as painted; then a 0.
// tools/armourlight/make.py writes it.
#ifdef SOTN_ARMOUR_LIGHT
#include "../../disks/armour_light.inc"
#else
static u8 s_Light[0x80000]; // data/ARMOUR_LIGHT.BIN (364870 bytes now); {0}, no pieces, until a good one is read
#define LIGHT_FILE SOTN_DATA_DIR "/ARMOUR_LIGHT.BIN"

// No file: nothing to say. One that is not whole records and the closing 0 is not used.
static void LoadLight(void) {
    if (!Io_FileExists(LIGHT_FILE)) {
        return;
    }
    const int n = FileReadToBuf(LIGHT_FILE, s_Light, 0, sizeof(s_Light));
    int at = 0;

    while (at < n - 3 && s_Light[at]) {
        at += 3 + 16 * s_Light[at] * s_Light[at + 1];
    }
    if (at != n - 1 || s_Light[at]) {
        WARNF("%s is damaged: not used", LIGHT_FILE);
        s_Light[0] = 0;
    }
}
#endif

#define SIDE ARMOUR_GLINT_SIDE
enum {
    FRAMES = 56,    // his sprite bank, the same in all five stages; frame 0 is none
    PARTS = 8,      // the most parts of a frame
    PIECES = 64,    // different parts, a mirrored one counted apart: 39
    POOL = 0x20000, // their pictures and two plates each, border included: 80 KB
    RUNS = 0x8000,  // runs of changed dots kept
    PRIMS = 2048,   // runs on screen: 397 per knight at most with s_Light, and three knights meet
    CANVAS = 128,   // a frame lies within 64 dots of his centre
    REACH = 48,     // px past a flame's circle where he still sees it
    STEP = 4,       // frames to go one of the 16 turns
    FORM2 = 24,     // the first frame of his second form
    WALK = 4,       // frames of a walk
};

// the knight of every stage that has him; his frames are the same in all of them
static const struct {
    u8 stage, id;
} KNIGHTS[] = {{STAGE_NZ0, 0x29}, {STAGE_NO0, 0x47}, {STAGE_ARE, 0x32}, {STAGE_NO1, 0x20}, {STAGE_TOP, 0x28}};
// The blue knight walks with 1..4 until he has under 8 hit points. From then on his frames are 23 higher, and he walks
// with 24..27, as the green one always does. The two walks share pieces that other parts cover differently, so each
// form has its own plates. POSES: both walks, then the other frames of the approved simulation (armour.py calls each
// frame one higher). They tell which piece has the plume and which of its dots a glint may use.
static const u8 POSES[] = {1, 2, 3, 4, 24, 25, 26, 27, 23, 16, 18, 39};

// a part of a frame, as 4B758.c reads it
typedef struct {
    u16 page;     // texture page
    u8 tu, tv;    // top left texel in it
    u8 w, h;      // without a border
    u8 row, flip; // row: which of his two palettes; flip: the part's flags & 3, how it is mirrored
    s16 x, y;     // where it lies from his centre, facing as painted
} Part;

typedef struct {
    Part of;
    u32 at;        // s_Pool: numbers, then the plates of each form, all (w + 2) * (h + 2), as on screen
    u16 texel[16]; // a dot of the picture with that number; one exists for every number the relit picture holds
    const u8* lit; // its 16 pictures in s_Light; NULL: not there
} Piece;

typedef struct {
    u8 i, j, len, rows, n; // dots i..i+len-1 of rows j..j+rows-1 get number n
} Run;

static struct {
    s16* const* bank;
    int shift, stage, n;
    Piece piece[PIECES];
} s_Kn;
static u8 s_Pool[POOL];
static struct {
    u16 clut, n, at; // clut 0: not made
} s_Kept[PIECES][ARMOUR_GLINT_TURNS][2][2]; // palette, form
static Run s_Run[RUNS];
static int s_RunUsed;
static POLY_GT4 s_Prim[2][PRIMS];
static int s_Used, s_Buf;

static int Texel(const u16* vram, const Part* p, int u, int v) {
    const int x = (p->page & 15) * 256 + p->tu + u; // in 4 bit texels
    const int y = (p->page >> 4 & 1) * 256 + p->tv + v;
    return vram[y * 1024 + x / 4] >> (x % 4 * 4) & 15;
}

// the piece as it lies in VRAM, or as drawn on screen (mirrored), with an empty border of one dot
static void Read(const u16* vram, const Part* p, bool mirrored, u8* out) {
    const int w = p->w + 2;
    memset(out, 0, w * (p->h + 2));
    for (int j = 0; j < p->h; j++) {
        for (int i = 0; i < p->w; i++) {
            const int u = mirrored && (p->flip & 2) ? p->w - 1 - i : i;
            const int v = mirrored && (p->flip & 1) ? p->h - 1 - j : j;
            out[(j + 1) * w + i + 1] = Texel(vram, p, u, v);
        }
    }
}

// false: the part is not one we take (4B758.c trims the same way)
static bool Parse(const s16* s, int shift, Part* p) {
    const int flags = s[0];
    int x = s[1], y = s[2], w = s[3], h = s[4];
    int left = s[7], top = s[8], right = s[9], bottom = s[10];
    if (flags & 4) {
        w--;
        right--;
        x += (flags & 2) != 0;
    }
    if (flags & 8) {
        h--;
        bottom--;
        y += (flags & 1) != 0;
    }
    if (flags & 0x10) {
        w--;
        left++;
        x += !(flags & 2);
    }
    if (flags & 0x20) {
        h--;
        top++;
        y += !(flags & 1);
    }
    const int set = s[6] + shift;
    if (w < 1 || h < 1 || w > SIDE - 2 || h > SIDE - 2 || right - left != w || bottom - top != h) {
        return false;
    }
    left += set & 1 ? 128 : 0;
    top += set & 2 ? 128 : 0;
    if (left < 0 || top < 0 || left + w > 256 || top + h > 256) {
        return false;
    }
    *p = (Part){set >> 2, left, top, w, h, s[5] & 1, flags & 3, x, y};
    return true;
}

static bool SameSource(const Part* a, const Part* b) {
    return a->page == b->page && a->tu == b->tu && a->tv == b->tv && a->w == b->w && a->h == b->h && a->row == b->row;
}

static int Find(const Part* p) {
    for (int i = 0; i < s_Kn.n; i++) {
        if (s_Kn.piece[i].of.flip == p->flip && SameSource(&s_Kn.piece[i].of, p)) {
            return i;
        }
    }
    return -1;
}

// the parts of a frame of his bank; 0 if none
static int Frame(s16* const* bank, int pose, int shift, Part* parts, int* piece) {
    const s16* s = bank[pose];
    int n = 0;
    if (!s) {
        return 0;
    }
    const int count = s[0] & 0x8000 ? 0 : MIN(s[0], PARTS); // 0x8000: another kind of frame
    for (int k = 0; k < count; k++) {
        if (Parse(s + 1 + k * 11, shift, &parts[n])) {
            piece[n] = Find(&parts[n]);
            n++;
        }
    }
    return n;
}

// Lays frames down, the first part last, and counts for every dot of a piece how often it is on top. poses NULL: the
// frames first .. first + count - 1
static void Lay(s16* const* bank, int shift, const u8* poses, int first, int count, u8* seen, int* uses) {
    static u8 canvas[CANVAS * CANVAS];
    Part parts[PARTS];
    int piece[PARTS];

    memset(seen, 0, POOL / 2);
    memset(uses, 0, PIECES * sizeof(*uses));
    for (int f = 0; f < count; f++) {
        const int n = Frame(bank, poses ? poses[f] : first + f, shift, parts, piece);
        memset(canvas, 0xFF, sizeof(canvas));
        for (int pass = 0; pass < 2; pass++) {
            for (int k = n - 1; k >= 0; k--) {
                const int q = piece[k];
                if (q < 0) {
                    continue;
                }
                const int w = parts[k].w + 2, cells = w * (parts[k].h + 2);
                uses[q] += pass;
                for (int c = 0; c < cells; c++) {
                    const int x = CANVAS / 2 + parts[k].x + c % w - 1, y = CANVAS / 2 + parts[k].y + c / w - 1;
                    if (!s_Pool[s_Kn.piece[q].at + c] || x < 0 || x >= CANVAS || y < 0 || y >= CANVAS) {
                        continue;
                    }
                    if (!pass) {
                        canvas[y * CANVAS + x] = k;
                    } else {
                        seen[s_Kn.piece[q].at / 2 + c] += canvas[y * CANVAS + x] == k;
                    }
                }
            }
        }
    }
}

// the pictures of a piece in s_Light: the one whose painted picture is this one's; NULL if none
static const u8* Lit(const Piece* p) {
    const int w = p->of.w, h = p->of.h;

    for (const u8* e = s_Light; e[0]; e += 3 + 16 * e[0] * e[1]) {
        if (e[0] != w || e[1] != h || e[2] != p->of.row) {
            continue;
        }
        int j = 0;
        while (j < h && !memcmp(e + 3 + j * w, s_Pool + p->at + (j + 1) * (w + 2) + 1, w)) {
            j++;
        }
        if (j == h) {
            return e + 3;
        }
    }
    return NULL;
}

// Cuts every piece of his bank into plates and keeps the dots that show
static void Build(const u16* vram, s16* const* bank, int shift) {
    static u8 src[SIDE * SIDE], plate[SIDE * SIDE];
    static u8 seen[POOL / 2], show[POOL / 2], head[PIECES];
    static int uses[PIECES];
    static u32 built; // g_Timer of the last one
    Part parts[PARTS];
    int piece[PARTS];
    u32 used = 0;

    // once a frame at most: it costs a few ms, and sheets on their way in would ask for it at every part
    if (s_Kn.bank == bank && built == g_Timer) {
        return;
    }
    built = g_Timer;
    s_Kn.bank = bank;
    s_Kn.shift = shift;
    s_Kn.stage = g_StageId;
    s_Kn.n = 0;
    memset(s_Kept, 0, sizeof(s_Kept));
    s_RunUsed = 0;
    for (int pose = 1; pose < FRAMES; pose++) {
        const int n = Frame(bank, pose, shift, parts, piece);
        for (int k = 0; k < n; k++) {
            const int area = (parts[k].w + 2) * (parts[k].h + 2);
            if (Find(&parts[k]) >= 0 || s_Kn.n == PIECES || used + area * 3 > POOL) {
                continue;
            }
            Piece* p = &s_Kn.piece[s_Kn.n++];
            p->of = parts[k];
            p->at = used;
            used += area * 3;
            Read(vram, &p->of, true, s_Pool + p->at);
            p->lit = Lit(p);
        }
    }

    // the plume is on the armour piece whose red reaches highest
    memset(head, 0, sizeof(head));
    for (int i = 0; i < LEN(POSES); i++) {
        const int n = Frame(bank, POSES[i], shift, parts, piece);
        int best = 0x7FFF, top = -1;
        for (int k = 0; k < n; k++) {
            if (parts[k].row || piece[k] < 0) {
                continue;
            }
            const int w = parts[k].w + 2, cells = w * (parts[k].h + 2);
            Read(vram, &parts[k], false, src);
            for (int c = 0; c < cells; c++) {
                if (src[c] >= 7 && src[c] <= 13) { // his reds
                    if (parts[k].y + c / w < best) {
                        best = parts[k].y + c / w;
                        top = piece[k];
                    }
                    break;
                }
            }
        }
        for (int q = 0; top >= 0 && q < s_Kn.n; q++) {
            head[q] |= SameSource(&s_Kn.piece[q].of, &s_Kn.piece[top].of);
        }
    }

    // plates of the piece as it lies, then mirrored as its picture is
    for (int q = 0; q < s_Kn.n; q++) {
        const Part* p = &s_Kn.piece[q].of;
        const int w = p->w + 2, h = p->h + 2;
        Read(vram, p, false, src);
        ArmourGlintPlates(src, w, h, p->row, head[q], plate);
        for (int c = 0; c < w * h; c++) {
            const int x = p->flip & 2 ? w - 1 - c % w : c % w;
            const int y = p->flip & 1 ? h - 1 - c / w : c / w;
            s_Pool[s_Kn.piece[q].at + w * h + c] = s_Pool[s_Kn.piece[q].at + 2 * w * h + c] = plate[y * w + x];
        }
    }

    // Which dots show: a glint moves only over those, else it would slip under the part that covers it. As in the
    // simulation, a piece of a walk shows what is on top in any of the walk's frames, a piece of its other frames what
    // is on top every time. A piece in neither: what is on top in half of its uses in the form, or more. Each rule
    // overwrites the one before it.
    for (int form = 0; form < 2; form++) {
        memset(show, 0, sizeof(show));
        for (int rule = 0; rule < 3; rule++) {
            Lay(bank, shift, rule == 0 ? NULL : rule == 1 ? POSES + 2 * WALK : POSES + form * WALK, form ? FORM2 : 1,
                rule == 0 ? (form ? FRAMES - FORM2 : FORM2 - 1) : rule == 1 ? LEN(POSES) - 2 * WALK : WALK, seen, uses);
            for (int q = 0; q < s_Kn.n; q++) {
                const Piece* p = &s_Kn.piece[q];
                const int cells = (p->of.w + 2) * (p->of.h + 2);
                for (int c = 0; uses[q] && c < cells; c++) {
                    const int times = seen[p->at / 2 + c];
                    show[p->at / 2 + c] = rule == 0 ? times * 2 >= uses[q] : rule == 1 ? times == uses[q] : times > 0;
                }
            }
        }
        for (int q = 0; q < s_Kn.n; q++) {
            const Piece* p = &s_Kn.piece[q];
            const int cells = (p->of.w + 2) * (p->of.h + 2);
            for (int c = 0; c < cells; c++) {
                if (!show[p->at / 2 + c]) {
                    s_Pool[p->at + cells * (1 + form) + c] = 0;
                }
            }
        }
    }
    for (int q = 0; q < s_Kn.n; q++) {
        Piece* p = &s_Kn.piece[q];
        for (int c = 0; c < (p->of.w + 2) * (p->of.h + 2); c++) {
            p->texel[s_Pool[p->at + c]] = c;
        }
    }
}

// the runs of dots that piece q has otherwise at this turn
static const Run* Runs(const u16* vram, int q, int turn, u16 clut, int variant, int form, int* n) {
    const Piece* p = &s_Kn.piece[q];

    if (p->lit) {
        clut = 1, variant = 0, form = 0; // its pictures hold for both palettes and both forms
    }
    if (s_Kept[q][turn][variant][form].clut != clut) {
        static u8 out[SIDE * SIDE];
        static Run made[SIDE * SIDE];
        int last[SIDE]; // the last run that began in this column
        const int w = p->of.w + 2, h = p->of.h + 2;
        const u8* idx = s_Pool + p->at;
        int count = 0;

        memset(last, -1, sizeof(last));

        if (p->lit) {
            for (int j = 0; j < h - 2; j++) {
                memcpy(out + (j + 1) * w + 1, p->lit + (turn * (h - 2) + j) * (w - 2), w - 2);
            }
        } else {
            ArmourGlintRelit(idx, idx + w * h * (1 + form), w, h, vram + (clut >> 6 & 511) * 1024 + (clut & 63) * 16,
                             turn, out);
        }
        for (int j = 1; j < h - 1; j++) {
            for (int i = 1; i < w - 1; i++) {
                const int c = j * w + i;
                if (out[c] == idx[c]) {
                    continue;
                }
                int len = 1; // on over dots that have the number already: fewer runs
                while (i + len < w - 1 && out[c + len] == out[c]) {
                    len++;
                }
                const int r = last[i]; // the same run in the row above makes that quad one row taller
                if (r >= 0 && made[r].j + made[r].rows == j - 1 && made[r].len == len && made[r].n == out[c]) {
                    made[r].rows++;
                } else {
                    last[i] = count;
                    made[count++] = (Run){i - 1, j - 1, len, 1, out[c]};
                }
                i += len - 1;
            }
        }
        if (s_RunUsed + count > RUNS) {
            memset(s_Kept, 0, sizeof(s_Kept));
            s_RunUsed = 0;
        }
        memcpy(s_Run + s_RunUsed, made, count * sizeof(Run));
        s_Kept[q][turn][variant][form].clut = clut;
        s_Kept[q][turn][variant][form].n = count;
        s_Kept[q][turn][variant][form].at = s_RunUsed;
        s_RunUsed += count;
    }
    *n = s_Kept[q][turn][variant][form].n;
    return s_Run + s_Kept[q][turn][variant][form].at;
}

// Which of the 16 turns the flames near him ask for, clockwise from the painter's light. prev: the turn he has, -1:
// none. The painter's light turns round with him when he faces left.
static int Want(const Entity* e, int prev) {
    float light[LIGHT_ALL][4], col[LIGHT_ALL][3];
    const float x = g_Tilemap.scrollX.i.hi + e->posX.i.hi;
    const float y = g_Tilemap.scrollY.i.hi + e->posY.i.hi;
    const int n = RoomLight_On() ? RoomLight_Near(x, y, REACH, light, col, LIGHT_ALL) : 0;
    float sx = 0, sy = 0, all = 0;

    for (int i = 0; i < n; i++) {
        const float dx = light[i][0] - x, dy = light[i][1] - y, r = hypotf(dx, dy);
        const float weight = light[i][2] * (1 - r / (light[i][3] + REACH));
        if (r >= 1 && weight > 0) {
            sx += weight * dx / r;
            sy += weight * dy / r;
            all += weight;
        }
    }
    if (all < .05f) {
        return 0; // no flame: as painted
    }
    if (hypotf(sx, sy) < .2f * all) {
        return MAX(prev, 0); // flames all round: stay
    }
    const float turns = (atan2f(sy, e->facingLeft ? -sx : sx) - atan2f(-.77f, -.64f)) * (16 / 6.2831853f);
    float d = turns - prev;
    d -= 16 * floorf(d / 16 + .5f);
    if (prev >= 0 && fabsf(d) < .8f) {
        return prev; // a flickering flame does not move them to and fro
    }
    return (int)floorf(turns + .5f) & 15;
}

// his turn of this frame: it goes to the wanted one a step at a time
static int Turn(const Entity* e) {
    static struct {
        u32 at, stepped;
        u16 id;
        u8 turn, left;
    } s[TOTAL_ENTITY_COUNT];
    const int slot = e - g_Entities;
    const u8 left = e->facingLeft != 0;

    if (s[slot].id == e->entityId && s[slot].left == left && s[slot].at == g_Timer) {
        return s[slot].turn;
    }
    const bool fresh = s[slot].id != e->entityId || s[slot].left != left || g_Timer - s[slot].at > 2;
    const int want = Want(e, fresh ? -1 : s[slot].turn);

    if (fresh) {
        s[slot].turn = want;
        s[slot].stepped = g_Timer;
    } else if (want != s[slot].turn && g_Timer - s[slot].stepped >= STEP) {
        s[slot].turn = (s[slot].turn + (((want - s[slot].turn) & 15) <= 8 ? 1 : 15)) & 15;
        s[slot].stepped = g_Timer;
    }
    s[slot].at = g_Timer;
    s[slot].id = e->entityId;
    s[slot].left = left;
    return s[slot].turn;
}

static bool Knight(const Entity* e) {
    for (int i = 0; i < LEN(KNIGHTS); i++) {
        if (KNIGHTS[i].id == e->entityId && KNIGHTS[i].stage == g_StageId) {
            return e->animSet < 0;
        }
    }
    return false;
}

void ArmourDraw_Frame(void) {
#ifndef SOTN_ARMOUR_LIGHT
    static bool loaded;

    if (!loaded) {
        loaded = true;
        LoadLight();
    }
#endif
    s_Used = 0;
    s_Buf = g_CurrentBuffer == &g_GpuBuffers[1];
}

// false: the piece we cut is not what lies in VRAM now
static bool Fresh(const u16* vram, const Part* of, int q) {
    static u8 now[SIDE * SIDE];
    Read(vram, of, true, now);
    return !memcmp(now, s_Pool + s_Kn.piece[q].at, (of->w + 2) * (of->h + 2));
}

void ArmourDraw_Part(const Entity* e, const s16* part, const POLY_GT4* poly, OT_TYPE* ot) {
    Part of;

    if (!Knight(e) || e->blendMode || (e->drawFlags & (ENTITY_SCALEX | ENTITY_SCALEY | ENTITY_ROTATE))) {
        return;
    }
    const int turn = Turn(e);
    if (!turn || !Parse(part, e->unk5A, &of)) {
        return;
    }
    const u16* vram = Psyz_VideoVramShadow();
    s16* const* const* banks = (s16* const* const*)g_api.o.spriteBanks;
    s16* const* bank = banks[e->animSet & 0x7FFF];
    const int shift = e->unk5A;

    if (s_Kn.bank != bank || s_Kn.shift != shift || s_Kn.stage != g_StageId) {
        Build(vram, bank, shift);
    }
    int q = Find(&of);
    if (q < 0) {
        return;
    }
    if (!Fresh(vram, &of, q)) {
        Build(vram, bank, shift); // his sheets were loaded anew
        q = Find(&of);
        if (q < 0 || !Fresh(vram, &of, q)) {
            return;
        }
    }

    // his own palette, not the flash one: the brightness of its colours orders the glints
    const u16 own = (e->flags & 0xF) ? e->hitEffect : e->palette;
    if (own & PAL_UNK_FLAG) {
        return;
    }
    int n;
    const int form = (e->animCurFrame & 0x7FFF) >= FORM2;
    const Run* run = Runs(vram, q, turn, g_ClutIds[part[5] + own], own >> 1 & 1, form, &n);

    if (s_Used + n > PRIMS) {
        return;
    }
    const Piece* p = &s_Kn.piece[q];
    const int x0 = poly->x0, y0 = poly->y0, w = p->of.w;

    for (int r = 0; r < n; r++, run++) {
        POLY_GT4* prim = &s_Prim[s_Buf][s_Used++];
        const int c = p->texel[run->n & 15], i = c % (w + 2) - 1, j = c / (w + 2) - 1; // & 15: may be a file's
        const int u = p->of.tu + (p->of.flip & 2 ? w - 1 - i : i);
        const int v = p->of.tv + (p->of.flip & 1 ? p->of.h - 1 - j : j);
        // he faces left: the picture is mirrored once more on screen
        const int x = x0 + (e->facingLeft ? w - run->i - run->len : run->i);
        const int y = y0 + run->j;

        *prim = *poly;
        prim->x0 = prim->x2 = x;
        prim->x1 = prim->x3 = x + run->len;
        prim->y0 = prim->y1 = y;
        prim->y2 = prim->y3 = y + run->rows;
        prim->u0 = prim->u1 = prim->u2 = prim->u3 = u;
        prim->v0 = prim->v1 = prim->v2 = prim->v3 = v;
        addPrim(ot, prim);
    }
}
