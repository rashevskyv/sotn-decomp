# Languages

The port has three languages: English, Ukrainian and Spanish. Set the language in the port menu or with `language` in `sotn.ini` ([INI.md](INI.md)). A change needs a restart.

## Ukrainian language

The text, fonts and drawn labels are in `tools/lang/uk/` (see `tools/lang/FORMAT.md`).
The build makes the pack from these files and the US disc.
Ten labels keep pixels of the stock pictures: the five file select titles, the name plate and the HUD plates.
These ten labels are not in git. They come from `ps1vram_uk.bin` of the Ukrainian Xbox 360 mod.
Put that file into `games/`, and the build adds them. Without it these labels stay in English.
The mod files are not public yet.
Release binaries and Data Maker output already hold these ten labels. Players do not need `ps1vram_uk.bin`.

## Spanish language

The Spanish pack sources are in `tools/lang/es/`. When the European PlayStation Portable disc (`ULES-00841`) is in `games/` (or selected in Data Maker),
`build.py` and Data Maker build `lang/es/` next to the game binary (no voice manifests required).
Set **Language** to **Spanish** (`language = es` in `sotn.ini`) and restart. If `lang/es/` is missing or incomplete, the game stays in English.

## HD pictures of a language

A build from source holds all HD packs inside the program. With a release build, Data Maker downloads the packs.
The default is `en`. For Ukrainian or Spanish pictures, choose `uk` or `es` ([DATAMAKER.md](DATAMAKER.md#hd-pictures)).
