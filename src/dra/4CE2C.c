// SPDX-License-Identifier: AGPL-3.0-or-later
//! PSPO=4,p
#include "dra.h"
#include "dra_bss.h"
#include <scratchpad.h>

void HideAllBackgroundLayers(void) {
    s32 i;

    g_Tilemap.flags = 0;
    for (i = 0; i < MAX_BG_LAYER_COUNT; i++) {
        g_BgLayers[i].flags = 0;
    }
}

// internal structure that holds all the information to render room layers
typedef struct {
    /* 0x00 */ u16 x;
    /* 0x02 */ u16 y;
    /* 0x04 */ u16 flags;
    /* 0x06 */ u16 clutAlt;
    /* 0x08 */ u16 order;
    /* 0x0A */ u16 isSemiTrans;
    /* 0x0C */ u16 tpage;
    /* 0x0E */ u16 roomTileWidth;
    /* 0x10 */ u16 roomTileHeight;
    /* 0x12 */ u16 pad12;
    /* 0x14 */ u16* tiles;
    /* 0x18 */ u8* page;
    /* 0x1C */ u8* gfx;
    /* 0x20 */ u8* clut;
    /* 0x24 */ OT_TYPE* ot;
    /* 0x28 */ SPRT_16* sp16;
    /* 0x2C */ DR_MODE* dr;
    /* 0x30 */ RECT rect;
} TilemapRenderer;

#ifdef PLATFORM_PSYZ
#include "../pc/corridor.h"
#include "../pc/edge_fill_table.h"
#include "../pc/room_fog.h"
#include "../pc/room_stitch.h"
#include "../pc/save_room_look.h"
#include "../pc/wide.h"
#include <math.h>
#include <stdio.h> // [vignette] log lines
#include <psyz/gpu.h>
#include <psyz/video.h>

static s32 ClampTile(s32 t, s32 n) { return t < 0 ? 0 : t >= n ? n - 1 : t; }

static bool RepeatBackdropEdges(const BgLayer* bg) {
#ifdef FIX_UB
    PsyzRect canvas;
    s32 scroll = bg->scrollY.i.hi;

    // These tall, one-column rooms use the sprite path for a fixed 1x1 bg.
    if (!WIDE_X || bg != g_BgLayers || bg->w != 1 || bg->h != 1 ||
        bg->scrollKind != 0 || (bg->flags & LAYER_WRAP_BG) ||
        g_Tilemap.hSize != 1 || g_Tilemap.vSize <= 1 ||
        !g_LastRoom.active || g_LastRoom.stage != (s32)g_StageId ||
        !((g_StageId == STAGE_NO4 && g_LastRoom.room == 3) ||
          (g_StageId == STAGE_RNO4 &&
           (g_LastRoom.room == 0 || g_LastRoom.room == 3)))) {
        return false;
    }

    // The cropped stage canvas can leave both empty rows off screen.
    canvas = Psyz_VideoGetDrawArea();
    return canvas.sy < TILE_SIZE - scroll ||
           canvas.ey > (TILE_SIZE - 1) * TILE_SIZE - scroll;
#else
    return false;
#endif
}

static s32 BackdropRow(s32 ty, bool repeatEdges) {
    // Rows 0 and 15 are empty. Keep the destination row and reuse its
    // nearest painted row, both in the room and in the mirrored margins.
    return repeatEdges ? MAX(1, MIN(ty, TILE_SIZE - 2)) : ty;
}

// The draw mode of a page slot with the rectangle flip of the later GPUs
// (GP0(E1h) bits 12, 13; psyz reads the texture backwards).
static void FlipMode(TilemapRenderer* r, s32 page, s32 flip) {
    u16 tpage = page + 8 + r->tpage;

    if (r->flags & LAYER_TPAGE_ALT) {
        tpage += 0x80;
    }
    SetDrawMode(r->dr, 0, 0, tpage, &r->rect);
    r->dr->code[0] |= flip << 12;
    addPrim(r->order + page + r->ot, r->dr);
    r->dr++;
    g_GpuUsage.drawModes++;
}

// The next room in the margin: a cell outside the room shows the tile of
// the room next to it on the map, when that room has the same tile set
// and palettes (else the palettes or the art would be wrong) and its
// layer lies on its map cells. The fg, and bg layer 0 when it lies on the
// room grid and scrolls with the fg. The vignette darkens it to black.
typedef struct {
    s32 mx, my;        // the map cell this entry is for
    const u16* layout; // NULL: no next room there
    s32 w, h, ox, oy;  // its layout in tiles, its top left in our tiles
} NextRoom;

static s32 s_NextCells[2]; // fg cells of the next room, left and right

// room_edge 3: the class (edge_fill_table.h) of each map row band of the
// left and right strip, and the bands where the next room drew fg cells.
// A band with a class but no such cell (a boss room, a stitched or changed
// neighbour) darkens as room_edge 1. A room taller than EDGE_BANDS cells
// keeps room_edge 1 below them (the tallest one cell wide room has 11).
#define EDGE_BANDS 16
extern char g_StageModule[]; // the loaded stage module (stages/overlay.c)
static u8 s_FillClass[2][EDGE_BANDS];
static u32 s_FillDrawn[2];

static bool OnCells(const LayerDef* l, const RoomHeader* room) {
    return l && l->tileDef && l->rect.left == room->left &&
           l->rect.top == room->top && l->rect.right == room->right &&
           l->rect.bottom == room->bottom;
}

// The room slide in progress (sotn.ini room_slide; 5087C.c WideCamera sets
// these). g_SlideSide: -1 none, 0 the room that was left is on the left of
// this room, 1 on the right. g_SlideLeft: Wide_SlideLeft, 256 at the start,
// 0 at the end. g_SlideRoom: the room that was left, in the room table.
// On that side ApronPass draws only that room, out to the screen edge, and
// WideVignette brings the steady darkening of the side in with the slide.
s32 g_SlideSide = -1, g_SlideLeft, g_SlideRoom;

static s32 SlideSide(void) {
    return g_WideX && g_LastRoom.stage == (s32)g_StageId ? g_SlideSide : -1;
}

// darkness d of a quad on side: on the slide side it comes in with the slide
static s32 SideDark(s32 side, s32 d) {
    return side == SlideSide() ? Wide_SlideDark(d, g_SlideLeft) : d;
}

// the tile of the next room at our cell tx, ty, or -1. only >= 0: of that
// room of the table alone (the room slide).
static s32 NextRoomTile(TilemapRenderer* r, s32 bg, s32 tx, s32 ty,
                        NextRoom* n, s32 only) {
    s32 mx = g_Tilemap.left + (tx >> 4), my = g_Tilemap.top + (ty >> 4);
    const RoomHeader *cur, *room;
    const RoomDef* def;
    const LayerDef* l;

    if (mx != n->mx || my != n->my) {
        n->mx = mx;
        n->my = my;
        n->layout = NULL;
        if (g_LastRoom.stage != g_StageId || !g_api.o.rooms ||
            !g_api.o.tileLayers) {
            return -1;
        }
        cur = &g_api.o.rooms[g_LastRoom.room];
        for (room = g_api.o.rooms; room->left != 0x40; room++) {
            if (room->load.tilesetId == 0xFF || mx < room->left ||
                mx > room->right || my < room->top || my > room->bottom) {
                continue;
            }
            def = RoomStitch_TileLayer(room->load.tileLayoutId);
            l = bg ? def->bg : def->fg;
            if (room != cur && (only < 0 || room - g_api.o.rooms == only) &&
                room->load.tilesetId == cur->load.tilesetId &&
                OnCells(def->fg, room) && !(def->fg->rect.params & 0x80) &&
                OnCells(l, room) && l->tileDef->gfxPage == r->page &&
                l->tileDef->gfxIndex == r->gfx && l->tileDef->clut == r->clut) {
                n->layout = l->layout;
                n->w = (room->right - room->left + 1) * 16;
                n->h = (room->bottom - room->top + 1) * 16;
                n->ox = (room->left - g_Tilemap.left) * 16;
                n->oy = (room->top - g_Tilemap.top) * 16;
            }
            break;
        }
    }
    tx -= n->ox;
    ty -= n->oy;
    if (!n->layout || tx < 0 || tx >= n->w || ty < 0 || ty >= n->h) {
        return -1;
    }
    return n->layout[ty * n->w + tx];
}

// room_edge 3, the junction rule: an empty tile in the first or last tile
// row of the next room (the rows a room one cell high leaves empty, where
// a taller room has art) takes the room's own edge tiles (as room_edge 1)
static bool JunctionHole(s32 tile, s32 ty, const NextRoom* n) {
    ty -= n->oy;
    return tile == 0 && (ty == 0 || ty == n->h - 1);
}

// No next room around a boss fight: its doors are shut, and the next room
// in the margin is a picture the fight never shows (RNZ1 room 0: grey
// frames and red brick by the purple room of the Darkwing Bat). The margin
// keeps the mirror there. A boss in a stage of its own: the whole stage.
static bool BossRoomAt(s32 stage, s32 room) {
    const struct CheatBoss* b;
    s32 i;
    for (i = 0; i < g_CheatBossCount; i++) {
        b = &g_CheatBosses[i];
        if (stage == b->stage && (b->stage != b->host || room == b->room)) {
            return true;
        }
    }
    return false;
}
static bool BossRoom(void) {
    return BossRoomAt(g_LastRoom.stage, g_LastRoom.room);
}

// The room slide (5087C.c): can the walk from the room old into the room
// nw of the loaded room table slide? The room that was left must draw
// beside the new one from its tiles, as NextRoomTile draws a next room:
// the same palette set and tile set, the fg layers on the map cells of
// their rooms. Not a save, loading or redirect room, not a boss room, not
// a Saturn native stage (no ApronPass). The rooms touch at a left or right
// edge, and the old room lies in the map rows of the new one
// (Wide_SlideRows). *side: 0 when old is left of nw, 1 when right.
static void SlideRoom(WideSlideRoom* s, const RoomHeader* h, s32 index) {
    const LayerDef* fg;

    s->left = h->left;
    s->top = h->top;
    s->right = h->right;
    s->bottom = h->bottom;
    s->tileset = h->load.tilesetId;
    s->objGfx = h->load.objGfxId;
    s->boss = BossRoomAt(g_StageId, index);
    if (s->tileset == 0xFF) { // no layers behind it to read
        return;
    }
    fg = RoomStitch_TileLayer(h->load.tileLayoutId)->fg;
    if (OnCells(fg, h)) {
        s->fgOk = 1;
        s->params = fg->rect.params;
        s->page = fg->tileDef->gfxPage;
        s->index = fg->tileDef->gfxIndex;
        s->clut = fg->tileDef->clut;
    }
}

