// SPDX-License-Identifier: AGPL-3.0-or-later
// First object of the game state range of src/pc/rewind.c: CMakeLists.txt
// links it right before stubs.c and the game core, rewind_hi.c right after.
char g_RewindDataLo[16] = {1};
char g_RewindBssLo[16];
