# Asset sources

This file says where each piece of game data comes from.
Rule: git holds only our own work. Nothing proprietary is in git.
Stock data is made on your machine from your own discs.
"Stock" means: from the original game discs, not our work.
"Local" means: made by the build, never committed, never in a release file.
"PLANNED" marks a part that is designed but not built yet.
"UNKNOWN" marks a fact that is not checked.
Tests and release checks: [TESTING.md](TESTING.md). Fonts: [FONTS.md](FONTS.md).

## Flow

```mermaid
flowchart LR
    PS1[PS1 US image SLUS-00067] --> B[build.py]
    PSP[PSP image ULES-00841 or any region] --> B
    SAT[Saturn JP image T-9527G] --> B
    OST[Soundtrack KICA-7760 or ID audio] --> M[ost_map.py]
    GIT[git: translations, fonts, labels, HD textures] --> B
    LOC[tools/lang/uk/local, disks/titlemenu] --> B
    MAN[Voice manifests in games/] --> B
    B --> EXE[sotn / sotn.exe / sotn.nro with uk pack and HD textures]
    B --> DATA[data/ and SATURN/]
    B --> VOICE[voice/jp, voice/psp]
    B --> ES[lang/es/]
    M --> MUSIC[music/]
```

`build.py` makes the program (Linux and Switch), `data/` (including Saturn stages, `SATURN/music/SD*.ogg`, and `SATURN/sfx/`), `lang/es/` (when `ULES-00841` is in `games/`), and `voice/` (when a PSP image and both voice manifests are in `games/`).
The Windows `sotn.exe` is a manual MinGW build (see `README.md`), and `sotn-datamaker` builds `data/` (with `data/CASTLEMAP/`), `voice/`, `lang/es/` and `lang/en/` from your discs without a build environment. It also downloads the HD packs to `data/HD/`.
Custom music files in `music/` are prepared separately with `tools/music/ost_map.py` (`copy` or `import`).

## Inputs you supply

| Input | Id | Put it in | Required |
|---|---|---|---|
| PlayStation, USA | SLUS-00067 | `games/` | Yes |
| PSP, The Dracula X Chronicles | ULES-00841 (Maria, Spanish pack); any PSP image such as ULES-00841, ULUS-10277, ULKS-46155 (voices, PSP/Japanese cutscene text) | `games/` | No |
| Sega Saturn, Japan | T-9527G | `games/` | No |
| Official soundtrack, 34 MP3 files "NN Title.mp3" | KICA-7760 | `ost_map.py copy` | No |
| Voice manifests (`manifest_voice_jp.json`, `manifest_voice_pspen.json`) | none | `games/` (for `build.py`). Data Maker has its own lists built in | No |
| `ps1vram_uk.bin` of the Ukrainian Xbox 360 mod | none | `games/` | No |
| Owner's hi-res pictures | none | `tools/lang/uk/local/` | No |
| Title menu and Music Hall art (`SOTN_TITLEMENU_ART`) | none | `disks/titlemenu/` | No |

`build.py` uses `ULES-00841` for Maria and `lang/es/`, and accepts any PSP image in `games/` for `disks/text/disc_text.json` and voice extraction (when manifests are present).

## Text

| Item | Source | How it is made | Installed as | In git | Licence |
|---|---|---|---|---|---|
| Stock PS1 English text | PS1 US image | `make extract` to `assets/`; compiled into the game | inside the program | No | Stock, local |
| Ukrainian text, PS1 and JP voice | Our translation from Japanese | `tools/lang/uk/ua.json` -> `sotn_lang.py pack` -> `script.bin`, `text.bin` | inside the program (`lang_pack_uk.c`) | Yes | AGPL-3.0 (ours) |
| Ukrainian text, PSP voice | Our translation of the PSP boxes | `tools/lang/uk/ua_psp.json` -> `script_psp.bin` | inside the program | Yes | AGPL-3.0 (ours) |
| Ukrainian dialogue for JP voice and PS1 US voice | Our translation | `tools/lang/uk/ua_jp.json` -> `script_jp.bin`; `tools/lang/uk/ua_ps1.json` -> `script.bin` | inside the program | Yes | AGPL-3.0 (ours) |
| English from Japanese (158 boxes) | Our translation | `tools/lang/en/en_jp.json` -> `script_jp_en.bin` | inside the program | Yes | AGPL-3.0 (ours) |
| PSP English text | PSP image, `PSP_GAME/USRDIR/res/ps/PSPBIN/<zone>.bin` | `tools/lang/disc_text.py` -> `disks/text/disc_text.json` -> `script_psp_en.bin` | `lang/en/` (Data Maker, any PSP image); also inside a build from source | No | Stock, local |
| Japanese dialogue text | PSP image, `res/ps/hdbin/<zone>.bin` | `tools/lang/disc_text.py` -> `disks/text/disc_text.json` | build input | No | Stock, local |
| Spanish text, menus and dialogue | PSP EU image (`ULES-00841`) + our manual PS1 dialogue and fixes | `es_extract.py`, `es_build.py`, `SOTN_LANG=es sotn_lang.py pack` | `lang/es/` next to the game | Fixes/scripts: yes (`tools/lang/es/`). Extracted PSP text: no | AGPL-3.0 (ours) + Stock, local |
| Menu, item, enemy and port words (uk) | Our translation | `ua.json`, `ua_menu.json`, `ua_port.json`, `ua_zones.json`, `ua_code.json` | inside the program | Yes | AGPL-3.0 (ours) |
| Prologue scroll text (uk) | Our translation | `tools/lang/uk/prologue.txt` -> `prologue_text.py` | inside the program | Yes | AGPL-3.0 (ours) |
| Places of each line in the US data | Hashes only, no text | `tools/lang/uk/places.json` | build input | Yes | AGPL-3.0 (ours) |