bool RoomSlide_Can(const RoomHeader* old, const RoomHeader* nw, s32* side) {
    WideSlideRoom a = {0}, b = {0};

    if (g_PcStageLayerRenderer != NULL || !g_api.o.rooms ||
        !g_api.o.tileLayers || old == nw ||
        // a room one cell wide has its own sides (room_fog)
        (RoomFog_Wanted() &&
         (old->left == old->right || nw->left == nw->right))) {
        return false;
    }
    SlideRoom(&a, old, old - g_api.o.rooms);
    SlideRoom(&b, nw, nw - g_api.o.rooms);
    return Wide_SlideCan(&a, &b, side);
}

// sotn.ini room_edge_fade = 1 (default): the wide view shows nothing past
// the left and right room edge. ApronPass skips those cells, WideVignette
// covers them in pure black and darkens the edge tile column linearly over
// its outer EDGE_FADE px (0 in the middle of the tile, black at the room
// edge). On every frame at once, so no frame shows what lies outside.
// side 0 (left), 1 (right): that side is a room edge, not a camera lock
// inside the room (a lock side keeps the old fill and vignette).
#define EDGE_FADE 8
// room_edge of this frame (RenderTilemap; Wide_EdgeMode: room_fill makes
// it 3 in a room one map cell wide): 0 on a Saturn stage (no
// ApronPass under the strips) and in the ST0 throne (its own sides)
static s32 s_EdgeMode;
// this frame has the side fog (room_fog.h): no side fill of any kind
static bool s_Fog;
static s32 RoomEdgeSide(s32 side) {
    if (!g_WideX || !(g_Tilemap.flags & LAYER_SHOW)) {
        return 0;
    }
    return side ? g_Tilemap.width >= g_Tilemap.hSize * 256 : g_Tilemap.x <= 0;
}
static s32 RoomEdgeFade(s32 side) {
    return !s_EdgeMode && g_RoomEdgeFade && RoomEdgeSide(side);
}
// room_edge 1..3: tiles in the side strip past a room edge (Wide_EdgeDark)
static s32 RoomEdgeStrip(s32 side) { return s_EdgeMode && RoomEdgeSide(side); }

// The dark corridor (corridor.h): the seams that have one
static const CorridorSeam s_Seams[] = {
    // room 11 has a purple clear colour (e_background_lightning.h)
    {STAGE_NP3, 21, 40, {2, 3}, {{0x10, 8, 0x38}, {0, 0, 0}}},
};
static bool s_Corridor[2]; // CorridorPass drew on this side in this frame

// the room of the table that holds the map cell mx, my
static const RoomHeader* RoomAt(s32 mx, s32 my) {
    const RoomHeader* room;

    for (room = g_api.o.rooms; room->left != 0x40; room++) {
        if (room->load.tilesetId != 0xFF && mx >= room->left &&
            mx <= room->right && my >= room->top && my <= room->bottom) {
            return room;
        }
    }
    return NULL;
}

// the tile art of the loaded fg
static bool SameArt(const TileDefinition* t) {
    return t->gfxPage == g_Tilemap.tileDef->gfxPage &&
           t->gfxIndex == g_Tilemap.tileDef->gfxIndex &&
           t->clut == g_Tilemap.tileDef->clut;
}

// the fg of room draws with the loaded art (as NextRoomTile)
static bool SeamFits(const RoomHeader* room) {
    const LayerDef* fg = RoomStitch_TileLayer(room->load.tileLayoutId)->fg;

    return OnCells(fg, room) && !(fg->rect.params & 0x80) &&
           SameArt(fg->tileDef);
}

// The active seam on side (0 left, 1 right) of the loaded room, with the two
// rooms at it: rooms[0] left of the seam, rooms[1] right of it. The same
// answer from both rooms.
static const CorridorSeam* SeamRooms(s32 side, const RoomHeader** rooms) {
    s32 plane = side ? g_Tilemap.right + 1 : g_Tilemap.left;
    const CorridorSeam* s;

    for (s = s_Seams; s < s_Seams + LEN(s_Seams); s++) {
        if (s->stage == (s32)g_StageId && s->plane == plane &&
            s->row >= g_Tilemap.top && s->row <= g_Tilemap.bottom) {
            break;
        }
    }
    // the only seam is between rooms one cell wide: the side fog has them
    if (s == s_Seams + LEN(s_Seams) || !g_WideX || RoomFog_Wanted() ||
        g_PcStageLayerRenderer != NULL || g_DemoMode != Demo_None ||
        !g_api.o.rooms || !g_api.o.tileLayers || !g_LastRoom.active ||
        g_LastRoom.stage != (s32)g_StageId ||
        Wide_EdgeMode(g_RoomEdge, g_RoomFill, g_Tilemap.hSize) != 0 ||
        !g_RoomEdgeFade || !RoomEdgeSide(side)) {
        return NULL;
    }
    rooms[0] = RoomAt(plane - 1, s->row);
    rooms[1] = RoomAt(plane, s->row);
    if (!rooms[0] || !rooms[1] || rooms[0]->right != plane - 1 ||
        rooms[1]->left != plane ||
        rooms[0]->load.tilesetId != rooms[1]->load.tilesetId ||
        !SeamFits(rooms[0]) || !SeamFits(rooms[1])) {
        return NULL;
    }
    return s;
}

const CorridorSeam* Corridor_Seam(int side) {
    const RoomHeader* rooms[2];
    return SeamRooms(side, rooms);
}

int Corridor_MapX(void) {
    return CLAMP(g_PlayerX, 0, (s32)g_Tilemap.hSize * 256 - 1);
}

// room_edge 3: the table class of each band of a room one map cell wide.
// A stitched room (room_stitch) is wider: no class, its own fill.
static void EdgeFillBands(void) {
    s32 side, k;
    // the classes change with the room only: recompute when the key does
    static char keyModule[16]; // the name, not the address: it is a buffer
    static s32 key[6] = {-1};
    s32 now[6] = {g_LastRoom.room, s_EdgeMode, g_Tilemap.hSize,
                  g_Tilemap.vSize, g_Tilemap.top, g_LastRoom.stage};

    if (!strncmp(keyModule, g_StageModule, sizeof(keyModule) - 1) &&
        keyModule[0] && !memcmp(key, now, sizeof(key))) {
        return;
    }
    snprintf(keyModule, sizeof(keyModule), "%s", g_StageModule);
    memcpy(key, now, sizeof(key));
    memset(s_FillClass, 0, sizeof(s_FillClass));
    if (s_EdgeMode != 3 || g_Tilemap.hSize != 1 ||
        g_LastRoom.stage != (s32)g_StageId) {
        return;
    }
    for (side = 0; side < 2; side++) {
        for (k = 0; k < g_Tilemap.vSize && k < EDGE_BANDS; k++) {
            s_FillClass[side][k] = EdgeFill_Class(
                g_StageModule, g_LastRoom.room, side, g_Tilemap.top + k);
        }
    }
}

// The own-tile fill of a strip (the room's edge columns, Wide_EdgeColumn)
// has no holes: a cell with no tile in the fg takes the nearest tile of its
// column (Wide_SolidTile) when bg layer 0 shows nothing there either; bg
// layer 0 fills its own holes the same way. So a door opening or open air
// in an edge column is wall in the strip, never black. A backdrop with its
// own size or scroll is taken to cover the cell (it has its own fill).
static bool BgCoversStrip(s32 w, s32 h, s32 tx, s32 ty) {
    const BgLayer* b = &g_BgLayers[0];
    s32 flip;

    if (!(b->flags & LAYER_SHOW) || !b->tileDef || b->hideTimer > 0) {
        return false;
    }
    if ((b->flags & LAYER_WRAP_BG) || b->w * 16 != w || b->h * 16 != h ||
        b->scrollX.i.hi != g_Tilemap.scrollX.i.hi ||
        b->scrollY.i.hi != g_Tilemap.scrollY.i.hi) {
        return true;
    }
    return Wide_SolidTile(
               b->layout, w, h,
               Wide_EdgeColumn(w, tx, ROOM_EDGE_MIRROR_COLS, &flip), ty) != 0;
}

// sotn.ini room_fill_damage: the own-tile cells of the strips of this
// frame that get wall damage (wide.h Wide_Damage), found by ApronPass on
// the fg and drawn by WideVignette in its darken bracket. Only the inner
// DAMAGE_REACH px of a strip: the rest is close to black. The marks stop
// at WIDE_DAMAGE_QUADS quads of the frame (and DAMAGE_G4 G4 in all), so the
// game keeps its G4 primitives (RenderPrimitives runs after the tilemap).
// None in a boss room (WideVignette).
#define DAMAGE_REACH 64
#define DAMAGE_CELLS 128
#define DAMAGE_G4 (MAX_POLY_G4_COUNT / 2)
static struct {
    s16 x, y; // the cell on the screen
    u32 hash;
} s_Marks[DAMAGE_CELLS];
static s32 s_MarkCount;

static void DamageCell(s32 x0, s32 y0, s32 tx, s32 ty, s32 tile) {
    if (!g_RoomFillDamage ||
        !Wide_DamageCell(tile, s_MarkCount, DAMAGE_CELLS)) {
        return;
    }
    s_Marks[s_MarkCount].x = x0;
    s_Marks[s_MarkCount].y = y0;
    s_Marks[s_MarkCount].hash = Wide_DamageHash(
        g_Tilemap.left * 16 + tx, g_Tilemap.top * 16 + ty, g_StageId);
    s_MarkCount++;
}

// the band of a cell at screen y0 (the fg map row of its middle), or -1
static s32 FillBand(TilemapRenderer* r, s32 y0) {
    s32 k = (y0 + TILE_SIZE / 2 - r->y + g_Tilemap.scrollY.i.hi) >> 8;
    return k >= 0 && k < EDGE_BANDS ? k : -1;
}

