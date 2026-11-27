// SPDX-License-Identifier: AGPL-3.0-or-later
#include "rbo8.h"

void func_801CE3FC(s16* offsets) {
    Entity* entity;
    s32 i;

    for (i = 0; i < 4; i++) {
        entity = g_CurrentEntity + offsets[i];
        polarPlacePart(entity);
    }
    offsets += 4;

    while (*offsets) {
        if (*offsets != 0xFF) {
            entity = g_CurrentEntity + *offsets;
            polarPlacePart(entity);
        }
        offsets++;
    }
}

#ifndef VERSION_PC
INCLUDE_ASM("boss/rbo8/nonmatchings/unk_15868", func_us_80195938);
#else
// Updates the triangle that fills the gap between Galamoth's head, back and
// tail.
void func_us_80195938(void) {
    Primitive* prim;
    s16 angle;

    prim = g_CurrentEntity->ext.GH_Props.prim;
    prim->x0 = g_CurrentEntity[1].posX.i.hi;
    prim->y0 = g_CurrentEntity[1].posY.i.hi;
    prim->x1 = g_CurrentEntity[12].posX.i.hi;
    prim->y1 = g_CurrentEntity[12].posY.i.hi;
    prim->x2 = g_CurrentEntity[15].posX.i.hi;
    prim->y2 = g_CurrentEntity[15].posY.i.hi;
    angle = g_CurrentEntity[15].ext.GH_Props.rotate;
    if (g_CurrentEntity->facingLeft) {
        prim->x2 -= (rcos(angle) * 11) >> 12;
    } else {
        prim->x2 += (rcos(angle) * 11) >> 12;
    }
    prim->y2 += (rsin(angle) * 10) >> 12;
    prim->drawMode &= ~DRAW_COLORS;
    prim->clut = g_CurrentEntity->palette & 0xFFF;
    if (g_CurrentEntity->facingLeft) {
        if (prim->x1 < prim->x2) {
            prim->drawMode |= DRAW_COLORS;
        }
    } else if (prim->x2 < prim->x1) {
        prim->drawMode |= DRAW_COLORS;
    }
}
#endif

static void func_801D0B40(void) {
    Entity* ent;
    Entity* parent;

    ent = g_CurrentEntity + 7;
    parent = ent->ext.GH_Props.parent;
    ent->ext.GH_Props.rotate = parent->ext.GH_Props.rotate + 0x100;

    ent = g_CurrentEntity + 11;
    parent = ent->ext.GH_Props.parent;
    ent->ext.GH_Props.rotate = parent->ext.GH_Props.rotate + 0x180;
}

extern s32 abs(s32 value);

#include "func_us_80195ad8.h"

s32 func_us_801955F8(Entity* self, u16 facing);
extern EInit g_EInitGalamothLvl50;
extern s32 D_us_80180C0C;
extern s16 D_us_80180C10[];
extern s8 D_us_80180C88[];
extern largeEnemyBodyParts D_us_80180CD0[];
extern s16 D_us_80180D70[];
extern s16 D_us_80180D90[];
extern s16 D_us_80180DB0[];
extern s16 D_us_80180DD0[];
extern s16 D_us_80180DE8[];
extern s16 D_us_80180E00[];
extern s16 D_us_80180E10[];
extern unkStr_801CDD80 D_us_80180EBC[];
extern unkStr_801CDD80 D_us_80180ECC[];
extern unkStr_801CDD80 D_us_80180F10[];
extern s16 D_us_80180F28[];
extern unkStr_801CDD80 D_us_80180F40[];
extern unkStr_801CDD80 D_us_80181014[];
extern unkStr_801CDD80 D_us_801810E8[];
extern unkStr_801CDD80 D_us_80181120[];
extern unkStr_801CDD80 D_us_801811A8[];
extern s16 D_us_801811D8[];
extern unkStr_801CDD80 D_us_80181208[];
extern unkStr_801CDD80 D_us_80181258[];
extern unkStr_801CDD80 D_us_801812B0[];
extern unkStr_801CDD80 D_us_801812C8[];
extern unkStr_801CDD80 D_us_80181318[];
extern unkStr_801CDD80 D_us_80181378[];
extern unkStr_801CDD80 D_us_801813B0[];
extern unkStr_801CDD80 D_us_801814A8[];
extern unkStr_801CDD80 D_us_801814C8[];
extern unkStr_801CDD80 D_us_80181518[];
extern unkStr_801CDD80 D_us_80181588[];
extern unkStr_801CDD80 D_us_801815DC[];
extern unkStr_801CDD80 D_us_801816D4[];
extern unkStr_801CDD80 D_us_801816EC[];
extern unkStr_801CDD80 D_us_80181714[];
extern unkStr_801CDD80 D_us_80181734[];
extern unkStr_801CDD80 D_us_80181744[];
extern s32 D_us_80181754;

