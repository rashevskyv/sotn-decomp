# From the browser tool to the game

The browser build (docs/WEBDEV.md) changes tiles, entities and settings while
the game runs. Such a change lives until the page reloads. This page says how
a change gets into the game that ships.

There are three channels. Each change uses exactly one of them.

```mermaid
flowchart TD
  E[Edit in the browser page] --> X[Export changes]
  X --> F["research/web/patches/<br>time.json and time-stage.json"]
  F -- "copy as room_patch.json" --> A["(a) Runtime file<br>next to sotn.ini"]
  F -- "review, gen_room_patch.py --add" --> P["data/patches/stage.json<br>in git"]
  P -- "gen_room_patch.py" --> H[src/pc/room_patch_builtin.h]
  H --> B["(b) Built into every build"]
  N[Note of the owner, inbox] --> C["(c) Source change by Claude,<br>normal review"]
```

| Channel | What it carries | Who applies it | When to use |
|---|---|---|---|
| (a) Runtime file `room_patch.json` | tile rows, entity rows | every build, at boot | a test on one machine; a personal change |
| (b) Built-in patch `data/patches/*.json` | tile rows, entity rows | every build, with no file | an approved change for all players |
| (c) Source change | everything else | Claude, from a note | settings defaults, room table, code, text, graphics |

All three are port only. The code is under `PLATFORM_PSYZ` or in `src/pc/`.
The PS1 build never reads a patch, and no channel writes the PS1 data.

## The patch format

Format `sotn-room-patch`, **version 2**. The C reader is
`src/pc/room_patch.c`; the Python check is `validate()` in
`tools/gen_room_patch.py`.

```json
{"format": "sotn-room-patch", "version": 2, "name": "NO1",
 "tiles": [[1, 10, 0, 10, 22, 1186, 1167]],
 "entities": [[1, 10, 0, 1, 20481, 192, 303, 222, 283]]}
```

- `version`: 2. Version 1 had tile rows only; its `entities` held objects that
  no build read. A build skips them. The Python check refuses version 1.
- `name`: the stage name. Only a per-stage file has it (`data/patches/`).
- A `tiles` row: `[stage, layer, bg, tx, ty, tile, was]`. The cell changes only
  when it holds `was`.
- An `entities` row: `[stage, layer, op, id, params, x, y, nx, ny]`.

| `op` | Meaning |
|---|---|
| 0 | Move the entry `(id, params, x, y)` of the room's entity list to `nx, ny`. |
| 1 | Add a copy of that entry at `nx, ny`. |
| 2 | Delete that entry (`nx, ny` are 0). |

`stage` is the stage number, `layer` the room layer number
(`webdev.state().layer`). All places are room pixels.

### How entity rows apply

The game makes an entity from a list entry when the view comes near it. So a
row changes the list, not a live entity. `InitRoomEntities`
(`src/st/create_entity.h`) calls `RoomPatch_Layouts` at each room load. A room
with rows gets a changed copy of its two lists (sorted by x and by y). The
stock lists are never written. A room with no rows keeps its own lists, so its
behaviour is the stock behaviour.

Checks (a row that fails one is left out, the other rows apply):

- Number ranges at read time: places 0 to 32767, `id` 1 to 1023, `params` 0 to
  65535, `op` 0 to 2. At most 1024 rows from a file.
- The entry `(id, params, x, y)` must be in the list. This is the same guard
  as `was` of a tile row: a row made for other room data does nothing.
- `nx, ny` must be inside the room.
- A copy uses the entity id of an entry that the room already has. So a row
  cannot name an entity that the stage does not have.
- A copy needs a free entity slot with three free slots after it (for the
  parts of the entity), and the list holds at most 510 entries.
- A stitched room (`room_stitch`) and a room with a table of random lists take
  no rows.

The result depends only on the rows and their order. `RoomPatch_Hash` covers
all rows in use, so a replay made with other rows does not match.

### Two tables

The built-in rows apply first. The rows of `room_patch.json` (or of the page)
apply after them. The keys of the second table (`was`; `id, params, x, y`)
mean the room after the built-in rows.

`sotn.ini` key `room_patch_builtin` (default 1): 0 turns the built-in rows
off. The file `room_patch.json` applies in both cases. The build reads the
key once at start: the built-in tiles are written into the loaded layer, so
a change at run time (`ini.set`, the port menu) acts after a restart.

An export names the built-in rows it was made on: `"base"` is a number (0:
none). `gen_room_patch.py --add` takes a file only when its `"base"` is the
number of the rows now in `data/patches/`; else it says so and changes
nothing. Export again from a build of the current patches.

## Channel (a): the runtime file

1. Press **Export changes** in the Tiles tab (or `webdev.patch.export()`).
2. The dev server writes
   `D:\git\dev\sotn-native\research\web\patches\<time>.json` (all rows).
