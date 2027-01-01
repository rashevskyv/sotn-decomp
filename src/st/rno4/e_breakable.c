// SPDX-License-Identifier: AGPL-3.0-or-later
#include "rno4.h"

#ifndef RNO4_C
INCLUDE_ASM("st/rno4/nonmatchings/e_breakable", EntityBreakable);

INCLUDE_ASM("st/rno4/nonmatchings/e_breakable", func_us_801C123C_from_no4);
#else
// RNO4 addresses of the shared tables; d_pc_data copies them from the disc
#define anims D_us_80180DA4
#define hitbox_heights D_us_80180DCC
#define params_arr D_us_80180DD8
#define palettes D_us_80180DE4
#define anim_sets D_us_80180DF8
#define unk5a_arr D_us_80180E0C
#define blend_modes D_us_80180E20
#define hitbox_y_offsets D_us_80180E2C
extern u8* anims[];
extern u8 hitbox_heights[];
extern u8 params_arr[];
extern u16 palettes[];
extern u16 anim_sets[];
extern u16 unk5a_arr[];
extern u8 blend_modes[];
extern u16 hitbox_y_offsets[];

#define E_BREAKABLE_RELIC 0x3C // func_us_801C123C_from_no4
#define EntityBreakableStatueBroken func_us_801C123C_from_no4
#include "../e_breakable_no4.h"
#endif
