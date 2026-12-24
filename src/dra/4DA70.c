// SPDX-License-Identifier: AGPL-3.0-or-later
//! PSPO=4,p
#include "dra.h"
#include "dra_bss.h"
#include <scratchpad.h>
#ifdef PLATFORM_PSYZ
#include "../pc/full_map.h"
#include "../pc/save_room_look.h"
#endif

static void DestroyPrimitive(Primitive* prim) {
    s32 i;
    s32 n;
    u32* primData = (u32*)prim;

    for (n = sizeof(Primitive) / sizeof(*primData), i = 0; i < n; i++) {
        *primData++ = 0;
    }
}

void DestroyAllPrimitives(void) {
    s32 i;
    Primitive* prim;

    for (i = 0, prim = g_PrimBuf; i < MAX_PRIM_COUNT; i++) {
        DestroyPrimitive(prim);
        prim->type = PRIM_NONE;
        prim++;
    }
}

s32 func_800EDAE4(void) {
    s32 i;
    DR_ENV* ptr = &D_800974AC[0];

    for (i = 0; i < 16; i++, ptr++) {
        ptr->tag = 0;
    }
#if TARGET == TARGET_PSP
    return 0;
#endif
}

DR_ENV* func_800EDB08(Primitive* prim) {
    s32 i;
    DR_ENV* dr = &D_800974AC[0];

    for (i = 0; i < LEN(D_800974AC); i++, dr++) {
        if (dr->tag == 0) {
#if TARGET == TARGET_PSP
            SetDrawEnv(dr, 0);
#endif
            dr->tag = 1;
            setcode(prim, 7);
            *(DR_ENV**)&prim->r1 = dr;
            return dr;
        }
    }

    return NULL;
}

s32 D_800A2438 = 0;

// This function casts its return value as an s16, but at least one caller
// (EntityGravityBootBeam) needs to receive a returned s32 so we use that here.
s32 func_800EDB58(u8 primType, s32 count) {
    s32 primStartIdx;
    s32 i;
    s32 var_v1;
    Primitive* prim;

    var_v1 = count;
    primStartIdx = 0;
    for (i = 0, prim = g_PrimBuf; i < MAX_PRIM_ALLOC_COUNT; prim++, i++) {
        if (prim->type != PRIM_NONE) {
            primStartIdx = i + 1;
            var_v1 = count;
        } else if (--var_v1 == 0) {
            break;
        }
    }
    if (var_v1 != 0) {
        return -1;
    }

    for (i = 0, prim = &g_PrimBuf[primStartIdx]; i < count; i++, prim++) {
        DestroyPrimitive(prim);
        prim->type = primType;
        prim->next = &g_PrimBuf[primStartIdx] + i + 1;
    }
    prim[-1].type &= 0xEF;
    prim[-1].next = NULL;
    // Casted return value as mentioned above
    return (s16)primStartIdx;
}

s16 AllocPrimitives(u8 primType, s32 count) {
    s32 i;
    Primitive* prim;
    s16 index;

    for (i = 0, prim = &g_PrimBuf[0]; i < MAX_PRIM_ALLOC_COUNT; i++, prim++) {
        if (prim->type == PRIM_NONE) {
            DestroyPrimitive(prim);
            if (count == 1) {
                prim->type = primType;
                prim->next = NULL;
                if (D_800A2438 < i) {
                    D_800A2438 = i;
                }
            } else {
                prim->type = primType;
                index = AllocPrimitives(primType, count - 1);
                if (index == -1) {
                    prim->type = PRIM_NONE;
                    return -1;
                }
                prim->next = &g_PrimBuf[index];
            }
            return i;
        }
    }
    return -1;
}

