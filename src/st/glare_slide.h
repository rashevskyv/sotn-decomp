// SPDX-License-Identifier: AGPL-3.0-or-later
// Marble Gallery clock glass glare: slides a little against the camera.
// The glare entities are EntityBackgroundBlock params 8-11, 14, 15, 18.
#ifndef GLARE_SLIDE_H
#define GLARE_SLIDE_H
#ifdef PLATFORM_PSYZ
#define IS_GLARE(p) ((p) < 19 && ((0x4CF00 >> (p)) & 1))
// base = world X saved at spawn; unk78 holds it
static void GlareSlide(Entity* self) {
    static const s8 wobble[4] = {0, 1, 0, -1};
    s32 sx = self->unk78 - g_Tilemap.scrollX.i.hi; // clock X on screen
    s32 off = ((sx - 128) * 3) >> 7;               // about 6 px per 256 px
    if (off < -6) {
        off = -6;
    } else if (off > 6) {
        off = 6;
    }
    self->posX.i.hi = sx + off + wobble[(g_GameTimer >> 6) & 3];
}
#endif
#endif
