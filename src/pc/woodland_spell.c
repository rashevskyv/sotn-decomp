// SPDX-License-Identifier: AGPL-3.0-or-later
#ifdef PLATFORM_PSYZ
#include "woodland_spell.h"

#include "move_stats.h"

#include "../dra/dra.h"
#include "../dra/dra_bss.h"
#include "saturn_weapon_pc.h"

enum { VINE_LINKS = 40 };

void DecelerateX(s32 amount);
s32 CalcAttack(u32 equipId, u32 otherEquipId);

static unsigned SpellHand(const Entity* self) { return self->params >> 15; }

static bool SpellEquipped(unsigned hand) {
    return Balance_WoodlandActive() &&
           g_Status.equipment[hand] == ITEM_WOODLAND_SHIELD &&
           g_Status.equipment[ARMOR_SLOT] != ITEM_AXE_LORD_ARMOR;
}

static Entity* Spawn(const Entity* source, unsigned hand, u16 id) {
    Entity* self = g_api.GetFreeEntity(17, 48);
    if (self == NULL) {
        return NULL;
    }
    DestroyEntity(self);
    self->entityId = id;
    self->params = hand << 15;
    self->ext.weapon.equipId = WOODLAND_SPELL;
    self->facingLeft = source->facingLeft;
    self->posX = source->posX;
    self->posY = source->posY;
    self->flags = FLAG_POS_CAMERA_LOCKED | FLAG_KEEP_ALIVE_OFFCAMERA;
    self->primIndex = -1;
    return self;
}

static bool Allocate(Entity* self, int n) {
    self->primIndex = g_api.AllocPrimitives(PRIM_GT4, n);
    if (self->primIndex < 0) {
        DestroyEntity(self);
        return false;
    }
    self->flags |= FLAG_HAS_PRIMS;
    return true;
}

static PcSaturnWeaponImage Texture(
    Primitive* p, unsigned hand, unsigned image, unsigned bank, unsigned flip) {
    PcSaturnWeaponTexture texture = {0};
    PcSaturnWeapon_WoodlandTexture(hand, image, bank, &texture);
    const PcSaturnWeaponImage uv = texture.uv;
    p->tpage = texture.tpage;
    p->clut = texture.clut;
    const unsigned right = uv.u + uv.width - 1;
    const unsigned bottom = uv.v + uv.height - 1;
    p->u0 = p->u2 = flip & 0x10 ? right : uv.u;
    p->u1 = p->u3 = flip & 0x10 ? uv.u : right;
    p->v0 = p->v1 = flip & 0x20 ? bottom : uv.v;
    p->v2 = p->v3 = flip & 0x20 ? uv.v : bottom;
    return uv;
}

static void Quad(Primitive* p, int x, int y, int w, int h) {
    p->x0 = p->x2 = x;
    p->x1 = p->x3 = x + w;
    p->y0 = p->y1 = y;
    p->y2 = p->y3 = y + h;
}

static int WoodlandDamage(int attack, bool half) {
    return half ? attack >> 1 : attack;
}

MoveStats WoodlandMoveStats(MoveStat move) {
    if (!Balance_WoodlandActive()) {
        return (MoveStats){0};
    }
    const unsigned hand = g_Status.equipment[0] == ITEM_WOODLAND_SHIELD ? 0 : 1;
    int attack = CalcAttack(WOODLAND_SPELL, g_Status.equipment[1 - hand]);
    if (g_Player.status & PLAYER_STATUS_POISON) {
        attack >>= 1;
    }
    return (MoveStats){.mp = {g_EquipDefs[WOODLAND_SPELL].mpUsage},
                       .damage = {attack, WoodlandDamage(attack, true)}};
}

static void SetDamage(Entity* self, bool half) {
    Equipment equip;
    g_api.GetEquipProperties(SpellHand(self), &equip, WOODLAND_SPELL);
    self->attack = WoodlandDamage(equip.attack, half);
    self->attackElement = equip.element;
    self->hitboxState = equip.hitType;
    self->hitboxWidth = self->hitboxHeight = 6;
    self->nFramesInvincibility = equip.enemyInvincibilityFrames;
    self->stunFrames = equip.stunFrames;
    self->hitEffect = equip.hitEffect;
    self->entityRoomIndex = equip.criticalRate;
    g_api.func_80118894(self);
}

static bool LiveTarget(const Entity* target) {
    return target && target->entityId && target->hitPoints > 0 &&
           target->hitPoints != 0x7FFF && !(target->flags & FLAG_DEAD);
}

Entity* WoodlandSpell_Spawn(unsigned hand) {
    if (!SpellEquipped(hand)) {
        return NULL;
    }
    Entity* self = Spawn(&PLAYER, hand, E_WOODLAND_FLASH);
    if (self == NULL || !Allocate(self, 2)) {
        return NULL;
    }
    self->flags |= FLAG_UNK_10000; // keep rising while enemies are frozen
    return self;
}

