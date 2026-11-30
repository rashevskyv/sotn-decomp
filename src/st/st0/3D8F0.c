// SPDX-License-Identifier: AGPL-3.0-or-later
#include "st0.h"
#include <scratchpad.h>

typedef struct {
    Point16 unk0;
    s16 unk4;
    s16 unk6;
    s16 unk8;
    s16 unkA;
    s16 unkC;
    s16 unkE;
    s32 unk10;
    s16 unk14;
} unkstr_801C06B0;

static SVECTOR D_80182690 = {-8, -8, 0};
static SVECTOR D_80182698 = {8, -8, 0};
static SVECTOR D_801826A0 = {-8, 8, 0};
static SVECTOR D_801826A8 = {8, 8, 0};
static SVECTOR unused = {0, 0, 0};
#ifdef PLATFORM_PSYZ
#include <psyz/gpu.h>
#include <psyz/video.h>
#include "../../pc/wide.h"
// The wide view (owner, 2026-11-29): the stage at the sides goes on and
// breaks apart with the middle. The copy at priority 0x69 takes only the
// 256 middle columns into VRAM 0x300; a GP0 packet after it keeps the whole
// stage canvas (Psyz_VideoKeepCanvas) for the VRAM rect from 0x300 + the
// left edge of the draw area, so the side tiles sample it 1:1 past the 256
// columns. The side tiles are 34x32, after the 15x15 PS1 tiles: the
// vortex needs 0x110 prims when it starts, and 17x16 side tiles took them.
// A tile takes u (8 bits) from a page of at most 0x3C0, so the right side
// stops at screen x 425 (SHATTER_SIDE_MAX columns): wider views show black
// past it. Without the kept canvas (4:3, the PS1 output) there are no side
// tiles, as on the PS1. The 16:9 ST0 throne (Wide_St0Throne) has no side
// tiles: the canvas is kept for the copy rect itself, so psyz spans the 15x15
// tiles over the whole view and they carry both side pictures (the kept
// canvas already has the side vignette).
#define SHATTER_SIDE_MAX 5
#define SHATTER_GP0 0x11 // a NOP on the PS1 GPU (VIGNETTE_GP0 is 0x10)
#define SHATTER_N (15 * 15 + 2 * 8 * s_ShatterSides)
static s32 s_ShatterSides; // 34 px tile columns at each side
static s32 s_ShatterKept, s_ShatterLeft, s_ShatterRight;
static bool s_ShatterThrone;
static unkstr_801C06B0 D_801C06B0[15 * 15 + 2 * 8 * SHATTER_SIDE_MAX];

static int ShatterGp0(const u_long* words, int n, void* user) {
    PsyzRect a = Psyz_VideoGetDrawArea();

    s_ShatterLeft = a.sx;
    s_ShatterRight = a.ex;
    s_ShatterKept = Psyz_VideoKeepCanvas(
        words[0] & 0x3FF, (words[0] >> 10) & 0x1FF,
        s_ShatterThrone ? 0x300 : 0x300 + a.sx, a.sy,
        s_ShatterThrone ? DISP_STAGE_W : a.ex - a.sx, a.ey - a.sy);
    return 1;
}

// the side tile at screen x, y (34x32, 16 rows at the bottom): the kept
// canvas, inside the draw area
static void ShatterSideTile(Primitive* prim, s32 x, s32 y) {
    s32 x0 = MAX(x, s_ShatterLeft);
    s32 x1 = MAX(MIN(x + 34, s_ShatterRight), x0 + 2);
    s32 y1 = MIN(y + 32, 240);
    s32 page = MIN((0x300 + x0) >> 6, 15);
    s32 u = 0x300 + x0 - page * 64;

    prim->tpage = 0x100 | page;
    prim->u0 = prim->u2 = u;
    prim->u1 = prim->u3 = u + x1 - x0;
    prim->v0 = prim->v1 = y;
    prim->v2 = prim->v3 = y1;
    prim->x0 = prim->x2 = x0;
    prim->x1 = prim->x3 = x1;
    prim->y0 = prim->y1 = y + g_WideHoldY;
    prim->y2 = prim->y3 = y1 + g_WideHoldY;
}
#else
static unkstr_801C06B0 D_801C06B0[15 * 15];
#endif

