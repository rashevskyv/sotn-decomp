# sotn-native Data Maker (Windows and Linux)

Українською: [DATAMAKER.uk.md](DATAMAKER.uk.md). Project overview: [README.md](../README.md).

Use this program if you already downloaded `sotn.nro` (Switch), `sotn.exe` (Windows) or the Linux `sotn` program and just need the game data from your own disc.
You do not need WSL, Go, Rust, Python, FFmpeg, or devkitPro. Everything runs offline on Windows 10/11 (window or command line) and on x86_64 Linux (terminal).
Any host makes the data for any target: Switch, Windows or Linux. It can also upload the Switch data over FTP (section 5).

**No copyrighted game files or voice manifests are inside this zip or archive.** All game files are read from your own disc images on your PC.

## 1. What disc images and optional files you can use

A disc image is a backup copy of a game disc you own:

| Input | Format | What it gives | Required? |
|---|---|---|---|
| PlayStation 1, USA (`SLUS-00067`) | `.cue` + `.bin` (keep all tracks in the same folder) | The main game (`data/` and `sotn-xa.cue`). | **Yes** |
| Sega Saturn, Japan (`T-9527G`, unmodified) | `.cue` + `.bin` | Saturn stages, stitched rooms, Saturn Maria, Saturn SFX and music (`data/SATURN/music/SD23.ogg`–`SD2D.ogg` for gameplay and Music Hall). | Optional |
| PSP *Dracula X Chronicles* (EU/USA/KR) | `.iso` or `.cso` | Japanese (`voice/jp/`) and PSP English (`voice/psp/`) voices (requires the two voice manifest `.json` files below). The Europe disc (`ULES-00841`) also gives Spanish (`lang/es/`). | Optional |
| Voice manifests (`manifest_voice_jp.json`, `manifest_voice_pspen.json`) | `.json` files (or folder) | Maps each voice clip by disc path and SHA-256 hash so it can be extracted from your PSP image. | Optional (needed only for voices) |