Facts: the Japanese PS1 text and the Japanese PSP text are equal in 157 of 158 boxes
(step 105). The PSP sound id plus 2 is the PS1 US sound id (PSP text report).
Five boxes have a different sound order in Japanese (step 105, plan item 4): open.
13 boss boxes (bo6, bo2) are still stock English: open.

## Which text shows with which voice

| language | voice | Script file | Text source | State |
|---|---|---|---|---|
| en | ps1 | none | stock PS1 text | Works |
| en | jp | `script_jp_en.bin` | `en_jp.json` | Works |
| en | psp | `script_psp_en.bin` (`lang/en/` or built in) | PSP image (`disc_text.json`) | Works |
| uk | ps1 | `script.bin` | `ua.json` + `ua_ps1.json` | Works |
| uk | jp | `script_jp.bin` | `ua.json` + `ua_jp.json` | Works |
| uk | psp | `script_psp.bin` | `ua.json` + `ua_psp.json` | Works |
| es | ps1 | `lang/es/script.bin` | `es.json` + `es_ps1.json` | Works |
| es | jp | `lang/es/script_jp.bin` | `es.json` + `es_jp.json` | Works |
| es | psp | `lang/es/script_psp.bin` | `es.json` + `es_psp.json` | Works |

`Lang_File` (`src/pc/lang.c`) reads the built-in pack (`g_LangPackUk`) for `uk` (and for `en` shared serif cells and `en` `jp`/`psp` script tables), reads loose files from `lang/es/` for `es`, and reads `lang/en/script_psp_en.bin` before the built-in copy. A missing script file falls back to `script.bin` for `uk`/`es` or stock text for `en` (`CutscenePcAlloc` in `src/pc/cutscene_pc.c`).
Loose port menu translations (`lang/<xx>/menu.json`) are read by `src/pc/menu_lang.c` (see [MENU_JSON.md](MENU_JSON.md)).

## Voices

| Item | Source | How it is made | Installed as | In git | Licence |
|---|---|---|---|---|---|
| PS1 English voice | PS1 US image, `SD/XA_STR1` | copied by the build | `data/SD/XA_STR1` | No | Stock, local |
| Japanese voice, 183 clips (160 bound to boxes) | PSP image ULKS-46155, `res/ps/sound/XA/*.at3` | `tools/voicepack/extract_voice.py` with the jp manifest; ffmpeg ATRAC3plus | `voice/jp/<ID>.pcm` (s16le, mono, 37800 Hz) | No | Stock, local |
| PSP English voice, 179 clips | PSP image, `res/ps/snd_e/XA/*.at3` | same tool, the pspen manifest | `voice/psp/<ID>.pcm` | No | Stock, local |
| Voice lists (id, disc path, size, SHA-256, length, gain) | Our mapping work | `tools/datamaker/voice_jp.json`, `voice_psp.json` | inside `sotn-datamaker`; `build.py` still reads manifest files from `games/` | Yes | AGPL-3.0 (ours) |
| Maria's voice | PSP image, `res/ps/snd_e/SE/sd_mar2.spk` | CMake, needs `xxd` | inside the program | No | Stock, local |
| Maria boss fight (`maria_boss = psp`): her lines, 16 PSP clips | PSP image, `res/ps/snd_e/XA/190*.at3`, `201*`, `202*`, `220*` | `tools/voicepack/extract_boss_voice.py --iso` | `voice/psp/boss/<PSP ID>.pcm` | No | Stock, local |
| Maria boss fight: her lines in Japanese, 14 Saturn clips | Saturn JP image (`SD/SDF0.PCM`, `0.BIN`) | `extract_boss_voice.py --saturn` | `voice/jp/boss/<PSP ID>.pcm` | No | Stock, local |
| Maria boss fight: her battle shouts (PSP English) | PSP image, `sd_mar2.spk` | CMake: `tools/maria-sfx boss-wav` | `data/PSP/maria_boss/8E6.wav`–`8F5.wav` | No | Stock, local |

