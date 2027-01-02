# menu.json: the layout of the port menu

The port menu (L3+R3 in game) takes its pages and rows from a JSON text.
The program holds one built-in copy: `data/menu/menu_default.json`.
It is built into the program (`g_MenuDefault`) and read by the same parser as a user file.
With no `menu.json` the built-in layout shows, and its `defaults` section applies.

## Where the file is

`menu.json` lies next to `sotn.ini`: in the folder the game changes into at start.
This is the program folder on the PC and `sdmc:/switch/sotn-native/` on the Switch.
`--menu-json <file>` reads another file (tests).

The program reads the file when the menu opens (L3+R3), and only if its size or modification time changed.
A reload resets the menu to the top page.
Else the menu opens where it was closed: the same page, row and scroll, until the game ends.
From the teleport or key screens it opens on the row that leads to them.
It never runs inside a key capture or between the two presses of EXIT or RESTART.
A change to the file shows the next time the menu opens.

## Use your own menu without a build

1. Open `menu_editor.html`, change the menu, press the download button. You get `menu.json`; each changed translation downloads as `menu_<xx>.json`.
2. Copy the files next to the game. Rename `menu_<xx>.json` to `menu.json` and put it into `lang/<xx>/`.

| Platform | Layout | Ukrainian names |
|----------|--------|-----------------|
| PC (Windows) | `menu.json` in the folder of `sotn.exe` | `lang\uk\menu.json` in the same folder |
| Switch (SD card) | `sdmc:/switch/sotn-native/menu.json` | `sdmc:/switch/sotn-native/lang/uk/menu.json` |

3. Open the menu again (L3+R3, or OPTIONS on the title screen). No restart is needed, except for the `defaults` section.

Delete `menu.json` to get the built-in menu back.

## Title screen pages and folders

The title screen Options are the page `title_options` and its folders.

* A title page is `title_options` or a page whose id starts with `title_`. Do not use such an id for a page of the L3+R3 menu.
* A folder is a `category` row with `opens` set to a `title_*` page and no `handler`. Folders nest.
* A title page never opens another kind of page, and the port menu never opens a title page. The first page of the file is never a title page.
* A title page takes: `back`, folder rows, setting rows (a value row with an ini key), the actions `keys`, `rumble_test`, `hw_test` and `max_level`, and the cheat rows (every `cheat_*` key except `cheat_character` and `cheat_skip_prologue`). Some of these are denied as defaults; they are allowed here all the same.
* A cheat switch is a key of `sotn.ini`: it stays on after a restart until it is turned off. A saved game keeps what a cheat gave.
* A title page takes no other row of the DEVELOPER page or its submenus, no denied key, no `debug_audio_haptic`, no other action (teleport, restart, exit) and no `cheat_character`.
* The same setting row can sit on a title page and on a page of the port menu. Its translation is keyed by row id, so a new name shows in both places.
* `"folders": 1` on the page `title_options` tells the editor that this file already knows folders. The game ignores the key.

The built-in layout:

```
title_options
  language
  title_image          scale, aspect, fullscreen (PC), hd_textures, dithering, sharp_3d, movie_filter, hd_movies, menu_fill_screen
  title_sound          voice_set, music_source, music_volume, sfx_volume, audio_balance, audio_swap_lr, hw_test
  title_controls       key_bindings, button_marks, menu_confirm, stick_dpad, stick_dead, look_stick_range_px, rumble, rumble_test, background_input (PC)
  title_improvements   skip_prologue, prologue_fast_forward, dialogue_skip, no_pause, skip_cd_rooms, warp_map, minimap, easy_spells, bestiary
  title_cheats         the five folders below
    title_cheat_god        cheat_refill, cheat_hp, cheat_mp, cheat_hearts, cheat_invincible
    title_cheat_stats      cheat_stats, cheat_str, cheat_con, cheat_int, cheat_luck
    title_cheat_level      cheat_max_level, cheat_alucard_level, cheat_familiar_level
    title_cheat_mult       cheat_gold_mult, cheat_exp_mult, cheat_familiar_exp_mult
    title_cheat_items_map  cheat_items, map_100, cheat_walls
```

The editor upgrades an older file. A file with no `title_options` gets the built-in page and folders. A file with the old flat list that was not changed gets the built-in layout. A changed flat list stays, and the folders add only the rows it does not have.

## Title screen fonts

The optional top-level key `title_fonts` picks the fonts of the title screen menu.

```json
"title_fonts": { "names": "gothic", "values": "gothic", "description": "serif" }
```