3. Copy that file as `room_patch.json` into the folder of `sotn.ini`
   (Switch: `sdmc:/switch/sotn-native/`).

The file is read once at boot. Tile rows show when the room loads. Entity rows
also show when the room loads.

## Channel (b): the built-in patch

The export also writes one file for each stage:
`D:\git\dev\sotn-native\research\web\patches\<time>-<stage>.json`. The dev
server checks each patch and writes into that folder only. It never writes
into the repository.

Review steps (a person or Claude, never the page):

1. Read the per-stage file. Check each row against the list below.
2. `python3 tools/gen_room_patch.py --add <file>`. This puts the rows into
   `data/patches/<stage>.json`. Rows that were made on top of built-in rows
   become rows of the stock room, one row for one cell or entry.
3. `python3 tools/gen_room_patch.py`. This writes
   `src/pc/room_patch_builtin.h`.
4. `python3 tools/test/run.py offline -k room_patch`. The test fails when the
   header is old or a patch file is bad.
5. Commit `data/patches/<stage>.json` and the header together. The owner
   checks the room in the game before a release.

### Safe to bake

- A tile row of a room layer (foreground or first background layer).
- A move of an entity entry inside its room.
- A copy of an entry that the room has.
- A delete of an entry that nothing else needs (a candle, an enemy).

### Do not bake

- Anything in `src/st/`, `assets/` or `disks/`: the PS1-matching data. A patch
  never edits these files; a change there is channel (c) and needs
  `PLATFORM_PSYZ`.
- A delete or move of an entry that the game needs to go on: a door, a boss,
  a relic, a save room, a trigger, an entry with a "made once" flag.
- A row for a room that a cutscene or a replay check depends on.
- A change of the room table or of room sizes. The page shows the room table
  read-only; such a change is channel (c).
- A row for a stitched room.
- An entity that `webdev.ent.spawn` made. It has no list entry, so the page
  keeps no row for it.

A built-in patch changes the replay fingerprint. Old recordings stop matching
on the first build that has a new row.

## Channel (c): source changes from notes

The owner writes a note in the page (Annotate, docs/WEBDEV.md). Claude reads
the inbox `D:\git\dev\sotn-native\research\web\inbox\`, tries the change
through the bridge, and then makes the change in the source. Use this channel
for:

- a setting default (`src/pc/ini_keys.h`) or a menu row;
- behaviour of an entity or of a room (code under `PLATFORM_PSYZ`);
- the room table, text, graphics, sound.

The change goes through the normal pipeline: a branch, a review, a build.

## What the page records

| Edit in the page | Row | Note |
|---|---|---|
| `tile.set`, Paint | tile row | shows at once |
| `ent.move` | op 0 | the entry moves to where the entity was put |
| `ent.clone` | op 1 | |
| `ent.delete` | op 2 | |
| `undo()` | takes the row back | tile, move, clone; not `ent.delete` (it has no undo); no undo of an entity edit from before a room reload |
| `ent.spawn` | none | live only |
| `ini.set` | none | channel (c) for a new default |

A row is kept only for an entity that a list entry made. An entity that
another entity made (a bone, a drop) is live only. An entity edit moves the
live entity at once; the list changes at the next load of the room
(`webdev.reloadRoom()`). `patch.get().entities` shows the rows.

## Files

| File | Use |
|---|---|
| `src/pc/room_patch.c` | reader, tile and entity rows, hash, `"base"` |
| `src/pc/room_patch_builtin.h` | generated built-in rows |
| `tools/gen_room_patch.py` | check, `--add`, header |
| `data/patches/` | approved patches, one per stage |
| `src/st/create_entity.h` | the two port hooks |
| `src/pc/web_bridge.c`, `web/webdev.js` | the page side |
| `tools/web/serve.py` | `POST /patch`: check and save |
| `src/pc/room_patch_test.c`, `tools/test/run.py` | tests `room_patch`, `room_patch_gen`, `web_serve` |

## Limits

- A copy gets no "made once" flag: it comes back each time the room loads.
- The slot of a copy is free in the list. An entity that takes more than
  three slots after its own for its parts can meet it.
- The page keeps a move of a walking enemy as a move of its start place to
  the place where the enemy was dropped. `undo()` of such a move keeps a row
  that moves the start place to where the enemy stood before the move.
- After `patch.load()` or `patch.clear()` the page keeps no entity row until
  the room loads again (`webdev.reloadRoom()`).
- `room_patch.json` applies on top of the built-in rows. It does not replace
  them. A row of an old file stops applying when a later build gets a
  built-in row for the same cell or entry: its key (`was`; `x, y`) then
  matches nothing. Set `room_patch_builtin` to 0 (and restart) to use such a file.