`<ID>` is the PS1 US sound id, 3 upper hex digits, 0x358 to 0x534.
A missing clip plays the PS1 voice. About 326 PSP clips have no English script: not used.

## Music

| Item | Source | How it is made | Installed as | In git | Licence |
|---|---|---|---|---|---|
| Disc music (XA) | PS1 US image | copied by the build | `data/SD/XA_STR1` | No | Stock, local |
| Saturn music (11 tracks, gameplay & Music Hall) | Saturn JP image (`SD/SD23.PCM`–`SD2D.PCM`) | `tools/saturn/saturn_audio.py` or `sotn-datamaker` (`tools/saturn/assets` with `vorbis_rs` / aoTuV) | `data/SATURN/music/SD23.ogg`–`SD2D.ogg` | No | Stock, local |
| Soundtrack / custom music files | Your own copy of KICA-7760 or ID-named audio (`30F`, `SD2C`, etc.) | `tools/music/ost_map.py copy` or `ost_map.py import` | `music/<ID>.flac`, `.wav`, `.ogg`, `.mp3` | No | Stock, local |
| Track map and loop points | Our measurements (`ost_map.py match`) | `tools/datamaker/music_map.json` | `music/loops.txt` | Yes (the table) | AGPL-3.0 (ours) |

Without a file the disc music plays (or `data/SATURN/music/SD*.ogg` for Saturn tracks). `music_source = original` (legacy `music_files = 0`) ignores `music/` and plays disc and Saturn audio.

## Sound effects (Saturn)

| Item | Source | How it is made | Installed as | In git | Licence |
|---|---|---|---|---|---|
| Saturn stage SFX (Garden & Prison) and Saturn Maria SFX | Saturn JP image (`SD_*.CRT`, `0.BIN`) | `tools/saturn/saturn_audio.py` or `sotn-datamaker` via `saturn-sfx` (`tools/saturn/sound-player`) | `data/ST/STAGE15/sfx/*.wav`, `STAGE16/sfx/*.wav`, `data/SATURN/sfx/*.wav` | No | Stock, local |
| Saturn Maria horse ride SFX (`5DB`, `5DC`) | Saturn JP image (`SD/SDD2.PCM`, `0.BIN`) | `tools/saturn/saturn_audio.py` / `sotn-datamaker` | `data/SATURN/sfx/5DB.wav`, `5DC.wav` | No | Stock, local |
| Maria boss fight: her battle shouts in Japanese (16) | Saturn JP image (`SD_TMARI.CRT`, `0.BIN`) | `tools/saturn/saturn_audio.py` | `data/SATURN/sfx/maria_boss/<Saturn ID>.wav` | No | Stock, local |

## Pictures in VRAM (1x)

