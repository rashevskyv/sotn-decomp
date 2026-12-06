// SPDX-License-Identifier: AGPL-3.0-or-later
#include "saturn_assets.h"

#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BASE SAT_WEAPON0_PRG_BASE

static void put16(uint8_t* p, uint16_t n) {
    p[0] = n >> 8;
    p[1] = n;
}

static void put32(uint8_t* p, uint32_t n) {
    put16(p, n >> 16);
    put16(p + 2, n);
}

static void synthetic(void) {
    uint8_t prg[0x280] = {0}, chr[8] = {0x12, 0x30, 0x04, 0x56};
    SatAssetSource s = {
        {prg, sizeof(prg)},
        {chr, sizeof(chr)},
        BASE,
        BASE + 0x10,
        BASE + 0x24,
        1,
        4};
    SatAsset asset;
    SatAssetColor color;
    SatAssetImage image;
    SatAssetFrame frame;
    SatAssetPart part;
    uint8_t row[4];
    uint32_t resource;
    put32(prg + 0x10, BASE + 0x30);
    put32(prg + 0x14, BASE + 0x60);
    put32(prg + 0x24, BASE + 0x48);
    prg[0x30] = 2;
    prg[0x31] = 1;
    put16(prg + 0x36, 1);
    put32(prg + 0x40, BASE + 0x20);
    put32(prg + 0x20, BASE + 0x10);
    put16(prg + 0x48, 0x8108);
    put16(prg + 0x4A, 0x0123);
    put16(prg + 0x4C, 0x8020);
    put16(prg + 0x4E, 0xFFFD);
    put16(prg + 0x50, 32);
    put16(prg + 0x60, 0x4001);
    put16(prg + 0x64, 0x83FF);

    assert(SatAsset_WeaponResource(s.prg, BASE, 0, &resource) == SAT_ASSET_OK);
    assert(resource == s.resource_address);
    assert(SatAsset_WeaponResource(s.prg, BASE, SIZE_MAX, &resource) ==
           SAT_ASSET_BOUNDS);
    assert(SatAsset_Open(&s, &asset) == SAT_ASSET_OK);
    assert(asset.image_count == 1 && asset.palette_count == 1);
    assert(asset.palette_flags == 0x4000 && asset.frame_count == 1);
    assert(SatAsset_GetImage(&asset, 0, &image) == SAT_ASSET_OK);
    assert(image.width == 4 && image.height == 2 && image.bpp == 4);
    assert(SatAsset_DecodeRow(&image, 0, row, sizeof(row)) == SAT_ASSET_OK);
    assert(memcmp(row, (uint8_t[]){1, 2, 3, 0}, sizeof(row)) == 0);
    assert(SatAsset_DecodeRow(&image, 1, row, 3) == SAT_ASSET_CAPACITY);
    assert(SatAsset_GetColor(&asset, 0, 0, &color) == SAT_ASSET_OK);
    assert(color.rgba8[3] == 0);
    assert(SatAsset_GetColor(&asset, 0, 1, &color) == SAT_ASSET_OK);
    assert(color.rgba5551 == 0xFFC1);
    assert(memcmp(color.rgba8, (uint8_t[]){255, 255, 0, 255}, 4) == 0);
    assert(SatAsset_GetFrame(&asset, 0, &frame) == SAT_ASSET_OK);
    assert(frame.part_count == 1 && frame.header_flags == 0x8008 &&
           frame.command_flags == 0x0123);
    assert(SatAsset_GetPart(&asset, 0, 0, &part) == SAT_ASSET_OK);
    assert(part.attributes == 0x8020 && part.center_x == -3);
    assert(part.center_y == 32 && part.image == 0);
    assert(SatAsset_GetPart(&asset, 0, 1, &part) == SAT_ASSET_ARGUMENT);

    for (size_t n = 0; n < 0x82; ++n) {
        s.prg.size = n;
        assert(SatAsset_Open(&s, &asset) == SAT_ASSET_BOUNDS);
    }
    s.prg.size = sizeof(prg);
    for (size_t n = 0; n < sizeof(chr); ++n) {
        s.chr.size = n;
        assert(SatAsset_Open(&s, &asset) == SAT_ASSET_BOUNDS);
    }
    s.chr.size = sizeof(chr);
    prg[0x31] = 0;
    assert(SatAsset_Open(&s, &asset) == SAT_ASSET_FORMAT);
    prg[0x31] = 1;
    put16(prg + 0x32, 0xFFFF);
    assert(SatAsset_Open(&s, &asset) == SAT_ASSET_BOUNDS);
    put16(prg + 0x32, 0);
    put16(prg + 0x52, 1);
    assert(SatAsset_Open(&s, &asset) == SAT_ASSET_FORMAT);
    put16(prg + 0x52, 0);
    put32(prg + 0x24, BASE - 1);
    assert(SatAsset_Open(&s, &asset) == SAT_ASSET_BOUNDS);
    put32(prg + 0x24, BASE + 0x48);

    put16(prg + 0x60, 0x2010);
    put16(prg + 0x260, 0x7C00);
    s.bpp = 8;
    assert(SatAsset_Open(&s, &asset) == SAT_ASSET_OK);
    assert(SatAsset_GetImage(&asset, 0, &image) == SAT_ASSET_OK);
    assert(SatAsset_DecodeRow(&image, 0, row, sizeof(row)) == SAT_ASSET_OK);
    assert(memcmp(row, chr, sizeof(row)) == 0);
    assert(asset.palette_flags == 0x2000 && asset.palette_count == 16);
    assert(SatAsset_GetColor(&asset, 0, 0, &color) == SAT_ASSET_OK);
    assert(color.rgba8[3] == 255);
    assert(SatAsset_GetColor(&asset, 15, 15, &color) == SAT_ASSET_OK);
    assert(color.rgba5551 == 63);
    s.bpp = 16;
    assert(SatAsset_Open(&s, &asset) == SAT_ASSET_ARGUMENT);
    puts("PASS synthetic and invalid inputs");
}

