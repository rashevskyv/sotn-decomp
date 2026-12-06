// SPDX-License-Identifier: AGPL-3.0-or-later
#include "saturn_assets.h"

#include <string.h>

static const uint8_t* span(SatAssetBytes bytes, size_t offset, size_t size) {
    if (!bytes.data || offset > bytes.size || size > bytes.size - offset) {
        return NULL;
    }
    return bytes.data + offset;
}

static int address_offset(uint32_t base, uint32_t address, size_t* offset) {
    if (address < base) {
        return 0;
    }
    *offset = address - base;
    return 1;
}

static uint16_t be16(const uint8_t* p) {
    return (uint16_t)((unsigned)p[0] << 8 | p[1]);
}

static uint32_t be32(const uint8_t* p) {
    return (uint32_t)be16(p) << 16 | be16(p + 2);
}

static int16_t signed16(const uint8_t* p) {
    int32_t n = be16(p);
    return (int16_t)(n > INT16_MAX ? n - 65536 : n);
}

SatAssetResult SatAsset_WeaponSlot(
    SatAssetBytes prg, SatAssetBytes chr, unsigned slot,
    SatAssetBytes* prg_slot, SatAssetBytes* chr_slot) {
    if (!prg_slot || !chr_slot || slot >= SAT_WEAPON_SLOT_COUNT) {
        return SAT_ASSET_ARGUMENT;
    }
    const uint8_t* p = span(
        prg, (size_t)slot * SAT_WEAPON_PRG_SLOT_SIZE, SAT_WEAPON_PRG_SLOT_SIZE);
    const uint8_t* c = span(
        chr, (size_t)slot * SAT_WEAPON_CHR_SLOT_SIZE, SAT_WEAPON_CHR_SLOT_SIZE);
    if (!p || !c) {
        return SAT_ASSET_BOUNDS;
    }
    *prg_slot = (SatAssetBytes){p, SAT_WEAPON_PRG_SLOT_SIZE};
    *chr_slot = (SatAssetBytes){c, SAT_WEAPON_CHR_SLOT_SIZE};
    return SAT_ASSET_OK;
}

// From sotn-ultimate (renanbianchi), port_saturn_weapon.py: weapon resource
// list.
SatAssetResult SatAsset_WeaponResource(
    SatAssetBytes prg, uint32_t base, size_t index, uint32_t* resource) {
    if (!resource) {
        return SAT_ASSET_ARGUMENT;
    }
    const uint8_t* list = span(prg, 0x40, 4);
    size_t offset;
    if (!list || !address_offset(base, be32(list), &offset) ||
        offset > prg.size || index >= (prg.size - offset) / 4) {
        return SAT_ASSET_BOUNDS;
    }
    for (size_t i = 0; i <= index; ++i) {
        const uint32_t address = be32(prg.data + offset + i * 4);
        size_t at;
        if (!address) {
            return SAT_ASSET_FORMAT;
        }
        if (!address_offset(base, address, &at) || !span(prg, at, 12)) {
            return SAT_ASSET_BOUNDS;
        }
        if (i == index) {
            *resource = address;
        }
    }
    return SAT_ASSET_OK;
}

static SatAssetResult read_images(SatAsset* asset) {
    const SatAssetSource* s = &asset->source;
    size_t previous_end = 0;
    for (size_t at = asset->images_at;; at += 4) {
        const uint8_t* record = span(s->prg, at, 4);
        if (!record) {
            return SAT_ASSET_BOUNDS;
        }
        const size_t width = (size_t)record[0] * 2;
        const size_t height = (size_t)record[1] * 2;
        const size_t offset = (size_t)be16(record + 2) * 8;
        if (!width && !height) {
            if (!asset->image_count || offset < previous_end) {
                return SAT_ASSET_FORMAT;
            }
            return offset <= s->chr.size ? SAT_ASSET_OK : SAT_ASSET_BOUNDS;
        }
        if (!width || !height || offset < previous_end) {
            return SAT_ASSET_FORMAT;
        }
        const size_t size = width * height / (8 / s->bpp);
        if (!span(s->chr, offset, size)) {
            return SAT_ASSET_BOUNDS;
        }
        previous_end = offset + size;
        ++asset->image_count;
    }
}

static const uint8_t* frame_data(const SatAsset* a, size_t index) {
    const SatAssetSource* s = &a->source;
    const uint8_t* entry = s->prg.data + a->frames_at + index * 4;
    size_t offset;
    if (!address_offset(s->prg_base, be32(entry), &offset)) {
        return NULL;
    }
    const uint8_t* frame = span(s->prg, offset, 4);
    return frame ? span(s->prg, offset, 4 + (size_t)(frame[0] & 0x3F) * 8)
                 : NULL;
}

