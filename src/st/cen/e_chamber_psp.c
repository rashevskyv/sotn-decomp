// SPDX-License-Identifier: AGPL-3.0-or-later
// PC only (MARIA_BOSS_PSP): the PSP build of the chamber platform and the
// room darkness, beside the PS1 build of e_chamber.c. The PSP scene starts
// the Maria fight and runs the four PSP scripts (cutscene.c). e_maria_pc.c
// picks one build at run time.
#define CEN_PSP_FLOW
#define EntityPlatform EntityPlatformPsp
#define EntityRoomDarkness EntityRoomDarknessPsp
#include "e_chamber.c"
