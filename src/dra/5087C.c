// SPDX-License-Identifier: AGPL-3.0-or-later
//! PSPO=4,p
#include "dra.h"
#include "dra_bss.h"
#include "menu.h"
#include "servant.h" // for InitializeMode enum
#ifdef PLATFORM_PSYZ
#include "../pc/pc.h"
#include "../pc/full_map.h"
#include "../pc/castle_view.h"
#include "../pc/sound_settings.h"
#include "../pc/room_music.h"
#include "../pc/room_stitch.h"
#include "../pc/corridor.h"
/* Alucard/Richter/Maria sounds pan from PLAYER X like stage entities. */
#define SFX_SRC_PLAYER_ON() \
    (g_SfxSourceX = PLAYER.posX.i.hi, g_SfxSourceY = PLAYER.posY.i.hi, \
     g_SfxSourceValid = true)
#define SFX_SRC_PLAYER_OFF() (g_SfxSourceValid = false)
#else
#define SFX_SRC_PLAYER_ON()
#define SFX_SRC_PLAYER_OFF()
#define PERF_PART(sub, call) call
#endif

// fake struct for D_801375BC
typedef struct {
    RoomLoadDef* def;
    Point32 pos;
} RoomLoadDefHolder;

extern s32 D_psp_091CE578;
extern void (*D_psp_08CE9C48)();
extern s32 D_psp_091CE570;

#if TARGET == TARGET_PSP
#define CAN_PAUSE g_PauseAllowed&& D_psp_091CE578
#else
#define CAN_PAUSE g_PauseAllowed
#endif

// BSS
static bool D_80137598;
static s32 D_8013759C;
static s32 D_801375A0;
static s32 D_801375A4;
static s32 D_801375A8;
static s32 D_801375AC;
static s32 D_801375B0;
static s32 D_801375B4;
static s32 D_801375B8;
static RoomLoadDefHolder D_801375BC;
#if TARGET == TARGET_PSP
bool g_canRevealMap;
#endif
static s32 D_801375C8;

RoomTeleport D_800A245C[] = {
    {496, 392, 0x00A0, STAGE_NO0, STAGE_NZ0},
    {240, 648, 0x0000, STAGE_NO0, STAGE_NO2},
    {16, 132, 0x0038, STAGE_NO0, STAGE_NO1},
    {496, 132, 0x0078, STAGE_NO0, STAGE_NP3},
    {240, 132, 0x0000, STAGE_NO0, STAGE_NO4},
    {128, 36, 0x0000, STAGE_NO0, STAGE_CEN},
    {16, 1672, 0x0068, STAGE_LIB, STAGE_NO1},
    {128, 212, 0x00A8, STAGE_CEN, STAGE_NO0},
    {128, 77, 16, STAGE_RCEN, STAGE_BO6},
    {240, 388, 0x0030, STAGE_NZ1, STAGE_TOP},
    {16, 132, 16, STAGE_NZ1, STAGE_NO1},
    {16, 644, 0x0000, STAGE_NO3, STAGE_NO0},
    {16, 132, 0x00A0, STAGE_NO3, STAGE_NO4},
    {752, 132, 0x0050, STAGE_NO3, STAGE_NZ0},
    {240, 132, 0x0018, STAGE_NO3, STAGE_WRP},
    {16, 180, 0x0000, STAGE_DRE, STAGE_DRE},
#if VERSION == VER_USPROTO
    {16, 388, 0x0050, STAGE_CAT, STAGE_ST0},
#else
    {16, 388, 0x0050, STAGE_CAT, STAGE_CHI},
#endif
    {112, 644, 0x0000, STAGE_NO3, STAGE_NO3},
    {240, 132, 0x0088, STAGE_CHI, STAGE_CAT},
    {16, 132, 128, STAGE_CHI, STAGE_NO4},
    {16, 132, 0x0020, STAGE_CHI, STAGE_WRP},
    {16, 132, 0x0078, STAGE_NZ0, STAGE_NP3},
    {16, 132, 0x0030, STAGE_NZ0, STAGE_NO0},
    {240, 132, 0x0060, STAGE_NZ0, STAGE_DAI},
    {16, 132, 0x0068, STAGE_NO2, STAGE_NO0},
    {240, 132, 0x0030, STAGE_NO2, STAGE_DAI},
    {1264, 132, 0x0030, STAGE_NO2, STAGE_ARE},
    {16, 132, 0x0008, STAGE_NO2, STAGE_WRP},
    {240, 388, 0x0038, STAGE_WRP, STAGE_TOP},
    {272, 644, 0x0068, STAGE_WRP, STAGE_NO1},
    {240, 1412, 0x0030, STAGE_WRP, STAGE_NO2},
    {16, 132, 128, STAGE_WRP, STAGE_NP3},
    {752, 132, 0x0038, STAGE_WRP, STAGE_CHI},
    {16, 132, 0x0078, STAGE_DAI, STAGE_NO2},
    {16, 132, 0x0020, STAGE_DAI, STAGE_ARE},
    {16, 132, 0x0008, STAGE_DAI, STAGE_NZ0},
    {16, 1924, 16, STAGE_DAI, STAGE_TOP},
    {320, 696, 16, STAGE_TOP, STAGE_RTOP},
    {320, 847, 16, STAGE_RTOP, STAGE_TOP},
    {16, 132, 0x0028, 0x001F, STAGE_LIB},
    {3824, 132, 0x0040, STAGE_NO1, STAGE_NO0},
    {752, 132, 0x0060, STAGE_NO1, STAGE_LIB},
    {240, 132, 16, STAGE_NO1, STAGE_WRP},
    {240, 132, 0x0058, STAGE_NO1, STAGE_NZ1},
    {896, 952, 16, STAGE_TOP, STAGE_TOP},
    {16, 132, 0x0000, STAGE_TOP, STAGE_NZ1},
    {16, 132, 0x0000, STAGE_TOP, STAGE_WRP},
    {752, 648, 0x0088, STAGE_TOP, STAGE_DAI},
    {240, 132, 0x0050, STAGE_NO4, STAGE_NP3},
    {16, 388, 0x0088, STAGE_NO4, STAGE_NO0},
    {240, 132, 0x0000, STAGE_NO4, STAGE_CHI},
    {16, 180, 0x0000, STAGE_NO4, STAGE_DRE},
    {496, 388, 0x0048, STAGE_ARE, STAGE_DAI},
    {16, 388, 16, STAGE_ARE, STAGE_NO2},
    {16, 132, 0x0090, STAGE_NO3, STAGE_NO3}, // Entrance Forest Spawn Point
    {16, 132, 0x0000, STAGE_MAD, STAGE_MAD}, // Debug Stage
    {16, 644, 0x0000, STAGE_NP3, STAGE_NO0},
    {16, 132, 0x00A0, STAGE_NP3, STAGE_NO4},
    {752, 132, 0x0050, STAGE_NP3, STAGE_NZ0},
    {240, 132, 0x0018, STAGE_NP3, STAGE_WRP},
    {128, 164, 0x0128, STAGE_DRE, STAGE_NO4},
    {448, 1716, 0x0058, 0x0000, STAGE_DAI}, // Unused?
    {16, 132, 0x0028, 0x0000, STAGE_LIB},   // Library Card Destination
    {16, 132, 0x0038, 0x0000, STAGE_NO1},
    {16, 132, 128, 0x000C, STAGE_NZ0},
    {240, 132, 16, 0x0036, STAGE_CAT},
    {16, 132, 0x0020, 0x0036, STAGE_CAT},
    {496, 132, 0x0000, 0x0023, STAGE_BO7},
    {16, 132, 0x0058, 0x0037, STAGE_NO2},
    {752, 132, 0x0068, 0x0037, STAGE_NO2},
    {496, 132, 0x0000, 36, STAGE_MAR},
    {128, 388, 0x0000, 0x0038, STAGE_CEN},
#if VERSION >= VER_JP11 && TARGET != TARGET_PSP
    {496, 132, 0x0000, 0x0001, STAGE_BO4},
#else
    {128, 77, 0x0010, 0x0028, STAGE_BO6},
#endif
    {240, 644, 0x0008, 0x0039, STAGE_NO4},
    {16, 132, 0x00E8, 0x0039, STAGE_NO4},
    {16, 132, 0x0000, 0x0029, STAGE_BO5},
    {240, 132, 0x0000, 0x0029, STAGE_BO5},
    {240, 132, 0x0050, 0x003A, STAGE_NO1},
    {16, 132, 0x0060, 0x003A, STAGE_NO1},
    {16, 132, 0x0000, 0x0021, STAGE_BO4},
    {496, 132, 0x0000, 0x0021, STAGE_BO4},
    {752, 132, 0x0018, 0x003B, STAGE_DAI},
    {16, 132, 0x0028, 0x003B, STAGE_DAI},
    {16, 132, 0x0000, 0x0026, STAGE_BO3},
    {496, 132, 0x0000, 0x0026, STAGE_BO3},
    {496, 132, 0x0008, 0x0016, STAGE_CHI},
    {16, 132, 0x0018, 0x0016, STAGE_CHI},
    {16, 132, 0x0000, 0x0005, STAGE_BO7},
    {496, 132, 0x0000, 0x0005, STAGE_BO7},
    {16, 132, 0x0018, 0x003C, STAGE_CHI},
    {496, 132, 0x0008, 0x003C, STAGE_CHI},
    {16, 132, 0x0000, 0x0025, STAGE_BO2},
    {496, 132, 0x0000, 0x0025, STAGE_BO2},
    {240, 132, 0x0058, 0x003D, STAGE_NZ0},
    {16, 644, 0x0098, 0x003D, STAGE_NZ0},
    {16, 132, 0x0000, 0x003D, STAGE_NZ0},
    {1008, 388, 0x0000, 0x002C, STAGE_BO1},
    {16, 132, 0x0000, 0x002C, STAGE_BO1},
    {752, 132, 0x0050, 0x0017, STAGE_NO0},
    {16, 132, 0x0098, 0x0017, STAGE_NO0},
    {16, 132, 0x0000, 0x0000, STAGE_MAR},
    {240, 179, 0x0000, 0x000B, STAGE_BO6},
    {752, 132, 0x0018, 0x0019, STAGE_DAI},
    {16, 132, 0x0028, 0x0019, STAGE_DAI},
    {16, 132, 0x0000, 0x0006, STAGE_BO5},
    {496, 132, 0x0000, 0x0006, STAGE_BO5},
    {240, 132, 0x0050, 0x001A, STAGE_NO1},
    {16, 132, 0x0060, 0x001A, STAGE_NO1},
    {16, 132, 0x0000, 0x0001, STAGE_BO4},
    {240, 132, 0x00C0, 0x001B, STAGE_NO4},
    {240, 644, 0x0008, 0x001B, STAGE_NO4},
    {16, 132, 0x0008, 0x0009, STAGE_BO3},
    {1264, 132, 0x0020, 0x001C, STAGE_ARE},
    {16, 132, 0x0030, 0x001C, STAGE_ARE},
    {16, 132, 0x0000, 0x000A, STAGE_BO2},
    {496, 132, 0x0000, 0x000A, STAGE_BO2},
    {240, 132, 16, 0x001D, STAGE_CAT},
    {16, 132, 0x0020, 0x001D, STAGE_CAT},
    {496, 132, 0x0000, 0x0003, STAGE_BO1},
    {16, 132, 0x0030, 0x003E, STAGE_ARE},
    {1264, 132, 0x0020, 0x003E, STAGE_ARE},
    {496, 132, 0x0000, 0x002A, STAGE_BO0},
    {16, 132, 0x0000, 0x002A, STAGE_BO0},
    {16, 132, 0x0058, 0x001E, STAGE_NO2},
    {752, 132, 0x0068, 0x001E, STAGE_NO2},
    {496, 132, 0x0000, 0x0004, STAGE_BO0},
    {16, 132, 0x0000, 0x0000, STAGE_TE1},
    {1248, 396, 0x0000, 0x0000, STAGE_ST0},
    {240, 132, 0x0000, 0x000D, STAGE_NZ1},
    {1264, 392, 0x0000, 0x0002, STAGE_LIB},
    {16, 132, 0x0000, 0x002D, STAGE_NZ1},
};
#if defined(PLATFORM_PSYZ) && defined(ENABLE_SATURN_STAGES)
_Static_assert(LEN(D_800A245C) == RETAIL_ROOM_TELEPORT_COUNT,
               "stitched door triggers assume the retail teleport count");
#endif

RoomBossTeleport g_RoomBossTeleports[] = {
    {0x20, 0x1A, STAGE_NO0, TIMEATTACK_EVENT_FIRST_MARIA_MEET, 0x64},
    {0x00, 0x01, STAGE_DRE, 0xFF, 0x3C},
    {0x01, 0x01, STAGE_DRE, 0xFF, 0x3C},
    {0x14, 0x10, STAGE_NO2, TIMEATTACK_EVENT_OLROX_DEFEAT, 0x7D},
    {0x13, 0x32, STAGE_CAT, TIMEATTACK_EVENT_GRANFALOON_DEFEAT, 0x76},
    {0x13, 0x16, STAGE_ARE, TIMEATTACK_EVENT_MINOTAUR_WEREWOLF_DEFEAT, 0x72},
    {0x14, 0x16, STAGE_ARE, TIMEATTACK_EVENT_MINOTAUR_WEREWOLF_DEFEAT, 0x73},
    {0x28, 0x27, STAGE_NO4, TIMEATTACK_EVENT_SCYLLA_DEFEAT, 0x6F},
    {0x39, 0x17, STAGE_NO1, TIMEATTACK_EVENT_DOPPLEGANGER_10_DEFEAT, 0x6C},
#if VERSION >= VER_JP11 && TARGET != TARGET_PSP
    {0x3A, 0x17, STAGE_NO1, TIMEATTACK_EVENT_DOPPLEGANGER_10_DEFEAT, 0x48},
#endif
    {0x17, 0x0D, STAGE_DAI, TIMEATTACK_EVENT_HYPPOGRYPH_DEFEAT, 0x68},
    {0x18, 0x0D, STAGE_DAI, TIMEATTACK_EVENT_HYPPOGRYPH_DEFEAT, 0x69},
    {0x21, 0x08, STAGE_TOP, TIMEATTACK_EVENT_SAVE_RICHTER, 0x65},
    {0x1E, 0x28, STAGE_CHI, TIMEATTACK_EVENT_CERBERUS_DEFEAT, 0x57},
    {0x1F, 0x28, STAGE_CHI, TIMEATTACK_EVENT_CERBERUS_DEFEAT, 0x58},
    {0x2B, 0x29, STAGE_RARE, TIMEATTACK_EVENT_RALPH_GRANT_SYPHA_DEFEAT, 0x79},
    {0x2C, 0x29, STAGE_RARE, TIMEATTACK_EVENT_RALPH_GRANT_SYPHA_DEFEAT, 0x7A},
    {0x33, 0x23, STAGE_RNZ0, TIMEATTACK_EVENT_BEELZEBUB_DEFEAT, 0x60},
    {0x36, 0x24, STAGE_RNZ0, TIMEATTACK_EVENT_BEELZEBUB_DEFEAT, 0x61},
    {0x21, 0x17, STAGE_RCHI, TIMEATTACK_EVENT_DEATH_DEFEAT, 0x5B},
    {0x20, 0x17, STAGE_RCHI, TIMEATTACK_EVENT_DEATH_DEFEAT, 0x5C},
    {0x28, 0x32, STAGE_RDAI, TIMEATTACK_EVENT_MEDUSA_DEFEAT, 0x53},
    {0x27, 0x32, STAGE_RDAI, TIMEATTACK_EVENT_MEDUSA_DEFEAT, 0x54},
    {0x06, 0x28, STAGE_RNO1, TIMEATTACK_EVENT_THE_CREATURE_DEFEAT, 0x4F},
    {0x05, 0x28, STAGE_RNO1, TIMEATTACK_EVENT_THE_CREATURE_DEFEAT, 0x50},
    {0x17, 0x18, STAGE_RNO4, TIMEATTACK_EVENT_DOPPLEGANGER_40_DEFEAT, 0x4B},
    {0x2B, 0x2F, STAGE_RNO2, TIMEATTACK_EVENT_AKMODAN_II_DEFEAT, 0x46},
    {0x2C, 0x0D, STAGE_RCAT, TIMEATTACK_EVENT_GALAMOTH_DEFEAT, 0x43},
    {0x80, 0x00, 0x00, 0x00, 0x00},
};

