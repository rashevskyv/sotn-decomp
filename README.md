# sotn-native

A native port of Castlevania: Symphony of the Night for PC (Linux, Windows), Nintendo Switch 1, and Nintendo Switch 2.
It is built from the [sotn-decomp](https://github.com/Xeeynamo/sotn-decomp) decompilation
and runs on [psyz](https://github.com/Xeeynamo/psyz), a PlayStation SDK for modern systems.
The port adds content from the Sega Saturn and PSP versions, plus Ukrainian and Spanish translations.

Українською: [README.uk.md](README.uk.md). The upstream README: [README.upstream.md](README.upstream.md).

**Install guide:** [README_INSTALL.md](README_INSTALL.md) (step by step for Windows, Linux, Nintendo Switch 1, and Nintendo Switch 2; in
[Ukrainian](README_INSTALL.uk.md)). The HD picture packs for Ukrainian, English, and shared graphics are in
`tools/lang/textures/`. The build embeds them in `sotn`, `sotn.exe` and in the NRO.
It makes no folder `data/textures/`.

**No game data is in this repository.** You need your own, legally obtained discs.
The build reads them from your disk and makes the game files on your machine.

## Quick start

**Just want to play without building?** Use [Data Maker](docs/DATAMAKER.md) ([Ukrainian](docs/DATAMAKER.uk.md)): download the release archive for your system (Windows, Linux or Switch) and Data Maker, pick your disc image, and generate the game data.

1. Get the source. Clone it in Linux or in WSL 2 (see "Windows" below):

   ```sh
   git clone --recurse-submodules -b switch https://github.com/rashevskyv/sotn-decomp.git sotn-native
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
  Ten labels also need `ps1vram_uk.bin` (see "Ukrainian language"). Without it they stay in English.
- `out/sd/` has no `sotn.ini`. The game writes it at the first start. A copied file would replace your settings.
- The game files in `out/` are hard links to the files in `build/auto/`. They use the disk space only once.
- With `ULES-00841` in `games/`, `build.py` also builds `lang/es/` for Spanish. With a PSP image and both voice manifests (`manifest_voice_jp.json`, `manifest_voice_pspen.json`) in `games/`, it extracts `voice/jp/` and `voice/psp/`.
- For the Saturn-style title menu and optional HD Music Hall art, place the local art files in `disks/titlemenu/` before building (see [docs/MENU_JSON.md](docs/MENU_JSON.md)). Without the five title menu files, START opens file selection.

### Windows

`build.py` and `build.bat` make the Linux build. It runs in WSL 2, and WSLg shows its window.
A native Windows build (`sotn.exe`) also exists. It is a manual MinGW build, see "Build for Windows" below.
`build.bat` needs WSL 2 with Ubuntu. If it is missing, `build.bat` prints the install command (`wsl --install -d Ubuntu-24.04`).

Clone the repository inside WSL, for example in `\\wsl.localhost\Ubuntu-24.04\home\<user>\`.
A clone on a Windows drive (`C:\`, `D:\`) also works, but the build is much slower there.
If you clone with Git for Windows, switch off the line end change: `git clone -c core.autocrlf=false ...`.

## What works

| Part | State |
|---|---|
| PC (Linux, x86-64) build of the PS1 US game | Works. Main test platform for the code. |
| PC (Windows, x86-64) build, MinGW, one `sotn.exe` | Works. Manual build (see "Build for Windows"). |
| Nintendo Switch 1 NRO (homebrew, `libnx`) | Works. Tested on one console. |
| Nintendo Switch 2 NRO (homebrew, `libounce`) | Built with `cmake --preset switch2` and shipped in releases as `sotn-<version>-switch2.nro`. |
| Wide view (auto or chosen aspect) at an integer scale, foldered port menu, button icons, rumble (PC and Switch) | Works. |
| Title screen menu and Music Hall (45 PlayStation 1 and Sega Saturn tracks) | Works. Title menu needs `disks/titlemenu/` at build time; Music Hall uses `disks/titlemenu/`, Saturn disc art, or plain shapes. |
| Saturn stages: Underground Garden, Cursed Prison, their inverted versions and sixth warp room; stitched rooms | Experimental. Enemies and bosses are ported by hand and can differ from the Saturn game. |
| Saturn character select screen | Works. Needs the Saturn disc for its art. |
| Maria as a player (from the PSP version) | Experimental. |
| Maria as a player (from the Saturn version, her own moves) | Experimental. The Saturn disc is enough to enable her. |
| PlayStation Portable familiar names, the two Japanese familiar cards | Works (the cards are an option). |
| Voice sets (Japanese and PlayStation Portable English) | Works, but see "Voice sets" below: the pack cannot be made from this repository alone yet. |
| Ukrainian language | Works. Without `ps1vram_uk.bin` ten labels stay in English (see "Ukrainian language" below). |
| Spanish language | Works. Built by `build.py` or Data Maker from the European PlayStation Portable disc (`ULES-00841`) into `lang/es/` next to the game. |
| Corner minimap, equipment sorting, Forest Protection spell, Sega Saturn/PlayStation 1 balance presets | Works. |
| Custom menu layout (`menu.json`) and web menu editor (`tools/menu_editor/menu_editor.html`) | Works. |
| Cheats (off, on, or on for this session; separate `C` save files), teleport list and map, boss list (a rematch of a beaten boss), tile editor page (port 8080, no password) | Test tools. |

Offline tests: `python3 tools/test/run.py offline` (no game data needed).
Tests with the game and the release checks: see [docs/TESTING.md](docs/TESTING.md). Most game tests are still manual. Expect bugs.

More documents:

- [docs/ASSET_SOURCES.md](docs/ASSET_SOURCES.md): where each piece of game data comes from. Nothing proprietary is in git.
- [docs/FONTS.md](docs/FONTS.md): each font, where it is used, its licence.
- [docs/INI.md](docs/INI.md): every key and default in `sotn.ini`.
- [docs/MENU_JSON.md](docs/MENU_JSON.md): `menu.json` layout, title menu art and Music Hall art.
- [docs/TESTING.md](docs/TESTING.md): the tests and the release checklist.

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
git clone --recurse-submodules -b switch https://github.com/rashevskyv/sotn-decomp.git sotn-native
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
  `MARIA.*`, `MAR_W.CHR`, `WEAPON0.*`, `ALUCARD.PRG`, `ALC_W.CHR`,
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
- Optional: `-DSOTN_TITLEMENU_ART=<folder>` (default `disks/titlemenu/`) for the title menu and Music Hall art (see [docs/MENU_JSON.md](docs/MENU_JSON.md)).
- `make pc` is a short way to build with the default options.

Run it:

```sh
build/pc/sotn
```

The game reads its files from `build/pc/data` (a copy of `disks/us`, plus the Saturn stages).
The window is 1280x720 and the view is 16:9 at scale 3. `--wide N` sets another scale.
Settings: `build/pc/sotn --ini sotn.ini` reads and writes a settings file (see "Settings").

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
For Nintendo Switch 2 (`libounce`), configure with `cmake --preset switch2` and `cmake --build --preset switch2` (see `CMakePresets.json`). To build all six release archives locally, see [tools/release/README.md](tools/release/README.md).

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
The EXE includes the HD packs. Follow [Make the Windows folder](README_INSTALL.md#3b-make-the-windows-folder)
to copy the game data, apply the Saturn room files when available and prepare the XA filename.

### 6. Install on the Switch

The port uses its own folder, `/switch/sotn-native/`, on the SD card:

| Path on the SD card | What | From |
|---|---|---|
| `/switch/sotn-native/sotn.nro` (or `sotn-<version>-switch1.nro` / `sotn-<version>-switch2.nro` from releases) | The program | `build/switch/sotn.nro` or release archive (do not mix Switch 1 and Switch 2 binaries) |
| `/switch/sotn-native/data/` | The game files | `build/switch/data/` (all of it, including `SATURN/` when Saturn is enabled) |
| `/switch/sotn-native/data/ST/<STAGE>/F_<STAGE>.BIN` | Saturn stitched rooms (only with Saturn stages) | `build/switch/saturn_stitches/disks/us/ST/` (copy over `data/ST/`) |
| `/switch/sotn-native/voice/jp/`, `voice/psp/` | Voice sets (optional) | see "Voice sets" |
| `/switch/sotn-native/music/` | Music files (optional) | see "Music files" |
| `/switch/sotn-native/lang/es/` | Spanish language pack (optional) | `build/lang/es/` (built by `build.py` or Data Maker from `ULES-00841`) |
| `/switch/sotn-native/menu.json` | Custom port menu layout (optional) | see [docs/MENU_JSON.md](docs/MENU_JSON.md) |
| `/switch/sotn-native/sotn.ini` | Settings | written by the game at the first start |

The game rewrites `sotn-xa.cue` at start when one XA name exists.
The cue must be writable. It points at `data/SD/XA_STR1` or `data/SD/XA_STR1.`.
The game also writes these files there: `sotn.log`, `sotn.prev.log`, `sotn.out.log`
and the memory cards `bu00/` and `bu10/` (up to 15 files per folder; keep extra backups outside).
No other files are needed. Start the port from the homebrew menu.

## Settings (`sotn.ini`)

The game writes the file with the default values when it is missing.
The port menu changes most of them in the game. A missing key keeps its default.
The built-in `menu_default.json` overrides some initial defaults when no `sotn.ini` overrides them (`scale = max`, `fullscreen = 1`, `minimap = 1`, `minimap_size = 4x4`, `skip_cd_rooms = 1`, `balance_set = saturn`, `dialogue_skip = 1`).
For the full list of keys and defaults, see [docs/INI.md](docs/INI.md).

| Key | Values | Default | Effect |
|---|---|---|---|
| `scale` | 1 to 8, `max` | 5 (`max` in menu defaults) | Integer pixel scale of the wide view. `max` always takes the highest scale that fits the screen. |
| `aspect` | `auto`, `4:3`, `16:10`, `16:9`, `21:9`, `2.39:1`, `32:9` | `auto` | Picture shape inside the window. `auto` follows the window or screen. |
| `fullscreen` | 0, 1 | 0 (`1` in menu defaults) | PC: start in borderless fullscreen. F11 (or F4) switches it in the game; Esc leaves it, a second Esc quits. |
| `voice` | `ps1`, `jp`, `psp` | `ps1` | Voice set. `jp` and `psp` need the clips in `voice/`; a missing clip plays the PS1 voice. |
| `sound_mode` | `stereo`, `mono`, `save` | `stereo` | `stereo` starts new and loaded games in stereo. Settings > Sound can change it during play. `mono` locks mono. `save` uses the saved mode and the original rule for new games. |
| `stereo_pan` | `strong`, `ps1` | `strong` | `strong` pans positional sounds and sounds from stage entities across the visible screen. `ps1` uses the original positional pan and centres plain sound calls. |
| `rumble` | `off`, `damage`, `sound` | `sound` | Vibrate on HP loss (`damage`), also on near sound effects (`sound`), or not at all (`off`). |
| `language` | `en`, `uk`, `es` | `en` | Language. A change needs a restart. `es` needs `lang/es/`; without it the game shows English. |
| `buttons` | `auto`, `switch`, `xbox`, `psx` | `auto` | The button icons in the menus. `auto` follows the gamepad. |
| `menu_confirm` | `auto`, `east`, `south`, `right`, `bottom` | `auto` | The pad button that confirms menu actions (`east` is right, `south` is bottom). |
| `jp_cards` | `extra`, `jp`, `off` | `extra` | The two Japanese familiar cards: added next to the US items, in the Japanese/PlayStation Portable places, or not at all. Read at start. |
| `relic_toggle` | `modern`, `stock` | `modern` | The picture of the relic switch. |
| `skip_cd_rooms` | 0, 1 | 0 (`1` in menu defaults) | 1: a door into a CD loading room (the corridor between two areas) goes on to the next area at once. 0: walk through the room, as on the disc. |
| `dialogue_skip` | 0, 1 | 0 (`1` in menu defaults) | 1: Start fast-forwards dialogue and Cross reveals or advances each box. |
| `quick_item` | 0, 1 | 1 | 1: the Pocket. A food, a medicine or the Library card, chosen on the Equip screen (top right, next to the hands), is used with L1 by default (L on Switch, key Q). 0: off. |
| `title_menu` | 0, 1 | 1 | 1: pressing Start on the title screen opens the Saturn-style menu. 0: Start begins the game at once, as on PS1. |
| `show_loading_text` | 0, 1 | 0 | 1: the NOW LOADING word and logo show while a stage loads. 0: the screen stays black. |
| `room_edge_fade` | 0, 1 | 1 | 1: in a room narrower than the wide view, nothing shows past its left and right edge (black), and the edge tile fades to black over its outer 8 pixels. Not in the menu; stays on unless changed here. |
| `balance_set` | `port`, `ps1`, `saturn` | `port` (`saturn` in menu defaults) | Base balance preset. Custom toggles keep this preset for all other rules. |
| `minimap` | 0, 1 | 0 (`1` in menu defaults) | Show explored rooms in a corner minimap during play. |
| `hd_textures` | 0, 1 | 1 | Replace original pictures with HD textures when available. |
| `room_stitch` | 0, 1 | 0 | A test: some rooms side by side play as one wide room. |
| `spawn` | a name, or empty | empty | Test start point (for example `np3-stage15-door`, `marble-soul`, `caverns-soul`, `reverse-trapdoor-underground`, `reverse-marble-soul`, `reverse-caverns-soul`; see `src/pc/spawn_point.c`). |
| `cheat_refill` | 0, 1, 2 | 0 | God mode: HP, MP and hearts stay full. 2: on for this session only. |
| `cheat_invincible` | 0, 1, 2 | 0 | Hits do nothing. 2: on for this session only. |
| `cheat_walls` | 0, 1, 2 | 0 | Mist form passes every wall and does not end. 2: on for this session only. |
| `cheat_items` | 0, 1, 2 | 0 | All weapons, items and relics. 2: on for this session only. |
| `cheat_map` | 0, 1, 2 | 0 | The whole map of both castles. 2: on for this session only. |
| `cheat_max_level` | 0, 1, 2 | 0 | Alucard and all familiars go to level 99. 2: on for this session only. |
| `cheat_skip_prologue` | 0, 1 | 0 | A new game starts as Alucard at the castle gate. |
| `editor` | 0, 1 | 0 | Tile editor page on port 8080. No password: use it only on a trusted network. |
| `overlay` | 0, 1 | 0 | A corner shows the stage, the room and the cheats. |
| `fps` | 0, 1 | 0 | A corner shows the frames per second. |
| `music_source` | `original`, `enhanced` | `original` | `enhanced` plays matching files from `music/` (see "Music files"); `original` plays disc and Saturn music. |

Games saved while cheats are active (or loaded from a cheat save) use their own file marked with a red `C` and never overwrite a clean save.
Saturn stages and Maria are build options, not settings.

## Voice sets

`tools/voicepack/extract_voice.py` makes `voice/jp/` and `voice/psp/` from the PSP image.
It needs two manifest files that map each sound to a clip in the image.
The manifests are not in this repository yet, so the voice sets cannot be made from it alone.
Without them the game uses the PS1 voices.
The plan for manifests in git (no audio, no text): [docs/ASSET_SOURCES.md](docs/ASSET_SOURCES.md).

## Music files

You can replace any music track with your own audio file. No audio is in this repository.

### 1. Put the files in the `music` folder

Make a folder named `music` here:

| System | Folder |
|---|---|
| Windows | `music\` next to `sotn.exe` |
| Linux | `music/` next to `sotn` (or `out/pc/music/` when using `build.py`) |
| Switch | `/switch/sotn-native/music/` on the SD card |

### 2. Name and format

The file name is the track ID from the tables below plus the extension, for example `30F.flac` or `SD25.mp3`.
Write the ID in capital letters and the extension in small letters.

| Format | Requirements |
|---|---|
| `.flac` | 44100 Hz, mono or stereo |
| `.mp3` | 44100 Hz, mono or stereo |
| `.ogg` (Vorbis) | 44100 Hz, stereo only, 10 minutes at most |
| `.wav` | PCM, 44100 Hz stereo recommended |

A file must be at least 1 second long.
If one track has several files, the game takes FLAC first, then PCM WAV, then the file with the highest bitrate.

**Looping tracks need a long enough file.** The game repeats the same part as on the PS1.
Without `loops.txt`, the file must be at least as long as the "Min. length" column says. A shorter file is ignored.

### 3. Turn it on

Restart the game after you copy the files. Then set **Music** to **Enhanced**:

- L3+R3 menu → **Language and sound** → **Music**
- or title screen → **Options** → **Sound** → **Music**

(In `sotn.ini`: `music_source = enhanced`.)

A track without a file plays the original music: the PS1 disc music, or for Saturn tracks the Saturn files in `data/SATURN/music/`.
So you can replace just one track.
If the menu shows **Original No files**, the game found no usable file name in `music`.
`SD23`, `SD28` and `SD2D` alone do not unlock the switch. Replaced files also play in Music Hall.

### PS1 tracks

Names are the Music Hall names. "—" means the place is not listed here; listen to the track in Music Hall.

| File | Track | Where it plays | Min. length |
|---|---|---|---|
| `301` | Lost Painting | Forbidden Library, Anti-Chapel, Reverse Caverns | 2:21 |
| `303` | Curse Zone | Floating Catacombs | 3:21 |
| `305` | Requiem for the Gods | Royal Chapel | 3:58 |
| `307` | Rainbow Cemetery | Catacombs | 4:57 |
| `309` | Wood Carving Partita | Long Library | 5:01 |
| `30B` | Crystal Teardrops | Underground Caverns | 5:21 |
| `30D` | Marble Gallery | Marble Gallery | 2:29 |
| `30F` | Dracula's Castle | Castle Entrance | 3:08 |
| `311` | The Tragic Prince | Clock Tower | 7:19 |
| `313` | Tower of Mist | Outer Wall | 5:06 |
| `315` | Door of Holy Spirits | Reverse Colosseum | 1:43 |
| `317` | Dance of Pales | Olrox's Quarters | 4:36 |
| `319` | Abandoned Pit | Abandoned Mine, Cave | 4:26 |
| `31B` | Heavenly Doorway | Castle Keep, Reverse Castle Keep | 4:20 |
| `31D` | Festival of Servants | Boss fights | 2:26 |
| `31F` | Dance of Illusions | — | 3:10 |
| `321` | Prologue | Prologue | 1:46 |
| `323` | Wandering Ghosts | Colosseum | 4:15 |
| `325` | The Door to the Abyss | Center Cube, Reverse Center Cube | 3:31 |
| `327` | Metamorphosis | — | plays once |
| `328` | Metamorphosis II | — | plays once |
| `329` | Metamorphosis III | — | plays once |
| `32A` | Wind sound (not in Music Hall) | Castle Entrance, start of the game | 2:01 |
| `32C` | Quiet wind sound (not in Music Hall) | Castle Entrance, start of the game | 2:01 |
| `32E` | Dance of Gold | Alchemy Laboratory | 3:25 |
| `330` | Enchanted Banquet | Succubus nightmare | 3:52 |
| `332` | Prayer | File select screen | 1:56 |
| `334` | Death Ballad | Boss fights | 4:25 |
| `336` | Blood Relations | — | 2:53 |
| `338` | Final Toccata | Reverse castle areas and boss fights | 8:30 |
| `33A` | Black Banquet | — | 4:04 |
| `33C` | I Am the Wind | End credits | plays once |
| `33D` | Silence | — | plays once |
| `33E` | Land of Benediction | Game over | plays once |
| `33F` | Nocturne | The Faerie familiar's song | plays once |
| `340` | Moonlight Nocturne | Prologue text | plays once |

### Saturn tracks

These tracks have no minimum length. The last column is the ID for `loops.txt`.

| File | Track | Where it plays | `loops.txt` ID |
|---|---|---|---|
| `SD23` | Guardian | Music Hall only | — |
| `SD24` | Master Librarian | Long Library, when Alucard arrives with the Library card | `545` |
| `SD25` | Vampire Killer remix 1 | Underground Garden | `539` |
| `SD26` | Chaconne c-moll A | Cursed Prison (takes turns with `SD27`) | `53D` |
| `SD27` | Chaconne c-moll B | Cursed Prison (takes turns with `SD26`) | `541` |
| `SD28` | Beginning remix 2 | Music Hall only | — |
| `SD29` | Beginning remix 1 | Hell Garden | `53B` |
| `SD2A` | Bloody Tears remix 1 | Richter's Castle Entrance theme | `543` |
| `SD2B` | Bloody Tears remix 2 | Skeleton Leader boss fight | `535` |
| `SD2C` | Vampire Killer remix 2 | Soul Prison; Saturn Maria's Castle Entrance theme | `53F` (prison), `537` (Maria) |
| `SD2D` | Chaconne c-moll | Music Hall only | — |

### Loop points: `loops.txt` (optional)

A text file `music/loops.txt` with one line per track:

```
ID start loop_start loop_end level
```

`start`, `loop_start` and `loop_end` are sample numbers at 44100 Hz.
`level` is the volume in 1/256 (256 = no change, FLAC and MP3 only); you can leave it out.

- PS1 tracks: the loop must be as long as the PS1 loop (within 1 second). Else the game uses the PS1 loop times.
- Saturn tracks: without a loop line the whole file repeats. An `.ogg` file can also carry a `LOOPSTART` tag.

### Helper script

`tools/music/ost_map.py` needs Python:

```sh
# names the files of the official soundtrack (KICA-7760) and writes loops.txt
python3 -I tools/music/ost_map.py copy "/path/to/soundtrack" "out/music"
# converts files already named by ID (30F, SD2C, ...) to 44100 Hz stereo FLAC; needs FFmpeg
python3 -I tools/music/ost_map.py import "/path/to/audio" "out/music"
```

With the soundtrack album, some edits are shorter than the PS1 loop. Those tracks keep the disc music.

## Saturn stage sounds and music

The Saturn stages, Saturn Maria and Music Hall use sounds and music from the Saturn disc (`T-9527G`).
Without them the game plays PS1 stand-in sounds, PS1 music in gameplay, and PS1 tracks in Music Hall.

1. Get the sound player source (once) for sequenced SFX: `git submodule update --init --recursive tools/saturn/sound-player`.
2. Add `-DENABLE_SATURN_STAGES=ON` for Saturn music (`SD*.ogg`) and horse clips, and `-DSATURN_STAGE_AUDIO=ON` for sequenced SFX.
   `build.py` enables both when the Saturn files are present.
3. Build. The step `saturn_stage_audio` runs `tools/saturn/saturn_audio.py`. It writes:

| File | What |
|---|---|
| `data/SATURN/music/SD23.ogg` – `SD2D.ogg` | 11 Ogg Vorbis tracks (`vorbis_rs` / aoTuV) for Music Hall and gameplay: Underground Garden (`SD25`), Hell Garden (`SD29`), Cursed Prison A & B (`SD26`, `SD27`), Soul Prison & Saturn Maria entrance (`SD2C`), Skeleton Leader (`SD2B`), Richter entrance (`SD2A`), Master Librarian via Library Card (`SD24`), and Music Hall tracks (`SD23`, `SD28`, `SD2D`) |
| `data/ST/STAGE15/sfx/<id>.wav` | 16 Garden sounds (`8F7.wav` ... `913.wav`) |
| `data/ST/STAGE16/sfx/<id>.wav` | 5 Prison sounds (`8FE.wav` ... `903.wav`) |
| `data/SATURN/sfx/<id>.wav` | Saturn Maria's sound effects (`SD_MARI.CRT`) and horse ride clips (`5DB.wav`, `5DC.wav`) |

The step reads `0.BIN`, `STAGE_15.PRG`, `STAGE_16.PRG`, the `SD_*.CRT` sound packages, `SD/SDD2.PCM`, and `SD/SD23.PCM`–`SD2D.PCM`
from `disks/saturn/`. A missing file or a missing sound player gives a `[saturn-audio]` line in the
build log, and the build goes on. A file that is already there is not made again.
You can also run the script by hand: `tools/saturn/saturn_audio.py --help`.

The game log shows which file played:
`[satsfx] STAGE16 901: file ST/STAGE16/sfx/901.wav ...`, or `... no file ..., PS1 stand-in ...`,
and `[music] ...: file data/SATURN/music/SD2B.ogg ...` at the boss.

## Ukrainian language

The text, fonts and drawn labels are in `tools/lang/uk/` (see `tools/lang/FORMAT.md`).
The build makes the pack from these files and the US disc.
Ten labels keep pixels of the stock pictures: the five file select titles, the name plate and the HUD plates.
These ten labels are not in git. They come from `ps1vram_uk.bin` of the Ukrainian Xbox 360 mod.
Put that file into `games/`, and the build adds them. Without it these labels stay in English.
The mod files are not public yet.

## Spanish language

The Spanish pack sources are in `tools/lang/es/`. When the European PlayStation Portable disc (`ULES-00841`) is in `games/` (or selected in Data Maker),
`build.py` and Data Maker build `lang/es/` next to the game binary (no voice manifests required).
Set **Language** to **Spanish** (`language = es` in `sotn.ini`) and restart. If `lang/es/` is missing or incomplete, the game stays in English.

## Credits

- [sotn-decomp](https://github.com/Xeeynamo/sotn-decomp): Luciano Ciccariello (Xeeynamo) and all its contributors. See [README.upstream.md](README.upstream.md) for the tools they thank.
- [psyz](https://github.com/Xeeynamo/psyz) by Xeeynamo (MIT), with SDL (libsdl.org) and cimgui.
- sotn-vita by artesanalintelligence: the PC data templates (`tools/pcdata`), the boss links and the static module scheme of psyz.
- [sotn-ultimate](https://github.com/renanbianchi/sotn-ultimate) (AGPL-3.0): the Saturn stages, Saturn character select screen, Saturn balance rules (`src/pc/saturn_balance.c`), weapon loader (`src/saturn_assets/`), and C182 retail fixes are ported from its translation of the Saturn code.
- devkitPro and its SDL fork for the Switch.
- [saturn-sound-player](https://github.com/sozud/saturn-sound-player) (MIT) with [Ymir](https://github.com/StrikerX3/Ymir) (GPL-3.0, `tools/saturn/sound-player`): the offline Saturn sequenced SFX renderer (`saturn-sfx`).
- [jsmn](https://github.com/zserge/jsmn) by Serge Zaitsev (MIT, `src/pc/jsmn.h`): the JSON parser used for `menu.json`.
- [dr_mp3](https://github.com/mackron/dr_libs) v0.7.5 and dr_flac v0.13.5 by David Reid (public domain or MIT-0, `src/pc/dr_mp3.h`, `src/pc/dr_flac.h`, dr_libs commit 7f032b9): the music file decoders.
- [stb_vorbis](https://github.com/nothings/stb) v1.25 by Sean Barrett (public domain or MIT, `src/pc/stb_vorbis.c`): the Ogg Vorbis music decoder.
- [vorbis_rs](https://github.com/ComunidadAylas/vorbis-rs) by Alejandro González with aoTuV libvorbis and libogg (BSD-3-Clause, linked into `tools/saturn/assets`): the Saturn music encoder.
- [Alegreya Sans](https://github.com/huertatipografica/Alegreya-Sans) by The Alegreya Sans Project Authors (SIL Open Font License 1.1, `tools/lang/fonts/OFL-AlegreyaSans.txt`).
- Picoripi: the Ukrainian translation tool.

Castlevania and Symphony of the Night are trademarks of Konami. This project is not affiliated with Konami.

## Licence

GNU Affero General Public License v3 (see [LICENSE](LICENSE)), like sotn-decomp.
Submodules and fonts keep their own licences.
