# Developer castle map

A tool for the Windows and Linux builds. It shows every room of both castles. A click on a room puts the player in that room. Use it to look at room fill, the slide transition, stitched rooms and the edge modes without a walk through the castle. The Switch build does not have it.

The map is the teleport map of the port menu (Cheats, Teleport) in a developer mode. The data is the castle table of the game (`g_CastleRooms`, made from `assets/st/*/rooms.json`) and the game's own map picture. The overlays come from the stitch editor's scan (`tools/stitch_editor/candidates.json`) and the edge fill scan (`tools/edge_fill_scan.json`).

## Keys

| Key | Where | Result |
|---|---|---|
| F2 | in the game, or in the port menu | Opens the map. F2 again closes it. |
| Developer, Castle map | port menu (L3+R3) | Opens the map. Works with `dev_keys = 0` too. |
| F5 | in the game | Loads the room again. The player keeps the position and the facing. |
| Shift+F5 | in the game | Loads the stage again, then the room. Use it after a change of `room_stitch`. Not with `room_stitch = 2` (Auto): that mode never reloads a stage, so Shift+F5 shows a note. |
| F1 | on the map | Stage colours on or off. |
| F3 | on the map | Overlays: both, none, stitch pairs only, edge fill only. |
| Tab | on the map | Starts a typed room. Type `no1 10`, then Enter. Tab or Backspace on an empty line leaves. |

The hotkeys (F2, F5, Shift+F5, and F1, F3, Tab on the map) work only with `dev_keys = 1` in `sotn.ini`. The default is 0, so a stray key press cannot reload a room. The menu row needs no key. With `dev_keys = 0` the map has the stage colours and the overlays of the last open, but no typed room, and the key line is hidden.
The hotkeys also stay off while the rewind runs or a replay plays. While a replay records, F5 and every warp of the map refuse with a note: they change the game with no logged pad.

Esc is not used: in a window it closes the game. While you type a room, Tab leaves (the prompt says so).
A function key that the Controls page gives to a button does not work as a hotkey.
F9 is the rewind key, so the map uses F2.

## Mouse

| Action | Result |
|---|---|
| Move | The pointer picks the room. Line 1 shows stage, room number, size in map cells and kind. Line 2 shows the area name or the boss. |
| Click on a room | Warp to that room, at the map cell under the pointer. |
| Wheel | Zoom about the pointer. |
| Drag | Pan. |
| Click on the first text line | Switches normal and inverted castle. |

The gamepad works as on the teleport map: D-pad moves, L1/R1 zoom, west face button switches the castle, confirm warps.

## What the map shows

- Each room in the colour of its stage. A stage and its inverted twin have the same colour.
- Loading rooms (CD corridors) in grey. The hover line says `load`, `save` or `redir`.
- Save rooms and teleporters in the game's own map colours. A pink square marks a boss room.
- The room of the player in white, with a pulse ring when `map_hero_pulse` is on. A blinking pink dot marks the position of the player.
- The room under the pointer in yellow.

Overlays (F3):

| Mark | Meaning |
|---|---|
| Green bar on a seam | The stitch scan (`room_stitch = 2`) merges these two rooms. |
| White bar on a seam | A built-in pair (`room_stitch = 1`). |
| Yellow bar on a seam | The pair merges after its boss is beaten. |
| Red bar on a seam | The pair does not merge (a wall, the entity lists, or the picture does not go on over the seam). |
| Cyan bar inside a room edge | `room_edge = 3` class SEAMLESS for that side and map row. |
| Orange bar inside a room edge | `room_edge = 3` class NEAR. |

With the Saturn files installed, the stages NO0, NO4, NP3, RNO0 and RNO4 use the rows of their `_sat` module.

## The warp

- The warp uses the teleport cheat (`Cheat_Warp`). It keeps HP, MP, equipment and the castle flags. It writes no save.
- The player lands on the nearest floor within one screen of the clicked cell. With no floor found, the player hovers as on the teleport map: the stick moves, jump lands.
- The warp loads the stage and the room on the door path of the game. `room_fill`, `room_edge` and `room_stitch` of `sotn.ini` apply as at a stage door. Walk to the next room to see a room transition.
- A typed room uses the room numbers of the hover line. The stage name is the name on that line (`no1`, `rnz0`, `st15`), upper or lower case.
- The warp turns the item cheat on for the session, as the teleport cheat does.

The map refuses a warp and shows the reason in these cases: no game loaded, a cutscene or a scripted move, a load in progress, the pause menu, a dead player, the prologue, a boss stage (a boss overlay such as BO4, or Dracula's room), a typed room that does not exist, a replay that records or plays. The teleport of the Cheats page still leaves a boss stage.

F5 shows "this room cannot load again now" in these cases: a boss room or a boss stage, a save room, a grab, stone, poison or curse, a transformation (bat, mist, wolf), a cutscene, a room slide in progress.

## Limits

- The overlays show the built-in tables. They do not read `stitch_pairs.json`.
- The overlays show what the scans allow. They do not show which rooms the running game merged.
- A boss that fights inside a castle stage (for example Slogra and Gaibon in NZ0) does not refuse the warp. Only the boss stages do.
- The standing spot is out of the walls, with no water at the body and no spikes on the floor. It looks within one screen. With no such spot the player hovers.
- The Saturn stages (Underground Garden, Cursed Prison) and RNO3 have colours but no overlay rows.
- Stages with no cell on the castle map are not on the map and take no typed room: ST0, DRE, MAD and the boss overlays. BO4 is the exception (`bo4 0`). The boss list of the Cheats page goes to the boss fights.

## Files

| File | Content |
|---|---|
| `src/pc/castle_map.h` | Logic with no game state: typed room, key to character, module of a stage, colours, standing spot. |
| `src/pc/castle_map_table.h` | Generated overlay rows. Run `python3 tools/gen_castle_map.py` after a change of a scan. The script lists the scan rows it cannot place (rooms that the stitch scan has no rectangle for); `--check` fails on a new one that is not in `DROPPED_OK`. |
| `src/pc/castle_map_test.c` | Host test. `python3 tools/test/run.py offline -k castle_map` runs it. |
| `src/pc/port_menu.c` | Drawing and keys (`dev_map`, `DevKeys`). |
| `src/pc/cheats.c` | The landing (`Cheat_WarpStand`), Shift+F5 (`Cheat_ReloadLastStage`) and the boss test (`Cheat_InBossStage`). The landing is not in the Switch build. |
