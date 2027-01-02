# sotn-native

A native port of Castlevania: Symphony of the Night for **Windows**, **Linux**, **Nintendo Switch 1** and **Nintendo Switch 2**.
It is built from the [sotn-decomp](https://github.com/Xeeynamo/sotn-decomp) decompilation and runs on
[psyz](https://github.com/Xeeynamo/psyz), a PlayStation SDK for modern systems.
The port adds content from the Sega Saturn and PSP versions, plus Ukrainian and Spanish translations.

Current release: **v0.8.343**. Українською: [README.uk.md](README.uk.md). The upstream README: [README.upstream.md](README.upstream.md).

**This repository and the release archives hold no disc images and no `data/` folder.** The game programs do contain some graphics and tables of the game, because the decompiled code includes them. You need your own, legally obtained discs.
A tool on your machine makes the game files from them.

## What works

- **Platforms:** Windows and Linux (x86-64, OpenGL 3.3), Nintendo Switch 1 (`libnx`) and Nintendo Switch 2 (`libounce`). Each has its own release archive. Do not mix the two Switch programs.
- **Screen and controls:** wide view (automatic or chosen aspect) at a whole-number scale, port menu with folders, button icons, HD rumble, stereo panning that follows the wide screen, 45-track **Music Hall** reached from the Saturn-style title menu (**Game start**, **Sound test**, **Options**).
- **Saturn content** (needs your Saturn disc): Saturn character select, Saturn music and sounds, Richter's Saturn costume, Underground Garden, Cursed Prison, their inverted versions and a sixth warp room. Experimental: enemies and bosses are ported by hand and can differ from the Saturn game.
- **Maria as a player** (PSP and Saturn versions, each with her own moves) and the **PSP Maria boss fight** for Alucard in the Castle Center. Experimental.
- **Extras:** corner minimap, equipment sorting, the Saturn **Forest Protection** spell, balance presets (**Port**, **PS1**, **Saturn**, **Custom**), PSP familiar names, a full map that zooms (1x to 3x) and pans, painted looks of the castle map, a **Game Over** menu with **Retry**, area music that goes on in save rooms and in pause, a custom menu layout (`menu.json`) with a [web editor](docs/MENU_JSON.md).
- **Your own music:** replace any track with a file. Set **Music** to **Enhanced** ([docs/MUSIC.md](docs/MUSIC.md)). Replaced music is not yet confirmed on consoles.
- **Languages:** English, Ukrainian and Spanish ([docs/LANGUAGES.md](docs/LANGUAGES.md)). Voice sets: PS1 English, Japanese and PSP English ([docs/AUDIO_VOICES.md](docs/AUDIO_VOICES.md)).
- **Test tools:** cheats with three states and separate `C` saves, teleport and boss lists, a tile editor. Expect bugs. Most game tests are still manual.

## What you need

| Disc | Required | Adds |
|---|---|---|
| PlayStation, USA (`SLUS-00067`) | Yes | The whole game, PS1 music and English voices. |
| Sega Saturn, Japan (`T-9527G`, unmodified) | No | The Saturn content above. |
| PSP, *Castlevania: The Dracula X Chronicles*, Europe (`ULES-00841`) | No | Playable PSP Maria and her battle voice, PSP familiar names, the Spanish language pack. With the USA (`ULUS-10277`) or Korean (`ULKS-46155`) disc: Japanese and PSP English voice clips. |

The Ukrainian translation and the title menu and Music Hall art are inside every game program.

**HD pictures.** A build from source holds all HD packs inside the program. The release build holds only the `common` pack.
Data Maker downloads the language packs from this repository: English by default, and Ukrainian or Spanish if you choose them.
Without internet, the game shows the original pictures there, and you can add the packs later. Details: [docs/DATAMAKER.md](docs/DATAMAKER.md#hd-pictures).

**Painted castle map.** Data Maker draws its room pictures from your PS1 disc. The Saturn disc adds the Saturn rooms.

Without the optional discs, the game plays without that content.

## Quick start (play a release)

1. Read the **[player guide](https://customfw.xyz/sotn-decomp/)**. Then follow [README_INSTALL.md](README_INSTALL.md) (in [Ukrainian](README_INSTALL.uk.md)): step by step for each platform.
2. Download the game archive for your platform and **Data Maker** from the releases page.
3. Run Data Maker on your discs. It writes the `data/` folder (and optionally uploads it to a Switch over FTP).
4. Start the game. On Windows and Linux start `sotn.exe` or `sotn`. On a Switch start it from the homebrew menu. Press `L3` + `R3` (or `1` + `2` on a keyboard) for the port menu.

## Improvements: How to Turn Them On and Off

1. Open the port menu: `L3` + `R3` on a gamepad, `1` + `2` on a keyboard, the back button on Android. You can also use **Options** on the title screen, which has most of these rows.
2. Open the page from the table and change the row with left and right. A change acts at once, if the table does not say otherwise.
3. The game keeps the settings in `sotn.ini`. **After an update, your old `sotn.ini` keeps the values that it already has.** The defaults below are for a new install, and for settings that are new to you.

**On by default**

| Page | Setting | What it does |
|---|---|---|
| Improvements | **Candle light** | Candles, lamps and fire light the walls. |
| Improvements | **Side fog** | 16:9 only. Needs the pictures from Data Maker. |
| Improvements | **Map look: Living tiles** | The painted map. Needs Data Maker. **Classic** is the original map. |
| Improvements | **Minimap** | Explored rooms in the corner. |
| Improvements | **Warp map** | Choose the warp room on a map. |
| Improvements | **Bestiary: Buy** | Buy the librarian's Enemy list once for 1000 gold (row **List $1000**); Alucard's Start menu then has a Bestiary page. With the Saturn content, its own monsters are in it too. **From start** is free. **Original** has no page. |
| Improvements | **Dialogue skip** | Start skips a scene. |
| Improvements | **Prologue speed** | Hold the action button to speed up the prologue text. |
| Improvements | **Skip CD rooms** | No CD loading corridors. |
| Improvements | **Easy spells: Learned** | A held button (Pocket) and one more button cast a spell. See [Easy spells](#easy-spells). |
| Image | **HD textures** | HD pictures. Acts at the next start. |
| Image | **HUD: Improved** | **Classic** is the PS1 HUD, without the Pocket icon. |
| Image | **Portraits: Auto** | HD portraits. **Original** shows the PS1 ones. |
| Image | **Dithering** | The PS1 dot pattern on colour gradients, light and fog. Off makes them smooth. |
| Image | **Second screen** | Android with two displays only: map, hero, moves, monsters and Pocket on the other display. See [docs/ANDROID.md](docs/ANDROID.md#second-screen). |
| Controls | **Rumble** | Vibration on damage and on near sounds. |
| Developer > Balance | **Balance preset: Saturn** | Weapon rules of the Saturn version. **PS1** gives the original rules. |
| Developer > Room sound | **Muffled music, Room reverb** | Soft music in menus and save rooms, echo in save and warp rooms. |
| `sotn.ini` | `glass_fx`, `quick_item`, `maria_boss` | Clock glass, the Pocket, the PSP Maria fight. No menu row: write `0` (`off` for `maria_boss`) in the file. |

**Off by default**

| Page | Setting | What it does |
|---|---|---|
| Improvements | **Music: Enhanced or Alternative** | **Enhanced** plays your own files. **Alternative** needs your *Harmony of Despair* copy. |
| Improvements | **Minimap look: Painted** | Painted rooms on the minimap. Only in the port menu. |
| Improvements | **Room edges, Room fill** | Other sides for narrow rooms. Turn off **Side fog** to see them in rooms one screen wide. |
| Improvements | **Room slide** | The view slides to the next room, with no fade. Does not act in rooms with side fog. |
| Improvements | **Room stitch** | A test: neighbour rooms become one wide room. |
| Improvements | **Skip prologue** | A new game starts at the castle gate. |
| Image | **Shader, RetroArch shaders** | Scanlines, LCD, CRT and your own `.glslp` presets. |
| Image | **Movie filter: As game** | The screen shader of the movies. **Off** shows them clean. |
| Image | **HD movies** | The remastered movies, when their files are there. Off plays the PS1 ones. |
| Language and sound | **Voice set** | Japanese or PSP English voices. Needs a PSP disc. |
| Cheats | **Change character: Richter (Saturn)** | Richter in his blue Saturn coat. Needs the Saturn disc. You can also press Up or Down on his card on **Player select**. |
| Cheats > God mode | **Infinite health, MP, hearts, No damage** | One by one or all together. |
| Cheats > Stats, Level | **999 stats, level 99** | Alucard's stats one by one or all. Level for Alucard and the familiars. |
| Cheats > Multipliers | **Gold and experience** | x2, x5 or x10. The save goes to a separate `C` file. |
| Developer | **FTP server** | No password. Use it only on a network that you trust. |
| Developer > Overlays | **FPS, Button overlay, Music overlay** | Information on the screen. |

**For a look and rules near the original:** turn off **Candle light**, **Side fog** and **HD textures**. Set **Map look** and **HUD** to **Classic**, **Portraits** to **Original** and **Balance preset** to **PS1**.

## Easy spells

Hold the **Pocket** button (the left shoulder button by default) and press one more button. The names are the actions, so your button settings apply. Alucard casts only on the ground.

| Form | Held + | Default on a Switch | Result | Needs |
|---|---|---|---|---|
| Alucard | right hand attack | L + Y | Summon Spirit | learned |
| Alucard | wolf | L + X | Tetra Spirit | learned |
| Alucard | bat | L + A | Hellfire | learned |
| Alucard | jump | L + B | High Jump | Gravity Boots |
| Alucard | R3 | L + R3 | Sword Brothers | Sword familiar |
| Alucard | backdash | L + ZL | Dark Metamorphosis | learned |
| Alucard | left hand attack | L + ZR | Soul Steal | learned |
| Alucard | mist | L + R | the Pocket item | |
| Bat | right hand attack | L + Y | Wing Smash | |
| Wolf | right hand attack | L + Y | Wolf Charge | Skill of Wolf |

**High Jump** needs the Gravity Boots and the same MP as the command of the game. It works only from the ground.

**R3** is a click of the right stick (key `2` on a keyboard). You can change it on the **Controls** page of the port menu. A single Joy-Con and the touch buttons have no R3: use the Sword Brothers command of the game there. Left shoulder + R3 is also the rewind (`rewind`). While the Sword familiar is out, a short press casts Sword Brothers. Hold both for half a second to rewind.

**The button settings screen.** Up and down choose a row. Press a game button (a face button, L, R, ZL or ZR) to give it to the action of that row. The action that had this button becomes empty. On the **Easy spells** row, the press chooses the action that has this button. The bottom button (B on the Switch) also picks its button after a short press. Hold it for 1 second to leave. The screen does not close while an action has no button. Then hold the bottom button for 3 seconds to leave and keep the old buttons. Start closes the pause menu under the same rule.

**Another button.** The button settings of the game (Start menu, **System**, **Button settings**) have the row **Easy spells**: the button that you hold (`easy_spells_button`, default `pocket`). The choice names an action, so it follows your button settings.

- A combo that uses the chosen button takes the **Pocket** button instead. Example: with **jump** chosen, jump + Pocket is High Jump. With **mist** chosen, mist + Pocket uses the item.
- A chosen button other than Pocket does its own action when you release it. It does not if, during the hold, you pressed another combo button (even when no spell or item followed), took a hit or left the room. A chosen jump is then a short hop, and a chosen hand button cannot hold a shield up.
- With another button chosen, Pocket alone does nothing.
- With **Easy spells** off, the Pocket button alone uses the item, and so does Pocket + mist.

Richter and PSP Maria: hold the backdash trigger and press attack (Blade Dash) or jump (High Jump). The chosen button does not change this.

Set **Easy spells** to **Off**, **Learned** (default) or **All** (every spell from the start). MP cost and damage do not change.

## Update from an older release

Replace the game program. Your saves and `sotn.ini` stay. Run the new Data Maker again if one of these is true:

- You use the Sega Saturn disc: it adds Richter's costume and corrects the colours of the Saturn room in the Reverse Caverns. Give the disc again.
- You play in Spanish: it makes the text of the new menu rows. Give the European PSP disc again.
- You update from 0.8.265 or older.
- You want the Axe Knight's armour lit from all sides: an older Data Maker does not make those pictures.

## Data Maker

Data Maker (`sotn-datamaker`, Windows and Linux) prepares PS1 data, Saturn content and music, the Spanish pack, PSP voice clips, the map pictures, the light on the Axe Knight's armour, the HD packs and the upload to a Switch.
A build needs the internet only for the HD packs.
It recognises a disc by its contents, so any file name works. Accepted formats:

- `.cue` with `.bin` or `.iso` tracks, a single raw `.bin` or `.iso`, plain `.iso`
- `.cso`, `.zso`, `.chd`, `.pbp` (made by a PS1-to-PSP converter), `.ecm`
- `.img` with `.ccd`, `.mdf` with `.mds`, `.nrg`, `.cdi`
- `.zip`, `.7z` and `.rar` archives that hold one disc in a format above

Not every format fits every console: see the table in [docs/DATAMAKER.md](docs/DATAMAKER.md) ([Ukrainian](docs/DATAMAKER.uk.md)).
**AI agents:** `sotn-datamaker --mcp` runs Data Maker as an MCP server. An agent can find your discs, check them, build the game folder and upload it to a Switch.

## Build from source

Developers can build the game from the source. The steps for Linux, Windows and Switch are in [docs/BUILD.md](docs/BUILD.md).
Short form: clone the `switch` branch with submodules, put your discs in `games/`, then run `python3 build.py` (Windows: double-click `build.bat`; it needs WSL 2).

```sh
git clone --recurse-submodules -b switch https://github.com/rashevskyv/sotn-decomp.git sotn-native
```

## Documents

| Document | What is in it |
|---|---|
| [docs/BUILD.md](docs/BUILD.md) | `build.py`, tools, manual build for Linux, Windows and Switch, install on the Switch |
| [docs/DATAMAKER.md](docs/DATAMAKER.md) | Data Maker: formats, steps, command line, FTP, MCP |
| [docs/SETTINGS.md](docs/SETTINGS.md), [docs/INI.md](docs/INI.md) | How settings work; every `sotn.ini` key |
| [docs/MUSIC.md](docs/MUSIC.md) | Replacement music: file names, lengths, `loops.txt`, track tables |
| [docs/AUDIO_VOICES.md](docs/AUDIO_VOICES.md) | Voice sets, Saturn sounds |
| [docs/LANGUAGES.md](docs/LANGUAGES.md) | Ukrainian and Spanish packs |
| [docs/MENU_JSON.md](docs/MENU_JSON.md) | Menu layout, title menu art, Music Hall art |
| [docs/ASSET_SOURCES.md](docs/ASSET_SOURCES.md), [docs/FONTS.md](docs/FONTS.md) | Where game data comes from; fonts and their licences |
| [docs/TESTING.md](docs/TESTING.md) | Tests and the release checklist (`python3 tools/test/run.py offline` needs no game data) |

The Ukrainian pages have the same names with `.uk.md` (where they exist). Other pages are in English.

## Credits

- [sotn-decomp](https://github.com/Xeeynamo/sotn-decomp): Luciano Ciccariello (Xeeynamo) and all its contributors. See [README.upstream.md](README.upstream.md) for the tools they thank.
- [psyz](https://github.com/Xeeynamo/psyz) by Xeeynamo (MIT), with SDL (libsdl.org) and cimgui.
- Screen shaders from [libretro glsl-shaders](https://github.com/libretro/glsl-shaders) (`tools/psyz/psyz/src/platform/screen_shaders.h`): scanlines-sine-abs by RiskyJumps and lcd3x by Gigaherz (public domain), zfast_crt by Greg Hogan and crt-geom by cgwg, Themaister and DOLLS (GPL-2.0-or-later), crt-easymode by EasyMode (GPL).
- sotn-vita by artesanalintelligence: the PC data templates (`tools/pcdata`), the boss links and the static module scheme of psyz.
- [sotn-ultimate](https://github.com/renanbianchi/sotn-ultimate) (AGPL-3.0): the Saturn stages, Saturn character select screen, Saturn balance rules (`src/pc/saturn_balance.c`), weapon loader (`src/saturn_assets/`), C182 retail fixes and the Saturn Richter costume (`src/pc/ric_saturn.c`) are ported from its translation of the Saturn code.
- devkitPro and its SDL fork for the Switch.
- [saturn-sound-player](https://github.com/sozud/saturn-sound-player) (MIT) with [Ymir](https://github.com/StrikerX3/Ymir) (GPL-3.0, `tools/saturn/sound-player`): the offline Saturn sequenced SFX renderer (`saturn-sfx`).
- [jsmn](https://github.com/zserge/jsmn) by Serge Zaitsev (MIT, `src/pc/jsmn.h`): the JSON parser used for `menu.json`.
- [dr_mp3](https://github.com/mackron/dr_libs) v0.7.5 and dr_flac v0.13.5 by David Reid (public domain or MIT-0, `src/pc/dr_mp3.h`, `src/pc/dr_flac.h`, dr_libs commit 7f032b9): the music file decoders.
- [stb_vorbis](https://github.com/nothings/stb) v1.25 by Sean Barrett (public domain or MIT, `src/pc/stb_vorbis.c`): the Ogg Vorbis music decoder.
- [vorbis_rs](https://github.com/ComunidadAylas/vorbis-rs) by Alejandro González with aoTuV libvorbis and libogg (BSD-3-Clause, linked into `tools/saturn/assets`): the Saturn music encoder.
- [Alegreya Sans](https://github.com/huertatipografica/Alegreya-Sans) by The Alegreya Sans Project Authors (SIL Open Font License 1.1, `tools/lang/fonts/OFL-AlegreyaSans.txt`).
- FFmpeg (LGPL-2.1) in Data Maker.
- Picoripi: the Ukrainian translation tool.
- [SotN-Dual](https://github.com/Nihilspire/SotN-Dual) (AGPL-3.0, Copyright (C) 2026 Nihilspire): the look of the second screen (`src/pc/second_screen.c`) is adapted from its second screen page.

Castlevania and Symphony of the Night are trademarks of Konami. This project is not affiliated with Konami.

## Licence

GNU Affero General Public License v3 (see [LICENSE](LICENSE)), like sotn-decomp.
Submodules, bundled tools and fonts keep their own licences.