// The cells of the wide view outside the room (or layer). The loops below
// skip them, as on the PS1. bg 0 is the foreground, 1 is bg layer 0: those
// two take tiles from the apron patch (src/pc/apron.c), and draw here the
// patch cells inside the room with a flipped art. A cell the patch does
// not cover, or a layer without a patch, shows the mirror image of the
// row about the room edge (Wide_MirrorColumn), its art flipped; a row
// above or below the layer repeats the nearest row.
// A flipped tile is a SPRT_16 under a flip draw mode. In its OT slot the
// last added is drawn first: pass f (the flip of its tiles) adds the mode
// without flip before the first tile of a slot and the flip mode after
// the last one, so no other prim sees the flip.
static void ApronPass(TilemapRenderer* r, SPRT_16* sp16, s32 bg, u16* layout,
                      s32 startTx, s32 startTy, s32 subX, s32 subY,
                      bool repeatEdges) {
    s32 i, j, tx, ty, x0, y0, in, flip, pass, page, next, band, fill;
    bool throne = Wide_St0Throne();
    s32 patched = bg <= 1 && Apron_Has(bg);
    // bg layer 0 shows the next room only on the room grid (see NextRoom)
    s32 gridOk =
        bg == 0 || (bg == 1 && !(r->flags & LAYER_WRAP_BG) &&
                    r->roomTileWidth == g_Tilemap.hSize * 16 &&
                    r->roomTileHeight == g_Tilemap.vSize * 16 &&
                    g_BgLayers[0].scrollX.i.hi == g_Tilemap.scrollX.i.hi &&
                    g_BgLayers[0].scrollY.i.hi == g_Tilemap.scrollY.i.hi);
    s32 nextOk = s_EdgeMode != 1 && !BossRoom() && gridOk;
    s32 slideSide = throne ? -1 : SlideSide(), slide;
    NextRoom nextRoom = {-999, -999, NULL};
    static s32 logged = -1;
    u32 slots;
    u16 tile, clut, *row;
    // room_edge_fade: no cell past a left or right room edge (screen x);
    // room_edge 1..3: none past the strip of ROOM_EDGE_STRIP px there (3:
    // a SEAMLESS or junction-only NEAR band goes on to the screen edge)
    s32 edge0 = r->x - g_Tilemap.scrollX.i.hi;
    s32 edge1 = edge0 + g_Tilemap.hSize * 256;
    s32 wall0 = throne             ? -0x7FFF
                : s_Fog            ? edge0
                : RoomEdgeFade(0)  ? edge0
                : RoomEdgeStrip(0) ? edge0 - ROOM_EDGE_STRIP
                                   : -0x7FFF;
    s32 wall1 = throne             ? 0x7FFF
                : s_Fog            ? edge1
                : RoomEdgeFade(1)  ? edge1
                : RoomEdgeStrip(1) ? edge1 + ROOM_EDGE_STRIP
                                   : 0x7FFF;

    if (!WIDE_COLS && !WIDE_ROWS && !patched) {
        return;
    }
    if (bg == 0) {
        s_NextCells[0] = s_NextCells[1] = 0;
        s_FillDrawn[0] = s_FillDrawn[1] = 0;
    }
    for (pass = throne ? 1 : 0; pass < (throne ? 2 : 4); pass++) {
        slots = 0;
        y0 = r->y - subY - WIDE_ROWS * TILE_SIZE;
        for (i = -WIDE_ROWS; i < N_VERTI_TILES + WIDE_ROWS;
             i++, y0 += TILE_SIZE) {
            ty = startTy + i;
            x0 = r->x - subX - WIDE_COLS * TILE_SIZE;
            for (j = -WIDE_COLS; j < N_HORIZ_TILES + WIDE_COLS;
                 j++, x0 += TILE_SIZE) {
                tx = startTx + j;
                band = -1;
                fill = EDGE_FILL_NONE;
                if (s_EdgeMode == 3 && (tx < 0 || tx >= r->roomTileWidth) &&
                    (band = FillBand(r, y0)) >= 0) {
                    fill = s_FillClass[tx >= 0][band];
                }
                // the room slide: on the side of the room that was left,
                // only that room, in any row and out to the screen edge
                slide = slideSide >= 0 &&
                        (slideSide ? tx >= r->roomTileWidth : tx < 0);
                if (slide) {
                    next = gridOk ? NextRoomTile(r, bg, tx, ty, &nextRoom,
                                                 g_SlideRoom)
                                  : -1;
                    if (next < 0) {
                        continue;
                    }
                    if (bg == 0 && pass == 0) {
                        s_NextCells[slideSide]++;
                        if (fill) {
                            s_FillDrawn[slideSide] |= 1u << band;
                        }
                    }
                    flip = 0;
                    tile = next;
                    goto emit;
                }
                if ((x0 + TILE_SIZE <= wall0 || x0 >= wall1) &&
                    !EDGE_FILL_FULL(fill)) {
                    continue;
                }
                in = tx >= 0 && tx < r->roomTileWidth && ty >= 0 &&
                     ty < r->roomTileHeight;
                // room_edge 1, 2: a side strip cell only in a row of the
                // layer, so the strip never reaches past the room picture
                if (s_EdgeMode && (tx < 0 || tx >= r->roomTileWidth) &&
                    (ty < 0 || ty >= r->roomTileHeight)) {
                    continue;
                }
                tile = patched ? Apron_Tile(bg, tx, ty) : 0xFFFF;
                if (throne) {
                    // The room loop draws the right margin from the map.
                    // Reflect that same source about the centre of the view.
                    s32 source = DISP_STAGE_W / TILE_SIZE - 1 - tx;
                    if (tx >= 0 || source >= r->roomTileWidth || ty < 0 ||
                        ty >= r->roomTileHeight) {
                        continue;
                    }
                    tile = layout[ty * r->roomTileWidth + source];
                    flip = 1;
                } else if (in && (tile == 0xFFFF || !(tile & APRON_FLIP))) {
                    continue; // the room loop draws it
                } else if (tile != 0xFFFF) {
                    flip = tile >> 12;
                    tile &= APRON_TILE;
                } else if (nextOk && (s_EdgeMode != 3 || fill) &&
                           (next = NextRoomTile(
                                r, bg, tx, ty, &nextRoom, -1)) >= 0 &&
                           !(s_EdgeMode == 3 &&
                             JunctionHole(next, ty, &nextRoom))) {
                    // room_edge 3: only in a band of the table
                    flip = 0;
                    tile = next;
                    if (bg == 0 && pass == 0) {
                        s_NextCells[tx >= 0]++;
                        if (fill) {
                            s_FillDrawn[tx >= 0] |= 1u << band;
                        }
                    }
                } else if (s_EdgeMode && (tx < 0 || tx >= r->roomTileWidth)) {
                    s32 col = Wide_EdgeColumn(
                        r->roomTileWidth, tx, ROOM_EDGE_MIRROR_COLS, &flip);
                    s32 srcTy = BackdropRow(ty, repeatEdges);
                    tile = layout[srcTy * r->roomTileWidth + col];
                    // a cell draws (and marks) in the pass of its flip only
                    if (flip != pass) {
                        continue;
                    }
                    // no hole in the wall (BgCoversStrip), searched from the
                    // row the tile came from
                    if (tile == 0 &&
                        ((bg == 1 && !r->isSemiTrans) ||
                         (bg == 0 && !BgCoversStrip(r->roomTileWidth,
                                                    r->roomTileHeight, tx,
                                                    srcTy)))) {
                        tile = Wide_SolidTile(layout, r->roomTileWidth,
                                              r->roomTileHeight, col, srcTy);
                    }
                    if (bg == 0 && tile != 0 &&
                        x0 + TILE_SIZE > edge0 - DAMAGE_REACH &&
                        x0 < edge1 + DAMAGE_REACH) {
                        DamageCell(x0, y0, tx, ty, tile);
                    }
                } else {
                    s32 sourceTy = BackdropRow(
                        ClampTile(ty, r->roomTileHeight), repeatEdges);
                    row = layout + sourceTy * r->roomTileWidth;
                    flip = 0;
                    tile = row[tx >= 0 && tx < r->roomTileWidth
                                   ? tx
                                   : Wide_MirrorColumn(r->roomTileWidth, tx,
                                                       &flip)];
                }
            emit:
                if (flip != pass || tile == 0 || tile >= 0x1000 ||
                    g_GpuUsage.sp16 >= MAXSPRT16) {
                    continue;
                }
                page = r->page[tile];
                if (flip && (page >= 32 || !(slots >> page & 1))) {
                    // keep 2 modes for this slot, 24 + 2 for the layer
                    // modes and the vignette
                    if (page >= 32 ||
                        g_GpuUsage.drawModes + 2 + 24 + 2 > MAX_DRAW_MODES) {
                        continue;
                    }
                    slots |= 1 << page;
                    FlipMode(r, page, 0);
                }
                clut = g_ClutIds[r->clut[tile]];
                if (r->clutAlt) {
                    clut = g_ClutIds[0x100 + r->clut[tile]];
                }
                sp16->clut = clut;
                sp16->x0 = x0;
                sp16->y0 = y0;
                // flipped: the texture is read from the far texel back
                sp16->u0 = (u8)(r->gfx[tile] << 4) + (flip & 1 ? 15 : 0);
                sp16->v0 = (r->gfx[tile] & 0xF0) + (flip & 2 ? 15 : 0);
                setSemiTrans(sp16, r->isSemiTrans);
                setShadeTex(sp16, true);
                *r->sp16 = *sp16;
                addPrim(r->order + page + r->ot, r->sp16);
                r->sp16++;
                g_GpuUsage.sp16++;
            }
        }
        for (page = 0; page < 32; page++) {
            if (slots >> page & 1) {
                FlipMode(r, page, pass);
            }
        }
    }
    if (bg == 0 && logged != (g_LastRoom.stage << 8 | g_LastRoom.room)) {
        logged = g_LastRoom.stage << 8 | g_LastRoom.room;
        fprintf(stderr,
                "[preview] stage %02X room %d: next room cells %d left, "
                "%d right\n",
                g_LastRoom.stage, g_LastRoom.room, s_NextCells[0],
                s_NextCells[1]);
        if (s_EdgeMode == 3) { // the table class of each map row, top first
            fprintf(stderr, "[preview] fill %s room %d, %d rows, L/R:",
                    g_StageModule, g_LastRoom.room, g_Tilemap.vSize);
            for (i = 0; i < g_Tilemap.vSize && i < EDGE_BANDS; i++) {
                fprintf(
                    stderr, " %d/%d", s_FillClass[0][i], s_FillClass[1][i]);
            }
            fprintf(stderr, "\n");
        }
    }
}

