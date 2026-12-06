// SPDX-License-Identifier: AGPL-3.0-or-later
#ifdef PLATFORM_PSYZ
#include "saturn_weapon_pc.h"
#include "pc.h"

#include <string.h>

#define WEAPON_PRG SOTN_DATA_DIR "/SATURN/WEAPON0.PRG"
#define WEAPON_CHR SOTN_DATA_DIR "/SATURN/WEAPON0.CHR"

static bool pack_image(const SatAssetImage* image, u32* atlas, unsigned stride,
                       unsigned u, unsigned v) {
    for (unsigned y = 0; y < image->height; ++y) {
        u8 row[SAT_WEAPON_WIDTH];
        if (SatAsset_DecodeRow(image, y, row, sizeof(row)) != SAT_ASSET_OK) {
            return false;
        }
        for (unsigned x = 0; x < image->width; ++x) {
            const unsigned pixel = (v + y) * stride + u + x;
            atlas[pixel / 8] |= (u32)row[x] << (pixel % 8 * 4);
        }
    }
    return true;
}

static void pack_palette(
    const SatAsset* asset, size_t bank, u32* words, bool translucent) {
    for (size_t pair = 0; pair < 8; ++pair) {
        u32 word = 0;
        for (unsigned half = 0; half < 2; ++half) {
            SatAssetColor color;
            SatAsset_GetColor(asset, bank, pair * 2 + half, &color);
            u16 rgb = color.rgba8[0] >> 3 | (color.rgba8[1] >> 3) << 5 |
                      (color.rgba8[2] >> 3) << 10;
            // PSX reserves word zero for transparency, including black.
            if (color.rgba8[3]) {
                word |= (u32)(rgb | (translucent || !rgb ? 0x8000 : 0))
                        << (16 * half);
            }
        }
        words[pair] = word;
    }
}

static bool pack_images(const SatAsset* asset, PcSaturnWeaponImage* images,
                        u32* pixels, unsigned width, unsigned height) {
    unsigned u = 0, v = 0, row_height = 0;
    for (size_t i = 0; i < asset->image_count; ++i) {
        SatAssetImage image;
        SatAsset_GetImage(asset, i, &image);
        if (image.width > width || image.height > height) {
            return false;
        }
        if (u + image.width > width) {
            u = 0;
            v += row_height;
            row_height = 0;
        }
        if (v + image.height > height) {
            return false;
        }
        images[i] = (PcSaturnWeaponImage){u, v, image.width, image.height};
        if (!pack_image(&image, pixels, width, u, v)) {
            return false;
        }
        u += image.width;
        if (image.height > row_height) {
            row_height = image.height;
        }
    }
    return true;
}

static bool pack_atlas(PcSaturnWeapon* weapon) {
    const SatAsset* asset = &weapon->asset;
    if (asset->image_count > SAT_WEAPON_IMAGES ||
        asset->palette_count > N_WEAPON_PAL) {
        return false;
    }
    memset(weapon->atlas, 0, sizeof(weapon->atlas));
    if (!pack_images(asset, weapon->images, weapon->atlas, SAT_WEAPON_WIDTH,
                     SAT_WEAPON_HEIGHT)) {
        return false;
    }
    for (size_t bank = 0; bank < asset->palette_count; ++bank) {
        pack_palette(asset, bank, weapon->palettes[bank], false);
    }
    return true;
}

bool PcSaturnWeapon_Load(PcSaturnWeapon* weapon, unsigned slot, uint32_t frames,
                         size_t frame_count) {
    weapon->ready = false;
    if (slot >= SAT_WEAPON_SLOT_COUNT || !Io_FileExists(WEAPON_PRG) ||
        !Io_FileExists(WEAPON_CHR)) {
        return false;
    }
    if (FileReadToBuf(WEAPON_PRG, weapon->prg, slot * SAT_WEAPON_PRG_SLOT_SIZE,
                      sizeof(weapon->prg)) != sizeof(weapon->prg) ||
        FileReadToBuf(WEAPON_CHR, weapon->chr, slot * SAT_WEAPON_CHR_SLOT_SIZE,
                      sizeof(weapon->chr)) != sizeof(weapon->chr)) {
        return false;
    }
    SatAssetSource source = {
        .prg = {weapon->prg, sizeof(weapon->prg)},
        .chr = {weapon->chr, sizeof(weapon->chr)},
        .prg_base = SAT_WEAPON0_PRG_BASE,
        .frame_table_address = frames,
        .frame_count = frame_count,
        .bpp = 4,
    };
    weapon->ready =
        SatAsset_WeaponResource(source.prg, source.prg_base, 0,
                                &source.resource_address) == SAT_ASSET_OK &&
        SatAsset_Open(&source, &weapon->asset) == SAT_ASSET_OK &&
        pack_atlas(weapon);
    return weapon->ready;
}