void func_us_80195D80(Entity* self) {
    Entity* ent;
    s16* ptr;
    largeEnemyBodyParts* parts;
    Primitive* prim;
    Entity* part;
    s16 angle;
    s8* hitbox;
    s32 var;
    s32 primIndex;
    s32 dx;
    s32 dy;
    Collider collider;

    FntPrint("step %x\n", self->step);
    FntPrint("step_s %x\n", self->step_s);
    if ((self->step & 1) && (self->hitFlags & 3)) {
        func_801CE1E8(24);
    }
    if ((self->flags & FLAG_DEAD) && (self->step < 32)) {
        for (ptr = D_us_80180D70; *ptr; ptr++) {
            ent = self + *ptr;
            ent->hitboxState = 0;
        }
        self->hitboxState = 0;
        D_us_80180C0C = 1;
        ent = self + 16;
        part = self + 13;
        if (ent->ext.galamoth.hitFloor || part->ext.galamoth.hitFloor) {
            func_801CE1E8(32);
        }
    }

    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitGalamothLvl50);
        self->animCurFrame = 7;
        hitbox = D_us_80180C88;
        hitbox += self->animCurFrame * 4;
        self->hitboxOffX = hitbox[0];
        self->hitboxOffY = hitbox[1];
        self->hitboxWidth = hitbox[2];
        self->hitboxHeight = hitbox[3];
        primIndex = g_api.AllocPrimitives(PRIM_GT3, 1);
        if (primIndex == -1) {
            self->step = 0;
            return;
        }
        self->flags |= FLAG_HAS_PRIMS;
        self->primIndex = primIndex;
        prim = &g_PrimBuf[primIndex];
        self->ext.galamoth.prim = prim;
        prim->tpage = 0x12;
        prim->clut = 0x200;
        prim->u0 = 0xF9;
        prim->v0 = 2;
        prim->u1 = 0xD1;
        prim->v1 = 0x2B;
        prim->u2 = 0xF9;
        prim->v2 = 0x2B;
        prim->r0 = prim->g0 = prim->b0 = 0x10;
        prim->r1 = prim->g1 = prim->b1 = 0x40;
        prim->r2 = prim->g2 = prim->b2 = 0x40;
        prim->priority = self->zPriority;
        prim->drawMode = DRAW_UNK02;
        /* fallthrough */
    case 1:
        if (UnkCollisionFunc3(D_us_80180C10) & 1) {
            self->facingLeft = (GetSideToPlayer() & 1) ^ 1;
            self->step++;
        }
        break;
    case 2:
        for (parts = D_us_80180CD0, part = self; parts->eArrayOffset; parts++) {
            ent = self + parts->eArrayOffset;
            CreateEntityFromCurrentEntity(E_ID(UNK_17), ent);
            ent->ext.galamoth.length = parts->length;
            ent->ext.galamoth.parent = self + parts->eArrayParentOffset;
            ent->params = parts->params;
            ent->zPriority = self->zPriority + parts->zOffset;
            ent->parent = self;
            ent->nextPart = part;
            part = ent;
        }
        self->nextPart = part;
        self->parent = NULL;
        self->step++;
        /* fallthrough */
    case 3:
        func_801CE228();
        self->ext.galamoth.unk84 = 0;
        func_801CE1E8(4);
        break;
    case 4:
        ptr = D_us_80180DB0;
        self->ext.galamoth.unk8B = 0;
        switch (self->step_s) {
        case 0:
            func_801CDF1C(ptr, D_us_80180EBC, 0);
            func_801CDE10(ptr);
            func_801D0A00(ptr);
            polarPlacePartsList(D_us_80180D70);
            self->step_s++;
            break;
        case 1:
            if (self->hitFlags || (D_us_80181754 & 1)) {
                self->step_s++;
            }
            break;
        case 2:
            D_us_80181754 |= 1;
            self->step_s++;
            break;
        case 3:
            func_801CDF1C(ptr, D_us_80180ECC, 0);
            func_801CDE10(ptr);
            func_801D0A00(ptr);
            polarPlacePartsList(D_us_80180D70);
            if (!self->ext.galamoth.unkB4[0] && !self->ext.galamoth.unkB0[0]) {
                func_us_80195AD8();
            }
            break;
        }
        break;
    case 5:
        self->ext.galamoth.unk8B = 0;
        if (self->ext.galamoth.unk84 == 1) {
            ptr = D_us_80180DD0;
        } else {
            ptr = D_us_80180DE8;
        }
        func_801CDF1C(ptr, D_us_80181378, 0);
        func_801CDE10(ptr);
        func_801D0A00(ptr);
        func_801D0B40();
        polarPlacePartsList(D_us_80180D70);
        if (self->ext.galamoth.unkB0[0] > 1) {
            collider.unk18 = 0x1D;
            ent = self + ptr[3];
            func_us_801955A0(ent, &collider);
            if (ent->ext.galamoth.hitFloor) {
                g_api.PlaySfx(SFX_STOMP_HARD_B);
                ent->posY.i.hi += collider.unk18;
                self->ext.galamoth.unk84 ^= 1;
                func_801CE228();
                var = func_us_801955F8(ent, self->facingLeft);
                if (var) {
                    func_801CE1E8(7);
                } else {
                    func_us_80195AD8();
                }
            }
        }
        break;
    case 18:
        self->ext.galamoth.unk8B = 0;
        if (self->ext.galamoth.unk84 == 1) {
            ptr = D_us_80180D90;
        } else {
            ptr = D_us_80180DB0;
        }
        func_801CDF1C(ptr, D_us_80181014, 0);
        func_801CDE10(ptr);
        func_801D0A00(ptr);
        polarPlacePartsList(D_us_80180D70);
        if (self->ext.galamoth.unkB0[0] == 3 && !self->ext.galamoth.unkB4[0]) {
            self->ext.galamoth.unk84 ^= 1;
        }
        if (self->ext.galamoth.unkB0[0] == 6 && !self->ext.galamoth.unkB4[0]) {
            g_api.ShakeCamera(1);
            g_api.PlaySfx(SFX_START_SLAM_B);
        }
        if (!self->ext.galamoth.unkB0[0] && !self->ext.galamoth.unkB4[0]) {
            func_us_80195AD8();
        }
        break;
    case 7:
        self->ext.galamoth.unk8B = 0;
        if (!self->step_s) {
            self->ext.galamoth.unkB0[0] = 1;
            self->step_s++;
        }
        if (self->ext.galamoth.unk84 == 1) {
            ptr = D_us_80180E00;
        } else {
            ptr = D_us_80180E10;
        }
        func_801CDF1C(ptr, D_us_801813B0, 0);
        func_801CDE10(ptr);
        func_801D0A00(ptr);
        func_801D0B40();
        polarPlacePartsList(D_us_80180D70);
        if (self->ext.galamoth.unkB0[0] > 1) {
            collider.unk18 = 0x1D;
            ent = self + ptr[3];
            func_us_801955A0(ent, &collider);
            if (ent->ext.galamoth.hitFloor) {
                g_api.PlaySfx(SFX_STOMP_HARD_B);
                ent->posY.i.hi += collider.unk18;
                self->ext.galamoth.unk84 ^= 1;
                func_801CE228();
                var = func_us_801955F8(ent, self->facingLeft ^ 1);
                if (var) {
                    func_801CE1E8(5);
                } else {
                    func_us_80195AD8();
                }
            }
        }
        break;
    case 10:
        if (self->ext.galamoth.unk84 == 1) {
            ptr = D_us_80180DD0;
        } else {
            ptr = D_us_80180DE8;
        }
        switch (self->step_s) {
        case 0:
            self->step_s++;
            break;
        case 1:
            func_801CDF1C(ptr, D_us_801814A8, 0);
            func_801CDE10(ptr);
            func_801D0A00(ptr);
            if (!self->ext.galamoth.unkB4[0] && !self->ext.galamoth.unkB0[0]) {
                self->step_s++;
            }
            break;
        case 2:
            if (self->facingLeft) {
                self->velocityX = FIX(3);
            } else {
                self->velocityX = FIX(-3);
            }
            self->velocityY = FIX(-7);
            func_801CE228();
            self->step_s++;
            /* fallthrough */
        case 3:
            MoveEntity();
            self->velocityY += FIX(0.25);
            func_801CDF1C(ptr, D_us_801814C8, 0);
            func_801CDE10(ptr);
            func_801CE3FC(ptr);
            ent = self + ptr[3];
            collider.unk18 = 0x1D;
            func_us_801955A0(ent, &collider);
            if (ent->ext.galamoth.hitFloor) {
                ent->posY.i.hi += collider.unk18;
                self->ext.galamoth.unk84 ^= 1;
                func_801CE228();
                self->step_s = 1;
                var = func_us_801955F8(ent, self->facingLeft);
                if (var) {
                    func_801CE1E8(7);
                } else {
                    func_801CE1E8(7);
                }
            }
            break;
        }
        func_801D0B40();
        polarPlacePartsList(D_us_80180D70);
        break;
    case 26:
        self->ext.galamoth.unk8B = 1;
        if (self->ext.galamoth.unk84 == 1) {
            ptr = D_us_80180D90;
        } else {
            ptr = D_us_80180DB0;
        }
        func_801CDF1C(ptr, D_us_80181588, 0);
        func_801CDE10(ptr);
        func_801D0A00(ptr);
        func_801D0B40();
        polarPlacePartsList(D_us_80180D70);
        ent = self + ptr[5];
        ent->ext.galamoth.unk88 = 1;
        if (!self->ext.galamoth.unkB0[0] && !self->ext.galamoth.unkB4[0]) {
            self->ext.galamoth.unk8B = 0;
            ent = self + ptr[5];
            ent->ext.galamoth.unk88 = 0;
            func_us_80195AD8();
        }
        if (self->ext.galamoth.unkB0[0] == 3 && !self->ext.galamoth.unkB4[0]) {
            g_api.PlaySfx(SFX_MEDUSA_WEAPON_SWING);
        }
        break;
    case 9:
        switch (self->step_s) {
        case 0:
            if (self->ext.galamoth.unk84 == 1) {
                ptr = D_us_80180D90;
            } else {
                ptr = D_us_80180DB0;
            }
            func_801CDF1C(ptr, D_us_80180F10, 0);
            func_801CDE10(ptr);
            func_801D0A00(ptr);
            if (!self->ext.galamoth.unkB0[0] && !self->ext.galamoth.unkB4[0]) {
                self->ext.galamoth.unk8A = 4;
                self->step_s++;
            }
            break;
        case 1:
            ent = self + 3;
            part = &PLAYER;
            dx = part->posX.i.hi - ent->posX.i.hi;
            dy = part->posY.i.hi - ent->posY.i.hi;
            angle = ratan2(-dx, dy);
            if (self->facingLeft) {
                angle = -angle;
            }
            if (angle > ROT(157.5)) {
                angle = ROT(157.5);
            }
            if (angle < ROT(45)) {
                angle = ROT(45);
            }
            ent = self + 8;
            func_801CDD00(ent, angle, 12);
            ent = self + 10;
            func_801CDD00(ent, angle, 12);
            ent = self + 11;
            func_801CDD00(ent, angle, 12);
            ent = self + 2;
            angle -= ROT(90);
            func_801CDD00(ent, angle, 12);
            angle /= 2;
            ent = self + 3;
            func_801CDD00(ent, angle, 12);
            self->ext.galamoth.timer = 12;
            self->step_s++;
            /* fallthrough */
        case 2:
            ptr = D_us_80180F28;
            polarPlacePartsWithAngvel(ptr);
            if (!--self->ext.galamoth.timer) {
                self->step_s++;
            }
            break;
        case 3:
            ptr = D_us_80180F28;
            func_801CDF1C(ptr, D_us_80180F40, 0);
            func_801CDE10(ptr);
            if (!self->ext.galamoth.unkB0[0] && !self->ext.galamoth.unkB4[0]) {
                if (!--self->ext.galamoth.unk8A) {
                    func_us_80195AD8();
                } else {
                    self->step_s = 1;
                }
            }
            break;
        }
        polarPlacePartsList(D_us_80180D70);
        break;
    case 11:
        self->ext.galamoth.unk8B = 0;
        if (self->ext.galamoth.unk84 == 1) {
            ptr = D_us_80180DD0;
        } else {
            ptr = D_us_80180DE8;
        }
        func_801CDF1C(ptr, D_us_80181518, 0);
        func_801CDE10(ptr);
        func_801D0A00(ptr);
        func_801D0B40();
        polarPlacePartsList(D_us_80180D70);
        if (!self->ext.galamoth.unkB4[0]) {
            self->facingLeft ^= 1;
            func_us_80195AD8();
        }
        break;
    case 12:
        if (self->ext.galamoth.unk84 == 1) {
            ptr = D_us_80180D90;
        } else {
            ptr = D_us_80180DB0;
        }
        switch (self->step_s) {
        case 0:
            self->ext.galamoth.unk8B = 0;
            func_801CDF1C(ptr, D_us_801810E8, 0);
            func_801CDE10(ptr);
            func_801D0A00(ptr);
            self->ext.galamoth.timer = 0x20;
            if (!self->ext.galamoth.unkB4[0] && !self->ext.galamoth.unkB0[0]) {
                self->step_s++;
            }
            /* fallthrough */
        case 1:
            if (!(g_Timer % 5)) {
                ent = AllocEntity(&g_Entities[224], &g_Entities[256]);
                if (ent != NULL) {
                    CreateEntityFromCurrentEntity(E_ID(UNK_18), ent);
                    ent->ext.galamoth.parent = self + 7;
                }
            }
            if (!--self->ext.galamoth.timer) {
                self->ext.galamoth.timer = 0x100;
                self->ext.galamoth.unk8B = 1;
                self->step_s++;
            }
            break;
        case 2:
            if (!(self->ext.galamoth.timer & 0x1F)) {
                g_api.PlaySfx(SFX_EXPLODE_B);
                ent = AllocEntity(&g_Entities[160], &g_Entities[192]);
                if (ent != NULL) {
                    part = self + 7;
                    CreateEntityFromEntity(E_ID(UNK_19), part, ent);
                }
            }
            if (!--self->ext.galamoth.timer) {
                self->ext.galamoth.unk8B = 0;
                self->step_s++;
            }
            break;
        case 3:
            func_801CDF1C(ptr, D_us_80181120, 0);
            func_801CDE10(ptr);
            func_801D0A00(ptr);
            if (!self->ext.galamoth.unkB4[0] && !self->ext.galamoth.unkB0[0]) {
                func_us_80195AD8();
            }
            break;
        }
        polarPlacePartsList(D_us_80180D70);
        break;
    case 14:
        if (self->ext.galamoth.unk84 == 1) {
            ptr = D_us_80180D90;
        } else {
            ptr = D_us_80180DB0;
        }
        switch (self->step_s) {
        case 0:
            self->ext.galamoth.unk8B = 0;
            func_801CDF1C(ptr, D_us_801811A8, 0);
            func_801CDE10(ptr);
            func_801D0A00(ptr);
            self->ext.galamoth.timer = 0x20;
            if (!self->ext.galamoth.unkB4[0] && !self->ext.galamoth.unkB0[0]) {
                self->step_s++;
            }
            if (!self->ext.galamoth.unkB4[0] &&
                self->ext.galamoth.unkB0[0] == 3) {
                g_api.PlaySfx(SFX_BOSS_WING_FLAP);
            }
            /* fallthrough */
        case 1:
            if (!(g_Timer % 5)) {
                ent = AllocEntity(&g_Entities[224], &g_Entities[256]);
                if (ent != NULL) {
                    CreateEntityFromCurrentEntity(E_ID(UNK_18), ent);
                    ent->ext.galamoth.parent = self + 7;
                }
            }
            if (!--self->ext.galamoth.timer) {
                g_api.PlaySfx(SFX_GALAMOTH_ELECTRICITY);
                self->ext.galamoth.unk8B = 1;
                self->ext.galamoth.timer = 0x100;
                self->step_s++;
            }
            break;
        case 2:
            ptr = D_us_801811D8;
            func_801CDF1C(ptr, D_us_80181208, 0);
            polarPlacePartsWithAngvel(ptr);
            if (!(self->ext.galamoth.timer & 0xF)) {
                ent = AllocEntity(&g_Entities[160], &g_Entities[192]);
                if (ent != NULL) {
                    part = self + 7;
                    CreateEntityFromEntity(E_ID(UNK_1A), part, ent);
                    ent->facingLeft = self->facingLeft;
                }
            }
            if (!(self->ext.galamoth.timer & 0x1F)) {
                g_api.PlaySfx(SFX_GALAMOTH_ELECTRICITY);
            }
            if (!--self->ext.galamoth.timer) {
                func_801CE228();
                self->ext.galamoth.timer = 0x80;
                self->step_s++;
            }
            break;
        case 3:
            ptr = D_us_801811D8;
            func_801CDF1C(ptr, D_us_80181208, 0);
            polarPlacePartsWithAngvel(ptr);
            if (!(self->ext.galamoth.timer & 0x1F)) {
                g_api.PlaySfx(SFX_GALAMOTH_ELECTRICITY);
            }
            if (!--self->ext.galamoth.timer) {
                func_801CE228();
                self->ext.galamoth.unk8B = 0;
                self->step_s++;
            }
            break;
        case 4:
            func_801CDF1C(ptr, D_us_80181258, 0);
            func_801CDE10(ptr);
            func_801D0A00(ptr);
            if (!self->ext.galamoth.unkB4[0] && !self->ext.galamoth.unkB0[0]) {
                func_us_80195AD8();
            }
            break;
        }
        polarPlacePartsList(D_us_80180D70);
        break;
    case 24:
        if (self->ext.galamoth.unk84 == 1) {
            ptr = D_us_80180D90;
        } else {
            ptr = D_us_80180DB0;
        }
        func_801CDF1C(ptr, D_us_801815DC, 0);
        func_801CDE10(ptr);
        func_801D0A00(ptr);
        polarPlacePartsList(D_us_80180D70);
        self->ext.galamoth.unk8B = 1;
        if (!self->ext.galamoth.unkB0[0] && !self->ext.galamoth.unkB4[0]) {
            self->ext.galamoth.unk8B = 0;
            func_us_80195AD8();
        }
        break;
    case 22:
        if (self->ext.galamoth.unk84 == 1) {
            ptr = D_us_80180D90;
        } else {
            ptr = D_us_80180DB0;
        }
        switch (self->step_s) {
        case 0:
            self->ext.galamoth.unk8B = 0;
            func_801CDF1C(ptr, D_us_801812B0, 0);
            func_801CDE10(ptr);
            func_801D0A00(ptr);
            if (!(g_Timer % 5)) {
                ent = AllocEntity(&g_Entities[224], &g_Entities[256]);
                if (ent != NULL) {
                    CreateEntityFromCurrentEntity(E_ID(UNK_18), ent);
                    ent->ext.galamoth.parent = self + 7;
                }
            }
            if (!self->ext.galamoth.unkB4[0] && !self->ext.galamoth.unkB0[0]) {
                self->step_s++;
            }
            break;
        case 1:
            ent = self + 20;
            DestroyEntity(ent);
            CreateEntityFromCurrentEntity(E_ID(UNK_1C), ent);
            ent->facingLeft = self->facingLeft;
            ent->ext.galamoth.parent = self + 7;
            ent->params = 0;
            ent = self + 21;
            DestroyEntity(ent);
            CreateEntityFromCurrentEntity(E_ID(UNK_1C), ent);
            ent->facingLeft = self->facingLeft;
            ent->ext.galamoth.parent = self + 11;
            ent->params = 1;
            g_api.PlaySfx(SFX_GALAMOTH_ELECTRICITY);
            self->step_s++;
            /* fallthrough */
        case 2:
            if (!(g_Timer % 5)) {
                g_api.PlaySfx(SFX_GALAMOTH_ELECTRICITY);
                ent = AllocEntity(&g_Entities[224], &g_Entities[256]);
                if (ent != NULL) {
                    CreateEntityFromCurrentEntity(E_ID(UNK_18), ent);
                    ent->ext.galamoth.parent = self + 7;
                }
            }
            func_801CDF1C(ptr, D_us_801812C8, 0);
            func_801CDE10(ptr);
            self->ext.galamoth.timer++;
            ent = self + 1;
            if (self->ext.galamoth.timer & 1) {
                ent->ext.galamoth.rotate += ROT(2.109375);
            } else {
                ent->ext.galamoth.rotate -= ROT(2.109375);
            }
            func_801D0A00(ptr);
            if (!self->ext.galamoth.unkB4[0] && !self->ext.galamoth.unkB0[0]) {
                ent = self + 1;
                ent->ext.galamoth.rotate = 0;
                self->ext.galamoth.unk8B = 1;
                self->step_s++;
            }
            break;
        case 3:
            func_801CDF1C(ptr, D_us_80181318, 0);
            func_801CDE10(ptr);
            func_801D0A00(ptr);
            if (self->ext.galamoth.unkB4[0] &&
                self->ext.galamoth.unkB0[0] == 1) {
                ent = self + 21;
                ent->ext.galamoth.unk88 = 1;
                ent = self + 20;
                ent->ext.galamoth.unk88 = 1;
            }
            if (!(g_Timer & 0x1F)) {
                g_api.PlaySfx(SFX_THUNDER_B);
            }
            if (!self->ext.galamoth.unkB4[0] && !self->ext.galamoth.unkB0[0]) {
                g_api.PlaySfx(SFX_EXPLODE_FAST_B);
                self->step_s++;
            }
            break;
        case 4:
            self->ext.galamoth.unk8B = 0;
            func_us_80195AD8();
            break;
        }
        polarPlacePartsList(D_us_80180D70);
        break;
    case 32:
        self->ext.galamoth.unk8B = 1;
        if (self->ext.galamoth.unk84 == 1) {
            ptr = D_us_80180D90;
        } else {
            ptr = D_us_80180DB0;
        }
        self->ext.galamoth.timer++;
        ent = self + 1;
        if (self->ext.galamoth.timer & 1) {
            ent->ext.galamoth.rotate += ROT(2.109375);
        } else {
            ent->ext.galamoth.rotate -= ROT(2.109375);
        }
        if (!(g_Timer & 0x1F)) {
            g_api.PlaySfx(SFX_EXPLODE_B);
        }
        switch (self->step_s) {
        case 0:
            ent = self + 2;
            ent->step_s = 0;
            ent->step = 32;
            ent->ext.galamoth.unk8D = 1;
            D_us_80181754 |= 2;
            self->step_s = 2;
            break;
        case 1:
            func_801CDF1C(ptr, D_us_801816D4, 0);
            func_801CDE10(ptr);
            func_801D0A00(ptr);
            polarPlacePartsList(D_us_80180D70);
            if (!self->ext.galamoth.unkB4[0] && !self->ext.galamoth.unkB0[0]) {
                self->ext.galamoth.unk84 = 1;
                self->step_s++;
            }
            break;
        case 2:
            func_801CDF1C(ptr, D_us_801816EC, 0);
            func_801CDE10(ptr);
            func_801D0A00(ptr);
            polarPlacePartsList(D_us_80180D70);
            if (!self->ext.galamoth.unkB4[0] && !self->ext.galamoth.unkB0[0]) {
                g_api.PlaySfx(SFX_BOSS_LARGE_FLAMES);
                g_api.PlaySfx(SFX_BO1_UNK_7C7);
                ent = self + 2;
                ent->ext.galamoth.unk8C = 1;
                ent = self + 4;
                ent->step = 32;
                ent->ext.galamoth.unk8D = 1;
                ent = self + 6;
                ent->step = 32;
                ent = self + 7;
                ent->step = 32;
                self->step_s++;
            }
            break;
        case 3:
            func_801CDF1C(ptr, D_us_80181714, 0);
            func_801CDE10(ptr);
            func_801D0A00(ptr);
            polarPlacePartsList(D_us_80180D70);
            if (!self->ext.galamoth.unkB4[0] && !self->ext.galamoth.unkB0[0]) {
                g_api.PlaySfx(SFX_BOSS_LARGE_FLAMES);
                g_api.PlaySfx(SFX_BO1_UNK_7C7);
                ent = self + 4;
                ent->ext.galamoth.unk8C = 1;
                ent = self + 6;
                ent->ext.galamoth.unk8C = 1;
                ent = self + 7;
                ent->ext.galamoth.unk8C = 1;
                ent = self + ptr[2];
                ent->step = 32;
                ent->ext.galamoth.unk8D = 1;
                ent->ext.galamoth.unk8E = 1;
                ent = self + ptr[3];
                ent->step = 32;
                ent = self + ptr[5];
                ent->step = 32;
                self->step_s++;
            }
            break;
        case 4:
            func_801CDF1C(ptr, D_us_80181734, 0);
            func_801CDE10(ptr);
            func_801D0A00(ptr);
            polarPlacePartsList(D_us_80180D70);
            if (!self->ext.galamoth.unkB4[0] && !self->ext.galamoth.unkB0[0]) {
                g_api.PlaySfx(SFX_BOSS_LARGE_FLAMES);
                g_api.PlaySfx(SFX_BO1_UNK_7C7);
                ent = self + ptr[2];
                ent->ext.galamoth.unk8C = 1;
                ent = self + ptr[3];
                ent->ext.galamoth.unk8C = 1;
                ent = self + ptr[5];
                ent->ext.galamoth.unk8C = 1;
                ent = self + 8;
                ent->step = 32;
                ent->ext.galamoth.unk8D = 1;
                ent->ext.galamoth.unk8E = 1;
                ent = self + 10;
                ent->step = 32;
                ent = self + 11;
                ent->step = 32;
                prim = self->ext.galamoth.prim;
                prim->drawMode = DRAW_HIDE;
                self->step_s++;
            }
            break;
        case 5:
            func_801CDF1C(ptr, D_us_80181744, 0);
            func_801CDE10(ptr);
            func_801D0A00(ptr);
            polarPlacePartsList(D_us_80180D70);
            if (!self->ext.galamoth.unkB4[0] && !self->ext.galamoth.unkB0[0]) {
                g_api.PlaySfx(SFX_BOSS_LARGE_FLAMES);
                ent = self + 8;
                ent->ext.galamoth.unk8C = 1;
                ent = self + 10;
                ent->ext.galamoth.unk8C = 1;
                ent = self + 11;
                ent->ext.galamoth.unk8C = 1;
                self->step_s++;
            }
            break;
        case 6:
            for (ptr = D_us_80180D70; *ptr; ptr++) {
                ent = self + *ptr;
                ent->drawFlags |= ENTITY_OPACITY;
            }
            self->drawFlags |= ENTITY_OPACITY;
            self->opacity = 0x80;
            ent = self + 3;
            ent->step = 32;
            ent = self + 1;
            ent->step = 32;
            ent->ext.galamoth.unk8D = 1;
            ent->ext.galamoth.unk8E = 1;
            ent = self + 12;
            ent->step = 32;
            self->step_s++;
            /* fallthrough */
        case 7:
            self->opacity -= 2;
            for (ptr = D_us_80180D70; *ptr; ptr++) {
                ent = self + *ptr;
                ent->opacity = self->opacity;
            }
            if (!self->opacity) {
                self->step_s++;
            }
            break;
        case 8:
            self->palette = PAL_FLAG(0x20A);
            self->step_s++;
            /* fallthrough */
        case 9:
            if (!(self->ext.galamoth.timer & 7)) {
                self->palette++;
            }
            self->posY.i.hi++;
            for (ptr = D_us_80180D70; *ptr; ptr++) {
                ent = self + *ptr;
                ent->palette = self->palette;
                ent->posY.val += FIX(0.25);
            }
            if (self->palette >= PAL_FLAG(0x217)) {
                self->step_s++;
            }
            break;
        case 10:
            for (ptr = D_us_80180D70; *ptr; ptr++) {
                ent = self + *ptr;
                DestroyEntity(ent);
            }
            g_api.PlaySfx(SFX_EXPLODE_A);
            D_us_80181754 |= 4;
            DestroyEntity(self);
            return;
        case 11:
            return;
        }
        break;
    }
    func_us_80195938();
    for (ptr = D_us_80180D70; *ptr; ptr++) {
        ent = self + *ptr;
        ent->facingLeft = self->facingLeft;
        ent->ext.galamoth.unkA8 = 0;
    }
    D_8006C384.y = self->ext.galamoth.unkB0[0];
    D_8006C38C.y = self->ext.galamoth.unkB4[0];
}