| Key | Text | Default |
|-----|------|---------|
| `names` | the main menu entry, the heading and the row names | `gothic` |
| `values` | the values of the rows | `gothic` |
| `description` | the description at the bottom, and the cheat warning | `serif` |

* `gothic` is the title menu font, in capitals.
* `serif` is the game font of item descriptions (8x11 cells), in `en`, `es` and `uk`.
* A missing key or an unknown value gives the default.
* A long description wraps to two lines.
* The pixel font of the port menu is not a choice: it has ASCII only.

The editor has three lists for these fonts above the title screen rows.

## Translation file

A translation file changes the labels and help lines without a rebuild.
It is a second JSON file, `lang/<xx>/menu.json` (`uk`, `es` or `en`, the language of this run), next to the program, in the same folder as `menu.json`.
It is a flat object of strings: a row id is the label, `<row id>.help` is the help line.
A category row (`cat_display`) is a row with its own id, so it has its own key, and a page id that is also a row id (`language`) cannot mix them up.
The file is UTF-8, written as plain letters (or `\uXXXX` escapes).

```json
{
 "cat_display": "Зображення",
 "cat_display.help": "Масштаб, формат, вікно та текстури.",
 "scale": "Масштаб",
 "scale.help": "Розмір пікселя картинки. Макс. заповнює екран.",
 "back": "Назад"
}
```

The text of a label, from the first that exists:

1. the translation file (`<row id>`, `<row id>.help`)
2. the `word` of the row, from the language pack (`Lang_Port`; `tools/lang/uk/ua_port.json`, `tools/lang/es/es_port.json`)
3. the English `label` of the layout

The same for the help line (`help_word`, `help`).
A row with no entry in the file shows what it showed before, so a file can hold one row or all of them.
The value words (ON, OFF, AUTO, MAX, OK, BACK, RESTART, the names of the choices) are not in this file: they stay words of the language pack.

How a text is coded when the file is read:

| Run | Result |
|-----|--------|
| uk, es | Font cell codes of the serif menu font, made with `cmap.bin` of the language pack (below). Case is kept. A letter with no cell is dropped. |
| en | ASCII for the 5x7 font, case kept. Any other character is dropped. |
| uk, es with no `cmap.bin` (an old es pack) | ASCII only, as the English labels are drawn. |

The program logs one line with the characters it dropped (`no font cell for U+00E9`).
A text must fit one menu line: at most 62 characters after coding (the longest help line also at most 62; a help line wider than the screen goes on two lines).
Use `tools/lang/menu_lang.py width` to see which rows fit the box.

`cmap.bin` is a file of the language pack: every code point the menu font can draw and its cell code. It is made by `tools/lang/sotn_lang.py pack` from the tables that encode the words of `ua_port.json`, so a letter has the same cell in the pack and in this file.
The uk pack is compiled into the program, so `cmap.bin` is inside it and a loose `lang/uk/menu.json` works with no other file.
The es pack is the files of `lang/es/` (`cmap.bin` among them).

### Checks and limits

| Limit | Value |
|-------|-------|
| File size | 64 KiB |
| JSON tokens | 1200 |
| Entries | 448 |
| Key | id of 39 characters at most (letters, digits, `_`), then `.help` for a help line |
| Text | 512 bytes in the file, 62 characters after coding |

Whole file ignored, one log line, and the words of the language pack show: too big, not UTF-8 (a stray byte, an overlong form, a surrogate, a cut sequence), a zero byte, not JSON, not an object, too many tokens, not a plain file (a folder, a FIFO).
One entry skipped, one log line, the rest stays: a duplicate key (the first stays), a bad key, a value that is not a string, a bad `\u` escape or lone surrogate, a control character, an empty text, a text that does not fit.
A key that no row has is ignored with one line.
A missing file is normal and logs nothing.

The program reads the file together with `menu.json`: when the menu opens and the size or the modification time of either file changed.
`--menu-lang <file>` reads another file (tests).

`tools/lang/uk/menu.json` and `tools/lang/es/menu.json` are examples made by `menu_lang.py export`.
They hold the words the game shows today, so a copy in `lang/uk/` or `lang/es/` changes nothing.
Change a word and the row changes at the next menu open.

```
python3 tools/lang/menu_lang.py export uk -o tools/lang/uk/menu.json
python3 tools/lang/menu_lang.py width --lang uk --translation lang/uk/menu.json
```

## Width check

