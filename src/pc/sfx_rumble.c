// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sfx_rumble.h"
#include "types.h"
#include "sfx_rumble_table.h"

SfxRumbleClass SfxRumble_ClassOf(unsigned id) {
    if (id < SFX_RUMBLE_FIRST || id > SFX_RUMBLE_LAST) {
        return SFX_RUMBLE_NONE;
    }
    return s_SfxRumbleClasses[id - SFX_RUMBLE_FIRST];
}
