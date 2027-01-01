# Browser build and the `webdev` bridge

The game runs in a browser tab as WebAssembly. A page around it shows the
settings, the castle map, the tiles and the entities, and changes them while
the game runs. The same functions are a JavaScript API, `webdev`, for an agent
that drives the page with browser tools.

The browser build is a development tool. It is not a release target.

```mermaid
flowchart LR
  subgraph WSL
    S[tools/web/serve.py<br>127.0.0.1:8137]
    B[build/web<br>index.js + index.wasm]
    D[game data, read in place<br>never copied, never in git]
  end
  subgraph Browser tab
    P[web/index.html<br>panel.js]
    W[webdev.js<br>window.webdev]
    G[the game<br>WebAssembly]
  end
  S --> P
  B --> S
  D --> S
  P --> W --> G
  P -- POST /inbox, /patch --> S --> O[research/web/inbox<br>research/web/patches]
```

## Build

One time: the Emscripten SDK, without sudo (1.6 GB).

```sh
git clone https://github.com/emscripten-core/emsdk ~/sotn/emsdk
cd ~/sotn/emsdk && ./emsdk install latest && ./emsdk activate latest
```

Configure and build (build output: `build/web`, about 2.2 GB):

```sh
source ~/sotn/emsdk/emsdk_env.sh
cmake --preset web \
  -DPSYZ_SDL_DIR=$HOME/sotn/sotn-decomp/tools/psyz/external/SDL \
  -DSOTN_CHARSEL_ART=<as in the PC build> -DSOTN_LANG_MEDIA=<as in the PC build>
flock ~/sotn/.heavy.lock ninja -C build/web
```

`PSYZ_SDL_DIR` is needed only where `tools/psyz/external/SDL` is empty (a git
worktree). A full build takes about 10 minutes; a change of one file about
1 minute (the link runs the Asyncify pass).

How the build differs from the PC build:

| Thing | Browser build |
|---|---|
| Overlays (stages, weapons) | Linked into the program (`PSYZ_STATIC_MODULES`). `tools/web/wasm_link.py` does the work of `ld -r` and `objcopy` for wasm objects. |
| Calls with a wrong type | PS1 code calls functions without a prototype. `wasm_link.py` adds an adapter for each direct call (`[sigfix]` in the link log). `-sEMULATE_FUNCTION_POINTER_CASTS` covers calls through pointers. |
| Waiting for a frame | `Web_WaitFrame` (src/pc/web.c) gives the control back to the browser (Asyncify). |
| Game data | Not in the build. The page lists the files; the first `fopen` of a file loads it from the dev server. |
| Threads | None. Music and HD decode threads do not start. |
| Saturn Maria (`USE_SATURN_MARIA`) | Off: that code needs 64-bit pointers. |
| HD texture pack, rewind, FTP server | Off. |
| `sotn.ini`, saves | In memory. A page reload loses them. |

## Start

The dev server reads the game data from a finished PC build:
`~/sotn/sotn-decomp/build/linux-static/data` (set `SOTN_WEB_DATA` for another
folder). It listens on localhost only and refuses a `Host` other than
`127.0.0.1:<port>` / `localhost:<port>`, a POST with a foreign `Origin`, and a POST
without `Content-Type: application/json`. Other settings:

| Variable | Default | Use |
|---|---|---|
| `SOTN_WEB_DATA` | `~/sotn/sotn-decomp/build/linux-static/data` | game data |
| `SOTN_WEB_OUT` | `/mnt/d/git/dev/sotn-native/research/web` | `inbox/` and `patches/` |
| `SOTN_WEB_MAX_MB` | `50` | size cap of each of those two folders (507 when full) |
| `SOTN_WEB_MAX_FILES` | `500` | file cap of each folder |

A PNG of a note is at most 4 MB. Test: `python3 tools/test/run.py offline -k web_serve`.

```sh
python3 tools/web/serve.py 8137      # then open http://localhost:8137/
```

Page address options: `?args=--stage+no1` passes program options (the same
options as the PC program). Without options the game starts at the title.

### For an agent (Claude browser tools)