`tools/lang/menu_lang.py width` checks that every row fits the box without a program build.
For each row it adds the width of the label to the width of the widest value the row can show and compares the sum with the budget: 232 px, or 226 px on a page with more than 11 rows (a scroll bar).
A letter is 6 px under en and 8 px under uk and es, a button mark 12 px.
A value that does not fit first loses the two spaces inside its arrows and the gap before it, as the menu does.
A row that is still too wide scrolls while it is selected; a row that is not selected is cut at the box edge.

```
python3 tools/lang/menu_lang.py width                      # en, uk and es, PC and Switch rows
python3 tools/lang/menu_lang.py width --lang uk --menu menu.json --translation lang/uk/menu.json
python3 tools/lang/menu_lang.py width --known tools/lang/menu_width_known.txt
```

The words come from the port json files, the values from a table in the tool that mirrors the `Val*` functions of `src/pc/port_menu.c`, the ini limits from `src/pc/ini_keys.h`.
`--dump` checks the tool against the baselines of the `menu_dump` test (label widths, and that the value shown is one the tool lists).
`tools/lang/menu_width_known.txt` lists the rows of the shipped menu that are too wide today (the RESTART and NEXT STAGE words after a change; es `button_marks` with "Auto: NINTENDO"). The test `menu_width` fails for any other row.
Exit code 1: a row is over the budget and not known.

## Menu editor

`tools/menu_editor/menu_editor.html` is a page that edits `menu.json` (and a translation file) with the mouse.
It is one file: no network, no other file. Open it from disk in Chrome or Edge. A copy lies next to `sotn.exe` (`play\win\menu_editor.html`).

* The page opens with the built-in layout and the shipped translations (`tools/lang/uk/menu.json`, `tools/lang/es/menu.json`). The EN / UK / ES switch at the top picks the language of the tree, of a rename and of the preview. Files (open `menu.json`, a translation, downloads) are under "Advanced: files".
* "How it looks in the game": a canvas that draws the selected page as `DrawMain` and `Box` of `port_menu.c` do, with the 5x7 font of `port_menu.c`, the serif cells and `cmap.bin` of the uk and es packs (kept in `tools/menu_editor/preview_font.json`; `build_page.py --fonts <built tree>` writes it again) and the face button marks of `buttons.c`. PC or Switch rows, 4:3 or 16:9, the scroll bar past 11 rows, the yellow selected row, the help under the box. Values are those of a first run: toggle, number and choice values come from the ini defaults, values that C draws (a handler) from the `menu_dump` baselines. A red frame marks a row that is wider than the box with its widest value (the rule of `menu_lang.py width`). A click on a row selects it in the tree; a click on the selected row opens its page (BACK goes back). Test `menu_editor_preview` checks the model against every `menu_dump` baseline.
* The tree shows the top page; a category row opens as a node with the rows of its page. Each row shows its label, type, ini key, handler and platform.
* "Options on the title screen" (the first section) edits the title pages (above). Open a folder with its arrow. Each folder has "Add an option..." and "New folder...". "Move to..." (or `M`, or a drag) moves a row to another folder; a drop on the middle of a folder row puts a folder inside it. Up and down buttons reorder. "Remove" takes a setting off that page only. "Delete folder" removes a folder with the folders in it, built-in ones too; the settings stay in the port menu, and Undo brings the folder back. The preview shows the folder of the selected row; tap a folder to go in and BACK to go out. A rename changes a setting everywhere, because the translation is keyed by row id.
* Rename: double-click or `F2` (help line: `Shift+F2`). EN changes the layout (English `label`), UK and ES change that translation (`lang/<xx>/menu.json`). A layout label is plain ASCII, in sentence case.
* Move: drag a row (a line shows where it lands) or use `Alt+Up`, `Alt+Down`, the "Move to..." button, or `M`. A category row can sit in any page, but not inside the menu it opens. A move to a page that has the row already only takes it off the page it comes from. The editor takes 100% MAP (`map_100`) off DEVELOPER in older work: it is on the CHEATS page ITEMS AND MAP only.
* New menu ("New menu..."): a name and a help line in EN, UK and ES, and the page it goes into. It makes a page with a BACK row and a category row `menu_<page>` that opens it. Move rows into it with "Move to...". An empty one has a "Delete" button. Built-in menus of the port menu cannot be deleted.
* A menu saved before CHEATS was a page (browser, cloud or file) gets that page and its rows when it opens; the other edits stay.
* Hide: the eye button or `Delete`. A hidden row goes to the Hidden bin; drag it back or press its eye.
* Add a row for an existing ini key or an action ("Add row..."). Only a row that is not in the built-in layout can be deleted.
* Defaults (the section "Defaults" below): every row with an ini key (or the key of its custom handler) shows a "Default" line with a control of the key type: a switch for 0/1, a number field with the limits (and the extra word, `max` of `scale`), a list of the names (and `auto`, `right`, `bottom` where the key takes them). "same for PC and Switch" by default; "Split PC / Switch" gives the platforms their own values. The built-in value is shown grey; a changed value is framed and has "Reset to built-in". A balance rule row has no ini key of its own: its "Default" is a list PS1 / Saturn, saved as one bit of `balance_toggles` (-1 again when all rules match the set). A new default of `balance_set` drops `balance_toggles`, as picking a set in the game does. CHARACTER (`cheat_character`) has no default: no `sotn.ini` key a default can set. A denied key (`editor`, `hd_dump`, `auto_recording`, `perf_log`, `cheat_items`, `cheat_map`, `cheat_max_level`), text and binding keys show a lock with the reason. The tab "All defaults" lists the 64 keys of `ini_defaults.json` by area, with a search, also the keys that have no row. The preview draws the default of the platform it shows (a value C draws, for example `scale`, as the plain word). The file gets `all` for a value equal on both platforms, `pc` and `switch` for the others, no value equal to the built-in one, keys in the order of `ini_defaults.json`. Opening a file drops (with a note) an entry the game would skip. The summary shows "defaults changed: N".
* Undo and redo (`Ctrl+Z`, `Ctrl+Y`). The work is kept in the browser, so a reload does not lose it. "Reset to default" asks first; it also takes back the defaults.
* Checks run all the time with the rules of this document and of the loader: limits (nesting too), unique ids, ASCII, `format`, handler and ini names, keys that need their custom row, category rows in the top page, a top page with rows on the PC and on the Switch, reachable pages, a way back. Errors stop the download; warnings offer "Save anyway".
* Download `menu.json` and the translations and copy them next to the game ("Use your own menu without a build").

