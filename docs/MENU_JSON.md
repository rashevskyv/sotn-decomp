# menu.json: the layout of the port menu

The port menu (L3+R3 in game) takes its pages and rows from a JSON text.
The program holds one built-in copy: `data/menu/menu_default.json`.
It is built into the program (`g_MenuDefault`) and read by the same parser as a user file.
With no `menu.json` the built-in layout shows.

## Where the file is

`menu.json` lies next to `sotn.ini`: in the folder the game changes into at start.
This is the program folder on the PC and `sdmc:/switch/sotn-native/` on the Switch.
`--menu-json <file>` reads another file (tests).

The program reads the file when the menu opens (L3+R3), and only if its size or modification time changed.
A reload resets the menu to the top page.
It never runs inside a key capture or between the two presses of EXIT or RESTART.
A change to the file shows the next time the menu opens.

## Hard limits

| Limit | Value |
|-------|-------|
| File size | 64 KiB |
| JSON tokens | 2048 |
| Nesting | 8 levels |
| Pages | 8 |
| Rows per page | 32 |
| Rows in the file | 128 |
| Strings | plain ASCII, no `\` escapes; id 39, label 47, help 95, format 23 characters |

## Two kinds of fault

The whole file is ignored when it is broken, cut short, too big, too deep, over a limit or has a value of the wrong JSON type.
The log shows one line and the built-in menu shows:

```
[menu] menu.json: nested too deep (limit 8), built-in menu
```

One wrong item is skipped, with one log line, and the rest of the file stays:

* a duplicate id (the first row stays)
* an unknown `type`, `platform`, `handler` or `ini` key
* a row that does not fit its type (see below), or a bad `format`
* a page that lists a row id that does not exist
* a category inside a category (a `category` row in a page other than the top page, or a page object inside a page)
* a category row that opens a page with no rows

A missing file is normal and logs nothing. A `menu.json` that is not a plain file (a folder, a FIFO) is refused as a whole.

## Schema (version 1)

```json
{
 "version": 1,
 "categories": [
  {"id": "top", "rows": ["language", "cat_qol", "restart", "exit_game", "close"]},
  {"id": "qol", "label": "QUALITY OF LIFE", "word": 239,
   "help": "SMALL HELPS: SKIPS, HINTS, SWITCHES.", "help_word": 303,
   "rows": ["skip_prologue", "quick_item", "back"]}
 ],
 "rows": {
  "language": {"type": "custom", "ini": "language", "handler": "language",
               "label": "LANGUAGE", "word": 22, "help": "GAME LANGUAGE.", "help_word": 319},
  "cat_qol": {"type": "category", "opens": "qol"},
  "skip_prologue": {"type": "toggle", "ini": "cheat_skip_prologue",
                    "label": "SKIP PROLOGUE", "word": 40, "help": "A NEW GAME STARTS AT THE CASTLE GATE.", "help_word": 329},
  "quick_item": {"type": "toggle", "ini": "quick_item", "label": "POCKET ITEM", "help": "THE POCKET SLOT."},
  "back": {"type": "action", "handler": "back", "label": "BACK", "word": 32},
  "restart": {"type": "action", "handler": "restart", "label": "RESTART", "word": 34},
  "exit_game": {"type": "action", "handler": "exit", "label": "EXIT GAME", "word": 27},
  "close": {"type": "action", "handler": "close", "label": "CLOSE", "word": 28}
 }
}
```

### `categories`

An array of pages. The first page is the top page (the one that opens first); its text fields are not used.
Each page has:

| Key | Meaning |
|-----|---------|
| `id` | Letters, digits and `_`. Unique. The `--dump-menu` test prints it. |
| `rows` | An array of row ids, in the order on the screen. A row may be in more than one page. |
| `label`, `word`, `help`, `help_word` | The text of the page. A `category` row without its own text takes it from the page it opens. |

A page that holds no row after the platform filter is not shown.
`category` rows belong in the top page only. A page opens from the top page and BACK (or Circle) returns to it.

### `rows`

An object: row id (letters, digits and `_`) to row.

| Key | Meaning |
|-----|---------|
| `type` | `toggle`, `number`, `choice`, `custom`, `action` or `category`. Required. |
| `ini` | A key of `sotn.ini` (the table `PORT_INI_KEYS` in `src/pc/ini_keys.h`). Required for `toggle`, `number` and `choice`. |
| `label` | English label, capitals. Required (a `category` row may take it from its page). |
| `word` | Number of the Ukrainian and Spanish label in the port table (`tools/lang/uk/ua_port.json`). `-1` or absent: the English label shows. |
| `help`, `help_word` | The help line of the row, in English and as a port word. |
| `step` | `number`: the step of left and right, 1 to 1000. Default 1. |
| `format` | `number`: the text of the value, with exactly one `%d` (and `%%` if needed). Default `< %d >`. |
| `platform` | `pc`, `switch` or `all` (default). A row of the other platform is hidden. |
| `restart` | `true`: a changed value shows RESTART (the game reads it once at start). Value rows only. |
| `opens` | `category`: the id of the page it opens. |
| `handler` | A named piece of C code, see below. |

Unknown keys are ignored, so a later version can add keys.

Types:

* `toggle`: an ini key with the values 0 and 1 (a choice key with two names too). The row shows ON or OFF, or the text of its value handler.
* `number`: an ini number key. The limits come from the key, not from the file.
* `choice`: an ini key with named values. The row shows the name in capitals, or the text of a value handler.
* `custom`: no generic work; its `handler` gives the value text and the change. Needs a handler that has a value function.
* `action`: Cross runs its `handler`. Needs an action handler.
* `category`: Cross opens the page in `opens`, or runs the action handler.

The limits, the variable and the value names of `toggle`, `number` and `choice` rows always come from `PORT_INI_KEYS`.
This lets a file order, hide and add rows for any existing ini key. Text, key binding and legacy keys are not menu keys.
The keys `scale`, `fullscreen`, `aspect`, `voice`, `language`, `buttons`, `music_source` and `balance_set` need C to change (a check or an apply): they take a `custom` row with their handler only.

### Handlers

| Handler | Use | Notes |
|---------|-----|-------|
| `scale`, `aspect`, `language`, `voice`, `music`, `buttons`, `balance_set` | `custom` | Value and change. |
| `fullscreen` | `custom` | PC only: give the row `"platform": "pc"`. |
| `balance_sword_iframes`, `balance_terminus_est`, `balance_mourneblade`, `balance_great_sword`, `balance_bare_hand`, `balance_holy_rod`, `balance_star_flail`, `balance_runesword`, `balance_bat_pentagram`, `balance_basilard`, `balance_nunchaku`, `balance_crouch_backdash`, `balance_wing_smash` | `custom` | One Saturn balance rule each. |
| `confirm`, `look_range`, `minimap_size`, `relic_switch`, `rumble`, `rumble_balance`, `jp_cards`, `stitch` | `toggle`, `number`, `choice` | Only the text of the value; the change stays generic. |
| `keys` | `action` | Opens the key bindings page. |
| `cheats` | `action` or `category` | Opens the cheats page. |
| `back`, `close`, `glitch_save`, `rumble_test` | `action` | |
| `restart`, `exit` | `action` | Two presses. |

The list is the table `handlers` in `src/pc/port_menu.c`.
The built-in file uses all of them, so it is the best example.