void EntityWoodlandFlash(Entity* self) {
    const unsigned hand = SpellHand(self);
    ET_Weapon* state = &self->ext.weapon;
    Primitive* glow = &g_PrimBuf[self->primIndex];
    Primitive* shield = glow->next;
    if (!SpellEquipped(hand)) {
        if (self->step == 1) {
            g_unkGraphicsStruct.unk28 = 0;
        }
        DestroyEntity(self);
        return;
    }

    switch (self->step) {
    case 0:
        PcSaturnWeapon_UploadWoodland(hand);
        Texture(glow, hand, 0, 2, 0);
        glow->priority = PLAYER.zPriority - 6;
        glow->drawMode = DRAW_HIDE;
        shield->priority = PLAYER.zPriority - 2;
        shield->drawMode = DRAW_HIDE;
        self->posY.i.hi -= 8;
        self->velocityX = self->facingLeft ? FIX(2) : -FIX(2);
        if (g_Player.unk48) {
            DestroyEntity(&g_Entities[E_WEAPON]);
            g_Player.unk48 = 0;
        }
        g_api.PlaySfx(SFX_ANIME_SWORD_C);
        g_unkGraphicsStruct.unk28 = 1;
        self->step++;
        return;
    case 1:
        DecelerateX(FIX(1.0 / 16));
        self->velocityY -= FIX(20.0 / 128);
        self->posX.val += self->velocityX;
        self->posY.val += self->velocityY;
        self->scaleX += 12;
        state->angSpd = self->scaleX * 40 / 256;
        if (self->scaleX >= 256) {
            self->scaleX = 256;
            state->angSpd = 40;
            state->lifetime = 8;
            Spawn(self, hand, E_WOODLAND_VINE);
            g_unkGraphicsStruct.unk28 = 0;
            self->step++;
        }
        break;
    case 2:
        if (--state->lifetime == 0) {
            state->lifetime = 16;
            self->step++;
        }
        break;
    case 3:
        glow->priority = (state->lifetime & 1) ? PLAYER.zPriority - 4 : 0x1BC;
        self->scaleX -= 16;
        if (--state->lifetime == 0) {
            state->lifetime = 32;
            g_api.PlaySfx(SFX_TRANSFORM_3X);
            self->step++;
        }
        break;
    case 4:
        state->angSpd += 8;
        if (--state->lifetime == 0) {
            DestroyEntity(self);
            return;
        }
        break;
    }

    SatAssetPart part;
    if (self->scaleX > 0 && PcSaturnWeapon_WoodlandPart(&part)) {
        const unsigned flip =
            (part.attributes & 0x30) ^ (self->facingLeft ? 0x10 : 0);
        const PcSaturnWeaponImage uv = Texture(
            shield, hand, part.image, (part.attributes >> 8) & 31, flip);
        const int w = uv.width * self->scaleX / 256;
        const int h = uv.height * self->scaleX / 256;
        const int cx = self->facingLeft ? -part.center_x : part.center_x;
        Quad(shield, self->posX.i.hi + cx * self->scaleX / 256 - w / 2,
             self->posY.i.hi + part.center_y * self->scaleX / 256 - h / 2, w,
             h);
        shield->drawMode = DRAW_DEFAULT;
    } else {
        shield->drawMode = DRAW_HIDE;
    }
    const int h = state->angSpd;
    const int w = h * 5 / 4;
    Quad(glow, self->posX.i.hi - w, self->posY.i.hi - h, 2 * w, 2 * h);
    glow->drawMode = g_Timer & 1 ? DRAW_HIDE : DRAW_TRANSP | DRAW_TPAGE;
}

static void VineHit(Entity* self) {
    if (!self->hitFlags) {
        return;
    }
    Entity* target = self->unkB8;
    if (LiveTarget(target)) {
        Entity* thorn = Spawn(target, SpellHand(self), E_WOODLAND_THORNS);
        if (thorn) {
            thorn->posX.i.hi += (rand() & 15) - 7;
            thorn->posY.i.hi += (rand() & 15) - 7;
        }
    }
    self->hitFlags = 0;
}

static void ScrollTrail(Entity* self) {
    ET_Weapon* state = &self->ext.weapon;
    const s16 x = g_Tilemap.scrollX.i.hi;
    const s16 y = g_Tilemap.scrollY.i.hi;
    const int dx = state->unk92 - x;
    const int dy = state->unk94 - y;
    if (dx || dy) {
        for (Primitive* p = &g_PrimBuf[self->primIndex]; p; p = p->next) {
            p->x0 += dx;
            p->x1 += dx;
            p->x2 += dx;
            p->x3 += dx;
            p->y0 += dy;
            p->y1 += dy;
            p->y2 += dy;
            p->y3 += dy;
        }
        state->unk92 = x;
        state->unk94 = y;
    }
}