#ifndef VERSION_PC
INCLUDE_ASM("boss/rbo8/nonmatchings/unk_15868", func_us_80197B1C);
#else
extern EInit g_EInitGalamothLvl0;

// Galamoth's fight progress flags (bit 0: fight started, bit 1: defeated,
// bit 2: death animation over); func_us_80195D80 sets them.
#define GALAMOTH_FLAGS D_us_80181754
#define GALAMOTH_HITBOXES ((GalamothHitbox*)D_us_80180C88)

// Galamoth body parts
void func_us_80197B1C(Entity* self) {
    Collider collider;
    Entity* entity;
    s32 length;
    s16 angle;
    s8 distance;

    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitGalamothLvl50);
        if (self->params == 9) {
            InitializeEntity(g_EInitGalamothLvl0);
        }
        if (self->params == 3 || self->params == 0x10) {
            self->hitboxState = 1;
        }
        self->animCurFrame = self->params;
        self->drawFlags |= ENTITY_ROTATE;
        self->hitboxWidth = GALAMOTH_HITBOXES[self->animCurFrame].width;
        self->hitboxHeight = GALAMOTH_HITBOXES[self->animCurFrame].height;
        self->step = 1;
        break;
    case 1:
        angle = GALAMOTH(self)->rotate;
        self->rotate = angle;
        distance = GALAMOTH_HITBOXES[self->animCurFrame].offsetY;
        self->hitboxOffX = (-distance * rsin(angle)) >> 12;
        self->hitboxOffY = (distance * rcos(angle)) >> 12;
        if (GALAMOTH(self)->unk89) {
            GALAMOTH(self)->unk89 = 0;
            self->facingLeft ^= 1;
            self->rotate = -self->rotate;
        }
        break;
    case 0x20:
        switch (self->step_s) {
        case 0:
            if (!(g_Timer & 7)) {
                entity = AllocEntity(&g_Entities[160], &g_Entities[256]);
                if (entity != NULL) {
                    CreateEntityFromEntity(GALAMOTH(self)->unk8D
                                               ? E_MINOTAUR_SPIT_LIQUID
                                               : E_UNK_20,
                                           self, entity);
                    entity->zPriority = self->zPriority + 1;
                    entity->rotate = self->rotate;
                    entity->facingLeft = self->facingLeft;
                    length = -GALAMOTH(self)->length;
                    angle = GALAMOTH(self)->rotate;
                    if (self->facingLeft) {
                        angle = -angle;
                    }
                    entity->posX.val -= length * rsin(angle) * 16;
                    entity->posY.val += length * rcos(angle) * 16;
                    if (GALAMOTH(self)->unk8E) {
                        entity->rotate += 0x800;
                    }
                }
            }
            self->rotate = GALAMOTH(self)->rotate;
            if (GALAMOTH(self)->unk8C) {
                self->step_s++;
            }
            break;
        case 1:
            entity = AllocEntity(&g_Entities[64], &g_Entities[256]);
            if (entity != NULL) {
                CreateEntityFromEntity(E_UNK_1F, self, entity);
                entity->params = self->animCurFrame;
                entity->facingLeft = self->facingLeft;
                entity->rotate = self->rotate;
            }
            self->animCurFrame = 0;
            if (GALAMOTH(self)->unk8D) {
                self->step_s++;
            } else {
                self->step_s += 2;
            }
            // fallthrough
        case 2:
            if (!(g_Timer & 3)) {
                entity = AllocEntity(&g_Entities[160], &g_Entities[256]);
                if (entity != NULL) {
                    CreateEntityFromEntity(
                        E_MINOTAUR_SPIT_LIQUID, self, entity);
                    entity->zPriority = self->zPriority + 1;
                    entity->rotate = GALAMOTH(self)->rotate;
                    entity->facingLeft = self->facingLeft;
                    length = -GALAMOTH(self)->length;
                    angle = GALAMOTH(self)->rotate;
                    if (self->facingLeft) {
                        angle = -angle;
                    }
                    entity->posX.val -= length * rsin(angle) * 16;
                    entity->posY.val += length * rcos(angle) * 16;
                    if (GALAMOTH(self)->unk8E) {
                        entity->rotate += 0x800;
                    }
                }
            }
            break;
        }
        break;
    }

    switch (self->animCurFrame) {
    case 5:
    case 12:
        // feet
        collider.unk18 = 0x1D;
        func_us_801955A0(self, &collider);
        break;
    case 6:
    case 13:
        // toes follow the floor contact of the foot they are attached to
        switch (GALAMOTH(self)->parent->ext.et_8019921C.hitFloor) {
        case 2:
            GALAMOTH(self)->rotate = 0x200;
            break;
        case 4:
            GALAMOTH(self)->rotate = -0x200;
            break;
        case 1:
            GALAMOTH(self)->rotate = 0;
            break;
        }
        if (GALAMOTH(self)->unk88) {
            angle = self->rotate;
            self->hitboxOffX += -(rsin(angle) * 16) >> 12;
            self->hitboxOffY += (rcos(angle) * 16) >> 12;
            self->attack = g_api.enemyDefs[ENEMY_GALAMOTH_UNK_CA].attack;
            self->attackElement =
                g_api.enemyDefs[ENEMY_GALAMOTH_UNK_CA].attackElement;
        } else {
            self->attack = g_api.enemyDefs[ENEMY_GALAMOTH].attack;
            self->attackElement = g_api.enemyDefs[ENEMY_GALAMOTH].attackElement;
        }
        FntPrint("attack %x\n", self->attackElement);
        break;
    case 9:
    case 17:
        // the head opens its mouth while attacking
        if (GALAMOTH(self - 2)->unk8B) {
            self->animCurFrame = 17;
        } else {
            self->animCurFrame = 9;
        }
        break;
    }
}
#endif

