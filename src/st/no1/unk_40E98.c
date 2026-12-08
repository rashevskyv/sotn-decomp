// SPDX-License-Identifier: AGPL-3.0-or-later
#include "no1.h"

// black to gray transition for "Elevator activated." text?
s32 func_us_801C0E98(Primitive* prim) {
    if (prim->g0 > 96) {
        if (prim->b0 > 96) {
            if (prim->r0 <= 96) {
                prim->r0 += 2;
            } else {
                return 1;
            }
        } else {
            prim->b0 += 2;
        }
    } else {
        prim->g0 += 2;
    }

    if (prim->b2 > 96) {
        if (prim->r2 > 96) {
            if (prim->g2 <= 96) {
                prim->g2 += 2;
            }
        } else {
            prim->r2 += 2;
        }
    } else {
        prim->b2 += 2;
    }

    if (prim->g1 > 32) {
        if (prim->r1 > 32) {
            if (prim->b1 <= 32) {
                prim->b1 += 2;
            }
        } else {
            prim->r1 += 2;
        }
    } else {
        prim->g1 += 2;
    }
    if (prim->r3 > 32) {
        if (prim->g3 > 32) {
            if (prim->b3 > 32) {
                prim->b3 += 8;
            } else {
                prim->b3 += 4;
            }
            prim->g3 += 2;
        } else {
            prim->g3 += 4;
        }
        prim->r3 += 2;
    } else {
        prim->r3 += 4;
    }

    return 0;
}

// support function for `func_us_801C10F4`
void func_us_801C1090(s32* value, s32 target, s32 step) {
    if (*value < target) {
        *value += step;
    }
    if (*value > target) {
        *value -= step;
    }

    if (*value < 0) {
        *value = 0;
    }

    if (*value > 0x80) {
        *value = 0x80;
    }
}

// "Elevator activated." text
static Primitive* D_us_801D6380;
extern s32 D_us_801D6FFC;
extern s32 D_us_801D7000;
extern s32 D_us_801D7004;
extern s32 D_us_801D7008;
extern s32 D_us_801D700C;
extern s32 D_us_801D7010;
extern s32 D_us_801D7014;
extern s32 D_us_801D7018;
extern s32 D_us_801D701C;
extern s32 D_us_801D7020;

#ifdef PLATFORM_PSYZ
#include "../stage_name_dissolver.h"

// The port: the notice appears and goes as the area name does
// (e_stage_name_us.h): the box grows, the outline fades in and turns into the
// letters, then the letters break into rows and the box shrinks. The art is
// the stock one: 128x24 at the top of the stage name page. Prims: the box, two
// layers of the letters, the outline, then a row each. It stays as long as the
// stock notice did (0xE0 frames).
#define NOTICE_ROWS 24

static void NoticeText(Primitive* p, s32 clut, s32 priority) {
    p->tpage = 0x11;
    p->clut = clut;
    p->u0 = p->u2 = 0;
    p->u1 = p->u3 = 0x80;
    p->v0 = p->v1 = 0;
    p->v2 = p->v3 = NOTICE_ROWS;
    p->x0 = p->x2 = 0x40;
    p->x1 = p->x3 = 0xC0;
    p->y0 = p->y1 = 0xA0;
    p->y2 = p->y3 = 0xA0 + NOTICE_ROWS;
    p->priority = priority;
    p->drawMode = DRAW_HIDE;
}

static void NoticeShade(Primitive* p, s32 grey, s32 drawMode) {
    PGREY(p, 0) = PGREY(p, 1) = PGREY(p, 2) = PGREY(p, 3) = grey;
    p->drawMode = drawMode;
}

