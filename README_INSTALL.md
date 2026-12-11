# Install guide

Українською: [README_INSTALL.uk.md](README_INSTALL.uk.md). Project overview: [README.md](README.md).

**This repository holds no game data.** You need your own disc of Castlevania: Symphony of the Night
(PlayStation, USA, SLUS-00067). The build reads your disc image and makes the game files on your machine.
Do not ask for disc images or game data. Do not share them.

## 1. What you need

| Item | Detail |
|---|---|
| Required disc | PlayStation USA, SLUS-00067. Keep the `.cue` and all `.bin` tracks from your disc dump together. |
| Optional PSP disc | The Dracula X Chronicles, Europe, ULES-00841 (`.iso` or `.cso`). Adds playable Maria, PSP familiar names, and (via `build.py`) the Spanish language pack (`lang/es/`). |
| Optional Saturn disc | Akumajou Dracula X, Japan, T-9527G (`.bin` and `.cue`). Adds Saturn stages, Saturn Maria, Saturn sound/music (`data/SATURN/music/SD*.ogg`), character select and Music Hall art. |
| Optional title menu art | Local `disks/titlemenu/` folder (`SOTN_TITLEMENU_ART`). Adds the Saturn-style title menu and HD Music Hall art (see [docs/MENU_JSON.md](docs/MENU_JSON.md)). |
| Build host | Ubuntu 24.04, including WSL 2 on Windows. The first build downloads tools and dependencies. |
| Windows target | 64-bit Windows 10 or 11 and a video driver with OpenGL 3.3. |
| Switch target | A console with Atmosphère and hbmenu, and an SD card. |

If you have a CHD from your disc, extract it first. Install `mame-tools`, then run
`chdman extractcd -i game.chd -o game.cue`. Use the resulting cue and BIN files.
Unpack ZIP, 7z and RAR archives before you copy the files.

## 2. Get the source and add your discs

On Windows, run this once in an administrator PowerShell. Restart Windows, then open Ubuntu 24.04 and create your Linux user.

```powershell
wsl --install -d Ubuntu-24.04
```

Run the following commands in Ubuntu. Keep the clone in your Linux home directory for faster WSL builds.

```sh
sudo apt update
sudo apt install git python3
git clone -c core.autocrlf=false --recurse-submodules -b switch https://github.com/rashevskyv/sotn-decomp.git ~/sotn-native
cd ~/sotn-native
```

Copy your PS1 cue and **all** the BIN tracks it names into `games/`. Keep their original filenames.
In WSL, the Windows C: drive is at `/mnt/c/`. For example, if the PS1 backup is in `C:\Games\Disc backup`:

```sh
cp "/mnt/c/Games/Disc backup/"*.cue "/mnt/c/Games/Disc backup/"*.bin games/
```

You can also copy the optional PSP and Saturn images into `games/`.
The build identifies the discs by their content. Start with a fresh clone if you later remove an optional disc.
The build can reuse extracted files in `disks/`.
If a build step fails, open `out/build.log` and read the first error.

Choose the Windows or Switch steps below. For a Linux or WSL build, run
`python3 build.py --pc-only --install-deps` and start `out/pc/run.sh`.
On Windows, `out\pc\run.bat` starts that build in WSL.

## 3. Windows

### 3a. Build `sotn.exe`

Work from the clone root in Ubuntu. First prepare the assets using the build script.
Skip the first command if you already built the Switch version in this clone.

```sh
python3 build.py --pc-only --install-deps
sudo apt install mingw-w64
```

The first command extracts the PS1 data and generates the assets. It also builds the Linux version in `out/pc/`.
The next commands use that preparation to build a native Windows program.