// A one-screen backdrop can fill the wide canvas behind a wider room.
// Room-width art keeps the same horizontal scale as the foreground and
// entities so that landmarks stay aligned.
static bool StretchBackdrop(TilemapRenderer* r, BgLayer* bg) {
    s32 sx = WIDE_X && bg == g_BgLayers && bg->w == 1 && g_Tilemap.hSize > 1;
    s32 sy = WIDE_Y && bg == g_BgLayers && bg->h == 1;
    s32 vw = DISP_STAGE_W + 2 * WIDE_X, vh = DISP_STAGE_H + 2 * WIDE_Y;
    s32 tx, ty, x, y, xa, xb, ya, yb;
    u16 tile, tpage;
    u8 u, v;
    POLY_GT4* p; // a GT4 slot stays GT4: menu and map code reuse it

    if (!sx && !sy) {
        return false;
    }
    // A scrolling repeat must wrap before drawing, even if its map is one cell.
    if ((r->flags & LAYER_WRAP_BG) &&
        (bg->w > 1 || bg->h > 1 || bg->scrollKind)) {
        return false;
    }
    for (ty = 0; ty < r->roomTileHeight; ty++) {
        y = ty * TILE_SIZE - bg->scrollY.i.hi;
        ya = sy ? y * vh / DISP_STAGE_H - WIDE_Y : y;
        yb = sy ? (y + TILE_SIZE) * vh / DISP_STAGE_H - WIDE_Y : y + TILE_SIZE;
        if (yb <= -WIDE_Y || ya >= DISP_STAGE_H + WIDE_Y) {
            continue;
        }
        for (tx = 0; tx < r->roomTileWidth; tx++) {
            x = tx * TILE_SIZE - bg->scrollX.i.hi;
            xa = sx ? x * vw / DISP_STAGE_W - WIDE_X : x;
            xb = sx ? (x + TILE_SIZE) * vw / DISP_STAGE_W - WIDE_X
                    : x + TILE_SIZE;
            tile = bg->layout[ty * r->roomTileWidth + tx];
            if (xb <= -WIDE_X || xa >= DISP_STAGE_W + WIDE_X || tile == 0 ||
                g_GpuUsage.gt4 >= MAX_POLY_GT4_COUNT) {
                continue;
            }
            u = r->gfx[tile] << 4;
            v = r->gfx[tile] & 0xF0;
            tpage = r->page[tile] + 8 + r->tpage;
            if (r->flags & LAYER_TPAGE_ALT) {
                tpage += 0x80;
            }
            p = &g_CurrentBuffer->polyGT4[g_GpuUsage.gt4++];
            setPolyGT4(p);
            setSemiTrans(p, r->isSemiTrans);
            setShadeTex(p, true);
            setRGB0(p, 0x80, 0x80, 0x80);
            setRGB1(p, 0x80, 0x80, 0x80);
            setRGB2(p, 0x80, 0x80, 0x80);
            setRGB3(p, 0x80, 0x80, 0x80);
            p->x0 = p->x2 = xa + r->x;
            p->x1 = p->x3 = xb + r->x;
            p->y0 = p->y1 = ya + r->y;
            p->y2 = p->y3 = yb + r->y;
            // u8: the last texel column (row) of a page ends at 0xFF
            p->u0 = p->u2 = u;
            p->u1 = p->u3 = u == 0xF0 ? 0xFF : u + TILE_SIZE;
            p->v0 = p->v1 = v;
            p->v2 = p->v3 = v == 0xF0 ? 0xFF : v + TILE_SIZE;
            p->tpage = tpage;
            p->clut = g_ClutIds[r->clut[tile] + (r->clutAlt ? 0x100 : 0)];
            addPrim(r->order + r->page[tile] + r->ot, p);
        }
    }
    return true;
}

// The wide view outside the camera range: a room, or a lock of the camera,
// narrower than the view shows the room beyond the range or the edge fill
// of ApronPass there. Then the view darkens outward from the range edge
// (never inside the central 256 px, the PS1 view), in the psyz darken mode
// (the picture times 1 - red/255, so the hue stays): darkness
// d(t) = 1 - (1 - t)^2.5, t 0 at the edge, 1 after a ramp, as gouraud
// strips, then pure black to the screen edge. At a room edge the ramp is
// VIGNETTE_RAMP (the edge fill is not real art), or VIGNETTE_RAMP_NEXT
// where ApronPass shows the next room; at a camera lock inside the room it
// is the whole margin (the room art goes on there).
// A GP0 command of the port switches the mode on and off in the OT. It
// fades in and out over 30 frames, below the HUD (0x1EE) and the dialogue
// (0x1FC), above the stage layers and entities, the room foreground
// (E_ROOM_FOREGROUND 0x1EC: the save room arch) too.
#define VIGNETTE_OT 0x1ED
#define VIGNETTE_FADE 30
#define VIGNETTE_STRIPS 12 // a side, and one flat strip
#define VIGNETTE_RAMP 48      // px, 3 tiles
#define VIGNETTE_RAMP_NEXT 64 // px, 4 tiles
#define VIGNETTE_GP0 0x10     // a NOP on the PS1 GPU
static int VignetteGp0(const u_long* words, int n, void* user) {
    Psyz_VideoSetDarken(words[0] & 1);
    return 1;
}

static void VignetteModeAt(TilemapRenderer* r, s32 ot, s32 on) {
    setlen(r->dr, 1);
    r->dr->code[0] = VIGNETTE_GP0 << 24 | on;
    addPrim(&r->ot[ot], r->dr);
    r->dr++;
    g_GpuUsage.drawModes++;
}

static void VignetteMode(TilemapRenderer* r, s32 on) {
    VignetteModeAt(r, VIGNETTE_OT, on);
}

// darkness at x px out of a w px ramp, of 0xFF, times fade
static s32 VignetteDark(s32 x, s32 w, s32 fade) {
    float t = x < w ? (float)x / w : 1.0f;
    return (s32)(0xFF * (1.0f - powf(1.0f - t, 2.5f)) + 0.5f) * fade /
           VIGNETTE_FADE;
}

// the stage rows of a darken quad: the held view (g_WideHoldY) shows rows
// past the frame
#define DARK_Y0 (-WIDE_Y - WIDE_ROWS * TILE_SIZE)
#define DARK_Y1 (DISP_STAGE_H + WIDE_Y + WIDE_ROWS * TILE_SIZE)

// a G4 over xa..xb, ya..yb with no colours yet, or NULL
static POLY_G4* RectG4(s32 xa, s32 xb, s32 ya, s32 yb) {
    POLY_G4* p;

    if (xb <= xa || yb <= ya || g_GpuUsage.g4 >= MAX_POLY_G4_COUNT) {
        return NULL;
    }
    p = &g_CurrentBuffer->polyG4[g_GpuUsage.g4++];
    setPolyG4(p);
    p->x0 = p->x2 = xa;
    p->x1 = p->x3 = xb;
    p->y0 = p->y1 = ya;
    p->y2 = p->y3 = yb;
    return p;
}

// a darken quad xa..xb over the rows ya..yb: darkness ca at xa, cb at xb
static void DarkBandAt(TilemapRenderer* r, s32 ot, s32 xa, s32 xb, s32 ya,
                       s32 yb, s32 ca, s32 cb) {
    POLY_G4* p = RectG4(xa, xb, ya, yb);

    if (!p) {
        return;
    }
    setSemiTrans(p, true);
    setRGB0(p, ca, ca, ca);
    setRGB2(p, ca, ca, ca);
    setRGB1(p, cb, cb, cb);
    setRGB3(p, cb, cb, cb);
    addPrim(&r->ot[ot], p);
}

static void DarkBand(TilemapRenderer* r, s32 xa, s32 xb, s32 ya, s32 yb,
                     s32 ca, s32 cb) {
    DarkBandAt(r, VIGNETTE_OT, xa, xb, ya, yb, ca, cb);
}

// a darken quad xa..xb over all stage rows
static void DarkQuad(TilemapRenderer* r, s32 xa, s32 xb, s32 ca, s32 cb) {
    DarkBand(r, xa, xb, DARK_Y0, DARK_Y1, ca, cb);
}

// The strip past the room edge e (screen x) on side 0 (left) or 1, over
// the rows ya..yb: Wide_EdgeDark (seam, dark, feather) in 5 gouraud quads
// (the feather, then the curve in 4), black past ROOM_EDGE_STRIP px.
// level: Wide_EdgeFadeIn.
static void StripQuads(TilemapRenderer* r, s32 side, s32 e, s32 level,
                       s32 seam, s32 dark, s32 feather, s32 ya, s32 yb) {
    s32 k, a, b, ca, cb;

    // the GPU clips the quads to the screen and to the stage rows
    for (k = 0; k < 5; k++) {
        a = k ? feather + (ROOM_EDGE_STRIP - feather) * (k - 1) / 4 : 0;
        b = feather + (ROOM_EDGE_STRIP - feather) * k / 4;
        ca = Wide_EdgeFadeIn(Wide_EdgeDark(a, seam, dark, feather), level);
        cb = Wide_EdgeFadeIn(Wide_EdgeDark(b, seam, dark, feather), level);
        ca = SideDark(side, ca);
        cb = SideDark(side, cb);
        if (side) {
            DarkBand(r, e + a, e + b, ya, yb, ca, cb);
        } else {
            DarkBand(r, e - b, e - a, ya, yb, cb, ca);
        }
    }
    ca = SideDark(side, 0xFF);
    if (side) {
        DarkBand(r, e + ROOM_EDGE_STRIP, DISP_STAGE_W + g_WideX, ya, yb, ca, ca);
    } else {
        DarkBand(r, -g_WideX, e - ROOM_EDGE_STRIP, ya, yb, ca, ca);
    }
}

// room_edge 3: the class a band of the strip on side shows (the table
// class where ApronPass drew the next room there, else none)
static s32 BandClass(s32 side, s32 k) {
    return k < EDGE_BANDS && (s_FillDrawn[side] >> k & 1) ? s_FillClass[side][k]
                                                          : EDGE_FILL_NONE;
}

// room_edge 1..3: the strip past the room edge e on side 0 (left) or 1.
// The hybrid strip (1) joins the room without darkening at the seam. The
// next room (room_edge 2, ApronPass found its cells on this side) has a
// black seam with the inner EDGE_FADE ramp of room_edge_fade. room_edge 3
// darkens each run of map row bands of one class by Wide_EdgeBand: no
// darkening (and no fade-in after a room load) where SEAMLESS or NEAR at a
// row junction only.
// sotn.ini room_fill_dim makes every strip darker (Wide_Dim); it is read on
// each frame, so a change in the port menu shows at once.
static void EdgeStrip(TilemapRenderer* r, s32 side, s32 e, s32 level) {
    s32 next = s_EdgeMode == 2 && s_NextCells[side];
    s32 n = g_Tilemap.vSize, oy = r->y - g_Tilemap.scrollY.i.hi;
    s32 k, j, cls, dark, feather, ya, yb;

    if (s_EdgeMode == 3) {
        for (k = 0; k < n; k = j) {
            cls = BandClass(side, k);
            for (j = k + 1; j < n && BandClass(side, j) == cls; j++) {
            }
            if (Wide_EdgeBand(cls, &dark, &feather)) {
                Wide_EdgeBandY(k, j, n, oy, DARK_Y0, DARK_Y1, &ya, &yb);
                StripQuads(r, side, e, level, 0, Wide_Dim(dark, g_RoomFillDim),
                           feather, ya, yb);
            }
        }
        return;
    }
    StripQuads(r, side, e, level, next ? 0xFF : 0,
               Wide_Dim(next ? ROOM_EDGE_NEXT_DARK : ROOM_EDGE_HYB_DARK,
                        g_RoomFillDim),
               next ? ROOM_EDGE_NEXT_FEATHER : ROOM_EDGE_HYB_FEATHER, DARK_Y0,
               DARK_Y1);
    if (next) { // inside the room, as room_edge_fade
        k = SideDark(side, 0xFF);
        if (side) {
            DarkQuad(r, e - EDGE_FADE, e, 0, k);
        } else {
            DarkQuad(r, e, e + EDGE_FADE, k, 0);
        }
    }
}