void func_us_801980E4(Entity* self) {
    Entity* source;

    if (D_us_80180C0C != 0) {
        DestroyEntity(self);
        return;
    }

    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitGalamothLvl50);
        self->hitboxState = 0;
        self->animCurFrame = 0x10;
        self->blendMode = BLEND_ADD | BLEND_TRANSP;
        self->drawFlags = ENTITY_SCALEY | ENTITY_SCALEX;
        self->scaleX = self->scaleY = 0x100;
        self->drawFlags |= ENTITY_OPACITY;
        self->opacity = 0xC0;
        self->drawFlags |= ENTITY_ROTATE;
        /* fall through */
    case 1:
        if (g_Timer & 1) {
            self->palette = PAL_FLAG(0x206);
        } else {
            self->palette = PAL_FLAG(0x207);
        }
        source = self->ext.galamoth.parent;
        self->facingLeft = source->facingLeft;
        self->rotate = source->rotate;
        self->posX.i.hi = source->posX.i.hi;
        self->posY.i.hi = source->posY.i.hi;
        self->scaleX = self->scaleY += 0x20;
        self->opacity -= 8;
        if (!self->opacity) {
            DestroyEntity(self);
        }
        break;
    }
}

extern EInit D_us_80180A8C;
extern u8 D_us_80180C20[];