s16 AllocPrimitivesReverse(u8 type, s32 count) {
    s32 i;
    Primitive* prim;
    s16 index;

#ifdef PLATFORM_PSYZ
    for (i = LEN(g_PrimBuf) - 1; i >= 0; i--) {
        prim = &g_PrimBuf[i];
#else
    for (prim = &g_PrimBuf[LEN(g_PrimBuf) - 1], i = LEN(g_PrimBuf) - 1; i >= 0;
         i--, prim--) {
#endif
        if (prim->type == PRIM_NONE) {
            DestroyPrimitive(prim);
            if (count == 1) {
                prim->type = type;
                prim->next = NULL;
            } else {
                prim->type = type;
                index = AllocPrimitivesReverse(type, count - 1);
#ifdef PLATFORM_PSYZ
                if (index < 0) {
                    prim->type = PRIM_NONE;
                    return -1;
                }
#endif
                prim->next = &g_PrimBuf[index];
            }
            return i;
        }
    }
#if defined(PLATFORM_PSYZ)
    return -1;
#elif TARGET == TARGET_PSP
    return 0;
#endif
}

void FreePrimitives(s32 primitiveIndex) {
    Primitive* prim;

    for (prim = &g_PrimBuf[primitiveIndex]; prim != NULL; prim = prim->next) {
        if (prim->type == PRIM_ENV) {
            **(DR_ENV***)&prim->r1 = NULL;
            prim->type = PRIM_NONE;
        } else {
            prim->type = PRIM_NONE;
        }
    }
}

typedef union {
    TILE tile;
    LINE_G2 g2;
    POLY_G4 g4;
    POLY_GT4 gt4;
    POLY_GT3 gt3;
    SPRT sprt;
} PrimBuf;

typedef struct {
    OT_TYPE* ot;
    POLY_GT4* gt4;
    POLY_G4* g4;
    POLY_GT3* gt3;
    LINE_G2* g2;
    TILE* tile;
    DR_MODE* dr;
    SPRT* sprt;
    DR_ENV* env;
} PrimitivesRenderer;

#ifdef PLATFORM_PSYZ
// Wide view: the player HUD (gauges, hearts, the boss gauge of the
// prologue) moves from the 4:3 frame to the edges of the wide view. Only
// the drawn copy moves; the game keeps its own coordinates.
static u32 g_WideHudMark[MAX_PRIM_COUNT];
static u32 g_WideHudFrame;

static void Wide_MarkHud(void) {
    s32 idx[2];
    s32 i, n;
    Primitive* p;

    g_WideHudFrame++;
    if (!WIDE_X && !WIDE_Y) {
        return;
    }
    Hud_GetPrims(&idx[0], &idx[1]);
    for (i = 0; i < 2; i++) {
        if (idx[i] < 0 || idx[i] >= MAX_PRIM_COUNT) {
            continue;
        }
        for (p = &g_PrimBuf[idx[i]], n = 0; p && n < 64; p = p->next, n++) {
            g_WideHudMark[p - g_PrimBuf] = g_WideHudFrame;
        }
    }
}

// Left HUD parts move left by the X margin, right parts move right. All
// parts move up by the Y margin and down by g_WideHoldY (the stage is
// drawn that many rows higher, Wide_BandClip). The HUD prims are
// DRAW_ABSPOS at priority 0x1EE..0x1F0, so a stale index does not move
// other prims.
static bool Wide_HudShift(s32 i, Primitive* prim, s32* dx) {
    if (g_WideHudMark[i] != g_WideHudFrame ||
        !(prim->drawMode & DRAW_ABSPOS) || prim->priority < 0x1EE ||
        prim->priority > 0x1F0) {
        return false;
    }
    *dx = prim->x0 < 128 ? -WIDE_X : WIDE_X;
    return true;
}

static void Wide_MoveHud(s32 i, Primitive* prim, POLY_GT4* p) {
    s32 dx;

    if (!Wide_HudShift(i, prim, &dx)) {
        return;
    }
    p->x0 += dx;
    p->x1 += dx;
    p->x2 += dx;
    p->x3 += dx;
    p->y0 += g_WideHoldY - WIDE_Y;
    p->y1 += g_WideHoldY - WIDE_Y;
    p->y2 += g_WideHoldY - WIDE_Y;
    p->y3 += g_WideHoldY - WIDE_Y;
}

// The save room look (save_room_look.h): the prims of the hero group (the
// entities below STAGE_ENTITY_START) move with its sprites
static u32 g_SaveMark[MAX_PRIM_COUNT];
static u32 g_SaveFrame;

static void SaveLook_MarkHero(void) {
    s32 i, n;
    Primitive* p;

    g_SaveFrame++;
    for (i = 0; i < STAGE_ENTITY_START; i++) {
        Entity* e = &g_Entities[i];
        if (!(e->flags & FLAG_HAS_PRIMS) || e->primIndex < 0 ||
            e->primIndex >= MAX_PRIM_COUNT) {
            continue;
        }
        for (p = &g_PrimBuf[e->primIndex], n = 0; p && n < MAX_PRIM_COUNT;
             p = p->next, n++) {
            g_SaveMark[p - g_PrimBuf] = g_SaveFrame;
        }
    }
}

void Wide_StageFade(POLY_G4* quad, const Primitive* prim);

// the flat quads of the hearts arc (PRIM_G4)
static void Wide_MoveHudG4(s32 i, Primitive* prim, POLY_G4* p) {
    s32 dx;

    if (!Wide_HudShift(i, prim, &dx)) {
        return;
    }
    p->x0 += dx;
    p->x1 += dx;
    p->x2 += dx;
    p->x3 += dx;
    p->y0 += g_WideHoldY - WIDE_Y;
    p->y1 += g_WideHoldY - WIDE_Y;
    p->y2 += g_WideHoldY - WIDE_Y;
    p->y3 += g_WideHoldY - WIDE_Y;
}
#endif

void RenderPrimitives(void) {
#if TARGET == TARGET_PSP
#define RECT_LOC 0x12C
#else
#define RECT_LOC 0x128
#endif

#ifdef PLATFORM_PSYZ
    RECT _rect;
    RECT* rect = &_rect;
    PrimitivesRenderer _r;
    PrimitivesRenderer* r = &_r;
    PrimBuf _primbuf;
    PrimBuf* primbuf = &_primbuf;
#else
    RECT* rect = (RECT*)SP(RECT_LOC);
    PrimitivesRenderer* r = (PrimitivesRenderer*)SP(0x000);
    PrimBuf* primbuf = (PrimBuf*)SP(sizeof(PrimitivesRenderer));
#endif

    s32 i;
    Primitive* prim;
    u8 primType;
    s32 useShadeTex;
    s32 dtd;
    s32 unkBool;

    DRAWENV drawEnv;
    s16 drawOfs;
    DR_ENV* env;

    r->ot = &g_CurrentBuffer->ot[0];
    r->gt4 = &g_CurrentBuffer->polyGT4[g_GpuUsage.gt4];
    r->g4 = &g_CurrentBuffer->polyG4[g_GpuUsage.g4];
    r->gt3 = &g_CurrentBuffer->polyGT3[g_GpuUsage.gt3];
    r->g2 = &g_CurrentBuffer->lineG2[g_GpuUsage.line];
    r->tile = &g_CurrentBuffer->tiles[g_GpuUsage.tile];
    r->dr = &g_CurrentBuffer->drawModes[g_GpuUsage.drawModes];
    r->sprt = &g_CurrentBuffer->sprite[g_GpuUsage.sp];
    r->env = &g_CurrentBuffer->env[g_GpuUsage.env];
    rect->x = 0;
    rect->y = 0;
    rect->w = 255;
    rect->h = 255;
    if (D_8003C0EC[3]) {
        if (g_GpuUsage.tile < MAX_TILE_COUNT) {
            setSemiTrans(r->tile, false);
            r->tile->r0 = D_8003C0EC[0];
            r->tile->g0 = D_8003C0EC[1];
            r->tile->b0 = D_8003C0EC[2];
            r->tile->x0 = 0;
            r->tile->y0 = 0;
            r->tile->w = DISP_STAGE_W;
            r->tile->h = DISP_STAGE_H;
#ifdef PLATFORM_PSYZ
            Wide_Tile(r->tile);
#endif
            addPrim(&r->ot[0], r->tile);
            g_GpuUsage.tile++;
            D_8003C0EC[3]--;
        }
    } else {
        unkBool = 0;
#ifdef PLATFORM_PSYZ
        Wide_MarkHud();
        s32 photoHud = Wide_PhotoHudFade();
        bool saveLook = SaveLook_On();
        int saveDx, saveDy;
        SaveLook_Shift(&saveDx, &saveDy);
        if (saveLook) {
            SaveLook_MarkHero();
        }
        s32 camX = g_cameraOffsetX, camY = g_cameraOffsetY;
        for (i = 0; i < MAX_PRIM_COUNT; i++) {
            prim = &g_PrimBuf[i];
            // set on every prim, restored after the loop; ABSPOS and MENU
            // prims do not read it. 0x190..0x1B0 is drawn off screen
            bool moved = saveLook && g_SaveMark[i] == g_SaveFrame &&
                         (prim->priority < 0x190 || prim->priority > 0x1B0);
            g_cameraOffsetX = camX + (moved ? saveDx : 0);
            g_cameraOffsetY = camY + (moved ? saveDy : 0);
#else
        for (i = 0, prim = &g_PrimBuf[0]; i < MAX_PRIM_COUNT; prim++, i++) {
#endif
            primType = prim->type;
            if (!primType) {
                continue;
            }
            if (prim->drawMode & DRAW_HIDE) {
                continue;
            }
#ifdef PLATFORM_PSYZ
            Primitive hudCopy;
            s32 hudDx;
            if (photoHud < 0x80 && Wide_HudShift(i, prim, &hudDx)) {
                if (!photoHud) {
                    continue;
                }
                hudCopy = *prim;
                s32 tinted = prim->drawMode & DRAW_COLORS;
                for (s32 vertex = 0; vertex < 4; vertex++) {
                    u8* rgb = (u8*)&hudCopy + offsetof(Primitive, r0) +
                              vertex * 12;
                    for (s32 channel = 0; channel < 3; channel++) {
                        rgb[channel] = (tinted ? rgb[channel] : 0x80) *
                                       photoHud / 0x80;
                    }
                }
                hudCopy.drawMode &= ~DRAW_UNK_40;
                hudCopy.drawMode |= DRAW_COLORS | DRAW_TRANSP |
                                    DRAW_TPAGE | DRAW_TPAGE2;
                prim = &hudCopy;
            }
#endif
            if (prim->drawMode & DRAW_COLORS) {
                useShadeTex = false;
            } else {
                useShadeTex = true;
            }
            if (D_800973EC != 0 && !(prim->drawMode & DRAW_MENU)) {
                continue;
            }
#ifdef PLATFORM_PSYZ
            bool fullMapTexture = FullMap_IsTexture(prim);
            if (!fullMapTexture)
#endif
            {
                if (prim->x0 < -512 - WIDE_X || prim->x0 > 512 + WIDE_X) {
                    continue;
                }
                if (prim->y0 < -512 - WIDE_Y || prim->y0 > 512 + WIDE_Y) {
                    continue;
                }
            }
            if (prim->drawMode & DRAW_DITHERING) {
                dtd = true;
                if (!unkBool) {
                    SetDrawMode(r->dr, 0, 0, 0, rect);
#if TARGET == TARGET_PSP
                    if (prim->priority < 0 || prim->priority >= 0x200) {
                        prim->priority = 0x1FF;
                    }
#endif
                    addPrim(&r->ot[prim->priority], r->dr);
                    r->dr++;
                    g_GpuUsage.drawModes++;
                }
            } else {
                dtd = false;
            }
            switch (primType) {
            case PRIM_TILE:
            case PRIM_TILE_ALT:
                setTile(&primbuf->tile);
                if (g_GpuUsage.tile < MAX_TILE_COUNT) {
                    setSemiTrans(&primbuf->tile, prim->drawMode & DRAW_TRANSP);
                    primbuf->tile.r0 = prim->r0;
                    primbuf->tile.g0 = prim->g0;
                    primbuf->tile.b0 = prim->b0;
                    if (prim->drawMode & (DRAW_ABSPOS | DRAW_MENU)) {
                        primbuf->tile.x0 = prim->x0;
                        primbuf->tile.y0 = prim->y0;
                    } else {
                        primbuf->tile.x0 = prim->x0 + g_cameraOffsetX;
                        primbuf->tile.y0 = prim->y0 + g_cameraOffsetY;
                    }
                    primbuf->tile.w = prim->u0;
                    primbuf->tile.h = prim->v0;
#ifdef PLATFORM_PSYZ
                    Wide_Tile(&primbuf->tile);
#endif
                    *r->tile = primbuf->tile;
#if TARGET == TARGET_PSP
                    if (prim->priority < 0 || prim->priority >= 0x200) {
                        prim->priority = 0x1FF;
                    }
#endif
                    addPrim(&r->ot[prim->priority], r->tile);
                    r->tile++;
                    g_GpuUsage.tile++;
                    if (!(primType & 0x10) &&
                        g_GpuUsage.drawModes < MAX_DRAW_MODES) {
                        SetDrawMode(
                            r->dr, 0, dtd,
                            prim->drawMode & (DRAW_UNK_40 | DRAW_TPAGE2), rect);
#if TARGET == TARGET_PSP
                        if (prim->priority < 0 || prim->priority >= 0x200) {
                            prim->priority = 0x1FF;
                        }
#endif
                        addPrim(&r->ot[prim->priority], r->dr);
                        r->dr++;
                        g_GpuUsage.drawModes++;
                    }
                }
                break;
            case 2:
            case 18:
                setLineG2(&primbuf->g2);
                if (g_GpuUsage.line < MAX_LINE_G2_COUNT) {
                    setSemiTrans(&primbuf->g2, prim->drawMode & DRAW_TRANSP);
                    setShadeTex(&primbuf->g2, useShadeTex);
                    primbuf->g2.r0 = prim->r0;
                    primbuf->g2.g0 = prim->g0;
                    primbuf->g2.b0 = prim->b0;
                    primbuf->g2.r1 = prim->r1;
                    primbuf->g2.g1 = prim->g1;
                    primbuf->g2.b1 = prim->b1;
                    if (prim->drawMode & (DRAW_ABSPOS | DRAW_MENU)) {
                        primbuf->g2.x0 = prim->x0;
                        primbuf->g2.y0 = prim->y0;
                        primbuf->g2.x1 = prim->x1;
                        primbuf->g2.y1 = prim->y1;
                    } else {
                        primbuf->g2.x0 = prim->x0 + g_cameraOffsetX;
                        primbuf->g2.y0 = prim->y0 + g_cameraOffsetY;
                        primbuf->g2.x1 = prim->x1 + g_cameraOffsetX;
                        primbuf->g2.y1 = prim->y1 + g_cameraOffsetY;
                    }
                    *r->g2 = primbuf->g2;
#if TARGET == TARGET_PSP
                    if (prim->priority < 0 || prim->priority >= 0x200) {
                        prim->priority = 0x1FF;
                    }
#endif
                    addPrim(&r->ot[prim->priority], r->g2);
                    r->g2++;
                    g_GpuUsage.line++;
                    if ((primType & 0x10) == 0 &&
                        g_GpuUsage.drawModes < MAX_DRAW_MODES) {
                        SetDrawMode(
                            r->dr, 0, dtd,
                            prim->drawMode & (DRAW_UNK_40 | DRAW_TPAGE2), rect);
#if TARGET == TARGET_PSP
                        if (prim->priority < 0 || prim->priority >= 0x200) {
                            prim->priority = 0x1FF;
                        }
#endif
                        addPrim(&r->ot[prim->priority], r->dr);
                        r->dr++;
                        g_GpuUsage.drawModes++;
                    }
                }
                break;
            case PRIM_G4:
            case 19:
                setPolyG4(&primbuf->g4);
                if (g_GpuUsage.g4 < MAX_POLY_G4_COUNT) {
                    setSemiTrans(&primbuf->g4, prim->drawMode & DRAW_TRANSP);
                    setShadeTex(&primbuf->g4, useShadeTex);
                    primbuf->g4.r0 = prim->r0;
                    primbuf->g4.g0 = prim->g0;
                    primbuf->g4.b0 = prim->b0;
                    primbuf->g4.r1 = prim->r1;
                    primbuf->g4.g1 = prim->g1;
                    primbuf->g4.b1 = prim->b1;
                    primbuf->g4.r2 = prim->r2;
                    primbuf->g4.g2 = prim->g2;
                    primbuf->g4.b2 = prim->b2;
                    primbuf->g4.r3 = prim->r3;
                    primbuf->g4.g3 = prim->g3;
                    primbuf->g4.b3 = prim->b3;
                    if (prim->drawMode & (DRAW_ABSPOS | DRAW_MENU)) {
                        primbuf->g4.x0 = prim->x0;
                        primbuf->g4.y0 = prim->y0;
                        primbuf->g4.x1 = prim->x1;
                        primbuf->g4.y1 = prim->y1;
                        primbuf->g4.x2 = prim->x2;
                        primbuf->g4.y2 = prim->y2;
                        primbuf->g4.x3 = prim->x3;
                        primbuf->g4.y3 = prim->y3;
                    } else {
                        primbuf->g4.x0 = prim->x0 + g_cameraOffsetX;
                        primbuf->g4.y0 = prim->y0 + g_cameraOffsetY;
                        primbuf->g4.x1 = prim->x1 + g_cameraOffsetX;
                        primbuf->g4.y1 = prim->y1 + g_cameraOffsetY;
                        primbuf->g4.x2 = prim->x2 + g_cameraOffsetX;
                        primbuf->g4.y2 = prim->y2 + g_cameraOffsetY;
                        primbuf->g4.x3 = prim->x3 + g_cameraOffsetX;
                        primbuf->g4.y3 = prim->y3 + g_cameraOffsetY;
                    }
#ifdef PLATFORM_PSYZ
                    Wide_MoveHudG4(i, prim, &primbuf->g4);
                    Wide_StageFade(&primbuf->g4, prim);
#endif
                    *r->g4 = primbuf->g4;
#if TARGET == TARGET_PSP
                    if (prim->priority < 0 || prim->priority >= 0x200) {
                        prim->priority = 0x1FF;
                    }
#endif
                    addPrim(&r->ot[prim->priority], r->g4);
                    r->g4++;
                    g_GpuUsage.g4++;
                    if ((primType & 0x10) == 0 &&
                        g_GpuUsage.drawModes < MAX_DRAW_MODES) {
                        SetDrawMode(
                            r->dr, 0, dtd,
                            prim->drawMode & (DRAW_UNK_40 | DRAW_TPAGE2), rect);
#if TARGET == TARGET_PSP
                        if (prim->priority < 0 || prim->priority >= 0x200) {
                            prim->priority = 0x1FF;
                        }
#endif
                        addPrim(&r->ot[prim->priority], r->dr);
                        r->dr++;
                        g_GpuUsage.drawModes++;
                    }
                }
                break;
            case PRIM_GT4:
                setPolyGT4(&primbuf->gt4);
                if (g_GpuUsage.gt4 < MAX_POLY_GT4_COUNT) {
                    setSemiTrans(&primbuf->gt4, prim->drawMode & DRAW_TRANSP);
                    setShadeTex(&primbuf->gt4, useShadeTex);
                    primbuf->gt4.r0 = prim->r0;
                    primbuf->gt4.g0 = prim->g0;
                    primbuf->gt4.b0 = prim->b0;
                    primbuf->gt4.r1 = prim->r1;
                    primbuf->gt4.g1 = prim->g1;
                    primbuf->gt4.b1 = prim->b1;
                    primbuf->gt4.r2 = prim->r2;
                    primbuf->gt4.g2 = prim->g2;
                    primbuf->gt4.b2 = prim->b2;
                    primbuf->gt4.r3 = prim->r3;
                    primbuf->gt4.g3 = prim->g3;
                    primbuf->gt4.b3 = prim->b3;
                    if (prim->drawMode & (DRAW_ABSPOS | DRAW_MENU)) {
                        primbuf->gt4.x0 = prim->x0;
                        primbuf->gt4.y0 = prim->y0;
                        primbuf->gt4.x1 = prim->x1;
                        primbuf->gt4.y1 = prim->y1;
                        primbuf->gt4.x2 = prim->x2;
                        primbuf->gt4.y2 = prim->y2;
                        primbuf->gt4.x3 = prim->x3;
                        primbuf->gt4.y3 = prim->y3;
                    } else {
                        primbuf->gt4.x0 = prim->x0 + g_cameraOffsetX;
                        primbuf->gt4.y0 = prim->y0 + g_cameraOffsetY;
                        primbuf->gt4.x1 = prim->x1 + g_cameraOffsetX;
                        primbuf->gt4.y1 = prim->y1 + g_cameraOffsetY;
                        primbuf->gt4.x2 = prim->x2 + g_cameraOffsetX;
                        primbuf->gt4.y2 = prim->y2 + g_cameraOffsetY;
                        primbuf->gt4.x3 = prim->x3 + g_cameraOffsetX;
                        primbuf->gt4.y3 = prim->y3 + g_cameraOffsetY;
                    }
                    primbuf->gt4.u0 = prim->u0;
                    primbuf->gt4.v0 = prim->v0;
                    primbuf->gt4.u1 = prim->u1;
                    primbuf->gt4.v1 = prim->v1;
                    primbuf->gt4.u2 = prim->u2;
                    primbuf->gt4.v2 = prim->v2;
                    primbuf->gt4.u3 = prim->u3;
                    primbuf->gt4.v3 = prim->v3;
                    primbuf->gt4.tpage =
                        prim->tpage +
                        (prim->drawMode & (DRAW_UNK_40 | DRAW_TPAGE2));
                    primbuf->gt4.clut = g_ClutIds[prim->clut];
#ifdef PLATFORM_PSYZ
                    Wide_MoveHud(i, prim, &primbuf->gt4);
#endif
                    *r->gt4 = primbuf->gt4;
#if TARGET == TARGET_PSP
                    if (prim->priority < 0 || prim->priority >= 0x200) {
                        prim->priority = 0x1FF;
                    }
#endif
#ifdef PLATFORM_PSYZ
                    if (fullMapTexture) {
                        FullMap_AddQuad(&r->ot[prim->priority], r->gt4,
                                        FULL_MAP_TEXTURE);
                    } else
#endif
                    {
                        addPrim(&r->ot[prim->priority], r->gt4);
                    }
                    r->gt4++;
                    g_GpuUsage.gt4++;
                    if (dtd && g_GpuUsage.drawModes < MAX_DRAW_MODES) {
                        SetDrawMode(r->dr, 0, dtd, 0, rect);
#if TARGET == TARGET_PSP
                        if (prim->priority < 0 || prim->priority >= 0x200) {
                            prim->priority = 0x1FF;
                        }
#endif
                        addPrim(&r->ot[prim->priority], r->dr);
                        r->dr++;
                        g_GpuUsage.drawModes++;
                    }
                }
                break;
            case PRIM_GT3:
                setPolyGT3(&primbuf->gt3);
                if (g_GpuUsage.gt3 < MAX_POLY_GT3_COUNT) {
                    setSemiTrans(&primbuf->gt3, prim->drawMode & DRAW_TRANSP);
                    setShadeTex(&primbuf->gt3, useShadeTex);
                    primbuf->gt3.r0 = prim->r0;
                    primbuf->gt3.g0 = prim->g0;
                    primbuf->gt3.b0 = prim->b0;
                    primbuf->gt3.r1 = prim->r1;
                    primbuf->gt3.g1 = prim->g1;
                    primbuf->gt3.b1 = prim->b1;
                    primbuf->gt3.r2 = prim->r2;
                    primbuf->gt3.g2 = prim->g2;
                    primbuf->gt3.b2 = prim->b2;
                    if (prim->drawMode & (DRAW_ABSPOS | DRAW_MENU)) {
                        primbuf->gt3.x0 = prim->x0;
                        primbuf->gt3.y0 = prim->y0;
                        primbuf->gt3.x1 = prim->x1;
                        primbuf->gt3.y1 = prim->y1;
                        primbuf->gt3.x2 = prim->x2;
                        primbuf->gt3.y2 = prim->y2;
                    } else {
                        primbuf->gt3.x0 = prim->x0 + g_cameraOffsetX;
                        primbuf->gt3.y0 = prim->y0 + g_cameraOffsetY;
                        primbuf->gt3.x1 = prim->x1 + g_cameraOffsetX;
                        primbuf->gt3.y1 = prim->y1 + g_cameraOffsetY;
                        primbuf->gt3.x2 = prim->x2 + g_cameraOffsetX;
                        primbuf->gt3.y2 = prim->y2 + g_cameraOffsetY;
                    }
                    primbuf->gt3.u0 = prim->u0;
                    primbuf->gt3.v0 = prim->v0;
                    primbuf->gt3.u1 = prim->u1;
                    primbuf->gt3.v1 = prim->v1;
                    primbuf->gt3.u2 = prim->u2;
                    primbuf->gt3.v2 = prim->v2;
                    primbuf->gt3.tpage =
                        prim->tpage +
                        (prim->drawMode & (DRAW_UNK_40 | DRAW_TPAGE2));
                    primbuf->gt3.clut = g_ClutIds[prim->clut];

                    *r->gt3 = primbuf->gt3;
#if TARGET == TARGET_PSP
                    if (prim->priority < 0 || prim->priority >= 0x200) {
                        prim->priority = 0x1FF;
                    }
#endif
                    addPrim(&r->ot[prim->priority], r->gt3);
                    r->gt3++;
                    g_GpuUsage.gt3++;
                    if (dtd && g_GpuUsage.drawModes < MAX_DRAW_MODES) {
                        SetDrawMode(r->dr, 0, dtd, 0, rect);
#if TARGET == TARGET_PSP
                        if (prim->priority < 0 || prim->priority >= 0x200) {
                            prim->priority = 0x1FF;
                        }
#endif
                        addPrim(&r->ot[prim->priority], r->dr);
                        r->dr++;
                        g_GpuUsage.drawModes++;
                    }
                }
                break;
            case PRIM_SPRT:
            case 22:
                setSprt(&primbuf->sprt);
                if (g_GpuUsage.sp < MAX_SPRT_COUNT) {
                    setSemiTrans(&primbuf->sprt, prim->drawMode & DRAW_TRANSP);
                    setShadeTex(&primbuf->sprt, useShadeTex);
                    primbuf->sprt.r0 = prim->r0;
                    primbuf->sprt.g0 = prim->g0;
                    primbuf->sprt.b0 = prim->b0;
                    if (prim->drawMode & (DRAW_ABSPOS | DRAW_MENU)) {
                        primbuf->sprt.x0 = prim->x0;
                        primbuf->sprt.y0 = prim->y0;
                    } else {
                        primbuf->sprt.x0 = prim->x0 + g_cameraOffsetX;
                        primbuf->sprt.y0 = prim->y0 + g_cameraOffsetY;
                    }
                    primbuf->sprt.u0 = prim->u0;
                    primbuf->sprt.v0 = prim->v0;
                    primbuf->sprt.w = prim->u1;
                    primbuf->sprt.h = prim->v1;
                    primbuf->sprt.clut = g_ClutIds[prim->clut];
                    *r->sprt = primbuf->sprt;
#if TARGET == TARGET_PSP
                    if (prim->priority < 0 || prim->priority >= 0x200) {
                        prim->priority = 0x1FF;
                    }
#endif
                    addPrim(&r->ot[prim->priority], r->sprt);
                    r->sprt++;
                    g_GpuUsage.sp++;
                    if ((primType & 0x10) == 0 &&
                        g_GpuUsage.drawModes < MAX_DRAW_MODES) {
                        SetDrawMode(r->dr, 0, dtd,
                                    prim->tpage + (prim->drawMode &
                                                   (DRAW_UNK_40 | DRAW_TPAGE2)),
                                    rect);
#if TARGET == TARGET_PSP
                        if (prim->priority < 0 || prim->priority >= 0x200) {
                            prim->priority = 0x1FF;
                        }
#endif
                        addPrim(&r->ot[prim->priority], r->dr);
                        r->dr++;
                        g_GpuUsage.drawModes++;
                    }
                }
                break;
            case PRIM_ENV:
                if (g_GpuUsage.env < MAX_ENV_COUNT) {
                    env = *(DR_ENV**)&prim->r1;
                    if (prim->drawMode & DRAW_UNK_1000) {
                        drawOfs = g_CurrentBuffer->draw.ofs[0];
#if TARGET != TARGET_PSP
                        *(s16*)&env->code[2] = drawOfs;
                        *(s16*)&env->code[7] = drawOfs;
#endif
#if TARGET == TARGET_PSP
                        env->ofs[0] = drawOfs;
                        env->clip.x = drawOfs;
#endif
                    }
                    if (prim->drawMode & DRAW_UNK_800) {
                        drawEnv = g_CurrentBuffer->draw;
                        drawEnv.isbg = 0;
                        SetDrawEnv(env, &drawEnv);
                    }
                    *r->env = *env;
#if TARGET != TARGET_PSP
                    if (prim->drawMode & DRAW_UNK_1000) {
                        env = r->env;
                        *(s16*)&env->code[0] += drawOfs;
                        *(s16*)&env->code[1] += drawOfs;
                    }
#endif
#if TARGET == TARGET_PSP
                    if (prim->priority < 0 || prim->priority >= 0x200) {
                        prim->priority = 0x1FF;
                    }
#endif
                    addPrim(&r->ot[prim->priority], r->env);
                    r->env++;
                    g_GpuUsage.env++;
                }
                break;
            }
            if (primType & 0x10) {
                unkBool = true;
            } else {
                unkBool = false;
            }
        }
#ifdef PLATFORM_PSYZ
        g_cameraOffsetX = camX;
        g_cameraOffsetY = camY;
#endif
    }
#ifdef PLATFORM_PSYZ
    PortMenu_Draw(r->ot);
#endif
}
