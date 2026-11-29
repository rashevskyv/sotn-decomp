// SPDX-License-Identifier: AGPL-3.0-or-later
#include "st0.h"
#include <scratchpad.h>

// The wide view (WIDE_X, 0 on the PS1) shows WIDE_X more pixels per side:
// the quads there are kept, and a longer focal length makes the funnel
// larger so that its outer rings reach the sides. The zoom also grows the
// eye; at most 1.5x (WIDE_X 64..112: 1.25x..1.44x). The PS1 funnel leaves
// a corner open in some wobble phases; past WIDE_X 128 the sides can too.
#define VORTEX_H MIN(0xC0 + WIDE_X * 3 / 4, 0x120)

#ifdef PLATFORM_PSYZ
// The wide view shows the funnel at the sides at once, where the PS1 shows
// it only through the shattered stage (EntityDematerializeStageBg): it fades
// in there over this many frames (owner, 2026-11-29)
#define VORTEX_FADE 0x80
static s32 s_VortexFade;
#endif

void EntityBackgroundVortex(Entity* self) {
    static SVECTOR D_801C1BC8[0x100];
    static u8 D_801C23C8[0x100];
    u8 brightness; // writes into an array, later that array is used for colors
    u8 leftV;
    u8 rightV;
    s32 primIndex;
    s32 scale;
    s32 xSize;
    s32 ySize;
    s32 zSize;
    SVECTOR rotVector;
    VECTOR transVector;
    MATRIX m;
    DRAWENV draw_env;
    DR_ENV* dr_env;
    RECT tw_rect;
    CVECTOR unused_Cvector;

    s32 size;
    s16 angle;
    s32 vectorIndex1;
    s32 vectorIndex2;
    s32 j;
    CVECTOR* scratchColor;
    s32 var_s2;
    s32 i;
    Primitive* prim;

    switch (self->step) {
    case 0:
        InitializeEntity(g_EInit3DObject);
        self->posX.i.hi = 0x80;
        self->posY.i.hi = 0x1A0;
        primIndex = g_api.func_800EDB58(PRIM_GT4, 0x110);
        if (primIndex == -1) {
            DestroyEntity(self);
            return;
        }
        self->flags |= FLAG_HAS_PRIMS;
        self->primIndex = primIndex;
        prim = &g_PrimBuf[primIndex];
        self->ext.bgVortex.prim = prim;
        while (prim != NULL) {
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }
        self->ext.bgVortex.unk9C = 0x5F0;
        self->ext.bgVortex.unk9E = 0xB0;
        self->ext.bgVortex.unkA0 = 0;
        self->ext.bgVortex.unkAE = 0xD0;
#ifdef PLATFORM_PSYZ
        s_VortexFade = 0;
#endif
        // Fallthrough
    case 1:
        size = 0x60;
        scale = 0;
        brightness = 0x10;
        var_s2 = 0;
        angle = 0;
        for (j = 0; j < 16; j++) {
            scale = SquareRoot0(j * 0x120) * 4;
            for (i = 0; i < 16; i++) {
                xSize = (size * rcos(angle + i * 0x100)) >> 0xC;
                ySize = (size * rsin(angle + i * 0x100)) >> 0xC;
                zSize = scale;
                D_801C1BC8[var_s2].vx = xSize;
                D_801C1BC8[var_s2].vy = ySize;
                D_801C1BC8[var_s2].vz = zSize;
                var_s2++;
            }
            D_801C23C8[j] = brightness;
            angle += 0x80;
            size += 0x1C;
            brightness += 0x28;
            if (brightness > 0xA0) {
                brightness = 0xA0;
            }
        }
        self->step++;
        break;
    case 2:
#if TARGET == TARGET_PSP
        func_psp_0891CB80(0x180, 0x100, 0x40, 0x40, 0x180, 0, 0);
        func_psp_0891CB80(0x180, 0x100, 0x40, 0x40, 0x180, 0x40, 0);
        func_psp_0891CB80(0x180, 0x100, 0x40, 0x40, 0x180, 0x80, 0);
        func_psp_0891CB80(0x180, 0x100, 0x40, 0x40, 0x180, 0xC0, 0);
#endif
        prim = self->ext.bgVortex.prim;
        while (prim != NULL) {
#if TARGET == TARGET_PSP
            prim->clut = PAL_UNK_19E;
            prim->tpage = 6;
            prim->u0 = prim->u2 = 0;
            prim->u1 = prim->u3 = 0x3F;
#else
            prim->tpage = 0x16;
            prim->clut = PAL_UNK_19E;
            prim->u0 = prim->u2 = 0x40;
            prim->u1 = prim->u3 = 0x80;
#endif
            prim->v0 = prim->v1 = 0;
            prim->v2 = prim->v3 = 0x40;
            prim->priority = 0x80;
            prim->drawMode = DRAW_DEFAULT;
            prim = prim->next;
        }
        prim = self->ext.bgVortex.prim;
        draw_env = g_CurrentBuffer->draw;

        dr_env = g_api.func_800EDB08((POLY_GT4*)prim);
        if (dr_env == NULL) {
            DestroyEntity(self);
            return;
        }
        prim->type = PRIM_ENV;
        draw_env.isbg = 0;
        draw_env.r0 = 0;
        draw_env.g0 = 0;
        draw_env.b0 = 0;
        draw_env.dtd = 0;
        draw_env.clip.x = 0;
        draw_env.ofs[0] = 0;
        tw_rect.x = 0;
        tw_rect.y = 0;
        tw_rect.w = 0x40;
        tw_rect.h = 0x40;
        draw_env.tw = tw_rect;
        SetDrawEnv(dr_env, &draw_env);
        prim->priority = 2;
        prim->drawMode = DRAW_UNK_1000;
        prim = prim->next;
        dr_env = g_api.func_800EDB08((POLY_GT4*)prim);
        if (dr_env == NULL) {
            DestroyEntity(self);
            return;
        }
        prim->type = PRIM_ENV;
        prim->priority = 0x59;
        prim->drawMode = DRAW_UNK_800;
        prim = prim->next;
        self->step++;
        break;
    case 3:
        switch (self->step_s) {
        case 0:
            self->posY.val -= FIX(0.75);
            if (self->posY.i.hi < 0xA0) {
                self->posY.i.hi = 0xA0;
                self->step_s++;
            }
            break;
        case 1:
            self->ext.bgVortex.unkA4 += 16;
            self->ext.bgVortex.unkA6 += 8;
            self->ext.bgVortex.unkA8 += 32;
            self->ext.bgVortex.unkAA += 2;
            self->ext.bgVortex.unk9C =
                ((rsin(self->ext.bgVortex.unkA4) << 6) >> 0xC) + 0x5F0;
            self->ext.bgVortex.unk9E =
                ((rsin(self->ext.bgVortex.unkA6) << 7) >> 0xC) + 0xB0;
            self->ext.bgVortex.unkA0 =
                ((rsin(self->ext.bgVortex.unkA8) << 4) >> 0xC);
            self->ext.bgVortex.unkAE =
                ((rsin(self->ext.bgVortex.unkAA) * 24) >> 0xC) + 0xD0;
            break;
        }
        prim = self->ext.bgVortex.prim;
        prim = prim->next;
        prim = prim->next;
        leftV = prim->v0;
        rightV = prim->v2;
        leftV += 2;
        rightV += 2;

        if (rightV < leftV) {
            leftV = rightV;
            rightV = leftV + 0x40;
        }
        while (prim != NULL) {
            prim->v0 = prim->v1 = leftV;
            prim->v2 = prim->v3 = rightV;
            prim = prim->next;
        }
        self->ext.bgVortex.unk80 -= 4;
        SetGeomScreen(VORTEX_H);
        SetGeomOffset(self->posX.i.hi, self->posY.i.hi);
        SetFarColor(0, 0, 0);
        SetFogNear(0x128, VORTEX_H);
        rotVector.vx = 0;
        rotVector.vy = 0;
        rotVector.vz = self->ext.bgVortex.unk80;
        rotVector.vx += self->ext.bgVortex.unk9C;
        rotVector.vy += self->ext.bgVortex.unk9E;
        rotVector.vz += self->ext.bgVortex.unkA0;

        RotMatrix(&rotVector, &m);
        SetRotMatrix(&m);
        transVector.vx = 0;
        transVector.vy = 0;
#if TARGET == TARGET_PSP
        transVector.vz = 0x1E0;
#else
        transVector.vz = 0xC0;
#endif
        transVector.vz += self->ext.bgVortex.unkAE;
        TransMatrix(&m, &transVector);
        SetTransMatrix(&m);
        // scratchpad memory
        scratchColor = (CVECTOR*)SP(0);
        for (i = 0; i < 16; i++, scratchColor++) {
            var_s2 = ((i & 1) * 2) + 1;
            scratchColor->b = (D_801C23C8[i] / var_s2);
            scratchColor->r = scratchColor->g = (D_801C23C8[i] / 2) / var_s2;
            scratchColor->cd = 4;
#ifdef PLATFORM_PSYZ
            if (g_WideX && s_VortexFade < VORTEX_FADE) {
                scratchColor->r = scratchColor->r * s_VortexFade / VORTEX_FADE;
                scratchColor->g = scratchColor->g * s_VortexFade / VORTEX_FADE;
                scratchColor->b = scratchColor->b * s_VortexFade / VORTEX_FADE;
            }
#endif
        }
#ifdef PLATFORM_PSYZ
        if (s_VortexFade < VORTEX_FADE) {
            s_VortexFade++;
        }
#endif
        prim = self->ext.bgVortex.prim;
        prim = prim->next;
        prim = prim->next;
        unused_Cvector.r = 0x80;
        unused_Cvector.g = 0x80;
        unused_Cvector.b = 0x80;
        unused_Cvector.cd = 4;
        scratchColor = (CVECTOR*)SP(0);
        for (i = 0; i < 15; i++) {
            for (j = 0; j < 16; j++) {
                var_s2 = i * 0x10;
                vectorIndex1 = var_s2 + j;
                vectorIndex2 = var_s2 + ((j + 1) & 0xF);
                gte_ldv0(&D_801C1BC8[vectorIndex1]);
                gte_rtps();
                gte_stsxy((long*)&prim->x0);
                gte_ldrgb(&scratchColor[i]);
                gte_dpcs();
                gte_strgb(&prim->r0);
                prim->type = PRIM_GT4;
                gte_ldv0(&D_801C1BC8[vectorIndex2]);
                gte_rtps();
                gte_stsxy((long*)&prim->x1);
                gte_ldrgb(&scratchColor[i]);
                gte_dpcs();
                if ((prim->y0 >= 0) || (prim->y1 >= 0)) {
                    gte_strgb(&prim->r1);
                    gte_ldv0(&D_801C1BC8[vectorIndex1] + 0x10);
                    gte_rtps();
                    if (prim->y0 <= 0x100 || prim->y1 <= 0x100) {
                        gte_stsxy((long*)&prim->x2);
                        gte_ldrgb(&scratchColor[i] + 1);
                        gte_dpcs();
                        gte_strgb(&prim->r2);
                        gte_ldv0(&D_801C1BC8[vectorIndex2] + 0x10);
                        gte_rtps();
                        gte_stsxy((long*)&prim->x3);
                        gte_ldrgb(&scratchColor[i] + 1);
                        gte_dpcs();
                        if (prim->x0 <= 0x100 + WIDE_X ||
                            prim->x1 <= 0x100 + WIDE_X ||
                            prim->x2 <= 0x100 + WIDE_X ||
                            prim->x3 <= 0x100 + WIDE_X) {
                            gte_strgb(&prim->r3);
                            if (prim->x0 >= -WIDE_X || prim->x1 >= -WIDE_X ||
                                prim->x2 >= -WIDE_X || prim->x3 >= -WIDE_X) {
                                gte_stszotz((long*)&zSize);
                                if (zSize < 0x55) {
                                    prim->priority = 0x58 - zSize;
                                } else {
                                    prim->priority = 3;
                                }
                                prim->drawMode = DRAW_COLORS;
                                prim = prim->next;
                            }
                        }
                    }
                }
            }
        }
        while (prim != NULL) {
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }
    }
}
