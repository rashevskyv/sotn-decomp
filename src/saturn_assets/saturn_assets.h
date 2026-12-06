// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SOTN_SATURN_ASSETS_H
#define SOTN_SATURN_ASSETS_H

#include <stddef.h>
#include <stdint.h>

#define SAT_WEAPON_PRG_SLOT_SIZE 0x3000u
#define SAT_WEAPON_CHR_SLOT_SIZE 0x4000u
#define SAT_WEAPON_SLOT_COUNT 64u
#define SAT_ASSET_PALETTE_BANK_SIZE 16u
#define SAT_WEAPON0_PRG_BASE UINT32_C(0x060D6000)
#define SAT_WEAPON1_PRG_BASE UINT32_C(0x060D9000)

typedef enum {
    SAT_ASSET_OK,
    SAT_ASSET_ARGUMENT,
    SAT_ASSET_BOUNDS,
    SAT_ASSET_FORMAT,
    SAT_ASSET_CAPACITY,
} SatAssetResult;

typedef struct {
    const uint8_t* data;
    size_t size;
} SatAssetBytes;

/** Resource metadata is in PRG; chr begins at this resource's pixel data. */
typedef struct {
    SatAssetBytes prg, chr;
    uint32_t prg_base, resource_address, frame_table_address;
    size_t frame_count;
    unsigned bpp;
} SatAssetSource;

/** Read-only view initialized by SatAsset_Open. Keep both inputs alive and
 * unchanged for the lifetime of the view. Use the accessors to read records. */
typedef struct {
    SatAssetSource source;
    size_t image_count, palette_count, frame_count;
    size_t images_at, palettes_at, frames_at;
    uint16_t palette_flags;
} SatAsset;

typedef struct {
    unsigned width, height, bpp;
    SatAssetBytes packed;
} SatAssetImage;

typedef struct {
    uint16_t rgba5551; /* R in bits 15..11, A in bit 0. */
    uint8_t rgba8[4];
} SatAssetColor;

typedef struct {
    size_t part_count;
    uint16_t header_flags, command_flags;
} SatAssetFrame;

typedef struct {
    uint16_t attributes, image;
    int16_t center_x, center_y;
} SatAssetPart;

/** Slice a single slot from both containers. PRG and CHR may be separate files.
 */
SatAssetResult SatAsset_WeaponSlot(
    SatAssetBytes prg, SatAssetBytes chr, unsigned slot,
    SatAssetBytes* prg_slot, SatAssetBytes* chr_slot);

/** Resolve an entry in the null-terminated resource list at PRG slot +0x40. */
SatAssetResult SatAsset_WeaponResource(
    SatAssetBytes prg, uint32_t base, size_t index, uint32_t* resource);

/** Validate the source and return a view. Set frame_count to zero for art only.
 */
SatAssetResult SatAsset_Open(const SatAssetSource* source, SatAsset* asset);

/** Get image metadata and a view of the packed pixels. For 4 bpp, the high
 * nibble comes first. Use this accessor for both frame and primitive images. */
SatAssetResult SatAsset_GetImage(
    const SatAsset* asset, size_t index, SatAssetImage* image);

/** Write one row of palette indices, one byte per pixel, to caller memory. */
SatAssetResult SatAsset_DecodeRow(
    const SatAssetImage* image, size_t y, uint8_t* output, size_t capacity);

/** Read one entry from a native 16-color bank. Index zero is transparent
 * for 4 bpp. For 8 bpp, combine banks according to the resource's CRAM layout
 * and apply transparency to pixel index zero. */
SatAssetResult SatAsset_GetColor(
    const SatAsset* asset, size_t bank, size_t index, SatAssetColor* color);

SatAssetResult SatAsset_GetFrame(
    const SatAsset* asset, size_t index, SatAssetFrame* frame);

/** Bits 8..12 of attributes select the palette. Bits 0x10 and 0x20
 * request horizontal and vertical mirroring. Coordinates specify the center. */
SatAssetResult SatAsset_GetPart(const SatAsset* asset, size_t frame_index,
                                size_t part_index, SatAssetPart* part);
#endif