What a hidden row is in the file: it is left out of the `rows` list of every page and stays in the `rows` object. The loader accepts a row that no page lists (it is read, checked and not shown), so the row can come back later. A hidden row still counts for the 192 rows and the 4096 tokens.
The editor does not hide the rows `back` and `close`, the rows that open a page (a row with a handler, such as CHEATS, can be hidden), nor the last row of the top page.
A layout rename changes the English `label` only: under uk and es a row with a `word` shows the port word, so rename such a row with UK or ES picked.
The preview marks rows that are too wide; `tools/lang/menu_lang.py width` stays the exact check (known overflows, other layouts).

The page is made by `tools/menu_editor/build_page.py` from `menu_editor.src.html`. The script inlines `data/menu/menu_default.json`, the menu keys of `src/pc/ini_keys.h`, the handlers of `src/pc/port_menu.c`, `tools/lang/uk/menu.json`, `tools/lang/es/menu.json`, the port words (`ua_port.json`, `es_port.json`), the `menu_dump` baselines, the marks of `src/pc/buttons.c`, `tools/menu_editor/ini_defaults.json` and `tools/menu_editor/preview_font.json` (rewrite that one with `--fonts <built tree>` when the 5x7 font table or a serif pack changes). Run it after a change to one of those files (`python3 tools/menu_editor/build_page.py --copy <game folder>`); the test `menu_editor` of `tools/test/run.py offline` fails when the page is out of date.

An Artifact variant for a tablet (claude.ai page with cloud save through the `db` capability) is made by `python3 tools/menu_editor/build_artifact.py [--out FILE]`. It changes the generated page by text replacement only: the model, page, language and preview scripts stay byte for byte the same (test `menu_editor_artifact`). Save to cloud stores the layout (with its defaults section) and every language in one click; Load from cloud restores them all. On open, a banner offers a cloud save that differs from the page; the page shows the standard menu until you press Load it.

## Defaults

`menu.json` may hold a `defaults` section: the value a setting has when `sotn.ini` does not hold the key.
It lets you change the built-in defaults without a new build. The section is optional; version stays 1.

```json
{
 "version": 1,
 "defaults": {
  "all": {"glitch_ring": 0, "overlay": 0, "aspect": "16:9"},
  "pc": {"scale": "max"},
  "switch": {"rewind": 1, "album_ring_fps": 15}
 },
 "categories": [],
 "rows": {}
}
```