`D:\git\dev\sotn-native\.claude\launch.json` holds the entry:

```json
{"version": "0.0.1", "configurations": [{
  "name": "sotn-web", "runtimeExecutable": "wsl",
  "runtimeArgs": ["-d", "Ubuntu-24.04", "--", "python3",
                  "/home/xhr/sotn/sotn-web/tools/web/serve.py", "8137"],
  "port": 8137}]}
```

1. `preview_start` with `name: "sotn-web"`. It opens `http://localhost:8137`.
2. `navigate` to `http://localhost:8137/?args=--stage+no1` to start in a stage.
3. Wait about 10 seconds. Then call the bridge with `javascript_tool`.
4. Each `webdev` call returns a Promise. Write `await` in the tool text, or
   wrap the text: `(async () => { ...; return result; })()`.

The Claude browser pane is hidden most of the time. The game still runs
there: the frame wait uses a timer next to `requestAnimationFrame`.

## The bridge: `window.webdev`

Coordinates: **screen px** are PS1 frame pixels (0,0 = top left of the 256x240
frame; the wide view adds columns with x < 0 and x > 255). **Room px** = screen
px + scroll. A **tile** is 16 px: `tx = roomX >> 4`. A **map cell** is one
256x256 screen of the castle map.

| Call | Result |
|---|---|
| `webdev.ready` | Promise: the game reached its first frame. |
| `state()` | Stage, room layer, map cell, room cells, player (room px), scroll, HP, MP, hearts, `canWarp`, frame, cheats. |
| `view()` | Where the picture is: `draw` (game px) and `present` (window px). |
| `castle()` | `{stages: [[id, name]], rooms: [[stage, room, left, top, right, bottom]]}`: the room table of the castle map. |
| `warp(stage, room, cx, cy)` | Warp. `stage`: a name (`"NO1"`) or a number. `room`: the room number of `castle()`. No `cx, cy`: the bottom left cell. Returns `{ok, error}`. |
| `reloadRoom()` | Loads the room again at the same place. |
| `ini.list()` / `ini.get(key)` / `ini.set(key, value)` | Every numeric key of `sotn.ini` with value, range, value names and help. `set` writes the value and saves. The game reads most keys each frame, so the change shows at once (checked: `room_fill`, `aspect`). A key that the port menu applies with its own code (`fullscreen`, `language`) can need a room reload or a restart. `value`: a number or a value name. |
| `cheat(name, on)` | Switches (`on` 0 or 1): `refill`, `invincible`, `walls`, `items`, `map`, `skip_prologue`, `max_level`, `luck`, `hp`, `mp`, `hearts`, `stats`, `str`, `con`, `int`, `alucard_level`, `familiar_level`. Multipliers (`on` 0 to 3 for x1, x2, x5, x10): `gold_mult`, `exp_mult`, `familiar_exp_mult`. `character` takes the character number. |
| `ent.list()` | Live entities: `slot, id, x, y` (screen px), `rx, ry` (room px), `params, hp, step, hit, ...`. |
| `ent.move(slot, x, y)` | Moves an entity (slot 0: the player). Undo: `undo()`. |
| `ent.spawn(id, x, y, params)` | A new stage entity of the loaded stage. Returns the slot, or -1. |
| `ent.clone(slot, x, y)` / `ent.delete(slot)` | A fresh copy of an entity (returns its slot); delete an entity (slots 64 and up). `onEdit` gets `kept`: false means live only (no patch row). |
| `tile.get(bg, tx, ty)` / `tile.set(bg, tx, ty, tile)` | A cell of the room layer. `bg` 0: foreground, 1: first background layer. `set` returns the tile before. The collision follows the tile. |
| `tile.room()` / `tile.gfx()` | The layers with their tile tables, and the tile pixels with all palettes (bytes; formats in src/pc/editor_net.c). |
| `layers()` / `layers({hide: mask})` | The layer list; hide layers. |
| `undo()` | Takes back the last tile or entity edit. 1: done, 0: nothing, -1: the edit is in another room, or an entity edit from before a room reload (dropped). |
| `patch.get()` / `patch.load(p)` / `patch.clear()` / `patch.export()` | The room patch (below). `export` writes a file through the dev server. |
| `pause()` / `resume()` / `step(n)` / `frame(n)` | Pause; run; run `n` frames and stay paused; wait for a frame. |
| `screenshot(scale)` | The picture as a PNG data URL. Works while paused. |
| `pad(seq)` / `press(name, frames)` / `key(code, ms)` | Input: `"0x40:10,0:1"` = pad word : frames; a PS1 button name (`cross`, `start`, `right`, ...); a keyboard key (`"F2"`, `"KeyX"`). |
| `record.start()` / `record.stop()` | Records the pad of each frame. `stop` returns a `pad(seq)` text. |
| `http(method, url, body)` | Any route of the in-game editor server (src/pc/editor_net.c): `/equip`, `/vram.bin`, `/sub`, ... |
| `lightPage()` | Opens the light sliders (`/light`, below) in a new window. |
| `annotations.list()` / `.take()` / `.resolve(id, comment)` | The owner's notes (below). |
| `log` | The program's log lines. |

