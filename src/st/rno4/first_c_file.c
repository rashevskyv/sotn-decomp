// SPDX-License-Identifier: AGPL-3.0-or-later
#include "rno4.h"

#ifndef RNO4_C
INCLUDE_ASM("st/rno4/nonmatchings/first_c_file", func_us_801C12B0_from_no4);

INCLUDE_ASM("st/rno4/nonmatchings/first_c_file", func_us_801C15F8_from_no4);
#endif

extern u8 D_us_80181084[2];
extern s16 D_us_80181280[50]; // unknown size?

void func_us_801C5364(Entity* self) {
    Primitive* prim;
    u32 subTileX;
    int bgColorValue;
    int tileY1Wrap;
    s32 tileY1;
    s32 tileX0;
    s32 tileX1;
    u8* tilePos;
    s32 tileX1Wrap;
    s32 primIndex;
    s32 x0;
    long y0;
    s32 tileY0;
    s32 x1;
    s32 y1;
    s32 i;
    s16* tileDimensions; // It holds some dimensions of something, I'm guessing
                         // some tile or entity sprite

    if (!self->step) {
        InitializeEntity(g_EInitInteractable);
        self->animSet = 0;
        self->ext.et_801C5364.unk80 = 4;
        primIndex = g_api.AllocPrimitives(PRIM_GT4, WIDE_POOL(0x10, 0x20));
        if (primIndex == (-1)) {
            DestroyEntity(self);
            return;
        }
        self->flags |= FLAG_HAS_PRIMS;
        self->primIndex = primIndex;
        prim = &g_PrimBuf[primIndex];
        self->ext.et_801C5364.prim7C = prim;
        while (prim) {
            prim->tpage = 0xF;
            prim->clut = 0x85;
            prim->priority = 0x18;
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }
    }
    if (g_Timer & 0x80) {
        if (g_Timer & 0x40) {
            bgColorValue = 0x3f - (g_Timer & 0x3f);
        } else {
            bgColorValue = g_Timer & 0x3f;
        }
    } else {
        bgColorValue = 0;
    }
    bgColorValue = bgColorValue + 0x80;
    bgColorValue = 0x80;

    g_GpuBuffers[0].draw.r0 = ((bgColorValue * 24) / 0x80) & 0xf8;
    g_GpuBuffers[0].draw.g0 = 0;
    g_GpuBuffers[0].draw.b0 = ((bgColorValue * 8) / 128) & 0xf8;
    g_GpuBuffers[1].draw.r0 = ((bgColorValue * 24) / 128) & 0xf8;
    g_GpuBuffers[1].draw.g0 = 0;
    g_GpuBuffers[1].draw.b0 = ((bgColorValue * 8) / 0x80) & 0xf8;

    prim = self->ext.et_801C5364.prim7C;

    i = (self->params >> 8) & 0xff;
    tileDimensions = D_us_80181280 + ((self->params & 0xff) * 4);
    // wide view: the window grows by the margins (0 in 4:3)
    x0 = g_Tilemap.scrollX.i.hi - 0x10 - WIDE_X;
    y0 = g_Tilemap.scrollY.i.hi;
    x1 = x0 + 0x120 + 2 * WIDE_X;
    y1 = y0 + 0xe0;
    tilePos = D_us_80181084;
    tileY1Wrap = tilePos[1];
    while (i > 0) {
        if (WIDE_NO_PRIM(prim)) {
            break;
        }
        tileX0 = *(tileDimensions++);
        tileX1 = *(tileDimensions++);
        if ((x0 >= tileX0) || (x1 < tileX1)) {
            tileDimensions = tileDimensions + 2;
        } else {
            tileY0 = *(tileDimensions++);
            tileY1 = *(tileDimensions++);
            if ((y0 < tileY0) && (!(y1 < tileY1))) {
                {
                    if (x0 > tileX1) {
                        tileX1 = x0;
                    }
                }
                if (tileX0 > x1) {
                    tileX0 = x1;
                }
                tileX0 -= tileX1;
                tileX1 -= (x0 + 0x10 + WIDE_X);
                // the margin has screen x < 0: keep the phase positive
                subTileX =
                    (((x0 + WIDE_X) / 4) + tileX1 + (WIDE_X ? 4 * 126 : 0)) %
                    126;
                if (tileY1 < y0) {
                    tileY1 = y0;
                }
                if (y1 < tileY0) {
                    tileY0 = y1;
                }
                tileY1Wrap = 0x63 - ((y0 - (g_Tilemap.height - 0x100)) / 4);
                y1 = y1 + 0x46;
                tileY1 = tileY1 - y0;
                tileY0 -= y0;
                if ((tileY1Wrap < tileY0) && (y1 >= tileY1)) {
                    if (tileY1 < tileY1Wrap) {
                        tileY1 = tileY1Wrap;
                    }
                    if (y1 < tileY0) {
                        tileY0 = y1;
                    }
                    tileY0 -= tileY1;
                    tileY1Wrap = ((y0 - (g_Tilemap.height - 0x100)) / 4) +
                                 (tileY1 - 0x63);
                    subTileX += tilePos[0];
                    do {
                        prim->u0 = prim->u2 = subTileX;
                        tileX1Wrap = 0x7e - (subTileX - tilePos[0]);
                        if (tileX0 < tileX1Wrap) {
                            tileX1Wrap = tileX0;
                        }
                        prim->u1 = prim->u3 = subTileX + tileX1Wrap;
                        prim->x0 = prim->x2 = tileX1;
                        tileX1 = tileX1 + tileX1Wrap;

                        prim->x1 = (prim->x3 = tileX1);
                        tileX0 = tileX0 - tileX1Wrap;
                        subTileX = tilePos[0];

                        // There's this empty statement after all,
                        // I missed it when I thought I'd found the solution
                        // I had permuter running it for ~20 hours and couldn't
                        // find anything else
                        tilePos = tilePos;

                        if (tileY1Wrap > 0x46) {
                            tileX1Wrap = 0;
                        } else {
                            tileX1Wrap = 0x46 - tileY1Wrap;
                        }
                        prim->v0 = prim->v1 = tilePos[1] + tileX1Wrap;
                        prim->v2 = prim->v3 = tilePos[1];
                        prim->y0 = prim->y1 = tileY1;
                        prim->y2 = prim->y3 = tileY1 + tileX1Wrap;
                        prim->drawMode = DRAW_COLORS;
                        prim->r0 = prim->r1 = prim->r2 = prim->r3 = prim->b0 =
                            prim->b1 = prim->b2 = prim->b3 = bgColorValue;
                        prim->g0 = prim->g1 = prim->g2 = prim->g3 = 0x80;
                        prim = prim->next;
                    } while (tileX0 && !WIDE_NO_PRIM(prim));
                }
            }
        }
        i -= 1;
    }

    while (prim) {
        prim->drawMode = DRAW_HIDE;
        prim = prim->next;
    }
}

