# Voice sets and Saturn sounds

## Voice sets

`tools/voicepack/extract_voice.py` makes `voice/jp/` and `voice/psp/` from the PSP image.
It needs two manifest files that map each sound to a clip in the image.
The manifests are not in this repository yet, so the voice sets cannot be made from it alone.
Without them the game uses the PS1 voices.
The plan for manifests in git (no audio, no text): [ASSET_SOURCES.md](ASSET_SOURCES.md).
Data Maker also extracts the clips when you pick the two manifests in its row 3b ([DATAMAKER.md](DATAMAKER.md)). The release archives do not hold them.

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