Calls run between two frames. They also run while the game is paused.

### Worked examples

Each block is the text of one `javascript_tool` call.

**1. Warp to NO1 room 10**

```js
(async () => {
  const r = await webdev.warp('NO1', 10);
  await webdev.frame(webdev.module.sotn.frame + 120);
  const s = await webdev.state();
  return { r, stage: s.name, cell: s.cell, layer: s.layer };
})()
```

`warp` refuses while the game is busy (`state().canWarp` is false, with
`reason`). Wait some frames and try again.

**2. Toggle `room_fill` and take a screenshot**

```js
(async () => {
  const now = await webdev.ini.get('room_fill');
  await webdev.ini.set('room_fill', now ? 0 : 1);
  await webdev.frame(webdev.module.sotn.frame + 30);
  return (await webdev.screenshot(0.5)).length;   // or return the data URL
})()
```

To look at the picture, use the `computer` tool with `action: "screenshot"`.

**3. Move an entity**

```js
(async () => {
  const list = await webdev.ent.list();
  const e = list.find((x) => x.slot >= 64 && x.x > 0 && x.x < 256);
  await webdev.ent.move(e.slot, e.x - 16, e.y);
  return { slot: e.slot, id: e.id, from: [e.x, e.y] };
})()
```

The page draws a line from the old place to the new place and lights the
**Undo edit** button. `await webdev.undo()` moves the entity back.

**4. Swap a tile**

```js
(async () => {
  const s = await webdev.state();
  const tx = (s.player[0] >> 4) + 2, ty = (s.player[1] >> 4) - 2;
  const floor = await webdev.tile.get(0, tx, ty + 3);
  const before = await webdev.tile.set(0, tx, ty, floor);
  return { tx, ty, before, now: floor };
})()
```

**5. Export the patch**

```js
(async () => {
  const r = await webdev.patch.export();
  return { ok: r.ok, file: r.file, stageFiles: r.stageFiles,
    tiles: r.patch.tiles.length, entityRows: r.patch.entities.length };
})()
```

The files land in `D:\git\dev\sotn-native\research\web\patches\`:
`<time>.json` with every row (a `room_patch.json`) and `<time>-<stage>.json`
for each stage (for `tools/gen_room_patch.py --add`). The dev server checks
the format and answers `ok: false` with the fault for a bad patch.

## The light page and `light.txt`

The in-game server (`editor = 1` in `sotn.ini`) serves the light page.
Open `http://<console address>:8080/light` on your computer. In the browser build,
call `webdev.lightPage()`. The page changes the light while the game runs.
The Windows exe has no server (`editor_net.c`), so it has no light page.

- **Map**: the painted castle map. A click on a room moves the game there. The
  wheel zooms, the left button drags. An outline marks a room with its own values.
- **Picture**: the frame of the game before the CRT filter. The page asks for the
  next one only while its tab is visible. A picture can make that frame late.
- **Marks** on the picture show the light sources. A click on a mark opens the
  sliders of its kind and the strength of this one source. Stained glass has no
  marks: its kinds are `rose`, `window` and `hall`.
