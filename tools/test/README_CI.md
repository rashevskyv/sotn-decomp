# Background regression runner

`tools/test/watch.py` (stdlib only) runs the offline suite (`tools/test/run.py offline`)
on every new branch tip and tells you what broke compared with `switch`.

## What it does

Every 5 minutes (`--interval`):

1. It lists all local branches and all detached worktree heads (`git for-each-ref`, `git worktree list`).
2. A tip it has not tested yet is checked out into one scratch worktree, `~/sotn/ci-scratch`
   (reused, `git checkout -f --detach`). No other checkout is touched.
   `assets` and `tools/psyz` are symlinks to the main checkout (they are not in git).
3. The suite runs there. Host tests compile their own binaries in a temp folder, so there is no extra rebuild.
4. The result is compared with the last run of `switch` (the base). A test that fails here and did not fail
   in the base is a NEW failure.
5. Reports go to `~/sotn/ci-reports`.

Order: `switch` first, then the newest tips. At most 4 new tips per round (`--max-per-round`), the rest wait.
A branch on the same commit as a tested branch reuses that result.

Limits:

- One core: CPU affinity to one core, `nice -n 19`, `MAKEFLAGS=-j1`.
- Heavy builds first: if `~/sotn/.heavy.lock` is held, the round is skipped (the lock is only tested, never waited for).
- STOP: the file `~/sotn/ci-reports/STOP` ends the watcher, also in the middle of a suite run.
- Game binary (`build/linux-static/sotn`, used by the `menu_*` tests): only if `~/sotn/ci-scratch/build/linux-static/build.ninja`
  exists (configure it once by hand), only if `src include CMakeLists.txt cmake` changed since the last build, and only if
  `flock -n ~/sotn/.heavy.lock` succeeds (the lock is held during the build, `-j1`, `nice 19`).
  If the lock is busy, that branch waits for the next round. Without a configured build dir those tests print SKIP.
  Today the scratch folder has no build dir, so the 11 SKIP tests are the game-binary and local-data ones.

## Start and stop

```sh
cd ~/sotn/sotn-ci            # or any checkout that has tools/test/watch.py
rm -f ~/sotn/ci-reports/STOP
mkdir -p ~/sotn/ci-reports
nohup setsid python3 tools/test/watch.py >> ~/sotn/ci-reports/watch.log 2>&1 < /dev/null &
cat ~/sotn/ci-reports/watch.pid     # the pid; the watcher removes the file when it ends
tail -f ~/sotn/ci-reports/watch.log

touch ~/sotn/ci-reports/STOP        # stop (within 2 s), or: kill $(cat ~/sotn/ci-reports/watch.pid)
```

The watcher refuses to start while `STOP` exists or while the pid in `watch.pid` is alive.
One round only: `python3 tools/test/watch.py --once`. One branch only: `--branch NAME` (repeat for more).
Other options: `--interval MIN`, `--timeout SEC` (one suite run, default 1800), `--reports DIR`, `--scratch DIR`.
The watcher runs `tools/test/run.py` of the branch under test, so a branch is tested with its own tests.

## Reading reports

- `~/sotn/ci-reports/latest.md`: one row per branch (tip, pass / fail / skip, NEW failures), then the log tail of every NEW failure.
  Start here.
- `~/sotn/ci-reports/<branch>-<hash9>.md`: one tip. NEW failures and the failures that are also in the base, with log tails; the SKIP reasons.
- `~/sotn/ci-reports/<branch>-<hash9>.json`: the same as data (`tests.<name>.status/detail`, `new_failures`, `fixed`, `counts`, `game_binary`).
- `~/sotn/ci-reports/state.json`: tested hashes and the base result. Delete it to test every tip again.
- `~/sotn/ci-reports/watch.log`: what the watcher did.

Pseudo tests: `_suite` = run.py crashed, timed out or printed nothing; `_game_build` = the game binary did not build.
Uncommitted work in a worktree is not tested, only commits.

## Tests added with it

- `edge_fill_rows` (`src/pc/edge_fill_test.c`): classes valid, every key unique (no two rows for one band), every row found by `EdgeFill_Class`.
- `rumble_tables` (`src/pc/rumble_table_test.c`): every texture byte decodes, tap trains fit their 64 frame mask, hum mode ignores textures,
  every sound ends by itself.
- `room_stitch` (`src/pc/room_stitch_test.c`): the pair scan on `assets/st` and the `stitch_pairs.json` parser, including truncated,
  huge, duplicate, wrong-type and random damaged texts (built with ASan and UBSan when the compiler has them).
