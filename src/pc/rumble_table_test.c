// SPDX-License-Identifier: AGPL-3.0-or-later
// Host test of the rumble tables of sfx_rumble.c (the generated
// sfx_rumble_table.h): every texture byte decodes to a known row and burst,
// every tap train fits the 64 frames of its mask, and the hum mode
// (rumble_texture 0) does not depend on the texture bytes.
// It includes sfx_rumble.c to reach the static tables.
// Build: cc -std=c99 -Iinclude src/pc/rumble_table_test.c
//        src/pc/sound_settings.c -lm
#include "sfx_rumble.c"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#define IDS (SFX_RUMBLE_LAST - SFX_RUMBLE_FIRST + 1)
#define HITS ((int)(sizeof(s_SfxRumbleHits) / sizeof(*s_SfxRumbleHits)))

// the hum of one sound, 90 frames at the default min 1 %, max 7 %
static void Hum(unsigned id, float* motors) {
    HapticValue out[2];
    int f;

    SfxRumble_Clear();
    SfxRumble_SetListener(0, 0);
    SfxRumble_OnPlay(id, 127, 128, 120, 128, 120, 0, SFX_RUMBLE_OTHER);
    for (f = 0; f < 90; f++) {
        SfxRumble_Frame(out, .01f, .07f);
        motors[f * 4 + 0] = out[0].amp_low;
        motors[f * 4 + 1] = out[0].amp_high;
        motors[f * 4 + 2] = out[1].amp_low;
        motors[f * 4 + 3] = out[1].amp_high;
    }
}

int main(void) {
    static float ref[90 * 4], got[90 * 4];
    unsigned id, i, k, f, taps = 0, rows[TEX_ROWS] = {0};
    int first[SFX_RUMBLE_CLASSES];

    // the tables cover the whole id range, nothing past it
    assert(sizeof(s_SfxRumbleClasses) == IDS);
    assert(sizeof(s_SfxRumbleTex) == IDS);

    for (id = SFX_RUMBLE_FIRST; id <= SFX_RUMBLE_LAST; id++) {
        const unsigned byte = s_SfxRumbleTex[id - SFX_RUMBLE_FIRST];
        const unsigned row = byte & 15, burst = byte >> 4;

        assert(SfxRumble_TextureOf(id) == byte);
        assert((unsigned)s_SfxRumbleClasses[id - SFX_RUMBLE_FIRST] <
               SFX_RUMBLE_CLASSES);
        assert(row < TEX_ROWS);
        // a sound with no rumble class has no row, and the other way round
        assert((SfxRumble_ClassOf(id) == SFX_RUMBLE_NONE) == (byte == 0));
        // a burst needs a row; a tap is one pass: no burst
        assert(row || !burst);
        if (row == TEX_TAP_LOW || row == TEX_TAP_HIGH) {
            assert(!burst);
        }
        rows[row]++;
    }
    // each row is defined and fits its frame mask
    for (i = 0; i < TEX_ROWS; i++) {
        const Texture* t = &s_Textures[i];
        assert(t->len >= 1 && t->len <= 16);
        assert(t->on && !(t->on >> t->len));
        assert(!(t->strong & ~t->on));
        assert(t->amp > 0 && t->amp <= 1 && t->weak >= 0 && t->weak <= 1);
        assert(t->fall > 0 && t->fall <= 1);
    }

    // the tap trains: sound ids in the table with a tap row, ascending (so
    // one id has one train), taps inside the 64 frames of the mask
    assert(HITS > 0);
    for (i = 0; i < (unsigned)HITS; i++) {
        const unsigned h = s_SfxRumbleHits[i].id;
        const u64 on = s_SfxRumbleHits[i].on, weak = s_SfxRumbleHits[i].weak;
        const unsigned row = SfxRumble_TextureOf(h) & 15;
        unsigned last = 0;

        assert(h >= SFX_RUMBLE_FIRST && h <= SFX_RUMBLE_LAST);
        assert(i == 0 || h > s_SfxRumbleHits[i - 1].id);
        assert(row == TEX_TAP_LOW || row == TEX_TAP_HIGH);
        assert(on);
        assert(!(weak & ~on)); // a weak tap is a tap
        for (k = 0; k < 64; k++) {
            if (on >> k & 1) {
                last = k;
                taps++;
            }
        }
        // the slot ends at the last tap + the row length: still in the mask
        assert(last + s_Textures[row].len <= 64);
    }

    // hum mode: the texture bytes are not read. Every sound of a class hums
    // like the first sound of that class, with the tap trains too.
    SfxRumble_SetTexture(0);
    for (i = 0; i < SFX_RUMBLE_CLASSES; i++) {
        first[i] = -1;
    }
    for (id = SFX_RUMBLE_FIRST; id <= SFX_RUMBLE_LAST; id++) {
        const SfxRumbleClass c = SfxRumble_ClassOf(id);
        if (c == SFX_RUMBLE_NONE) {
            continue;
        }
        if (first[c] < 0) {
            first[c] = (int)id;
            Hum(id, ref);
            for (f = 0; f < 90 * 4; f++) {
                assert(ref[f] >= 0 && ref[f] <= 1 && ref[f] == ref[f]);
            }
            continue;
        }
        Hum((unsigned)first[c], ref);
        Hum(id, got);
        assert(!memcmp(ref, got, sizeof(ref)));
    }
    // a class sounds in the hum, and a sound with no class never does
    Hum(0x678, got); // HIT
    for (f = 0, k = 0; f < 90 * 4; f++) {
        k += got[f] > 0;
    }
    assert(k);
    Hum(0x600 + 0x33, got); // a NONE id
    for (f = 0; f < 90 * 4; f++) {
        assert(got[f] == 0);
    }

    // texture mode: every sound with a row ends on its own (no stuck motor)
    SfxRumble_SetTexture(1);
    for (id = SFX_RUMBLE_FIRST; id <= SFX_RUMBLE_LAST; id++) {
        HapticValue out[2];
        if (SfxRumble_ClassOf(id) == SFX_RUMBLE_NONE) {
            continue;
        }
        SfxRumble_Clear();
        SfxRumble_OnPlay(id, 127, 128, 120, 128, 120, 0, SFX_RUMBLE_OTHER);
        for (f = 0; f < 400; f++) {
            SfxRumble_Frame(out, .01f, .07f);
            assert(out[0].amp_low >= 0 && out[0].amp_low <= 1);
            assert(out[0].amp_high >= 0 && out[0].amp_high <= 1);
            assert(out[1].amp_low >= 0 && out[1].amp_low <= 1);
            assert(out[1].amp_high >= 0 && out[1].amp_high <= 1);
        }
        assert(out[0].amp_low == 0 && out[0].amp_high == 0 &&
               out[1].amp_low == 0 && out[1].amp_high == 0);
    }
    SfxRumble_SetTexture(0);
    SfxRumble_Clear();
    printf("rumble tables: %u ids, %d tap trains (%u taps), rows", IDS, HITS,
           taps);
    for (i = 0; i < TEX_ROWS; i++) {
        printf(" %u", rows[i]);
    }
    puts("");
    return 0;
}