void func_us_80198210(Entity* self) {
    Entity* entities;
    s16 angle;

    if ((self->flags & FLAG_DEAD) || D_us_80180C0C != 0) {
        self->velocityX = 0;
        self->velocityY = 0;
    }

    switch (self->step) {
    case 0:
        InitializeEntity(D_us_80180A8C);
        self->blendMode = BLEND_ADD | BLEND_TRANSP;
        entities = g_Entities;
        angle = GetAngleBetweenEntities(self, entities);
        self->velocityX = rcos(angle) * 0x140;
        self->velocityY = rsin(angle) * 0x140;
        /* fall through */

    case 1:
        AnimateEntity(D_us_80180C20, self);
        MoveEntity();
        self->velocityX -= self->velocityX / 0x10;
        self->velocityY -= self->velocityY / 0x10;
        if (abs(self->velocityX) < 0x4000 && abs(self->velocityY) < 0x4000) {
            self->drawFlags = ENTITY_SCALEY | ENTITY_SCALEX;
            self->scaleX = self->scaleY = 0x100;
            self->hitboxState = 0;
            self->step++;
        }
        break;

    case 2:
        AnimateEntity(D_us_80180C20, self);
        self->scaleX = self->scaleY -= 0x10;
        if (!self->scaleX) {
            DestroyEntity(self);
        }
        break;
    }
}

#ifndef VERSION_PC
INCLUDE_ASM("boss/rbo8/nonmatchings/unk_15868", func_us_801983EC);

INCLUDE_ASM("boss/rbo8/nonmatchings/unk_15868", func_us_80198964);

INCLUDE_ASM("boss/rbo8/nonmatchings/unk_15868", func_us_8019C7B8_from_rcen);
#else
extern EInit g_EInitInteractable;

