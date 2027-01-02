// SPDX-License-Identifier: AGPL-3.0-or-later
// The "no_pause" setting: the Life Max Up, Heart Max Up, level and relic words
// (EntityLevelUpAnimation, src/dra/7E4BC.c) show without the freeze. Include
// after game.h.
#ifndef NO_PAUSE_H
#define NO_PAUSE_H

extern int g_NoPause; // ini_keys.h

// Without the freeze a second banner can start on top of the first one, and
// both share D_80138090 and D_800AE190: a new one waits in step 0 for its turn.
static inline int NoPause_BannerWaits(
    Entity* self, const Entity* first, const Entity* end) {
    if (!g_NoPause) {
        return 0;
    }
    for (const Entity* e = first; e < end; e++) {
        if (e != self && e->step && e->pfnUpdate == self->pfnUpdate) {
            // as a running banner: a room change must not destroy it
            self->flags =
                FLAG_KEEP_ALIVE_OFFCAMERA | FLAG_UNK_20000 | FLAG_UNK_10000;
            return 1;
        }
    }
    return 0;
}

// self->step_s: this banner runs without the freeze to its end, also when the
// setting changes. unk86 and unk88: its place on the screen.
static inline void NoPause_Start(Entity* self) {
    if (g_NoPause) {
        self->step_s = 1;
        self->ext.factory.unk86 = self->posX.i.hi;
        self->ext.factory.unk88 = self->posY.i.hi;
    }
}

// A room change moves the FLAG_UNK_20000 entities with the player, from one
// side of the screen to the other: the words go back to their place.
static inline void NoPause_Hold(Entity* self) {
    if (self->step_s) {
        self->posX.i.hi = self->ext.factory.unk86;
        self->posY.i.hi = self->ext.factory.unk88;
    }
}

// A spell or a cutscene can own unk28 while a banner without a freeze runs.
static inline void NoPause_SetFreeze(const Entity* self, int freeze) {
    if (!self->step_s) {
        g_unkGraphicsStruct.unk28 = freeze;
    }
}

#endif
