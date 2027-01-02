# Settings

This page explains how the settings work. The full list of keys, values and defaults is in [INI.md](INI.md). It is generated from the code, so it is always current.

## Where to change a setting

- In the port menu: press `L3` + `R3` on a gamepad, or `1` + `2` on a keyboard. The menu reopens on the last page you closed.
- On the title screen: press Start, then choose **Options**. The folders are **Image**, **Sound**, **Controls**, **Improvements** and **Cheats**, plus **Language**. **Options** restarts the game by itself when a setting needs it.
- In the file `sotn.ini` (next to the game; `/switch/sotn-native/sotn.ini` on the Switch). The game writes it at the first start. A missing key keeps its default. `--ini <file>` on PC reads and writes another file.

Do not copy a `sotn.ini` from another machine into a fresh game folder. It replaces your settings.

## Defaults for a first start

The built-in `menu_default.json` overrides some defaults when no `sotn.ini` sets them: `scale = max`, `fullscreen = 1`, `minimap = 1`, `minimap_size = 4x4`, `skip_cd_rooms = 1`, `balance_set = saturn`, `dialogue_skip = 1`. [MENU_JSON.md](MENU_JSON.md) explains how to change the menu layout and these defaults.

## Notes on a few settings

| Setting | Note |
|---|---|
| `scale`, `aspect` | `max` takes the highest whole-number scale that fits the screen. `auto` follows the window or the screen. |
| `fullscreen` | PC only. F11 and Esc change it in the game; a second Esc quits. |
| `language` | **English**, **Ukrainian**, **Spanish**. A change needs a restart. Spanish needs `lang/es/` ([LANGUAGES.md](LANGUAGES.md)). |
| `voice` | `ps1`, `jp`, `psp`. `jp` and `psp` need clips in `voice/` ([AUDIO_VOICES.md](AUDIO_VOICES.md)). A missing clip plays the PS1 voice. |
| `music_source` | **Original** plays the disc music and the Saturn music. **Enhanced** plays your files from `music/` ([MUSIC.md](MUSIC.md)). **Alternative** also plays the Harmony of Despair arrangements from `music/hd/`; other tracks play as **Enhanced**. |
| `maria_boss` | `psp` (default) plays the PSP Maria fight in the Castle Center for Alucard. `off` plays the PS1 scene. Read when the area loads. |
| `quick_item` | The Pocket: a food, a medicine or the Library card, chosen on the Equip screen, is used with the Pocket button (the left shoulder button by default: L, LB or L1). With `easy_spells` on, hold the `easy_spells_button` and press mist. With `easy_spells` 0, press and release Pocket, or hold it and press mist. |
| `easy_spells` | 0 off, 1 sold spells after you learn them (default), 2 all spells from the start. See [Easy spells](#easy-spells). |
| `easy_spells_button` | The button held for easy spells: `right_hand`, `left_hand`, `jump`, `backdash`, `wolf`, `mist`, `bat` or `pocket` (default). Also a row of the button settings in the game. See [Easy spells](#easy-spells). |
| `no_pause` | 0 (default): the game stops for a moment at Life Max Up, Heart Max Up, level up and a new relic, as on PS1. 1: no stop. The words still show, one after the other. Ordinary items never stop the game. |
| `sharp_3d` | 0 (default): the save room crystal and coffin are drawn at the resolution of the game picture. 1: at the window's resolution. |
| `bestiary` | `buy` (default): the first press on the librarian's row **List $1000** buys the Enemy list for 1000 gold; then Alucard's Start menu has **Bestiary**. The save keeps the purchase. `start`: there from the start. `original`: no Start menu row; the librarian's free list. With the Saturn content, the 17 Saturn-only monsters are in the bestiary too, after the others; they have no librarian description. |
| `balance_set` | `port`, `ps1` or `saturn`. The preset sets all balance rules. Custom toggles keep it for the other rules. |
| `title_menu` | 1: Start on the title screen opens the Saturn-style menu. 0: Start begins the game at once, as on PS1. |
| `editor` | The tile editor page on port 8080 has no password. Use it only on a trusted network. |

## Easy spells

Hold the **Pocket** button (the left shoulder button by default) and press one more button. The names are the actions, so your button settings apply. MP cost and damage do not change. Alucard casts only on the ground.

| Form | Held + | Default on a Switch | Result | Needs |
|---|---|---|---|---|
| Alucard | right hand attack | L + Y | Summon Spirit | learned (1) |
| Alucard | wolf | L + X | Tetra Spirit | learned (1) |
| Alucard | bat | L + A | Hellfire | learned (1) |
| Alucard | jump | L + B | High Jump | Gravity Boots |
| Alucard | R3 | L + R3 | Sword Brothers | Sword familiar |
| Alucard | backdash | L + ZL | Dark Metamorphosis | learned (1) |
| Alucard | left hand attack | L + ZR | Soul Steal | learned (1) |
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

Richter and PSP Maria: hold the backdash trigger and press attack (Blade Dash) or jump (High Jump). Both also work from a run. The chosen button does not change this.

## Castle map

`castle_map` (**Map look**) is the picture of the castle map. It is next to the minimap rows, on the **Improvements** pages. A change acts at once.

There are six looks: `classic` (**Classic**, the original), `living` (**Living tiles**, default), `engraving` (**Engraving**), `ink` (**Ink**), `silhouette` (**Silhouette**) and `parchment` (**Parchment**). All of them have zoom with L2 and R2 or the right stick, pan with the left stick, map hints and the warp map. On a painted map R3 lays the classic map over it. The left stick moves the view on **Living tiles** and **Silhouette**, and the map itself on the other looks. **Living tiles** and **Silhouette** show the painted castle and a living sky behind the rooms. With HD textures off the painted map is drawn in big pixels. Its pictures are inside the program. A program built without them shows the classic map.

## Movies

`hd_movies` (**HD movies**, on by default) plays the remastered movies when their files are there. Off plays the original PS1 movies, from the next movie on.

`movie_filter` (**Movie filter**) is the screen shader of the movies, and it is never part of the video file. **As game** (the default) uses `shader`. **Off** shows the movie clean. The other values are the built-in shaders below. A filtered movie has the 240 lines of the game; a clean one keeps all its own.

Both rows are on the **Image** page and on the title **Image** page.

## Screen shader

`shader` draws the game picture through a retro screen filter. It is in the port menu under **Image**, and on the title screen under **Options**, **Image**. A change acts at once.

| Value | Menu | Look | Author, licence |
|---|---|---|---|
| `off` | Off | The plain picture (default). | |
| `scanlines` | Scanlines | Dark lines between the picture rows. | RiskyJumps, public domain |
| `lcd` | LCD grid | The pixel grid of a small LCD screen. | Gigaherz (lcd3x), public domain |
| `zfast` | CRT zfast | A light, sharp CRT: scan lines and a mask. | Greg Hogan (SoltanGris42), GPL-2.0-or-later |
| `easymode` | CRT Easymode | A flat CRT with soft scan lines and a colour mask. | EasyMode, GPL (used under GPL-3.0-or-later) |
| `geom` | CRT Geom | A curved CRT tube with round corners. | cgwg, Themaister and DOLLS, GPL-2.0-or-later |
| `retroarch` | RetroArch | Your own preset, see below. | |

The five built-in ones come from the libretro glsl-shaders project. With a shader on, HD art is drawn at the game's own resolution, so it looks softer. With a built-in shader the pick-up banner, the HD portraits and the file select map labels are drawn after it and stay sharp. The port menu, the minimap and the other overlays stay sharp. With a shader the GAME OVER letters are the PS1 ones. The licence notices are in `tools/psyz/psyz/src/platform/screen_shaders.h`; the GPL text is in `screen_shaders.GPL-3.txt` next to it.

`shader_curve` (**CRT Geom curve**) sets how much CRT Geom bends the picture: from 0% (flat) to 200%, 100% by default.

`dithering` (**Dithering**, on by default) is the PS1 dot pattern on colour gradients: menu windows, some effects, the candle and window light, the side fog and the save rooms. Off removes the dots, and the gradients, the light and the fog are then smooth. It is on the **Image** page, in the pause menu and on the title screen, and acts at once.

`sharp_3d` (**Sharp 3D objects**, off by default) draws the save room crystal and coffin at the window's resolution. Nothing changes under a screen shader, or when the window has no more pixels than the game picture. It is on the **Image** page, in the pause menu and on the title screen, and acts at once.

`portraits` (**Portraits**): `auto` (**Auto**, default) shows the HD portraits, and the original PS1 ones while a RetroArch preset is on; `hd` (**HD**) is always HD; `ps1` (**Original**) is always PS1.

## RetroArch presets

The port can run RetroArch shader presets. Download [glsl-shaders](https://github.com/libretro/glsl-shaders) and put its content into the `shaders` folder next to the game. On the Switch, the port uses `sdmc:/retroarch/shaders/shaders_glsl` when there is no `shaders` folder.

- Only `.glslp` presets work. `.slangp` presets do not.
- Open **RetroArch shaders** under **Shader**. Choose a preset in the folder view. It acts at once.
- You can run two presets at once. Put the colour or NTSC preset first and the CRT preset second.
- Left and right change a parameter. The confirm button sets it back. **Reset parameters** sets all of them back.
- A heavy preset can be too slow on the Switch.
- Presets with feedback passes are not supported.

The port stores the choice in `shader_preset`, `shader_preset2` and `shader_params`.

## Cheats

Each cheat has three states: **Off**, **On** (stays after a restart) and **Session** (until the next start). In `sotn.ini` the values are 0, 1 and 2.
The CHEATS page has five folders. **Change character** and **Teleport** stay on the page itself. All cheats are off by default.

| Folder | Cheats |
|---|---|
| **God mode** | **All infinite** (HP, MP and hearts), or **Infinite health**, **Infinite MP**, **Infinite hearts** one by one. **No damage**. |
| **Stats** | **All stats 999**, or **Strength 999**, **Constitution 999**, **Intelligence 999**, **Luck 999** one by one. |
| **Level** | **All level 99**, or **Alucard level 99**, **Familiars level 99**. |
| **Multipliers** | **Gold**, **Alucard exp**, **Familiar exp**: x1, x2, x5 or x10. |
| **Items and map** | **All items**, **100% map**, **Mist walls**. |

The multipliers have no **Session** state. The gold message on the screen shows the base amount.

Infinite HP refills HP each frame. One hit that is larger than the maximum HP can still kill.

A 999 stat changes only the total. The base stat and the save do not change. Constitution 999 adds only about 29 defence. **Luck 999** makes enemies drop items far more often. Enemies that never drop anything still drop nothing.

Familiars have a level and experience only, so no stat cheat applies to them. A level cheat changes the saved game for good.
A game saved while cheats are active (or loaded from such a save) uses its own file, marked with a red `C`. It never overwrites a clean save, and a `C` file cannot be copied over a clean save.

## Build options, not settings

The Saturn stages and the two Maria characters depend on the files that you built the game with. No setting turns them on or off. See [BUILD.md](BUILD.md).