```sh
export PATH="$HOME/.cargo/bin:/usr/lib/go-1.24/bin:$PATH"
saturn=OFF
# Set saturn=ON if you added the Saturn disc in step 2.
cmake -S . -B build/win -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE=tools/psyz/psyz/cmake/windows-x86_64.cmake -DCMAKE_BUILD_TYPE=Release \
      -DENABLE_ASAN=OFF -DPSYZ_RENDERER=sdl3_gl -DPSYZ_STATIC_MODULES=ON -DSOTN_PC_DATA_DIR=data \
      -DENABLE_SATURN_STAGES="$saturn" -DSATURN_STAGE_AUDIO="$saturn"
cmake --build build/win
```

- A complete PSP extraction enables Maria at configuration time. If you build without the PSP disc, add `-DUSE_SATURN_MARIA=OFF`.
- To use your own Windows icon, add `-DSOTN_ICON=/path/to/icon.ico` to the CMake command.
- To use your own character portraits, see [Build for PC](README.md#4-build-for-pc-linux) for `SOTN_CHARSEL_ART`, and [docs/MENU_JSON.md](docs/MENU_JSON.md) for `SOTN_TITLEMENU_ART`.
- The build creates `build/win/sotn.exe` and `build/win/data/`.

### 3b. Make the Windows folder

Prepare the install folder in Linux first. Windows needs the XA filename without a trailing dot.

```sh
stage=build/win/install
mkdir -p "$stage/data"
cp build/win/sotn.exe "$stage/"
cp -r build/win/data/. "$stage/data/"
if [ -d build/win/saturn_stitches/disks/us/ST ]; then
    cp -r build/win/saturn_stitches/disks/us/ST/. "$stage/data/ST/"
fi
if [ -f "$stage/data/SD/XA_STR1." ]; then
    mv "$stage/data/SD/XA_STR1." "$stage/data/SD/XA_STR1"
fi
```

In WSL, copy the staged files to Windows.

```sh
mkdir -p /mnt/c/Games/sotn-native
cp -r "$stage/." /mnt/c/Games/sotn-native/
```

On a Linux host, copy the contents of `build/win/install/` to the Windows computer.

Start `C:\Games\sotn-native\sotn.exe`. The game creates `sotn.ini` with default settings on first start.

```text
C:\Games\sotn-native\
|-- sotn.exe
|-- data\
|   |-- BIN\F_TITLE0.BIN
|   `-- SD\XA_STR1
|-- sotn.ini         created by the game
|-- sotn-xa.cue      created when the XA file exists and the cue is absent
|-- lang\es\         optional Spanish pack (copy from out\pc\lang\es\ if built)
|-- menu.json        optional custom port menu layout
|-- music\           optional (step 5)
|-- voice\           optional (step 5)
|-- bu00\  bu10\      saves created by the game
`-- sotn.log, sotn.prev.log, sotn.out.log
```

Copy the entire `data/` folder. The game uses `data/BIN/F_TITLE0.BIN` to check it at startup.
Keep `data/SD/XA_STR1` for music from the disc. The HD packs are embedded in the program.

## 4. Nintendo Switch

From the clone root in Ubuntu, build the Switch version.

```sh
python3 build.py --switch-only --install-deps
```

The script installs missing tools with `sudo`. It uses devkitPro with `switch-dev`, `switch-mesa`
and `switch-libdrm_nouveau`. It downloads and patches the devkitPro SDL3 fork for the build.
It also adds Saturn rooms and sound when the Saturn disc is available.
See [Build for Nintendo Switch](README.md#5-build-for-nintendo-switch) for the manual CMake commands
and the optional `SOTN_NRO_ICON` setting.

Copy the **contents** of `out/sd/` to the root of the SD card.
In Windows Explorer, open `\\wsl.localhost\Ubuntu-24.04\home\<you>\sotn-native\out\sd\`. Copy its `switch` folder to the SD card.
Keep the filename `sotn.nro`.

```text
/switch/sotn-native/
|-- sotn.nro
|-- data/            the full folder built from your discs
|-- sotn-xa.cue      the game rewrites it when the XA file exists
|-- sotn.ini         created by the game
|-- lang/es/         optional Spanish pack (copied by build.py from ULES-00841)
|-- menu.json        optional custom port menu layout
|-- music/           optional (step 5)
|-- voice/           optional (step 5)
|-- bu00/  bu10/     saves created by the game
`-- sotn.log, sotn.prev.log, sotn.out.log
```

Keep the install folder writable. The game can use `data/SD/XA_STR1` or `data/SD/XA_STR1.`.
The NRO contains the HD packs. Copy the output from your build to keep its Saturn room files, if enabled.
The SD folder is about 684 MB with the PSP and Saturn files, before optional music and voice.

1. Put the SD card in the console and start Atmosphère.
2. Open hbmenu through a game title for full memory, then start **Castlevania: SOTN**.
3. Choose **Exit game** in the port menu and confirm to return to hbmenu.

Use the settings file created for this install. If the game returns to hbmenu at once, open
`/switch/sotn-native/sotn.log` and find the line `[boot] data dir`.

## 5. Optional: music and voice

**Music (`music/`).** Enhanced music uses your own files. Missing tracks use the XA music from your disc (or `data/SATURN/music/SD*.ogg` for Saturn tracks).
The folder holds `<track id>.flac`, `.wav`, `.ogg` (stereo), or `.mp3` (44100 Hz) and an optional `loops.txt`.
Track IDs can be PS1 hex IDs (`30F`) or Saturn IDs (`SD23`–`SD2D`, used in gameplay and Music Hall).
Use the numbered files from your copy of the official soundtrack (KICA-7760) to build `out/music/` (`copy`), or convert ID-named files to 44100 Hz stereo `.flac` (`import`):

```sh
python3 -I tools/music/ost_map.py copy "/path/to/your/soundtrack" "out/music"
python3 -I tools/music/ost_map.py import "/path/to/id-named/audio" "out/music"
```

Copy `out/music/` next to `sotn.exe` (or into `/switch/sotn-native/`), then pick **Language and sound → Music → Enhanced** (`music_source = enhanced` in `sotn.ini`).
No audio is in the repository.

**Voice (`voice/jp/`, `voice/psp/`).** These are clips `<ID>.pcm` (raw signed 16-bit, mono, 37800 Hz) for the voice sets
Japanese and PSP English. `build.py` makes them from your PSP image with `tools/voicepack/extract_voice.py`, but it needs
the files `manifest_voice_jp.json` and `manifest_voice_pspen.json` in `games/`. They are not in the repository.
For voice extraction, use an uncompressed PSP ISO and install `ffmpeg`. Without a clip, the game plays the PS1 English voice.
For Windows, copy the generated `voice/` folder next to `sotn.exe`. Look in `out/pc/` or `out/sd/switch/sotn-native/`.
The Switch build includes that folder when the clips are available.

## 6. HD texture packs, title menu art, and language

The HD pictures are part of this repository: `tools/lang/textures/{uk,en,common}` (PNG and packed `.hdt`).
The build embeds them in the PC program and in the Switch NRO.

- `uk/` pictures show with the Ukrainian language, `en/` with English and Spanish. `common/` pictures show with all languages.
- Switch to the original pictures with `hd_textures = 0` in `sotn.ini` or **Display → HD textures** in the port menu. Restart the game.
- For the source of the packs, see [docs/ASSET_SOURCES.md](docs/ASSET_SOURCES.md).
- For the Saturn-style title menu and HD Music Hall art, place the local art files in `disks/titlemenu/` before building (see [docs/MENU_JSON.md](docs/MENU_JSON.md)). Without the five title menu files, the build succeeds with the title menu disabled; Music Hall falls back to Saturn disc art (`TITLE.PRG`, `TITLE.CHR`, `TITLE.MAP`) or plain shapes.

Language: port menu (L3 + R3) > **Language and sound → Language** (or **Options → Language** on the title menu), or `language = uk`, `es`, or `en` in `sotn.ini`. A change needs a restart.
For Spanish (`es`), copy the generated `lang/es/` folder next to `sotn.exe` (or into `/switch/sotn-native/lang/es/`); `build.py` builds it automatically when `ULES-00841` is in `games/`. Without `lang/es/`, the game stays in English.
Ten Ukrainian labels (file select, name plate, HUD) need the file `ps1vram_uk.bin` of the Ukrainian Xbox 360 mod in `games/`
at build time. For Windows CMake, set `-DSOTN_LANG_MEDIA=/path/to/folder` to the folder that contains this file.
Without the file, these labels stay English.

## 7. `sotn.ini`

- The game makes `sotn.ini` next to the program at the first start, with the default settings. You do not create it.
- The port menu writes it at once when you change a setting. You can edit it in a text editor when the game is closed.
- A missing key keeps its default. A line that starts with `;` is a comment.
- The full list of keys is in [README.md](README.md) (section Settings).

## 8. Controls

| PS button | Keyboard | Xbox pad | Switch pad |
|---|---|---|---|
| Cross / Circle | `X` / `D` | A / B | B / A |
| Square / Triangle | `Z` / `S` | X / Y | Y / X |
| L1 / R1 | `Q` / `R` | LB / RB | L / R |
| L2 / R2 | `W` / `E` | LT / RT | ZL / ZR |
| Start / Select | `Return` / `Backspace` | Menu / View | + / - |
| L3 / R3 | `1` / `2` | stick clicks | stick clicks |
| D-pad | Arrow keys | D-pad | D-pad |

- **Start** on the title screen opens the title menu (**Game start**, **Sound test** / Music Hall, **Options**), unless `title_menu = 0` in `sotn.ini` or the title menu art was omitted at build time.
- **Start** during play as **Richter**, **PSP Maria**, or **Saturn Maria** opens their move list.
- **L3 + R3 (keyboard `1` + `2`) opens the port menu**: display, language and sound, controls, improvements, cheats, developer tools, teleport map.
- L1 (L, `Q`) uses the Pocket item. The left stick works as the D-pad. The right stick moves the view.
- `F11` or `F4`: window or fullscreen. `Esc` leaves fullscreen. In a window `Esc` quits the game.
- Keys and pad buttons can be changed in the port menu: **Controls → Edit controls** (or **Options → Controls → Edit controls**).

## 9. Troubleshooting

First open `sotn.log` next to `sotn.exe` (on the Switch: `/switch/sotn-native/sotn.log`). `sotn.prev.log` is the run before.
The first line shows the version. Send both files with a bug report. Do not send game data.

| Problem | What to do |
|---|---|
| Message "Game data not found: data/BIN/F_TITLE0.BIN" | The `data` folder is missing or in the wrong place. It must be next to the program, with `BIN\F_TITLE0.BIN` inside. Repeat step 3b or copy the Switch output again (step 4). |
| `build.py` says "no PlayStation disc" | Put the `.bin` and `.cue` of SLUS-00067 into `games/`. Read the lines the script prints for each file. |
| `build.py` says "Missing tools" | Add `--install-deps` to the build command, or run the commands it prints. |
| `build.py` says "Windows line ends" | Clone again with `-c core.autocrlf=false`. |
| Build is very slow | The clone is on a Windows drive. Clone inside WSL (`~/`). |
| No disc music on Windows | `data\SD\XA_STR1` is missing. Repeat the staging step in WSL. If an old `sotn-xa.cue` still points to the dotted name, remove that cue so Windows can create a new one. |
| The window does not open | Update the video driver (OpenGL 3.3). Read `sotn.log`. |
| No HD pictures | Set `hd_textures = 1` and restart the game. Look for `[hd]` lines in `sotn.log`. |
| Game closes at `Esc` | `Esc` quits the game in a window. Use `F11` for fullscreen. |
| Language did not change | It needs a restart. If **Spanish** stays English, check that `lang/es/` is next to the program. |
| Switch: back to hbmenu at once | Data is missing in `/switch/sotn-native/data/`. See `sotn.log`, line `[boot] data dir`. |

Known state: Saturn stages and playable Maria (PSP and Saturn) are experimental.
