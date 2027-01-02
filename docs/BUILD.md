# Build from source

This page is for developers and for players who want to build the game themselves.
Players who want a release should read the [player guide](https://customfw.xyz/sotn-decomp/), [README_INSTALL.md](../README_INSTALL.md) and [DATAMAKER.md](DATAMAKER.md) instead.

No game data is in this repository. Put your own discs in `games/` (with `build.py`) or in `disks/` (manual build).

## Build with `build.py`

1. Get the source. Clone it in Linux or in WSL 2 (see "Windows" below):

   ```sh
   git clone --recurse-submodules -b switch https://github.com/rashevskyv/sotn-reborn.git sotn-native
   cd sotn-native
   ```

2. Unpack any archives and put your disc images in `games/` inside the clone.
   Keep each `.cue` with its `.bin` tracks. The build identifies the discs by their contents.
3. Start the build:
   - Windows: double-click `build.bat`. It runs the build in WSL and opens `out\` at the end.
   - Linux or WSL: run `python3 build.py` for PC and Switch.
     For the Linux build alone, run `python3 build.py --pc-only`.

| Image in `games/` | Files | Adds |
|---|---|---|
| PlayStation, USA (SLUS-00067) | `.bin` (and `.cue`) | The game. Required. |
| PSP, Castlevania: The Dracula X Chronicles, Europe (ULES-00841) | `.iso` or `.cso` | Playable PSP Maria, her battle voice, PSP familiar names, and the Spanish language pack. |
| Sega Saturn, Japan (T-9527G) | `.bin` (and `.cue`) | The Saturn stages, Saturn Maria, Saturn sounds and music, character select and Music Hall art. |
| `ps1vram_uk.bin` of the Ukrainian Xbox 360 mod | The file | Ten Ukrainian labels: file select, name plate, HUD. Optional. |

The default build creates both output folders.

| Folder | What to do with it |
|---|---|
| `out/sd/` | Copy its contents to the root of the SD card. It holds `switch/sotn-native/` with `sotn.nro` and the game data. |
| `out/pc/` | The PC build. Start `out/pc/run.sh` (Linux) or `out\pc\run.bat` (Windows). |

More about the build:

- A missing tool stops the build. The build prints the command that installs it.
  `python3 build.py --install-deps` runs these commands with `sudo` (apt and devkitPro pacman).
- Use `--pc-only` or `--switch-only` to build one target.
  `--clean` clears `out/` and `build/auto/`. It keeps extracted discs in `disks/`.
- A second run reuses extracted data and compiled files when the inputs match.
- The log is `out/build.log`. On an error the build names the step that failed.
- The first build downloads Go modules, Rust crates and the devkitPro fork of SDL. It needs the network.
- The build makes the Ukrainian pack from this repository and the US disc.
  Ten labels also need `ps1vram_uk.bin` (see [LANGUAGES.md](LANGUAGES.md)). Without it they stay in English. Release binaries already hold these labels, and players do not need the file.
- `out/sd/` has no `sotn.ini`. The game writes it at the first start. A copied file would replace your settings.
- The game files in `out/` are hard links to the files in `build/auto/`. They use the disk space only once.
- With `ULES-00841` in `games/`, `build.py` also builds `lang/es/` for Spanish. With a PSP image and both voice manifests (`manifest_voice_jp.json`, `manifest_voice_pspen.json`) in `games/`, it extracts `voice/jp/` and `voice/psp/`.
- For the Saturn-style title menu and optional HD Music Hall art, place the local art files in `disks/titlemenu/` before building (see [MENU_JSON.md](MENU_JSON.md)). Without the five title menu files, START opens file selection.

### Windows

`build.py` and `build.bat` make the Linux build. It runs in WSL 2, and WSLg shows its window.
A native Windows build (`sotn.exe`) also exists. It is a manual MinGW build, see "Build for Windows" below.
`build.bat` needs WSL 2 with Ubuntu. If it is missing, `build.bat` prints the install command (`wsl --install -d Ubuntu-24.04`).

Clone the repository inside WSL, for example in `\\wsl.localhost\Ubuntu-24.04\home\<user>\`.
A clone on a Windows drive (`C:\`, `D:\`) also works, but the build is much slower there.
If you clone with Git for Windows, switch off the line end change: `git clone -c core.autocrlf=false ...`.

## What you need

### Discs

Use `games/` with `build.py`. For the manual build below, put your disc images in `disks/`.
The table gives the name that sotn-decomp uses for each version.

| Disc | sotn-decomp name | Required | Adds |
|---|---|---|---|
| PlayStation, US (SLUS-00067) | `us` | Yes | The whole game. |
| PSP, Castlevania: The Dracula X Chronicles, Europe (ULES-00841) | `pspeu` | No | Maria as a player, her voice, familiar names, Spanish pack (`lang/es/`). |
| Sega Saturn, Japan (T-9527G) | `saturn` | No | The Saturn stages, Saturn Maria, Saturn sounds and music, character select and Music Hall art. |

`build.py` checks the disc IDs. The manual build uses the extracted files.

### Tools (Debian or Ubuntu, also under WSL 2)

- The upstream packages: `sudo apt install $(cat tools/requirements-debian.txt)`.
- CMake 3.28 or later, Ninja, a C and C++ compiler (GCC or Clang).
- Rust (`rustup`, stable `cargo`). Every build needs it.
- Go 1.24 or later. Every build needs it (the disc and asset tools are in Go).
  Check with `command -v go`, `go version` and `cargo --version`.
  If a command is not found, add its folder to `PATH` first.
  Disc extraction fails with `go: command not found` otherwise.
- `xxd` (Maria's voice), `7z` (PSP), `bchunk` (Saturn), `ffmpeg` with the ATRAC3plus decoder (voice sets).
- Python 3 with Pillow (with FreeType and libraqm), PyYAML and numpy:
  `sudo apt install python3-pil python3-yaml python3-numpy libraqm0`.
  Check: `python3 -c "from PIL import features; print(features.check('freetype2'), features.check('raqm'))"` prints `True True`.
- For the Linux build: the X11 or Wayland development packages that SDL3 needs
  (see the SDL3 documentation; SDL is built from `tools/psyz/external/SDL`).

For the Switch build you also need:

- [devkitPro](https://devkitpro.org/wiki/Getting_Started) with `switch-dev`, `switch-mesa` and `switch-libdrm_nouveau`
  (`sudo dkp-pacman -S switch-dev switch-mesa switch-libdrm_nouveau`).
- The devkitPro fork of SDL3, branch `switch-sdl-3.4`, with the patch from this repository:

  Set a Git name and email before `git am`. Use `~/SDL-switch` in both commands.

  ```sh
  git clone -b switch-sdl-3.4 https://github.com/devkitPro/SDL.git ~/SDL-switch
  git -C ~/SDL-switch am "$PWD/tools/sdl-switch/0001-switch-SetWindowSize-uses-the-pending-size.patch"
  ```

  Run the second command from the root of this repository.

## How the parts fit

```mermaid
flowchart LR
    subgraph discs[Your discs]
        PS1[PS1 US<br>sotn.us.cue + .bin]
        PSP[PSP EU<br>sotn.pspeu.iso]
        SAT[Saturn JP<br>sotn.saturn.cue + .bin]
    end
    PS1 -->|make extract_disk| US[disks/us]
    PSP -->|make extract_disk VERSION=pspeu| PSPD[disks/pspeu]
    SAT -->|make extract-disk VERSION=saturn| SATD[disks/saturn]
    US -->|make extract| ASSETS[assets/]
    US & ASSETS & PSPD & SATD --> CMAKE[CMake build<br>pcdata, Maria, Saturn stages, Ukrainian pack]
    CMAKE --> PC[build/pc/sotn<br>+ build/pc/data]
    CMAKE --> NRO[build/switch/sotn.nro<br>+ build/switch/data]
    NRO -->|copy to the SD card| SD[/switch/sotn-native/]
```

## Manual build

These are the steps that `build.py` does for you.

### 1. Get the source

```sh
git clone --recurse-submodules -b switch https://github.com/rashevskyv/sotn-reborn.git sotn-native
cd sotn-native
```

### 2. Put the discs in `disks/`

- PS1: the `.cue` file and its `.bin` tracks. Rename the cue file to `disks/sotn.us.cue`.
  The `FILE` lines in the cue must point at the `.bin` files (relative to `disks/`).
- PSP: `disks/sotn.pspeu.iso`. If you already have the extracted files, copy the
  folder `PSP_GAME` to `disks/pspeu/PSP_GAME/`. The build needs
  `PSP_GAME/USRDIR/res/ps/PSPBIN/dra.bin`, `PSP_GAME/USRDIR/res/ps/PSPBIN/maria.bin`
  and `PSP_GAME/USRDIR/res/ps/snd_e/SE/sd_mar2.spk`.
- Saturn: `disks/sotn.saturn.bin` and `disks/sotn.saturn.cue`. If you already have
  the extracted files, copy them to `disks/saturn/`. The build reads `TITLE.*`,
  `0.BIN`, `GAME.PRG`, `LOAD.MAP`, `RLOAD.MAP`, `SUB_DISP.MAP`, `STAGE_*`, `RSTAGE*`, `WARP.*`,
  `MARIA.*`, `MAR_W.CHR`, `WEAPON0.*`, `ALUCARD.PRG`, `ALC_W.CHR`, `RICHTER2.*`, `RIC_W2.CHR`,
  `SD/*.PCM` and `SD/*.CRT` from there.
  Skip a platform's image extraction command when you copied its extracted folder.

### 3. Extract the discs

```sh
make extract_disk                       # PS1 -> disks/us
make extract_disk VERSION=pspeu         # PSP -> disks/pspeu (optional)
make extract-disk VERSION=saturn        # Saturn -> disks/saturn (optional)
make python-dependencies                # Python tools of sotn-decomp, in .venv
make extract                            # PS1 assets -> assets/
make build_assets                       # assets -> src/**/gen/ (C files, not in git)
```

The PSP step needs only these files from the image:
`PSP_GAME/USRDIR/res/ps/PSPBIN/dra.bin`, `maria.bin` and `res/ps/snd_e/SE/sd_mar2.spk`.

### 4. Build for PC (Linux)

```sh
cmake -S . -B build/pc -G Ninja -DENABLE_ASAN=OFF -DPSYZ_RENDERER=sdl3_gl \
      -DENABLE_SATURN_STAGES=ON -DSATURN_STAGE_AUDIO=ON
cmake --build build/pc
```

- Leave out `-DENABLE_SATURN_STAGES=ON -DSATURN_STAGE_AUDIO=ON` if you have no Saturn files.
  The sound step needs the submodule `tools/saturn/sound-player`
  (`git submodule update --init --recursive tools/saturn/sound-player`).
- Use a new `build/` folder when you add or remove a disc. An old build folder keeps
  files made from the old disc set.
- CMake enables PSP Maria when the extracted PSP disc contains `maria.bin`.
  It enables Saturn Maria when `disks/saturn/` contains `MARIA.PRG` and `MARIA.CHR`.
  Use `-DUSE_PLAYER_MARIA=OFF` or `-DUSE_SATURN_MARIA=OFF` to disable either character.
- Optional: `-DSOTN_CHARSEL_ART=<folder>` with your own portraits for the character select screen
  (`alucard.webp`, `richter.webp`, `maria_psp.png`, `maria_psx.png`). A missing file uses the Saturn portrait.
- Optional: `-DSOTN_TITLEMENU_ART=<folder>` (default `disks/titlemenu/`) for the title menu and Music Hall art (see [MENU_JSON.md](MENU_JSON.md)).
- `make pc` is a short way to build with the default options.

Run it:

```sh
build/pc/sotn
```

The game reads its files from `build/pc/data` (a copy of `disks/us`, plus the Saturn stages).
The window is 1280x720 and the view is 16:9 at scale 3. `--wide N` sets another scale.
Settings: `build/pc/sotn --ini sotn.ini` reads and writes a settings file (see [SETTINGS.md](SETTINGS.md) and [INI.md](INI.md)).

### 5. Build for Nintendo Switch

```sh
export DEVKITPRO=/opt/devkitpro
cmake -S . -B build/switch -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Switch.cmake -DCMAKE_BUILD_TYPE=Release \
      -DENABLE_ASAN=OFF -DPSYZ_RENDERER=sdl3_gl -DPSYZ_SDL_DIR=$HOME/SDL-switch \
      -DENABLE_SATURN_STAGES=ON -DSATURN_STAGE_AUDIO=ON
cmake --build build/switch
```

The result is `build/switch/sotn.nro`. Use both Saturn flags only if you extracted the Saturn disc.
The PC portrait option applies here too. Add `-DSOTN_NRO_ICON=/path/to/icon.jpg` for a custom 256 × 256 JPEG icon.
For Nintendo Switch 2 (`libounce`), configure with `cmake --preset switch2` and `cmake --build --preset switch2` (see `CMakePresets.json`). To build all six release archives locally, see [tools/release/README.md](../tools/release/README.md).

### 5a. Build for Windows

The Windows build is a cross build with MinGW-w64 (`sudo apt install mingw-w64`), in Linux or WSL:

```sh
cmake -S . -B build/win -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=tools/psyz/psyz/cmake/windows-x86_64.cmake -DCMAKE_BUILD_TYPE=Release \
      -DENABLE_ASAN=OFF -DPSYZ_RENDERER=sdl3_gl -DPSYZ_STATIC_MODULES=ON -DSOTN_PC_DATA_DIR=data \
      -DENABLE_SATURN_STAGES=ON -DSATURN_STAGE_AUDIO=ON
cmake --build build/win
```

The build creates `build/win/sotn.exe` and `build/win/data/`. Use both Saturn flags only if you extracted the Saturn disc.
The EXE includes all HD packs (a build from source; see "Release build" below). Follow [Make the Windows folder](../README_INSTALL.md#3b-make-the-windows-folder)
to copy the game data, apply the Saturn room files when available and prepare the XA filename.

### Map pictures of the painted castle map

Our own art of the map is in `tools/castlemap/art/` and goes into the program.
The room pictures (`tiles_*`, `fog_*`) come from your discs. `build.py` does not make them. Make them after the first build, then build again:

```sh
python3 tools/castlemap/make.py --repo . --out disks/castlemap --saturn build/auto/pc
```

`--saturn` names a CMake build folder with Saturn stages (for example `build/auto/pc` or `build/win`). Leave it out without the Saturn disc.
The script needs Python with NumPy and Pillow.

### Light on the Axe Knight's armour

The lit armour comes from your disc. `build.py` does not make it. Make it after the first build, then build again:

```sh
python3 tools/armourlight/make.py
```

It reads the pictures that the build put in `assets/st/nz0` and writes `disks/armour_light.inc`.
The script needs Python with NumPy and Pillow.

### Release build

`-DSOTN_PUBLIC_BUILD=ON` (default `OFF`) leaves the `en`, `uk` and `es` HD packs, the room pictures the lit armour and the PSP English subtitles out of the program.
Data Maker then writes them to `data/HD/`, `data/CASTLEMAP/` and `data/ARMOUR_LIGHT.BIN` next to the game. `tools/release/make_release.sh` uses this option.

### 6. Install on the Switch

The port uses its own folder, `/switch/sotn-native/`, on the SD card:

| Path on the SD card | What | From |
|---|---|---|
| `/switch/sotn-native/sotn.nro` (or `sotn-reborn-<version>-switch1.nro` / `sotn-reborn-<version>-switch2.nro` from releases) | The program | `build/switch/sotn.nro` or release archive (do not mix Switch 1 and Switch 2 binaries) |
| `/switch/sotn-native/data/` | The game files | `build/switch/data/` (all of it, including `SATURN/` when Saturn is enabled) |
| `/switch/sotn-native/data/ST/<STAGE>/F_<STAGE>.BIN` | Saturn stitched rooms (only with Saturn stages) | `build/switch/saturn_stitches/disks/us/ST/` (copy over `data/ST/`) |
| `/switch/sotn-native/voice/jp/`, `voice/psp/` | Voice sets (optional) | see [AUDIO_VOICES.md](AUDIO_VOICES.md) |
| `/switch/sotn-native/music/` | Music files (optional) | see [MUSIC.md](MUSIC.md) |
| `/switch/sotn-native/lang/es/` | Spanish language pack (optional) | `build/lang/es/` (built by `build.py` or Data Maker from `ULES-00841`) |
| `/switch/sotn-native/menu.json` | Custom port menu layout (optional) | see [MENU_JSON.md](MENU_JSON.md) |
| `/switch/sotn-native/sotn.ini` | Settings | written by the game at the first start |

The game rewrites `sotn-xa.cue` at start when one XA name exists.
The cue must be writable. It points at `data/SD/XA_STR1` or `data/SD/XA_STR1.`.
The game also writes these files there: `sotn.log`, `sotn.prev.log`, `sotn.out.log`
and the memory cards `bu00/` and `bu10/` (up to 15 files per folder; keep extra backups outside).
No other files are needed. Start the port from the homebrew menu.