s32 FindBossTeleport(u32 chunkX, u32 chunkY) {
    RoomBossTeleport* ptr;

    for (ptr = &g_RoomBossTeleports[0]; true; ptr++) {
        if (ptr->x == 0x80) {
            return 0;
        }
        // All must match, otherwise we jump out.
        if (ptr->x != chunkX || ptr->y != chunkY || ptr->stageId != g_StageId) {
            continue;
        }

        if (ptr->eventId == TIMEATTACK_EVENT_INVALID) {
            return ptr->unk10 + 2;
        }
        if (TimeAttackController(ptr->eventId, TIMEATTACK_GET_RECORD) == 0) {
            return ptr->unk10 + 2;
        }
    }
}

// Performs calculations for background parallax
void func_800F0940(void) {
    switch (g_BgLayers[0].scrollKind) {
    case 1:
        g_BgLayers[0].scrollX.i.hi = g_Tilemap.scrollX.i.hi;
        g_BgLayers[0].scrollY.i.hi = g_Tilemap.scrollY.i.hi;
        break;
    case 2:
        g_BgLayers[0].scrollX.i.hi = (g_Tilemap.scrollX.i.hi / 2);
        g_BgLayers[0].scrollY.i.hi = (g_Tilemap.scrollY.i.hi / 2) + 0x76;
        break;
    case 3:
        g_BgLayers[0].scrollX.i.hi = g_Tilemap.scrollX.i.hi / 2;
        g_BgLayers[0].scrollY.i.hi = g_Tilemap.scrollY.i.hi;
        break;
    case 4:
        g_BgLayers[0].scrollX.i.hi = g_Tilemap.scrollX.i.hi;
        g_BgLayers[0].scrollY.i.hi = g_Tilemap.scrollY.i.hi / 2;
        if (g_StageId == STAGE_RCHI) {
            g_BgLayers[0].scrollY.i.hi += 0x80;
        }
        break;
    case 5:
        g_BgLayers[0].scrollX.i.hi = g_Tilemap.scrollX.i.hi / 2;
        g_BgLayers[0].scrollY.i.hi = g_Tilemap.scrollY.i.hi / 2;
        if (g_StageId == STAGE_RDAI) {
            g_BgLayers[0].scrollX.i.hi += 0x80;
        }
        break;
    case 6:
        g_BgLayers[0].scrollX.i.hi = g_Tilemap.scrollX.i.hi / 2;
        g_BgLayers[0].scrollY.i.hi =
            (g_Tilemap.scrollY.i.hi / 2 - ((g_Tilemap.vSize - 1) * 128)) +
            (g_BgLayers[0].h * 128);
        if (g_StageId == STAGE_RDAI) {
            g_BgLayers[0].scrollX.i.hi += 0x80;
            g_BgLayers[0].scrollY.i.hi = g_Tilemap.scrollY.i.hi / 2;
        }
        break;
    case 7:
        g_BgLayers[0].scrollX.i.hi = g_Tilemap.scrollX.i.hi / 2;
        g_BgLayers[0].scrollY.i.hi = 4;
        break;
    default:
        g_BgLayers[0].scrollX.i.hi = 0;
        g_BgLayers[0].scrollY.i.hi = 4;
#ifdef PLATFORM_PSYZ
        // Shift pinned art only when the tall-room clip opens the top bar.
        if (g_BgLayers[0].backdropShiftY && g_Tilemap.vSize > 1 &&
            g_GpuBuffers[0].draw.clip.y < 20 &&
            g_GpuBuffers[0].draw.clip.y == g_GpuBuffers[1].draw.clip.y) {
            g_BgLayers[0].scrollY.i.hi = g_BgLayers[0].backdropShiftY;
        }
#endif
        break;
    }
}

s32 SetNextRoomToLoad(u32 x, u32 y) {
    s32 res;
    RoomHeader* room;
    // We only ever use the first one of these. Could be a fake array.
    RoomLoadDef* loader[4];
    RoomTeleport* tele;

    if (g_Player.status & PLAYER_STATUS_DEAD) {
        return 0;
    }
    res = FindBossTeleport(x, y);
    if (res) {
        return res;
    }
    // Look for the proper room at the xy coordinates.
    for (room = &g_api.o.rooms[0]; true; room++) {
        // Perhaps the final room gets a hard-coded value of 0x40?
        // Indicates no room found, return 0
        if (room->left == 0x40) {
            return 0;
        }
        // Now check the 4 coordinates. If x,y are beyond the room's
        // bounds, then this isn't the room we're looking for.
        if (x < room->left) {
            continue;
        }
        if (y < room->top) {
            continue;
        }
        if (x > room->right) {
            continue;
        }
        if (y > room->bottom) {
            continue;
        }
        // All 4 bounds passed. We found our room.

        // Don't know what this is testing for.
        loader[0] = &room->load;
        if (loader[0]->tilesetId == 0xFF) {
            tele = ROOM_TELEPORT(loader[0]->tileLayoutId);
            if (tele->stageId == STAGE_ST0) {
                return 0;
            }
#ifdef PLATFORM_PSYZ
            if (SaturnStageMissing(
                    tele->stageId ^ (g_StageId & STAGE_INVERTEDCASTLE_FLAG))) {
                return 0;
            }
#endif
        }
        // Finally set this to the room we found, and return a success.
        D_801375BC.def = &room->load;
        return 1;
    }
}

#ifdef PLATFORM_PSYZ
#include "../pc/wide.h"

// The room slide (sotn.ini room_slide, wide.h). s_SlideArm: the room load
// of this room change slides (RoomSlide_Start); s_SlideSide: the side of
// the room that was left, in the new room; s_SlideScreenX: the player's
// screen x in the last frame of the room that was left. WideCamera starts
// the slide at the load and tells the renderer (4CE2C.c g_SlideSide).
extern s32 g_SlideSide, g_SlideLeft, g_SlideRoom;
bool RoomSlide_Can(const RoomHeader* old, const RoomHeader* nw, s32* side);
static s32 s_SlideArm, s_SlideSide, s_SlideScreenX;

// The dark corridor (corridor.h). s_CorridorShift: added to x on arrival,
// set by an exit at the end of a corridor. g_CorridorArm: that room change
// has no fade.
static s32 s_CorridorShift;
int g_CorridorArm;

// A room change may skip the fade: nothing waits on it (no teleport, no
// cutscene, no demo, no music change, no CD).
static bool NoFadeAllowed(void) {
    // D_8003C730: a load that changes the room height (g_Tilemap.height) or
    // the view (the camera Y is not carried into the new room)
    return g_WideX && !D_80097C98 && !D_8003C730 && g_Player.unk78 == 1 &&
           !g_CutsceneHasControl && g_DemoMode == Demo_None &&
           !stopMusicFlag && !g_IsUsingCd && !D_80137598 &&
           g_LastRoom.active && g_LastRoom.stage == (s32)g_StageId;
}

static bool Corridor_Start(void) {
    g_CorridorArm = s_CorridorShift && NoFadeAllowed();
    return g_CorridorArm;
}

// Engine_Normal found a room exit (D_801375BC.def is the next room): does
// this room change slide? Only a walk through the left or right edge, in
// the wide view, with nothing that waits on the fade (NoFadeAllowed).
static bool RoomSlide_Start(void) {
    const RoomHeader* nw = (const RoomHeader*)((const u8*)D_801375BC.def -
                                               offsetof(RoomHeader, load));
    s32 side;

    s_SlideArm = 0;
    if (!g_RoomSlide || !NoFadeAllowed() ||
        !RoomSlide_Can(&g_api.o.rooms[g_LastRoom.room], nw, &side) ||
        side != (g_PlayerX < g_Tilemap.x)) {
        return false;
    }
    s_SlideArm = 1;
    s_SlideSide = side;
    g_SlideRoom = g_LastRoom.room;
    return true;
}

// Wide view camera: the original follow and clamp rules, with the scroll
// range widened so the whole view stays inside the room. A room smaller than
// the view is centred. The player screen position is always derived from the
// world position, because the scroll is no longer page aligned at room load.
// The right stick moves the view up to look_stick_range_px (look_x, look_y):
// the follow keeps its own base scroll, the look is added and clamped to the
// room. Only the camera moves: world positions and collisions stay, but the
// camera-bound spawn window moves with the view, as when the player walks.
static void WideCamera(void) {
    // the range of the last frame and its room: a range that collapses to
    // its centre inside the same room (a script or a lock narrows the
    // camera, as ST0 before the Dracula dialogue) pans there 2 px a frame
    // instead of one jump. A room load snaps, and so does a lock in the
    // first half second of a room (an entry lock).
    static s32 last_lo, last_hi, last_room = -1, age, ease;
    // the look offset, its frame (one step a frame: this runs more than once
    // in some frames) and the part of it in the vertical scroll now
    static s32 look_x, look_y, look_frame = -1, put_y;
    // the vertical range of the last frame and the view offset left from a
    // change of it: a lock that changes the range inside the room (ST0 room
    // 0 at x 848: 512 rows to the top 256) moves the view 2 px a frame, so
    // the PS1 bar above the room slides in with the art instead of a 20 px
    // jump; the offset follows the player, so a fall cannot outrun it. ST0
    // room 0 holds the view instead (g_WideHoldY)
    static s32 last_lo_y, last_hi_y, ease_y;
    // the room slide: its frame, its length in frames (0: none), the view
    // offset at its start and the game frame of the last step
    static s32 slide_t, slide_n, slide_d, slide_frame;
    s32 lo, hi, scroll, room, start = 0;

    // the 16:9 ST0 throne: the PS1 range, the sides are scenery
    bool throne = Wide_St0Throne();
    Wide_ScrollRange(g_Tilemap.x, throne ? DISP_STAGE_W : g_Tilemap.width,
                     256, throne ? 0 : g_WideX, 0, 256, &lo, &hi);
    // a dark corridor opens the range past the room edge
    for (s32 side = 0; !throne && side < 2; side++) {
        const CorridorSeam* seam = Corridor_Seam(side);
        if (seam) {
            s32 open = Corridor_Open(Corridor_Lat(
                g_PlayerY, (seam->row - g_Tilemap.top) * 256));
            if (side) {
                hi += open;
            } else {
                lo -= open;
            }
        }
    }
    scroll = g_PlayerX - g_unkGraphicsStruct.unk14;
    if (scroll < lo) {
        scroll = lo;
    } else if (scroll > hi) {
        scroll = hi;
    }
    room = g_StageId << 16 | g_Tilemap.left << 8 | g_Tilemap.top;
    age = room == last_room ? age + 1 : 0;
    if (age == 0 || lo != hi) {
        ease = 0;
    } else if (last_lo != last_hi && age > 30) {
        ease = 1;
    }
    last_room = room;
    last_lo = lo;
    last_hi = hi;
    if (age == 0) { // a room load: the view starts at the player
        look_x = look_y = put_y = 0;
        slide_n = slide_t = slide_d = 0;
        g_SlideSide = -1;
        start = s_SlideArm; // the room load of RoomSlide_Start: used once
        s_SlideArm = 0;
    } else if (look_frame != g_GameTimer) {
        int rx, ry, dead = g_LookDead * 32767 / 100;
        look_frame = g_GameTimer;
        PortMenu_RightStick(&rx, &ry);
        if (g_CutsceneHasControl || g_DemoMode != Demo_None) {
            rx = ry = 0; // eases back
        }
        look_x = Wide_LookStep(look_x, rx, dead, g_LookRange);
        look_y = Wide_LookStep(look_y, ry, dead, g_LookRange);
    }
    if (ease && !slide_n) {
        s32 cur = g_Tilemap.scrollX.i.hi;
        if (scroll > cur + 2) {
            scroll = cur + 2;
        } else if (scroll < cur - 2) {
            scroll = cur - 2;
        } else {
            ease = 0;
        }
    }
    if (!ease) { // the player stays 32 px inside the view
        scroll = Wide_LookClamp(scroll, (CLAMP(scroll + look_x, lo, hi)) - scroll,
                                g_PlayerX, 32 - g_WideX, 224 + g_WideX);
    }
    // The room slide. The room load keeps the picture: the view starts
    // where the player has the screen x of the last frame, a place outside
    // the range of this room, so the room that was left fills the screen
    // (4CE2C.c ApronPass draws it). That offset runs out by Wide_SlideLeft.
    // The camera follows the player below it as always, and the player
    // moves as always.
    if (start && !throne) {
        slide_n = Wide_SlideFrames(g_RoomSlideTime);
        slide_t = 0;
        slide_frame = g_GameTimer;
        slide_d = g_PlayerX - s_SlideScreenX - scroll;
        g_SlideSide = s_SlideSide;
        fprintf(stderr, "[slide] room %d to %d: %d px, %d frames\n",
                g_SlideRoom, g_LastRoom.room, slide_d, slide_n);
    }
    if (slide_n) {
        if (slide_frame != (s32)g_GameTimer) {
            slide_frame = g_GameTimer;
            slide_t++;
        }
        g_SlideLeft = Wide_SlideLeft(slide_t, slide_n);
        if (slide_t >= slide_n) {
            slide_n = 0;
            g_SlideSide = -1;
        } else {
            scroll = Wide_SlideScroll(scroll, slide_d, g_SlideLeft, g_PlayerX,
                                      DISP_STAGE_W, g_WideX);
        }
    }
    g_Tilemap.scrollX.i.hi = scroll;
    PLAYER.posX.i.hi = g_PlayerX - scroll;

    Wide_BandRange(g_Tilemap.y, g_Tilemap.height, 240, g_WideY, 4, 252,
                   g_WideBandTop, g_WideBandBottom, &lo, &hi);
    scroll = Wide_FollowY(g_Tilemap.scrollY.i.hi - put_y, g_PlayerY, lo, hi,
                          g_Tilemap.y, g_unkGraphicsStruct.unk24 != 0);
    bool psxBars = Wide_StageHasPsxBars(lo, hi);
    // Keep the original Y in the PS1 clip, on a snap or during a room slide.
    put_y = psxBars || g_unkGraphicsStruct.unk24 || scroll < lo || scroll > hi
                ? 0
                : Wide_LookClamp(scroll, (CLAMP(scroll + look_y, lo, hi)) - scroll,
                                 g_PlayerY, 56, 200) -
                      scroll;
    scroll += put_y;
    s32 hold_y = 0;
#ifdef VERSION_PC
    s32 trim_hold;
    s32 view_y = Wide_ClampStageY(scroll, lo, hi, &trim_hold);
    // ST0 room 0 (the stairs, the hall, the Dracula fight; 512 rows tall):
    // the view stays at or below the first row the PS1 shows under its top
    // bar (lo + 20, the view at the gate), so no black bar is drawn at the
    // top (owner). The camera keeps its PS1 place (a jump, the lock at
    // x 848 that makes the room 256 rows tall), so the Dracula fight keeps
    // its PS1 coordinates; Wide_BandClip draws the stage hold_y rows
    // higher (g_WideHoldY).
    s32 hold = !psxBars && g_StageId == STAGE_ST0 && g_Tilemap.y == 0 &&
               g_Tilemap.vSize > 1 && g_DemoMode == Demo_None;
    if (age <= 30 || g_unkGraphicsStruct.unk24 || g_CutsceneHasControl ||
        g_DemoMode != Demo_None || hold || psxBars) {
        ease_y = 0;
    } else if (lo != last_lo_y || hi != last_hi_y) {
        ease_y = g_Tilemap.scrollY.i.hi - view_y;
    }
    last_lo_y = lo;
    last_hi_y = hi;
    ease_y -= CLAMP(ease_y, -2, 2);
    view_y += ease_y;
    // Remove the view adjustment with the look offset on the next update.
    put_y += view_y - scroll;
    scroll = view_y;
    hold_y = hold ? MAX(lo + 20 - scroll, 0) : ease_y ? 0 : trim_hold;
#endif
    // near a corridor seam the camera takes one height, so both rooms show
    // the same picture at the change
    for (s32 side = 0; side < 2; side++) {
        const CorridorSeam* seam = Corridor_Seam(side);
        if (!seam) {
            continue;
        }
        s32 by = (seam->row - g_Tilemap.top) * 256;
        s32 n = side ? g_Tilemap.hSize * 256 + CORRIDOR_LEN - g_PlayerX
                     : g_PlayerX + CORRIDOR_LEN;
        if (!Corridor_Lat(g_PlayerY, by)) {
            s32 d = CLAMP(by + 4, lo, hi) - scroll;
            d = (s32)(d * Corridor_Sm(1 - n / 128.0f) + (d < 0 ? -.5f : .5f));
            scroll += d;
            put_y += d; // removed on the next update
        }
    }
    g_Tilemap.scrollY.i.hi = scroll;
    PLAYER.posY.i.hi = g_PlayerY - scroll;
    // the art rows on the screen: the clip hides the empty band of a room
    // shorter than the view
    Wide_BandClip(g_Tilemap.y + g_WideBandTop - scroll,
                  g_Tilemap.height - g_WideBandBottom - scroll, hold_y);
}
#endif