// Lightning that crawls along the floor, similar to EntityShaftLightning
void func_us_801983EC(Entity* self) {
    Primitive* prim;
    Primitive* next;
    Entity* entity;
    s32 posX;
    s32 posY;
    s32 i;
    u8 closeToTarget;
    s16 angle;
    s16 boltAngle;
    s16 primIndex;

    if (D_us_80180C0C) {
        DestroyEntity(self);
        return;
    }

    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitInteractable);
        GALAMOTH_BOLT(self)->offset = -0x80;
        primIndex = g_api.AllocPrimitives(PRIM_GT4, 0x28);
        if (primIndex == -1) {
            DestroyEntity(self);
            return;
        }
        prim = &g_PrimBuf[primIndex];
        self->primIndex = primIndex;
        GALAMOTH_BOLT(self)->prim = prim;
        GALAMOTH_BOLT(self)->current = prim;
        self->flags |= FLAG_HAS_PRIMS;
        i = 0;
        while (prim != NULL) {
            prim->r0 = prim->g0 = prim->b0 = 0x50;
            prim->tpage = 0x1A;
            prim->clut = 0x194;
            prim->u0 = prim->u1 = (i * 0x10) + 0x90;
            prim->u2 = prim->u3 = (i * 0x10) + 0xA0;
            prim->v0 = prim->v2 = 0xD0;
            prim->v1 = prim->v3 = 0xC0;
            LOW(prim->r1) = LOW(prim->r0);
            LOW(prim->r2) = LOW(prim->r0);
            LOW(prim->r3) = LOW(prim->r0);
            prim->drawMode = DRAW_HIDE;
            prim->priority = self->zPriority - 1;
            prim = prim->next;
            if (++i >= 6) {
                i = 0;
            }
        }
        // fallthrough
    case 1:
        prim = GALAMOTH_BOLT(self)->prim;
        prim->x0 = self->posX.i.hi;
        prim->y0 = self->posY.i.hi;
        prim->x1 = prim->x0;
        prim->y1 = prim->y1 - 0x10;
        prim->x2 = self->posX.i.hi;
        prim->y2 = self->posY.i.hi;
        prim->x3 = prim->x2;
        prim->y3 = prim->y2 - 0x10;
        GALAMOTH_BOLT(self)->current = prim;
        GALAMOTH_BOLT(self)->angle = 0xC00;
        GALAMOTH_BOLT(self)->segmentsBeforeAim = 0;
        self->step++;
        // fallthrough
    case 2:
        for (i = 0; i < 6; i++) {
            prim = GALAMOTH_BOLT(self)->current;
            boltAngle = GALAMOTH_BOLT(self)->angle;
            if (self->facingLeft) {
                posX = self->posX.i.hi + GALAMOTH_BOLT(self)->offset;
            } else {
                posX = self->posX.i.hi - GALAMOTH_BOLT(self)->offset;
            }
            posY = 0x1C0 - g_Tilemap.scrollY.i.hi - prim->y2;
            posX -= prim->x2;
            if (posY < 0) {
                // the bolt reached the floor
                prim->y3 = prim->y2 = 0x1C0 - g_Tilemap.scrollY.i.hi;
                self->step = 3;
                return;
            }
            closeToTarget = false;
            if (abs(posX) < 0x40) {
                closeToTarget = abs(posY) < 0x40;
            }
            if (!GALAMOTH_BOLT(self)->segmentsBeforeAim) {
                GALAMOTH_BOLT(self)->segmentsBeforeAim = 4;
                if (closeToTarget) {
                    GALAMOTH_BOLT(self)->segmentsBeforeAim = 2;
                }
                angle = ratan2(-posY, posX) - boltAngle;
                if (angle > 0x800) {
                    angle -= 0x1000;
                }
                if (angle < -0x800) {
                    angle += 0x1000;
                }
                if (!closeToTarget) {
                    angle /= 4;
                } else {
                    angle /= 2;
                }
                GALAMOTH_BOLT(self)->angleStep = angle;
            }
            boltAngle += GALAMOTH_BOLT(self)->angleStep;
            if (!closeToTarget) {
                boltAngle += 0xC0 - ((Random() & 3) << 7);
            }
            boltAngle &= 0xFFF;
            next = prim->next;
            if (next == NULL) {
                self->step = 3;
                return;
            }
            LOW(next->x0) = LOW(prim->x2);
            LOW(next->x1) = LOW(prim->x3);
            GALAMOTH_BOLT(self)->angle = boltAngle;
            GALAMOTH_BOLT(self)->current = next;
            next->x2 = next->x0 + ((rcos(boltAngle) * 12) >> 12);
            next->y2 = next->y0 - ((rsin(boltAngle) * 12) >> 12);
            angle = boltAngle - 0x400;
            next->drawMode = DRAW_TPAGE2 | DRAW_TPAGE | DRAW_COLORS |
                             DRAW_UNK02 | DRAW_TRANSP;
            next->x3 = next->x2 + ((rcos(angle) * 16) >> 12);
            next->y3 = next->y2 - ((rsin(angle) * 16) >> 12);
            posX = next->x3 - PLAYER.posX.i.hi;
            posY = next->y3 - PLAYER.posY.i.hi;
            if (abs(posX) < 12 && abs(posY) < 12) {
                entity = AllocEntity(&g_Entities[160], &g_Entities[192]);
                if (entity != NULL) {
                    CreateEntityFromCurrentEntity(E_UNK_1D, entity);
                    entity->posX.i.hi = next->x3;
                    entity->posY.i.hi = next->y3;
                }
            }
            GALAMOTH_BOLT(self)->segmentsBeforeAim--;
        }
        break;
    case 3:
        prim = GALAMOTH_BOLT(self)->prim;
        while (prim != NULL) {
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }
        GALAMOTH_BOLT(self)->offset += 8;
        self->step = 1;
        if (GALAMOTH_BOLT(self)->offset > 0x80) {
            DestroyEntity(self);
        }
        break;
    }
}

// The two ends of the lightning thrown between Galamoth's head and tail
void func_us_80198964(Entity* self) {
    Entity* entity;
    u16 i;

    if (GALAMOTH(self)->parent->entityId != E_UNK_17 || D_us_80180C0C) {
        DestroyEntity(self);
        return;
    }

    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitInteractable);
        if (!self->params) {
            for (i = 0; i < 6; i++) {
                entity = AllocEntity(&g_Entities[224], &g_Entities[256]);
                if (entity != NULL) {
                    CreateEntityFromCurrentEntity(E_UNK_1B, entity);
                    GALAMOTH_BOLT(entity)->parent = self;
                    entity->params = i;
                    entity->facingLeft = self->facingLeft;
                }
            }
        }
        // fallthrough
    case 1:
        self->posX.i.hi = GALAMOTH(self)->parent->posX.i.hi;
        self->posY.i.hi = GALAMOTH(self)->parent->posY.i.hi;
        if (GALAMOTH(self)->unk88) {
            self->step++;
        }
        break;
    case 2:
        if (self->facingLeft) {
            self->velocityX = FIX(6);
        } else {
            self->velocityX = FIX(-6);
        }
        self->velocityY = 0;
        self->step++;
        // fallthrough
    case 3:
        MoveEntity();
        self->velocityX += self->velocityX / 128;
        if ((u32)(self->posX.i.hi + g_Tilemap.scrollX.i.hi + 0x40) > 0x280) {
            DestroyEntity(self);
        }
        break;
    }
}