static RECT atlas_rect(unsigned hand) {
    // The stock weapon page's upper and lower halves from HandleWeaponChr.
    return (RECT){0x240, 0x100 + hand * SAT_WEAPON_HEIGHT, SAT_WEAPON_WIDTH / 4,
                  SAT_WEAPON_HEIGHT};
}

static RECT palette_rect(unsigned hand, size_t bank) {
    const unsigned id = 0x10 + hand * N_WEAPON_PAL + bank;
    // The 0x100..0x1FF CLUT group, laid out by func_800EAD7C.
    return (RECT){(id % 16) * 16, 0xF0 + id / 16, 16, 1};
}

bool PcSaturnWeapon_Upload(const PcSaturnWeapon* weapon, unsigned hand) {
    if (!weapon->ready || hand >= 2) {
        return false;
    }
    RECT r = atlas_rect(hand);
    LoadImage(&r, (u_long*)weapon->atlas);
    for (size_t bank = 0; bank < weapon->asset.palette_count; ++bank) {
        r = palette_rect(hand, bank);
        LoadImage(&r, (u_long*)weapon->palettes[bank]);
    }
    return true;
}

bool PcSaturnWeapon_GetTexture(
    const PcSaturnWeapon* weapon, unsigned hand, size_t image, size_t bank,
    PcSaturnWeaponTexture* texture) {
    if (!weapon->ready || hand >= 2 || image >= weapon->asset.image_count ||
        bank >= weapon->asset.palette_count) {
        return false;
    }
    const RECT page = atlas_rect(hand);
    const RECT palette = palette_rect(hand, bank);
    texture->uv = weapon->images[image];
    texture->uv.v += hand * SAT_WEAPON_HEIGHT;
    texture->tpage = GetTPage(0, 0, page.x, page.y);
    texture->clut = GetClut(palette.x, palette.y);
    return true;
}
// Both stock Leather Shield pages leave u >= 80 empty. Keep their sprites
// and spell usable and put the Saturn art in that strip of the equipped hand.
enum {
    WOODLAND_U = 80,
    WOODLAND_WIDTH = SAT_WEAPON_WIDTH - WOODLAND_U,
    WOODLAND_HEIGHT = 120,
    WOODLAND_FLASH_Y = 64,
    WOODLAND_BANK = N_WEAPON_PAL - 3,
};

static PcSaturnWeapon woodland;
static PcSaturnWeaponImage woodland_flash;
static u32 woodland_pixels[WOODLAND_WIDTH * WOODLAND_HEIGHT / 8];
static u32 woodland_flash_palette[8];

static u32 fingerprint(const u8* bytes, size_t size) {
    u32 hash = 0x811C9DC5;
    for (size_t i = 0; i < size; i++) {
        hash = (hash ^ bytes[i]) * 0x01000193;
    }
    return hash;
}