| Item | Source | How it is made | Installed as | In git | Licence |
|---|---|---|---|---|---|
| Stock pictures | PS1 US image | copied by the build | `data/` | No | Stock, local |
| uk 8x8 letters, dialogue font, menu font, 12x16 letters | Our drawings | `font8.png`, `dfont.png`, `bios12.png`, `serif_latin.py` -> pack | inside the program | Yes | AGPL-3.0 (ours); see FONTS.md |
| uk stage banners and the ST0 card (15 labels) | Our render, Monotype Corsiva | Picoripi `ps1_vram.py` -> `tools/lang/uk/labels/zone_*.png`, `bloodlines.png` | `art.bin` inside the program | Yes | Our pictures; the font is not in git |
| es area names (13) and the ST0 card | PSP EU image (`ULES-00841`) | `es_extract.py` -> `disks/text/es_banners.json` -> `tools/lang/es/stage_pics.py` | `art.bin` | Rules: yes. Pixels: no | Stock, local |
| uk gothic letters of the file select | Our drawing | `tools/lang/uk/labels/gothic.png` | `art.bin` | Yes | AGPL-3.0 (ours) |
| Ten uk labels that keep stock pixels (file select titles, name plate, HUD) | Ukrainian Xbox 360 mod | `ps1vram_uk.bin` in `games/` -> pack | `art.bin` | No | Stock-derived, local |
| Three file-select plates | PS1 US image, cleared by the pack | `tools/lang/uk/plates.py` (rules only) | `art.bin` | Rules: yes. Pixels: no | Stock-derived, local |
| "1792" card (uk) | Our render, Alegreya Sans Italic | `plates.py` `title_card` | `art.bin` | Yes (rule and font) | OFL-1.1 font |
| Status popup words (uk) | PS1 US image (Latin twin letters, stock rows cleared) and our hand-drawn Cyrillic 3x5 masks | `tools/lang/uk/popup_words.py` | `art.bin` | Rules and masks: yes. Pixels: no | Stock-derived, local |
| uk title logo, PRESS START, loading text, title background, game-over picture | Owner's pictures made from stock art | `tools/lang/uk/local/art.bin` | `art.bin` | No | Stock-derived, local |
| Saturn stages, Maria, and character select / Music Hall art | Saturn image | CMake (`-DENABLE_SATURN_STAGES=ON`) or `sotn-datamaker` | `data/ST/...`, `data/SATURN/`, `sel` | No | Stock, local |
| Title menu and Music Hall art | Local art files (`disks/titlemenu/` or `SOTN_TITLEMENU_ART`) | `tools/title_menu_gfx.py`, `tools/music_hall_gfx.py` (with `tools/menu_editor/preview_font.json`) | inside `sel` (`title_menu_gfx.h`, `music_hall_gfx.h`) | No (only `preview_font.json`) | Stock-derived, local |
| Painted castle map (`castle_map`): our art and shape data (`mask_*.png`, `map_1.bin`, `map_2.bin`; no game art) | Our work; the shape data is derived from the game maps | `tools/castlemap/art/` | inside the program | Yes | Our art; shape data is derived, with no game art |
| Painted castle map: room pictures (`tiles_*`, `fog_*`) | PS1 US image; the Saturn image adds the Saturn rooms | `tools/castlemap/make.py` (Data Maker runs it) | build from source: from `disks/castlemap/` into the program. Release build: Data Maker writes `data/CASTLEMAP/` | No | Stock-derived, local |
| Axe Knight armour lit from 16 sides | PS1 US image | `tools/armourlight/make.py` (Data Maker runs it) | build from source: from `disks/armour_light.inc` into the program. Release build: Data Maker writes `data/ARMOUR_LIGHT.BIN` | Rules: yes. Pixels: no | Stock-derived, local |

See [MENU_JSON.md](MENU_JSON.md) for the exact list of files in `disks/titlemenu/` and fallback behaviour.

## HD pictures (loose PNG / packed `.hdt`)

Loader name: `<free text>__<x>_<y>_<w>x<h>_<bpp>_<hash8>[_c<clut8>].png` (see `tools/lang/FORMAT.md`).
Search order: `uk/` (for Ukrainian), `es/` then `en/` (for Spanish) or `en/` (for English) first, then `common/`.
Rule: a picture with words goes to `uk/` and `en/`. A picture without words goes to `common/`.
The HD packs are in git: `tools/lang/textures/{uk,en,es,common}` (PNG and `.hdt`). A build from source embeds `.hdt` (or `.png` when no `.hdt` exists) into the binary (`sotn_textures.c` on PC/Windows, RomFS on Switch).
A release build (`-DSOTN_PUBLIC_BUILD=ON`) embeds only `common`. Data Maker downloads `en`, `uk` or `es` from this repository into `data/HD/<language>/`. The list of files and their SHA-256 is `tools/datamaker/hdpacks.json`.
After a change in `en`, `uk` or `es`: commit and push it, then run `go test -run HDPacksList -update-hdpacks` in `tools/datamaker`.
The game reads each language pack from inside the program first, then from `data/HD/<language>/`. Gameplay overrides can be placed in `data/textures/play/`. The owner decided that this art (including upscales of stock art) ships with the repository.
Other files in `data/textures/` (`dump/` from HD DUMP, `play/`, `_bak_*`) are local and never in git.
Packed form: `python3 tools/hdtex_pack.py <png folder> <out folder>` writes a `.hdt` next to each name.
A `.hdt` holds BC1 or BC3 blocks with mipmaps (LZ4). The GPU takes it as is: no decode, about 1/4 of the memory.
The loader takes the `.hdt` before the `.png` of the same name. The `.png` stays the source and the fallback (no S3TC).

