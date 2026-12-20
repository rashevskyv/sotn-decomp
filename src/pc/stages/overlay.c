// SPDX-License-Identifier: AGPL-3.0-or-later
#include <game.h>
#include <psyz/module.h>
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
