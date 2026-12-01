// SPDX-License-Identifier: AGPL-3.0-or-later
#include "mar.h"
#include <cutscene.h>

u8 cutscene_data[] = {
#include "gen/cutscene_data.h"
#include "gen/cutscene_events.h"
};

#ifdef VERSION_PC
const u32 cutscene_data_size = sizeof(cutscene_data);
#endif
