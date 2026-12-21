# Approved room patches

Each `<stage>.json` file here is built into every build of the port
(`tools/gen_room_patch.py` makes `src/pc/room_patch_builtin.h`).
The rules and the review steps are in `docs/WEBDEV_TRANSFER.md`.

- One file for one stage: `"name": "NO1"` goes into `no1.json`.
- The rows mean the stock room. Add an export of the browser page with
  `python3 tools/gen_room_patch.py --add <file>`, not by hand.
- After a change run `python3 tools/gen_room_patch.py` and
  `python3 tools/test/run.py offline -k room_patch`.
- Port only. The PS1 build never reads these files.