- A change applies to this room, this stage, all save rooms or the whole game.
- The narrowest value wins: room, then save rooms, then stage, then game.
- The server writes your changes to `light.txt` next to `sotn.ini`.
- The file holds only values that differ from the built-in ones.
- `/light.txt` shows all values. It can replace `data/light/light.txt` in the repository.
- **Без світла** shows the picture without the light. The game does not save this switch.

Each line of `light.txt` is a scope, a name and numbers:

```
*         candle  80 73 18 8 40    # strength radius warm sway flicker
save      room    55 100 60        # darkness power far
09        room    65 95 35         # one stage, hex number
09:21,34  room    70 95 35         # one room: stage, map cell left,top
*         window  67 52 45 28 70   # stained glass: strength length fog slope dust
*         look    59 41 100        # relief shine all, scope * only
09:21,34  at:672,1584  120         # one source of this room, room px: % of its kind
```

`all` is the strength of all light, fires and the save crystal included. A line
with two `look` numbers still works. A room that `room_stitch` joins has another
corner, so its `room` and `at:` lines apply only with the same `room_stitch` value.

The routes of the page:

| Route | Answer |
|---|---|
| `GET /light.json` | the room, the values, the built-in values, the light sources |
| `GET /light/frame` | `s16 {w, h, x, y, stage, left, top, 0}`, then RGB. `x, y`: room px 0,0 in the picture. Each request orders the next picture. 503: no picture yet |
| `GET /light/castle_1.png`, `castle_2.png` | the painted map, 16 px a cell. 404: this build has no picture |
| `POST /light?scope=&what=&v=1,2,3` | a new value. `reset=1` instead of `v`: the built-in value. `save=1`: write `light.txt` |
| `POST /light?at=672,1584&v=120` | the strength of one source, 0 to 200 |

## The room patch file

Format `sotn-room-patch`, version 2. docs/WEBDEV_TRANSFER.md has the full
format and the way of a patch into the game that ships.

```json
{"format": "sotn-room-patch", "version": 2,
 "tiles": [[1, 10, 0, 10, 22, 1186, 1167]],
 "entities": [[1, 10, 0, 1, 20481, 192, 303, 222, 283]]}
```

- A `tiles` row: `[stage, layer, bg, tx, ty, tile, was]`. `stage` is the stage
  number, `layer` the room layer number of `state().layer`, `was` the stock
  tile. A cell that does not hold `was` is left alone.
- An `entities` row: `[stage, layer, op, id, params, x, y, nx, ny]`. `op` 0
  moves the entry `(id, params, x, y)` of the room's entity list to `nx, ny`
  (room px), 1 adds a copy of it there, 2 deletes it.
- **Every build loads `room_patch.json`** from the game's working folder,
  the folder that holds `apron/` (src/pc/room_patch.c), and applies the rows when the room loads. To
  keep a browser edit on one machine, copy the exported file to that name.
- **Every build also carries the approved patches** of `data/patches/`
  (`sotn.ini` key `room_patch_builtin`). The rows of `room_patch.json` and of
  the page apply on top of them. `patch.get()` and the export hold only the
  rows of the page.
- `ent.move`, `ent.clone` and `ent.delete` keep a row for an entity that a
  list entry made. The live entity changes at once; the list changes at the
  next load of the room (`reloadRoom()`). `ent.spawn` keeps no row.
- A stitched room (`room_stitch`) takes no tile edits.
- **Order at room load** (`Apron_OnRoomLayer`, apron.c): first the apron grid is built
  (graphics around the room, never inside it), then the room patch writes the layer
  cells. The two do not overlap: the apron lies outside the layer, the patch inside.
- The file is read once at boot (after the INI), not at the first room. Rows out of
  range (`layer` < 0, tile or `was` over 65535, `tx`/`ty` over 32767) are dropped, at
  most 4096 rows are kept. `webdev.patch.load` first takes back the old patch.
- A replay carries the patch: its rows (tiles and entities, built-in rows included)
  join the mod fingerprint only when there are any, so older recordings keep their hash.