// The dark corridor. Its tiles, sky and black share one OT slot, above the
// bg layers (0x20) and the background trees (0x5A..0x5E), below the fg.
#define CORRIDOR_OT 0x5F
#define CORRIDOR_HERO_OT 0x90 // the darkness under the player (0x94)
#define CORRIDOR_COLS 64      // a 960 px view shows 61 tile columns

typedef struct {
    s16 x, col;  // on the screen, in the layout
    u8 flip, other; // drawn mirrored; of the room past the seam
} CorridorCol;

static void CorridorLayer(TilemapRenderer* r, u32 flags) {
    r->flags = flags;
    r->clutAlt = flags & LAYER_CLUT_ALT;
    r->isSemiTrans = (flags & LAYER_SEMI_TRANS) != 0;
    r->tpage = r->isSemiTrans ? flags & LAYER_TPAGE_ID : 0;
}

// The 16 band rows (from tile row `row`) of one layer of one room. A tile
// needs the draw mode of its page and flip, and all share one slot: the
// tiles go in by flip and page, then their mode (so it is drawn first).
static void CorridorTiles(TilemapRenderer* r, SPRT_16* sp16, const u16* layout,
                          s32 w, s32 row, s32 y0, const CorridorCol* cols,
                          s32 n, s32 other) {
    s32 flip, page, i, t;
    u32 pages;
    u16 tile;

    for (flip = 0; flip < 2; flip++) {
        pages = 0;
        for (i = 0; i < n; i++) {
            if (cols[i].other != other || cols[i].flip != flip) {
                continue;
            }
            for (t = 0; t < 16; t++) {
                tile = layout[(row + t) * w + cols[i].col];
                if (tile && tile < 0x1000 && r->page[tile] < 32) {
                    pages |= 1u << r->page[tile];
                }
            }
        }
        for (page = 0; page < 32; page++) {
            // the draw mode reserve of ApronPass
            if (!(pages >> page & 1) ||
                g_GpuUsage.drawModes + 1 + 24 + 2 > MAX_DRAW_MODES) {
                continue;
            }
            for (i = 0; i < n; i++) {
                if (cols[i].other != other || cols[i].flip != flip) {
                    continue;
                }
                for (t = 0; t < 16; t++) {
                    tile = layout[(row + t) * w + cols[i].col];
                    if (!tile || tile >= 0x1000 || r->page[tile] != page ||
                        g_GpuUsage.sp16 >= MAXSPRT16) {
                        continue;
                    }
                    sp16->clut =
                        g_ClutIds[(r->clutAlt ? 0x100 : 0) + r->clut[tile]];
                    sp16->x0 = cols[i].x;
                    sp16->y0 = y0 + t * TILE_SIZE;
                    sp16->u0 = (u8)(r->gfx[tile] << 4) + (flip ? 15 : 0);
                    sp16->v0 = r->gfx[tile] & 0xF0;
                    setSemiTrans(sp16, r->isSemiTrans);
                    setShadeTex(sp16, true);
                    *r->sp16 = *sp16;
                    addPrim(&r->ot[CORRIDOR_OT], r->sp16);
                    r->sp16++;
                    g_GpuUsage.sp16++;
                }
            }
            r->order = CORRIDOR_OT - page;
            FlipMode(r, page, flip);
        }
    }
}

// an opaque flat quad in the corridor slot
static void CorridorRect(TilemapRenderer* r, s32 xa, s32 xb, s32 ya, s32 yb,
                         const u8* c) {
    POLY_G4* p = RectG4(xa, xb, ya, yb);

    if (!p) {
        return;
    }
    setRGB0(p, c[0], c[1], c[2]);
    setRGB1(p, c[0], c[1], c[2]);
    setRGB2(p, c[0], c[1], c[2]);
    setRGB3(p, c[0], c[1], c[2]);
    addPrim(&r->ot[CORRIDOR_OT], p);
}

// The corridor past each seam edge of the room: its own edge columns, then
// (past the seam) the edge columns of the other room and that room itself.
static void CorridorPass(TilemapRenderer* r, SPRT_16* sp16) {
    static const u8 black[3];
    const RoomHeader* rooms[2];
    const CorridorSeam* s;
    CorridorCol cols[CORRIDOR_COLS];
    s32 side, k, n, m, tx, x, e, y0, w, wo, col, flip, i;

    for (side = 0; side < 2; side++) {
        if (!(s = SeamRooms(side, rooms))) {
            continue;
        }
        // the room on this side of the seam is rooms[!side]
        const RoomHeader* own = rooms[!side];
        const RoomHeader* nw = rooms[side];
        e = (side ? g_Tilemap.hSize * 256 : 0) - g_Tilemap.scrollX.i.hi + r->x;
        // the edge and its cover ramp (WideVignette) are off the screen
        if (side ? e - EDGE_FADE >= DISP_STAGE_W + g_WideX
                 : e + EDGE_FADE <= -g_WideX) {
            continue;
        }
        y0 = (s->row - g_Tilemap.top) * 256 - g_Tilemap.scrollY.i.hi + r->y;
        w = g_Tilemap.hSize * 16;
        wo = (nw->right - nw->left + 1) * 16;
        for (k = n = 0; k < 16 + wo && n < CORRIDOR_COLS; k++) {
            x = side ? e + k * TILE_SIZE : e - (k + 1) * TILE_SIZE;
            if (x <= -g_WideX - TILE_SIZE || x >= DISP_STAGE_W + g_WideX) {
                continue;
            }
            flip = 0;
            if (k < 8) { // our corridor
                col = Wide_EdgeColumn(
                    w, side ? w + k : -1 - k, s->cols[!side], &flip);
            } else {
                m = k - 16; // < 0: the corridor of the other room
                tx = side ? m : wo - 1 - m;
                col = m < 0 ? Wide_EdgeColumn(wo, tx, s->cols[side], &flip)
                            : tx;
            }
            cols[n].x = x;
            cols[n].col = col;
            cols[n].flip = flip;
            cols[n].other = k >= 8;
            n++;
        }

        if (g_GpuUsage.drawModes + 1 + 24 + 2 > MAX_DRAW_MODES) {
            continue;
        }
        s_Corridor[side] = true; // WideVignette opens the edge cover
        // the last added is drawn first: a plain mode (the slot ends with no
        // flip), the fg, the bg, the sky, the black
        r->order = CORRIDOR_OT;
        CorridorLayer(r, 0);
        FlipMode(r, 0, 0);
        for (i = 0; i < 4; i++) { // fg own, fg other, bg own, bg other
            const RoomHeader* room = i & 1 ? nw : own;
            const RoomDef* def = RoomStitch_TileLayer(room->load.tileLayoutId);
            const LayerDef* l = i < 2 ? def->fg : def->bg;
            const u16* layout = l ? l->layout : NULL;
            u32 flags = l ? l->flags : 0;

            if (i == 0) { // the loaded fg
                layout = g_Tilemap.fg;
                flags = g_Tilemap.flags;
            } else if (i >= 2 && (!OnCells(l, room) || !SameArt(l->tileDef) ||
                                  !(flags & LAYER_SHOW))) {
                continue;
            }
            CorridorLayer(r, flags);
            CorridorTiles(r, sp16, layout, (room->right - room->left + 1) * 16,
                          (s->row - room->top) * 16, y0, cols, n, i & 1);
        }
        if (s->sky[side][0] | s->sky[side][1] | s->sky[side][2]) {
            // over the other room: d = 256 and on
            x = side ? e + 256 : e - 256 - wo * TILE_SIZE;
            CorridorRect(
                r, x, x + wo * TILE_SIZE, y0, y0 + 256, s->sky[side]);
        }
        CorridorRect(r, side ? e : -g_WideX,
                     side ? DISP_STAGE_W + g_WideX : e, y0, y0 + 256, black);
    }
}

// the corridor darkness over the band rows y0..y0+256, outward from the
// room edge e: under the player, or over everything (l: Corridor_Light)
static void CorridorShade(TilemapRenderer* r, s32 side, s32 e, s32 y0,
                          bool under, float l) {
    static const s16 cut[] = {0,   18,  36,  54,  72,  90,  108, 128,
                              148, 166, 184, 202, 220, 238, 256};
    s32 ot = under ? CORRIDOR_HERO_OT : VIGNETTE_OT;
    s32 i, a, b, ca, cb;

    for (i = 0; i < LEN(cut) - 1; i++) {
        a = cut[i];
        b = cut[i + 1];
        ca = under ? Corridor_Under(a) : Corridor_Over(a, a >= CORRIDOR_LEN, l);
        cb = under ? Corridor_Under(b) : Corridor_Over(b, a >= CORRIDOR_LEN, l);
        if (side) {
            DarkBandAt(r, ot, e + a, e + b, y0, y0 + 256, ca, cb);
        } else {
            DarkBandAt(r, ot, e - b, e - a, y0, y0 + 256, cb, ca);
        }
    }
}

// The vignette of a side with a corridor, inside the darken bracket of
// WideVignette. Above and below the band: the room edge cover (ca).
static void CorridorVignette(TilemapRenderer* r, s32 side, s32 e, s32 ca) {
    const CorridorSeam* s = Corridor_Seam(side);
    s32 by = (s->row - g_Tilemap.top) * 256;
    s32 y0 = by - g_Tilemap.scrollY.i.hi + r->y;
    s32 n = side ? g_Tilemap.hSize * 256 + CORRIDOR_LEN - g_PlayerX
                 : g_PlayerX + CORRIDOR_LEN;
    s32 lat = Corridor_Lat(g_PlayerY, by);
    float l = Corridor_Light(MAX(n, 0), lat);
    s32 xa = side ? e : -g_WideX;
    s32 xb = side ? DISP_STAGE_W + g_WideX : e;
    s32 k, ya, yb, c;
    POLY_G4* p;

    for (k = 0; k < 2; k++) {
        ya = k ? y0 + 256 : DARK_Y0;
        yb = k ? DARK_Y1 : y0;
        if (side) {
            DarkBand(r, e - EDGE_FADE, e, ya, yb, 0, ca);
        } else {
            DarkBand(r, e, e + EDGE_FADE, ya, yb, ca, 0);
        }
        DarkBand(r, xa, xb, ya, yb, ca, ca);
    }
    CorridorShade(r, side, e, y0, false, l);
    c = Corridor_Over(256, 1, l);
    DarkBand(r, side ? e + 256 : xa, side ? xb : e - 256, y0, y0 + 256, c, c);
    // the player off the band: the top of the corridor fades into the black
    if (lat > 0 && (p = RectG4(xa, xb, y0, y0 + 32))) {
        c = (s32)(255 * Corridor_Sm(lat / 64.0f) + .5f);
        setSemiTrans(p, true);
        setRGB0(p, c, c, c);
        setRGB1(p, c, c, c);
        setRGB2(p, 0, 0, 0);
        setRGB3(p, 0, 0, 0);
        addPrim(&r->ot[VIGNETTE_OT], p);
    }
    // 2 modes here, 1 for the end of the WideVignette bracket
    if (g_GpuUsage.drawModes + 3 <= MAX_DRAW_MODES) {
        VignetteModeAt(r, CORRIDOR_HERO_OT, 0);
        CorridorShade(r, side, e, y0, true, 0);
        VignetteModeAt(r, CORRIDOR_HERO_OT, 1);
    }
}