* `all` applies on every platform. `pc` or `switch` applies on that platform and replaces the same key of `all`.
  Another section name is ignored.
* A key is a key of `sotn.ini` (the table `PORT_INI_KEYS` in `src/pc/ini_keys.h`, listed with limits and built-in defaults in `tools/menu_editor/ini_defaults.json`).
* A value is an integer or a string, as `sotn.ini` writes it: a number key takes an integer from its minimum to its maximum (`scale` also takes `max`); a choice key takes one of its names as a string (`"16:9"`, `"saturn"`, `"auto"` where the key has it). A number may also be a string of digits (`"1"`).
  The check is stricter than the ini reader: a number outside the limits and a word that is no name are refused here (the ini reader would clamp or fall back).

With no `menu.json` file, or a broken one, the section of the built-in menu applies (today: `scale` max, `fullscreen`, `minimap` 4x4, `skip_cd_rooms`, `dialogue_skip`).
A user file replaces it: a file with no section gives no defaults.

Layers, the last one wins:

1. the value built into the program (`PORT_INI_KEYS`);
2. the built-in value of the platform (today: `rewind = 0` on the Switch);
3. `defaults.all`, then `defaults.pc` or `defaults.switch` of `menu.json`;
4. `sotn.ini`.

So a default only works for a key that `sotn.ini` does not hold. A `sotn.ini` that the menu or the program wrote holds every key and wins over every default; the keys of an old file that are new in a later build take the default.
When `sotn.ini` is missing, the program writes a new one with the defaults in it.
A change in `menu.json` takes effect at the next start (the file is read before `sotn.ini`), not when the menu opens.
A key that only the program reads at start (for example `rewind`) follows the same rule.

Keys that never take a default (one log line, the entry is skipped):

| Keys | Why |
|------|-----|
| `editor` | It opens the tile editor server on the network without a password. Only `sotn.ini` or `--editor` turn it on. |
| `hd_dump`, `auto_recording` | They write files (pictures, input recordings) with no user action. |
| `cheat_items`, `cheat_map`, `cheat_max_level`, `cheat_alucard_level`, `cheat_familiar_level` | The save keeps what they give. |
| `spawn` and the other text keys | A name or a path is not a setting a layout file should carry. |
| `key_*`, `pad_*` (bindings) | Not a menu setting. |
| `music_files`, `saturn_balance` | Legacy keys the program only reads. |
| a key that is not in the table | Typo or a later version. |

The other cheat keys are allowed.
The cheat switches have three values: 0 off, 1 on, 2 on for this session (saved to `sotn.ini` as 0, so off at the next start). `cheat_character` and `cheat_skip_prologue` are not switches of this kind. The multipliers `cheat_gold_mult`, `cheat_exp_mult` and `cheat_familiar_exp_mult` take the names `x1`, `x2`, `x5` and `x10`.
`voice` takes a default only when the clips of that voice set are there, as with `sotn.ini`.

The section is read alone, early, with the same hardening as the rest of the file: a plain file, at most 64 KiB, the token and depth limits, version 1.
A file that is broken, too big or has a wrong shape (`defaults` or a section that is not an object) gives no defaults at all, with one line:

```
[defaults] menu.json: nested too deep (limit 8), defaults ignored
```

One wrong entry is skipped with one line and the rest stays:

```
[defaults] menu.json: all "editor": denied: it opens the tile editor server without a password, skipped
[defaults] menu.json: all "scale": out of range for this key, skipped
```

The menu parser ignores the `defaults` section. `--dump-menu` shows the values the defaults give (also with `--dump-menu-switch` and `--menu-json <file>`). With no `defaults` section the dumps do not change.
`tools/menu_editor/ini_defaults.json` is made by `python3 tools/pc/gen_ini_defaults.py` from `ini_keys.h` and `ini_keys.c`; the test `ini_defaults_json` fails when it is stale.

## Hard limits

| Limit | Value |
|-------|-------|
| File size | 64 KiB |
| JSON tokens | 4096 |
| Nesting | 8 levels |
| Pages | 32 |
| Rows per page | 32 |
| Rows in the file | 192 |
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
* a page object inside a page, or a `category` row inside the page it opens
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
A `category` row can sit in any page, so menus nest. BACK (or Circle) returns to the page above.
The page `cheats` is an ordinary page. A file with the `cheats` handler and no page `cheats` (an older file) gets the built-in one.
The page `title_options` holds the Options of the title screen. No row of the port menu opens it (such a row is skipped). A file with no such page gets the built-in one. The title screen shows the rows the editor would allow, also from a file edited by hand.

