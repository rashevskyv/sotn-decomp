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
    const Entity* self, const Entity* first, const Entity* end) {
    if (!g_NoPause) {
        return 0;
    }
    for (const Entity* e = first; e < end; e++) {
        if (e != self && e->step && e->pfnUpdate == self->pfnUpdate) {
            return 1;
        }
    }
    return 0;
}

// self->step_s: this banner began the freeze, so only it ends the freeze. A
// spell or a cutscene can own unk28 when a banner without a freeze ends.
static inline void NoPause_Freeze(Entity* self) {
    if (!g_NoPause) {
        g_unkGraphicsStruct.unk28 = 3;
        self->step_s = 1;
    }
}

static inline void NoPause_Thaw(const Entity* self) {
    if (self->step_s) {
        g_unkGraphicsStruct.unk28 = 0;
    }
}

#endif