// The fade-in waits VIGNETTE_HOLD frames after the range gets narrow (a
// cutscene or a camera lock narrows it while the camera still pans). No
// wait in a room narrow from its load, or while the fade-out still runs.
// The fade-out starts at once, at the last narrow edges.
#define VIGNETTE_HOLD 60

// The save room look (save_room_look.h): the halo mesh, angles x bands, and
// the dark of the open sides, 1 flat quad and SAVE_STRIPS strips a side
#define SAVE_ANGLES 32
#define SAVE_BANDS 5
#define SAVE_FAR 700 // px, past the view from the halo centre
#define SAVE_STRIPS 10
#define SAVE_G4 (SAVE_ANGLES * SAVE_BANDS + 2 * (SAVE_STRIPS + 1))

static void SaveDarkness(TilemapRenderer* r) {
    float t = (float)((u32)g_Timer * 8 / 60) / 8; // 8 steps a second
    float cx, cy, radius[SAVE_ANGLES];
    s32 px0, py0, i, k, side;

    if (g_GpuUsage.g4 + SAVE_G4 > MAX_POLY_G4_COUNT) {
        return;
    }
    SaveLook_Pivot(g_Tilemap.scrollX.i.hi, g_Tilemap.scrollY.i.hi, r->x, r->y,
                   &px0, &py0);
    SaveLook_HaloCentre(px0, py0, t, &cx, &cy);
    for (i = 0; i < SAVE_ANGLES; i++) {
        radius[i] = SaveLook_HaloRadius(i * SAVE_TAU / SAVE_ANGLES, t);
    }
    for (k = 0; k < SAVE_BANDS; k++) {
        s32 ca = 255 * SaveLook_HaloDark(k / 4.0f) + .5f;
        s32 cb = 255 * SaveLook_HaloDark((k + 1) / 4.0f) + .5f;

        for (i = 0; i < SAVE_ANGLES; i++) {
            POLY_G4* p = RectG4(0, 1, 0, 1);
            s16 x[4], y[4];
            s32 v;

            if (!p) {
                return;
            }
            // 0, 1: the inner ring; 2, 3: the outer one
            for (v = 0; v < 4; v++) {
                s32 n = (i + (v & 1)) % SAVE_ANGLES;
                s32 ring = k + (v >> 1);
                float a = n * SAVE_TAU / SAVE_ANGLES;
                float d = ring < SAVE_BANDS
                              ? radius[n] + SAVE_HALO_SOFT * ring / 4
                              : SAVE_FAR;

                x[v] = lrintf(cx + d * cosf(a));
                y[v] = lrintf(cy + d * sinf(a));
            }
            p->x0 = x[0], p->y0 = y[0];
            p->x1 = x[1], p->y1 = y[1];
            p->x2 = x[2], p->y2 = y[2];
            p->x3 = x[3], p->y3 = y[3];
            setSemiTrans(p, true);
            setRGB0(p, ca, ca, ca);
            setRGB1(p, ca, ca, ca);
            setRGB2(p, cb, cb, cb);
            setRGB3(p, cb, cb, cb);
            addPrim(&r->ot[VIGNETTE_OT], p);
        }
    }
    for (side = 0; side < 2; side++) {
        s32 d = side ? DISP_STAGE_W - g_PlayerX : g_PlayerX;
        s32 open = SaveLook_SideOpen(side);
        s32 dir = side ? -1 : 1; // inward
        s32 e = px0 - dir * SAVE_HALF_ROOM;
        s32 ca = 255 * SaveLook_SideDark(open, d, 0) + .5f;

        if (!ca) {
            continue;
        }
        if (side) {
            DarkQuad(r, e - 20, MAX(e, DISP_STAGE_W + g_WideX), ca, ca);
        } else {
            DarkQuad(r, MIN(e, -g_WideX), e + 20, ca, ca);
        }
        for (k = 0; k < SAVE_STRIPS; k++) {
            s32 a = 20 + 10 * k, b = a + 10;
            s32 da = 255 * SaveLook_SideDark(open, d, a) + .5f;
            s32 db = 255 * SaveLook_SideDark(open, d, b) + .5f;

            if (side) {
                DarkQuad(r, e - b, e - a, db, da);
            } else {
                DarkQuad(r, e + a, e + b, da, db);
            }
        }
    }
}

static void WideVignette(TilemapRenderer* r) {
    static s32 fade, init, hold, room = -1, last[2], ramp[2];
    static s32 throneFade;
    static s32 level, stripMode, stripRoom; // room_edge 1, 2 (EdgeStrip)
    static const void* stripKey;
    s32 mapRoom = g_StageId << 16 | g_Tilemap.left << 8 | g_Tilemap.top;
    s32 edge[2], side, k, a, b, ca, cb, xa, xb, narrow, out, cover[2], g4;
    s32 strip[2];
    s32 key = g_LastRoom.stage << 8 | g_LastRoom.room;

    if (!init) {
        init = 1;
        Psyz_GpuRegisterCommandHandler(VIGNETTE_GP0, VignetteGp0, NULL);
    }

    // the save room look: the halo and the dark sides over the whole clip
    if (SaveLook_On()) {
        hold = fade = throneFade = level = 0;
        stripKey = NULL;
        room = key;
        if (g_GpuUsage.drawModes + 2 <= MAX_DRAW_MODES) {
            VignetteMode(r, 0);
            SaveDarkness(r);
            VignetteMode(r, 1);
        }
        return;
    }

    // the side fog: one primitive over the whole clip, also while hideTimer
    // hides a new room
    if (s_Fog) {
        hold = fade = throneFade = level = 0;
        stripKey = NULL;
        room = key;
        RoomFog_Add(&r->ot[VIGNETTE_OT]);
        return;
    }

    // ST0 throne in 16:9: both side pictures, Wide_ThroneDark as strips
    if (Wide_St0Throne()) {
        hold = fade = 0;
        room = key;
        if ((g_Tilemap.flags & LAYER_SHOW) &&
            g_GpuUsage.drawModes + 2 <= MAX_DRAW_MODES) {
            throneFade = MIN(throneFade + 1, THRONE_VIGNETTE_FADE);
            VignetteMode(r, 0);
            for (k = 0; k < VIGNETTE_STRIPS; k++) {
                a = g_WideX * k / VIGNETTE_STRIPS;
                b = g_WideX * (k + 1) / VIGNETTE_STRIPS;
                ca = Wide_ThroneDark(a, g_WideX) * throneFade /
                     THRONE_VIGNETTE_FADE;
                cb = Wide_ThroneDark(b, g_WideX) * throneFade /
                     THRONE_VIGNETTE_FADE;
                DarkQuad(r, -b, -a, cb, ca);
                DarkQuad(r, DISP_STAGE_W + a, DISP_STAGE_W + b, ca, cb);
            }
            VignetteMode(r, 1);
        }
        return;
    }
    throneFade = 0;

    edge[0] = MAX(g_Tilemap.x, 0) - g_Tilemap.scrollX.i.hi + r->x;
    edge[1] = MIN(g_Tilemap.width, g_Tilemap.hSize * 256) -
              g_Tilemap.scrollX.i.hi + r->x;
    narrow = g_WideX && (g_Tilemap.flags & LAYER_SHOW) &&
             edge[1] - edge[0] < DISP_STAGE_W + 2 * g_WideX;
    if (narrow) {
        last[0] = MIN(edge[0], 0);
        last[1] = MAX(edge[1], DISP_STAGE_W);
        ramp[0] = g_Tilemap.x > 0   ? g_WideX
                  : s_NextCells[0] ? VIGNETTE_RAMP_NEXT
                                   : VIGNETTE_RAMP;
        ramp[1] = g_Tilemap.width < g_Tilemap.hSize * 256 ? g_WideX
                  : s_NextCells[1]                         ? VIGNETTE_RAMP_NEXT
                                                           : VIGNETTE_RAMP;
        if (fade || room != key) {
            hold = VIGNETTE_HOLD;
        }
        if (hold < VIGNETTE_HOLD) {
            if (!hold++) {
                fprintf(stderr, "[vignette] narrow at frame %d\n", g_Timer);
            }
        } else if (fade < VIGNETTE_FADE) {
            fade++;
            if (fade == 1 || fade == VIGNETTE_FADE) {
                fprintf(stderr, "[vignette] fade %d at frame %d\n", fade,
                        g_Timer);
            }
        }
    } else {
        hold = 0;
        fade = MAX(fade - 1, 0);
    }
    if (g_Tilemap.flags & LAYER_SHOW) {
        room = key; // the first frame of a room decides on its hold
    }
    // a room edge on the screen (room_edge_fade)
    cover[0] = RoomEdgeFade(0) && edge[0] > -g_WideX;
    cover[1] = RoomEdgeFade(1) && edge[1] < DISP_STAGE_W + g_WideX;
    // room_edge 1, 2: its strip, from black after a room load or a change
    // of the setting (the map cell and fg layout of the room)
    strip[0] = RoomEdgeStrip(0) && edge[0] > -g_WideX;
    strip[1] = RoomEdgeStrip(1) && edge[1] < DISP_STAGE_W + g_WideX;
    if (stripKey != g_Tilemap.fg || stripRoom != mapRoom ||
        stripMode != s_EdgeMode) {
        stripKey = g_Tilemap.fg;
        stripRoom = mapRoom;
        stripMode = s_EdgeMode;
        level = 0;
    } else if (strip[0] || strip[1]) {
        level = MIN(level + 1, ROOM_EDGE_FADE);
    }
    if ((!fade && !cover[0] && !cover[1] && !strip[0] && !strip[1]) ||
        g_GpuUsage.drawModes + 2 > MAX_DRAW_MODES) {
        return;
    }
    // the last added is drawn first in its slot: on, the quads, off
    VignetteMode(r, 0);
    for (side = 0; side < 2; side++) {
        if (strip[side]) {
            EdgeStrip(r, side, edge[side], level);
            continue;
        }
        if (cover[side]) { // the ramp inside the edge tile, black outside
            ca = SideDark(side, 0xFF); // a room slide: black at its end
            if (s_Corridor[side]) {
                CorridorVignette(r, side, edge[side], ca);
                continue;
            }
            if (side) {
                DarkQuad(r, edge[1] - EDGE_FADE, edge[1], 0, ca);
                DarkQuad(r, edge[1], DISP_STAGE_W + g_WideX, ca, ca);
            } else {
                DarkQuad(r, edge[0], edge[0] + EDGE_FADE, ca, 0);
                DarkQuad(r, -g_WideX, edge[0], ca, ca);
            }
            continue;
        }
        if (!fade || RoomEdgeFade(side) || RoomEdgeStrip(side)) {
            continue; // a room edge off the screen: nothing to darken
        }
        // px from the edge to the screen edge
        out = side ? DISP_STAGE_W + g_WideX - last[1] : last[0] + g_WideX;
        for (k = 0; k <= VIGNETTE_STRIPS; k++) {
            // a..b px from the edge, outward; strip k = STRIPS is flat
            a = ramp[side] * MIN(k, VIGNETTE_STRIPS) / VIGNETTE_STRIPS;
            b = k < VIGNETTE_STRIPS
                    ? ramp[side] * (k + 1) / VIGNETTE_STRIPS
                    : out;
            b = MIN(b, out);
            if (b <= a) {
                continue;
            }
            ca = VignetteDark(a, ramp[side], fade);
            cb = VignetteDark(b, ramp[side], fade);
            xa = side ? last[1] + a : last[0] - b; // the left x of the strip
            xb = side ? last[1] + b : last[0] - a;
            DarkQuad(r, xa, xb, side ? ca : cb, side ? cb : ca);
        }
    }
    // the wall damage, after the strips: they come first when G4 runs out
    // (none around a boss fight: the G4 budget is the fight's)
    g4 = g_GpuUsage.g4;
    for (k = 0; k < s_MarkCount && !BossRoom(); k++) {
        WideMark m[WIDE_MARKS_MAX];
        s32 n = Wide_Damage(s_Marks[k].hash, m);

        n = Wide_DamageFit(g_GpuUsage.g4 - g4, WIDE_DAMAGE_QUADS, n);
        for (a = 0; a < n && g_GpuUsage.g4 < DAMAGE_G4; a++) {
            xa = s_Marks[k].x + m[a].x;
            b = s_Marks[k].y + m[a].y;
            DarkBand(r, xa, xa + m[a].w, b, b + m[a].h, m[a].a, m[a].b);
        }
    }
    VignetteMode(r, 1);
}
#endif