- `webdev.ent.spawn` accepts an id only up to the highest id of a live stage entity
  (the stage tables have no length symbol).
- The apron patch (`apron/<STAGE>.txt`, graphics around a room) is another
  file. `webdev.http('GET', '/patch')` and `POST /patch` read and write it.

## The page

- **Bar**: Pause (Alt+1), Step (Alt+2), Fullscreen, Screenshot, Annotate
  (Alt+3), Undo edit, Panel. The game keeps its own keys, the F keys included.
- **Settings**: every numeric `sotn.ini` key, in the groups of the port menu
  pages (see "The Settings tab" below).
- **Map**: the castle map of the room table. Click a cell to warp. The wheel
  zooms about the pointer, a drag moves the map, the buttons − and + zoom
  about the centre, **Fit** shows the whole castle. The view stays for the
  browser tab (`sessionStorage`). `webdev.mapView.get()` reads it. The F2
  map of the game takes the wheel too (checked in the browser build).
- **Tiles**: the tile set of the room. Choose a tile, press Paint, draw on the
  game picture. Pick takes a tile from the picture. Export changes writes the
  patch file.
- **Entities**: the live list. Select a row; Move, Clone, Delete, Spawn.
- **Pad**: the controller status, the controller cursor and the input recorder.
- Keyboard and controller go to the game as in the PC build. Click the
  picture first.

### The Settings tab

| Part | What it does |
|---|---|
| Groups | The pages of the port menu in its order: Display, Language and sound, Controls, Improvements, Cheats, Developer and the pages below it. A key with no menu page is in the group that `web/settings_hints.json` names, or in **Other**. Click a group title to fold it. Developer groups start folded and have a mark. |
| Row | Label, key name, control, value, default, **reset**, one hint. A toggle for a 0/1 key, a list with the value names, a slider with range, step and unit. |
| Language | `uk` (default) or `en`. The choice stays in `localStorage`. |
| Search | Reads the key, both labels and both hints. |
| Reload mark | `room`: the key acts after a room reload; the row has the button. `stage`: at the next stage load. `start`: at the next start (the page loses `sotn.ini` at a reload, so the key does not act here). Marked: the menu rows with `restart`, and the keys whose description in `src/pc/ini_keys.h` says so (`web/settings_hints.json`). |
| Default | The value at page load. The page starts with no `sotn.ini`. |

The data is `web/settings_data.json`. `node tools/web/gen_settings.js` makes it
from `src/pc/ini_keys.h` (keys, English hints), `data/menu/menu_default.json`
(pages, rows, steps), `tools/lang/uk/menu.json` and `ua_port.json` (Ukrainian)
and `web/settings_hints.json` (hand-kept labels and hints of the keys with no
menu row). After a change of a key or a menu row, run the generator. The test
`python3 tools/test/run.py offline -k web_panel` fails when the file is stale,
when a key is in no group, or when a label or a hint is missing.

### Controller

The game reads the controller through SDL, as the PC build does (the same
button map, `sotn.ini` bindings). The **Pad** tab shows what each layer sees:

| Line | Source |
|---|---|
| `#0 <name> [standard, 17 buttons] down: 0 14 axes: …` | The browser (`navigator.getGamepads()`, before the page filter). |
| `SDL: connected <name>` | The last SDL line of the log. |
| `Game pad word: 0x40 south` | The PS1 pad word of the frame. The face buttons have the name of their place. |
| `Game: PAUSED, cursor ON` | The page. |

- A browser shows a controller only after a button press while the page has
  the focus. With no controller the tab says so.
- A device with no `standard` mapping and fewer than 6 axes made SDL read L2
  and R2 as held (test devices with 4 to 12 buttons). The page gives such a
  device to SDL with 6 axes at rest; then the pad word is clean.
- The Pause button of the bar lights for every pause, also for a pause by
  the controller cursor.
- Checked with a script device only (`webdev.rawPads = () => [device]`, then a
  `gamepadconnected` event). No real controller was used.