// Lightning thrown from one end of the body to the other
void func_us_8019C7B8_from_rcen(Entity* self) {
    Primitive* prim;
    Primitive* next;
    Entity* entity;
    s32 posX;
    s32 posY;
    s32 i;
    u8 closeToTarget;
    s16 angle;
    s16 boltAngle;
    s16 primIndex;

    if (D_us_80180C0C) {
        DestroyEntity(self);
        return;
    }

    entity = GALAMOTH_BOLT(self)->parent;
    self->posX.i.hi = entity->posX.i.hi;
    self->posY.i.hi = entity->posY.i.hi;
    GALAMOTH_BOLT(self)->unk88 = GALAMOTH(entity)->unk88;
    if (entity->entityId != E_UNK_1C) {
        DestroyEntity(self);
        return;
    }

    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitInteractable);
        primIndex = g_api.AllocPrimitives(PRIM_GT4, 0x10);
        if (primIndex == -1) {
            DestroyEntity(self);
            return;
        }
        prim = &g_PrimBuf[primIndex];
        self->primIndex = primIndex;
        GALAMOTH_BOLT(self)->prim = prim;
        GALAMOTH_BOLT(self)->current = prim;
        self->flags |= FLAG_HAS_PRIMS;
        i = 0;
        while (prim != NULL) {
            prim->r0 = prim->g0 = prim->b0 = 0x50;
            prim->tpage = 0x1A;
            prim->clut = 0x194;
            prim->u0 = prim->u1 = (i * 0x10) + 0x90;
            prim->u2 = prim->u3 = (i * 0x10) + 0xA0;
            prim->v0 = prim->v2 = 0xD0;
            prim->v1 = prim->v3 = 0xC0;
            LOW(prim->r1) = LOW(prim->r0);
            LOW(prim->r2) = LOW(prim->r0);
            LOW(prim->r3) = LOW(prim->r0);
            prim->drawMode = DRAW_HIDE;
            prim->priority = self->zPriority - 1;
            prim = prim->next;
            if (++i >= 6) {
                i = 0;
            }
        }
        // fallthrough
    case 1:
        prim = GALAMOTH_BOLT(self)->prim;
        prim->x0 = self->posX.i.hi;
        prim->y0 = self->posY.i.hi;
        prim->x1 = prim->x0;
        prim->y1 = prim->y1 - 0x10;
        prim->x2 = self->posX.i.hi;
        prim->y2 = self->posY.i.hi;
        prim->x3 = prim->x2;
        prim->y3 = prim->y2 - 0x10;
        GALAMOTH_BOLT(self)->current = prim;
        GALAMOTH_BOLT(self)->angle = Random() * 0x10;
        if (GALAMOTH_BOLT(self)->unk88) {
            // the bolts fan out while the two ends fly apart
            if (self->facingLeft) {
                GALAMOTH_BOLT(self)->angle = 0x100;
                GALAMOTH_BOLT(self)->angle = (self->params << 7) + 0x100;
                GALAMOTH_BOLT(self)->angle += Random() * 2;
            } else {
                GALAMOTH_BOLT(self)->angle = 0x700;
                GALAMOTH_BOLT(self)->angle = 0x700 - (self->params << 7);
                GALAMOTH_BOLT(self)->angle -= Random() * 2;
            }
        }
        while (prim != NULL) {
            prim->r0 = prim->g0 = prim->b0 = 0x50;
            if (GALAMOTH_BOLT(self)->unk88) {
                prim->r0 = prim->g0 = prim->b0 = 0x50 - (self->params * 8);
            }
            prim->drawMode = DRAW_HIDE;
            LOW(prim->r1) = LOW(prim->r0);
            LOW(prim->r2) = LOW(prim->r0);
            LOW(prim->r3) = LOW(prim->r0);
            prim = prim->next;
        }
        GALAMOTH_BOLT(self)->segmentsBeforeAim = 0;
        self->step++;
        // fallthrough
    case 2:
        // the other end is the entity right after the parent
        closeToTarget = false;
        while (true) {
            prim = GALAMOTH_BOLT(self)->current;
            boltAngle = GALAMOTH_BOLT(self)->angle;
            entity = GALAMOTH_BOLT(self)->parent + 1;
            posX = entity->posX.i.hi - prim->x2;
            posY = entity->posY.i.hi - prim->y2;
            if (abs(posX) < 0x10 && abs(posY) < 0x10) {
                break;
            }
            if (!GALAMOTH_BOLT(self)->unk88) {
                closeToTarget = false;
                if (abs(posX) < 0x20) {
                    closeToTarget = abs(posY) < 0x20;
                }
            }
            if (!GALAMOTH_BOLT(self)->segmentsBeforeAim) {
                GALAMOTH_BOLT(self)->segmentsBeforeAim = 4;
                if (closeToTarget) {
                    GALAMOTH_BOLT(self)->segmentsBeforeAim = 2;
                }
                angle = ratan2(-posY, posX) - boltAngle;
                if (angle > 0x800) {
                    angle -= 0x1000;
                }
                if (angle < -0x800) {
                    angle += 0x1000;
                }
                if (GALAMOTH_BOLT(self)->unk88) {
                    GALAMOTH_BOLT(self)->segmentsBeforeAim = 0x10;
                    angle /= 8;
                } else if (!closeToTarget) {
                    angle /= 4;
                } else {
                    angle /= 2;
                }
                GALAMOTH_BOLT(self)->angleStep = angle;
            }
            boltAngle += GALAMOTH_BOLT(self)->angleStep;
            if (!closeToTarget && !GALAMOTH_BOLT(self)->unk88) {
                boltAngle += 0x120 - ((Random() & 3) * 0xC0);
            }
            boltAngle &= 0xFFF;
            next = prim->next;
            if (next == NULL) {
                break;
            }
            LOW(next->x0) = LOW(prim->x2);
            LOW(next->x1) = LOW(prim->x3);
            GALAMOTH_BOLT(self)->angle = boltAngle;
            GALAMOTH_BOLT(self)->current = next;
            next->x2 = next->x0 + ((rcos(boltAngle) * 12) >> 12);
            next->y2 = next->y0 - ((rsin(boltAngle) * 12) >> 12);
            angle = boltAngle - 0x400;
            next->x3 = next->x2 + ((rcos(angle) * 16) >> 12);
            next->y3 = next->y2 - ((rsin(angle) * 16) >> 12);
            posX = next->x3 - PLAYER.posX.i.hi;
            posY = next->y3 - PLAYER.posY.i.hi;
            if (abs(posX) < 12 && abs(posY) < 12) {
                entity = AllocEntity(&g_Entities[160], &g_Entities[192]);
                if (entity != NULL) {
                    CreateEntityFromCurrentEntity(E_UNK_1D, entity);
                    entity->posX.i.hi = next->x3;
                    entity->posY.i.hi = next->y3;
                }
            }
            next->drawMode = DRAW_TPAGE2 | DRAW_TPAGE | DRAW_COLORS |
                             DRAW_UNK02 | DRAW_TRANSP;
            GALAMOTH_BOLT(self)->segmentsBeforeAim--;
        }
        self->step = 1;
        break;
    case 3:
        prim = GALAMOTH_BOLT(self)->prim;
        while (prim != NULL) {
            prim->drawMode = DRAW_HIDE;
            prim = prim->next;
        }
        self->step = 1;
        break;
    }
}
#endif

extern EInit D_us_80180A98;

void func_us_801991D4(Entity* self) {
    if (!self->step) {
        InitializeEntity(D_us_80180A98);
        return;
    }
    DestroyEntity(self);
}

void func_us_8019921C(Entity* self) {
    s32 args[9];

    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitGalamothLvl50);
        self->animCurFrame = self->params;
        self->drawFlags = ENTITY_ROTATE;
        /* fall through */
    case 1:
        MoveEntity();
        self->rotate -= ROT(2.8125);
        self->velocityY += FIX(0.125);
        if (self->facingLeft) {
            self->velocityX = FIX(0.5);
        } else {
            self->velocityX = FIX(-0.5);
        }
        args[6] = 0x20;
        func_us_801955A0(self, args);
        if (self->ext.et_8019921C.hitFloor) {
            self->flags |= FLAG_DESTROY_IF_OUT_OF_CAMERA;
            self->zPriority = 0x5F;
        }
        break;
    }
}

extern EInit D_us_80180AA4;
extern AnimationFrame D_us_80180C4C[];

void EntityMinotaurSpitLiquid(Entity* self) {
    s16 angle;

    switch (self->step) {
    case 0:
        InitializeEntity(D_us_80180AA4);
        if (self->facingLeft) {
            self->rotate = -self->rotate;
        }
        self->facingLeft = 0;
        self->rotate += 0x100 - Random() * 2;

        angle = self->rotate;
        self->velocityX = rsin(angle) * 0x28;
        self->velocityY = rcos(angle) * -0x28;
        self->blendMode = BLEND_ADD | BLEND_TRANSP;
        self->drawFlags =
            ENTITY_OPACITY | ENTITY_ROTATE | ENTITY_SCALEY | ENTITY_SCALEX;
        self->scaleX = 0x20;
        self->scaleY = 0x100;
        self->opacity = 0x80;
        /* fall through */

    case 1:
        MoveEntity();
        self->scaleX += 0xC;
        self->scaleY += 2;
        self->opacity -= 1;
        if (!AnimateEntity(D_us_80180C4C, self)) {
            DestroyEntity(self);
        }
        break;
    }
}

extern EInit D_us_80180AB0;
extern u8 D_us_80180C68[];

void func_us_8019943C(Entity* self) {
    s16 angle;

    switch (self->step) {
    case 0:
        InitializeEntity(D_us_80180AB0);
        if (self->facingLeft) {
            self->rotate = -self->rotate;
        }
        self->facingLeft = 0;
        self->rotate += 0x100 - Random() * 2;

        angle = self->rotate;
        self->velocityX = rsin(angle) * 0x20;
        self->velocityY = rcos(angle) * -0x20;
        self->blendMode = BLEND_ADD | BLEND_TRANSP;
        /* fall through */
    case 1:
        MoveEntity();
        self->posY.i.hi--;
        if (AnimateEntity(D_us_80180C68, self) == 0) {
            DestroyEntity(self);
        }
        break;
    }
}