#ifdef PLATFORM_PSYZ
// NZ0 elevator: the lattice tiles draw above the cab, chain and player
#define ELEV_ORN_ORDER 0x98 // player is at 0x94
static int ElevatorOrnaments(void) {
    return g_ElevatorFront && g_ElevatorOrnTimer &&
           g_Timer - g_ElevatorOrnTimer < 4;
}
#endif

void RenderTilemap(void) {
#ifdef PLATFORM_PSYZ
    s32 fgpass, fgpasses = 1;
#endif
    s32 i, j;
    s32 l;
    BgLayer* bg;
    s32 subX, subY;
    s32 row;
    u16 tpage;
    u16 tile;
    u16 clut;
    s32 x0, y0;
    s32 tx, ty;
    s32 startTx, startTy;
    u16 page;
    u8 u, v;

#ifdef PLATFORM_PSYZ
    // the apron patch may also cover cells inside the room: graphics only,
    // collision keeps reading the room layout (src/pc/apron.c)
    bool throne = Wide_St0Throne();
    s32 patched;
    u16 patch;
    SPRT_16 _sp16;
    TilemapRenderer _r;
    SPRT_16* sp16 = &_sp16;
    TilemapRenderer* r = &_r;

    // Once a frame: it may load the pictures. The title, the game over and a
    // stage load hide the layer and keep the old room in g_Tilemap.
    s_Fog = (g_Tilemap.flags & LAYER_SHOW) && RoomFog_On();
    s_EdgeMode = throne || s_Fog ? 0
                                  : Wide_EdgeMode(g_RoomEdge, g_RoomFill,
                                                  g_Tilemap.hSize);
    s_MarkCount = 0; // ApronPass on the fg finds the cells of this frame
    s_Corridor[0] = s_Corridor[1] = false;
    EdgeFillBands();
    // a Saturn stage renderer counts hideTimer down: ask before it
    bool roomShown = !g_Tilemap.hideTimer &&
                     (g_Tilemap.flags & LAYER_SHOW) && !(g_PcLayerHide & 1);
    if (g_PcStageLayerRenderer != NULL && g_PcStageLayerRenderer()) {
        s_EdgeMode = 0;
        // its main layer is in slot 0x60: the strips draw first there
        if (s_Fog && roomShown) {
            RoomFog_AddStrips(&g_CurrentBuffer->ot[0x60]);
        }
        // a Saturn stage draws its own layers: the same room edge cover
        // and vignette over them (no ApronPass, so no next room cells)
        r->ot = g_CurrentBuffer->ot;
        r->dr = &g_CurrentBuffer->drawModes[g_GpuUsage.drawModes];
        r->x = g_cameraOffsetX;
        r->y = g_cameraOffsetY;
        s_NextCells[0] = s_NextCells[1] = 0;
        WideVignette(r);
        return;
    }
    // the save room look: two pictures stand for every layer
    if (SaveLook_On()) {
        r->ot = g_CurrentBuffer->ot;
        r->dr = &g_CurrentBuffer->drawModes[g_GpuUsage.drawModes];
        r->x = g_cameraOffsetX;
        r->y = g_cameraOffsetY;
        s_EdgeMode = 0;
        s_NextCells[0] = s_NextCells[1] = 0;
        if (g_Tilemap.hideTimer > 0) {
            g_Tilemap.hideTimer--;
        } else if ((g_Tilemap.flags & LAYER_SHOW) && !(g_PcLayerHide & 1)) {
            SaveLook_AddPicture(&r->ot[0x60], 0);
            SaveLook_AddPicture(&r->ot[VIGNETTE_OT - 1], 1); // the arch slot
        }
        for (i = 0; i < MAX_BG_LAYER_COUNT; i++) {
            if (g_BgLayers[i].hideTimer > 0) {
                g_BgLayers[i].hideTimer--;
            }
        }
        WideVignette(r);
        return;
    }
#else
    SPRT_16* sp16 = ((SPRT_16*)SP(0x00));
    TilemapRenderer* r = ((TilemapRenderer*)SP(sizeof(SPRT_16)));
#endif

    Tilemap* t = &g_Tilemap;
    r->ot = g_CurrentBuffer->ot;
    r->sp16 = &g_CurrentBuffer->sprite16[g_GpuUsage.sp16];
    r->dr = &g_CurrentBuffer->drawModes[g_GpuUsage.drawModes];
    r->rect.x = 0;
    r->rect.y = 0;
    r->rect.w = 255;
    r->rect.h = 255;
    setSprt16(sp16);
    r->x = g_cameraOffsetX;
    r->y = g_cameraOffsetY;
    if (t->hideTimer > 0) {
        t->hideTimer--;
    } else {
        r->flags = t->flags;
#ifdef PLATFORM_PSYZ
        if (g_PcLayerHide & 1) { // the Server layer inspector
            r->flags &= ~LAYER_SHOW;
        }
#endif
        if (r->flags & LAYER_SHOW) {
            r->clutAlt = r->flags & LAYER_CLUT_ALT;
            r->page = t->tileDef->gfxPage;
            r->gfx = t->tileDef->gfxIndex;
            r->clut = t->tileDef->clut;
            r->order = t->order;
            r->roomTileWidth = t->hSize * 16;
            r->roomTileHeight = t->vSize * 16;
            subX = t->scrollX.i.hi & 0xF;
            startTx = t->scrollX.i.hi >> 4;
            subY = t->scrollY.i.hi & 0xF;
            startTy = t->scrollY.i.hi >> 4;
            r->tpage = 0;
            r->isSemiTrans = false;
            if (r->flags & LAYER_SEMI_TRANS) {
                r->isSemiTrans = true;
                r->tpage = r->flags & LAYER_TPAGE_ID;
            }
#ifdef PLATFORM_PSYZ
            patched = !throne && Apron_Has(0);
#endif
#ifdef PLATFORM_PSYZ
            fgpasses = ElevatorOrnaments() ? 2 : 1;
            for (fgpass = 0; fgpass < fgpasses; fgpass++) {
            if (fgpasses == 2) {
                r->order = fgpass ? ELEV_ORN_ORDER : t->order;
            }
#endif
            y0 = r->y - subY - WIDE_ROWS * TILE_SIZE;
            for (i = -WIDE_ROWS; i < N_VERTI_TILES + WIDE_ROWS;
                 i++, y0 += TILE_SIZE) {
                x0 = r->x - subX - WIDE_COLS * TILE_SIZE;
                ty = startTy + i;
                if (ty < 0) {
                    continue;
                }
                if (ty >= r->roomTileHeight) {
                    break;
                }
                row = ty * r->roomTileWidth;
                r->tiles = &t->fg[startTx + row];
                for (j = -WIDE_COLS, tx = startTx - WIDE_COLS;
                     j < N_HORIZ_TILES + WIDE_COLS; j++, x0 += TILE_SIZE, tx++) {
                    if (tx < 0) {
                        continue;
                    }
                    if (tx >= r->roomTileWidth) {
                        break;
                    }
#ifdef PLATFORM_PSYZ
                    if (WIDE_COLS) {
                        // the skip above does not move the pointer
                        r->tiles = &t->fg[tx + row];
                    }
#endif

                    tile = *r->tiles++;
#ifdef PLATFORM_PSYZ
                    if (patched &&
                        (patch = Apron_Tile(0, tx, ty)) != 0xFFFF) {
                        if (patch & APRON_FLIP) {
                            continue; // ApronPass draws it
                        }
                        tile = patch;
                    }
#endif
                    if (tile == 0) {
                        continue;
                    }
#ifdef PLATFORM_PSYZ
                    if (fgpasses == 2 &&
                        (tile >= 0x59B && tile <= 0x5AF) != fgpass) {
                        continue;
                    }
#endif
                    u = r->gfx[tile] << 0x4;
                    v = r->gfx[tile] & 0xF0;
                    page = r->page[tile];
                    clut = g_ClutIds[r->clut[tile]];
                    if (r->clutAlt) {
                        clut = g_ClutIds[0x100 + r->clut[tile]];
                    }
                    if (g_GpuUsage.sp16 >= MAXSPRT16) {
                        continue;
                    }
                    sp16->clut = clut;
                    sp16->x0 = x0;
                    sp16->y0 = y0;
                    sp16->u0 = u;
                    sp16->v0 = v;
                    setSemiTrans(sp16, r->isSemiTrans);
                    setShadeTex(sp16, true);
                    *r->sp16 = *sp16;
                    addPrim(r->order + page + r->ot, r->sp16);
                    r->sp16++;
                    g_GpuUsage.sp16++;
                }
            }
#ifdef PLATFORM_PSYZ
            if (!fgpass) {
                ApronPass(r, sp16, 0, t->fg, startTx, startTy, subX, subY,
                          false);
            }
#endif

            for (i = 0; i < 24; i++) {
                if (g_GpuUsage.drawModes >= MAX_DRAW_MODES) {
                    break;
                }
                tpage = i + 8 + r->tpage;
                if (r->flags & LAYER_TPAGE_ALT) {
                    tpage += 0x80;
                }
                SetDrawMode(r->dr, 0, 0, tpage, &r->rect);
                AddPrim(&r->ot[i + r->order], r->dr);
                r->dr++;
                g_GpuUsage.drawModes++;
            }
#ifdef PLATFORM_PSYZ
            }
            CorridorPass(r, sp16);
            // after the tiles: the last added to a slot draws first
            if (s_Fog) {
                RoomFog_AddStrips(&r->ot[0x60]);
            }
#endif
        }
    }

    for (l = 0, bg = g_BgLayers; l < MAX_BG_LAYER_COUNT; l++, bg++) {
        if (bg->hideTimer > 0) {
            bg->hideTimer--;
            continue;
        }
        r->flags = bg->flags;
        if ((r->flags & LAYER_SHOW) == 0) {
            continue;
        }
#ifdef PLATFORM_PSYZ
        if (g_PcLayerHide & PC_HIDE_BG(l)) { // the Server layer inspector
            continue;
        }
#endif
        r->clutAlt = r->flags & LAYER_CLUT_ALT;
        r->page = bg->tileDef->gfxPage;
        r->gfx = bg->tileDef->gfxIndex;
        r->clut = bg->tileDef->clut;
        r->order = bg->order;
        r->roomTileWidth = bg->w * 16;
        r->roomTileHeight = bg->h * 16;
        subX = bg->scrollX.i.hi & 0xF;
        startTx = bg->scrollX.i.hi >> 4;
        subY = bg->scrollY.i.hi & 0xF;
        startTy = bg->scrollY.i.hi >> 4;
        if (r->flags & LAYER_WRAP_BG) {
            startTx &= TILE_SIZE - 1;
            startTy &= TILE_SIZE - 1;
        }
        r->tpage = 0;
        r->isSemiTrans = false;
        if (r->flags & LAYER_SEMI_TRANS) {
            r->isSemiTrans = true;
            r->tpage = r->flags & LAYER_TPAGE_ID;
        }
#ifdef PLATFORM_PSYZ
        bool repeatEdges = RepeatBackdropEdges(bg);

        if (!throne && StretchBackdrop(r, bg)) {
            goto draw_modes;
        }
        patched = !throne && l == 0 && !(r->flags & LAYER_WRAP_BG) &&
                  Apron_Has(1);
#endif
        y0 = r->y - subY - WIDE_ROWS * TILE_SIZE;
        for (i = -WIDE_ROWS; i < N_VERTI_TILES + WIDE_ROWS;
             i++, y0 += TILE_SIZE) {
            x0 = r->x - subX - WIDE_COLS * TILE_SIZE;
            ty = startTy + i;
            if (r->flags & LAYER_WRAP_BG) {
                ty &= TILE_SIZE - 1;
            }
            if (ty < 0) {
                continue;
            }
            if (ty >= r->roomTileHeight) {
                break;
            }
#ifdef PLATFORM_PSYZ
            row = BackdropRow(ty, repeatEdges) * r->roomTileWidth;
#else
            row = ty * r->roomTileWidth;
#endif
            r->tiles = &bg->layout[startTx + row];
            for (j = -WIDE_COLS, tx = startTx - WIDE_COLS;
                 j < N_HORIZ_TILES + WIDE_COLS; j++, x0 += TILE_SIZE, tx++) {
                if (r->flags & LAYER_WRAP_BG) {
                    tx &= 0xF;
                    r->tiles = &bg->layout[tx + row];
                }
                if (tx < 0) {
                    continue;
                }
                if (tx >= r->roomTileWidth) {
                    break;
                }
#ifdef PLATFORM_PSYZ
                if (WIDE_COLS) {
                    r->tiles = &bg->layout[tx + row];
                }
#endif

                tile = *r->tiles++;
#ifdef PLATFORM_PSYZ
                if (patched && (patch = Apron_Tile(1, tx, ty)) != 0xFFFF) {
                    if (patch & APRON_FLIP) {
                        continue; // ApronPass draws it
                    }
                    tile = patch;
                }
#endif
                if (tile == 0) {
                    continue;
                }
                u = r->gfx[tile] << 0x4;
                v = r->gfx[tile] & 0xF0;
                page = r->page[tile];
                clut = g_ClutIds[r->clut[tile]];
                if (r->clutAlt) {
                    clut = g_ClutIds[0x100 + r->clut[tile]];
                }
                if (g_GpuUsage.sp16 >= MAXSPRT16) {
                    continue;
                }
                sp16->clut = clut;
                sp16->x0 = x0;
                sp16->y0 = y0;
                sp16->u0 = u;
                sp16->v0 = v;
                setSemiTrans(sp16, r->isSemiTrans);
                setShadeTex(sp16, true);
                *r->sp16 = *sp16;
                addPrim(r->order + page + r->ot, r->sp16);
                r->sp16++;
                g_GpuUsage.sp16++;
            }
        }
#ifdef PLATFORM_PSYZ
        if (!(r->flags & LAYER_WRAP_BG)) {
            ApronPass(r, sp16, l + 1, bg->layout, startTx, startTy, subX, subY,
                      repeatEdges);
        }
    draw_modes:
#endif
        for (i = 0; i < 24; i++) {
            if (g_GpuUsage.drawModes >= MAX_DRAW_MODES) {
                break;
            }
            tpage = i + 8 + r->tpage;
            if (r->flags & LAYER_TPAGE_ALT) {
                tpage += 0x80;
            }
            SetDrawMode(r->dr, 0, 0, tpage, &r->rect);
            AddPrim(&r->ot[i + r->order], r->dr);
            r->dr++;
            g_GpuUsage.drawModes++;
        }
    }
#ifdef PLATFORM_PSYZ
    WideVignette(r);
#endif
}