s32 func_800F0CD8(s32 arg0) {
#ifdef PLATFORM_PSYZ
    static bool s_WasWide;
#endif
    s32 var_s0;
    s32 ret;
    // Remaining vars might be fake. Not needed on PSP.
    s16 temp_a3;
    s32 temp_a0;
    s16 temp_a2;

    if (!g_unkGraphicsStruct.unk20) {
        if (D_80097C98 == 2) {
            ret = SetNextRoomToLoad(g_Tilemap.left + (PLAYER.posX.i.hi >> 8),
                                    g_Tilemap.top + (PLAYER.posY.i.hi >> 8));
            D_801375BC.pos.x = PLAYER.posX.i.hi & 0xFF;
            D_801375BC.pos.y = PLAYER.posY.i.hi & 0xFF;
            return ret;
        }
        if (arg0) {
#ifdef PLATFORM_PSYZ
            // A hit throws the player back; at a door in the room edge that
            // carried him into the next room. The edge holds while the hit
            // lasts (the clamp below); walking through still works.
#define KNOCKBACK_STOPS_AT_EDGE() (PLAYER.step == Player_Hit)
#else
#define KNOCKBACK_STOPS_AT_EDGE() 0
#endif
#ifdef PLATFORM_PSYZ
            s32 arenaMargin = Wide_St0ArenaMargin();
            if (arenaMargin) {
                // The wide throne is one arena. Its sides do not have exits.
                g_PlayerX = CLAMP(g_PlayerX, -arenaMargin,
                                  DISP_STAGE_W + arenaMargin - 1);
            }
            // a dark corridor moves the exit CORRIDOR_LEN px out
            s32 lo = g_Tilemap.x, hi = g_Tilemap.width;
            bool corridor[2];
            s_CorridorShift = 0;
            for (s32 side = 0; side < 2; side++) {
                const CorridorSeam* seam = Corridor_Seam(side);
                corridor[side] =
                    seam && !Corridor_Lat(g_PlayerY,
                                          (seam->row - g_Tilemap.top) * 256);
            }
            if (corridor[0]) {
                lo = Corridor_Exit(0, g_Tilemap.width);
            }
            if (corridor[1]) {
                hi = Corridor_Exit(1, g_Tilemap.width);
            }
            if (!arenaMargin && g_PlayerX < lo) {
#else
            if (g_PlayerX < g_Tilemap.x) {
#endif
                ret = KNOCKBACK_STOPS_AT_EDGE() ? 0 : SetNextRoomToLoad(
                    g_Tilemap.left - 1, g_Tilemap.top + (g_PlayerY >> 8));
                if (ret) {
#if TARGET == TARGET_PSP
                    if (PLAYER.posX.i.hi < 4) {
                        PLAYER.posX.i.hi = -1;
                        PLAYER.posX.i.lo = 0;
                    }
#endif
#ifdef PLATFORM_PSYZ
                    if (corridor[0]) {
                        s_CorridorShift = Corridor_Shift(0);
                    }
#endif
                    D_801375BC.pos.x = PLAYER.posX.i.hi + 256;
                    D_801375BC.pos.y = PLAYER.posY.i.hi;
                    g_Player.unk78 = 1;
                    return ret;
                } else {
#ifdef PLATFORM_PSYZ
                    g_PlayerX = lo;
#else
                    g_PlayerX = g_Tilemap.x;
#endif
                    PLAYER.posX.i.hi = 0;
                }
            }
#ifdef PLATFORM_PSYZ
            if (!arenaMargin && g_PlayerX >= hi) {
#else
            if (g_PlayerX >= g_Tilemap.width) {
#endif
                ret = KNOCKBACK_STOPS_AT_EDGE() ? 0 : SetNextRoomToLoad(
                    g_Tilemap.right + 1, g_Tilemap.top + (g_PlayerY >> 8));
                if (ret) {
#if TARGET == TARGET_PSP
                    if (PLAYER.posX.i.hi > 252) {
                        PLAYER.posX.i.hi = 256;
                        PLAYER.posX.i.lo = 0;
                    }
#endif
#ifdef PLATFORM_PSYZ
                    if (corridor[1]) {
                        s_CorridorShift = Corridor_Shift(1);
                    }
#endif
                    D_801375BC.pos.x = PLAYER.posX.i.hi - 256;
                    D_801375BC.pos.y = PLAYER.posY.i.hi;
                    g_Player.unk78 = 1;
                    return ret;
                } else {
#ifdef PLATFORM_PSYZ
                    g_PlayerX = hi - 1;
#else
                    g_PlayerX = g_Tilemap.width - 1;
#endif
                    PLAYER.posX.i.hi = 255;
                }
            }
        } else {
            goto block_25;
        }
    }
    if (!g_unkGraphicsStruct.unk2C) {
        if (g_PlayerY < g_Tilemap.y + 4) {
            ret = SetNextRoomToLoad(
                g_Tilemap.left + (g_PlayerX >> 8), g_Tilemap.top - 1);
            if (ret) {
                D_801375BC.pos.x = PLAYER.posX.i.hi;
                D_801375BC.pos.y = PLAYER.posY.i.hi + 208;
                g_PlayerY -= 128;
                g_Player.unk78 = 2;
                return ret;
            } else {
                g_PlayerY = g_Tilemap.y + 4;
                PLAYER.posY.i.hi = 0;
            }
        }
        var_s0 = 48;
        if (!(g_Player.vram_flag & TOUCHING_GROUND) &&
            !(g_Player.status &
              (PLAYER_STATUS_BAT_FORM | PLAYER_STATUS_MIST_FORM))) {
            var_s0 = 24;
        }
        if (g_PlayerY >= g_Tilemap.height - var_s0 + 20) {
            ret = SetNextRoomToLoad(
                g_Tilemap.left + (g_PlayerX >> 8), g_Tilemap.bottom + 1);
            if (ret) {
                D_801375BC.pos.x = PLAYER.posX.i.hi;
                D_801375BC.pos.y = PLAYER.posY.i.hi - (256 - var_s0);
                g_PlayerY += 0x80;
                g_Player.unk78 = 2;
                return ret;
            } else {
                g_PlayerY = g_Tilemap.height - var_s0 + 0x13;
                PLAYER.posY.i.hi = 271 - var_s0;
            }
        }
    }
block_25:
#ifdef PLATFORM_PSYZ
    // The room hand-off above needs no change: pos + scroll is world + 256
    // and the room load keeps only the low 8 bits, so any scroll works.
    if (g_WideX || g_WideY) {
        s_WasWide = true;
        WideCamera();
        return 0;
    }
    g_SlideSide = -1; // no room slide outside the wide view
#endif
    if (g_PlayerX < g_Tilemap.x + g_unkGraphicsStruct.unk14) {
        if (arg0 && g_Tilemap.hSize != 1) {
            if (g_Tilemap.x + g_unkGraphicsStruct.unk14 <
                g_PlayerX + D_801375A4) {
                PLAYER.posX.i.hi += g_PlayerX + D_801375A4 -
                                    (g_Tilemap.x + g_unkGraphicsStruct.unk14);
            }
        }
        g_Tilemap.scrollX.i.hi = g_Tilemap.x;
    } else if (g_Tilemap.width + g_unkGraphicsStruct.unk14 - 256 < g_PlayerX) {
        if (arg0 && g_Tilemap.hSize != 1) {
            if (g_PlayerX + D_801375A4 <
                g_Tilemap.width + g_unkGraphicsStruct.unk14 - 256) {
                PLAYER.posX.i.hi +=
                    g_PlayerX + D_801375A4 -
                    (g_Tilemap.width + g_unkGraphicsStruct.unk14 - 256);
            }
        }
        g_Tilemap.scrollX.i.hi = g_Tilemap.width - 256;
    } else {
        g_Tilemap.scrollX.i.hi = g_PlayerX - g_unkGraphicsStruct.unk14;
        PLAYER.posX.i.hi = g_unkGraphicsStruct.unk14;
    }
#ifdef PLATFORM_PSYZ
    if (s_WasWide) {
        // The stock edge branches assume the previous scroll was stock too.
        PLAYER.posX.i.hi = g_PlayerX - g_Tilemap.scrollX.i.hi;
        s_WasWide = false;
    }
#endif
    if (g_unkGraphicsStruct.unk24 != 0) {
        if (g_PlayerY < g_Tilemap.y + 140) {
            g_Tilemap.scrollY.i.hi = g_Tilemap.y + 4;
            PLAYER.posY.i.hi = g_PlayerY - g_Tilemap.scrollY.i.hi;
        } else if (g_Tilemap.height - 116 < g_PlayerY) {
            g_Tilemap.scrollY.i.hi = g_Tilemap.height - 252;
            PLAYER.posY.i.hi = g_PlayerY - g_Tilemap.scrollY.i.hi;
        } else {
            g_Tilemap.scrollY.i.hi = g_PlayerY - 136;
            PLAYER.posY.i.hi = 136;
        }
    } else if (g_PlayerY < g_Tilemap.y + 140) {
        if (g_Tilemap.scrollY.i.hi - (g_PlayerY - 136) >= 4 &&
            g_Tilemap.y + 8 < g_Tilemap.scrollY.i.hi) {
            g_Tilemap.scrollY.i.hi -= 4;
            PLAYER.posY.i.hi += 4;
        } else if (g_Tilemap.scrollY.i.hi < g_Tilemap.y && g_Tilemap.y != 0) {
            g_Tilemap.scrollY.i.hi += 4;
            PLAYER.posY.i.hi -= 4;
        } else {
// From here down, things get funky. There is no difference between
// what is done in these two versions, but PSP is straightforward while
// the non-psp relies on temp variables, meaningless self-assigns, and
// do-while(0). There might be some trick to unify these, but it's not
// evident so far. It's possible the real code is somewhere in between.
// Perhaps Saturn or X360 version could someday reveal the truth.
// Or just someone REALLY clever coming along ;). Good luck!
#if TARGET == TARGET_PSP
            g_Tilemap.scrollY.i.hi = g_Tilemap.y + 4;
            PLAYER.posY.i.hi = g_PlayerY - g_Tilemap.scrollY.i.hi;
        }
    } else {
        if (g_Tilemap.height - 116 < g_PlayerY) {
            g_Tilemap.scrollY.i.hi = g_Tilemap.height - 252;
            PLAYER.posY.i.hi = g_PlayerY - g_Tilemap.scrollY.i.hi;
        } else if (g_Tilemap.scrollY.i.hi - (g_PlayerY - 136) >= 4) {
            g_Tilemap.scrollY.i.hi = g_Tilemap.scrollY.i.hi - 4;
            PLAYER.posY.i.hi = PLAYER.posY.i.hi + 4;
        } else {
            g_Tilemap.scrollY.i.hi = g_PlayerY - 136;
            PLAYER.posY.i.hi = 136;
        }
    }
#else
            temp_a2 = g_Tilemap.y + 4;
            g_Tilemap.scrollY.i.hi = temp_a2;
            PLAYER.posY.i.hi = g_PlayerY - g_Tilemap.scrollY.i.hi;
        }
    } else {
        temp_a2 = g_Tilemap.scrollY.i.hi;
        temp_a3 = PLAYER.posY.i.hi;
        g_Tilemap.scrollY.i = g_Tilemap.scrollY.i;
        temp_a0 = temp_a2 << 16;
        if (g_Tilemap.height - 116 < g_PlayerY) {
            do {
                g_Tilemap.scrollY.i.hi = g_Tilemap.height - 252;
                PLAYER.posY.i.hi = g_PlayerY - g_Tilemap.scrollY.i.hi;
            } while (0);
        } else if ((temp_a0 >> 16) - (g_PlayerY - 136) >= 4) {
            g_Tilemap.scrollY.i.hi = temp_a2 - 4;
            PLAYER.posY.i.hi = temp_a3 + 4;
        } else {
            g_Tilemap.scrollY.i.hi = g_PlayerY - 136;
            PLAYER.posY.i.hi = 136;
        }
    }
#endif
#ifdef PLATFORM_PSYZ
    {
        // 4:3: a tall room stops at tile rows 1 and N-2 (C95, as WideCamera)
        s32 lo, hi, hold;
        s32 scroll = g_Tilemap.scrollY.i.hi;

        Wide_BandRange(g_Tilemap.y, g_Tilemap.height, 240, g_WideY, 4, 252,
                       g_WideBandTop, g_WideBandBottom, &lo, &hi);
        scroll = Wide_ClampStageY(scroll, lo, hi, &hold);
        if (scroll != g_Tilemap.scrollY.i.hi) {
            g_Tilemap.scrollY.i.hi = scroll;
            PLAYER.posY.i.hi = g_PlayerY - scroll;
        }
    }
    Wide_BandClip(g_Tilemap.y + g_WideBandTop - g_Tilemap.scrollY.i.hi,
                  g_Tilemap.height - g_WideBandBottom -
                      g_Tilemap.scrollY.i.hi,
                  0);
#endif
    return 0;
}

// Stripped on PSP; only called in HD.
void func_800F1424(void) {
    if (g_pads[1].tapped & PAD_R1) {
        g_Tilemap.flags ^= 2;
    }
    if (g_pads[1].tapped & PAD_L1) {
        g_Tilemap.flags ^= 1;
    }
    if ((g_pads[1].tapped & PAD_L2) && (g_BgLayers[0].tileDef != 0)) {
        g_BgLayers[0].flags ^= 1;
    }
}

