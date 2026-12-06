// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SOTN_PC_SATURN_WEAPON_H
#define SOTN_PC_SATURN_WEAPON_H

#ifdef PLATFORM_PSYZ
#include "../saturn_assets/saturn_assets.h"
#include "weapon.h"

enum {
    SAT_WEAPON_WIDTH = 256,
    SAT_WEAPON_HEIGHT = 128,
    SAT_WEAPON_IMAGES = 512
};

typedef struct {
    u16 u, v, width, height;
} PcSaturnWeaponImage;

typedef struct {
    SatAsset asset;
    PcSaturnWeaponImage images[SAT_WEAPON_IMAGES];
    u32 atlas[SAT_WEAPON_WIDTH * SAT_WEAPON_HEIGHT / 8];
    u32 palettes[N_WEAPON_PAL][8];
    u8 prg[SAT_WEAPON_PRG_SLOT_SIZE], chr[SAT_WEAPON_CHR_SLOT_SIZE];
    bool ready;
} PcSaturnWeapon;

/* The view refers to storage in this object. Keep it at the same address. */
bool PcSaturnWeapon_Load(
    PcSaturnWeapon* weapon, unsigned slot, uint32_t frames, size_t frame_count);

/* Call after a graphics reset or stock page upload when the hand owns Saturn
 * art. */
bool PcSaturnWeapon_Upload(const PcSaturnWeapon* weapon, unsigned hand);

typedef struct {
    PcSaturnWeaponImage uv;
    u16 tpage, clut;
} PcSaturnWeaponTexture;

/* Use with SatAsset_GetPart for sprites or directly with a primitive image ID.
 * clut is the hardware ID for a polygon. Set the CPU primitive's palette
 * index to 0x110 + hand * N_WEAPON_PAL + bank instead. */
bool PcSaturnWeapon_GetTexture(
    const PcSaturnWeapon* weapon, unsigned hand, size_t image, size_t bank,
    PcSaturnWeaponTexture* texture);

bool PcSaturnWeapon_PrepareWoodland(void);
void PcSaturnWeapon_UploadWoodland(unsigned hand);
bool PcSaturnWeapon_WoodlandTexture(
    unsigned hand, unsigned image, unsigned bank,
    PcSaturnWeaponTexture* texture);
bool PcSaturnWeapon_WoodlandPart(SatAssetPart* part);

#ifndef NDEBUG
void PcSaturnWeapon_DebugFrame(void);
#endif
#endif
#endif