static void SetRoomForegroundLayer(LayerDef* layerDef) {
    D_8003C708.flags = 0;
    g_canRevealMap = true; // Default to allowing revealing map
    g_Tilemap.tileDef = layerDef->tileDef;
    g_Tilemap.flags = 0;
    if (g_Tilemap.tileDef == 0) {
        return;
    }

    g_Tilemap.fg = layerDef->layout;
    g_Tilemap.order = layerDef->zPriority;
    if (layerDef->rect.params & LAYOUT_RECT_PARAMS_UNKNOWN_40) {
        g_Tilemap.order = 0x60;
        D_8003C708.flags = layerDef->rect.params;
        D_8003C708.unk2 = 0;
        D_8003C708.unk4 = 0;
        D_8003C708.zPriority = layerDef->zPriority;
    }
    if (layerDef->rect.params & LAYOUT_RECT_PARAMS_UNKNOWN_20) {
        g_Tilemap.order = 0x60;
        D_8003C708.flags = layerDef->rect.params;
    }
    // If this flag is set, disable revealing on map.
    // Used for hidden rooms including the "running through trees" at start,
    // and for the Nightmare stage.
    if (layerDef->rect.params & LAYOUT_RECT_PARAMS_HIDEONMAP) {
        g_Tilemap.order = 0x60;
        g_canRevealMap = 0;
    };
    g_Tilemap.flags = layerDef->flags;
    g_Tilemap.left = layerDef->rect.left;
    g_Tilemap.top = layerDef->rect.top;
    g_Tilemap.right = layerDef->rect.right;
    g_Tilemap.bottom = layerDef->rect.bottom;
    g_Tilemap.hSize = g_Tilemap.right - g_Tilemap.left + 1;
    g_Tilemap.vSize = g_Tilemap.bottom - g_Tilemap.top + 1;
    g_Tilemap.y = 0;
    g_Tilemap.x = 0;
    g_Tilemap.width = g_Tilemap.hSize << 8;
    g_Tilemap.height = g_Tilemap.vSize << 8;
    g_Tilemap.hideTimer = 1;
}

static void SetRoomBackgroundLayer(s32 index, LayerDef* layerDef) {
    g_BgLayers[index].flags = 0;
    g_BgLayers[index].tileDef = layerDef->tileDef;
    g_BgLayers[index].layout = layerDef->layout;
#ifdef PLATFORM_PSYZ
    g_BgLayers[index].backdropShiftY = 0;
#endif
    if (g_BgLayers[index].tileDef != 0) {
        g_BgLayers[index].order = layerDef->zPriority;
        g_BgLayers[index].flags = layerDef->flags;
        g_BgLayers[index].w = layerDef->rect.right - layerDef->rect.left + 1;
        g_BgLayers[index].h = layerDef->rect.bottom - layerDef->rect.top + 1;
        g_BgLayers[index].scrollKind = layerDef->rect.params;
        g_BgLayers[index].hideTimer = 1;
#ifdef PLATFORM_PSYZ
        if (g_BgLayers[index].w == 1 && g_BgLayers[index].h == 1 &&
            g_BgLayers[index].scrollKind == 0 && layerDef->layout != NULL &&
            !(layerDef->flags & LAYER_WRAP_BG)) {
            s32 first = TILE_SIZE;
            s32 end = 0;
            s32 tile;

            for (tile = 0; tile < TILE_SIZE * TILE_SIZE; tile++) {
                if (layerDef->layout[tile]) {
                    first = MIN(first, tile / TILE_SIZE);
                    end = (tile / TILE_SIZE + 1) * TILE_SIZE;
                }
            }

            // Keep the old position if moving the art can expose more of
            // the bottom band (frame rows 226..239).
            if (end && (end - 4 <= 226 ||
                        end - first * TILE_SIZE >= DISP_STAGE_H)) {
                g_BgLayers[index].backdropShiftY = first * TILE_SIZE;
            }
        }
#endif
    }
}

void LoadRoomLayer(s32 layerIndex) {
    s32 i;

#ifdef PLATFORM_PSYZ
    // a stitched room has merged layers and no apron patch (src/pc)
    const RoomDef* def = RoomStitch_TileLayer(layerIndex);
    SetRoomForegroundLayer(def->fg);
    SetRoomBackgroundLayer(0, def->bg);
#else
    SetRoomForegroundLayer(g_api.o.tileLayers[layerIndex].fg);
    SetRoomBackgroundLayer(0, g_api.o.tileLayers[layerIndex].bg);
#endif

    for (i = 1; i < MAX_BG_LAYER_COUNT; i++) {
        g_BgLayers[i].flags = 0;
    }
#ifdef PLATFORM_PSYZ
    Apron_OnRoomLayer(def == &g_api.o.tileLayers[layerIndex] ? layerIndex
                                                             : -1);
#endif
}