#ifdef RNO4_C
// the shared functions, under RNO4's names
#define func_us_801C12B0 func_us_801C12B0_from_no4
#define func_us_801C15F8 func_us_801C15F8_from_no4
#define func_us_801C2850 func_us_801C2850_from_no4
#define func_us_801C2B78 func_us_801C2B78_from_no4
#define func_us_801C2E60 func_us_801C2E60_from_no4
#define func_us_801C3160 func_us_801C3160_from_no4
#define func_us_801C34EC func_us_801C34EC_from_no4
#define func_us_801C37C8 func_us_801C37C8_from_no4
#define func_us_801C3A04 func_us_801C3A04_from_no4
#define func_us_801C3CC4 func_us_801C3CC4_from_no4
#define func_us_801C3FB0 func_us_801C3FB0_from_no4
// RNO4 addresses of the shared tables; d_pc_data copies them from the disc
#define D_us_8018112C D_us_80181070
#define D_us_80181144 D_us_80181088
#define D_us_80181514 D_us_80181460
#define D_us_8018152C D_us_80181478
#define D_us_80181548 D_us_80181494
#define D_us_8018155C D_us_801814A8
#define D_us_80181570 D_us_801814BC
extern s16 water_surface_lines[];
extern s16 water_tile_rects[];
extern u8 D_us_8018112C[];
extern u8 D_us_80181144[];
extern s16 D_us_80181514[];
extern u16 D_us_8018152C[13];
extern s16 D_us_80181548[][5];
extern u16 D_us_8018155C[];
extern s16 D_us_80181570[];
#endif

#include "../cavern_bg_effects.h"