// original name: PSX_POSITION_GET
void func_800F14CC(void) {
    RoomTeleport* temp_a2;
    s32 temp_a1;
    s32 newY;

#ifdef PLATFORM_PSYZ
    if (g_WarpTarget.active) {
        // cheat teleport: own room and position, no teleport table row
        D_801375BC.def = &Cheat_WarpRoom()->load;
        return;
    }
#endif
    if (D_8003C730 == 1) {
        PLAYER.posX.i.hi = 0x80;
        PLAYER.posY.i.hi = 0xA4;
        if (g_StageId & STAGE_INVERTEDCASTLE_FLAG) {
            PLAYER.posY.i.hi += 0x10;
        }
        SetNextRoomToLoad(g_Tilemap.left, g_Tilemap.top);
        return;
    }
    if (D_8003C730 == 2) {
        PLAYER.posX.i.hi = 0x74;
        PLAYER.posY.i.hi = 0xA4;
        SetNextRoomToLoad(g_Tilemap.left, g_Tilemap.top);
        return;
    }
    temp_a2 = ROOM_TELEPORT(D_8006C374);

    // TODO: !FAKE Ugly casts, need to work this out.
    D_801375BC.def =
        &((RoomHeader*)((u8*)g_api.o.rooms + temp_a2->roomId))->load;
    PLAYER.posX.i.hi = temp_a2->x;
    PLAYER.posY.i.hi = temp_a2->y;
#ifdef PLATFORM_PSYZ
    // Richter/Maria new game (row 0x11, NO3 room 0, x 112) would stand on
    // the Saturn hatch (tiles col 7-8 = x 112..143, row 42), shut until the
    // Laboratory button (e_trapdoor.h)
    if ((g_StageId == STAGE_NO3 || g_StageId == STAGE_NP3) &&
        D_8006C374 == 0x11 &&
        g_PlayableCharacter != PLAYER_ALUCARD) {
        // the new game (C158): outside the gate, where NO3's
        // EntityCastleDoorTransition starts the run in (x 8; PROLOGUE_DONE
        // needs x < 80 or the run would not start)
        PLAYER.posX.i.hi = g_CastleFlags[PROLOGUE_COMPLETE] ? 176 : 8;
    }
#endif

    if (g_StageId & STAGE_INVERTEDCASTLE_FLAG) {
        temp_a1 =
            (D_801375BC.def - 1)->objLayoutId - (D_801375BC.def - 1)->tilesetId;
        PLAYER.posX.i.hi =
            (((D_801375BC.def - 1)->objGfxId -
              (D_801375BC.def - 1)->tileLayoutId + 1)
             << 8) -
            temp_a2->x;
        newY = (temp_a1 << 8) - (temp_a2->y & 0xFF00);
        if (D_80097C98 == 4) {
            newY |= 0x47;
        } else if (g_StageId == STAGE_RCEN) {
            newY |= 0xD0;
        } else if ((g_StageId == STAGE_RNO0) && (D_8006C374 == 7)) {
            newY |= 0x30;
        } else if (D_8006C374 == 8) {
            newY = 0xB3;
        } else if (newY == 0) {
            if (temp_a1 != 0) {
                newY = 0x88;
            } else {
                newY = 0x84;
            }
        } else if (newY == temp_a1) {
            newY |= 0x84;
        } else {
            newY |= 0x88;
        }
        PLAYER.posY.i.hi = newY;
    }
#ifdef PLATFORM_PSYZ
    // the arrival room may be the moved part of a stitched room
    PLAYER.posX.i.hi += RoomStitch_ArrivalDx(
        temp_a2->roomId / sizeof(RoomHeader),
        g_StageId & STAGE_INVERTEDCASTLE_FLAG);
#endif
}

// original name: PSX_TO_STAGE_NO_GET
s32 func_800F16D0(void) {
    s32 stageId;
    RoomTeleport* tele;

#ifdef PLATFORM_PSYZ
    if (g_WarpTarget.active) {
        return g_WarpTarget.stage; // cheat teleport
    }
#endif
    if (D_8003C730 != 0)
        return g_StageId;
    else if (D_80097C98 == 4)
        return STAGE_RTOP;
    else if (D_80097C98 == 5)
        return STAGE_TOP;
    else if (D_80097C98 == 6)
        return STAGE_LIB;
    else {
        tele = ROOM_TELEPORT(D_8006C374);
        stageId = tele->stageId;
        if (g_StageId & STAGE_INVERTEDCASTLE_FLAG) {
            stageId ^= STAGE_INVERTEDCASTLE_FLAG;
        }
        return stageId;
    }
}

static void writeColorToBuffer(
    u8* buffer, s32 offsetX, s32 offsetY, s32 colorIndex) {
    // Pixels are stored 2 per byte
    s32 bufferIndex = (offsetX / PIXELS_PER_BYTE) + (offsetY * 4);

    if (!(offsetX & 1)) {
        buffer[bufferIndex] = (buffer[bufferIndex] & 0xF0) + colorIndex;
    } else {
        buffer[bufferIndex] = (buffer[bufferIndex] & 0xF) + (colorIndex << 4);
    }
}

static s32 readColorFromBuffer(u8* buffer, s32 offsetX, s32 offsetY) {
    s32 bufferIndex = (offsetX / PIXELS_PER_BYTE) + (offsetY * 4);

    if (!(offsetX & 1)) {
        return buffer[bufferIndex] & 0xF;
    } else {
        return (buffer[bufferIndex] & 0xF0) >> 4;
    }
}

static void copyMapTileColorsToBuffer(s32 tileX, s32 tileY, u8* buffer) {
    s32 offsetY, offsetX;
    u8* start;

    start = CASTLE_MAP_PTR;
    start += tileX * WIDTH_OF_MAP_TILE_IN_BYTES;
    start += tileY * (HEIGHT_OF_MAP_TILE_IN_PIXELS * WIDTH_OF_MAP_ROW_IN_BYTES);
    for (offsetY = 0; offsetY < 5; offsetY++) {
        for (offsetX = 0; offsetX < 4; offsetX++) {
            buffer[4 * offsetY + offsetX] =
                (start + offsetY * WIDTH_OF_MAP_ROW_IN_BYTES)[offsetX];
        }
    }
}

static void copyBufferToMapTile(s32 tileX, s32 tileY, u8* buffer) {
    s32 offsetY, offsetX;
    u8* start;

    start = CASTLE_MAP_PTR;
    start += tileX * WIDTH_OF_MAP_TILE_IN_BYTES;
    start += tileY * (HEIGHT_OF_MAP_TILE_IN_PIXELS * WIDTH_OF_MAP_ROW_IN_BYTES);
    for (offsetY = 0; offsetY < 5; offsetY++) {
        for (offsetX = 0; offsetX < 4; offsetX++) {
            (start + offsetY * WIDTH_OF_MAP_ROW_IN_BYTES)[offsetX] =
                buffer[(4 * offsetY) + offsetX];
        }
    }
}

void resetMapTileOnCastleBlueprint(s32 tileX, s32 tileY) {
    u8 buffer[4 * 5];
    s32 offsetY, offsetX;

    copyMapTileColorsToBuffer(tileX, tileY, buffer);
    for (offsetY = 0; offsetY < 4; offsetY++) {
        for (offsetX = 0; offsetX < 5; offsetX++) {
            writeColorToBuffer(buffer, offsetX, offsetY, 0);
        }
    }
    copyBufferToMapTile(tileX, tileY, buffer);
}

void paintMapTileOnCastleBlueprint(s32 tileX, s32 tileY, s32 colorIndex) {
    u8 buffer[4 * 5];
    s32 offsetY, offsetX;

    copyMapTileColorsToBuffer(tileX, tileY, buffer);
    for (offsetY = 0; offsetY < 4; offsetY++) {
        for (offsetX = 0; offsetX < 5; offsetX++) {
            if (colorIndex == 1 && offsetX == 0) {
                writeColorToBuffer(buffer, offsetX, offsetY, 0);
            } else if (colorIndex != 2 && offsetX == 4) {
                writeColorToBuffer(buffer, offsetX, offsetY, 0);
            } else {
                writeColorToBuffer(buffer, offsetX, offsetY, 1);
            }
        }
    }
    copyBufferToMapTile(tileX, tileY, buffer);
}

void repaintMapTilesOnCastleBlueprint(s32 invertedCastleIndicator) {
    // In the Underground Caverns, there is a vertical asymmetry in what tiles
    // are expected to be revealed by normal player movement in certain rooms.
    // Because of this asymmetry, the contours of the revealed map won't exactly
    // match between both castles. To rectify this, certain map tiles are
    // repainted on the castle blueprint to match the expected reveals for that
    // version of the castle.
    //
    // This function is called whenever a player loads a new stage, but will
    // only result in a noticeable change to the castle blueprint when the
    // player changes castles.
    if (invertedCastleIndicator == 0) {
        // Underground Caverns, Left Ferryman Route
        resetMapTileOnCastleBlueprint(14, 43);
        resetMapTileOnCastleBlueprint(16, 43);
        // Underground Caverns, Right Ferryman Route
        resetMapTileOnCastleBlueprint(43, 42);
        resetMapTileOnCastleBlueprint(44, 42);
        resetMapTileOnCastleBlueprint(45, 42);
        resetMapTileOnCastleBlueprint(48, 42);
    } else {
        // Reverse Caverns
        paintMapTileOnCastleBlueprint(14, 43, 0);
        paintMapTileOnCastleBlueprint(16, 43, 1);
        paintMapTileOnCastleBlueprint(43, 42, 2);
        paintMapTileOnCastleBlueprint(44, 42, 2);
        paintMapTileOnCastleBlueprint(45, 42, 2);
        paintMapTileOnCastleBlueprint(48, 42, 2);
    }
}

void func_800F1B08(s32 tileX, s32 tileY, s32 arg2) {
#define VramPosX 0x340
#define VramPosY 0x100
    RECT rect;
    u8 buffer1[20];
    u8 buffer2[20];
    s32 x;
    s32 y;
    s32 colorIndex;
    u8* src;
    u8* dst;
    u8* buffer;

    if (g_StageId & STAGE_INVERTEDCASTLE_FLAG) {
        tileX = 0x3F - tileX;
        tileY = 0x3F - tileY;
    }
    buffer = buffer1;
    rect.x = VramPosX + tileX;
    rect.y = VramPosY + tileY * 4;
    rect.w = 2;
    rect.h = 5;
    StoreImage(&rect, (u_long*)buffer);
    DrawSync(0);
    src = CASTLE_MAP_PTR;
    src += tileX * WIDTH_OF_MAP_TILE_IN_BYTES;
    src += tileY * HEIGHT_OF_MAP_TILE_IN_PIXELS * WIDTH_OF_MAP_ROW_IN_BYTES;

    for (y = 0; y < 5; y++) {
        for (x = 0; x < 4; x++) {
            buffer2[4 * y + x] = (src + y * WIDTH_OF_MAP_ROW_IN_BYTES)[x];
        }
    }

    if (arg2 == 0) {
        for (y = 0; y < 5; y++) {
            for (x = 0; x < 5; x++) {
                colorIndex = readColorFromBuffer(buffer, x, y);
                if (colorIndex == 0 || colorIndex == 3 || colorIndex == 13) {
                    colorIndex = readColorFromBuffer(buffer2, x, y);
                    if (colorIndex == 2) {
                        colorIndex = 1;
                    }
                    if (colorIndex == 0) {
                        writeColorToBuffer(buffer, x, y, 14);
                    } else {
                        writeColorToBuffer(buffer, x, y, colorIndex);
                    }
                }
            }
        }
    } else {
        for (y = 0; y < 5; y++) {
            for (x = 0; x < 5; x++) {
                if (readColorFromBuffer(buffer, x, y) == 0) {
                    if (readColorFromBuffer(buffer2, x, y) == 0) {
                        writeColorToBuffer(buffer, x, y, 13);
                    } else {
                        writeColorToBuffer(buffer, x, y, 3);
                    }
                }
            }
        }
    }
    LoadTPage(
        (u_long*)buffer, 0, 0, VramPosX + tileX, VramPosY + tileY * 4, 8, 5);
}

void DrawSecretPassageOnMap(s32 x, s32 y, s32 dir) {
#define VramPosX 0x340
#define VramPosY 0x100
    RECT rect;
    u8 buf[20];
    u8* bitmap = buf;

    rect.x = x + VramPosX;
    rect.y = y * 4 + VramPosY;
    rect.w = 2;
    rect.h = 5;
    StoreImage(&rect, (u_long*)bitmap);
    DrawSync(0);
    if (dir == WALL_TOP) {
        writeColorToBuffer(bitmap, 2, 0, readColorFromBuffer(bitmap, 2, 1));
    }
    if (dir == WALL_LEFT) {
        writeColorToBuffer(bitmap, 0, 2, readColorFromBuffer(bitmap, 1, 2));
    }
    if (dir == WALL_BOTTOM) {
        writeColorToBuffer(bitmap, 2, 4, readColorFromBuffer(bitmap, 2, 3));
    }
    if (dir == WALL_RIGHT) {
        writeColorToBuffer(bitmap, 4, 2, readColorFromBuffer(bitmap, 3, 2));
    }
    LoadTPage((u_long*)bitmap, 0, 0, x + VramPosX, y * 4 + VramPosY, 8, 5);
}

// clang-format off
u8 D_800A2BC0[] = {
    12, 34, WALL_LEFT,   NZ0_SECRET_WALL_OPEN,    RNZ0_SECRET_WALL_OPEN,
    12, 34, WALL_BOTTOM, NZ0_SECRET_FLOOR_OPEN,   RNZ0_SECRET_CEILING_OPEN,
    32, 40, WALL_RIGHT,  CHI_DEMON_SWITCH,        RCHI_DEMON_SWITCH,
    37, 41, WALL_LEFT,   CHI_SECRET_WALL_OPEN,    RCHI_SECRET_WALL_OPEN,
    43, 11, WALL_LEFT,   NZ1_LOWER_WALL_OPEN,     RNZ1_LOWER_WALL_OPEN,
    50, 11, WALL_RIGHT,  NZ1_UPPER_WALL_OPEN,     RNZ1_UPPER_WALL_OPEN,
    11, 41, WALL_LEFT,   JEWEL_SWORD_ROOM_OPEN,   JEWEL_ROOM_OPEN,
    21, 22, WALL_BOTTOM, ARE_ELEVATOR_ACTIVATED,  RARE_ELEVATOR_ACTIVATED,
    20, 21, WALL_TOP,    ARE_SECRET_CEILING_OPEN, RARE_SECRET_FLOOR_OPEN,
    29, 22, WALL_RIGHT,  NO2_SECRET_WALL_OPEN,    RNO2_SECRET_WALL_OPEN,
    19, 19, WALL_TOP,    NO2_SECRET_CEILING_OPEN, RNO2_SECRET_FLOOR_OPEN,
    35, 8,  WALL_TOP,    TOP_SECRET_STAIRS,       RTOP_SECRET_STAIRS,
    39, 39, WALL_BOTTOM, NO4_SECRET_FLOOR_OPEN,   RNO4_SECRET_CEILING_OPEN,
    36, 27, WALL_LEFT,   NO4_SECRET_WALL_OPEN,    RNO4_SECRET_WALL_OPEN,
    32, 26, WALL_BOTTOM, CEN_OPEN,                RCEN_OPEN,
    0x00, // terminator
};
// clang-format on

