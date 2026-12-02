# CMake presets

Use CMake 3.21 or newer, Ninja, Cargo, Go, and Python 3. Put these tools on
your `PATH`. Initialize the project's Git submodules, including the SDL
and cimgui submodules under `tools/psyz`.
The Windows preset uses the MinGW-w64 x86-64 cross-compiler.
All presets enable PSP Maria. Before configuring, make the extracted PSP
disc files available under `disks/pspeu` and prepare the generated stage
sources under `src/st/*/gen` and `src/boss/*/gen`.

Run `cmake --list-presets=all` to see the available presets.
Run `cmake --preset linux` to configure and `cmake --build --preset linux`
to build. Use `win`, `switch`, or `switch2` in the same commands for other
platforms. Each preset uses its existing build folder under `build/`.
Reuse its cache from the checkout that created it.

Export paths in the shell that runs CMake. Use absolute paths in that shell's
format, such as `/mnt/d/...` in WSL. Set the optional variables before
configuring to keep those paths from an existing cache. An unset optional
variable supplies an empty value.

| Variable | Purpose | Hub value or location |
| --- | --- | --- |
| `SOTN_ICON` | Optional Windows `.ico` executable icon | `D:\git\dev\sotn-native\runs\step153\assets\icon.ico` |
| `SOTN_NRO_ICON` | Optional 256×256 JPEG icon for Switch and Switch 2 | `D:\git\dev\sotn-native\runs\step153\assets\icon.jpg` |
| `SOTN_CHARSEL_ART` | Optional directory of character-select portraits | `D:\git\dev\sotn-native\runs\step37\src_art` |
| `SOTN_LANG_MEDIA` | Optional directory containing `ps1vram_uk.bin` for Ukrainian menu graphics | The Xbox 360 Ukrainian mod's `game/MEDIA` directory |
| `DEVKITPRO` | devkitPro installation root for Switch and Switch 2 | `/opt/devkitpro` in WSL |
| `PSYZ_SDL_DIR` | SDL source tree for Switch and Switch 2 | `~/sotn/SDL-switch` in WSL. Desktop presets use the bundled SDL submodule by default. |

Switch needs libnx and Switch portlibs. Switch 2 needs libounce and Switch 2
portlibs under `DEVKITPRO`. The Switch 2 preset skips the Switch 1 Mesa
paths for the pinned PsyZ target.