void EntityDematerializeStageBg(Entity* self) {
    DRAWENV drawEnv;
    RECT cliprect;
    DR_ENV* dr_env;
    s16 angle;
    s32 xVar;
    s32 yVar;
    s32 i;
    s32 j;
    s32 var_s5;
    s32 var_s7;
    s32 var_s8;
    Primitive* prim;
    unkstr_801C06B0* unkStr;
    u32 primIndex;
    Entity* entity;
    SVECTOR* sp40;
    VECTOR* vec;
    MATRIX* m;
    SVECTOR* sp34;

    switch (self->step) {
    case 0:
        InitializeEntity(g_EInit3DObject);
        g_GpuBuffers[0].draw.r0 = 0;
        g_GpuBuffers[0].draw.g0 = 0;
        g_GpuBuffers[0].draw.b0 = 0;
        g_GpuBuffers[1].draw.r0 = 0;
        g_GpuBuffers[1].draw.g0 = 0;
        g_GpuBuffers[1].draw.b0 = 0;
        // fallthrough
    case 1:
        self->step++;
        break;
    case 2:
#ifdef PLATFORM_PSYZ
        s_ShatterThrone = Wide_St0Throne();
        s_ShatterSides =
            s_ShatterThrone ? 0 : MIN((g_WideX + 33) / 34, SHATTER_SIDE_MAX);
        primIndex = g_api.func_800EDB58(PRIM_GT4, SHATTER_N);
        if (primIndex == -1 && s_ShatterSides) {
            s_ShatterSides = 0;
            primIndex = g_api.func_800EDB58(PRIM_GT4, 15 * 15);
        }
#else
        primIndex = g_api.func_800EDB58(PRIM_GT4, 15 * 15);
#endif
        if (primIndex == -1) {
            SetStep(7);
            break;
        }
        self->flags |= FLAG_HAS_PRIMS;
        self->primIndex = primIndex;

        prim = &g_PrimBuf[primIndex];
        self->ext.prim = prim;
        while (prim != NULL) {
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }
        self->step++;
        // fallthrough
    case 3:
#if TARGET == TARGET_PSP
        func_psp_0891B0DC(0x300, 0);
#else
        prim = self->ext.prim;
        drawEnv = g_CurrentBuffer->draw;
        if (drawEnv.ofs[0] == 0) {
            prim->tpage = 0x100;
        } else {
            prim->tpage = 0x104;
        }
        prim->type = PRIM_GT4;
        prim->u0 = prim->u2 = 0;
        prim->u1 = prim->u3 = 0xFF;
        prim->v0 = prim->v1 = 0;
        prim->v2 = prim->v3 = 0xEF;
        prim->x0 = prim->x2 = 0;
        prim->x1 = prim->x3 = 0xFF;
        prim->y0 = prim->y1 = 0;
        prim->y2 = prim->y3 = 0xEF;
        prim->priority = 0x69;
        prim->drawMode = DRAW_DEFAULT;
        prim = prim->next;
        dr_env = g_api.func_800EDB08((POLY_GT4*)prim);
        if (dr_env == NULL) {
            SetStep(7);
            return;
        }
        prim->type = PRIM_ENV;
        drawEnv.isbg = 1;
        drawEnv.r0 = 0;
        drawEnv.g0 = 0;
        drawEnv.b0 = 0;
        drawEnv.dtd = 0;
        cliprect.x = 0x300;
        cliprect.y = 0;
        cliprect.w = 0x100;
        cliprect.h = 0x100;
        drawEnv.clip = cliprect;
        drawEnv.ofs[0] = 0x300;
        drawEnv.ofs[1] = 0;
        SetDrawEnv(dr_env, &drawEnv);
        prim->priority = 0x68;
        prim->drawMode = DRAW_DEFAULT;
        prim = prim->next;
        dr_env = g_api.func_800EDB08((POLY_GT4*)prim);
        if (dr_env == NULL) {
            SetStep(7);
            break;
        }
        prim->type = PRIM_ENV;
        prim->priority = 0x6A;
        prim->drawMode = DRAW_UNK_800;
#ifdef PLATFORM_PSYZ
        s_ShatterKept = 0;
        if ((s_ShatterSides || s_ShatterThrone) &&
            g_GpuUsage.drawModes < MAX_DRAW_MODES) {
            static bool init;
            DR_MODE* dr = &g_CurrentBuffer->drawModes[g_GpuUsage.drawModes++];
            if (!init) {
                init = true;
                Psyz_GpuRegisterCommandHandler(SHATTER_GP0, ShatterGp0, NULL);
            }
            setlen(dr, 1);
            dr->code[0] =
                SHATTER_GP0 << 24 | (g_CurrentBuffer->disp.disp.x & 0x3FF) |
                (g_CurrentBuffer->disp.disp.y & 0x1FF) << 10;
            // the env restore of 0x6A, added later, draws before it
            addPrim(&g_CurrentBuffer->ot[0x6A], dr);
        }
#endif
#endif
        self->step++;
        break;
    case 4:
        prim = self->ext.prim;
#if TARGET != TARGET_PSP
        prim = prim->next;
        for (i = 0; i < 2; i++) {
            dr_env = PRIM_DR_ENV(prim);
            dr_env->tag = 0;
            prim->type = PRIM_GT4;
            prim = prim->next;
        }
        prim = self->ext.prim;
#endif
#ifdef PLATFORM_PSYZ
        if (!s_ShatterKept) {
            s_ShatterSides = 0; // the extra prims stay hidden
        }
        // the view held below the camera (g_WideHoldY): the tiles stand
        // where the copy shows the stage
        for (i = 0; i < 15; i++) {
            for (j = 0; j < 15; j++) {
                xVar = j * 17;
                yVar = i * 16;
                prim->tpage = 0x10C;
                prim->u0 = prim->u2 = xVar;
                prim->u1 = prim->u3 = xVar + 17;
                prim->v0 = prim->v1 = yVar;
                prim->v2 = prim->v3 = yVar + 16;
                prim->x0 = prim->x2 = xVar;
                prim->x1 = prim->x3 = xVar + 17;
                prim->y0 = prim->y1 = yVar + g_WideHoldY;
                prim->y2 = prim->y3 = yVar + 16 + g_WideHoldY;
                prim->priority = 0x6C;
                prim = prim->next;
            }
        }
        for (i = 0; i < 8; i++) {
            for (j = 0; j < 2 * s_ShatterSides; j++) {
                ShatterSideTile(
                    prim,
                    j < s_ShatterSides ? (j - s_ShatterSides) * 34
                                       : 255 + (j - s_ShatterSides) * 34,
                    i * 32);
                prim->priority = 0x6C;
                prim = prim->next;
            }
        }
        prim = self->ext.prim;
        for (i = 0; i < SHATTER_N; i++) {
            prim->r0 = 0x40;
            prim->g0 = prim->b0 = 0x30;
            LOW(prim->r1) = LOW(prim->r0);
            LOW(prim->r2) = LOW(prim->r0);
            LOW(prim->r3) = LOW(prim->r0);
            prim->drawMode = DRAW_DEFAULT;
            prim = prim->next;
        }
#else
        for (i = 0; i < 15; i++) {
            for (j = 0; j < 15; j++) {
                xVar = j * 17;
                yVar = i * 16;
#if TARGET == TARGET_PSP
                prim->tpage = ((yVar & 0x100) >> 4 | 0x100 |
                               ((xVar + 0x300) & 0x3FF) >> 6) |
                              ((yVar & 0x200) << 2);
                var_s5 = xVar % 0x40;
                prim->u0 = prim->u2 = var_s5;
                prim->u1 = prim->u3 = var_s5 + 17;
#else
                prim->tpage = 0x10C;
                prim->u0 = prim->u2 = xVar;
                prim->u1 = prim->u3 = xVar + 17;
#endif
                prim->v0 = prim->v1 = yVar;
                prim->v2 = prim->v3 = yVar + 16;
                prim->x0 = prim->x2 = xVar;
                prim->x1 = prim->x3 = xVar + 17;
                prim->y0 = prim->y1 = yVar;
                prim->y2 = prim->y3 = yVar + 16;
                prim->r0 = 0x40;
                prim->g0 = prim->b0 = 0x30;

                LOW(prim->r1) = LOW(prim->r0);
                LOW(prim->r2) = LOW(prim->r0);
                LOW(prim->r3) = LOW(prim->r0);
                prim->priority = 0x6C;
                prim->drawMode = DRAW_DEFAULT;
                prim = prim->next;
            }
        }
#endif
        self->step++;
        break;
    case 5:
        g_Tilemap.flags &= 0xFFFE;
        g_BgLayers[0].flags &= 0xFFFE;
        prim = self->ext.prim;
        unkStr = D_801C06B0;
#ifdef PLATFORM_PSYZ
        for (i = 0; i < SHATTER_N; i++, unkStr++) {
            // half the tile size (unused fields): 8 for the PS1 tiles
            unkStr->unk8 = i < 15 * 15 ? 8 : (prim->x1 - prim->x0) / 2;
            unkStr->unkC = i < 15 * 15 ? 8 : (prim->y2 - prim->y0) / 2;
            xVar = prim->x0 + unkStr->unk8;
            yVar = prim->y0 + unkStr->unkC - g_WideHoldY;
#else
        for (i = 0; i < 15 * 15; i++, unkStr++) {
            xVar = prim->x0 + 8;
            yVar = prim->y0 + 8;
#endif
            xVar -= 0x80;
            yVar -= 0x80;
            unkStr->unkA = xVar;
            unkStr->unkE = yVar;
            unkStr->unk10 = 0x80;
            angle = ratan2(yVar, xVar);
            var_s7 = (xVar * xVar) + (yVar * yVar);
            xVar = rsin(angle) * 0x24;
            yVar = rcos(angle) * 0x24;
            var_s7 = SquareRoot0(var_s7);
            var_s8 = 0xC0 - var_s7;
#ifdef PLATFORM_PSYZ
            // a side tile past 0xC0 from the centre does not spin back
            var_s8 = MAX(var_s8, 0);
#endif
            xVar = xVar * var_s8 / 0xC0;
            yVar = yVar * var_s8 / 0xC0;
            xVar >>= 0xC;
            yVar >>= 0xC;
            unkStr->unk0.x = xVar;
            unkStr->unk0.y = yVar;
            unkStr->unk14 = ((var_s7 * 3) / 2) - (Random() & 0x1F);
            if (unkStr->unk14 < 0) {
                unkStr->unk14 = 0;
            }
            unkStr->unk4 = 0;
            unkStr->unk6 = 0;
            prim = prim->next;
        }
        self->ext.GS_Props.pickupFlag = 1;
        self->step++;
        break;
    case 6:
        SetGeomScreen(0x80);
#ifdef PLATFORM_PSYZ
        SetGeomOffset(0x80, 0x80 + g_WideHoldY);
#else
        SetGeomOffset(0x80, 0x80);
#endif
        m = (MATRIX*)SP(0);
        sp40 = (SVECTOR*)SP(sizeof(MATRIX));
        vec = (VECTOR*)SP(sizeof(MATRIX) + sizeof(SVECTOR));
        sp34 = (SVECTOR*)SP(sizeof(MATRIX) + sizeof(SVECTOR) + sizeof(VECTOR));
        sp34[0] = D_80182690;
        sp34[1] = D_80182698;
        sp34[2] = D_801826A0;
        sp34[3] = D_801826A8;
        unkStr = D_801C06B0;
        prim = self->ext.prim;
#ifdef PLATFORM_PSYZ
        for (i = 0; i < SHATTER_N; i++, unkStr++) {
#else
        for (i = 0; i < 15 * 15; i++, unkStr++) {
#endif
            if ((unkStr->unk14) || (unkStr->unk10 > 0x180)) {
                prim = prim->next;
                continue;
            }
#ifdef PLATFORM_PSYZ
            if (i >= 15 * 15) { // a side tile: its own size
                sp34[0].vx = sp34[2].vx = -unkStr->unk8;
                sp34[1].vx = sp34[3].vx = unkStr->unk8;
                sp34[0].vy = sp34[1].vy = -unkStr->unkC;
                sp34[2].vy = sp34[3].vy = unkStr->unkC;
            }
#endif
            sp40->vx = unkStr->unk4;
            sp40->vy = unkStr->unk6;
            sp40->vz = 0;
            RotMatrixYXZ(sp40, m);
            gte_SetRotMatrix(m);
            vec->vx = unkStr->unkA;
            vec->vy = unkStr->unkE;
            vec->vz = unkStr->unk10;
            gte_SetTransVector(vec);
            gte_ldv3c(sp34);
            gte_rtpt();
            gte_stsxy3_gt3(prim);
            gte_ldv0(&sp34[3]);
            gte_rtps();
            gte_stsxy((long*)&prim->x3);
            prim->drawMode = DRAW_DEFAULT;
            prim = prim->next;
        }
        unkStr = D_801C06B0;
        prim = self->ext.prim;
        var_s8 = 0;
#ifdef PLATFORM_PSYZ
        for (i = 0; i < SHATTER_N; i++, unkStr++) {
#else
        for (i = 0; i < 15 * 15; i++, unkStr++) {
#endif
            if (unkStr->unk14) {
                unkStr->unk14--;
                prim = prim->next;
                continue;
            }
            unkStr->unk4 += unkStr->unk0.x;
            unkStr->unk6 += unkStr->unk0.y;
            unkStr->unk10 += 3;
            if (unkStr->unk10 > 0x180) {
                var_s8 += 1;
                prim->drawMode = DRAW_HIDE;
            }
            prim = prim->next;
        }
        if (self->ext.GS_Props.pickupFlag) {
            if (var_s8 > 14) {
                self->ext.GS_Props.pickupFlag = 0;
                entity = self + 1;
                CreateEntityFromCurrentEntity(E_BACKGROUND_VORTEX, entity);
            }
        }
#ifdef PLATFORM_PSYZ
        if (var_s8 == SHATTER_N) {
#else
        if (var_s8 == 15 * 15) {
#endif
            DestroyEntity(self);
        }
        break;
    case 7:
        entity = self + 1;
        CreateEntityFromCurrentEntity(E_BACKGROUND_VORTEX, entity);
        DestroyEntity(self);
        break;
    }
}
