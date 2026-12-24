// SPDX-License-Identifier: AGPL-3.0-or-later
#include <game.h>
#include <psyz/module.h>
#include <stage.h> // LayoutEntity
#include "overlay.h"
#include "../room_stitch.h"
#include "../spawn_point.h"
#include "../rewind.h"
#include "../pc.h"
#include <string.h>

static const char* OverlayPath(const char* name, char* buf, int len) {
    (void)buf;
    (void)len;
    return name;
}

// Psyz_ModuleOpen calls the overlay's Psyz_ModuleStart, which fills 'o'
static bool LoadOverlay(PsyzModule* current, const char* name, void* o) {
    char path[160];
    if (*current) {
        Psyz_ModuleClose(*current);
        *current = 0;
    }
    *current = Psyz_ModuleOpen(OverlayPath(name, path, sizeof(path)), o);
    Rewind_OnLoad(current, *current ? name : NULL);
    if (!*current) {
        ERRORF("failed to load overlay '%s'", name);
        return false;
    }
    INFOF("loaded overlay '%s'", name);
    return true;
}

#ifdef ENABLE_SATURN_STAGES
// Six stages have Saturn rooms stitched in (CMakeLists add_saturn_stitch).
// Each is built twice: <name> with the PS1 rooms, <name>_sat with the
// stitched ones. The stitched rooms need the Saturn disc's files (their
// tiles in the converted F_<STAGE>.BIN, the Saturn stages behind their
// doors). Without the Saturn disc the stage keeps its PS1 rooms.
static const char* StageModule(const char* name) {
    static const char* const stitched[][2] = {
        {"np3", "np3_sat"},   {"no0", "no0_sat"},   {"no4", "no4_sat"},
        {"rno0", "rno0_sat"}, {"rno3", "rno3_sat"}, {"rno4", "rno4_sat"}};
    int i;
    for (i = 0; i < LEN(stitched); i++) {
        if (!strcmp(name, stitched[i][0]) && Saturn_Installed()) {
            return stitched[i][1];
        }
    }
    return name;
}
#endif

extern LayoutEntity** g_pStObjLayoutHorizontal; // set by each stage module
extern LayoutEntity** g_pStObjLayoutVertical;

// Changes one u16 of one layout entry of the room at (left,top), in both lists.
// The entry must still hold 'old': another layout, or a second load of a
// module that stayed in memory, is left alone.
static void PatchLayoutEntry(const Overlay* o, s32 left, s32 top,
                             const u16 old[5], int field, u16 value) {
    const RoomHeader* r;
    for (r = o->rooms; r->left != 0x40; r++) {
        int i;
        if (r->left != left || r->top != top || r->load.tilesetId == 0xFF) {
            continue;
        }
        for (i = 0; i < 2; i++) {
            LayoutEntity** lists =
                i ? g_pStObjLayoutVertical : g_pStObjLayoutHorizontal;
            u16* e = (u16*)lists[r->load.objLayoutId];
            // a list starts with 0xFFFE and ends with 0xFFFF
            if (*e != 0xFFFE) {
                continue;
            }
            for (e += 5; *e != 0xFFFF; e += 5) {
                if (!memcmp(e, old, 5 * sizeof(u16))) {
                    e[field] = value;
                }
            }
        }
    }
}

static void FixStageLayouts(const char* name, const Overlay* o) {
    // {x, y, entity id, spawn id << 8 | slot, params}
    if (!strcmp(name, "no4")) {
        // From sotn-ultimate (renanbianchi), mods/sotn-ultimate/src/items/
        // no4_mod_glaring_cloth.h: both Heart Vessels had prize index 0, so
        // taking one removed the other (st/no4/d_prize_drops.c)
        static const u16 vessel[5] = {128, 169, 0x0C, 0x0010, 0};
        PatchLayoutEntry(o, 36, 27, vessel, 4, 41);
    } else if (!strcmp(name, "no0")) {
        // The Cthulhu death can hold the slot of the camera lock trigger,
        // which was then never made: 0xA000 is "always create"
        static const u16 lock[5] = {1280, 672, 0x12, 0x0031, 3};
        PatchLayoutEntry(o, 21, 34, lock, 2, 0xA000 | 0x12);
    }
}

static PsyzModule CurrentStageOverlay;
s32 g_StageMusicId;
// the loaded stage module ("no0" or "no0_sat"): the key of the room_edge 3
// table (4CE2C.c, edge_fill_table.h), as the room numbers differ
char g_StageModule[16];
bool LoadStageOverlay(const char* name, Overlay* o) {
    const char* module = name;
#ifdef ENABLE_SATURN_STAGES
    module = StageModule(name);
#endif
    g_PcStageLayerRenderer = NULL;
    g_PcStageNativeLayer = NULL;
    g_WideBandTop = g_WideBandBottom = 0; // a Saturn module sets its band
    g_StageMusicId = 0;                   // and its music
    Music_SaturnStageEntry(
        !strcmp(name, "stage16"), !strcmp(name, "lib"), D_80097C98 == 6);
    g_StageModule[0] = '\0';
    if (!LoadOverlay(&CurrentStageOverlay, module, o)) {
        return false;
    }
    strncpy(g_StageModule, module, sizeof(g_StageModule) - 1);
    FixStageLayouts(name, o); // first: a stitched room copies the lists
    // the module: the _sat room table has other room numbers
    RoomStitch_HookOverlay(module, o);
    SpawnPoint_HookOverlay(o);
    return true;
}

static PsyzModule CurrentServantOverlay;
bool LoadServantOverlay(const char* name, ServantDesc* o) {
    return LoadOverlay(&CurrentServantOverlay, name, o);
}

static PsyzModule CurrentWeaponOverlay[2];
bool LoadWeaponOverlay(const char* name, unsigned handId, Weapon* o) {
    if (handId >= LEN(CurrentWeaponOverlay)) {
        ERRORF("hand ID %d not valid", handId);
        return false;
    }
    return LoadOverlay(&CurrentWeaponOverlay[handId], name, o);
}