#ifndef VERSION_PC
INCLUDE_ASM("boss/rbo8/nonmatchings/unk_15868", func_us_8019953C);

INCLUDE_ASM("boss/rbo8/nonmatchings/unk_15868", func_us_801BA164_from_cat);

INCLUDE_ASM("boss/rbo8/nonmatchings/unk_15868", func_us_80199A58);
#else
extern EInit g_EInitParticle;
extern EInit D_us_80180A68;
extern Point32 D_us_80181758[];
extern u16 D_us_801817A8[];
extern u16 D_us_801817B0[];
extern s32 D_us_801817B8;

// Boss fight manager: spawns Galamoth, handles the music and the life up
void func_us_8019953C(Entity* self) {
    Entity* entity;
    s16 posX;
    s16 posY;

    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitInteractable);
        CreateEntityFromCurrentEntity(E_UNK_16, &g_Entities[80]);
        g_Entities[80].posX.i.hi = 0x190 - g_Tilemap.scrollX.i.hi;
        g_Entities[80].posY.i.hi = 0x1A3 - g_Tilemap.scrollY.i.hi;
        // fallthrough
    case 1:
        if (PLAYER.posX.i.hi + g_Tilemap.scrollX.i.hi > 0x100) {
            GALAMOTH_FLAGS |= 1;
        }
        if (GALAMOTH_FLAGS & 1) {
            D_us_801817B8 = 1;
            g_api.TimeAttackController(
                TIMEATTACK_EVENT_GALAMOTH_DEFEAT, TIMEATTACK_SET_VISITED);
            stopMusicFlag = 1;
            currentMusicId = 0x334;
            self->step++;
        }
        break;
    case 2:
    case 6:
        if (!g_api.func_80131F68()) {
            stopMusicFlag = 0;
            g_api.PlaySfx(currentMusicId);
            self->step++;
        }
        break;
    case 3:
        if (GALAMOTH_FLAGS & 2) {
            g_api.TimeAttackController(
                TIMEATTACK_EVENT_GALAMOTH_DEFEAT, TIMEATTACK_SET_RECORD);
            g_api.PlaySfx(0x90);
            currentMusicId = 0x303;
            self->step++;
        }
        break;
    case 4:
        if (GALAMOTH_FLAGS & 4) {
            self->step++;
        }
        break;
    case 5:
        posX = 0x100 - g_Tilemap.scrollX.i.hi;
        posY = 0x180 - g_Tilemap.scrollY.i.hi;
        entity = AllocEntity(&g_Entities[160], &g_Entities[192]);
        if (entity != NULL) {
            CreateEntityFromEntity(E_LIFE_UP_SPAWN, self, entity);
            entity->params = 5;
            entity->posX.i.hi = posX;
            entity->posY.i.hi = posY;
            stopMusicFlag = 1;
            D_us_801817B8 = 0;
            currentMusicId = 0x303;
            self->step++;
        }
        break;
    }
}

// Debris falling from the ceiling, based on CAT's func_us_801BA164
void func_us_801BA164_from_cat(Entity* self) {
    Primitive* prim;
    s32 i;
    s32 temp;
    s16 posX;
    s16 posY;
    s16 primIndex;

    switch (self->step) {
    case 0:
        InitializeEntity(g_EInitParticle);
        self->ext.et_801BA164.unk80 = 0x40;
        primIndex = g_api.func_800EDB58(PRIM_TILE_ALT, 8);
        if (primIndex == -1) {
            DestroyEntity(self);
            return;
        }
        prim = &g_PrimBuf[primIndex];
        self->primIndex = primIndex;
        self->ext.et_801BA164.prim = prim;
        self->flags |= FLAG_HAS_PRIMS;
        for (i = 0; prim->next != NULL; i++, prim = prim->next) {
            prim->u0 = 2;
            prim->v0 = 2;
            prim->x0 = self->posX.i.hi;
            prim->r0 = 0x60;
            prim->g0 = 0x40;
            prim->b0 = 0x60;
            prim->y0 = self->posY.i.hi;
            LOW(prim->r2) = D_us_80181758[i].x;
            LOW(prim->x2) = D_us_80181758[i].y;
            if (self->params & 0x10) {
                temp = LOW(prim->r2);
                LOW(prim->r2) = LOW(prim->x2);
                LOW(prim->x2) = -temp;
            }
            if (self->params & 1) {
                LOW(prim->r2) = -LOW(prim->r2);
            }
            LOW(prim->r1) = 0;
            LOW(prim->x1) = 0;
            prim->drawMode = DRAW_DEFAULT;
            prim->priority = self->zPriority;
        }
        prim->u0 = prim->v0 = 0;
        prim->x0 = prim->y0 = 0;
        prim->drawMode = DRAW_UNK02;
        prim->priority = self->zPriority;
        // fallthrough
    case 1:
        posX = self->posX.i.hi;
        posY = self->posY.i.hi;
        prim = self->ext.et_801BA164.prim;
        while (prim->next != NULL) {
            LOW(prim->r1) =
                (LOH(prim->b1) << 0x10) + LOH(prim->r1) + LOW(prim->r2);
            temp = (prim->y1 << 0x10) + prim->x1 + LOW(prim->x2);
            LOW(prim->x2) += 0x1000;
            LOW(prim->x1) = temp;
            prim->x0 = posX + LOH(prim->b1);
            prim->y0 = posY + prim->y1;
            prim = prim->next;
        }
        prim->u0 = prim->v0 = 0;
        prim->x0 = prim->y0 = 0;
        prim->drawMode = DRAW_UNK02;
        prim->priority = self->zPriority;
        if (!--self->ext.et_801BA164.unk80) {
            DestroyEntity(self);
        }
        break;
    }
}

// Ceiling blocks, based on CAT's func_us_801BA388
void func_us_80199A58(Entity* self) {
    Collider collider;
    Entity* entity;
    s32 i;
    s32 tilePos;

    switch (self->step) {
    case 0:
        InitializeEntity(D_us_80180A68);
        self->animCurFrame = self->params + 0x10;
        if (self->params) {
            self->posX.i.hi = 7 - g_Tilemap.scrollX.i.hi;
            self->posY.i.hi = 0x141 - g_Tilemap.scrollY.i.hi;
        } else {
            self->posX.i.hi = 0x1F7 - g_Tilemap.scrollX.i.hi;
            self->posY.i.hi = 0x41 - g_Tilemap.scrollY.i.hi;
        }
        tilePos = self->params ? 0x320 : 0x13F;
        for (i = 0; i < 4; i++, tilePos -= 0x20) {
            g_Tilemap.fg[tilePos] = D_us_801817B0[i];
        }
        self->zPriority = 0x5F;
        // fallthrough
    case 1:
        if (D_us_801817B8) {
            self->step++;
        }
        break;
    case 2:
        self->posY.val += self->velocityY;
        self->velocityY += FIX(0.5);
        g_api.CheckCollision(
            self->posX.i.hi, (s16)(self->posY.i.hi + 0x20), &collider, 0);
        if (collider.effects) {
            self->posY.i.hi += collider.unk18;
            self->velocityY = -self->velocityY;
            self->velocityY /= 4;
            if (!(D_us_801817B8 & 0x10)) {
                D_us_801817B8 |= 0x10;
            }
            entity = AllocEntity(&g_Entities[224], &g_Entities[256]);
            if (entity != NULL) {
                CreateEntityFromEntity(E_INTENSE_EXPLOSION, self, entity);
                entity->params = 0x10;
                entity->posX.i.hi += (Random() & 7) * 2 - 8;
                entity->posY.i.hi += 0x20;
            }
            if (self->velocityY >= -0x1FFF) {
                self->step++;
            }
        }
        break;
    case 3:
        tilePos = self->params ? 0x320 : 0x13F;
        for (i = 0; i < 4; i++, tilePos -= 0x20) {
            g_Tilemap.fg[tilePos] = D_us_801817A8[i];
        }
        self->step++;
        break;
    case 4:
        if (!D_us_801817B8) {
            self->step++;
        }
        break;
    case 5:
        tilePos = self->params ? 0x320 : 0x13F;
        for (i = 0; i < 4; i++, tilePos -= 0x20) {
            g_Tilemap.fg[tilePos] = D_us_801817B0[i];
        }
        self->step++;
        break;
    case 6:
        self->flags |= FLAG_DESTROY_IF_OUT_OF_CAMERA;
        self->posY.i.hi--;
        break;
    }
}
#endif