void func_us_801C10F4(Entity* self) {
    const s32 blend = DRAW_TPAGE2 | DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;
    const s32 plain = DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;
    Primitive *box, *text, *back, *edge, *prim;
    s32 primIndex;
    s32 t, outline, fill, i;
    bool grows;

    if (!self->step) {
        InitializeEntity(g_EInitInteractable);
        primIndex = g_api.AllocPrimitives(PRIM_GT4, 4 + NOTICE_ROWS);
        if (primIndex == -1) {
            DestroyEntity(self);
            return;
        }
        self->flags |= FLAG_HAS_PRIMS;
        self->primIndex = primIndex;
        box = &g_PrimBuf[primIndex];
        box->type = PRIM_G4;
        box->x0 = box->x1 = box->x2 = box->x3 = 128;
        box->y0 = box->y1 = box->y2 = box->y3 = 0xAC;
        box->r0 = box->r1 = 16;
        box->g0 = box->g1 = 40;
        box->b0 = box->b1 = 0;
        box->r2 = box->r3 = 8;
        box->g2 = box->g3 = 0;
        box->b2 = box->b3 = 56;
        box->priority = 0xC0;
        box->drawMode = plain;
        prim = box->next;
        NoticeText(prim, PAL_UNK_19F, 0xC8);
        prim = prim->next;
        NoticeText(prim, PAL_UNK_19F, 0xC7);
        prim = prim->next;
        NoticeText(prim, PAL_UNK_19D, 0xC7);
        for (prim = prim->next; prim != NULL; prim = prim->next) {
            prim->drawMode = DRAW_HIDE;
        }
        self->ext.et_801C10F4.unk80 = 0;
        return;
    }
    box = &g_PrimBuf[self->primIndex];
    text = box->next;
    back = text->next;
    edge = back->next;

    switch (self->step) {
    case 1: // the box grows
        grows = false;
        if (box->y0 > 0x9E) {
            box->y0 = box->y1 -= 4;
            box->y2 = box->y3 += 4;
            grows = true;
        }
        if (box->x0 > 12) {
            box->x0 = box->x2 -= 8;
            box->x1 = box->x3 += 8;
            grows = true;
        }
        if (!grows) {
            self->step++;
        }
        break;
    case 2: // outline in (+3), then it turns into the letters, then the hold
        t = ++self->ext.et_801C10F4.unk80;
        outline = t <= 43 ? 3 * t : MAX(129 - 2 * (t - 43), 0);
        fill = t <= 43 ? 0 : MIN(128 - outline + MAX(t - 108, 0) * 4, 128);
        NoticeShade(edge, outline,
                    outline ? plain | DRAW_TPAGE2 | (t <= 43 ? DRAW_UNK_40 : 0)
                            : DRAW_HIDE);
        if (fill) {
            NoticeShade(text, fill, blend);
            NoticeShade(back, fill, plain);
        }
        if (t > 0xE0) {
            self->ext.et_801C10F4.unk80 = 128;
            self->step++;
        }
        break;
    case 3: // the second layer fades, then the rows start
        self->ext.et_801C10F4.unk80 -= 4;
        if (self->ext.et_801C10F4.unk80 > 0) {
            NoticeShade(back, self->ext.et_801C10F4.unk80, plain);
            break;
        }
        text->drawMode = back->drawMode = DRAW_HIDE;
        for (i = 0, prim = edge->next; prim != NULL; i++, prim = prim->next) {
            NoticeText(prim, PAL_UNK_19F, 0xC8);
            prim->v0 = prim->v1 = i;
            prim->v2 = prim->v3 = i + 1;
            prim->y0 = prim->y1 = 0xA0 + i;
            prim->y2 = prim->y3 = 0xA1 + i;
            prim->p1 = i < NOTICE_ROWS / 2 ? i * 4 : -((NOTICE_ROWS - i) * 4);
            prim->p3 = 0;
            NoticeShade(prim, 128, blend);
        }
        self->ext.et_801C10F4.unk80 = 0;
        self->step++;
        break;
    case 4: // the rows leave, then the box shrinks
    case 5:
        for (prim = edge->next; prim != NULL; prim = prim->next) {
            StageNamePopupDissolver(prim);
        }
        if (self->step == 4) {
            if (++self->ext.et_801C10F4.unk80 == 112) {
                self->step++;
            }
            break;
        }
        box->y0 = box->y1 += 2;
        box->y2 = box->y3 -= 2;
        box->x0 = box->x2 -= 2;
        box->x1 = box->x3 += 2;
        if (box->y2 < box->y0) {
            DestroyEntity(self);
        }
        break;
    }
}
#else
void func_us_801C10F4(Entity* self) {
    DRAWENV drawEnv;
    RECT clipRect;
    Primitive* prim;
    s32 hasXOffset;
    s32 primIndex;

    FntPrint("elemess_step%x\n", self->step);
    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitInteractable);
        self->ext.et_801C10F4.unk80 = 0;
        primIndex = g_api.AllocPrimitives(PRIM_GT4, 0x20);
        if (primIndex == -1) {
            DestroyEntity(self);
            return;
        }
        self->flags |= FLAG_HAS_PRIMS;
        self->primIndex = primIndex;
        prim = &g_PrimBuf[primIndex];
        D_us_801D6380 = prim;
        if (g_api.func_800EDB08((POLY_GT4*)prim) == NULL) {
            DestroyEntity(self);
            return;
        }
        prim->type = PRIM_ENV;
        prim->priority = 0xC5;
        prim->drawMode = DRAW_HIDE;

        prim = prim->next;
        if (g_api.func_800EDB08((POLY_GT4*)prim) == NULL) {
            DestroyEntity(self);
            return;
        }
        prim->type = PRIM_ENV;
        prim->priority = 0xC7;
        prim->drawMode = DRAW_UNK_800;

        prim = prim->next;
        self->ext.et_801C10F4.unk7C = prim;
        while (prim != NULL) {
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }
    case 1:
        D_us_801D7018 = 0;
        D_us_801D7014 = 0;
        D_us_801D7020 = 0;
        D_us_801D701C = 0;
        D_us_801D7004 = 0;
        D_us_801D7008 = 0;
        D_us_801D6FFC = 0;
        D_us_801D7000 = 0;
        D_us_801D700C = 0;
        D_us_801D7010 = 0;
        self->step++;
    case 2:
        func_us_801C1090(&D_us_801D7018, 0x80, 1);
        func_us_801C1090(&D_us_801D7014, 0x40, 1);
        func_us_801C1090(&D_us_801D7020, 0x80, 1);
        func_us_801C1090(&D_us_801D701C, 0x80, 1);
        func_us_801C1090(&D_us_801D7000, 0x80, 2);
        func_us_801C1090(&D_us_801D6FFC, 0, 1);
        func_us_801C1090(&D_us_801D7010, D_us_801D700C + 0x10, 2);
        func_us_801C1090(&D_us_801D700C, D_us_801D7000, 1);
        func_us_801C1090(&D_us_801D7008, D_us_801D700C, 1);
        func_us_801C1090(&D_us_801D7004, 0, 1);
        self->ext.et_801C10F4.unk80++;
        FntPrint("timer %x\n", self->ext.et_801C10F4.unk80);
        if (self->ext.et_801C10F4.unk80 > 0xE0) {
            self->ext.et_801C10F4.unk80 = 0;
            self->step++;
        }
        break;
    case 3:
        func_us_801C1090(&D_us_801D7018, 0, 1);
        func_us_801C1090(&D_us_801D7014, 0, 1);
        func_us_801C1090(&D_us_801D7020, 0, 1);
        func_us_801C1090(&D_us_801D701C, 0, 1);
        if (self->ext.et_801C10F4.unk80++ > 0x100) {
            DestroyEntity(self);
            return;
        }
    }

    prim = D_us_801D6380;
    drawEnv = g_CurrentBuffer->draw;
    drawEnv.isbg = 0;
    drawEnv.dtd = 1;
    drawEnv.r0 = 0;
    drawEnv.g0 = 0;
    drawEnv.b0 = 0;
    hasXOffset = drawEnv.ofs[0] != 0;
    clipRect.x = 0x180;
    clipRect.y = 0x100;
    clipRect.w = 0x80;
    clipRect.h = 0x18;
    drawEnv.clip = clipRect;
    drawEnv.ofs[0] = 0x180;
    drawEnv.ofs[1] = 0x100;
    SetDrawEnv(PRIM_DR_ENV(prim), &drawEnv);
    prim->drawMode = DRAW_DEFAULT;
    prim->priority = 0xC5;

    prim = self->ext.et_801C10F4.unk7C;
    prim->tpage = 0x11;
    prim->type = PRIM_GT4;
    prim->clut = PAL_UNK_19F;
    prim->u0 = prim->u2 = D_us_801D7004;
    prim->u1 = prim->u3 = D_us_801D7004 + (D_us_801D7008 - D_us_801D7004) / 2;
    prim->v0 = prim->v1 = 0;
    prim->v2 = prim->v3 = 0x18;
    prim->x0 = prim->x2 = D_us_801D7004 + 0x40;
    prim->x1 = prim->x3 =
        D_us_801D7004 + 0x40 + (D_us_801D7008 - D_us_801D7004) / 2;
    prim->y0 = prim->y1 = 0xA0;
    prim->y2 = prim->y3 = 0xB8;
    PGREY(prim, 0) = PGREY(prim, 2) = D_us_801D701C;
    PGREY(prim, 1) = PGREY(prim, 3) = D_us_801D701C;
    prim->priority = 0xC8;
    prim->drawMode = DRAW_TPAGE2 | DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;

    prim = prim->next;
    prim->type = PRIM_GT4;
    prim->tpage = 0x11;
    prim->clut = PAL_UNK_19F;
    prim->u0 = prim->u2 = D_us_801D7004 + (D_us_801D7008 - D_us_801D7004) / 2;
    prim->u1 = prim->u3 = D_us_801D7008;
    prim->v0 = prim->v1 = 0;
    prim->v2 = prim->v3 = 0x18;
    prim->x0 = prim->x2 =
        D_us_801D7004 + 0x40 + (D_us_801D7008 - D_us_801D7004) / 2;
    prim->x1 = prim->x3 = D_us_801D7008 + 0x40;
    prim->y0 = prim->y1 = 0xA0;
    prim->y2 = prim->y3 = 0xB8;
    PGREY(prim, 0) = PGREY(prim, 2) = D_us_801D701C;
    PGREY(prim, 1) = PGREY(prim, 3) = D_us_801D7020;
    prim->priority = 0xC8;
    prim->drawMode = DRAW_TPAGE2 | DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;

    prim = prim->next;
    prim->tpage = 0x116;
    prim->u1 = prim->u3 = 0x80;
    prim->type = PRIM_GT4;
    prim->u0 = prim->u2 = 0;
    prim->v0 = prim->v1 = 0;
    prim->v2 = prim->v3 = 0x18;
    prim->x0 = prim->x2 = 0x40;
    prim->x1 = prim->x3 = 0xC0;
    prim->y0 = prim->y1 = 0xA0;
    prim->y2 = prim->y3 = 0xB8;
    prim->priority = 0xC8;
    prim->drawMode = DRAW_DEFAULT;

    prim = prim->next;
    prim->type = PRIM_GT4;
    if (hasXOffset != 0) {
        prim->tpage = 0x104;
    } else {
        prim->tpage = 0x100;
    }
    prim->u0 = prim->u2 = 0x40;
    prim->u1 = prim->u3 = 0xC0;
    prim->v0 = prim->v1 = 0xA0;
    prim->v2 = prim->v3 = 0xB8;
    prim->x0 = prim->x2 = 0;
    prim->x1 = prim->x3 = 0x80;
    prim->y0 = prim->y1 = 0;
    prim->y2 = prim->y3 = 0x18;
    prim->priority = 0xC6;
    prim->drawMode = DRAW_TPAGE2 | DRAW_TPAGE | DRAW_TRANSP;

    prim = prim->next;
    prim->type = PRIM_G4;
    func_us_801C0E98(prim);
    prim->y0 = prim->y1 = 0;
    prim->y2 = prim->y3 = 0x18;
    prim->x0 = prim->x2 = D_us_801D700C;
    prim->x1 = prim->x3 = D_us_801D7010;
    prim->priority = 0xC6;
    prim->drawMode = DRAW_DEFAULT;

    prim = prim->next;
    prim->type = PRIM_TILE;
    prim->u0 = 0x80;
    prim->v0 = 0x18;
    prim->x0 = 0;
    prim->y0 = 0;
    PGREY(prim, 0) = 0;
    prim->priority = 0xC6;
    prim->drawMode = DRAW_DEFAULT;

    prim = prim->next;
    prim->type = PRIM_GT4;
    prim->tpage = 0x11;
    prim->clut = PAL_UNK_19C;
    prim->u0 = prim->u2 = D_us_801D6FFC;
    prim->u1 = prim->u3 = D_us_801D7000;
    prim->v0 = prim->v1 = 0;
    prim->v2 = prim->v3 = 0x18;
    prim->x0 = prim->x2 = D_us_801D6FFC + 0x40;
    prim->x1 = prim->x3 = D_us_801D7000 + 0x40;
    prim->y0 = prim->y1 = 0xA0;
    prim->y2 = prim->y3 = 0xB8;
    PGREY(prim, 0) = PGREY(prim, 2) = D_us_801D7014;
    PGREY(prim, 1) = PGREY(prim, 3) = D_us_801D7018;
    prim->priority = 0xC4;
    prim->drawMode = DRAW_UNK_40 | DRAW_TPAGE | DRAW_COLORS | DRAW_TRANSP;

    prim = prim->next;
    prim->type = PRIM_TILE;
    prim->u0 = 0x80;
    prim->v0 = 0x18;
    prim->x0 = 0x40;
    prim->y0 = 0xA0;
    PGREY(prim, 0) = 0;
    prim->priority = 0xC4;
    prim->drawMode = DRAW_TPAGE2 | DRAW_TPAGE | DRAW_TRANSP;
}
#endif
