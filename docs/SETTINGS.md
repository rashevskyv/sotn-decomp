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
| `music_source` | **Original** plays the disc music and the Saturn music. **Enhanced** plays your files from `music/` ([MUSIC.md](MUSIC.md)). |
| `maria_boss` | `psp` (default) plays the PSP Maria fight in the Castle Center for Alucard. `off` plays the PS1 scene. Read when the area loads. |
| `quick_item` | The Pocket: a food, a medicine or the Library card, chosen on the Equip screen, is used with the L2 button (ZL on the Switch, key W by default). |
| `balance_set` | `port`, `ps1` or `saturn`. The preset sets all balance rules. Custom toggles keep it for the other rules. |
| `title_menu` | 1: Start on the title screen opens the Saturn-style menu. 0: Start begins the game at once, as on PS1. |
| `editor` | The tile editor page on port 8080 has no password. Use it only on a trusted network. |

## Cheats

Each cheat has three states: **Off**, **On** (stays after a restart) and **Session** (until the next start). In `sotn.ini` the values are 0, 1 and 2.
A game saved while cheats are active (or loaded from such a save) uses its own file, marked with a red `C`. It never overwrites a clean save, and a `C` file cannot be copied over a clean save.

## Build options, not settings

The Saturn stages and the two Maria characters depend on the files that you built the game with. No setting turns them on or off. See [BUILD.md](BUILD.md).