#ifndef RNO4_C
INCLUDE_ASM("st/rno4/nonmatchings/first_c_file", func_us_801C1EE4_from_no4);
#else
// Background falls. NO4's func_us_801C1EE4 with the strip hung from the
// bottom of the map.
void func_us_801C1EE4_from_no4(Entity* self) {
    s32 scrollX;
    s32 scrollY;
    s32 clut;
    s32 top;
    s32 bottom;
    s32 len;
    s32 part1;
    s32 rest;
    s32 posX;
    s32 primIndex;
    s16* ptr;
    Primitive* prim;
#ifdef PLATFORM_PSYZ
    s32 sp;
#endif

    if (!self->step) {
        InitializeEntity(g_EInitInteractable);
        self->animSet = 0;
        primIndex = g_api.AllocPrimitives(PRIM_GT4, WIDE_POOL(16, 48));
        if (primIndex == -1) {
            DestroyEntity(self);
            return;
        }
        self->ext.et_801C12B0.clut = 0;
        self->flags |= FLAG_HAS_PRIMS;
        self->primIndex = primIndex;
        prim = &g_PrimBuf[primIndex];
        self->ext.et_801C12B0.prim = prim;
        while (prim != NULL) {
            prim->tpage = 0xE;
            prim->u0 = prim->u2 = 0xFC;
            prim->u1 = prim->u3 = 0xFE;
            prim->priority = 0x1A;
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }
    }

    prim = self->ext.et_801C12B0.prim;
    ptr = D_us_80181514;
    self->ext.et_801C12B0.clut++;
    if (self->ext.et_801C12B0.clut >= 0xE) {
        self->ext.et_801C12B0.clut = 0;
    }
    scrollX = g_Tilemap.scrollX.i.hi;
    scrollX *= 3;
    scrollX /= 8;
    scrollX &= 0xFF;
    scrollY = g_Tilemap.scrollY.i.hi;
    bottom = g_Tilemap.height - (scrollY + 0x50);
    top = g_Tilemap.height - (scrollY + 0xB0);
    if (bottom > 0xE0) {
        bottom = 0xE0;
    }
    if (bottom >= 0) {
        scrollY *= 3;
        scrollY /= 8;
        scrollY += top;
        scrollY %= 0x20;

        len = bottom - top;
        if (scrollY + len > 0x60) {
            part1 = 0x60 - scrollY;
        } else {
            part1 = len;
        }

        rest = len - part1;
        len = part1;
        part1 += top;
        clut = self->ext.et_801C12B0.clut + 0x90;

#ifdef PLATFORM_PSYZ
        // as in NO4: the wide view walks periods -2..2 of the first 5 strands
        for (sp = 0; sp < 25 && prim; sp++) {
            posX = ptr[sp % 5] + (sp / 5 - 2) * 0x100 - scrollX;
            if (posX < -2 - WIDE_X || posX >= 0x100 + WIDE_X) {
                continue;
            }
#else
        while (true) {
            posX = *ptr++;
            posX -= scrollX;
            if (posX < -2) {
                continue;
            }

            if (posX >= 0x100) {
                break;
            }
#endif

            prim->clut = clut;
            prim->v2 = prim->v3 = scrollY + 0x84;
            // adds to the value of the last frame: the PS1 does this
            prim->v0 = prim->v1 = prim->v0 + len;
            prim->x0 = prim->x2 = posX;
            prim->x1 = prim->x3 = posX + 2;
            prim->y0 = prim->y1 = top;
            prim->y2 = prim->y3 = part1;
            prim->drawMode =
                DRAW_UNK_40 | DRAW_TPAGE2 | DRAW_TPAGE | DRAW_TRANSP;
            prim = prim->next;
            if (rest != 0 && !WIDE_NO_PRIM(prim)) {
                prim->clut = clut;
                prim->v0 = prim->v1 = 0x84;
                prim->v2 = prim->v3 = rest + 0x84;
                prim->x0 = prim->x2 = posX;
                prim->x1 = prim->x3 = posX + 2;
                prim->y0 = prim->y1 = part1;
                prim->y2 = prim->y3 = part1 + rest;
                prim->drawMode =
                    DRAW_UNK_40 | DRAW_TPAGE2 | DRAW_TPAGE | DRAW_TRANSP;
                prim = prim->next;
            }
        }
    }

    while (prim != NULL) {
        prim->drawMode = DRAW_HIDE;
        prim = prim->next;
    }
}
#endif

extern Tilemap* D_pspeu_0929B8B8; // This variable is assigned to a different
                                  // var that is never used

void func_us_801C5C78(Entity* self) {
    Primitive* prim;
    Tilemap** tilemap_pp_0;
    u32 primIndex;
    u32 xOffset;
    u16 params;
    u32 clut;
    s32 scrollY;
    s32 posY;
    u32 scrollYModulo;

    params = self->params;
    if (!self->step) {
        InitializeEntity(g_EInitParticle);
        self->animSet = 0;
        primIndex = g_api.AllocPrimitives(PRIM_GT4, 2);
        if (primIndex == (-1)) {
            DestroyEntity(self);
            return;
        }
        self->flags |= FLAG_DESTROY_IF_OUT_OF_CAMERA |
                       FLAG_DESTROY_IF_BARELY_OUT_OF_CAMERA | FLAG_HAS_PRIMS;
        self->primIndex = primIndex;
        prim = &g_PrimBuf[primIndex];
        self->ext.et_801C5C78.prim = prim;
        while (prim) {
            if (params) {
                prim->tpage = 0xF;
                prim->u0 = (prim->u2 = 0x82);
                prim->u1 = (prim->u3 = 0x9d);
            } else {
                prim->tpage = 0xE;
                prim->u0 = (prim->u2 = 0xe9);
                prim->u1 = (prim->u3 = 0xf7);
            }
            prim->priority = 0x62;
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }
    }

    prim = self->ext.et_801C5C78.prim;
    tilemap_pp_0 = &D_pspeu_0929B8B8;
    self->ext.et_801C5C78.unk84 += 1;

    if (self->ext.et_801C5C78.unk84 >= 0xE) {
        self->ext.et_801C5C78.unk84 = 0;
    }

    posY = self->posY.i.hi;
    scrollY = g_Tilemap.scrollY.i.hi;

    if (posY >= 0) {
        scrollY %= 32;
        if (params) {
            clut = 0x90;
        } else {
            clut = 0xB0;
        }
        clut = 0xB0;
        clut += self->ext.et_801C5C78.unk84;

        if (((scrollY + posY) - 0x50) > 0x60) {
            scrollYModulo = 0x60 - scrollY;
        }
        scrollYModulo = 0x60;

        prim->clut = clut;

        if (params) {
            xOffset = self->posX.i.hi - 0xD;
            prim->v2 = (prim->v3 = 3);
            prim->x1 = (prim->x3 = xOffset + 0x1B);
            prim->drawMode = DRAW_UNK_40 | DRAW_TPAGE2 | DRAW_TPAGE |
                             DRAW_UNK02 | DRAW_TRANSP;
        } else {
            xOffset = self->posX.i.hi - 7;
            prim->v2 = (prim->v3 = 0x83);
            prim->x1 = (prim->x3 = xOffset + 0xe);
            prim->drawMode = DRAW_UNK_40 | DRAW_TPAGE2 | DRAW_TPAGE |
                             DRAW_UNK02 | DRAW_TRANSP;
        }

        prim->v0 = (prim->v1 = prim->v2 + 0x60);
        prim->x0 = (prim->x2 = xOffset);
        prim->y0 = (prim->y1 = 0x4C);
        prim->y2 = (prim->y3 = 0xAC);
        prim = prim->next;
        prim->clut = clut;

        if (params) {
            prim->v0 = (prim->v1 = 0x63);
            prim->v2 = (prim->v3 = 0x2f);
            prim->x0 = (prim->x2 = xOffset);
            prim->x1 = (prim->x3 = xOffset + 0x1B);
            prim->drawMode = DRAW_UNK_40 | DRAW_TPAGE2 | DRAW_TPAGE |
                             DRAW_UNK02 | DRAW_TRANSP;
        } else {
            prim->v0 = (prim->v1 = 0xe3);
            prim->v2 = (prim->v3 = 0xaf);
            prim->x0 = (prim->x2 = xOffset);
            prim->x1 = (prim->x3 = xOffset + 0xe);
            prim->drawMode = DRAW_UNK_40 | DRAW_TPAGE2 | DRAW_TPAGE |
                             DRAW_UNK02 | DRAW_TRANSP;
        }

        prim->y0 = (prim->y1 = 0xAC);
        prim->y2 = (prim->y3 = 0xE0);
        prim = prim->next;
    }
}

void func_us_801C5EE4(Entity* self) {
    Primitive* prim;
    Entity* player;
    s32 scrollX;
    s32 clut;
    s32 upperBound;
    int playerPosRelTop;
    int playerPos;
    s32 scrollY;
    s32 scrollYWrap;
    s32 primIndex;

    player = g_Entities;
    scrollX = g_Tilemap.scrollX.i.hi;

    scrollY = g_Tilemap.scrollY.i.hi;
    scrollYWrap = ((0x500 - scrollY) / 24) + 0x4D;
    if (scrollYWrap > 0x7F) {
        scrollYWrap = 0x7F;
    }
    playerPos = (scrollX + player->posX.i.hi) - 0x128;
    if (playerPos > 0) {
        if (playerPos < 32) {
            playerPos = 0;
        } else {
            { playerPos = (playerPos - 32) / (-16); }
        }
        if (playerPos < (-8)) {
            playerPos = -8;
        }
    } else {
        if (playerPos > (-32)) {
            playerPos = 0;
        } else {
            playerPos = (playerPos + 32) / (-24);
        }
        if (playerPos > 8) {
            playerPos = 8;
        }
    }
    if (!self->step) {
        InitializeEntity(g_EInitInteractable);
        self->animSet = 0;
        primIndex = g_api.AllocPrimitives(PRIM_GT4, 4);
        if (primIndex == -1) {
            DestroyEntity(self);
            return;
        }
        self->ext.et_801C5EE4.unk84 = 0;
        self->flags |= FLAG_HAS_PRIMS;
        self->primIndex = primIndex;
        prim = (&g_PrimBuf[primIndex]);
        self->ext.et_801C5EE4.prim7C = prim;

        while (prim) {
            prim->priority = 0x9C;
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }
    }
    g_api.SetVolumeCommand22_23(scrollYWrap, playerPos);
    self->ext.et_801C5EE4.unk84 += 1;
    if (self->ext.et_801C5EE4.unk84 >= 0xE) {
        self->ext.et_801C5EE4.unk84 = 0;
    }
    clut = self->ext.et_801C5EE4.unk84 + 0xa0;
    prim = self->ext.et_801C5EE4.prim7C;
    playerPos = 0x50;
    upperBound = 0x550;
    upperBound = upperBound - scrollY;
    playerPos = playerPos - scrollY;
    if (playerPos < 0) {
        playerPos = 0;
    }
    if (upperBound > 0xF0) {
        upperBound = 0xF0;
    }
    playerPosRelTop = upperBound - playerPos;
    while (prim) {
        upperBound = playerPos + scrollY;
        {
            if (upperBound >= 0x452) {
                prim->tpage = 0xE;
                prim->u0 = (prim->u2 = 0x87);
                prim->u1 = (prim->u3 = 0xe7);
                prim->v2 = (prim->v3 = 0x550 - upperBound);
                prim->v0 = (prim->v1 = 0);
                scrollYWrap = 0x550 - upperBound;
                prim->x0 = (prim->x2 = 0x140 - scrollX);
                prim->x1 = (prim->x3 = 0xE0 - scrollX);
            } else {
                prim->tpage = 0xF;

                scrollYWrap = (0x452 - (playerPos + scrollY)) % 126;
                if (!scrollYWrap) {
                    scrollYWrap = 0x7E;
                }
                prim->u0 = (prim->u2 = 0xCC);
                prim->u1 = (prim->u3 = 0xFD);
                prim->v2 = (prim->v3 = scrollYWrap);
                if ((playerPos + 0x7E) < 0xF0) {
                    prim->v0 = (prim->v1 = 0);
                } else {
                    prim->v0 = (prim->v1 = playerPos - 0x72);
                };
                scrollYWrap = prim->v2 - prim->v0;
                if ((upperBound + scrollYWrap) > 0x452) {
                    scrollYWrap = upperBound - 0x452;
                    prim->v0 = (prim->v1 = prim->v2 - scrollYWrap);
                };
                prim->x0 = (prim->x2 = 0x140 - scrollX);
                prim->x1 = (prim->x3 = 0x10F - scrollX);
            }

            prim->y2 = (prim->y3 = playerPos);
            playerPos += scrollYWrap;
            playerPosRelTop -= scrollYWrap;
            prim->y0 = prim->y1 = playerPos;
#if TARGET == TARGET_PSP
            prim->y2 -= 1;
            prim->y3 -= 1;
#endif
            prim->clut = clut;
            prim->drawMode = DRAW_TPAGE | DRAW_UNK02 | DRAW_TRANSP;
        }
        prim = prim->next;
        if (playerPosRelTop <= 0) {
            break;
        }
    }

    while (prim) {
        prim->drawMode = DRAW_HIDE;
        prim = prim->next;
    }
}

#ifndef RNO4_C
INCLUDE_ASM("st/rno4/nonmatchings/first_c_file", func_us_801C2850_from_no4);

INCLUDE_ASM("st/rno4/nonmatchings/first_c_file", func_us_801C2B78_from_no4);

INCLUDE_ASM("st/rno4/nonmatchings/first_c_file", func_us_801C2E60_from_no4);

INCLUDE_ASM("st/rno4/nonmatchings/first_c_file", func_us_801C3160_from_no4);

INCLUDE_ASM("st/rno4/nonmatchings/first_c_file", func_us_801C34EC_from_no4);

INCLUDE_ASM("st/rno4/nonmatchings/first_c_file", func_us_801C37C8_from_no4);

INCLUDE_ASM("st/rno4/nonmatchings/first_c_file", func_us_801C3A04_from_no4);

INCLUDE_ASM("st/rno4/nonmatchings/first_c_file", func_us_801C3CC4_from_no4);

INCLUDE_ASM("st/rno4/nonmatchings/first_c_file", func_us_801C3FB0_from_no4);

INCLUDE_ASM("st/rno4/nonmatchings/first_c_file", func_us_801C4228_from_no4);
#else
// NO4's func_us_801C4228, mirrored
void func_us_801C4228_from_no4(Entity* self) {
    s32 scrollY;
    s32 scrollX;
    s32 primIndex;
    s32 yOffset;
    s32 yMax;
    s32 xOffset;
    Primitive* prim;

    if (!self->step) {
        InitializeEntity(g_EInitInteractable);
        self->animSet = 0;
        primIndex = g_api.AllocPrimitives(PRIM_G4, 4);
        if (primIndex == -1) {
            DestroyEntity(self);
            return;
        }
        self->flags |= FLAG_HAS_PRIMS;
        self->primIndex = primIndex;
        prim = &g_PrimBuf[primIndex];
        self->ext.et_801C12B0.prim = prim;

        while (prim != NULL) {
            prim->priority = 0xC0;
            prim->r0 = prim->r2 = prim->g0 = prim->g2 = prim->r1 = prim->r3 =
                prim->g1 = prim->g3 = 0x10;
            prim->b0 = prim->b2 = prim->b1 = prim->b3 = 0;
            prim = prim->next;
        }
    }

    prim = self->ext.et_801C12B0.prim;
    scrollX = g_Tilemap.scrollX.i.hi;
    scrollY = g_Tilemap.scrollY.i.hi;
    if (scrollX < 0x70) {
        xOffset = PLAYER.posX.i.hi - 0x10;
    } else {
        xOffset = 0xE0 - scrollX;
    }
    yOffset = 0x30 - scrollY;
    yMax = yOffset + 0x80;
    if (yMax > -WIDE_Y && xOffset > -0x10 - WIDE_X) {
        // Prim 1
        prim->x0 = prim->x2 = xOffset;
        prim->x1 = prim->x3 = xOffset - 0x30;
        prim->y0 = prim->y1 = yOffset;
        prim->y2 = prim->y3 = yMax;
        prim->r1 = prim->r3 = prim->g1 = prim->g3 = prim->b1 = prim->b3 = 0xFF;
        prim->r0 = prim->r2 = prim->g0 = prim->g2 = prim->b0 = prim->b2 = 0;
        prim->drawMode =
            DRAW_UNK_40 | DRAW_TPAGE | DRAW_COLORS | DRAW_UNK02 | DRAW_TRANSP;
        prim = prim->next;

        // Prim 2
        prim->x0 = prim->x2 = xOffset - 1;
        xOffset -= 3;
        prim->x1 = prim->x3 = xOffset;
        prim->y0 = prim->y1 = yOffset;
        prim->y2 = prim->y3 = yMax;
        prim->r0 = prim->r2 = prim->g0 = prim->g2 = 7;
        prim->b0 = prim->b2 = prim->b1 = prim->b3 = 0;
        prim->r1 = prim->r3 = prim->g1 = prim->g3 = 8;
        prim->drawMode =
            DRAW_TPAGE2 | DRAW_TPAGE | DRAW_COLORS | DRAW_UNK02 | DRAW_TRANSP;
        prim->priority = 0xC1;
        prim = prim->next;

        // Prim 3
        prim->x0 = prim->x2 = xOffset;
        xOffset -= 0x2D;
        prim->x1 = prim->x3 = xOffset;
        prim->y0 = prim->y1 = yOffset;
        prim->y2 = prim->y3 = yMax;
        prim->r0 = prim->r2 = prim->g0 = prim->g2 = prim->r1 = prim->r3 =
            prim->g1 = prim->g3 = 0x10;
        prim->b0 = prim->b2 = prim->b1 = prim->b3 = 0;
        prim->drawMode =
            DRAW_TPAGE2 | DRAW_TPAGE | DRAW_COLORS | DRAW_UNK02 | DRAW_TRANSP;
        prim->priority = 0xC1;
        prim = prim->next;

        // Prim 4
        if (xOffset > -0x10 - WIDE_X) {
            prim->x0 = prim->x2 = -0x10 - WIDE_X;
            prim->x1 = prim->x3 = xOffset;
            prim->y0 = prim->y1 = yOffset;
            prim->y2 = prim->y3 = yMax;
            prim->drawMode = DRAW_UNK02;
            prim = prim->next;
        }
    }

    while (prim != NULL) {
        prim->drawMode = DRAW_HIDE;
        prim = prim->next;
    }
}
#endif

void EntityWaterBox(Entity* self) {
    Entity* player;
    u16 collision;
    if (!self->step) {
        InitializeEntity(g_EInitInteractable);
        self->animSet = ANIMSET_OVL(1);
        self->animCurFrame = 6;
        if (g_CastleFlags[NO4_WATER_BLOCKED]) {
            self->posX.i.hi = 0x720 - g_Tilemap.scrollX.i.hi;
        } else {
            self->posX.i.hi = 0x760 - g_Tilemap.scrollX.i.hi;
        }
    }

    player = &PLAYER;
    collision = GetPlayerCollisionWith(self, 0x10, 0x11, 5);
    if ((collision & 1) && (g_Player.vram_flag & TOUCHING_GROUND)) {
        if (self->posX.i.hi > player->posX.i.hi) {
            if ((g_pads[0].pressed & PAD_RIGHT) && (PLAYER.step == 1)) {
                if (self->ext.timer.t) {
                    self->ext.timer.t--;
                    return;
                }
                if (self->posX.i.hi + g_Tilemap.scrollX.i.hi < 0x7A0) {
                    self->posX.i.hi++;
                    player->posX.i.hi++;
                }
                self->ext.timer.t = 3;
            }
        } else {
            if ((g_pads[0].pressed & PAD_LEFT) && (PLAYER.step == 1)) {
                if (self->ext.timer.t) {
                    self->ext.timer.t--;
                    return;
                }
                if (self->posX.i.hi + g_Tilemap.scrollX.i.hi > 0x720) {
                    self->posX.i.hi--;
                    player->posX.i.hi--;
                    if (self->posX.i.hi + g_Tilemap.scrollX.i.hi == 0x720) {
                        g_CastleFlags[NO4_WATER_BLOCKED] = 1;
                    }
                }
                self->ext.timer.t = 3;
            }
        }
    }
}

#if TARGET == TARGET_PSP
extern s32 E_ID(UNK_26);
extern s32 E_ID(UNK_27);
#endif
#ifdef PLATFORM_PSYZ
extern u8 D_us_801814D4[];
#else
extern s16 D_us_801814D4;
#endif

void func_us_801C81C8(Entity* self) {
    Entity* child;

    if (!self->step) {
        InitializeEntity(g_EInitInteractable);
        self->animSet = -0x7FFE;
        self->palette = 0x44;
        self->drawFlags = ENTITY_MASK_R;
        self->posX.i.hi = (0x1EF - g_Tilemap.scrollX.i.hi);
        child = AllocEntity(&g_Entities[224], &g_Entities[256]);
        if (child) {
            CreateEntityFromCurrentEntity(E_ID(UNK_27), child);
            child->params = 1;
        }
        self->ext.et_801C81C8.unk80 = child;
#ifdef PLATFORM_PSYZ
        // the first slot search can fail
        child = AllocEntity(
            child ? child : &g_Entities[224], &g_Entities[256]);
#else
        child = AllocEntity(child, &g_Entities[256]);
#endif
        if (child) {
            CreateEntityFromCurrentEntity(E_ID(UNK_26), child);
            child->params = 1;
        }
        self->ext.et_801C81C8.unk84 = child;
        self->ext.et_801C81C8.unk7C = 0;
    }
#ifdef PLATFORM_PSYZ
    AnimateEntity(D_us_801814D4, self);
#else
    AnimateEntity(&D_us_801814D4, self);
#endif
}

void EntityFloatingIcePlatform(Entity* self) {
    extern u16 g_FloatingIcePlatformHitbox[];
    u16* hitboxPtr;
    u16 collision;
    Entity* player;
    s16 prevPosY;
    s16 dx, dy;
    u16 hitboxIndex;

    player = &PLAYER;
    hitboxIndex = self->params;

    if (!self->step) {
        InitializeEntity(g_EInitCommon);
        self->animSet = ANIMSET_OVL(1);
        self->animCurFrame = hitboxIndex + 25;
        self->drawFlags = ENTITY_ROTATE;
        self->ext.floatingIcePlatform.baseY =
            self->posY.i.hi + g_Tilemap.scrollY.i.hi;
    }

    hitboxPtr = &g_FloatingIcePlatformHitbox[hitboxIndex * 2];

    prevPosY = self->posY.i.hi;
    self->posY.i.hi =
        self->ext.floatingIcePlatform.baseY - g_Tilemap.scrollY.i.hi +
        self->ext.floatingIcePlatform.bobOffset;
#if TARGET == TARGET_PSP || defined(PLATFORM_PSYZ)
    collision = GetPlayerCollisionWith(self, hitboxPtr[0], hitboxPtr[1], 4);
#else
    collision = GetPlayerCollisionWith(self, *hitboxPtr++, *hitboxPtr, 4);
#endif
    self->posY.i.hi = prevPosY;
    self->ext.floatingIcePlatform.previousBobOffset =
        self->ext.floatingIcePlatform.bobOffset;

    dx = self->posX.i.hi - player->posX.i.hi;

    if (collision) {
        if (self->ext.floatingIcePlatform.bobOffset < 4) {
            self->ext.floatingIcePlatform.bobOffset++;
        }
    } else {
        if (self->ext.floatingIcePlatform.bobOffset) {
            self->ext.floatingIcePlatform.bobOffset--;
        }
    }

    dy = self->ext.floatingIcePlatform.bobOffset;
    if (dx < 0) {
        prevPosY = (dx * dy * -0x100) / 56;
    } else {
        prevPosY = (dx * dy * 0x100) / 56;
    }

    self->posY.i.hi = self->ext.floatingIcePlatform.baseY -
                      g_Tilemap.scrollY.i.hi + (dy - prevPosY / 256);

    if (collision) {
        dy = dy - self->ext.floatingIcePlatform.previousBobOffset;
        player->posY.i.hi += dy;
        g_unkGraphicsStruct.shoveX.i.hi += dy;
    }

    prevPosY = -prevPosY;
    if (collision || dy) {
        if (dx < 0) {
            self->rotate = ratan2(prevPosY, -0x3800);
            self->rotate = (self->rotate - 0x800) & 0xFFF;
            return;
        }
        self->rotate = ratan2(prevPosY, 0x3800);
    } else {
        self->rotate = 0;
    }
}

#ifndef RNO4_C
INCLUDE_ASM("st/rno4/nonmatchings/first_c_file", func_us_801C4BD8_from_no4);
#else
#define D_us_8018159C D_us_801814E8
#define D_us_80181108 D_us_8018104C
#define func_us_801C4BD8 func_us_801C4BD8_from_no4
extern s16 D_us_8018159C[];
extern s32 D_us_80181108;
#include "../waterfall_sound.h"
#endif

void func_us_801C8668(Entity* self) {
    s32 i;
    u16* tile;
    Tilemap* tilemap;

    tilemap = &g_Tilemap;

    if (!self->step) {
        InitializeEntity(g_EInitInteractable);
        self->animSet = 0;
        tile = tilemap->fg + 0x1052;

        for (i = 0; i < 5; ++i) {
            *tile = 0xac7;
            tile += 1;
        }
        *tile = 0x59D;
        tile = tilemap->fg + 0x1062;

        for (i = 0; i < 0xA; ++i) {
            *tile = 0xAC7;
            tile += 1;
        }
    }
}

void RNO4_Unused801C8704(void) {}

void func_us_801C870C(Entity* self) {
    s16 i;
    u16* tilePtr;

    if (self->params == 0) {
        tilePtr = g_Tilemap.fg + 0x143;
    } else {
        tilePtr = g_Tilemap.fg + 0x53;
    }

    for (i = 0; i < 0xA; ++i) {
        tilePtr[0] = 0;
        ++tilePtr;
    }
}