static int read_disc(
    const char* dir, const char* name, uint8_t* bytes, size_t size) {
    char path[4096];
    int length = snprintf(path, sizeof(path), "%s/%s", dir, name);
    assert(length >= 0 && (size_t)length < sizeof(path));
    FILE* file = fopen(path, "rb");
    if (!file && errno == ENOENT) {
        return 0;
    }
    assert(file);
    assert(fread(bytes, 1, size, file) == size);
    assert(fgetc(file) == EOF && !ferror(file));
    assert(fclose(file) == 0);
    return 1;
}

/* A PAM contact sheet keeps the standalone C test independent of PNG libraries.
 */
static void dump(const SatAsset* asset, const char* path) {
    enum { CELL = 48, WIDTH = CELL * 4, HEIGHT = CELL * 8 };
    static uint8_t sheet[HEIGHT][WIDTH][4];
    uint8_t row[CELL];
    for (size_t bank = 0; bank < asset->palette_count; ++bank) {
        SatAssetColor colors[16];
        for (size_t i = 0; i < 16; ++i) {
            assert(
                SatAsset_GetColor(asset, bank, i, &colors[i]) == SAT_ASSET_OK);
        }
        for (size_t i = 0; i < asset->image_count; ++i) {
            SatAssetImage image;
            assert(SatAsset_GetImage(asset, i, &image) == SAT_ASSET_OK);
            assert(image.width <= CELL && image.height <= CELL);
            const size_t u = (i % 4) * CELL + (CELL - image.width) / 2;
            const size_t v =
                (i / 4 + bank * 4) * CELL + (CELL - image.height) / 2;
            for (size_t y = 0; y < image.height; ++y) {
                assert(SatAsset_DecodeRow(&image, y, row, sizeof(row)) ==
                       SAT_ASSET_OK);
                for (size_t x = 0; x < image.width; ++x) {
                    memcpy(sheet[v + y][u + x], colors[row[x]].rgba8, 4);
                }
            }
        }
    }
    FILE* out = fopen(path, "wb");
    assert(out);
    assert(fprintf(out,
                   "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE "
                   "RGB_ALPHA\nENDHDR\n",
                   WIDTH, HEIGHT) > 0);
    assert(fwrite(sheet, 1, sizeof(sheet), out) == sizeof(sheet));
    assert(fclose(out) == 0);
}

static void retail(const char* dir, const char* path) {
    static uint8_t prg[SAT_WEAPON_SLOT_COUNT * SAT_WEAPON_PRG_SLOT_SIZE];
    static uint8_t chr[SAT_WEAPON_SLOT_COUNT * SAT_WEAPON_CHR_SLOT_SIZE];
    if (!read_disc(dir, "WEAPON0.PRG", prg, sizeof(prg)) ||
        !read_disc(dir, "WEAPON0.CHR", chr, sizeof(chr))) {
        puts("SKIP retail slot 61 (disc files absent)");
        return;
    }
    SatAssetSource s = {.prg_base = BASE,
                        .frame_table_address = 0x060D76BC,
                        .frame_count = 66,
                        .bpp = 4};
    SatAsset asset;
    SatAssetFrame frame;
    SatAssetPart part;
    SatAssetImage image;
    assert(SatAsset_WeaponSlot((SatAssetBytes){prg, sizeof(prg)},
                               (SatAssetBytes){chr, sizeof(chr)}, 61, &s.prg,
                               &s.chr) == SAT_ASSET_OK);
    assert(SatAsset_WeaponResource(s.prg, BASE, 0, &s.resource_address) ==
           SAT_ASSET_OK);
    assert(s.resource_address == 0x060D77C4);
    assert(SatAsset_Open(&s, &asset) == SAT_ASSET_OK);
    assert(asset.image_count == 16 && asset.palette_count == 2 &&
           asset.frame_count == 66);
    assert(SatAsset_GetImage(&asset, 3, &image) == SAT_ASSET_OK);
    assert(image.width == 40 && image.height == 40 && image.packed.size == 800);
    assert(SatAsset_GetFrame(&asset, 65, &frame) == SAT_ASSET_OK);
    assert(frame.part_count == 6);
    assert(SatAsset_GetPart(&asset, 65, 0, &part) == SAT_ASSET_OK);
    assert(part.image == 10 && part.center_x == 0 && part.center_y == -55);
    if (path) {
        dump(&asset, path);
    }
    puts("PASS retail slot 61 (16 images, 2 palettes, 66 frames)");
}

int main(int argc, char** argv) {
    synthetic();
    retail(argc > 1 ? argv[1] : "disks/saturn", argc > 2 ? argv[2] : NULL);
    return 0;
}