void RevealSecretPassageOnMap(s32 playerTileX, s32 playerTileY, s32 flagId) {
    u8* ptr;

    if (g_StageId & STAGE_INVERTEDCASTLE_FLAG) {
        playerTileX = 0x3F - playerTileX;
        playerTileY = 0x3F - playerTileY;
    }
    ptr = D_800A2BC0;
    while (*ptr) {
        s32 tileX = *ptr++;
        s32 tileY = *ptr++;
        s32 dir = *ptr++;
        s32 castleFlagId = *ptr++;
        s32 invertedCastleFlagId = *ptr++;

        if (g_StageId & STAGE_INVERTEDCASTLE_FLAG) {
            castleFlagId = invertedCastleFlagId;
        }

        if (castleFlagId != 0xFF) {
            if (flagId != 0xFFFF) {
                if (flagId == castleFlagId) {
                    DrawSecretPassageOnMap(tileX, tileY, dir);
                }
            } else if (tileX == playerTileX && tileY == playerTileY) {
                if (g_CastleFlags[castleFlagId]) {
                    DrawSecretPassageOnMap(tileX, tileY, dir);
                }
            }
        }
    }
}

void RevealSecretPassageAtPlayerPositionOnMap(s32 castleFlagId) {
#ifdef PLATFORM_PSYZ
    RevealSecretPassageOnMap(g_Tilemap.left + (Corridor_MapX() >> 8),
                             g_Tilemap.top + (g_PlayerY >> 8), castleFlagId);
#else
    RevealSecretPassageOnMap(g_Tilemap.left + (g_PlayerX >> 8),
                             g_Tilemap.top + (g_PlayerY >> 8), castleFlagId);
#endif
}

#ifdef PLATFORM_PSYZ
// From sotn-ultimate (renanbianchi), src/dra/5087C.c: reveal the ceilings over flooded routes.
// Coordinates are the six ferryman tiles in the local blueprint, rotated 180 degrees.
static const u8 reverseCavernsCeilings[][2] = {
    {49, 20}, {47, 20}, {20, 21}, {19, 21}, {18, 21}, {15, 21}};
#endif

// original name: all_map_check
void func_800F2014(void) {
    s32 tileX;
    s32 tileY;
    s32 subMap;
    s32 idx;
#ifdef PLATFORM_PSYZ
    s32 i;
#endif

    if (g_canRevealMap && (g_StageId != STAGE_ST0)) {
#ifdef PLATFORM_PSYZ
        tileX = g_Tilemap.left + (Corridor_MapX() >> 8);
#else
        tileX = g_Tilemap.left + (g_PlayerX >> 8);
#endif
        tileY = g_Tilemap.top + (g_PlayerY >> 8);
#ifdef PLATFORM_PSYZ
        do {
#endif
            subMap = 1 << ((3 - (tileX & 3)) * 2);
            idx = (tileX >> 2) + (tileY * 16);
            if (g_StageId & STAGE_INVERTEDCASTLE_FLAG) {
                idx += 2 * 4 * WIDTH_OF_MAP_ROW_IN_BYTES;
            }
            if (!(g_CastleMap[idx] & subMap)) {
                g_CastleMap[idx] |= subMap;
                g_RoomCount++;
                func_800F1B08(tileX, tileY, 0);
                RevealSecretPassageOnMap(tileX, tileY, 0xFFFF);
            }
#ifdef PLATFORM_PSYZ
            if (g_StageId != STAGE_RNO4) {
                break;
            }
            // Reveal a ceiling only from the cell directly below it.
            for (i = 0; i < LEN(reverseCavernsCeilings); i++) {
                if (tileX == reverseCavernsCeilings[i][0] &&
                    tileY - 1 == reverseCavernsCeilings[i][1]) {
                    break;
                }
            }
            tileY--;
        } while (i < LEN(reverseCavernsCeilings));
#endif
    }
}

#ifdef PLATFORM_PSYZ
// The map's VRAM page (832,256) also holds the atlas of the menu font, open in
// the shop and the pause menu. A cell painted under an open atlas damages the
// text, and closing the atlas puts the old map back (issue #60). So a bulk map
// paint closes the atlas, paints, and opens it again.
static int MapPageTake(void) {
    int font = LANG_MENU_FONT_ON();
    LANG_MENU_FONT(0);
    return font;
}
#endif

void func_800F2120(void) {
    s32 tileX;
    s32 tileY;
    s32 subMap;
    s32 idx;
#ifdef PLATFORM_PSYZ
    int font = MapPageTake();
#endif

    repaintMapTilesOnCastleBlueprint(g_StageId & STAGE_INVERTEDCASTLE_FLAG);
    ClearImage(&g_Vram.D_800ACDE8, 0, 0, 0);
    DrawSync(0);

    for (tileY = 0; tileY < 64; tileY++) {
        for (tileX = 0; tileX < 64; tileX++) {
            // sequence of 2 bit masks: 0xC0, 0x30, 0x0C, 0x03
            // 0b11000000, 0b110000, 0b1100, 0b11
            subMap = 3 << ((3 - (tileX & 3)) * 2);
            idx = (tileX >> 2) + (tileY * 16);

            if (g_StageId & STAGE_INVERTEDCASTLE_FLAG) {
                idx += 0x400;
            }
            // 0x55 and 0xAA are masks for even and odd bits.
            // 0x55 is 0b1010101
            if (g_CastleMap[idx] & (subMap & 0x55)) {
                func_800F1B08(tileX, tileY, 0);
                RevealSecretPassageOnMap(tileX, tileY, 0xFFFF);
                // 0xAA is 0b10101010
            } else if (g_CastleMap[idx] & (subMap & 0xAA)) {
                func_800F1B08(tileX, tileY, 1);
            }
        }
    }
#ifdef PLATFORM_PSYZ
    LANG_MENU_FONT(font);
#endif
}

static void func_800F223C(void) {
    g_StageId ^= STAGE_INVERTEDCASTLE_FLAG;
    func_800F2120();
    g_StageId ^= STAGE_INVERTEDCASTLE_FLAG;
}

u8 D_800A2C0C[] = {
    0x00, 0x06, 0x08, 0x26, 0x00, 0x00, 0x00, 0x00, 0x30, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80,
    0x7F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0xFF, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x98, 0xFF, 0xFF, 0x03, 0x00, 0x00, 0x00, 0x18, 0x98,
    0xFF, 0xF8, 0xE7, 0x07, 0x00, 0xC0, 0x18, 0xF8, 0xFF, 0x01, 0xFC, 0x07,
    0x00, 0xC0, 0xF8, 0x3F, 0x00, 0x00, 0xFC, 0x37, 0x00, 0xC0, 0x1F, 0x00,
    0x00, 0x00, 0xFC, 0x3F, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00, 0xE0, 0x3F,
    0x00, 0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0x00, 0xC0, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x38, 0x00, 0xC0, 0x00, 0x00, 0x00, 0x00, 0xE0, 0x3F,
    0x00, 0xC0, 0x00, 0x00, 0x00, 0x00, 0xE0, 0x3F, 0x00, 0xC4, 0x00, 0x00,
    0x00, 0x00, 0xFE, 0x3F, 0x00, 0xFF, 0x01, 0x00, 0x00, 0x00, 0xFE, 0x3F,
    0x80, 0x3F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x30, 0xC0, 0x03, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x3F, 0xE0, 0x00, 0x00, 0x00, 0xE0, 0x7F, 0x80, 0x3F,
    0x70, 0x00, 0x18, 0x00, 0x60, 0xFF, 0xFF, 0x3F, 0x38, 0xC0, 0xFF, 0xFF,
    0xFF, 0x03, 0x00, 0x38, 0x1C, 0xDF, 0x18, 0x38, 0x80, 0x01, 0x00, 0x30,
    0xFC, 0xFF, 0x03, 0x0E, 0x80, 0x00, 0x00, 0x30, 0x00, 0x01, 0x02, 0x06,
    0x80, 0x00, 0x00, 0x30, 0x80, 0x07, 0x02, 0x06, 0x80, 0x00, 0x00, 0x00,
    0x00, 0x0F, 0x03, 0x06, 0x80, 0x00, 0x00, 0x00, 0x00, 0x18, 0x02, 0x0E,
    0x80, 0x00, 0x00, 0x00, 0x00, 0x10, 0x02, 0x08, 0x80, 0x00, 0x00, 0x00,
    0x00, 0xF0, 0xE3, 0x0F, 0x80, 0x00, 0x00, 0x00, 0x00, 0xE0, 0xE1, 0x07,
    0x80, 0x00, 0x00, 0x00, 0x00, 0xC0, 0xFF, 0x07, 0x80, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x8E, 0xFF, 0xFF, 0x01, 0x00, 0x00, 0x0C, 0x80, 0xBF, 0xC1,
    0xFE, 0x3F, 0x00, 0x00, 0x0C, 0x00, 0xB0, 0x01, 0x80, 0x3F, 0x00, 0x00,
    0xFC, 0xFF, 0xBF, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x78, 0x80, 0x01,
    0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0x01, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x3E, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF,
};

u8* D_800A2D44[] = {D_800A2C0C};

// called when castle map is bought from the librarian
void func_800F2288(s32 arg0) {
    s32 width;
    s32 height;
    s32 startx;
    s32 starty;
    u8* ptrMap;
    s32 j;
    s32 bit;
    s32 x;
    s32 y;
    s32 n;

    s32 idx;
    s32 subMap;
#ifdef PLATFORM_PSYZ
    int font = MapPageTake();
#endif

    ptrMap = D_800A2D44[arg0];
    while (true) {

        if ((startx = *ptrMap++) == 0xFF) {
#ifdef PLATFORM_PSYZ
            LANG_MENU_FONT(font);
#endif
            return;
        }
        starty = *ptrMap++;
        width = *ptrMap++;
        height = *ptrMap++;

        for (y = starty; height != 0; height--, y++) {
            for (j = width, x = startx; j != 0; j--) {
                n = *ptrMap++;
                for (bit = 0; bit < 8; bit++, x++) {
                    if (n & (1 << bit)) {
                        subMap = 3 << ((3 - (x & 3)) * 2);
                        idx = (x >> 2) + (y * 16);
                        if (g_StageId & 0x20) {
                            idx += 0x400;
                        }
                        if (!(g_CastleMap[idx] & (subMap & 0xAA))) {
                            g_CastleMap[idx] |= (subMap & 0xAA);
                            func_800F1B08(x, y, 1);
                        }
                    }
                }
            }
        }
    }
}

void func_800F2404(s32 arg0) {
    s32 i;

    if (arg0 == 0) {
        g_unkGraphicsStruct.BottomCornerTextTimer = 0;
        g_unkGraphicsStruct.primIndex = 0;
        g_unkGraphicsStruct.D_800973FC = 0;
    }
    g_CutsceneHasControl = 0;

    g_unkGraphicsStruct.pauseEnemies = 0;
    g_unkGraphicsStruct.unk20 = 0;
    g_unkGraphicsStruct.unk24 = 0;
    g_unkGraphicsStruct.unk14 = 0x80;

    if (g_unkGraphicsStruct.BottomCornerTextTimer != 0) {
        FreePrimitives(g_unkGraphicsStruct.BottomCornerTextPrims);
    }

    g_unkGraphicsStruct.BottomCornerTextTimer = 0;
    g_unkGraphicsStruct.BottomCornerTextPrims = 0;
    g_unkGraphicsStruct.g_zEntityCenter = 148;
    for (i = 0; i < LEN(g_unkGraphicsStruct.D_80097428); i++) {
        g_unkGraphicsStruct.D_80097428[i] = 0;
    }

    g_unkGraphicsStruct.unk28 = 0;
    g_unkGraphicsStruct.unk2C = 0;
    g_unkGraphicsStruct.D_80097448 = 0;
    g_unkGraphicsStruct.D_8009744C = 0;
    g_unkGraphicsStruct.D_80097450 = 0;
    SetGPUBuffRGBZero();
}

#ifdef PLATFORM_PSYZ
bool func_801042C4(s32 arg0);
#endif

#ifdef PLATFORM_PSYZ
// the save statue of this room is up (src/pc/room_music.c)
bool RoomMusic_InSaveRoom(void) { return D_80137598; }
#endif

void func_800F24F4(void) {
    s32 x, y;
    s32 var_a0;

#ifdef PLATFORM_PSYZ
    x = g_Tilemap.left + (Corridor_MapX() >> 8);
#else
    x = g_Tilemap.left + (g_PlayerX >> 8);
#endif
    y = g_Tilemap.top + (g_PlayerY >> 8);
    if (D_8003C708.flags & STAGE_INVERTEDCASTLE_FLAG) {
        if (g_StageId == STAGE_RNO0 && x == 32 && y == 36) {
            if (TimeAttackController(TIMEATTACK_EVENT_FINAL_SAVEPOINT,
                                     TIMEATTACK_GET_RECORD) == 0) {
                TimeAttackController(
                    TIMEATTACK_EVENT_FINAL_SAVEPOINT, TIMEATTACK_SET_RECORD);
            }
        }

        var_a0 = 0;
        if (g_StageId == STAGE_RNO4 && x == 18 && y == 30) {
            D_80137598 = false;
            return;
        }
        if (g_StageId == STAGE_NO4 && x == 45 && y == 33) {
            if (PLAYER.posX.i.hi == 128) {
                D_8003C730 = 1;
            } else {
                if (TimeAttackController(TIMEATTACK_EVENT_SUCCUBUS_DEFEAT,
                                         TIMEATTACK_GET_RECORD)) {
                    D_80137598 = false;
                    return;
                }
            }
            var_a0 = 1;
        }
#ifdef PLATFORM_PSYZ
        if (!func_801042C4(var_a0)) {
            D_80137598 = false;
            D_8003C730 = 0;
            return;
        }
#else
        func_801042C4(var_a0);
#endif
        D_80137598 = true;
        func_80105428();
    } else {
        D_80137598 = false;
    }
}

#ifdef PLATFORM_PSYZ
extern s32 g_WarpMapCursor[3]; // src/pc/port_menu.c
extern void MapHints_DrawMap(void);
extern int MapHints_MapStep(void);
extern void MapHints_MapOpening(bool clean);

// A cursor at map cell (cx, cy): fixed -1 a big circle shrinking to a dot,
// -2 the reverse, else a fixed size.
static void MapCursorAt(s32 cx, s32 cy, s32 fixed) {
    s32 x;
    s32 y;
    s32 tick;
    s32 cursorSize;
    OT_TYPE* gpu_ot = &g_CurrentBuffer->ot[0];
    POLY_GT4* poly = &g_CurrentBuffer->polyGT4[g_GpuUsage.gt4];

    x = FullMap_RoomX(cx, g_FullMapView.inverted) - 16;
    y = FullMap_RoomY(cy, g_FullMapView.inverted) - 16;
    if (fixed >= 0) {
        tick = fixed;
    } else {
        tick = g_MapCursorTimer & 0x3F;
        tick = 0x3F - tick;
        tick = SQ(tick) >> 8;
        tick = 15 - tick;
        if (tick == 0) {
            tick = 15;
        }
        if (fixed == -2) { // the reverse: a dot grows to the big circle
            tick = 15 - tick;
        }
    }
    x += tick;
    y += tick;
    cursorSize = 32 - (tick * 2);
    int x0 = FullMap_Point(&g_FullMapView, x, 0);
    int x1 = FullMap_Point(&g_FullMapView, x + cursorSize, 0);
    int y0 = FullMap_Point(&g_FullMapView, y, 1);
    int y1 = FullMap_Point(&g_FullMapView, y + cursorSize, 1);
    setSemiTrans(poly, true);
    setShadeTex(poly, false);
    poly->x0 = poly->x2 = x0;
    poly->x1 = poly->x3 = x1;
    poly->y0 = poly->y1 = y0;
    poly->y2 = poly->y3 = y1;
    poly->u0 = poly->u2 = 0;
    poly->u1 = poly->u3 = 32;
    poly->v0 = poly->v1 = 0;
    poly->v2 = poly->v3 = 32;
    poly->tpage = 0x1A;
    poly->clut = g_ClutIds[0x170];
    {
        s32 bright = tick * 0x10;
        if (fixed == -2 && bright < 0x90) { // the picked room stays visible
            bright = 0x90;
        }
        func_80107250((Primitive*)poly, bright);
    }
    FullMap_AddQuad(&gpu_ot[OTSIZE - 1], poly,
                    fixed == -2 ? FULL_MAP_WARP : FULL_MAP_PLAYER);
    g_GpuUsage.gt4++;
}

