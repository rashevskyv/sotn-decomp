// SPDX-License-Identifier: AGPL-3.0-or-later
// no_pause.h: who freezes, who ends the freeze, who waits for its turn, and
// what a room change does to the words.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "game.h"
#include "no_pause.h"

int g_NoPause;
unkGraphicsStruct g_unkGraphicsStruct;

static void Banner(Entity* e) { (void)e; }

int main(void) {
    static Entity e[3];
    Entity* self = &e[2];
    self->pfnUpdate = Banner;
    self->posX.i.hi = 200;
    self->posY.i.hi = 90;

    // off: the PS1 freeze and its end, and the words move as on PS1
    NoPause_Start(self);
    NoPause_SetFreeze(self, 3);
    assert(g_unkGraphicsStruct.unk28 == 3);
    g_NoPause = 1; // the setting changes: the freeze still ends
    NoPause_SetFreeze(self, 0);
    assert(g_unkGraphicsStruct.unk28 == 0);
    self->posX.i.hi = 10;
    NoPause_Hold(self);
    assert(self->posX.i.hi == 10);

    // on: no freeze, and the end of a banner keeps a spell's freeze
    self->posX.i.hi = 200;
    NoPause_Start(self);
    NoPause_SetFreeze(self, 3);
    assert(g_unkGraphicsStruct.unk28 == 0);
    g_NoPause = 0; // the setting changes: still no freeze
    NoPause_SetFreeze(self, 3);
    assert(g_unkGraphicsStruct.unk28 == 0);
    g_NoPause = 1;
    g_unkGraphicsStruct.unk28 = 1;
    NoPause_SetFreeze(self, 0);
    assert(g_unkGraphicsStruct.unk28 == 1);

    // a room change moves the entity: the words go back
    self->posX.i.hi = -44;
    self->posY.i.hi = 300;
    NoPause_Hold(self);
    assert(self->posX.i.hi == 200 && self->posY.i.hi == 90);

    // turns: alone, beside a waiting banner, beside a running one
    assert(!NoPause_BannerWaits(self, e, e + 3));
    e[0].pfnUpdate = Banner;
    assert(!NoPause_BannerWaits(self, e, e + 3));
    assert(!self->flags);
    e[0].step = 1;
    assert(NoPause_BannerWaits(self, e, e + 3));
    assert(self->flags & FLAG_UNK_20000);    // a room change keeps it
    assert(!(self->flags & FLAG_HAS_PRIMS)); // it has none to free yet
    g_NoPause = 0;
    assert(!NoPause_BannerWaits(self, e, e + 3));

    puts("no_pause ok");
    return 0;
}
