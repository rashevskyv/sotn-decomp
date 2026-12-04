# sotn-native Data Maker (Windows)

Українською: [DATAMAKER.uk.md](DATAMAKER.uk.md). Project overview: [README.md](../README.md).

Use this program if you already downloaded `sotn.nro` (Switch) or `sotn.exe` (Windows) from a release and just need the game data from your own disc.
You do not need WSL, Go, Rust, Python, or devkitPro. Everything runs offline on Windows 10 or Windows 11.

**No copyrighted game files are inside this zip.** All game files are read from your own disc images on your PC.

## 1. What a disc image is

A disc image is a backup copy of a game disc you own:

| Disc | Format | What it gives | Required? |
|---|---|---|---|
| PlayStation 1, USA (`SLUS-00067`) | `.cue` + `.bin` (keep all tracks in the same folder) | The main game (`data/` and `sotn-xa.cue`). | **Yes** |
| Sega Saturn, Japan (`T-9527G`, unmodified) | `.cue` + `.bin` | Saturn stages, stitched rooms, Saturn Maria, Saturn SFX/music. | Optional |
| PSP, Europe (`ULES-00841`) | `.iso` or `.cso` | Checked for region; JP/PSP voice sets are not enabled yet in this version. | Optional |

Notes:
- `ps1vram_uk.bin` is **not needed** in Data Maker. Ukrainian labels are already built into `sotn.nro` and `sotn.exe`.
- Modified/fan-patched Saturn images (such as *Dracula X Ultimate*) are rejected so they do not corrupt the port. Only an unmodified Japanese `T-9527G` disc is accepted.
- This Data Maker matches port version **0.8.222**.

## 2. Where to get it and how to unpack

1. Download two files from the GitHub release page:
   - The port release (`sotn.nro` for Switch, or `sotn.exe` for Windows).
   - `sotn-datamaker-0.8.222-win64.zip`.
2. Right-click `sotn-datamaker-0.8.222-win64.zip` and choose **Extract All...**.
3. Unpack **all** files into one folder (keep `sotn-datamaker.exe`, `saturn-assets.exe`, and `saturn-sfx.exe` together in the same folder).

## 3. Step by step

1. Double-click `sotn-datamaker.exe`.
   You will see a window titled **sotn-native Data Maker (v0.8.222)** with four numbered rows, a **Make Game Data** button, a progress bar, and a log box.
2. In **1. PlayStation 1 USA disc**, click **Browse...** and pick your `.cue` file (for example `Castlevania - Symphony of the Night (USA).cue`).
3. *(Optional)* In **2. Sega Saturn Japan disc**, click **Browse...** and pick your unmodified Japanese Saturn `.cue` file. Leave it blank if you do not have it.
4. *(Optional)* Leave **3. PSP Europe disc** blank unless you want to check your `ULES-00841` image.
5. In **4. Output target**:
   - **For Nintendo Switch**: select **Switch SD card**, click **Browse...**, and pick your SD card drive (for example `E:\`) or your `switch\sotn-native` folder.
     Look at the **Will write to:** line below the box. It should show `E:\switch\sotn-native\data\`.
   - **For Windows PC**: select **Windows PC**, click **Browse...**, and pick the folder where `sotn.exe` sits.
     The **Will write to:** line should show `<your folder>\data\`.
6. Click **Make Game Data**.
7. Watch the progress bar and the log box:
   - First it checks the disc ID (`SLUS-00067`) and file integrity.
   - Then it extracts the 296 PS1 files and writes `sotn-xa.cue` (if missing).
   - If you added a Saturn disc, it checks all 42 Saturn file hashes, converts the Saturn stages, stitches the 6 rooms, and builds `HORSE.BIN` + Saturn audio.
8. When the **Data Maker Complete** popup appears, click **OK**.

Your existing `sotn.ini`, saves (`bu00/`, `bu10/`), custom `music/`, `voice/`, and existing `sotn-xa.cue` are never deleted or overwritten.

## 4. Where the files go and how to play

### Nintendo Switch

On your SD card, the folder should look like this:

```text
<SD card>\switch\sotn-native\
  sotn.nro          <-- from the release download
  sotn-xa.cue       <-- written by Data Maker
  data\             <-- written by Data Maker
```

1. Copy `sotn.nro` into `<SD card>\switch\sotn-native\` if it is not there yet.
2. Safely eject the SD card and put it back into your Switch.
3. Open the **Homebrew Menu** (Album, or hold `R` while launching a game for full RAM mode) and start **sotn-native**.

### Windows PC

In the folder with `sotn.exe`:

```text
<your game folder>\
  sotn.exe          <-- from the release download
  sotn-xa.cue       <-- written by Data Maker
  data\             <-- written by Data Maker
```

Double-click `sotn.exe` to start playing.

## 5. Five common errors and how to fix them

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
5. **`missing helper saturn-assets.exe next to sotn-datamaker.exe`**
   You ran `sotn-datamaker.exe` directly from inside the zip, or moved it without its helper files. Unpack the entire zip into one folder and run `sotn-datamaker.exe` from there.