Notes:
- `ps1vram_uk.bin` is **not needed** in Data Maker. Ukrainian labels are already built into `sotn.nro` and `sotn.exe`.
- **Spanish needs the European PSP disc (`ULES-00841`).** Give it in row **3** (or `--psp`) and Data Maker writes `lang/es/`; no voice manifests are needed for this. With another PSP disc, or none, everything else works as usual and the log says that Spanish needs that disc. To play in Spanish, choose the language in the game menu or set `language = es` in `sotn.ini`.
- Modified/fan-patched Saturn images (such as *Dracula X Ultimate*) are rejected so they do not corrupt the port. Only an unmodified Japanese `T-9527G` disc is accepted.
- Voice clips are looked up inside the PSP image by file path and verified with SHA-256 (not by fixed byte offset), so matching clips work from EU (`ULES-00841`), USA (`ULUS-10277`), and Korean (`ULKS-46155`) images. Any clip that is missing or differs is skipped and counted in the log.
- `manifest_voice_jp.json` (183 clips) and `manifest_voice_pspen.json` (179 clips) cannot be shipped inside the zip. Either pick them (file or folder) in row **3b** of Data Maker, or copy them next to `sotn-datamaker.exe` (or into a `voice_manifests\` folder next to `sotn-datamaker.exe`), where Data Maker finds them automatically.
- This Data Maker matches port version **0.8.246**.

## 2. Where to get it and how to unpack

1. Download the game archive and Data Maker archive from the same release. [GitHub Releases](https://github.com/rashevskyv/sotn-decomp/releases).
   - For the game, choose Windows, Linux, Switch 1 or Switch 2. Extract the archive to get the executable.
   - For Data Maker on Windows, choose `sotn-datamaker-0.8.246-win64.zip`.
2. Right-click `sotn-datamaker-0.8.246-win64.zip` and choose **Extract All...**.
3. Unpack **all** files into one folder (keep `sotn-datamaker.exe`, `saturn-assets.exe`, `saturn-sfx.exe`, `ffmpeg.exe`, `sotn-assets.exe`, `es-python.exe`, `spanish.zip`, `libfribidi-0.dll`, the `licenses` folder, `LICENSE`, `COPYING.LGPLv2.1`, `COPYING.GPLv3`, and `THIRD_PARTY.txt` together in the same folder).

On Linux, download `sotn-datamaker-0.8.246-linux-x86_64.tar.gz` instead and unpack it with `tar xzf sotn-datamaker-0.8.246-linux-x86_64.tar.gz`. Keep the Linux helpers and the `es-python-lib/` folder with `sotn-datamaker`. It needs an x86_64 Linux with glibc 2.39 or newer (for example Ubuntu 24.04, Debian 13, Fedora 40 or newer). Then see section 5.

If the matching release archives are unavailable, you can build the game and Data Maker on Ubuntu 24.04. Follow the README to clone with submodules and install the build tools. Run `python3 build.py --pc-only` for the Linux game. Run `bash tools/datamaker/build_linux_tar.sh` for the Linux Data Maker archive in `out/`. [Build instructions](../README.md#quick-start).

## 3. Step by step

1. Double-click `sotn-datamaker.exe`.
   You will see a window titled **sotn-native Data Maker (v0.8.246)**.
2. In **1. PlayStation 1 USA disc**, click **Browse...** and pick your `.cue` file (for example `Castlevania - Symphony of the Night (USA).cue`).
3. *(Optional)* In **2. Sega Saturn Japan disc**, click **Browse...** and pick your unmodified Japanese Saturn `.cue` file. Leave it blank if you do not have it.
4. *(Optional)* In **3. PSP Dracula X Chronicles disc**, pick your `.iso` or `.cso` image. Use the European disc (`ULES-00841`) for Spanish.
   - For Spanish alone, go to step 5.
   - In **3b. Voice manifests folder or .json**, click **File...** (pick `manifest_voice_jp.json` or `manifest_voice_pspen.json` — both files in that folder will be used) or **Folder...** (pick the folder holding them). If you already placed those `.json` files next to `sotn-datamaker.exe` (or in `voice_manifests\` next to it), row 3b fills in automatically. If no manifests are selected or found, `voice/jp/` and `voice/psp/` are skipped safely.
5. In **4. Output target**:
   - **For Nintendo Switch**: select **Switch SD card**, click **Browse...**, and pick your SD card drive (for example `E:\`) or your `switch\sotn-native` folder.
     Look at the **Will write to:** line below the box. It should show `E:\switch\sotn-native\data\`.
   - **For Windows PC**: select **Windows / Linux PC**, click **Browse...**, and pick the folder where `sotn.exe` sits.
     The **Will write to:** line should show `<your folder>\data\`.
   - *(Optional)* **5. Switch FTP address**: type the address that your Switch FTP server shows (for example `192.0.2.10:5000`). Then the folder in row 4 is not needed: Data Maker builds the Switch data in a temporary folder, uploads it to `switch/sotn-native/` on the SD card, and deletes the temporary folder. Keep the Switch awake during the upload.
6. Click **Make Game Data**.
7. Watch the progress bar and the log box:
   - First it checks the PS1 disc ID (`SLUS-00067`) and file integrity.
   - Then it extracts the 296 PS1 files and writes `sotn-xa.cue` (if missing).
   - If you added a Saturn disc, it checks all 50 Saturn file hashes, converts the 5 Saturn stages, stitches the 6 rooms, builds `HORSE.BIN` and Saturn SFX, and encodes `data/SATURN/music/SD23.ogg`–`SD2D.ogg` for gameplay and Music Hall.
   - If you added a PSP disc and voice manifests, it locates each `.at3` clip by path, verifies its SHA-256, and writes `voice\jp\<ID>.pcm` and `voice\psp\<ID>.pcm`.
   - If the PSP disc is the European one (`ULES-00841`), it makes the Spanish files in `lang\es\`.
8. When the **Data Maker Complete** popup appears, click **OK**. Check the log for any optional part you selected. For Spanish, look for **Spanish done** and the `lang/es/` folder.

When writing to a local folder, Data Maker keeps your saves, settings, custom music and existing `sotn-xa.cue`. It keeps `voice/` when you skip voice generation. Include the Saturn disc again when rebuilding data to keep the Saturn-stitched rooms. See section 5 for FTP updates.

## 4. Where the files go and how to play

### Nintendo Switch

On your SD card, the folder should look like this:

```text
<SD card>\switch\sotn-native\
  sotn.nro          <-- from the release download
  sotn-xa.cue       <-- written by Data Maker
  data\             <-- written by Data Maker
  voice\            <-- optional (jp\ and psp\ voices, if generated)
  lang\es\          <-- optional (Spanish, with the European PSP disc)
```

1. Copy the NRO for your console into `<SD card>\switch\sotn-native\`. The release names the files `sotn-0.8.246-switch1.nro` and `sotn-0.8.246-switch2.nro`.
2. Safely eject the SD card and put it back into your Switch.
3. Open the **Homebrew Menu** (Album, or hold `R` while launching a game for full RAM mode) and start **sotn-native**.

### Windows PC

In the folder with `sotn.exe`:

```text
<your game folder>\
  sotn.exe          <-- from the release download
  sotn-xa.cue       <-- written by Data Maker
  data\             <-- written by Data Maker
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

On Linux, run `./sotn-datamaker` with no options: it asks for each path in the terminal, step by step (PS1 disc, Saturn disc, PSP disc, target, then a folder or a Switch FTP address, FTP user and password). Press Enter to skip an optional item. The password is hidden while you type it.
On Windows, `sotn-datamaker.exe` with no options opens the window; with options it works on the command line.

| Option | Meaning |
|---|---|
| `--ps1 FILE` | PS1 USA `.cue` or `.bin` (required) |
| `--saturn FILE`, `--psp FILE`, `--voice-manifests DIR` | optional discs and voice manifests |
| `--target switch\|windows\|linux` | data layout (default `switch`) |
| `--out DIR` | SD card root (or `switch/sotn-native`) for `switch`; the game folder for `windows`/`linux` |
| `--ftp HOST[:PORT]` | build the `switch` data in a temporary folder and upload it; port 5000 by default (the Switch FTP server). Use without `--out`. |
| `--ftp-user`, `--ftp-pass` | FTP login; anonymous by default. The password is never printed. You can also write `--ftp user:pass@HOST` (the same in the window's FTP field), or set the password in the `SOTN_FTP_PASS` environment variable. |
| `--ftp-root DIR` | FTP folder of the SD card root (default `/`) |
| `--check-only` | only check the disc images |

Examples:

```text
./sotn-datamaker --ps1 ~/discs/sotn.cue --target linux --out ~/games/sotn-native
./sotn-datamaker --ps1 ~/discs/sotn.cue --saturn ~/discs/sotn-saturn.cue --ftp 192.0.2.10
sotn-datamaker.exe --ps1 D:\discs\sotn.cue --target windows --out D:\games\sotn-native
sotn-datamaker.exe --ps1 D:\discs\sotn.cue --target switch --out E:\
sotn-datamaker.exe --ps1 D:\discs\sotn.cue --ftp 192.0.2.10:5000 --ftp-user me --ftp-pass secret
```

The FTP upload writes each file to a temporary name, renames it, and checks its size (with `SIZE`, or `LIST` if the server has no `SIZE`). A failed file is tried once more on a new connection; a second failure stops the upload with an error. Only the fresh data is uploaded: `sotn.ini`, saves and `sotn.nro` on the console are not touched. Copy `sotn.nro` to `switch/sotn-native/` yourself if it is not there yet.
The upload replaces `data/` files and `sotn-xa.cue` on the console. If you used the Saturn disc before, add it again on every FTP run: without it the Saturn-stitched rooms on the console go back to the PS1 files.
Close sotn-native on the console before the upload. If the upload stops (Wi-Fi, sleep), run it again: it starts from the beginning and replaces every file.

## 6. Five common errors and how to fix them

1. **`missing .bin file "..." next to ....cue`**
   Your `.cue` file points to a `.bin` file that is not in the same folder or was renamed. Put the `.cue` and all `.bin` track files together in one folder with their original names.
2. **`Wrong PlayStation disc: found SLES-... (or SLPM-...)`**
   You picked a European (`SLES`) or Japanese (`SLPM`) PS1 disc. Select the **USA** PS1 disc (`SLUS-00067`).
3. **`not a valid ISO 9660 ... (Track 2 audio)` or `compressed or unsupported disc format (.chd / .zip / .7z)`**
   - If your file ends in `.zip`, `.7z`, or `.rar`, unpack it first.
   - If your file ends in `.chd`, convert it to `.cue`/`.bin` with `chdman extractcd -i game.chd -o game.cue`.
   - Always pick the `.cue` file (or `(Track 1).bin`), never `(Track 2).bin` (which is audio only).
4. **`This Saturn image is modified (for example Dracula X Ultimate). Use the original Japanese disc T-9527G.`**
   Your Saturn image is a fan patch or translation. Data Maker safely skips Saturn and finishes the PS1 game data. Use an unmodified Japanese `T-9527G` disc if you want Saturn content.
5. **`missing helper saturn-assets.exe next to sotn-datamaker.exe` (or `ffmpeg is required...`)**
   You ran `sotn-datamaker.exe` directly from inside the zip, or moved it without its helper files. Unpack the entire zip (`sotn-datamaker.exe`, `saturn-assets.exe`, `saturn-sfx.exe`, `ffmpeg.exe`, `sotn-assets.exe`, `es-python.exe`, `spanish.zip`) into one folder and run `sotn-datamaker.exe` from there.
