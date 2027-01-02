// SPDX-License-Identifier: AGPL-3.0-or-later
// no_pause.h: who freezes, who ends the freeze, and who waits for its turn.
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

    // off: the PS1 freeze, and the banner that froze ends it
    NoPause_Freeze(self);
    assert(g_unkGraphicsStruct.unk28 == 3);
    NoPause_Thaw(self);
    assert(g_unkGraphicsStruct.unk28 == 0);

    // the setting changes while a banner holds the freeze: it still ends it
    NoPause_Freeze(self);
    g_NoPause = 1;
    NoPause_Thaw(self);
    assert(g_unkGraphicsStruct.unk28 == 0);

    // on: no freeze, and the end of a banner keeps a spell's freeze
    self->step_s = 0;
    NoPause_Freeze(self);
    assert(g_unkGraphicsStruct.unk28 == 0);
    g_unkGraphicsStruct.unk28 = 1;
    NoPause_Thaw(self);
    assert(g_unkGraphicsStruct.unk28 == 1);

    // turns: alone, beside a waiting banner, beside a running one
    assert(!NoPause_BannerWaits(self, e, e + 3));
    e[0].pfnUpdate = Banner;
    assert(!NoPause_BannerWaits(self, e, e + 3));
    e[0].step = 1;
    assert(NoPause_BannerWaits(self, e, e + 3));
    g_NoPause = 0;
    assert(!NoPause_BannerWaits(self, e, e + 3));

    puts("no_pause ok");
    return 0;
}