bool PcSaturnWeapon_PrepareWoodland(void) {
    static bool attempted;
    if (attempted) {
        return woodland.ready;
    }
    attempted = true;
    bool loaded = PcSaturnWeapon_Load(&woodland, 61, 0x060D76BC, 66);
    woodland.ready = false;
    if (!loaded ||
        fingerprint(woodland.prg, sizeof(woodland.prg)) != 0x24A16563 ||
        fingerprint(woodland.chr, sizeof(woodland.chr)) != 0xB8315068) {
        return false;
    }
    if (!pack_images(&woodland.asset, woodland.images, woodland_pixels,
                     WOODLAND_WIDTH, WOODLAND_FLASH_Y)) {
        return false;
    }

    // Resource 7: the PRG span covers the palette, image table and descriptor.
    // CHR offsets in its image table are relative to the resource's first
    // pixel.
    const char* prgPath = SOTN_DATA_DIR "/SATURN/ALUCARD.PRG";
    const char* chrPath = SOTN_DATA_DIR "/SATURN/ALC_W.CHR";
    u8 prg[0x818], chr[0x2020];
    if (!Io_FileExists(prgPath) || !Io_FileExists(chrPath) ||
        FileReadToBuf(prgPath, prg, 0x26640, sizeof(prg)) != sizeof(prg) ||
        FileReadToBuf(chrPath, chr, 0x2AA0, sizeof(chr)) != sizeof(chr) ||
        fingerprint(prg, sizeof(prg)) != 0xC1355B99 ||
        fingerprint(chr, sizeof(chr)) != 0x85ECA1FD) {
        return false;
    }
    const SatAssetSource source = {
        .prg = {prg, sizeof(prg)},
        .chr = {chr, sizeof(chr)},
        .prg_base = 0x060CB640,
        .resource_address = 0x060CBE4C,
        .bpp = 4,
    };
    SatAsset asset;
    SatAssetImage image;
    if (SatAsset_Open(&source, &asset) != SAT_ASSET_OK ||
        SatAsset_GetImage(&asset, 1, &image) != SAT_ASSET_OK ||
        image.width > WOODLAND_WIDTH ||
        image.height > WOODLAND_HEIGHT - WOODLAND_FLASH_Y ||
        !pack_image(
            &image, woodland_pixels, WOODLAND_WIDTH, 0, WOODLAND_FLASH_Y)) {
        return false;
    }
    pack_palette(&asset, 0, woodland_flash_palette, true);
    woodland_flash =
        (PcSaturnWeaponImage){0, WOODLAND_FLASH_Y, image.width, image.height};
    woodland.ready = true;
    return true;
}

void PcSaturnWeapon_UploadWoodland(unsigned hand) {
    RECT r = atlas_rect(hand);
    r.x += WOODLAND_U / 4;
    r.w = WOODLAND_WIDTH / 4;
    r.h = WOODLAND_HEIGHT;
    LoadImage(&r, (u_long*)woodland_pixels);
    for (unsigned bank = 0; bank < 3; bank++) {
        const u32* words =
            bank < 2 ? woodland.palettes[bank] : woodland_flash_palette;
        unsigned offset = 0x10 + hand * N_WEAPON_PAL + WOODLAND_BANK + bank;
        memcpy(&g_Clut[1][offset * 16], words, sizeof(woodland_flash_palette));
        r = palette_rect(hand, WOODLAND_BANK + bank);
        LoadImage(&r, (u_long*)words);
    }
}

bool PcSaturnWeapon_WoodlandTexture(
    unsigned hand, unsigned image, unsigned bank,
    PcSaturnWeaponTexture* texture) {
    if (bank == 2) {
        if (!woodland.ready || hand >= 2) {
            return false;
        }
        const RECT page = atlas_rect(hand);
        texture->uv = woodland_flash;
        texture->uv.v += hand * SAT_WEAPON_HEIGHT;
        texture->tpage = GetTPage(0, 0, page.x, page.y);
    } else if (
        !PcSaturnWeapon_GetTexture(&woodland, hand, image, bank, texture)) {
        return false;
    }
    texture->uv.u += WOODLAND_U;
    // These are CPU primitives: clut is an index into g_ClutIds.
    texture->clut = 0x110 + hand * N_WEAPON_PAL + WOODLAND_BANK + bank;
    return true;
}

bool PcSaturnWeapon_WoodlandPart(SatAssetPart* part) {
    return SatAsset_GetPart(&woodland.asset, 0x3E, 0, part) == SAT_ASSET_OK;
}
#endif

#if defined(PLATFORM_PSYZ) && !defined(NDEBUG)
#include <stdlib.h>