### The title screen menu

START on the title screen opens a menu: GAME START, SOUND TEST (the Music Hall), OPTIONS. `title_menu = 0` in `sotn.ini` turns it off: START then starts at once. It is also off while a recording or a replay runs.

Its art is made from game pictures, so it is not in git. Put these files into `disks/titlemenu/` (git ignores `disks/`), or point `SOTN_TITLEMENU_ART` (CMake variable or environment) at another folder, then build:

```
gothic_font/atlas.png
gothic_font/metrics.json
hd/frame_big.png
hd/arrow_up.png
hd/arrow_down.png
```

`tools/title_menu_gfx.py` packs them into the program (it needs Pillow). Without them the build works and START behaves as before.

In the Music Hall, L and ZL play the previous track, R and ZR the next one (any button focus).

The Music Hall (SOUND TEST) takes its art from the same folder. `tools/music_hall_gfx.py` packs it:

```
musichall_bg_hd.jpg           background, 4:3
hd/musichall_panel.png        player frame (gold), 1344x504
hd/button_frame_small.png     frame of the selected button, 168x168
hd/button_frame_exit.png      Exit frame, 264x192
hd/icon_prev.png, icon_stop.png, icon_play.png, icon_pause.png,
hd/icon_next.png, icon_repeat.png   88x88 at most
```

A missing file comes from the Saturn disc in `disks/saturn/` (`TITLE.PRG`, `TITLE.CHR`, `TITLE.MAP`). Without those it is a plain shape. The build prints the source of each piece (`music hall: PANEL <- owner`).

### `rows`

An object: row id (letters, digits and `_`) to row.

| Key | Meaning |
|-----|---------|
| `type` | `toggle`, `number`, `choice`, `custom`, `action` or `category`. Required. |
| `ini` | A key of `sotn.ini` (the table `PORT_INI_KEYS` in `src/pc/ini_keys.h`). Required for `toggle`, `number` and `choice`. |
| `label` | English label, in sentence case. Required (a `category` row may take it from its page). |
| `word` | Number of the Ukrainian and Spanish label in the port table (`tools/lang/uk/ua_port.json`). `-1` or absent: the English label shows. |
| `help`, `help_word` | The help line of the row, in English and as a port word. |
| `step` | `number`: the step of left and right, 1 to 1000. Default 1. |
| `format` | `number`: the text of the value, with exactly one `%d` (and `%%` if needed). Default `< %d >`. |
| `platform` | `pc`, `switch` or `all` (default). A row of the other platform is hidden. |
| `restart` | `true`: the game reads it once at start. While the value differs from the start value, the help line adds "Needs a restart."; the title Options then restart the game when the player leaves them. Value rows only. |
| `opens` | `category`: the id of the page it opens. |
| `handler` | A named piece of C code, see below. |

Unknown keys are ignored, so a later version can add keys.

Types:

* `toggle`: an ini key with the values 0 and 1 (a choice key with two names too). The row shows ON or OFF, or the text of its value handler. The cheat switches with a third value (2) show ON, OFF or SESSION.
* `number`: an ini number key. The limits come from the key, not from the file.
* `choice`: an ini key with named values. The row shows the name with a capital first letter, or the text of a value handler.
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
| `confirm`, `look_range`, `minimap_size`, `minimap_look`, `relic_switch`, `rumble`, `rumble_balance`, `jp_cards`, `stitch`, `room_edge`, `easy_spells` | `toggle`, `number`, `choice` | Only the text of the value; the change stays generic. |
| `keys` | `action` | Opens the key bindings page. |
| `cheats` | `action` or `category` | Opens the page in `opens`, else the page `cheats`. |
| `cheat_character` | `custom` | Left and right pick the character, Cross applies it. |
| `teleport` | `action` | Opens the teleport map. Grey with no game. |
| `castle_map` | `action` | PC only: give the row `"platform": "pc"`. Opens the developer castle map (docs/CASTLEMAP.md). Grey with no game. |
| `max_level` | `action` | Alucard and the familiars to level 99. |
| `back`, `close`, `glitch_save`, `rumble_test` | `action` | |
| `hw_test` | `action` | Opens the sound and vibration test page (docs/HWTEST.md). |
| `restart`, `exit` | `action` | Two presses. |

The list is the table `handlers` in `src/pc/port_menu.c`.
The built-in file uses all of them, so it is the best example.
