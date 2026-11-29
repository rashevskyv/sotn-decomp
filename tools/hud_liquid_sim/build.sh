#!/bin/sh
# Builds the HUD liquid simulator for Windows (sim.c) with the SDL3 of
# build/win: run `cmake --build build/win` first. Out: $1, or
# build/win/hud_liquid_sim.exe.
cd "$(dirname "$0")/../.." || exit 1
x86_64-w64-mingw32-gcc -O2 -std=gnu11 -mwindows -o "${1:-build/win/hud_liquid_sim.exe}" \
    tools/hud_liquid_sim/sim.c -Isrc/dra -Isrc/pc \
    -Itools/psyz/external/SDL/include \
    build/win/tools/psyz/psyz/sdl/libSDL3.a -static \
    -ladvapi32 -lcomdlg32 -ldinput8 -lgdi32 -limm32 -lkernel32 -lm -lole32 \
    -loleaut32 -lopengl32 -lsetupapi -lshell32 -luser32 -luuid -lversion \
    -lwinmm -lwinspool -lws2_32