void DrawMapCursor(void) {
    s32 x = g_Tilemap.left + (Corridor_MapX() >> 8);
    s32 y = g_Tilemap.top + (g_PlayerY >> 8);

    if (!g_WarpMapCursor[0]) {
        MapCursorAt(x, y, -1);
        return;
    }
    // the warp portal map: this place shrinks to a dot, the room picked grows
    // from a dot (one marker when the pick is this place)
    MapCursorAt(x, y, -1);
    if (g_WarpMapCursor[1] != x || g_WarpMapCursor[2] != y) {
        MapCursorAt(g_WarpMapCursor[1], g_WarpMapCursor[2], -2);
    }
}
#else
void DrawMapCursor(void) {
    s32 x;
    s32 y;
    s32 tick;
    s32 cursorSize;
    OT_TYPE* gpu_ot = &g_CurrentBuffer->ot[0];
    POLY_GT4* poly = &g_CurrentBuffer->polyGT4[g_GpuUsage.gt4];

    x = g_Tilemap.left + (g_PlayerX >> 8);
    y = g_Tilemap.top + (g_PlayerY >> 8);
    x = x * 4 - 14;
    y = y * 4 - 13;
    if (g_StageId & 0x20) {
        x -= 1;
        y -= 17;
    }

    tick = g_MapCursorTimer & 0x3F;
    tick = 0x3F - tick;
    tick = SQ(tick) >> 8;
    tick = 15 - tick;
    if (tick == 0) {
        tick = 15;
    }

    x += tick;
    y += tick;
    cursorSize = 32 - (tick * 2);
    setSemiTrans(poly, true);
    setShadeTex(poly, false);
    poly->x0 = x;
    poly->y0 = y;
    poly->x1 = x + cursorSize;
    poly->y1 = y;
    poly->x2 = x;
    poly->y2 = y + cursorSize;
    poly->x3 = x + cursorSize;
    poly->y3 = y + cursorSize;
    poly->u0 = 0;
    poly->v0 = 0;
    poly->u1 = 32;
    poly->v1 = 0;
    poly->u2 = 0;
    poly->v2 = 32;
    poly->u3 = 32;
    poly->v3 = 32;
    poly->tpage = 0x1A;

    poly->clut = g_ClutIds[0x170];

    func_80107250((Primitive*)poly, tick * 0x10);
    AddPrim(&gpu_ot[OTSIZE - 1], poly);
    g_GpuUsage.gt4++;
}
#endif

#if VERSION == VER_JP10
bool func_800F27F4(s32 arg0) { return false; }
#else
bool func_800F27F4(s32 arg0) {
    if (arg0 == 0) {
        if (g_unkGraphicsStruct.D_800973FC != 0 || D_8006BB00 != 0) {
            return false;
        }
        if (D_8003C708.flags & (FLAG_UNK_40 | FLAG_UNK_20)) {
            return false;
        }
        D_801375C8 = 1;
        return true;
    }
    D_801375C8 = 8;
}
#endif

// Needs PlaySfx to have a signature of
// void PlaySfx(s32 sfxId); but changing it causes other parts
// of binary to mismatch. Removing it from the header seems
// to make it match everywhere
void func_800F2860(void) {
    switch (D_801375C8) {
    case 0:
        break;
    case 1:
        PlaySfx(SET_UNK_80);
        D_801375C8++;
        break;
    case 2:
        if (func_80131F68() == false) {
            D_801375C8++;
        }
        break;
    case 3:
        PlaySfx(MU_NOCTURNE);
        D_801375C8++;
        break;
    case 4:
        if (func_80131F68() != false) {
            D_801375C8++;
        }
        break;
    case 5:
        if (func_80131F68() == false) {
            D_801375C8++;
        }
        break;
    case 6:
        PlaySfx(currentMusicId);
        D_801375C8 = 0;
        break;
    case 7:
        if (func_80131F68() == false) {
            D_801375C8--;
        }
        break;
    case 8:
        PlaySfx(SET_UNK_80);
        D_801375C8--;
        break;
    }
}

#ifdef PLATFORM_PSYZ
// A CD loading room has fg params 0x40. func_800E414C walks the player
// through it: to the left for 0x40 exactly, else to the right. The cell on
// that far side is the teleport row the walk ends on.
static RoomHeader* CdRoomExit(RoomHeader* room) {
    LayerDef* fg;
    RoomHeader* r;
    s32 x;

    if (room->load.tilesetId == 0xFF) {
        return NULL;
    }
    fg = g_api.o.tileLayers[room->load.tileLayoutId].fg;
    if (!fg || !fg->tileDef || !(fg->rect.params & FLAG_UNK_40)) {
        return NULL;
    }
    x = fg->rect.params == FLAG_UNK_40 ? room->left - 1 : room->right + 1;
    for (r = g_api.o.rooms; r->left != 0x40; r++) {
        if (x >= r->left && x <= r->right && room->top >= r->top &&
            room->top <= r->bottom) {
            return r->load.tilesetId == 0xFF ? r : NULL;
        }
    }
    return NULL;
}

// tests (editor on): each CD room of the stage and its exit teleport, -1
// when none is found (the skip then leaves that room to the walk)
static void LogCdRooms(void) {
    RoomHeader* r;
    RoomHeader* exit;
    LayerDef* fg;

    for (r = g_api.o.rooms; g_EditorOn && r->left != 0x40; r++) {
        if (r->load.tilesetId == 0xFF) {
            continue;
        }
        fg = g_api.o.tileLayers[r->load.tileLayoutId].fg;
        if (!fg || !fg->tileDef || !(fg->rect.params & FLAG_UNK_40)) {
            continue;
        }
        exit = CdRoomExit(r);
        fprintf(stderr,
                "[cdroom] stage %02X room %d cell %d,%d params %02X "
                "teleport %d exit %d\n",
                g_StageId, (s32)(r - g_api.o.rooms), r->left, r->top,
                fg->rect.params, fg->zPriority,
                exit ? exit->load.tileLayoutId : -1);
    }
}

// sotn.ini skip_cd_rooms = 1 (default 0): the door into a CD room takes its exit teleport
// at once. The room's cells go on the map, as the walk through it would do.
static s32 SkipCdRoom(void) {
    RoomHeader* room = (RoomHeader*)(D_801375BC.def - 1);
    RoomHeader* exit = g_SkipCdRooms ? CdRoomExit(room) : NULL;
    LayerDef* fg;
    s32 x, y, idx, bit;

    if (!exit) {
        return 0;
    }
    fg = g_api.o.tileLayers[room->load.tileLayoutId].fg;
    if (!(fg->rect.params & LAYOUT_RECT_PARAMS_HIDEONMAP) &&
        g_StageId != STAGE_ST0) { // func_800F2014 for each cell
        for (y = room->top; y <= room->bottom; y++) {
            for (x = room->left; x <= room->right; x++) {
                bit = 1 << ((3 - (x & 3)) * 2);
                idx = (x >> 2) + y * 16;
                if (g_StageId & STAGE_INVERTEDCASTLE_FLAG) {
                    idx += 2 * 4 * WIDTH_OF_MAP_ROW_IN_BYTES;
                }
                if (!(g_CastleMap[idx] & bit)) {
                    g_CastleMap[idx] |= bit;
                    g_RoomCount++;
                    func_800F1B08(x, y, 0);
                    RevealSecretPassageOnMap(x, y, 0xFFFF);
                }
            }
        }
    }
    fprintf(stderr,
            "[cdroom] skip stage %02X cell %d,%d teleport %d rooms %u\n",
            g_StageId, room->left, room->top, exit->load.tileLayoutId,
            g_RoomCount);
    D_801375BC.def = &exit->load;
    RoomMusic_SkipStart(); // the music fades out, as in the corridor
    return 1;
}
#endif