The developer castle map (F2 in the game, see docs/CASTLEMAP.md; merged in
switch 0.8.308) is the teleport map of the port menu in a developer mode. It
is game code: it is in the browser build with no extra work. It needs the ini
key `dev_keys` = 1 (`await webdev.ini.set('dev_keys', 1)`); then
`await webdev.key('F2')` opens it. Key events reach the game by their
`KeyboardEvent.code` (checked with `KeyX`, `ArrowRight`, `Enter`). The Map tab
and that map read the same room list (`g_CastleRooms`) and warp with the same
function (`Cheat_Warp`).

## Notes from the owner to Claude

```mermaid
sequenceDiagram
  participant O as Owner
  participant P as Page
  participant S as serve.py
  participant C as Claude
  O->>P: Annotate (Alt+3), mark a place, type a note, Send
  P->>S: POST /inbox {json, png}
  S->>S: research/web/inbox/<time>.json + .png
  C->>P: webdev.annotations.take()
  C->>P: webdev.ent.move / tile.set / ini.set ...
  P->>O: highlight of the change, Undo edit
  C->>P: webdev.annotations.resolve(id, "what I did")
  P->>O: green pin, the answer in the Notes tab
```

1. The owner presses **Annotate** (Alt+3, or the pad button of the Pad tab).
   A click marks a spot. A drag draws a freehand line. With Shift, or the box
   in the Notes tab, a drag draws a rectangle.
2. The game pauses. The page shows what is under the mark. The owner types the
   note (the microphone button dictates in Ukrainian where the browser has
   speech recognition) and presses **Send**.
3. The note is saved in
   `D:\git\dev\sotn-native\research\web\inbox\<time>.json` with the picture
   `<time>.png` (the game picture with the mark, cut around it). A numbered pin
   stays on the picture at that place of the room.

A note holds: `id`, `status` (`open` or `done`), `note`, `stage`, `name`,
`layer`, `mapCell`, `roomCells`, `player`, `scroll`, `mark` (`kind`, `screen`
box, `room` centre, `roomBox`), `tile` (`tx, ty`, `fg` and `bg` tile, `box` of
tiles), `entities` under the mark (as `ent.list()`), `settings` (every
`sotn.ini` key), `file`.

How an agent works with the notes:

```js
// 1. read the new notes (each note is handed out one time)
await webdev.annotations.take()
// 2. look at the picture of a note: Read
//    D:\git\dev\sotn-native\research\web\inbox\<file>.png
// 3. make the change through the bridge; the page highlights it
await webdev.ent.move(65, 176, 55)
// 4. answer; the pin turns green and the owner reads the answer
await webdev.annotations.resolve(1, 'Moved the candle 16 px left.')
```

Without a page, read the `.json` files of the inbox folder directly. A change
that must stay goes into the source or into a patch file; the bridge change
lives until the page reloads. docs/WEBDEV_TRANSFER.md names the channel for
each kind of change.

**Controller cursor** (Pad tab): the toggle (default: buttons 8 and 9, the
two small middle buttons, pressed together) shows a pointer and pauses the
game; the bar says so. One button as the toggle (it was the left stick press)
paused the game by accident, also with the port menu buttons (both stick
presses). The game also gets the two toggle buttons for some frames. The
left stick moves the pointer,
the south button clicks, the north button turns Annotate on. The button
numbers are settings of the Pad tab.

## Limits

- No sound check was made by ear. The audio device opens (`driver emscripten`).
- Music is off: the page starts the game with no disc image (`--disk`), so the XA read finds no track (`no track found for sector` in the log).
- `ent.spawn` starts an entity through the stage's update table. An id that
  needs data from the room layout can misbehave.
- The bg layer paint assumes that the bg layer scrolls with the fg layer.
- Saves and `sotn.ini` are lost at a page reload.
- The room table itself is read-only (`castle()`); `ini.set` and `ent.delete`
  have no undo.
- The log shows one `KernelInit` error at the start: the build has no threads.
  It is harmless.
- The old editor pages (`/editor/`, tools/editor) are served, but their
  requests are not wired to the bridge. `webdev.http` reaches the same routes.
