// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sfx_rumble.h"
#undef NDEBUG
#include <assert.h>
#include <limits.h>
#include <stdio.h>

int main(void) {
    static const char* const classNames[] = {
        "NONE",          "SWING",       "HIT",      "CLANG",     "BREAK_SMALL",
        "EXPLODE_SMALL", "EXPLODE_BIG", "FIRE",     "ELECTRIC",  "STOMP_SOFT",
        "STOMP_HARD",    "DOOR",        "RUBBLE",   "MAGIC",     "WING",
        "PICKUP",        "LEVEL_UP",    "BOSS_BIG", "BOSS_HURT", "PLAYER_HURT",
    };
    unsigned counts[SFX_RUMBLE_PLAYER_HURT + 1] = {0};

    assert(SfxRumble_ClassOf(0x60C) == SFX_RUMBLE_SWING);
    assert(SfxRumble_ClassOf(0x678) == SFX_RUMBLE_HIT);
    assert(SfxRumble_ClassOf(0x705) == SFX_RUMBLE_HIT);
    assert(SfxRumble_ClassOf(0x634) == SFX_RUMBLE_BREAK_SMALL);
    assert(SfxRumble_ClassOf(0x655) == SFX_RUMBLE_EXPLODE_BIG);
    assert(SfxRumble_ClassOf(0x647) == SFX_RUMBLE_STOMP_HARD);
    assert(SfxRumble_ClassOf(0x642) == SFX_RUMBLE_DOOR);
    assert(SfxRumble_ClassOf(0x67A) == SFX_RUMBLE_PICKUP);
    assert(SfxRumble_ClassOf(0x687) == SFX_RUMBLE_LEVEL_UP);
    assert(SfxRumble_ClassOf(0x70B) == SFX_RUMBLE_BOSS_HURT);
    assert(SfxRumble_ClassOf(0x633) == SFX_RUMBLE_NONE);
    assert(SfxRumble_ClassOf(0x6E7) == SFX_RUMBLE_NONE);
    assert(SfxRumble_ClassOf(0x797) == SFX_RUMBLE_NONE);
    assert(SfxRumble_ClassOf(0x30F) == SFX_RUMBLE_NONE);

    assert(SfxRumble_ClassOf(0x67E) == SFX_RUMBLE_BREAK_SMALL);
    assert(SfxRumble_ClassOf(0x69B) == SFX_RUMBLE_WING);
    assert(SfxRumble_ClassOf(0x6E3) == SFX_RUMBLE_EXPLODE_SMALL);
    assert(SfxRumble_ClassOf(0x8F7) == SfxRumble_ClassOf(0x653));
    assert(SfxRumble_ClassOf(0x8FE) == SFX_RUMBLE_SWING);
    assert(SfxRumble_ClassOf(0x8F6) == SFX_RUMBLE_NONE);
    assert(SfxRumble_ClassOf(0x916) == SFX_RUMBLE_NONE);
    assert(SfxRumble_ClassOf(0x917) == SFX_RUMBLE_NONE);
    assert(SfxRumble_ClassOf(UINT_MAX) == SFX_RUMBLE_NONE);

    for (unsigned id = 0x600; id <= 0x916; id++) {
        SfxRumbleClass cls = SfxRumble_ClassOf(id);
        assert((unsigned)cls < sizeof(counts) / sizeof(counts[0]));
        counts[cls]++;
    }
    for (unsigned cls = 0; cls < sizeof(counts) / sizeof(counts[0]); cls++) {
        printf("%s%s=%u", cls ? " " : "", classNames[cls], counts[cls]);
    }
    puts("");
    return 0;
}