| Pack | Files | Made by | Source run |
|---|---|---|---|
| common: character cards, frame, arrows (10), menu backdrop `menubg` (1) | 11 | redraws | step 98 |
| common: dialogue portraits (two slots each) | 16 | redraws | steps 96 and 97 |
| common: prologue pictures (bridge, cliff, moon, towers) | 4 | redraws | step 94 |
| common: menu plaque, save cell | 2 | redraws | step 102a |
| common: button marks (PS, Xbox, Switch), gothic ABC sheet | 7 | vector drawing; redraw | steps 102b, 103 |
| uk: title background, logo, PRESS START, loading, game over, prologue title | 9 | `tools/lang/uk/hd_textures.py` from `tools/lang/uk/local/` | steps before 98 |
| es: title logo subtitle "Sinfonía de la noche" (on the en logo), PULSA START, five file select labels (Elegir, Cambiar, Copiar, Borrar, Escribir) | 7 | `tools/lang/es/hd_textures.py` from `tools/lang/es/art/*.webp`. The three pictures are AI-generated and were provided by the project owner (with their own alpha). These pictures use stock keys; with HD off the stock English art stays | 2026-12-12 |
| es: game-over letters "FIN DEL JUEGO", four brightness levels (HD only) | 1 | `tools/lang/es/hd_textures.py` from `tools/lang/es/art/gameover_fin_del_juego.webp`. AI-generated, provided by the project owner on black; alpha is made from brightness | 2026-12-12 |
| es: game-over background and quote, 4:3 and wide (HD only) | 2 | OpenAI imagegen edited the existing en HD pictures, replacing the quote with Spanish text. The PNG files are the editable sources; `tools/hdtex_pack.py` makes the `.hdt` files. | 2026-12-13 |
| es: game-over background and quote, non-HD | 1 | `tools/lang/es/gameover_lowres.py` converts the Spanish 4:3 PNG to the owner's US disc palette at pack time. | 2026-12-13 |
| uk and en: stage banners (13 x 2 CLUT files) and the ST0 card | 27 each | Monotype Corsiva at 8x | step 103 |
| uk and en: file select windows (2), five labels, gothic sheet, 1792 card | 9 each | redraws | step 103 (en windows: step 109) |
| common: HUD digits (stock pixels at 8x, no smoothing; hearts from the damage numbers) | 1 | `tools/hud_digits.py <F_GAME.BIN> <game>/data/textures/common` | hud branch |

The hash in a uk name belongs to one `art.bin`. A changed label needs a new hash.
UNKNOWN: the portrait keys were confirmed on Linux only (step 98 report).
`python3 tools/test/run.py offline --textures <game>/data/textures` checks the names and the uk/en pairs.

## Code and tools

| Item | Source | Licence |
|---|---|---|
| Game code | sotn-decomp | AGPL-3.0 |
| Saturn stages, character select, balance rules, weapon loader & C182 fixes | [renanbianchi/sotn-ultimate](https://github.com/renanbianchi/sotn-ultimate) | AGPL-3.0 |
| Saturn enemy and decoration narrowing tables (positions only, no pixels) | sotn-ultimate v1.6, measured with help of rips by Soldjermon (The Spriters Resource) | AGPL-3.0 |
| Saturn room narrowing tables (`tools/saturn/assets/tables`, numbers only), measured with help of rips by Soldjermon (The Spriters Resource) | [renanbianchi/sotn-ultimate](https://github.com/renanbianchi/sotn-ultimate) v1.6 | AGPL-3.0 |
| psyz | Xeeynamo/psyz, our fork in `tools/psyz` | MIT |
| Screen shaders (`tools/psyz/psyz/src/platform/screen_shaders.h`) | libretro/glsl-shaders | public domain, GPL-2.0-or-later, GPL (used as GPL-3.0-or-later); per shader in the file |
| SDL3 (devkitPro fork for the Switch) | libsdl.org | zlib |
| saturn-sound-player (`tools/saturn/sound-player`) | sozud/saturn-sound-player | MIT |
| Ymir (`tools/saturn/sound-player/ymir`) | StrikerX3/Ymir | GPL-3.0 |
| jsmn (`src/pc/jsmn.h`) | Serge Zaitsev (zserge/jsmn) | MIT |
| dr_mp3, dr_flac | mackron/dr_libs | public domain or MIT-0 |
| stb_vorbis v1.25 (`src/pc/stb_vorbis.c`) | nothings/stb | public domain or MIT |
| vorbis_rs, aoTuV libvorbis, libogg (saturn-assets) | crates.io | BSD-3-Clause |
| Alegreya Sans Italic | `tools/lang/fonts/` | OFL-1.1 |