void RunMainEngine(void) {
    Entity* ent;
    Primitive* prim;
    LayerDef* layer;
    s32 i;
    u16 ent_unk68;
    void (*playerInit)(s32 isPrologue);
    void (*RichterUpdater)(void);
    u32 tempX;
    u32 tempY;
#ifdef PLATFORM_PSYZ
    bool reloadRoom;
    bool hover;
#endif

#if TARGET == TARGET_PSP
    if (g_InfiniteHearts) {
        g_Status.hearts = 99;
    }
#endif
    // This function is a state machine, this variable is some kind of
    // overall state of the game engine
    switch (g_GameEngineStep) {
    case Engine_Init:
        if (g_IsUsingCd) {
            return;
        }
#ifdef PLATFORM_PSYZ
        reloadRoom = Cheat_RoomReloadActive();
        Cheat_HoverReload();
#endif
        D_8006BB00 = 0;
        D_801375C8 = 0;
        g_PauseAllowed = true;
#if TARGET == TARGET_PSP
        D_psp_091CE578 = 1;
#endif
        g_StageId = func_800F16D0();
        DestroyEntitiesFromIndex(0);
        DestroyAllPrimitives();
        func_800EDAE4();
        func_800EAD7C();
        DrawHud();
        func_800F2404(0);
        if (g_StageId == STAGE_ST0 || g_PlayableCharacter != PLAYER_ALUCARD) {
            playerInit = (void*)g_PlOvl.D_8013C004;
            if (g_StageId == STAGE_ST0) {
                playerInit(1);
            } else {
                playerInit(0);
            }
        } else {
            AluInit();
        }
        if (g_StageId == STAGE_MAD) {
            g_api.o.StageEndCutScene();
        }
        g_cameraOffsetX = 0;
        g_cameraOffsetY = 0;
        func_800F14CC();
        LoadRoomLayer(D_801375BC.def->tileLayoutId);
#ifdef PLATFORM_PSYZ
        Cheat_StageReloadArrive(); // room_stitch changed: the same map pixel
        // before the gfx loads; the cell as D_8009791C gets it below
        PortMenu_OnRoom(D_801375BC.def,
                        g_Tilemap.left + (PLAYER.posX.i.hi >> 8),
                        g_Tilemap.top + (PLAYER.posY.i.hi >> 8));
        LogCdRooms();
#endif
        if (D_8003C708.flags & FLAG_UNK_20) {
            LoadGfxAsync(ANIMSET_DRA(3));
        }
        if (D_8003C708.flags & FLAG_UNK_40) {
            LoadGfxAsync(ANIMSET_DRA(4));
        }
#ifdef PLATFORM_PSYZ
        if (!reloadRoom) {
#endif
#ifdef PLATFORM_PSYZ
            currentMusicId = g_StageMusicId ? g_StageMusicId
                                            : g_StagesLba[g_StageId].musicId;
#else
            currentMusicId = g_StagesLba[g_StageId].musicId;
#endif
#if VERSION == VER_JP12
            if (g_StageId == STAGE_NO3) {
                if (D_8003C730 == 0) {
                    currentMusicId = SE_INTRO_WIND;
                } else {
                    currentMusicId = MU_DRACULAS_CASTLE;
                    g_StagesLba[STAGE_NO3].musicId = MU_DRACULAS_CASTLE;
                }
            }
#else
            if (g_StageId == STAGE_NO3 && D_8003C730 == 0) {
                currentMusicId = SE_INTRO_WIND;
            }
#endif
            if (
#if TARGET == TARGET_PSP
                (D_8003C730 == 4) ||
#endif
                (D_8003C730 == 0) && !(D_8003C708.flags & FLAG_UNK_20)) {
                PlaySfx(currentMusicId);
            }
#ifdef PLATFORM_PSYZ
            // cheat APPLY NOW reloads with D_8003C730 = 3 after MuteSound
            if (Cheat_TakeMusicRestart() && !(D_8003C708.flags & FLAG_UNK_20)) {
                PlaySfx(currentMusicId);
                fprintf(stderr, "[cheat] apply character: music %X\n",
                        currentMusicId);
            }
#endif
            stopMusicFlag = false;
#ifdef PLATFORM_PSYZ
        }
#endif
        func_800EA538(2);
        if (D_801375BC.def->tilesetId != 0) {
            func_800EA5E4((D_801375BC.def->tilesetId & 0xFF) + 0x7fff | 0x4000);
        }
        if (D_801375BC.def->objGfxId != 0) {
            LoadGfxAsync((D_801375BC.def->objGfxId & 0xFF) + 0x7fff);
            D_80097904 = D_801375BC.def->objGfxId + 0x7fff;
        } else {
            D_80097904 = 0;
        }
#ifdef PLATFORM_PSYZ
        RoomStitch_RoomGfx(D_801375BC.def);
#endif
        tempX = PLAYER.posX.i.hi;
        tempY = PLAYER.posY.i.hi;
        g_PlayerX = tempX;
        g_PlayerY = tempY;
        PLAYER.posX.i.hi = (u8)tempX;
        PLAYER.posY.i.hi = (u8)tempY;

#ifdef PLATFORM_PSYZ
        if (reloadRoom || Cheat_StageReloadActive()) {
            PLAYER.facingLeft = Cheat_TakeRoomReloadFacing();
        } else {
#endif
            if (PLAYER.posX.i.hi < 0x80) {
                PLAYER.facingLeft = 0;
            }
            if (PLAYER.posX.i.hi >= 0x80) {
                PLAYER.facingLeft = 1;
            }
#ifdef PLATFORM_PSYZ
        }
#endif
        g_Tilemap.x =
            ((D_801375BC.def - 1)->tileLayoutId - g_Tilemap.left) << 8;
        g_Tilemap.y = ((D_801375BC.def - 1)->tilesetId - g_Tilemap.top) << 8;
        g_Tilemap.width =
            (((D_801375BC.def - 1)->objGfxId - g_Tilemap.left) + 1) << 8;
        g_Tilemap.height =
            (((D_801375BC.def - 1)->objLayoutId - g_Tilemap.top) + 1) << 8;

        D_8009791C.x = g_Tilemap.left + (g_PlayerX >> 8);
        D_8009791C.y = g_Tilemap.top + (g_PlayerY >> 8);

        g_Tilemap.scrollX.i.hi = (D_8009791C.x - g_Tilemap.left) << 8;
        g_Tilemap.scrollY.i.hi = (D_8009791C.y - g_Tilemap.top) << 8;

        if (D_8003C730 == 2) {
            g_Tilemap.bottom -= 1;
            g_Tilemap.height -= 0x100;
            PLAYER.facingLeft = 1;
        }
        if (D_8006C374 == 0x2C) {
            g_Tilemap.y = 0x2FB;
            g_Tilemap.height = 0x3FB;
            g_StageId = STAGE_TOP;
        }
        if (D_80097C98 == 6) {
            PLAYER.facingLeft = 1;
        }
        if ((D_80097C98 == 4) || (D_80097C98 == 5) || (D_80097C98 == 6)) {
            func_800EA5AC(2, 0xFF, 0xFF, 0xFF);
        }
#ifdef PLATFORM_PSYZ
        if (g_WarpWhite) { // as 4, 5, 6: the warp pad of the room takes over
            func_800EA5AC(2, 0xFF, 0xFF, 0xFF);
        }
#endif
        func_800F0CD8(0);
        func_800F0CD8(0);
        g_PrevScrollX = (s32)g_Tilemap.scrollX.i.hi;
        g_PrevScrollY = (s32)g_Tilemap.scrollY.i.hi;
        g_api.o.InitRoomEntities(D_801375BC.def->objLayoutId);
        g_api.o.Update();
        g_api.o.Update();
        func_800F0940();
        InitFade();
#ifdef PLATFORM_PSYZ
        // 1: the warp pad fades in from white itself, no black between.
        // 2: the stage did not load, so the room gets the plain fade.
        if ((D_80097C98 != 4) && (D_80097C98 != 5) && (D_80097C98 != 6) &&
            g_WarpWhite != 1) {
#else
        if ((D_80097C98 != 4) && (D_80097C98 != 5) && (D_80097C98 != 6)) {
#endif
            SetFadeMode(FADE_TO_BLACK_FAST);
            SetFadeMode(FADE_FROM_BLACK);
        }
#ifdef PLATFORM_PSYZ
        g_WarpWhite = 0;
#endif
        D_80097C98 = 0;
        if (D_8003C730 == 1) {
            InitializeServant(ENGINE_INIT_SERVANT_2);
        } else {
            InitializeServant(ENGINE_INIT_SERVANT_0);
        }
        if (D_8003C730 == 3) {
            D_8003C730 = 0;
        }
#if TARGET == TARGET_PSP
        if (D_8003C730 == 4) {
            D_8003C730 = 0;
            stopMusicFlag = true;
            if (D_8006C374 == 0x25) {
                g_Tilemap.scrollX.i.hi = 0x640;
                g_Tilemap.scrollY.i.hi = 0x4BF;
                PLAYER.posX.i.hi = 0x80;
                PLAYER.posY.i.hi = 0x88;
                g_PlayerX = 0x6C0;
                g_PlayerY = 0x547;
                g_PrevScrollX = 0x640;
                g_PrevScrollY = 0x4BF;
            }
        }
#endif
        func_800F24F4();
#if TARGET == TARGET_PSP
        g_unkGraphicsStruct.primIndex = (s16)AllocPrimitives(PRIM_GT4, 16);
#else
        g_unkGraphicsStruct.primIndex = AllocPrimitives(PRIM_GT4, 16);
#endif
#ifdef PLATFORM_PSYZ
        if (g_unkGraphicsStruct.primIndex >= 0) {
#else
        if (g_unkGraphicsStruct.primIndex != 0) {
#endif
            prim = &g_PrimBuf[g_unkGraphicsStruct.primIndex];
            while (prim != NULL) {
                prim->tpage = 0x1A;
                prim->clut = 0x120;
                prim->drawMode = DRAW_HIDE;
                prim = prim->next;
            }
        }
        RefreshCapePalette();
        g_GameEngineStep++; // Move to Engine_Normal
#if TARGET == TARGET_PSP
        func_psp_090DFBD0();
#endif
        return;
    case Engine_Normal:
        g_GameTimer++;
#if VERSION < VER_JP10
        func_800F1424();
#elif VERSION == VER_USPROTO
        if (!g_CutsceneHasControl) {
            DrawE3Banner();
        }
#endif
        func_800F2014();
        g_ScrollDeltaX = g_Tilemap.scrollX.i.hi - g_PrevScrollX;
        g_ScrollDeltaY = g_Tilemap.scrollY.i.hi - g_PrevScrollY;
        g_PrevScrollX = g_Tilemap.scrollX.i.hi;
        g_PrevScrollY = g_Tilemap.scrollY.i.hi;

        PERF_PART(PERF_SUB_HIT, g_api.o.HitDetection());
        D_8013759C = PLAYER.posX.i.hi;
        g_Player.unk7C = PLAYER.posX.i.hi;
        D_801375A0 = PLAYER.posY.i.hi;
        g_Player.unk7E = PLAYER.posY.i.hi;
        g_unkGraphicsStruct.shoveX.val = 0;
        g_unkGraphicsStruct.shoveY.val = 0;
#ifdef PLATFORM_PSYZ
        hover = Cheat_WarpHover();
#endif
        SFX_SRC_PLAYER_ON();
#ifdef PLATFORM_PSYZ
        PerfLog_SubBegin(PERF_SUB_PLAYER);
#endif
        if (g_StageId == STAGE_ST0 || g_PlayableCharacter != PLAYER_ALUCARD) {
#ifdef PLATFORM_PSYZ
            if (!hover)
#endif
                g_PlOvl.D_8013C000();
            g_PlOvl.D_8013C008();
        } else {
#ifdef PLATFORM_PSYZ
            if (!hover)
#endif
                EntityAlucard();
            UpdatePlayerEntities();
        }
#ifdef PLATFORM_PSYZ
        PerfLog_SubEnd(PERF_SUB_PLAYER);
#endif
        SFX_SRC_PLAYER_OFF();
        PERF_PART(PERF_SUB_STAGE, g_api.o.UpdateRoomPosition());
        PERF_PART(PERF_SUB_STAGE, g_api.o.Update());

#if VERSION >= VER_JP11
        if (g_GameState == Game_Ending) {
            if (D_80097C98 == 6) {
                D_80097C98 = 0;
            }
            break;
        }
#endif
        func_800F2860();
        if (g_DemoMode == Demo_End) {
            g_DemoMode = Demo_None;
            D_80097C98 = 0x08000000;
            ApplySaveData(SAVE_DATA_PTR);
            D_8003C730 = 2;
            g_GameStep = Play_PrepareNextStage;
            return;
        }
        if (D_80097C98 & 0x80000000) {
            PlaySfx(SET_STOP_SEQ);
            StoreSaveData(SAVE_DATA_PTR, 0, 0);
            g_GameStep = Play_PrepareNextStage;
            return;
        }
        if ((D_80097C98 == 4) || (D_80097C98 == 5) || (D_80097C98 == 6)) {
            PlaySfx(SET_STOP_SEQ);
            func_800EA5AC(0xFFFF, 0xFF, 0xFF, 0xFF);
        }
        if (D_80097C98 == 4) {
            func_800F223C();
            D_8006C374 = 0x25;
            g_GameStep = Play_PrepareNextStage;
            return;
        } else if (D_80097C98 == 5) {
            func_800F223C();
            D_8006C374 = 0x26;
            g_GameStep = Play_PrepareNextStage;
            return;
        } else if (D_80097C98 == 6) {
            g_StageId = 0x22;
            func_800F223C();
            D_8006C374 = 0x27;
            g_GameStep = Play_PrepareNextStage;
            return;
        } else if (D_80097C98 == 1) {
            PLAYER.posX.i.hi += 0x100;
        }
        D_801375A4 = D_8013759C - PLAYER.posX.i.hi;
        D_801375A8 = D_801375A0 - PLAYER.posY.i.hi;
        g_PlayerX -= D_801375A4;
        g_PlayerY -= D_801375A8;
        D_8013759C = PLAYER.posX.val;
        D_801375A0 = PLAYER.posY.val;
        D_801375AC = g_Tilemap.scrollX.i.hi;
        D_801375B0 = g_Tilemap.scrollY.i.hi;

        if (g_unkGraphicsStruct.unk28 != 0) {
            func_8010E0D0(g_unkGraphicsStruct.unk28);
            PlaySfx(SET_PAUSE_SFX_SCRIPTS);
            g_GameEngineStep = Engine_5;
            return;
        }
        i = func_800F0CD8(1);
        if (i != 0) {
            HideMap();
            if (i > 1) {
                D_8006C374 = i - 2;
                g_GameStep = Play_PrepareNextStage;
                return;
            }
            if (D_801375BC.def->tilesetId == 0xFF
#ifdef PLATFORM_PSYZ
                || SkipCdRoom()
#endif
            ) {
                D_8006C374 = D_801375BC.def->tileLayoutId;
                g_GameStep = Play_PrepareNextStage;
                return;
            }
#if TARGET == TARGET_PSP
            func_psp_08932B50();
#endif
            g_GameEngineStep = Engine_3;
            g_MenuStep = MENU_STEP_INIT;
#ifdef PLATFORM_PSYZ
            // no fade to black: load at once
            if (Corridor_Start() || RoomSlide_Start()) {
                g_MenuStep = MENU_STEP_EXIT_BEGIN;
            }
#endif
            return;
        }
        D_801375B4 = D_801375AC - g_Tilemap.scrollX.i.hi;
        D_801375B8 = D_801375B0 - g_Tilemap.scrollY.i.hi;
        D_801375A4 = D_8013759C - PLAYER.posX.val;
        D_801375A8 = D_801375A0 - PLAYER.posY.val;
        D_801375A4 -= g_unkGraphicsStruct.shoveX.val;
        D_801375A8 -= g_unkGraphicsStruct.shoveY.val;
        func_800F0940();

        for (i = 0, ent = g_Entities; i < TOTAL_ENTITY_COUNT; i++, ent++) {
            ent_unk68 = ent->unk68;
            if (ent_unk68) {
                ent->posX.val += D_801375B4 * ent_unk68 * 0x100;
                ent->posY.val += D_801375B8 * ent_unk68 * 0x100;
            } else {
                if (ent->flags & FLAG_POS_CAMERA_LOCKED) {
                    ent->posX.i.hi += D_801375B4;
                    ent->posY.i.hi += D_801375B8;
                }
                if (ent->flags & FLAG_POS_PLAYER_LOCKED) {
                    ent->posX.val -= D_801375A4;
                    ent->posY.val -= D_801375A8;
                }
            }
        }
        func_80121F14(D_801375B4 << 0x10, D_801375B8 << 0x10);
        D_801375A4 = D_801375A4 >> 16;
        D_801375A8 = D_801375A8 >> 16;
        // Note: g_PrimBuf is MAX_PRIM_COUNT=1280 total in size.
        for (i = 0, prim = &g_PrimBuf[0]; i < 1024; i++, prim++) {
            if (prim->drawMode & DRAW_UNK02) {
                switch (prim->type & 0xf) {
                case PRIM_G4:
                case PRIM_GT4:
                    prim->x3 += D_801375B4;
                    prim->y3 += D_801375B8;
                case PRIM_GT3:
                    prim->x2 += D_801375B4;
                    prim->y2 += D_801375B8;
                case PRIM_LINE_G2:
                    prim->x1 += D_801375B4;
                    prim->y1 += D_801375B8;
                case PRIM_TILE:
                case PRIM_SPRT:
                    prim->x0 += D_801375B4;
                    prim->y0 += D_801375B8;
                case PRIM_NONE:
                case PRIM_ENV:
                    break;
                }
            } else if (prim->drawMode & DRAW_UNK_200) {
                switch (prim->type & 0xf) {
                case PRIM_G4:
                case PRIM_GT4:
                    prim->x3 -= D_801375A4;
                    prim->y3 -= D_801375A8;
                case PRIM_GT3:
                    prim->x2 -= D_801375A4;
                    prim->y2 -= D_801375A8;
                case PRIM_LINE_G2:
                    prim->x1 -= D_801375A4;
                    prim->y1 -= D_801375A8;
                case PRIM_TILE:
                case PRIM_SPRT:
                    prim->x0 -= D_801375A4;
                    prim->y0 -= D_801375A8;
                case PRIM_NONE:
                case PRIM_ENV:
                    break;
                }
            }
        }
        UpdateCameraShake();
        UpdateFade(false);
        DrawHudSubweapon();
        func_800E414C();
        if (D_80137598) {
            func_80105428();
        }
        if (g_Player.status & PLAYER_STATUS_UNK80000) {
            g_GameEngineStep = Engine_10;
            g_MenuStep = MENU_STEP_INIT;
        }
        if (g_unkGraphicsStruct.D_800973FC != 0 && D_8006BB00 == 0) {
            D_8006BB00 = 1;
            MuteCd();
        } else if (g_unkGraphicsStruct.D_800973FC == 0 && D_8006BB00 != 0) {
            if (g_unkGraphicsStruct.pauseEnemies != 0) {
                stopMusicFlag = false;
                D_8006BB00 = 0;
                UnMuteCd();
            } else if (stopMusicFlag == 0) {
                D_8006BB00 = 0;
                UnMuteCd();
            } else {
                UnMuteCd();
                if (!(D_8003C708.flags & (FLAG_UNK_40 | FLAG_UNK_20))) {
                    PlaySfx(currentMusicId);
                    if (currentMusicId != 0) {
                        stopMusicFlag = false;
                    }
                }
                D_8006BB00 = 0;
            }
        }
#if TARGET == TARGET_PSP
        D_psp_091CE570 = 0;
#endif
        if (g_Player.status & PLAYER_STATUS_DEAD) {
            break;
        }
        if ((g_pads[0].tapped & PAD_START) && CAN_PAUSE) {
            HideMap();
            if ((g_StageId == STAGE_ST0) ||
                (g_PlayableCharacter != PLAYER_ALUCARD)) {
#if TARGET != TARGET_PSP
                if (!StatusPause(0)) {
                    return;
                }
#endif
                D_800974A4 = 1;
                g_GameEngineStep = Engine_0x70;
#ifdef PLATFORM_PSYZ
                MoveList_Reset();
#endif
#if TARGET == TARGET_PSP
                g_MenuStep = MENU_STEP_INIT;
#endif
                PlaySfx(SET_RELEASE_RATE_LOW_22_23);
                PlaySfx(SET_RELEASE_RATE_LOW_20_21);
                PlaySfx(SET_PAUSE_SFX_SCRIPTS);
// PC (C224): the music goes on in pause (src/pc/room_music.c)
#if IS_VER_INTL && !defined(PLATFORM_PSYZ)
                if (g_StageId == STAGE_ST0) {
                    MuteCd();
                }
#endif
            } else {
                PlaySfx(SET_RELEASE_RATE_LOW_22_23);
                PlaySfx(SET_RELEASE_RATE_LOW_20_21);
                PlaySfx(SET_PAUSE_SFX_SCRIPTS);
                SetFadeMode(FADE_TO_BLACK);
                g_GameEngineStep++; // Goes from 1 to 2, into Engine_Menu
                g_MenuStep = MENU_STEP_INIT;
#if TARGET == TARGET_PSP
                D_psp_091CE570 = 1;
#endif
            }
            break;
        }
        if ((g_pads[0].tapped & PAD_SELECT) && (g_StageId != STAGE_ST0) &&
            CAN_PAUSE) {
#ifdef PLATFORM_PSYZ
            // before the map fade starts: a frame under a fade is no picture
            bool clean = FullMap_FadeIdle();
#endif
            SetFadeMode(FADE_SHOW_MAP);
            D_800974A4 = 1;
            g_GameEngineStep = Engine_Map;
#ifdef PLATFORM_PSYZ
            MapHints_MapOpening(clean);
#endif
        }
        break;
    case Engine_0x70:
#if TARGET == TARGET_PSP
        DrawHudSubweapon2();
#else
        DrawHudSubweapon();
#if VERSION >= VER_EU
        if (g_pads[0].tapped & PAD_SELECT) {
            g_Settings.isSoundMono ^= 1;
            ApplySoundMode();
        }
#endif
#ifdef PLATFORM_PSYZ
        if ((MoveList_Active() ? MoveList_Resume(g_pads[0].tapped)
                               : (g_pads[0].tapped & PAD_START)) &&
            StatusPause(1)) {
#else
        if ((g_pads[0].tapped & PAD_START) && StatusPause(1)) {
#endif
            D_800974A4 = 0;
            g_GameEngineStep = Engine_Normal;
            PlaySfx(SET_UNPAUSE_SFX_SCRIPTS);
            PlaySfx(SET_KEY_ON_20_21);
            PlaySfx(SET_KEY_ON_22_23);
#if IS_VER_INTL
            if (g_StageId == STAGE_ST0) {
                UnMuteCd();
            }
#endif
        }
#endif
        UpdateFade(true);
        break;
    case Engine_Menu:
        MenuHandle();
        UpdateFade(true);
        break;
    case Engine_Map:
#ifdef PLATFORM_PSYZ
        FullMap_Input();
#endif
#ifdef PLATFORM_PSYZ
        if (g_canRevealMap && !CastleView_On()) { // it draws its own marks
#else
        if (g_canRevealMap) {
#endif
            DrawMapCursor();
#ifdef PLATFORM_PSYZ
            MapHints_DrawMap();
#endif
        }
#ifdef PLATFORM_PSYZ
        int hintStep = MapHints_MapStep();
        if (hintStep == 0 &&
            (g_pads[0].tapped &
             (PAD_START | PAD_SELECT | PAD_TRIANGLE |
              (PortMenu_ConfirmEast() ? PAD_CROSS : PAD_CIRCLE)))) {
#else
        if (g_pads[0].tapped & (PAD_START | PAD_SELECT)) {
#endif
            SetFadeMode(FADE_HIDE_MAP);
            D_800974A4 = 0;
            g_GameEngineStep = Engine_Normal;
#ifdef PLATFORM_PSYZ
            // the closing button, still held, must not attack or jump
            g_Player.padPressed |= PAD_SHAPES | PAD_SHOULDERS;
#endif
        }
        g_api.o.UpdateStageEntities();
        UpdateCameraShake();
        UpdateFade(true);
        break;
    case Engine_3:
        switch (g_MenuStep) {
        case MENU_STEP_INIT:
            if (D_80097C98 == 2) {
                func_800EA5AC(0xFF, 0xFF, 0xFF, 0xFF);
                g_MenuStep = MENU_STEP_EXIT_BEGIN;
            } else {
                SetFadeMode(FADE_TO_BLACK);
                g_MenuStep++;
            }
            break;
        case MENU_STEP_FADE_FROM_GAME:
            if (func_801025F4()) {
                g_MenuStep++;
            }
            break;
        case MENU_STEP_OPENING:
            g_MenuStep++;
            break;
        case MENU_STEP_EXIT_BEGIN:
            if (g_IsUsingCd) {
                if (D_80097C98 == 2) {
                    func_800EA5AC(0xFF, 0xFF, 0xFF, 0xFF);
                }
                break;
            } else if (stopMusicFlag != 0) {
#ifdef PLATFORM_PSYZ
                // From sotn-ultimate (renanbianchi), src/dra/5087C.c: the
                // player left room (4,40) of the Entrance before its quiet
                // wind began: it starts here, not the stage music
                if (g_StageId != STAGE_NO3 ||
                    currentMusicId != SE_INTRO_WIND_QUIET) {
                    currentMusicId = g_StageMusicId
                                         ? g_StageMusicId
                                         : g_StagesLba[g_StageId].musicId;
                }
#else
                currentMusicId = g_StagesLba[g_StageId].musicId;
#endif
                if (g_unkGraphicsStruct.D_800973FC != 1) {
                    PlaySfx(SET_STOP_MUSIC);
                    if (func_80131F68()) {
                        break;
                    }
                    PlaySfx(currentMusicId);
                    stopMusicFlag = false;
                }
            }
            if (D_80137598) {
                func_8010427C();
                D_80137598 = false;
            }
            layer = g_api.o.tileLayers[D_801375BC.def->tileLayoutId].fg;
            if (layer->rect.params & 0x80) {
                D_801375BC.def = &g_api.o.rooms[layer->rect.params & 0x7F].load;
                D_8009791C.x = layer->zPriority;
                D_8009791C.y = layer->flags;
            } else {
                D_8009791C.x = g_Tilemap.left + (g_PlayerX >> 8);
                D_8009791C.y = g_Tilemap.top + (g_PlayerY >> 8);
            }
#ifdef PLATFORM_PSYZ
            PortMenu_OnRoom(D_801375BC.def, D_8009791C.x, D_8009791C.y);
            s_SlideScreenX = PLAYER.posX.i.hi; // the last frame drawn
#endif
            D_8013759C = PLAYER.posX.val;
            D_801375A0 = PLAYER.posY.val;
            PLAYER.posX.i.hi = D_801375BC.pos.x + g_Tilemap.scrollX.i.hi;
            PLAYER.posY.i.hi = D_801375BC.pos.y + g_Tilemap.scrollY.i.hi;
            if (D_8003C708.flags & (FLAG_UNK_40 | FLAG_UNK_20)) {
                LoadGfxAsync(ANIMSET_DRA(1));
            }
            func_800EA538(2);
            if (D_801375BC.def->tilesetId != 0) {
                func_800EA5E4(
                    ((D_801375BC.def->tilesetId & 0xFF) + 0x7FFF) | 0x4000);
            }
            if (D_801375BC.def->objGfxId != 0) {
                LoadGfxAsync((D_801375BC.def->objGfxId & 0xFF) + 0x7FFF);
                D_80097904 = D_801375BC.def->objGfxId + 0x7FFF;
            } else {
                D_80097904 = 0;
            }
#ifdef PLATFORM_PSYZ
            RoomStitch_RoomGfx(D_801375BC.def);
#endif
            func_800F2404(1);
            PLAYER.posY.i.hi = (u8)PLAYER.posY.i.hi;
            PLAYER.posX.i.hi = (u8)PLAYER.posX.i.hi;
            LoadRoomLayer(D_801375BC.def->tileLayoutId);
#ifdef PLATFORM_PSYZ
            if (g_CorridorArm) { // one tile set: a hidden frame only flashes
                g_Tilemap.hideTimer = 0;
                for (i = 0; i < MAX_BG_LAYER_COUNT; i++) {
                    g_BgLayers[i].hideTimer = 0;
                }
            }
#endif
            if (D_8003C708.flags & FLAG_UNK_20) {
                LoadGfxAsync(ANIMSET_DRA(3));
            }
            if (D_8003C708.flags & FLAG_UNK_40) {
                LoadGfxAsync(ANIMSET_DRA(4));
            }
            g_Tilemap.x =
                ((D_801375BC.def - 1)->tileLayoutId - g_Tilemap.left) << 8;
            g_Tilemap.y =
                ((D_801375BC.def - 1)->tilesetId - g_Tilemap.top) << 8;
            g_Tilemap.width =
                (((D_801375BC.def - 1)->objGfxId - g_Tilemap.left) + 1) << 8;
            g_Tilemap.height =
                (((D_801375BC.def - 1)->objLayoutId - g_Tilemap.top) + 1) << 8;
            g_Tilemap.scrollX.i.hi = (D_8009791C.x - g_Tilemap.left) << 8;
            g_Tilemap.scrollY.i.hi = (D_8009791C.y - g_Tilemap.top) << 8;
            g_PlayerX = PLAYER.posX.i.hi + g_Tilemap.scrollX.i.hi;
            g_PlayerY = PLAYER.posY.i.hi + g_Tilemap.scrollY.i.hi;
#ifdef PLATFORM_PSYZ
            if (s_CorridorShift) { // to the corridor of the new room
                g_PlayerX += s_CorridorShift;
                PLAYER.posX.i.hi += s_CorridorShift;
                s_CorridorShift = 0;
            }
#endif
            func_8011A9D8();
            PLAYER.zPriority = g_unkGraphicsStruct.g_zEntityCenter;
            func_800F0CD8(0);
            func_8010BFFC();
            g_PlayerX = PLAYER.posX.i.hi + g_Tilemap.scrollX.i.hi;
            g_PlayerY = PLAYER.posY.i.hi + g_Tilemap.scrollY.i.hi;
            func_800F0CD8(0);
            if (g_StageId == STAGE_RTOP) {
                DestroyEntitiesFromIndex(0x40);
                for (i = 0; i < LEN(g_unkGraphicsStruct.D_80097428); i++) {
                    g_unkGraphicsStruct.D_80097428[i] = 0;
                }
                g_PrevScrollX = (s32)g_Tilemap.scrollX.i.hi;
                g_PrevScrollY = (s32)g_Tilemap.scrollY.i.hi;
                g_api.o.InitRoomEntities(D_801375BC.def->objLayoutId);
                g_api.o.Update();
                func_800F0CD8(0);
                func_800F0CD8(0);
                DestroyEntitiesFromIndex(0x40);
                for (i = 0; i < LEN(g_unkGraphicsStruct.D_80097428); i++) {
                    g_unkGraphicsStruct.D_80097428[i] = 0;
                }
            }
            D_801375A4 = D_8013759C - PLAYER.posX.val;
            D_801375A8 = D_801375A0 - PLAYER.posY.val;
            for (i = 0, ent = g_Entities; i < TOTAL_ENTITY_COUNT; i++, ent++) {
                if (ent->flags & FLAG_UNK_20000) {
                    ent->posX.val -= D_801375A4;
                    ent->posY.val -= D_801375A8;
                }
            }
            i = 0;
            func_80121F14(-D_801375A4, -D_801375A8);
            D_801375A4 = D_801375A4 >> 16;
            D_801375A8 = D_801375A8 >> 16;
            // Note: g_PrimBuf is MAX_PRIM_COUNT=1280 total in size.
            for (i = 0, prim = &g_PrimBuf[0]; i < 1024; i++, prim++) {
                if (prim->drawMode & DRAW_UNK_100) {
                    switch (prim->type & 0xf) {
                    case PRIM_G4:
                    case PRIM_GT4:
                        prim->x3 -= D_801375A4;
                        prim->y3 -= D_801375A8;
                    case PRIM_GT3:
                        prim->x2 -= D_801375A4;
                        prim->y2 -= D_801375A8;
                    case PRIM_LINE_G2:
                        prim->x1 -= D_801375A4;
                        prim->y1 -= D_801375A8;
                    case PRIM_TILE:
                    case PRIM_SPRT:
                        prim->x0 -= D_801375A4;
                        prim->y0 -= D_801375A8;
                    case PRIM_NONE:
                    case PRIM_ENV:
                        break;
                    }
                }
            }
            if (g_StageId != STAGE_RTOP) {
                DestroyEntitiesFromIndex(0x40);
                for (i = 0; i < LEN(g_unkGraphicsStruct.D_80097428); i++) {
                    g_unkGraphicsStruct.D_80097428[i] = 0;
                }
                g_PrevScrollX = g_Tilemap.scrollX.i.hi;
                g_PrevScrollY = g_Tilemap.scrollY.i.hi;
                g_api.o.InitRoomEntities(D_801375BC.def->objLayoutId);
                g_api.o.Update();
                func_800F0CD8(0);
                func_800F0CD8(0);
                DestroyEntitiesFromIndex(0x40);
                for (i = 0; i < LEN(g_unkGraphicsStruct.D_80097428); i++) {
                    g_unkGraphicsStruct.D_80097428[i] = 0;
                }
            }
            g_PrevScrollX = g_Tilemap.scrollX.i.hi;
            g_PrevScrollY = g_Tilemap.scrollY.i.hi;
            if (D_80097C98 == 2) {
                D_80097C98 = 3;
                func_800EA5AC(0x40, 0xFF, 0xFF, 0xFF);
            } else {
                D_80097C98 = 0;
            }
            g_api.o.InitRoomEntities(D_801375BC.def->objLayoutId);
            g_api.o.Update();
            g_api.o.Update();
            func_800F0940();
            func_800E414C();
            func_800F24F4();
            if (D_80097C98 == 3) {
                g_GameEngineStep = Engine_Normal;
            }
#if VERSION >= VER_JP11 && TARGET != TARGET_PSP
            func_8011A9D8();
#endif
            g_MenuStep++;

            break;
        case MENU_STEP_EXIT_4:
            if (!func_800EB720()) {
#ifdef PLATFORM_PSYZ
                if (g_CorridorArm) { // the corridor: no fade from black
                    g_CorridorArm = 0;
                    g_GameEngineStep = Engine_Normal;
                    break;
                }
                if (s_SlideArm) { // the room slide: no fade from black
                    s_SlideArm = 0;
                    g_GameEngineStep = Engine_Normal;
                    break;
                }
#endif
                SetFadeMode(FADE_FROM_BLACK);
                g_MenuStep++;
            }
            break;
        case MENU_STEP_EXIT_5:
            if (func_801025F4()) {
                g_GameEngineStep = Engine_Normal;
            }
            break;
        }
        UpdateFade(true);
        UpdateFade(true);
        break;
    case 0x5:
        if (g_unkGraphicsStruct.unk28 != 0) {
            if (g_StageId != STAGE_ST0) {
                if (g_PlayableCharacter == PLAYER_ALUCARD) {
                    if (g_unkGraphicsStruct.unk28 == 0xFFF) {
                        EntityAlucard();
                        func_8011A870();
                        g_api.o.UpdateStageEntities();
                        if (g_pads[1].pressed & PAD_DOWN) {
                            g_unkGraphicsStruct.unk28 = 0;
                        }
                    } else {
                        if (g_unkGraphicsStruct.unk28 != 0xFF) {
                            func_8010DF70(g_unkGraphicsStruct.unk28);
                            UpdatePlayerEntities();
                        }
                        g_api.o.UpdateStageEntities();
                        UpdateCameraShake();
                    }
#if TARGET == TARGET_PSP
                } else if (g_PlayableCharacter == PLAYER_RICHTER) {
                    g_api.o.UpdateStageEntities();
                    UpdateCameraShake();
                } else if (g_unkGraphicsStruct.unk28 == 0x100) {
                    RichterUpdater = g_PlOvl.D_8013C000;
                    RichterUpdater();
                    RichterUpdater = D_psp_08CE9C48;
                    RichterUpdater();
                    g_api.o.UpdateStageEntities();
                    UpdateCameraShake();
#endif
                } else {
                    g_api.o.UpdateStageEntities();
                    UpdateCameraShake();
                }
            } else {
                D_8013759C = PLAYER.posX.i.hi;
                D_801375A0 = PLAYER.posY.i.hi;
                RichterUpdater = g_PlOvl.D_8013C000;
                RichterUpdater();
                RichterUpdater = g_PlOvl.D_8013C008;
                RichterUpdater();
                D_801375A4 = D_8013759C - PLAYER.posX.i.hi;
                D_801375A8 = D_801375A0 - PLAYER.posY.i.hi;
                g_PlayerX -= D_801375A4;
                g_PlayerY -= D_801375A8;
            }
        } else {
            func_8010E168(1, 0x30);
            g_GameEngineStep = Engine_Normal;
            PlaySfx(SET_UNPAUSE_SFX_SCRIPTS);
        }
        DrawHudSubweapon();
        return;
    case Engine_10:
        switch (g_MenuStep) {
        case MENU_STEP_INIT:
            if (g_IsUsingCd) {
                break;
            }
            PlaySfx(SET_UNK_81);
            currentMusicId = 0;
            if (g_StageId == STAGE_ST0) {
                SetGameState(Game_GameOver);
                ClearImage(&g_Vram.D_800ACDA0, 0xFF, 0xFF, 0xFF);
                SetGPUBuffRGB(-1);
                DestroyEntitiesFromIndex(0);
                DestroyAllPrimitives();
                func_800EDAE4();
                return;
            }
            SetGameState(Game_GameOver);
            func_800E5498();
            return;
        case MENU_STEP_FADE_FROM_GAME:
            if (func_801025F4() != 0) {
                g_MenuStep++;
            }
            break;
        case MENU_STEP_OPENING:
            SetGameState(Game_GameOver);
            SetGPUBuffRGBZero();
            break;
        }
        UpdateFade(false);
        break;
    }
}
