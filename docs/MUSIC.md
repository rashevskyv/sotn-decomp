# Replacement music

You can replace any music track with your own audio file. No audio is in this repository.
The settings page: [SETTINGS.md](SETTINGS.md). The Saturn music the game makes from your Saturn disc: [AUDIO_VOICES.md](AUDIO_VOICES.md).

Known limit (release 0.8.345): replaced music is not yet confirmed on consoles. A Switch may still play the original track.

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

**Alternative** (`music_source = alternative`) plays the *Harmony of Despair* arrangements from `music/hd/` ([made by Data Maker](DATAMAKER.md)): `301`, `30F`, `311`, `31D`, `31F`, `334` and `SD25`. Other tracks play as **Enhanced**.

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
| `SD24` | Master Librarian | Long Library, Alucard at the librarian (on foot or by Library Card). Without the file: the PS1 tune | `545` |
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
# files with any names: finds the track of each file in XA_STR1 and its loop; writes music_map.json,
# loops.txt and match_report.md (--defade restores the level of a faded loop end)
python3 -I tools/music/ost_map.py match "/path/to/audio" "disks/us/SD/XA_STR1" "out/music"
# converts files already named by ID (30F, SD2C, ...) to 44100 Hz stereo FLAC; needs FFmpeg
python3 -I tools/music/ost_map.py import "/path/to/audio" "out/music"
```

With the soundtrack album, some edits are shorter than the PS1 loop. Those tracks keep the disc music.
