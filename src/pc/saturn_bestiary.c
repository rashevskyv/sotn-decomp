// SPDX-License-Identifier: AGPL-3.0-or-later
// saturn_bestiary.h. The included headers are build output of
// tools/saturn/entities/gdn_entities.py (data/ST/<STAGE>/).
#include <game.h>
#include "kill_stats.h"
#include "saturn_bestiary.h"
#include "STAGE15/gdn_records.h" // s_GdnEnemyDefs: the GAME.PRG records
#include "STAGE15/gdn_pics.h"
#include "STAGE16/gdn_pics.h"
#include "RSTAGE15/gdn_pics.h"
#include "RSTAGE16/gdn_pics.h"

extern EnemyDef g_EnemyDefs[]; // src/dra/dra.h

void SaturnBestiary_Record(int id) {
    int i = id - GDN_ENEMY_FIRST;

    if ((u32)i >= GDN_ENEMY_COUNT) {
        return;
    }
    g_EnemyDefs[id] = s_GdnEnemyDefs[i];
    // as stage_saturn.c: the translated name (ENEMY table, hash of the text)
    g_EnemyDefs[id].name =
        LANG_ROW(5 /* T_ENEMY */, 0xFFFF, s_GdnEnemyDefs[i].name);
}

const u16* SaturnBestiary_Picture(int entry) {
    switch (KillStats_SaturnId(entry)) {
#define PIC(id)                                                                \
    case id:                                                                   \
        return s_BestPic##id;
        GDN_PICS_STAGE15
        GDN_PICS_STAGE16
        GDN_PICS_RSTAGE15
        GDN_PICS_RSTAGE16
#undef PIC
    }
    return NULL;
}