void EntityWoodlandVine(Entity* self) {
    if (!SpellEquipped(SpellHand(self))) {
        DestroyEntity(self);
        return;
    }
    ET_Weapon* state = &self->ext.weapon;
    if (self->step == 0) {
        if (!Allocate(self, VINE_LINKS)) {
            return;
        }
        Primitive* p = &g_PrimBuf[self->primIndex];
        Quad(p, self->posX.i.hi, self->posY.i.hi, 0, 0);
        for (int i = 0; p; p = p->next, i++) {
            Texture(p, SpellHand(self), 10 + i % 6, 1, 0);
            p->priority = PLAYER.zPriority + 4;
            p->drawMode = DRAW_HIDE;
        }
        SetDamage(self, false);
        state->some_ent = func_80118970();
        const int angle =
            g_api.func_80118B18(self, state->some_ent, self->facingLeft);
        self->rotate = angle >= 0 ? angle - 0x200 + (rand() & 0x3FF) : 0;
        state->unk90 = self->primIndex;
        state->unk92 = g_Tilemap.scrollX.i.hi;
        state->unk94 = g_Tilemap.scrollY.i.hi;
        self->step++;
        return;
    }

    ScrollTrail(self);
    if (self->step == 1) {
        const int angle =
            g_api.func_80118B18(self, state->some_ent, self->facingLeft);
        if (angle >= 0) {
            self->rotate += self->rotate < angle ? 0x70 : -0x70;
        }
        Primitive* prev = &g_PrimBuf[state->unk90];
        Primitive* p = prev->next;
        if (!p || self->posX.i.hi < -32 - WIDE_X ||
            self->posX.i.hi > 288 + WIDE_X || self->posY.i.hi < -32 ||
            self->posY.i.hi > 272) {
            state->unk90 = self->primIndex;
            self->step++;
        } else {
            state->unk90 = p - g_PrimBuf;
            p->drawMode = DRAW_UNK02;
            p->x0 = prev->x3;
            p->y0 = prev->y3;
            p->x1 = prev->x2;
            p->y1 = prev->y2;
            const int a = self->rotate;
            self->posX.i.hi += (rcos(a) * 16) >> 12;
            self->posY.i.hi -= (rsin(a) * 16) >> 12;
            p->x3 = self->posX.i.hi + ((rcos(a - 0x400) * 8) >> 12);
            p->y3 = self->posY.i.hi - ((rsin(a - 0x400) * 8) >> 12);
            p->x2 = self->posX.i.hi + ((rcos(a + 0x400) * 8) >> 12);
            p->y2 = self->posY.i.hi - ((rsin(a + 0x400) * 8) >> 12);
        }
    } else {
        if (state->unk90 < 0) {
            DestroyEntity(self);
            return;
        }
        Primitive* p = &g_PrimBuf[state->unk90];
        if (p != &g_PrimBuf[self->primIndex] && (p->drawMode & DRAW_HIDE)) {
            DestroyEntity(self);
            return;
        }
        p->drawMode |= DRAW_HIDE;
        state->unk90 = p->next ? p->next - g_PrimBuf : -1;
    }
    VineHit(self);
}

void EntityWoodlandThorns(Entity* self) {
    if (!SpellEquipped(SpellHand(self))) {
        DestroyEntity(self);
        return;
    }
    ET_Weapon* state = &self->ext.weapon;
    if (self->step == 0) {
        if (!Allocate(self, 1)) {
            return;
        }
        Primitive* p = &g_PrimBuf[self->primIndex];
        Texture(p, SpellHand(self), 3, 1, 0);
        p->priority = 0xC1;
        p->drawMode = DRAW_UNK02;
        SetDamage(self, true);
        self->step++;
    }
    if (self->step == 1) {
        if (state->some_ent) {
            if (LiveTarget(state->some_ent) &&
                state->some_ent->entityId == state->unk92) {
                self->posX = state->some_ent->posX;
                self->posY = state->some_ent->posY;
            } else {
                self->step++;
            }
        }
        if (self->hitFlags) {
            self->hitboxWidth = self->hitboxHeight = 2;
            if (state->angle < 3 && LiveTarget(self->unkB8)) {
                state->some_ent = self->unkB8;
                state->unk92 = self->unkB8->entityId;
                state->angle++;
            } else {
                self->step++;
            }
            self->hitFlags = 0;
        } else {
            const unsigned t = g_Timer >> 3;
            state->angSpd = t & 4 ? 23 - (t & 7) : 19 + (t & 7);
            if (++self->step_s > 160) {
                self->step++;
            }
        }
    } else if (--state->angSpd <= 0) {
        DestroyEntity(self);
        return;
    }
    const int size = state->angSpd;
    Quad(&g_PrimBuf[self->primIndex], self->posX.i.hi - size,
         self->posY.i.hi - size, size * 2, size * 2);
}
#endif