static bool dump_preview(FILE* file, const u32* page, const u32* palette) {
    u8 row[SAT_WEAPON_WIDTH][4];
    for (unsigned y = 0; y < SAT_WEAPON_HEIGHT; ++y) {
        for (unsigned x = 0; x < SAT_WEAPON_WIDTH; ++x) {
            const unsigned pos = y * SAT_WEAPON_WIDTH + x;
            const unsigned index = page[pos / 8] >> (pos % 8 * 4) & 15;
            const u16 color = palette[index / 2] >> (index % 2 * 16);
            for (unsigned c = 0; c < 3; ++c) {
                const unsigned channel = color >> (c * 5) & 31;
                row[x][c] = channel << 3 | channel >> 2;
            }
            row[x][3] = index ? 255 : 0;
        }
        if (fwrite(row, 1, sizeof(row), file) != sizeof(row)) {
            return false;
        }
    }
    return true;
}

static bool probe_hand(
    const PcSaturnWeapon* weapon, unsigned hand, FILE* dump) {
    static u32 saved[sizeof(weapon->atlas) / sizeof(u32)];
    static u32 actual[sizeof(weapon->atlas) / sizeof(u32)];
    u32 saved_palettes[2][8];
    u32 palettes[2][8];
    RECT page = atlas_rect(hand);
    StoreImage(&page, (u_long*)saved);
    for (unsigned bank = 0; bank < 2; ++bank) {
        RECT r = palette_rect(hand, bank);
        StoreImage(&r, (u_long*)saved_palettes[bank]);
    }
    DrawSync(0);

    // Simulate a lost page, then use the normal upload entry point to restore
    // it.
    ClearImage(&page, 0, 0, 0);
    bool ok = PcSaturnWeapon_Upload(weapon, hand);
    StoreImage(&page, (u_long*)actual);
    for (unsigned bank = 0; bank < 2; ++bank) {
        RECT r = palette_rect(hand, bank);
        StoreImage(&r, (u_long*)palettes[bank]);
    }
    DrawSync(0);
    ok = ok && memcmp(actual, weapon->atlas, sizeof(actual)) == 0;
    for (unsigned bank = 0; bank < 2; ++bank) {
        RECT r = palette_rect(hand, bank);
        ok = ok && memcmp(palettes[bank], weapon->palettes[bank],
                          sizeof(palettes[bank])) == 0;
        LoadImage(&r, (u_long*)saved_palettes[bank]);
    }
    LoadImage(&page, (u_long*)saved);
    // The preview comes from the uploaded VRAM, using a different bank per
    // hand.
    return ok && (!dump || dump_preview(dump, actual, palettes[hand]));
}

void PcSaturnWeapon_DebugFrame(void) {
    static int frame = -1;
    static PcSaturnWeapon weapon;
    if (frame < 0) {
        const char* enabled = getenv("SOTN_TEST_SATURN_WEAPON");
        frame = enabled && strcmp(enabled, "1") == 0 ? 0 : 121;
    }
    if (frame > 120 || (++frame != 1 && frame != 120)) {
        return;
    }
    if (!PcSaturnWeapon_Load(&weapon, 61, UINT32_C(0x060D76BC), 66)) {
        fprintf(
            stderr,
            "[saturn-weapon] slot 61 unavailable; stock weapon pages kept\n");
        return;
    }

    const char* path =
        frame == 1 ? getenv("SOTN_TEST_SATURN_WEAPON_PAM") : NULL;
    FILE* dump = path && *path ? fopen(path, "wb") : NULL;
    bool ok = weapon.asset.palette_count == 2 && weapon.asset.image_count == 16;
    if (path && *path && !dump) {
        ok = false;
    }
    if (dump) {
        ok = fprintf(dump,
                     "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\n"
                     "TUPLTYPE RGB_ALPHA\nENDHDR\n",
                     SAT_WEAPON_WIDTH, 2 * SAT_WEAPON_HEIGHT) > 0 &&
             ok;
    }
    if (weapon.asset.palette_count == 2) {
        for (unsigned hand = 0; hand < 2; ++hand) {
            PcSaturnWeaponTexture texture;
            ok = probe_hand(&weapon, hand, dump) &&
                 PcSaturnWeapon_GetTexture(&weapon, hand, 3, 1, &texture) &&
                 texture.uv.v >= hand * SAT_WEAPON_HEIGHT && ok;
        }
    }
    if (dump && fclose(dump) != 0) {
        ok = false;
    }
    fprintf(stderr, "[saturn-weapon] slot 61 frame %d both hands: %s\n", frame,
            ok ? "PASS" : "FAIL");
}
#endif
