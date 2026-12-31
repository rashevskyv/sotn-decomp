# sotn-native Data Maker (Windows and Linux)

Українською: [DATAMAKER.uk.md](DATAMAKER.uk.md). Project overview: [README.md](../README.md).

Use this program if you already downloaded `sotn.nro` (Switch), `sotn.exe` (Windows) or the Linux `sotn` program and just need the game data from your own disc.
You do not need WSL, Go, Rust, Python, FFmpeg, or devkitPro. It runs on Windows 10/11 (window or command line) and on x86_64 Linux (terminal).
A build needs the internet only to download [HD pictures](#hd-pictures) and the [HD intro movie](#hd-intro-movie). Your disc images never leave your PC.
Any host makes the data for any target: Switch, Windows or Linux. It can also upload the Switch data over FTP (section 5).

**No game data is inside this archive. You supply your own disc images**; all game files are read from them on your PC.

This page describes the Data Maker of the current source. Release 0.8.265 is older: it downloads no HD pictures and draws no map pictures.
Its game programs hold all HD packs inside, and its Data Maker needs voice manifest files.

## 1. What disc images and optional files you can use

A disc image is a backup copy of a game disc you own:

| Input | What it gives | Required? |
|---|---|---|
| PlayStation 1, USA (`SLUS-00067`) | The main game (`data/` and `sotn-xa.cue`) and the pictures of the painted castle map (`data/CASTLEMAP/`). | **Yes** |
| Sega Saturn, Japan (`T-9527G`, unmodified) | Saturn stages, stitched rooms, Saturn Maria, Saturn SFX and music (`data/SATURN/music/SD23.ogg`–`SD2D.ogg` for gameplay and Music Hall). Adds the Saturn rooms to the painted map. | Optional |
| PSP *Dracula X Chronicles* (EU/USA/KR) | Japanese (`voice/jp/`) and PSP English (`voice/psp/`) voices. The Europe disc (`ULES-00841`) also gives Spanish (`lang/es/`). | Optional |
| Xbox 360 *Castlevania: Harmony of Despair*: the folder with your game and DLC packages | Seven music arrangements (`music/hd/`) for the **Music: Alternative** setting. | Optional |

### Accepted disc image formats

Data Maker recognises a file by its contents. Any file name works.

| Format | PlayStation | Saturn | PSP |
|---|---|---|---|
| `.cue` + data track (`.bin` or `.iso`), audio tracks in any format | yes | yes | no |
| Single raw `.bin` / `.iso` (2352-byte sectors) | yes | yes | no |
| Plain `.iso` (2048-byte sectors) | **no** | yes | yes |
| `.img` with `.ccd` (CloneCD), `.mdf` with `.mds` (Alcohol), `.nrg` (Nero), `.cdi` (DiscJuggler) | yes | yes | — |
| `.chd` (version 5) | yes | yes | yes |
| `.ecm` | yes | yes | — |
| `.pbp` made by a PS1-to-PSP converter | yes | no | no |
| `.cso`, `.zso` | no | yes | yes |
| `.zip`, `.7z`, `.rar` that holds one disc in one of the formats above | yes | yes | yes |

- A PlayStation image with 2048-byte sectors has lost the XA audio and video of the disc. Data Maker refuses it and says why.
- An official PlayStation 1 download from the PSN store (encrypted `.pbp`) cannot be read.
- Audio tracks are not read, so `.wav`, `.mp3`, `.ogg` or `.flac` track files may be present or absent.
- Archives and converted formats are unpacked into the system temporary folder and deleted afterwards. Keep about 2 GB free there.
- Protected (password) archives are not supported. An archive with more than one disc is refused: unpack it and choose the disc.

Notes:
- `ps1vram_uk.bin` is **not needed** in Data Maker. Ukrainian labels are already built into `sotn.nro` and `sotn.exe`.
- **Spanish needs the European PSP disc (`ULES-00841`).** Give it in row **3** (or `--psp`) and Data Maker writes `lang/es/`. With another PSP disc, or none, everything else works as usual and the log says that Spanish needs that disc. To play in Spanish, choose the language in the game menu or set `language = es` in `sotn.ini`.
- Modified/fan-patched Saturn images (such as *Dracula X Ultimate*) are rejected so they do not corrupt the port. Only an unmodified Japanese `T-9527G` disc is accepted.
- Voice clips are looked up inside the PSP image by file path and verified with SHA-256 (not by fixed byte offset), so matching clips work from EU (`ULES-00841`), USA (`ULUS-10277`), and Korean (`ULKS-46155`) images. Any clip that is missing or differs is skipped and counted in the log.
- The voice lists are built into Data Maker (183 Japanese and 179 PSP English clips). You need no manifest files.
- Your own `manifest_voice_jp.json` or `manifest_voice_pspen.json` replaces the built-in list. Put it next to `sotn-datamaker` (or in `voice_manifests\` there), or use `--voice-manifests`.
- `sotn-datamaker --version` prints the port version that this Data Maker matches.

### HD pictures

The release game program holds only the `common` HD pack: pictures without words. The pictures with words are in one pack for each language.
Data Maker downloads the packs you choose from the project's repository on GitHub. It checks the SHA-256 of each file and writes them to `data/HD/<language>/`.

| Pack | For the game language | Download |
|---|---|---|
| `en` (default) | English | about 12 MB |
| `uk` | Ukrainian | about 13 MB |
| `es` | Spanish. It also installs `en`. | about 4 MB, plus `en` |

- The game loads the pictures of its own language only. To play in Ukrainian, choose `uk`: the default `en` is not enough.
- To add a pack later, run Data Maker again with the same discs and tick the pack (or give `--hd uk`). Installed packs stay.
- Without internet, the build still finishes. The log shows a warning, and the game shows the original pictures there. Run Data Maker again when you are online.
- To download no pictures, clear the three language boxes or use `--hd none`.
- A build from source holds all HD packs inside the program, so it needs no download.

### HD intro movie

Data Maker downloads the new intro (`LOGO_HD.mp4`, about 21 MB) from the project's repository, checks its SHA-256 and writes it to `data/`.
The game shows it instead of the pictures of the Konami logo movie. It replaces another `data/LOGO_HD.mp4` that you put there.
If the movie cannot be downloaded, the log says so in one line, the build finishes, and the game plays the original intro.
To keep the original intro, clear the **New intro** box or use `--hd-intro=false`. A movie that is already in `data/` stays: delete it.
The Linux program does not play the HD intro yet: it plays the original one. A build from source with `-DSOTN_LINUX_HD_MOVIES=ON` and the FFmpeg development packages plays it.

### Painted castle map

Data Maker draws the room pictures of the painted castle map from your discs and writes them to `data/CASTLEMAP/`.
It always does this, and it takes a few minutes. The PS1 disc is enough. The Saturn disc adds the Saturn rooms; without it those rooms are black on the map.

## 2. Where to get it and how to unpack

1. Download the game archive and Data Maker archive from the same release. [GitHub Releases](https://github.com/rashevskyv/sotn-decomp/releases).
   - For the game, choose Windows, Linux, Switch 1 or Switch 2. Extract the archive to get the executable.
   - For Data Maker on Windows, choose `sotn-datamaker-0.8.265-win64.zip`.
2. Right-click `sotn-datamaker-0.8.265-win64.zip` and choose **Extract All...**.
3. Unpack **all** files into one folder (keep `sotn-datamaker.exe`, `saturn-assets.exe`, `saturn-sfx.exe`, `ffmpeg.exe`, `sotn-assets.exe`, `es-python.exe`, `spanish.zip`, `libfribidi-0.dll`, the `licenses` folder, `LICENSE`, `COPYING.LGPLv2.1`, `COPYING.GPLv3`, and `THIRD_PARTY.txt` together in the same folder).

On Linux, download `sotn-datamaker-0.8.265-linux-x86_64.tar.gz` instead and unpack it with `tar xzf sotn-datamaker-0.8.265-linux-x86_64.tar.gz`. Keep the Linux helpers and the `es-python-lib/` folder with `sotn-datamaker`. It needs an x86_64 Linux with glibc 2.39 or newer (for example Ubuntu 24.04, Debian 13, Fedora 40 or newer). Then see section 5.

If the matching release archives are unavailable, you can build the game and Data Maker on Ubuntu 24.04. Follow the README to clone with submodules and install the build tools. Run `python3 build.py --pc-only` for the Linux game. Run `bash tools/datamaker/build_linux_tar.sh` for the Linux Data Maker archive in `out/`. [Build instructions](../README.md#quick-start).

## 3. Step by step

1. Double-click `sotn-datamaker.exe`.
   You will see a window titled **sotn-native Data Maker (v0.8.265)**.
2. In **1. PlayStation 1 USA disc**, click **Browse...** and pick your disc image or archive (for example `Castlevania - Symphony of the Night (USA).cue`).
3. *(Optional)* In **2. Sega Saturn Japan disc**, click **Browse...** and pick your unmodified Japanese Saturn disc image or archive. Leave it blank if you do not have it.
4. *(Optional)* In **3. PSP Dracula X Chronicles disc**, pick your disc image or archive. Use the European disc (`ULES-00841`) for Spanish.
5. In **HD downloads**, tick the picture languages you want. **English** and **New intro** are ticked at the start.
6. In **4. Output target**:
   - **For Nintendo Switch**: select **Switch SD card**, click **Browse...**, and pick your SD card drive (for example `E:\`) or your `switch\sotn-native` folder.
     Look at the **Will write to:** line below the box. It should show `E:\switch\sotn-native\data\`.
   - **For Windows PC**: select **Windows / Linux PC**, click **Browse...**, and pick the folder where `sotn.exe` sits.
     The **Will write to:** line should show `<your folder>\data\`.
   - *(Optional)* **5. Switch FTP address**: type the address that your Switch FTP server shows (for example `192.0.2.10:5000`). Then the folder in row 4 is not needed: Data Maker builds the Switch data in a temporary folder, uploads it to `switch/sotn-native/` on the SD card, and deletes the temporary folder. Keep the Switch awake during the upload.
7. Click **Make Game Data**.
8. Watch the progress bar and the log box:
   - First it checks the PS1 disc ID (`SLUS-00067`) and file integrity.
   - Then it extracts the 296 PS1 files and writes `sotn-xa.cue` (if missing).
   - If you added a Saturn disc, it checks all 50 Saturn file hashes, converts the 5 Saturn stages, stitches the 6 rooms, builds `HORSE.BIN` and Saturn SFX, and encodes `data/SATURN/music/SD23.ogg`–`SD2D.ogg` for gameplay and Music Hall.
   - If you added a PSP disc, it locates each `.at3` clip by path, verifies its SHA-256, and writes `voice\jp\<ID>.pcm` and `voice\psp\<ID>.pcm`.
   - If the PSP disc is the European one (`ULES-00841`), it makes the Spanish files in `lang\es\`.
   - It draws the map pictures into `data\CASTLEMAP\`.
   - It downloads the ticked HD packs into `data\HD\` and the HD intro into `data\`.
9. When the **Data Maker Complete** popup appears, click **OK**. Check the log for any optional part you selected. For Spanish, look for **Spanish done** and the `lang/es/` folder.

When writing to a local folder, Data Maker keeps your saves, settings, custom music and existing `sotn-xa.cue`. It keeps `voice/` when you skip voice generation. Include the Saturn disc again when rebuilding data to keep the Saturn-stitched rooms. See section 5 for FTP updates.

## 4. Where the files go and how to play

### Nintendo Switch

On your SD card, the folder should look like this:

```text
<SD card>\switch\sotn-native\
  sotn.nro          <-- from the release download
  sotn-xa.cue       <-- written by Data Maker
  data\             <-- written by Data Maker (with CASTLEMAP\ and HD\ inside)
  voice\            <-- optional (jp\ and psp\ voices, if generated)
  lang\es\          <-- optional (Spanish, with the European PSP disc)
```

1. Copy the NRO for your console into `<SD card>\switch\sotn-native\`. The release names the files `sotn-0.8.265-switch1.nro` and `sotn-0.8.265-switch2.nro`.
2. Safely eject the SD card and put it back into your Switch.
3. Open the **Homebrew Menu** and start **sotn-native**. On Switch 1, start the Homebrew Menu in full memory mode: hold `R` while you open any game, not from the Album. On Switch 2, use the Switch 2 NRO.

For the Switch target, Data Maker deletes any old `datamaker.ok` at the start of a run and writes a fresh `datamaker.ok` (with the installed HD packs and the number of map pictures) as the very last step (and deletes it first and uploads it last over FTP), so a failed or cancelled run leaves no marker. After building or uploading, Data Maker also checks the target folder and warns without stopping if no `.nro` is present, both Switch 1 and Switch 2 `.nro` files are present, an `.nro` is smaller than 50 MB, or (after FTP upload) the remote `.nro` size differs from a local `.nro`.

### Windows PC

In the folder with `sotn.exe`:

```text
<your game folder>\
  sotn.exe          <-- from the release download
  sotn-xa.cue       <-- written by Data Maker
  data\             <-- written by Data Maker (with CASTLEMAP\ and HD\ inside)
  voice\            <-- optional (jp\ and psp\ voices, if generated)
  lang\es\          <-- optional (Spanish, with the European PSP disc)
```

Double-click `sotn.exe` to start playing.

### Linux PC

Put the Linux `sotn` program in the folder you chose with `--target linux --out`. It sits next to
`data/`, `sotn-xa.cue` and any optional `voice/` and `lang/es/` folders. Open a terminal in that folder and run this command.

```sh
./sotn --disk sotn-xa.cue --ini sotn.ini
```

The `--disk` option loads PlayStation music and voices from the cue file. The game creates
`sotn.ini` on the first run.

### Start a new game

1. At the title screen, press Start (Enter on a PC keyboard). For Spanish, select **Options** → **Language** → **Spanish**, then close and reopen the game. If Start goes straight to file selection, set `language = es` in `sotn.ini` and restart. [Title menu art](MENU_JSON.md#the-title-screen-menu).
2. Choose **Game start** if the title menu opens. On **File select**, select an empty slot, enter a name, and press Start to accept it.
3. Confirm your character on **Player Select** if that screen appears.

## 5. Command line (Windows and Linux) and FTP upload

On Linux, run `./sotn-datamaker` with no options: it asks for each path in the terminal, step by step (PS1 disc, Saturn disc, PSP disc, HD pictures, target, then a folder or a Switch FTP address, FTP user and password). Press Enter to skip an optional item. The password is hidden while you type it.
On Windows, `sotn-datamaker.exe` with no options opens the window; with options it works on the command line.

| Option | Meaning |
|---|---|
| `--ps1 FILE` | PS1 USA disc image or archive (required) |
| `--saturn FILE`, `--psp FILE` | optional discs |
| `--hod DIR` | optional folder with *Harmony of Despair* packages. With `--out` and no `--ps1`, it only adds this music to an existing game folder. |
| `--hd LIST` | HD packs to download: a comma list of `en`, `uk`, `es`, or `none` (default `en`) |
| `--hd-intro=false` | do not download the [HD intro movie](#hd-intro-movie) (default: download it) |
| `--voice-manifests DIR` | your own voice lists (default: the built-in lists) |
| `--target switch\|windows\|linux` | data layout (default `switch`) |
| `--out DIR` | SD card root (or `switch/sotn-native`) for `switch`; the game folder for `windows`/`linux` |
| `--ftp HOST[:PORT]` | build the `switch` data in a temporary folder and upload it; port 5000 by default (the Switch FTP server). Use without `--out`. |
| `--ftp-user`, `--ftp-pass` | FTP login; anonymous by default. The password is never printed. You can also write `--ftp user:pass@HOST` (the same in the window's FTP field), or set the password in the `SOTN_FTP_PASS` environment variable. |
| `--ftp-root DIR` | FTP folder of the SD card root (default `/`) |
| `--check-only` | only check the disc images |
| `--mcp` | run as an MCP server for an AI agent (section 6) |

Examples:

```text
./sotn-datamaker --ps1 ~/discs/sotn.cue --target linux --out ~/games/sotn-native
./sotn-datamaker --ps1 ~/discs/sotn.cue --hd uk,en --target linux --out ~/games/sotn-native
./sotn-datamaker --ps1 ~/discs/sotn.cue --saturn ~/discs/sotn-saturn.cue --ftp 192.0.2.10
sotn-datamaker.exe --ps1 D:\discs\sotn.cue --target windows --out D:\games\sotn-native
sotn-datamaker.exe --ps1 D:\discs\sotn.cue --target switch --out E:\
sotn-datamaker.exe --ps1 D:\discs\sotn.cue --ftp 192.0.2.10:5000 --ftp-user me --ftp-pass secret
```

The FTP upload writes each file to a temporary name, renames it, and checks its size (with `SIZE`, or `LIST` if the server has no `SIZE`). A failed file is tried once more on a new connection; a second failure stops the upload with an error. Only the fresh data is uploaded: `sotn.ini`, saves and `sotn.nro` on the console are not touched. Copy `sotn.nro` to `switch/sotn-native/` yourself if it is not there yet.
The upload replaces `data/` files and `sotn-xa.cue` on the console. It also sends `data/HD/` and `data/CASTLEMAP/`, and it downloads the HD packs again on each run. If you used the Saturn disc before, add it again on every FTP run: without it the Saturn-stitched rooms on the console go back to the PS1 files.
Close sotn-native on the console before the upload. If the upload stops (Wi-Fi, sleep), run it again: it starts from the beginning and replaces every file.

## 6. Let an AI agent do it (MCP)

`sotn-datamaker --mcp` runs Data Maker as an MCP (Model Context Protocol) server on stdin/stdout. An AI agent that supports MCP can then do the whole job: find your disc images, check them, build the game folder, verify it and tell you how to start the game. It works on Windows and Linux.

Add it to the client configuration (Claude Desktop, Claude Code `.mcp.json`, and most other clients use this form). Use the full path of the program:

```json
{
  "mcpServers": {
    "sotn-datamaker": {
      "command": "C:\\Tools\\sotn-datamaker\\sotn-datamaker.exe",
      "args": ["--mcp"]
    }
  }
}
```

On Linux, set `"command": "/opt/sotn-datamaker/sotn-datamaker"`.

Then ask, for example:

> My discs are in D:\discs. Make me the game for Windows in D:\games\sotn-native.

| Tool | What it does |
|---|---|
| `find_discs` | lists the disc images in a folder and identifies each one |
| `check_disc` | checks disc ID, region, required or optional, and what is wrong |
| `build_game` | builds the game folder; reports progress and the log |
| `download_game` | downloads the game program of this version from GitHub and checks its SHA-256; only when you ask for it |
| `verify_game_folder` | checks that the folder is complete; reports the HD packs (`hd`) and the number of map pictures (`map_pictures`) |
| `build_to_switch_ftp` | builds the Switch data and uploads it over FTP, with the rules of section 5 |
| `start_instructions` | says how to start the game on a platform |

The server reads and writes only the paths the agent gives, plus its own temporary folders. It never fetches disc images.
`build_game` and `build_to_switch_ftp` take an `hd` argument with the same values as `--hd` (default `en`), so they download HD pictures from GitHub. The agent sees your file and folder names, and an FTP password if you give it one. Your AI service receives that conversation.

## 7. Common errors and how to fix them

1. **`missing .bin file "..." next to ....cue`**
   Your `.cue` file points to a data file that is not in the same folder or was renamed. Put the `.cue` and its track files together with their original names.
2. **`Wrong PlayStation disc: found SLES-... (or SLPM-...)`**
   You picked a European (`SLES`) or Japanese (`SLPM`) PS1 disc. Select the **USA** PS1 disc (`SLUS-00067`).
3. **`this PlayStation 1 image has 2048-byte sectors` or `not a valid ISO 9660 ...`**
   - A 2048-byte `.iso` of the PlayStation disc lacks its audio and video. Use an image with raw 2352-byte sectors.
   - Pick the `.cue` file (or Track 1), never Track 2 (audio only).
4. **`This Saturn image is modified (for example Dracula X Ultimate). Use the original Japanese disc T-9527G.`**
   Your Saturn image is a fan patch or translation. Data Maker safely skips Saturn and finishes the PS1 game data. Use an unmodified Japanese `T-9527G` disc if you want Saturn content.
5. **`missing helper saturn-assets.exe next to sotn-datamaker.exe` (or `ffmpeg is required...`)**
   You ran `sotn-datamaker.exe` directly from inside the zip, or moved it without its helper files. Unpack the entire zip (`sotn-datamaker.exe`, `saturn-assets.exe`, `saturn-sfx.exe`, `ffmpeg.exe`, `sotn-assets.exe`, `es-python.exe`, `spanish.zip`) into one folder and run `sotn-datamaker.exe` from there.
6. **`cannot replace ... Access is denied`**
   Another program holds a file of the old install. Close the game and any media player that uses this folder. Check your antivirus and Windows Controlled folder access, or choose a short folder such as `C:\sotn`. Then run Data Maker again.