SatAssetResult SatAsset_Open(const SatAssetSource* source, SatAsset* asset) {
    if (!asset || !source || !source->prg.data || !source->chr.data ||
        (source->bpp != 4 && source->bpp != 8)) {
        return SAT_ASSET_ARGUMENT;
    }
    SatAsset a = {0};
    a.source = *source;
    size_t at;
    if (!address_offset(source->prg_base, source->resource_address, &at)) {
        return SAT_ASSET_BOUNDS;
    }
    const uint8_t* resource = span(source->prg, at, 12);
    if (!resource ||
        !address_offset(source->prg_base, be32(resource), &a.images_at) ||
        !address_offset(source->prg_base, be32(resource + 4), &a.palettes_at)) {
        return SAT_ASSET_BOUNDS;
    }
    SatAssetResult result = read_images(&a);
    if (result != SAT_ASSET_OK) {
        return result;
    }
    const uint8_t* palette = span(source->prg, a.palettes_at, 2);
    if (!palette) {
        return SAT_ASSET_BOUNDS;
    }
    a.palette_flags = be16(palette) & 0xF000;
    a.palette_count = be16(palette) & 0x0FFF;
    if (!a.palette_count) {
        return SAT_ASSET_FORMAT;
    }
    a.palettes_at += 2;
    if (a.palette_count > (source->prg.size - a.palettes_at) /
                              (2 * SAT_ASSET_PALETTE_BANK_SIZE)) {
        return SAT_ASSET_BOUNDS;
    }
    a.frame_count = source->frame_count;
    if (a.frame_count &&
        (!address_offset(
             source->prg_base, source->frame_table_address, &a.frames_at) ||
         a.frames_at > source->prg.size ||
         a.frame_count > (source->prg.size - a.frames_at) / 4)) {
        return SAT_ASSET_BOUNDS;
    }
    for (size_t i = 0; i < a.frame_count; ++i) {
        const uint8_t* frame = frame_data(&a, i);
        if (!frame) {
            return SAT_ASSET_BOUNDS;
        }
        for (unsigned j = 0; j < (frame[0] & 0x3Fu); ++j) {
            const uint8_t* part = frame + 4 + j * 8;
            if ((part[0] & 0x1Fu) >= a.palette_count ||
                be16(part + 6) >= a.image_count) {
                return SAT_ASSET_FORMAT;
            }
        }
    }
    *asset = a;
    return SAT_ASSET_OK;
}

SatAssetResult SatAsset_GetImage(
    const SatAsset* asset, size_t index, SatAssetImage* image) {
    if (!asset || !image || index >= asset->image_count) {
        return SAT_ASSET_ARGUMENT;
    }
    const uint8_t* p = asset->source.prg.data + asset->images_at + index * 4;
    const unsigned w = p[0] * 2, h = p[1] * 2, bpp = asset->source.bpp;
    *image = (SatAssetImage){
        w,
        h,
        bpp,
        {asset->source.chr.data + (size_t)be16(p + 2) * 8,
         (size_t)w * h / (8 / bpp)}};
    return SAT_ASSET_OK;
}

SatAssetResult SatAsset_DecodeRow(
    const SatAssetImage* image, size_t y, uint8_t* output, size_t capacity) {
    if (!image || !output || !image->width || y >= image->height ||
        (image->bpp != 4 && image->bpp != 8)) {
        return SAT_ASSET_ARGUMENT;
    }
    if (capacity < image->width) {
        return SAT_ASSET_CAPACITY;
    }
    if (image->bpp == 4 && image->width % 2) {
        return SAT_ASSET_FORMAT;
    }
    const size_t stride = image->width / (8 / image->bpp);
    if (y >= image->packed.size / stride || !image->packed.data) {
        return SAT_ASSET_BOUNDS;
    }
    const uint8_t* p = image->packed.data + y * stride;
    if (image->bpp == 8) {
        memcpy(output, p, stride);
    } else {
        for (size_t x = 0; x < stride; ++x) {
            output[x * 2] = p[x] >> 4;
            output[x * 2 + 1] = p[x] & 15;
        }
    }
    return SAT_ASSET_OK;
}

SatAssetResult SatAsset_GetColor(
    const SatAsset* asset, size_t bank, size_t index, SatAssetColor* color) {
    if (!asset || !color || bank >= asset->palette_count ||
        index >= SAT_ASSET_PALETTE_BANK_SIZE) {
        return SAT_ASSET_ARGUMENT;
    }
    const size_t i = bank * SAT_ASSET_PALETTE_BANK_SIZE + index;
    const uint16_t raw =
        be16(asset->source.prg.data + asset->palettes_at + 2 * i);
    const unsigned r = raw & 31, g = raw >> 5 & 31, b = raw >> 10 & 31;
    const unsigned opaque = asset->source.bpp == 8 || index != 0;
    *color =
        (SatAssetColor){(uint16_t)(r << 11 | g << 6 | b << 1 | opaque),
                        {(uint8_t)(r << 3 | r >> 2), (uint8_t)(g << 3 | g >> 2),
                         (uint8_t)(b << 3 | b >> 2), opaque ? 255 : 0}};
    return SAT_ASSET_OK;
}

SatAssetResult SatAsset_GetFrame(
    const SatAsset* asset, size_t index, SatAssetFrame* frame) {
    if (!asset || !frame || index >= asset->frame_count) {
        return SAT_ASSET_ARGUMENT;
    }
    const uint8_t* data = frame_data(asset, index);
    *frame =
        (SatAssetFrame){data[0] & 0x3Fu, be16(data) & 0xC0FF, be16(data + 2)};
    return SAT_ASSET_OK;
}

SatAssetResult SatAsset_GetPart(const SatAsset* asset, size_t frame_index,
                                size_t part_index, SatAssetPart* part) {
    if (!asset || !part || frame_index >= asset->frame_count) {
        return SAT_ASSET_ARGUMENT;
    }
    const uint8_t* frame = frame_data(asset, frame_index);
    if (part_index >= (frame[0] & 0x3Fu)) {
        return SAT_ASSET_ARGUMENT;
    }
    const uint8_t* p = frame + 4 + part_index * 8;
    *part =
        (SatAssetPart){be16(p), be16(p + 6), signed16(p + 2), signed16(p + 4)};
    return SAT_ASSET_OK;
}
