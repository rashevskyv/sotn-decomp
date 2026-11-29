// SPDX-License-Identifier: AGPL-3.0-or-later
// Run with address and undefined-behavior sanitizers. See the C45 report.
#include "dra.h"
#include "stage.h"
#include <assert.h>
#include <string.h>

Primitive g_PrimBuf[MAX_PRIM_COUNT];
Entity g_Entities[TOTAL_ENTITY_COUNT];
EInit g_EInitDamageNum;
u16 g_eDamageDisplayClut[8];
GameApi g_api;

s16 AllocPrimitivesReverse(u8 type, s32 count);

// The damage display only needs the initialization and destruction callbacks.
void InitializeEntity(u16 init[]) {}
void DestroyEntity(Entity* self) {
    assert(!(self->flags & FLAG_HAS_PRIMS));
    memset(self, 0, sizeof(*self));
}

static s16 AllocForOverlay(PrimitiveType type, s32 count) {
    return AllocPrimitives(type, count);
}

#include "../st/entity_damage_display.h"

int main(void) {
    Entity damage = {.params = 42};
    static Primitive occupied[MAX_PRIM_COUNT];

    g_api.AllocPrimitives = AllocForOverlay;
    for (s32 i = 0; i < MAX_PRIM_COUNT; i++) {
        g_PrimBuf[i].type = PRIM_TILE;
    }
    memcpy(occupied, g_PrimBuf, sizeof(occupied));

    assert(AllocPrimitivesReverse(PRIM_GT4, 1) == -1);
    for (s32 i = 0; i < 10; i++) {
        EntityDamageDisplay(&damage);
        assert(!(damage.flags & FLAG_HAS_PRIMS));
        assert(damage.step == 0);
    }
    assert(damage.params == 0);
    assert(memcmp(occupied, g_PrimBuf, sizeof(occupied)) == 0);

    // A partial reverse allocation must return the free slot to the pool.
    g_PrimBuf[0].type = PRIM_NONE;
    assert(AllocPrimitivesReverse(PRIM_GT4, 2) == -1);
    assert(g_PrimBuf[0].type == PRIM_NONE);

    // Index zero is a valid allocation for both the allocator and its caller.
    assert(AllocPrimitivesReverse(PRIM_GT4, 1) == 0);
    FreePrimitives(0);
    damage.params = 7;
    EntityDamageDisplay(&damage);
    assert(damage.flags & FLAG_HAS_PRIMS);
    assert(damage.primIndex == 0);
    assert(damage.step == 1);
    FreePrimitives(damage.primIndex);
    return 0;
}
