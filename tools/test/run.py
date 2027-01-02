#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Test runner of the port (docs/TESTING.md). Plain asserts, no framework.

usage: run.py offline [--textures <dir>] [-k <text>]
  offline     level 1: needs only this repository
  --textures  a folder with uk/, en/, common/ (for example <game>/data/textures) for the HD tests
  -k          run only the tests whose name holds <text>
Levels "game" and "build" are PLANNED (docs/TESTING.md).
Each test prints PASS, FAIL or SKIP. Exit code 1 if a test fails.
"""
import glob
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
UK = os.path.join(REPO, "tools", "lang", "uk")
sys.path.insert(0, os.path.join(REPO, "tools", "lang"))
sys.dont_write_bytecode = True

DLG_LINE_CELLS = 24  # sotn_lang.py DLG_LINE_CELLS: the dialogue line sprite is 192 px wide
# ua.json boxes with no place in places.json: the boss boxes of bo2 and bo6, still stock (open).
# A new box without a place must fail, so the list is pinned.
UNPLACED = {
    "script 82CD15B8:0", "script 82CD15B8:1", "script 82CD15B8:2", "script 82CD15B8:3",
    "script 82CD15D0:0", "script 82CD15D0:1", "script 82CD15D0:3", "script 82CD15E8:0",
    "script 82D326B4:0", "script 82D326B4:1", "script 82D326B4:2", "script 82D326B4:3",
    "script 82D326CC:0",
}
# the HD loader name (tools/lang/FORMAT.md, "HD pictures")
HD_NAME = re.compile(r"^(?P<free>.+?)__(?P<rect>\d+_\d+_\d+x\d+_(?:4|8|16))_(?P<hash>[0-9a-f]{8})"
                     r"(?:_c(?P<clut>[0-9a-f]{8}))?\.png$")
HD_MAX = 2048
HD_PACK_DIRS = {"tools/lang/textures/uk", "tools/lang/textures/en", "tools/lang/textures/es",
                "tools/lang/textures/common"}
NO_GIT_EXT = (".pcm", ".mp3", ".flac", ".at3", ".at9", ".wav", ".ogg", ".xa")
NO_GIT_NAMES = ("art.bin", "ps1vram_uk.bin")


class Skip(Exception):
    pass


def load(name):
    with open(os.path.join(UK, name), encoding="utf-8") as f:
        return json.load(f)


def sh(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, timeout=300, **kw)


# ---------------------------------------------------------------- level 1

# The game sources build with these off (CMakeLists.txt); GCC 14 makes them errors.
GAME_CFLAGS = ("-Wno-implicit-function-declaration", "-Wno-incompatible-pointer-types",
               "-Wno-int-conversion", "-Wno-return-mismatch")


def t_lang_selftest(_o):
    r = sh([sys.executable, os.path.join(REPO, "tools", "lang", "sotn_lang.py"), "selftest"])
    assert r.returncode == 0 and "selftest ok" in r.stdout, (r.stdout + r.stderr)[-800:]


def t_saturn_maria_fidelity(_o):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "saturn_maria_fidelity_test")
        r = sh([cc, "-std=c99", "-Isrc/pc", "tools/test/saturn_maria_fidelity.c",
                "-o", exe], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-1200:]
        r = sh([exe])
        assert r.returncode == 0, r.stderr[-1200:]


def t_saturn_sym_case(_o):
    """src/pc spells DAT_06xxxxxx like src/saturn (an upstream rename changed the case once)."""
    tok = re.compile(r"\bDAT_06[0-9A-Fa-f]{6}\b")
    up = {}
    for f in glob.glob(os.path.join(REPO, "src", "saturn", "**", "*.[ch]"), recursive=True):
        for t in tok.findall(open(f, errors="replace").read()):
            up.setdefault(t.lower(), set()).add(t)
    bad = []
    for f in glob.glob(os.path.join(REPO, "src", "pc", "*.[ch]")):
        for t in set(tok.findall(open(f, errors="replace").read())):
            if t.lower() in up and t not in up[t.lower()]:
                bad.append(os.path.basename(f) + ": " + t + " -> " + "/".join(sorted(up[t.lower()])))
    assert not bad, "; ".join(sorted(bad)[:8])
    return "%d upstream symbols" % len(up)


def t_saturn_assets(_o):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "saturn_assets_test")
        r = sh([cc, "-std=c99", "-Wall", "-Wextra", "-Werror", "-Isrc/saturn_assets",
                "tools/test/saturn_assets.c", "src/saturn_assets/saturn_assets.c",
                "-o", exe], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-1200:]
        r = sh([exe, os.path.join(REPO, "disks", "saturn")])
        assert r.returncode == 0 and "PASS synthetic" in r.stdout, r.stderr[-1200:]
        return r.stdout.strip().splitlines()[-1]


def t_wide_maths(_o):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "wide_test")
        r = sh([cc, "-o", exe, os.path.join(REPO, "src", "pc", "wide_test.c")])
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]


def t_room_stitch_rank(_o):
    """room_stitch = 2 pair order (RoomStitch_Rank): the 1x1 pairs go first."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    if not os.path.exists(os.path.join(REPO, "tools/psyz/psyz/include/psyz/audio.h")):
        raise Skip("tools/psyz is not checked out")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "room_stitch_test")
        r = sh([cc, "-w", "-Iinclude", "-Isrc/dra", "-Itools/psyz/psyz/include",
                "-DPLATFORM_PSYZ", "-D__psyz", "-D_internal_version_us",
                "src/pc/room_stitch_test.c", "-o", exe], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe, "--rank"])
        assert r.returncode == 0 and "rank ok" in r.stdout, (r.stdout + r.stderr)[-800:]


def t_room_fog(_o):
    """room_fog.h maths: noise, puffs and ground of the side fog."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "room_fog_test")
        r = sh([cc, "-o", exe, "src/pc/room_fog_test.c", "-lm"], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]


def t_room_light(_o):
    """room_light.h maths: light table, flicker, depth and shadow of candles."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "room_light_test")
        r = sh([cc, "-o", exe, "src/pc/room_light_test.c", "-lm"], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]


def t_full_map(_o):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "full_map_test")
        r = sh([cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                "src/pc/full_map_test.c", "-o", exe], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]
        return r.stdout.strip()


def t_map_hints(_o):
    for name in ("port_menu.c", "map_hints.c"):  # one D-pad jump for both
        with open(os.path.join(REPO, "src/pc", name), encoding="utf-8") as f:
            text = f.read()
        assert "FullMap_Jump(" in text and "FullMap_Arrows(" in text, name
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "map_hints_test")
        r = sh([cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                "src/pc/map_hints_test.c", "-o", exe], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]
        return r.stdout.strip()


def t_room_patch(_o):
    """The room patch (src/pc/room_patch.c): the parser, tile and entity rows, Set/Clear,
    the page's entity edits, the replay hash, and built-in rows baked by gen_room_patch.py."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "room_patch_test")
        baked = os.path.join(tmp, "room_patch_builtin.h")
        r = sh([sys.executable, "tools/gen_room_patch.py", "--src",
                "src/pc/room_patch_test_stub/patches", "--out", baked], cwd=REPO)
        assert r.returncode == 0, r.stdout + r.stderr
        r = sh([cc, "-std=c99", "-Wall", "-Wextra", "-Werror", "-Isrc/pc/room_patch_test_stub",
                "-include", baked, "src/pc/room_patch_test.c", "-o", exe], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe], cwd=tmp)  # no room_patch.json next to it
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]
        # the C side and the generator make the same "base" of the built-in rows
        sys.path.insert(0, os.path.join(REPO, "tools"))
        try:
            import gen_room_patch as g
        finally:
            sys.path.pop(0)
        patches = g.load(os.path.join(REPO, "src/pc/room_patch_test_stub/patches"))
        assert "base=%d" % g.base_hash(patches) in r.stdout, (g.base_hash(patches), r.stdout)
        return r.stdout.strip()


def t_room_patch_gen(_o):
    """tools/gen_room_patch.py: the built-in header is current with data/patches/, the format
    check, --add (rows made on top of built-in rows become rows of the stock room)."""
    r = sh([sys.executable, "tools/gen_room_patch.py", "--check"], cwd=REPO)
    assert r.returncode == 0, r.stdout + r.stderr
    sys.path.insert(0, os.path.join(REPO, "tools"))
    try:
        import gen_room_patch as g
    finally:
        sys.path.pop(0)
    base = {"format": "sotn-room-patch", "version": 2, "name": "NO1",
            "tiles": [[1, 10, 0, 10, 22, 1186, 1167]],
            "entities": [[1, 10, 0, 7, 5, 100, 300, 120, 310], [1, 10, 1, 7, 5, 100, 300, 50, 60]]}
    assert g.validate(base) == []
    assert g.validate(dict(base, tiles=[], entities=[])) == []
    for bad in ([], dict(base, format="x"), dict(base, version=1), dict(base, name="no1"),
                dict(base, tiles=None), dict(base, tiles=[[1, 10, 0, 10, 22, True, 0]]),
                dict(base, tiles=base["tiles"] * 2),  # one cell twice
                dict(base, tiles=[[1, 10, 2, 10, 22, 5, 6]]),  # bg is 0 or 1
                dict(base, entities=[[1, 10, 0, 7, 5, 100, 300, 32768, 0]]),
                dict(base, entities=[[1, 10, 0, 7, 5, 100, 300, 1, 1], [1, 10, 2, 7, 5, 100, 300, 0, 0]]),
                dict(base, entities=[[2, 10, 0, 7, 5, 100, 300, 1, 1]])):  # a second stage
        assert g.validate(bad), bad
    # rows made in a build that has `base` built in
    add = dict(base, tiles=[[1, 10, 0, 10, 22, 1200, 1186], [1, 10, 1, 3, 3, 9, 0]],
               entities=[[1, 10, 0, 7, 5, 120, 310, 130, 320],   # the moved entry again
                         [1, 10, 1, 7, 5, 50, 60, 70, 80],        # a copy of the copy
                         [1, 10, 2, 7, 5, 50, 60, 0, 0],          # the first copy goes
                         [1, 10, 2, 8, 0, 200, 100, 0, 0]])       # a stock entry goes
    new = g.compose(base, add)
    assert new["tiles"] == [[1, 10, 0, 10, 22, 1200, 1167], [1, 10, 1, 3, 3, 9, 0]], new
    assert new["entities"] == [[1, 10, 0, 7, 5, 100, 300, 130, 320], [1, 10, 1, 7, 5, 100, 300, 70, 80],
                               [1, 10, 2, 8, 0, 200, 100, 0, 0]], new
    assert g.validate(new) == []
    back = g.compose(new, dict(base, tiles=[[1, 10, 0, 10, 22, 1167, 1200]],
                               entities=[[1, 10, 0, 7, 5, 130, 320, 100, 300]]))
    assert len(back["tiles"]) == 1 and len(back["entities"]) == 2, back  # back to stock: no row
    # the moved entry goes, its copy stays: the delete row is before the copy row
    # (room_patch.c makes a copy of a deleted entry: room_patch_test.c TestEntEdit)
    gone = g.compose(new, dict(base, tiles=[], entities=[[1, 10, 2, 7, 5, 130, 320, 0, 0]]))
    assert gone["entities"][:2] == [[1, 10, 2, 7, 5, 100, 300, 0, 0], [1, 10, 1, 7, 5, 100, 300, 70, 80]], gone
    assert g.validate(gone) == []
    # The keys of the add rows mean the room after the base rows: every row finds its
    # entry in the base as it was before the add rows. Base: A (100,300) is at 120,310.
    b2 = dict(base, tiles=[], entities=[[1, 10, 0, 7, 5, 100, 300, 120, 310]])

    def comp(rows, b=b2):
        out = g.compose(b, dict(base, tiles=[], entities=rows))
        assert g.validate(out) == [], (rows, out)
        return out["entities"]
    # move, then a copy of the same entry
    assert comp([[1, 10, 0, 7, 5, 120, 310, 130, 320], [1, 10, 1, 7, 5, 120, 310, 50, 60]]) == \
        [[1, 10, 0, 7, 5, 100, 300, 130, 320], [1, 10, 1, 7, 5, 100, 300, 50, 60]]
    # delete, then a copy: the copy takes the deleted entry (the page moved, copied, deleted)
    gone_copy = [[1, 10, 2, 7, 5, 100, 300, 0, 0], [1, 10, 1, 7, 5, 100, 300, 50, 60]]
    assert comp([[1, 10, 2, 7, 5, 120, 310, 0, 0], [1, 10, 1, 7, 5, 120, 310, 50, 60]]) == gone_copy
    # the copy row before the delete row: the same
    assert comp([[1, 10, 1, 7, 5, 120, 310, 50, 60], [1, 10, 2, 7, 5, 120, 310, 0, 0]]) == \
        [[1, 10, 2, 7, 5, 100, 300, 0, 0], [1, 10, 1, 7, 5, 100, 300, 50, 60]]
    # the base row is a copy: a move or a delete row for the copy, and a copy of it
    b3 = dict(base, tiles=[], entities=[[1, 10, 1, 7, 5, 100, 300, 120, 310]])
    assert comp([[1, 10, 0, 7, 5, 120, 310, 130, 320], [1, 10, 1, 7, 5, 120, 310, 50, 60]], b3) == \
        [[1, 10, 1, 7, 5, 100, 300, 130, 320], [1, 10, 1, 7, 5, 100, 300, 50, 60]]
    assert comp([[1, 10, 2, 7, 5, 120, 310, 0, 0], [1, 10, 1, 7, 5, 120, 310, 50, 60]], b3) == \
        [[1, 10, 1, 7, 5, 100, 300, 50, 60]]
    # twins: A moved onto the place of an entry of the same id and params (stock, no base row).
    # The page cannot tell them apart and they are the same room: the base row takes the edit.
    b4 = dict(base, tiles=[], entities=[[1, 10, 0, 7, 5, 100, 300, 200, 100]])
    assert comp([[1, 10, 0, 7, 5, 200, 100, 300, 300]], b4) == [[1, 10, 0, 7, 5, 100, 300, 300, 300]]
    assert comp([[1, 10, 1, 7, 5, 200, 100, 50, 60]], b4) == \
        [[1, 10, 0, 7, 5, 100, 300, 200, 100], [1, 10, 1, 7, 5, 100, 300, 50, 60]]
    assert comp([[1, 10, 2, 7, 5, 200, 100, 0, 0]], b4) == [[1, 10, 2, 7, 5, 100, 300, 0, 0]]
    # a row for a place that no base row made is a row on the stock room
    # (the format allows one such row per entry: validate refuses this result, as it should)
    assert g.compose(b4, dict(base, tiles=[], entities=[[1, 10, 0, 7, 5, 100, 300, 5, 5]]))["entities"] == \
        [[1, 10, 0, 7, 5, 100, 300, 200, 100], [1, 10, 0, 7, 5, 100, 300, 5, 5]]
    # the "base" of a file is the hash of the built-in rows (room_patch.c makes the same)
    assert g.base_hash([]) == 0 and g.base_hash([dict(base, tiles=[], entities=[])]) == 0
    assert g.base_hash([base]) not in (0, g.base_hash([b2])) and g.base_hash([base]) & 1
    assert g.validate(dict(base, base=5)) == [] and g.validate(dict(base, base=-1))
    assert g.validate(dict(base, base="5")) and g.validate(dict(base, base=2 ** 32))
    try:
        g.compose(base, dict(base, tiles=[[1, 10, 0, 10, 22, 5, 1167]], entities=[]))
        raise AssertionError("a tile row on another base was taken")
    except ValueError:
        pass
    with tempfile.TemporaryDirectory() as tmp:
        src, out, f = os.path.join(tmp, "patches"), os.path.join(tmp, "h.h"), os.path.join(tmp, "x.json")
        os.mkdir(src)
        gen = [sys.executable, "tools/gen_room_patch.py", "--src", src, "--out", out]
        # the second file names the rows of the first as its base (the page writes "base")
        for patch in (base, dict(add, base=g.base_hash([base]))):
            with open(f, "w", encoding="utf-8") as fh:
                json.dump(patch, fh)
            r = sh(gen + ["--add", f], cwd=REPO)
            assert r.returncode == 0, r.stdout + r.stderr
        assert os.listdir(src) == ["no1.json"]
        with open(os.path.join(src, "no1.json"), encoding="utf-8") as fh:
            assert json.load(fh) == new  # no "base" in a patch of data/patches/
        # a file made on other built-in rows (or with none named) is refused, the patch stays
        stored = open(os.path.join(src, "no1.json"), encoding="utf-8").read()
        for stale in (dict(add, base=g.base_hash([base])), dict(add, base=1), add):
            with open(f, "w", encoding="utf-8") as fh:
                json.dump(stale, fh)
            r = sh(gen + ["--add", f], cwd=REPO)
            assert r.returncode == 1 and "other built-in rows" in r.stdout, r.stdout + r.stderr
        assert open(os.path.join(src, "no1.json"), encoding="utf-8").read() == stored
        # a damaged patch in the folder is named, not a traceback
        with open(os.path.join(src, "no1.json"), "w", encoding="utf-8") as fh:
            fh.write('{"format": ')
        r = sh(gen + ["--add", f], cwd=REPO)
        assert r.returncode == 1 and "no1.json" in r.stdout and "Traceback" not in r.stderr, r.stdout + r.stderr
        with open(os.path.join(src, "no1.json"), "w", encoding="utf-8") as fh:
            fh.write(stored)
        assert sh(gen + ["--check"], cwd=REPO).returncode == 1  # no header yet
        assert sh(gen, cwd=REPO).returncode == 0 and sh(gen + ["--check"], cwd=REPO).returncode == 0
        with open(out, encoding="utf-8") as fh:
            text = fh.read()
        assert "T(1, 10, 0, 10, 22, 1200, 1167)" in text and "E(1, 10, 1, 7, 5, 100, 300, 70, 80)" in text
        os.rename(os.path.join(src, "no1.json"), os.path.join(src, "np3.json"))  # not its stage
        assert sh(gen + ["--check"], cwd=REPO).returncode == 1
    return "gen_room_patch: ok"


def t_room_patch_stage_names(_o):
    """The name that the page's per-stage export gives a file (web/webdev.js: the stage name of
    the castle list, upper case, or "ST<id>") fits the "name" rule of gen_room_patch.py and
    the file name rule for every stage of tools/editor/export_castle.py, the Saturn ones too."""
    import importlib.util
    sys.path.insert(0, os.path.join(REPO, "tools"))
    try:
        import gen_room_patch as g
    finally:
        sys.path.pop(0)
    spec = importlib.util.spec_from_file_location(
        "export_castle", os.path.join(REPO, "tools", "editor", "export_castle.py"))
    ec = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(ec)
    names = [n.upper() for n in list(ec.STAGES) + list(ec.BOSSES) + list(ec.NAME_ONLY)]
    names += [n for _, n in ec.SATURN.values()]  # ST15, WARP: written as they are
    assert len(names) > 50 and "NO1" in names and "RS15" in names and "WARP" in names, names
    for name in names:
        stage = {"format": g.FORMAT, "version": g.VERSION, "name": name, "tiles": [], "entities": []}
        assert g.validate(stage) == [], (name, g.validate(stage))
    names = sorted(set(names))  # BO4 is in two tables
    # no name for a stage (the page writes ST<id>): the largest id
    assert g.validate({"format": g.FORMAT, "version": g.VERSION, "name": "ST255",
                       "tiles": [], "entities": []}) == []
    return "%d stage names ok" % len(names)


def t_web_panel(_o):
    """The parts of the dev page with no page state (web/lib.js: map view and pan, pad helpers, Settings rows) and the Settings data (web/settings_data.json, web/settings_hints.json), in node with a stub DOM."""
    node = shutil.which("node")
    if not node:
        raise Skip("no Node")
    r = sh([node, "tools/web/panel_test.js"], cwd=REPO)
    assert r.returncode == 0 and "panel_test ok" in r.stdout, (r.stdout + r.stderr)[-1200:]
    return "panel_test: ok"


def t_web_serve(_o):
    """The safety checks of the browser build's dev server (tools/web/serve.py)."""
    r = sh([sys.executable, "-B", "tools/web/serve_test.py"], cwd=REPO)
    assert r.returncode == 0, (r.stdout + r.stderr)[-1200:]
    return "serve_test: ok"


def t_music_bar(_o):
    """The segments and the playhead of the music overlay's bar."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "music_bar_test")
        r = sh([cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                "src/pc/music_bar_test.c", "-o", exe], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]
        return r.stdout.strip()


def t_audio_swap(_o):
    """The left and right swap of the final audio output (audio_swap_lr)."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    if not os.path.exists(os.path.join(REPO, "tools/psyz/psyz/include/psyz/audio.h")):
        raise Skip("tools/psyz is not checked out")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "audio_swap_test")
        r = sh([cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                "-Itools/psyz/psyz/include",
                "src/pc/audio_swap_test.c", "-o", exe], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]
        return r.stdout.strip()


def t_audio_mix(_o):
    """music_volume, sfx_volume and audio_balance: the gain maths."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    if not os.path.exists(os.path.join(REPO, "tools/psyz/psyz/include/psyz/audio.h")):
        raise Skip("tools/psyz is not checked out")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "audio_mix_test")
        r = sh([cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                "-Itools/psyz/psyz/include",
                "src/pc/audio_mix_test.c", "-o", exe, "-lm"], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]
        return r.stdout.strip()


def t_hwtest(_o):
    """The sound and vibration test page: the psyz signal generator and the haptic patterns."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    if not os.path.exists(os.path.join(REPO, "tools/psyz/psyz/include/psyz/audio.h")):
        raise Skip("tools/psyz is not checked out")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "hwtest_test")
        r = sh([cc, "-std=c99", "-Wall", "-Wextra", "-Werror", "-DPLATFORM_PSYZ", "-D__SWITCH__",
                "-Iinclude", "-Itools/psyz/psyz/include",
                "src/pc/hwtest_test.c", "src/pc/haptic.c", "-o", exe, "-lm"], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]
        return r.stdout.strip()


def t_room_music(_o):
    """The room levels, the door side and the room filter of psyz (C224)."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "room_music_test")
        r = sh([cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                "src/pc/room_music_test.c", "-o", exe], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]
        return r.stdout.strip()


def t_full_map_clip(_o):
    """Check the map's draw packets and controller zoom without starting the game."""
    cc = shutil.which("cc")
    repo = Path(REPO)
    psyz = repo / "tools/psyz/psyz"
    if not cc or not (psyz / "src/video_layout.h").is_file():
        raise Skip("needs a C compiler and the PsyZ submodule")
    src = (repo / "src/dra/624DC.c").read_text(encoding="utf-8")
    quad = re.search(r"^void FullMap_AddQuad\(.*?^\}", src, re.M | re.S)[0]
    src = (repo / "src/pc/port_menu.c").read_text(encoding="utf-8")
    parts = [quad] + [
        re.search(rf"^{head}\(.*?^\}}", src, re.M | re.S)[0]
        for head in ("static void ZoomFullMap", "void FullMap_Input",
                     "static void MapSpace", "static int TexPos")
    ]
    with tempfile.TemporaryDirectory() as tmp:
        (Path(tmp) / "full_map_impl.inc").write_text("\n".join(parts), encoding="utf-8")
        exe = os.path.join(tmp, "full_map_clip")
        r = sh([cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                "-Isrc/pc", "-I" + tmp, "-I" + str(psyz / "src"),
                "-I" + str(psyz / "include"), "tools/test/full_map_clip.c",
                "-o", exe], cwd=REPO)
        assert r.returncode == 0, r.stderr
        r = sh([exe])
        assert r.returncode == 0, r.stderr
    return "map stays in the frame; stick, zoom, warp focus and even walls"


def t_wide_decide(_o):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "wide_decide_test")
        r = sh([
            cc, "-std=c99", "src/pc/wide_decide_test.c", "src/pc/wide_decide.c",
            "-o", exe,
        ], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-1200:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-1200:]
        return r.stdout.strip()


def t_cheat_save(_o):
    """A cheated save never overwrites a clean one (src/pc/cheat_save.c)."""
    # every card write passes the guard, and every save buffer gets the mark
    mgr = (Path(REPO) / "src" / "save_mgr.h").read_text(encoding="utf-8")
    write = mgr[mgr.index("s32 MemcardWriteFile(s32 nPort"):]
    write = write[:write.index("\n}\n")]
    assert 0 < write.find("CheatSave_MayWrite(") < write.find("open("), \
        "MemcardWriteFile: no guard before the first open()"
    assert "CheatSave_Set(save, Cheat_Used()" in mgr, "StoreSaveData: no mark"
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "cheat_save_test")
        r = sh([cc, "-std=gnu99", "src/pc/cheat_save_test.c",  # mkdtemp
                "src/pc/cheat_save.c", "-o", exe], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe], cwd=tmp)  # its card files stay in tmp
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]
        return r.stdout.strip()


def t_sfx_panel(_o):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "sfx_panel_test")
        r = sh([cc, "-std=c99", "src/pc/sfx_panel_test.c", "-o", exe], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]


def t_sound_settings(_o):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "sound_settings_test")
        r = sh([
            cc, "-std=c99", "src/pc/sound_settings_test.c",
            "src/pc/sound_settings.c", "-o", exe,
        ], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]


def t_sfx_rumble(_o):
    result = sh([sys.executable, "tools/gen_sfx_rumble.py", "--check"], cwd=REPO)
    assert result.returncode == 0, result.stderr

    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "sfx_rumble_test")
        result = sh([
            cc, "-std=c99", "-Iinclude", "src/pc/sfx_rumble_test.c",
            "src/pc/sfx_rumble.c", "src/pc/sound_settings.c", "-lm", "-o", exe,
        ], cwd=REPO)
        assert result.returncode == 0, "compile: " + result.stderr[-1200:]
        result = sh([exe])
        assert result.returncode == 0, (result.stdout + result.stderr)[-1200:]
        return result.stdout.strip()


def t_music_hall_layout(_o):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "music_hall_layout_test")
        result = sh([cc, "-std=c99", "src/pc/music_hall_layout_test.c",
                     "-o", exe], cwd=REPO)
        assert result.returncode == 0, "compile: " + result.stderr[-1200:]
        result = sh([exe])
        assert result.returncode == 0, (result.stdout + result.stderr)[-1200:]
        return result.stdout.strip()


def t_equip_sort(_o):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "equip_sort_test")
        result = sh([cc, "-std=c99", "src/pc/equip_sort_test.c",
                     "src/pc/equip_sort.c", "-o", exe], cwd=REPO)
        assert result.returncode == 0, "compile: " + result.stderr[-1200:]
        result = sh([exe])
        assert result.returncode == 0, (result.stdout + result.stderr)[-1200:]


def t_minimap(_o):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "minimap_test")
        result = sh([cc, "-std=c99", "src/pc/minimap_test.c", "-o", exe], cwd=REPO)
        assert result.returncode == 0, "compile: " + result.stderr[-1200:]
        result = sh([exe])
        assert result.returncode == 0, (result.stdout + result.stderr)[-1200:]


def t_second_screen(_o):
    """The second screen panel (src/pc/second_screen.c): the map of both castles, a secret
    passage, the tabs and the map view by tap, no new picture without a change."""
    return build_and_run(["-std=gnu11", "-Wall", "-Isrc/pc/second_screen_test_stub", "-Iinclude",
                          "-Isrc/dra", "-Isrc/pc", "-Itools/psyz/psyz/include", "-DPLATFORM_PSYZ",
                          "-D__psyz", "-D_internal_version_us", "-DHARD_LINK", "-DNON_MATCHING",
                          "src/pc/second_screen_test.c"], "second_screen_test")


def t_quick_item(_o):
    """The Pocket and a use straight from the bag (src/pc/quick_item.c): the counts."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    psyz_include = Path(REPO) / "tools" / "psyz" / "psyz" / "include"
    if not psyz_include.is_dir():
        raise Skip("tools/psyz is not initialized")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "quick_item_test")
        r = sh([
            cc, "-std=gnu17", "-ffunction-sections", "-fdata-sections",
            "-Wl,--gc-sections", "-DVERSION_PC", "-DPLATFORM_PSYZ", "-D__psyz",
            "-D_internal_version_us", "-DHARD_LINK", "-DNON_MATCHING",
            "-Iinclude", "-Isrc/dra", "-Isrc/pc", "-I", str(psyz_include),
            "src/pc/quick_item_test.c", "src/pc/quick_item.c", "-o", exe,
        ], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-1500:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]


def t_ini_docs(_o):
    result = sh([sys.executable, "tools/pc/gen_ini_docs.py", "--check"], cwd=REPO)
    assert result.returncode == 0, result.stdout + result.stderr


def t_edge_fill_table(_o):
    """src/pc/edge_fill_table.h (room_edge 3) is current with tools/edge_fill_scan.json."""
    result = sh([sys.executable, "tools/gen_edge_fill.py", "--check"], cwd=REPO)
    assert result.returncode == 0, result.stdout + result.stderr
    return result.stdout.strip()


def host_cc():
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    return cc


def build_and_run(cmd_after_cc, exe_name, args=(), env=None):
    """Compile one host test in a temp folder and run it; the output of the run."""
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, exe_name)
        r = sh([host_cc(), *cmd_after_cc, "-o", exe], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-1500:]
        r = sh([exe, *args], cwd=REPO, env=env)
        assert r.returncode == 0, (r.stdout + r.stderr)[-1500:]
        return r.stdout.strip().splitlines()[-1] if r.stdout.strip() else ""


def t_edge_fill_rows(_o):
    """room_edge 3 table: classes valid, keys unique (no overlapping bands), each row found."""
    return build_and_run(["-std=c99", "-Iinclude", "-Isrc/pc", "src/pc/edge_fill_test.c"], "edge_fill_test")


def t_rumble_tables(_o):
    """Rumble texture bytes decode, tap trains fit their 64 frame mask, the hum ignores textures."""
    return build_and_run(["-std=c99", "-Wall", "-Iinclude", "src/pc/rumble_table_test.c",
                          "src/pc/sound_settings.c", "-lm"], "rumble_table_test")


def t_room_stitch(_o):
    """room_stitch.c on the extracted stages (pair scan) and the stitch_pairs.json parser (fuzz)."""
    psyz = Path(REPO) / "tools" / "psyz" / "psyz" / "include"
    if not psyz.is_dir():
        raise Skip("tools/psyz is not checked out")
    if not (Path(REPO) / "assets" / "st" / "no3").is_dir():
        raise Skip("assets/st is not extracted")
    base = ["-std=gnu17", "-w", "-DPLATFORM_PSYZ", "-D_internal_version_us", "-D__psyz", "-Iinclude",
            "-Isrc/dra", "-Isrc/pc", "-I", str(psyz), "src/pc/room_stitch_test.c"]
    env = dict(os.environ, ASAN_OPTIONS="detect_leaks=0")  # the scan leaks its tables on purpose
    try:  # the parser is fed hostile text: look for reads past the end when the compiler can
        return build_and_run(base + ["-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"],
                             "room_stitch_test", ["src/dra/5087C.c", "assets/st"], env)
    except AssertionError as e:
        if "compile:" not in str(e):
            raise
    return build_and_run(base, "room_stitch_test", ["src/dra/5087C.c", "assets/st"])


def t_castle_map(_o):
    """The developer castle map (docs/CASTLEMAP.md): src/pc/castle_map_table.h is current with the
    stitch editor's candidates.json and the edge fill scan, and src/pc/castle_map_test.c passes
    (the typed room, the module of a stage, the stage colours, the standing spot)."""
    result = sh([sys.executable, "tools/gen_castle_map.py", "--check"], cwd=REPO)
    assert result.returncode == 0, result.stdout + result.stderr
    # the generator names the scan rows it cannot place and fails on a new one
    import importlib.util
    spec = importlib.util.spec_from_file_location(
        "gen_castle_map", os.path.join(REPO, "tools", "gen_castle_map.py"))
    gen = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(gen)
    cand = json.loads(gen.CAND.read_text(encoding="utf-8"))
    scan = json.loads(gen.SCAN.read_text(encoding="utf-8"))
    dropped = gen.render(cand, scan)[2]
    assert dropped and all(d in gen.DROPPED_OK for d in dropped), dropped
    extra = dict(scan[0], stage="rno9", room=3, side="L", row=7, cls="NEAR")
    assert ("rno9", 3, "L", 7) in gen.render(cand, scan + [extra])[2]
    assert ("rno9", 3, "L", 7) not in gen.DROPPED_OK
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    assert cc, "no C compiler: the castle_map unit test cannot run (not skipped on purpose)"
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "castle_map_test")
        r = sh([cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                "src/pc/castle_map_test.c", "-o", exe], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]
        return r.stdout.strip()


def t_ini_defaults_json(_o):
    """tools/menu_editor/ini_defaults.json (the keys a menu.json "defaults" section can set, for
    the menu editor) is current with src/pc/ini_keys.h and src/pc/ini_keys.c."""
    result = sh([sys.executable, "tools/pc/gen_ini_defaults.py", "--check"], cwd=REPO)
    assert result.returncode == 0, result.stdout + result.stderr


def t_no_pause(_o):
    """src/pc/no_pause.h (no_pause, issue 57): which pick-up banner freezes the game, which one
    ends the freeze, and which one waits for its turn."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    psyz_include = Path(REPO) / "tools" / "psyz" / "psyz" / "include"
    if not psyz_include.is_dir():
        raise Skip("tools/psyz is not initialized")
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "no_pause_test"
        result = sh([cc, "-std=gnu17", *GAME_CFLAGS, "-DPLATFORM_PSYZ", "-D__psyz",
                     "-D_internal_version_us", "-DHARD_LINK", "-DNON_MATCHING", "-Iinclude",
                     "-Isrc/pc", "-I", str(psyz_include), "src/pc/no_pause_test.c", "-o", str(exe)],
                    cwd=REPO)
        assert result.returncode == 0, "compile: " + result.stderr[-3000:]
        result = sh([str(exe)])
        assert result.returncode == 0, result.stdout + result.stderr
        return result.stdout.strip()


def t_ini_round_trip(_o):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    psyz_include = Path(REPO) / "tools" / "psyz" / "psyz" / "include"
    if not psyz_include.is_dir():
        raise Skip("tools/psyz is not initialized")
    sources = ("ini_keys_test", "ini_keys", "haptic", "sound_settings", "cheats",
               "buttons", "lang", "quick_item", "simple_spells", "kill_stats", "bestiary",
               "room_stitch", "voice", "menu_json")
    with tempfile.TemporaryDirectory() as tmp:
        temp = Path(tmp)
        exe = temp / "ini_keys_test"
        result = sh([
            cc, "-std=gnu17", *GAME_CFLAGS,
            "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
            "-DPLATFORM_PSYZ", "-D__psyz",
            "-D_internal_version_us", "-DHARD_LINK", "-DNON_MATCHING",
            "-Iinclude", "-Isrc/dra", "-Isrc/pc", "-I", str(psyz_include),
            *(f"src/pc/{name}.c" for name in sources), "-o", str(exe),
        ], cwd=REPO)
        assert result.returncode == 0, "compile: " + result.stderr[-3000:]
        voice = temp / "voice/jp/358.pcm"
        voice.parent.mkdir(parents=True)
        voice.touch()
        for args in ([], ["reload"], ["defaults"]):
            result = sh([str(exe), "sotn.ini", *args], cwd=tmp)
            assert result.returncode == 0, result.stdout + result.stderr


def t_saturn_balance(_o):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    psyz_include = Path(REPO) / "tools" / "psyz" / "psyz" / "include"
    if not psyz_include.is_dir():
        raise Skip("tools/psyz is not initialized")
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "saturn_balance"
        result = sh([
            cc, "-std=gnu17", *GAME_CFLAGS, "-ffunction-sections", "-fdata-sections",
            "-Wl,--gc-sections", "-DPLATFORM_PSYZ", "-D__psyz",
            "-D_internal_version_us", "-DHARD_LINK", "-DNON_MATCHING",
            "-Iinclude", "-Isrc/dra", "-I", str(psyz_include),
            "tools/test/saturn_balance.c", "src/pc/saturn_balance.c",
            "src/dra/5D5BC.c", "src/dra/menu.c", "-o", str(exe),
        ], cwd=REPO)
        assert result.returncode == 0, "compile: " + result.stderr[-3000:]
        result = sh([str(exe)])
        assert result.returncode == 0, result.stdout + result.stderr


def t_dialogue_pad(_o):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    psyz_include = Path(REPO) / "tools" / "psyz" / "psyz" / "include"
    if not psyz_include.is_dir():
        raise Skip("tools/psyz is not initialized")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "voice_pad_test")
        r = sh([
            cc, "-std=gnu17", "-ffunction-sections", "-fdata-sections",
            "-Wl,--gc-sections", "-DVERSION_PC", "-DPLATFORM_PSYZ", "-D__psyz",
            "-D_internal_version_us", "-DHARD_LINK", "-DNON_MATCHING",
            "-Iinclude", "-Isrc/dra", "-Isrc/pc", "-I", str(psyz_include),
            "src/pc/voice_pad_test.c", "src/pc/voice.c", "-o", exe,
        ], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-1500:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]


def t_simple_spells(_o):
    """easy_spells and the Pocket button on a model of the pad code."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    psyz_include = Path(REPO) / "tools" / "psyz" / "psyz" / "include"
    if not psyz_include.is_dir():
        raise Skip("tools/psyz is not initialized")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "simple_spells_test")
        r = sh([
            cc, "-std=gnu17", "-ffunction-sections", "-fdata-sections",
            "-Wl,--gc-sections", "-DVERSION_PC", "-DPLATFORM_PSYZ", "-D__psyz",
            "-D_internal_version_us", "-DHARD_LINK", "-DNON_MATCHING",
            "-Iinclude", "-Isrc/dra", "-Isrc/pc", "-I", str(psyz_include),
            "src/pc/simple_spells_test.c", "src/pc/simple_spells.c", "-o", exe,
        ], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-1500:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]


def t_kill_stats(_o):
    """Kill counts: the enemy table against the librarian's list, and the save."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    psyz_include = Path(REPO) / "tools" / "psyz" / "psyz" / "include"
    if not psyz_include.is_dir():
        raise Skip("tools/psyz is not initialized")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "kill_stats_test")
        r = sh([
            cc, "-std=gnu17", "-ffunction-sections", "-fdata-sections",
            "-Wl,--gc-sections", "-DVERSION_PC", "-DPLATFORM_PSYZ", "-D__psyz",
            "-D_internal_version_us", "-DHARD_LINK", "-DNON_MATCHING",
            "-Iinclude", "-Isrc/dra", "-Isrc/pc", "-I", str(psyz_include),
            "src/pc/kill_stats_test.c", "src/pc/kill_stats.c",
            "src/pc/saturn_items.c", "-o", exe,
        ], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-1500:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]


def t_bestiary(_o):
    """The bestiary's data: the 1000 gold purchase and its save, the list, a page's values."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    psyz_include = Path(REPO) / "tools" / "psyz" / "psyz" / "include"
    if not psyz_include.is_dir():
        raise Skip("tools/psyz is not initialized")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "bestiary_test")
        r = sh([
            cc, "-std=gnu17", "-ffunction-sections", "-fdata-sections",
            "-Wl,--gc-sections", "-DVERSION_PC", "-DPLATFORM_PSYZ", "-D__psyz",
            "-D_internal_version_us", "-DHARD_LINK", "-DNON_MATCHING",
            "-Iinclude", "-Isrc/dra", "-Isrc/pc", "-I", str(psyz_include),
            "src/pc/bestiary_test.c", "src/pc/bestiary.c", "src/pc/kill_stats.c",
            "src/pc/saturn_items.c", "-o", exe,
        ], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-1500:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]


def t_haptic(_o):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "haptic_test")
        r = sh([
            cc, "-std=c99", "-DPLATFORM_PSYZ", "-D__SWITCH__", "-Iinclude",
            "src/pc/haptic_test.c", "src/pc/haptic.c", "src/pc/sfx_rumble.c",
            "src/pc/sound_settings.c", "-lm", "-o", exe,
        ], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-800:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-800:]


def t_ftp_server(_o):
    """The built-in FTP server (src/pc/ftp_server.c) on 127.0.0.1 with a temp root, driven by
    ftplib (and curl when there is one): login, folders, a 5 MB STOR and RETR, REST resume both
    ways, LIST/NLST/MLSD/MLST, SIZE/MDTM, rename, append, delete, '..' kept in the root, a second
    client refused, two sessions, a restart on the same port, a busy port given up."""
    import ftplib
    import io
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe, root = os.path.join(tmp, "ftp_server_test"), os.path.join(tmp, "root")
        os.mkdir(root)
        r = sh([cc, "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-Isrc/pc",
                "src/pc/ftp_server_test.c", "src/pc/ftp_server.c", "-lpthread", "-o", exe], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-1500:]
        p = subprocess.Popen([exe, root], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                             stderr=subprocess.PIPE, text=True)
        try:
            first = p.stdout.readline().split()
            assert first[:1] == ["port"], first
            port = int(first[1])
            assert first[3] == f"FTP://127.0.0.1:{port}/", first

            def login():
                f = ftplib.FTP()
                f.connect("127.0.0.1", port, timeout=10)
                f.login("anyone", "anything")
                return f

            f = login()
            assert f.pwd() == "/"
            assert f.sendcmd("SYST").startswith("215") and "MLST" in f.sendcmd("FEAT")
            f.mkd("dir a")
            f.cwd("dir a")
            assert f.pwd() == "/dir a"
            data = os.urandom(5 << 20)
            f.storbinary("STOR big.bin", io.BytesIO(data))
            assert f.size("big.bin") == len(data)
            got = bytearray()
            f.retrbinary("RETR big.bin", got.extend)
            assert got == data, "RETR differs"
            got = bytearray()
            f.retrbinary("RETR big.bin", got.extend, rest=1000)
            assert got == data[1000:], "RETR after REST differs"
            half = len(data) // 2
            f.storbinary("STOR part.bin", io.BytesIO(data[:half] + b"x" * 10))
            f.storbinary("STOR part.bin", io.BytesIO(data[half:]), rest=half)  # resume
            assert Path(root, "dir a", "part.bin").read_bytes() == data, "STOR after REST differs"
            f.storbinary("STOR part.bin", io.BytesIO(b"short"))  # no REST: cut
            assert Path(root, "dir a", "part.bin").read_bytes() == b"short"
            lines = []
            f.retrlines("LIST -la", lines.append)
            assert any(l.startswith("-rw") and f" {len(data)} " in l and l.endswith(" big.bin")
                       for l in lines), lines
            assert sorted(f.nlst()) == ["big.bin", "part.bin"]
            facts = dict(f.mlsd())
            assert facts["big.bin"]["type"] == "file" and facts["big.bin"]["size"] == str(len(data))
            assert "size=5" in f.sendcmd("MLST part.bin")
            assert re.match(r"213 \d{14}$", f.sendcmd("MDTM big.bin"))
            f.rename("big.bin", "/dir a/moved.bin")
            f.storbinary("APPE moved.bin", io.BytesIO(b"tail"))
            assert f.size("moved.bin") == len(data) + 4
            assert f.sendcmd("EPSV").startswith("229 ")
            assert f.sendcmd("XCWD /dir a").startswith("250") and f.pwd() == "/dir a"
            for cmd in ("PORT 127,0,0,1,4,1", "SIZE nothing.bin", "RETR /dir a", "XCWD nothing"):
                try:
                    f.sendcmd(cmd)
                    raise AssertionError(cmd + " succeeded")
                except ftplib.error_perm:
                    pass
            # '..' never leaves the root
            f.cwd("../../../..")
            assert f.pwd() == "/"
            f.storbinary("STOR ../../escape.txt", io.BytesIO(b"x"))
            assert Path(root, "escape.txt").is_file() and not Path(tmp, "escape.txt").exists()
            f.delete("/escape.txt")
            # a second client while this one is connected
            try:
                ftplib.FTP().connect("127.0.0.1", port, timeout=10)
                raise AssertionError("second client accepted")
            except ftplib.error_temp as e:
                assert str(e).startswith("421"), e
            f.quit()
            f = login()  # the second session
            f.cwd("/dir a")
            for name in ("moved.bin", "part.bin"):
                f.delete(name)
            f.cwd("..")
            f.rmd("dir a")
            assert os.listdir(root) == []
            # curl, as the owner sends the NRO
            curl = shutil.which("curl")
            if curl:
                os.makedirs(os.path.join(root, "switch", "sotn-native"))
                src = os.path.join(tmp, "sotn.nro")
                Path(src).write_bytes(data[:300000])
                url = f"ftp://127.0.0.1:{port}/switch/sotn-native/"
                f.quit()
                r = sh([curl, "-sS", "-T", src, url + "sotn.nro"])
                assert r.returncode == 0, r.stderr
                assert Path(root, "switch/sotn-native/sotn.nro").read_bytes() == data[:300000]
                r = sh([curl, "-sS", "-I", url + "sotn.nro"])
                assert r.returncode == 0 and "Content-Length: 300000" in r.stdout, r.stdout + r.stderr
                r = sh([curl, "-sS", "--list-only", url])
                assert r.returncode == 0 and r.stdout.split() == ["sotn.nro"], r.stdout + r.stderr
                f = login()
            f.quit()
            # the menu switches it off and on: the same port again
            p.stdin.write("restart\n")
            p.stdin.flush()
            again = p.stdout.readline().split()
            assert again[:2] == ["port", str(port)], again
            login().quit()
            # another server on the port: this one gives up
            r = sh([exe, root, str(port)], input="")
            assert r.returncode == 1 and "not started" in r.stderr, r.stdout + r.stderr
            assert f"PORT {port} IN USE" in r.stdout, r.stdout
        finally:
            p.stdin.close()
            rc = p.wait(timeout=10)
        assert rc == 0, p.stderr.read()[-800:]
        return "ftplib" + (" and curl" if shutil.which("curl") else "")


def t_prim_alloc(_o):
    psyz_include = Path(REPO) / "tools" / "psyz" / "psyz" / "include"
    if not psyz_include.is_dir():
        raise Skip("tools/psyz is not initialized")
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "prim_alloc_test")
        r = sh([
            cc, "-std=gnu17", *GAME_CFLAGS, "-g", "-O1", "-fsanitize=address,undefined",
            "-fno-sanitize-recover=all", "-fno-omit-frame-pointer", "-no-pie",
            "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
            "-DPLATFORM_PSYZ", "-D__psyz", "-D_internal_version_us",
            "-DHARD_LINK", "-DNON_MATCHING", "-DPERMUTER",
            "-Iinclude", "-Isrc/dra", "-Isrc/pc", "-I", str(psyz_include),
            "src/pc/prim_alloc_test.c", "src/dra/4DA70.c", "-o", exe,
        ], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-1500:]
        r = sh([exe])
        assert r.returncode == 0, (r.stdout + r.stderr)[-1500:]


def box_lines(markup):
    """Text lines of a box: split at \\n and at a run of two or more native ops (a new speaker).
    ponytail: a guess at the op kinds; the exact check is sotn_lang.py width (needs the owner's sources)."""
    from sotn_lang import markup_text
    out = []
    for part in re.split(r"(?:\{\}){2,}", re.sub(r"\{[sw]\d+\}", "", markup)):
        out += markup_text(part).split("\n")
    return out


def t_script_tables(_o):
    notes = []
    files = ["ua.json", "ua_psp.json", "ua_menu.json", "ua_port.json", "ua_zones.json", "ua_code.json", "places.json"]
    data = {f: load(f) for f in files}  # each file parses
    ua, psp = data["ua.json"], data["ua_psp.json"]
    places = {x["id"] for x in data["places.json"]["lines"] if x["kind"] == "script"}
    boxes = {k for k in ua if k.startswith("script ")}
    unplaced = boxes - places
    assert unplaced <= UNPLACED, "box without a place in places.json: %s" % sorted(unplaced - UNPLACED)[:10]
    notes.append(f"{len(boxes)} boxes, {len(unplaced)} known without a place")
    over = []
    for name, table in (("ua.json", ua), ("ua_psp.json", psp)):
        for k, v in table.items():
            if k.startswith("script "):
                over += [f"{name} {k} line {i}: {len(l)} cells" for i, l in enumerate(box_lines(v))
                         if len(l) > DLG_LINE_CELLS]
    assert not over, "lines over %d cells: %s" % (DLG_LINE_CELLS, over[:10])
    overrides = [("ua_psp.json", psp)]
    jp = os.path.join(UK, "ua_jp.json")
    if os.path.exists(jp):
        overrides.append(("ua_jp.json", load("ua_jp.json")))
    else:
        notes.append("no ua_jp.json (PLANNED): its part skipped")
    for name, table in overrides:
        assert set(table) <= boxes, f"{name} has boxes not in ua.json: {sorted(set(table) - boxes)[:10]}"
        same = [k for k in table if table[k] == ua[k]]
        assert not same, f"{name} repeats ua.json: {same[:10]}"
    en_jp = os.path.join(REPO, "tools", "lang", "en", "en_jp.json")
    if os.path.exists(en_jp):
        with open(en_jp, encoding="utf-8") as f:
            en = json.load(f)
        missing = sorted(boxes - set(en))
        assert not missing, f"en_jp.json misses {len(missing)} boxes: {missing[:10]}"
    else:
        notes.append("no tools/lang/en/en_jp.json (PLANNED): its part skipped")
    return "; ".join(notes)


def png_size(path):
    with open(path, "rb") as f:
        head = f.read(24)
    assert head[:8] == b"\x89PNG\r\n\x1a\n" and head[12:16] == b"IHDR", f"not a PNG: {path}"
    return struct.unpack(">II", head[16:24])


def pack_dirs(o):
    root = o.get("textures")
    if not root:
        raise Skip("no --textures folder (the HD packs are local)")
    dirs = {d: os.path.join(root, d) for d in ("uk", "en", "es", "common") if os.path.isdir(os.path.join(root, d))}
    if not dirs:
        raise Skip(f"no uk/, en/ or common/ in {root}")
    return dirs


def t_hd_names(o):
    bad, n = [], 0
    for d, path in pack_dirs(o).items():
        for p in sorted(glob.glob(os.path.join(path, "*.png"))):
            n += 1
            name = os.path.basename(p)
            if not HD_NAME.match(name):
                bad.append(f"{d}/{name}: name does not match the loader pattern")
                continue
            w, h = png_size(p)
            if w > HD_MAX or h > HD_MAX:
                bad.append(f"{d}/{name}: {w}x{h} is larger than {HD_MAX}")
    assert not bad, "; ".join(bad[:20])
    return f"{n} files"


def read_list(name):
    """{first word: rest of the line} of a tools/test list file; # starts a comment."""
    out = {}
    with open(os.path.join(HERE, name), encoding="utf-8") as f:
        for line in f:
            line = line.split("#", 1)[0].strip()
            if line:
                word, _, rest = line.partition(" ")
                out[word] = rest.strip()
    return out


def t_hd_parity(o):
    dirs = pack_dirs(o)
    if "uk" not in dirs or "en" not in dirs:
        raise Skip("needs both uk/ and en/")
    exc = read_list("hd_parity_exceptions.txt")
    assert all(exc.values()), "an exception has no reason: %s" % [k for k, v in exc.items() if not v]
    names = {}
    for d, path in dirs.items():
        names[d] = [m for m in (HD_NAME.match(os.path.basename(p)) for p in glob.glob(os.path.join(path, "*.png"))) if m]
    pair = {d: {(m["free"], m["rect"], m["clut"]) for m in names[d]} for d in ("uk", "en")}
    bad = []
    title = {"uk": "titlebg_uk", "en": "titlebg_en"}
    for a, b in (("uk", "en"), ("en", "uk")):
        for free, rect, clut in sorted(pair[a], key=lambda k: (k[0], k[1], k[2] or "")):
            counterpart = title[b] if free == title[a] else free
            if (counterpart, rect, clut) not in pair[b] and free not in exc:
                bad.append(f"{a}/{free}__{rect} c{clut}: no {b} file")
    key = {d: {(m["rect"], m["hash"], m["clut"]) for m in names[d]} for d in dirs}
    for d in ("uk", "en"):
        both = key[d] & key.get("common", set())
        bad += [f"{d} and common/ both hold {k}" for k in sorted(both)]
    assert not bad, "; ".join(bad[:20])
    return f"uk {len(names['uk'])}, en {len(names['en'])}, common {len(names.get('common', []))} files"


def git_blob_sha1(data):
    header = f"blob {len(data)}\0".encode("ascii")
    return hashlib.sha1(header + data, usedforsecurity=False).hexdigest()


def is_unapproved_stock(repo, path, index_blob, approved):
    lower = path.lower()
    parent, _, name = lower.rpartition("/")
    if name.endswith(NO_GIT_EXT) or name in NO_GIT_NAMES or (
        lower.startswith("tools/lang/") and name.endswith(".bin")
    ):
        return True

    hdt = name.endswith(".hdt")
    hd_name = HD_NAME.fullmatch(name[:-4] + ".png" if hdt else name)
    loose_png = name.endswith(".png") and (
        lower.startswith(("tools/lang/textures/", "data/textures/"))
        or any(part in ("dump", "play") or part.startswith("_bak_") for part in lower.split("/"))
    )
    if not (hdt or hd_name or loose_png):
        return False

    expected = approved.get(path)
    if parent not in HD_PACK_DIRS or name.startswith("_bak_") or not hd_name:
        return True
    if not expected or index_blob != expected:
        return True

    file = repo / path
    return file.is_symlink() or not file.is_file() or git_blob_sha1(file.read_bytes()) != expected


def t_stock_guard_selftest(_o):
    path = "tools/lang/textures/uk/sample__0_0_1x1_4_12345678.png"
    data = b"approved example"
    blob = git_blob_sha1(data)
    approved = {path: blob}
    with tempfile.TemporaryDirectory() as tmp:
        repo = Path(tmp)
        fixture = repo / path
        fixture.parent.mkdir(parents=True)
        fixture.write_bytes(data)
        assert not is_unapproved_stock(repo, path, blob, approved), "approved image rejected"
        other = path.replace("sample__", "other__")
        (repo / other).write_bytes(data)
        assert is_unapproved_stock(repo, other, blob, approved), "unlisted image accepted"
        for folder in ("dump", "play", "_bak_textures"):
            assert is_unapproved_stock(repo, f"{folder}/image.png", blob, approved), folder
        assert is_unapproved_stock(repo, path, git_blob_sha1(b"changed"), approved), "changed index accepted"
        fixture.write_bytes(b"changed")
        assert is_unapproved_stock(repo, path, blob, approved), "changed file accepted"
    return "approved image passes, unlisted path and changed bytes fail"


def t_no_stock_in_git(_o):
    approved = read_list("hd_approved.txt")
    repo = Path(REPO)
    r = sh(["git", "-C", REPO, "ls-files", "--stage", "-z"], encoding="utf-8")
    assert r.returncode == 0, r.stderr
    bad = []
    for entry in r.stdout.split("\0")[:-1]:
        metadata, path = entry.split("\t", 1)
        mode, blob, stage = metadata.split()
        index_blob = blob if mode in ("100644", "100755") and stage == "0" else None
        if is_unapproved_stock(repo, path, index_blob, approved):
            bad.append(path)
    assert not bad, f"tracked stock files: {bad[:20]}"
    if not os.environ.get("SOTN_LANG_XBLA"):
        return "tracked files clean; guard skipped (SOTN_LANG_XBLA not set)"
    r = sh([sys.executable, os.path.join(REPO, "tools", "lang", "sotn_lang.py"), "guard"])
    assert r.returncode == 0, (r.stdout + r.stderr)[-1500:]
    return "tracked files clean; " + r.stdout.strip().splitlines()[-1]


def t_pcdata_runs(_o):
    if not (Path(REPO) / "disks" / "us").is_dir():
        raise Skip("US disc files are not extracted")
    r = sh([sys.executable, os.path.join(REPO, "tools", "pcdata", "check_runs.py")])
    assert r.returncode == 0, r.stdout + r.stderr
    return r.stdout.strip().splitlines()[-1]


def t_move_stats(_o):
    repo = Path(REPO)
    build = repo / "build/linux-static"
    if not (build / "sotn").is_file() or not (build / "compile_commands.json").is_file():
        raise Skip("Linux preset build with compile_commands.json is required")
    if not (repo / "disks/saturn/MARIA.PRG").is_file():
        raise Skip("Saturn MARIA.PRG is not extracted")
    r = sh([sys.executable, os.path.join(HERE, "move_stats.py")])
    assert r.returncode == 0, r.stdout + r.stderr


def t_menu_dump(_o):
    """The port menu text (labels, values, help) of en, uk and es, PC and Switch rows, against
    the baselines in tools/test/menu_dump/. Run from an empty folder: no music/, so MUSIC reads
    the same on every machine. Rewrite a baseline only when the menu text changes on purpose:
    sotn --dump-menu <lang> [--dump-menu-switch] > tools/test/menu_dump/<lang>.<pc|switch>.txt"""
    exe = Path(REPO) / "build/linux-static/sotn"
    if not exe.is_file():
        raise Skip("Linux preset build is required (build/linux-static/sotn)")
    es_pack = Path(REPO) / "build/lang/es"  # SOTN_LANG=es sotn_lang.py pack
    done, skipped = [], []
    # no display: the dump must not open a window (it would fail, not show one)
    env = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    with tempfile.TemporaryDirectory() as tmp:
        if es_pack.is_dir():
            os.makedirs(os.path.join(tmp, "lang"))
            os.symlink(es_pack, os.path.join(tmp, "lang", "es"))
        for lang in ("en", "uk", "es"):
            for variant, flags in (("pc", []), ("switch", ["--dump-menu-switch"])):
                name = f"{lang}.{variant}"
                r = subprocess.run([str(exe), "--dump-menu", lang] + flags, cwd=tmp, env=env,
                                   capture_output=True, timeout=60)
                if r.returncode == 3:  # no pack of that language in this build
                    skipped.append(name)
                    continue
                assert r.returncode == 0, f"{name}: exit {r.returncode}: {r.stderr[-400:]!r}"
                want = (Path(HERE) / "menu_dump" / f"{name}.txt").read_bytes()
                if r.stdout != want:
                    got_l, want_l = r.stdout.split(b"\n"), want.split(b"\n")
                    n = next((i for i, (a, b) in enumerate(zip(got_l, want_l)) if a != b),
                             min(len(got_l), len(want_l)))
                    raise AssertionError(f"{name}: line {n + 1} differs\n  got:  {got_l[n:n + 1]}\n"
                                         f"  want: {want_l[n:n + 1]}")
                done.append(name)
    if not done:
        raise Skip("no language pack in this build")
    return f"{len(done)} dumps equal" + (f"; no pack for {', '.join(skipped)}" if skipped else "")


MENU_EXE = Path(REPO) / "build/linux-static/sotn"
MENU_DEFAULT = Path(REPO) / "data/menu/menu_default.json"


def menu_dump(cwd, lang, switch=False, extra=()):
    """One --dump-menu run with no display. Returns (exit code, stdout, stderr)."""
    env = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
    args = [str(MENU_EXE), "--dump-menu", lang] + (["--dump-menu-switch"] if switch else []) + list(extra)
    r = subprocess.run(args, cwd=cwd, env=env, capture_output=True, timeout=60)
    return r.returncode, r.stdout, r.stderr.decode("utf-8", "replace")


def menu_baseline(lang, switch=False):
    return (Path(HERE) / "menu_dump" / f"{lang}.{'switch' if switch else 'pc'}.txt").read_bytes()


def menu_text(obj):
    return json.dumps(obj, indent=1).encode()


def t_menu_json_unit(_o):
    """The menu.json parser alone (src/pc/menu_json_test.c): broken, truncated, oversized, nested
    and wrongly typed texts, the limits, items that are skipped, and a seeded fuzz run of the
    built-in JSON. Built with ASan and UBSan when the compiler has them."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "menu_json_test")
        base = [cc, "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-Isrc/pc",
                "src/pc/menu_json.c", "src/pc/menu_json_test.c", "-o", exe]
        san = sh(base[:1] + ["-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] + base[1:],
                 cwd=REPO)
        note = "ASan and UBSan"
        if san.returncode != 0:
            plain = sh(base, cwd=REPO)
            assert plain.returncode == 0, "compile: " + plain.stderr[-3000:]
            note = "no sanitizers"
        r = sh([exe, str(MENU_DEFAULT)])
        assert r.returncode == 0 and "menu_json_test ok" in r.stdout, (r.stdout + r.stderr)[-1500:]
        return note


def t_menu_json_default(_o):
    """The built-in default JSON written to menu.json, and given with --menu-json, gives the same
    dumps as the built-in menu: every baseline of tools/test/menu_dump/ (en, uk, es; PC and Switch)."""
    if not MENU_EXE.is_file():
        raise Skip("Linux preset build is required (build/linux-static/sotn)")
    es_pack = Path(REPO) / "build/lang/es"
    done = 0
    with tempfile.TemporaryDirectory() as tmp:
        shutil.copy(MENU_DEFAULT, os.path.join(tmp, "menu.json"))
        if es_pack.is_dir():
            os.makedirs(os.path.join(tmp, "lang"))
            os.symlink(es_pack, os.path.join(tmp, "lang", "es"))
        other = os.path.join(tmp, "other.json")
        shutil.copy(MENU_DEFAULT, other)
        for lang in ("en", "uk", "es"):
            for switch in (False, True):
                for extra in ([], ["--menu-json", other]):
                    rc, out, err = menu_dump(tmp, lang, switch, extra)
                    if rc == 3:
                        break
                    assert rc == 0, f"{lang} exit {rc}: {err[-400:]}"
                    assert out == menu_baseline(lang, switch), f"{lang} switch={switch} {extra}: dump differs"
                    assert "built-in menu" not in err, err[-400:]
                    done += 1
        # a menu.json from before the title screen options gets the built-in page
        old = json.loads(MENU_DEFAULT.read_text(encoding="utf-8"))
        old["categories"] = [c for c in old["categories"] if not c["id"].startswith("title_")]
        old["rows"] = {k: v for k, v in old["rows"].items() if not k.startswith("cat_title_")}
        Path(other).write_bytes(menu_text(old))
        rc, out, err = menu_dump(tmp, "en", False, ["--menu-json", other])
        assert rc == 0 and out == menu_baseline("en"), "no title_options page: dump differs"
        assert "skipped" not in err and "built-in menu" not in err, err[-400:]
    if not done:
        raise Skip("no language pack in this build")
    return f"{done} dumps equal"


def t_stitch_editor(_o):
    """tools/stitch_editor/stitch_editor.html holds candidates.json (build_page.py inlines it)."""
    r = sh([sys.executable, str(Path(REPO) / "tools/stitch_editor/build_page.py"), "--check"], cwd=REPO)
    assert r.returncode == 0, r.stdout + r.stderr
    return r.stdout.strip()


def t_menu_editor(_o):
    """tools/menu_editor/menu_editor.html: it is current (the default JSON, the ini keys and the
    handlers are inlined by build_page.py), its model passes the Node tests, and layouts it writes
    (the default as saved, and a scripted hide + move + rename + add) load in the game."""
    editor = Path(REPO) / "tools/menu_editor"
    r = sh([sys.executable, str(editor / "build_page.py"), "--check"], cwd=REPO)
    assert r.returncode == 0, r.stdout + r.stderr
    node = shutil.which("node")
    if not node:
        return "page is current; no Node for the model test"
    with tempfile.TemporaryDirectory() as tmp:
        round_out, edit_out = os.path.join(tmp, "round.json"), os.path.join(tmp, "edit.json")
        defaults_out = os.path.join(tmp, "defaults.json")
        r = sh([node, str(editor / "model_test.js"), "--round-out", round_out, "--edit-out", edit_out,
                "--defaults-out", defaults_out])
        assert r.returncode == 0 and "model_test ok" in r.stdout, (r.stdout + r.stderr)[-1500:]
        exe = Path(os.environ.get("SOTN_MENU_EXE", MENU_EXE))
        if not exe.is_file():
            return "model test ok; no Linux build, the game check is skipped"
        base = menu_baseline("en")
        args = [str(exe), "--dump-menu", "en", "--menu-json"]
        env = {k: v for k, v in os.environ.items() if k not in ("DISPLAY", "WAYLAND_DISPLAY")}
        run = lambda f: subprocess.run(args + [f], cwd=tmp, env=env, capture_output=True, timeout=60)
        a = run(round_out)
        assert a.returncode == 0 and a.stdout == base, "the default saved by the page dumps differently"
        assert b"skipped" not in a.stderr and b"built-in menu" not in a.stderr, a.stderr.decode()[-400:]
        e = run(edit_out)
        err = e.stderr.decode("utf-8", "replace")
        assert e.returncode == 0 and "skipped" not in err and "built-in menu" not in err, err[-600:]
        text = e.stdout.decode("utf-8", "replace")
        assert e.stdout != base and "SCREEN" in text and "PIXEL SIZE" in text and "Rewind" in text, text[:800]
        # a hidden row is still read; the dump lists it with page "none"
        for word in ("HD dump", "Loading text"):
            lines = [x for x in text.splitlines() if "\t" + word + "\t" in x]
            assert lines and all(x.startswith("none\t") for x in lines), f"{word} is still in a page"
        # the defaults the page writes: the game reads them (docs/MENU_JSON.md "Defaults") and
        # the dump shows them, on PC and on Switch
        got = {}
        for view, flags in (("pc", []), ("switch", ["--dump-menu-switch"])):
            d = subprocess.run(args[:3] + flags + ["--menu-json", defaults_out], cwd=tmp, env=env,
                               capture_output=True, timeout=60)
            derr = d.stderr.decode("utf-8", "replace")
            assert d.returncode == 0 and "[defaults]" in derr, derr[-600:]
            assert "skipped" not in derr and "ignored" not in derr, derr[-600:]
            got[view] = {x.split("\t")[1]: x.split("\t")[3] for x in d.stdout.decode().splitlines()
                         if x and not x.startswith("#")}
        for view, size in (("pc", "< 7x5 >"), ("switch", "< 4x4 >")):
            v = got[view]
            assert v["overlay"] == "< On >" and v["fps"] == "< On >" and v["stick_dead"] == "< 50% >", (view, v)
            assert v["minimap_size"] == size, (view, v["minimap_size"])
    return "model test ok; the saved default, an edited layout and the defaults the page writes load in the game"


def t_menu_editor_artifact(_o):
    """The Artifact variant of the menu editor (build_artifact.py) keeps the model and the page script of
    menu_editor.html byte for byte, and has the pieces an Artifact needs. Pure Python: no Node needed."""
    editor = Path(REPO) / "tools/menu_editor"
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, "index.html")
        r = sh([sys.executable, str(editor / "build_artifact.py"), "--out", out], cwd=REPO)
        assert r.returncode == 0, r.stdout + r.stderr
        art = Path(out).read_text(encoding="utf-8")
        caps = json.loads((Path(tmp) / "CAPABILITIES.json").read_text(encoding="utf-8"))
    base = (editor / "menu_editor.html").read_text(encoding="utf-8")
    for sid in ("model", "ui", "langs", "preview-model", "preview"):
        pat = re.compile(r'<script id="%s">([\s\S]*?)</script>' % sid)
        a, b = pat.search(art), pat.search(base)
        assert a and b and a.group(1) == b.group(1), f"the {sid} script of the artifact differs from menu_editor.html"
    head = art[:art.index("</head>")]
    assert re.search(r'<meta charset="utf-8">\s*<title>[^<]+</title>\s*<meta name="claude:search"', head), "title first"
    assert "viewport-fit=cover" in head and "env(safe-area-inset-top)" in head
    assert 'id="cloud"' in art and "claude.use" in art and "window.claude" in art
    assert "alert(" not in art.split('<script id="cloud">')[1] and "confirm(" not in art.split('<script id="cloud">')[1]
    assert caps["db"]["rules"] and caps["downloads"] is True
    assert "Load it" in art and "lang_" in art and 'id="pvCanvas"' in art and 'name="uiLang"' in art
    assert 'id="tabDefaults"' in art and "defaults changed" in art.split('<script id="cloud">')[1], "the defaults editor"
    assert len(art.encode()) < 2 * 1024 * 1024, "the artifact is over 2 MB"
    return "the artifact keeps the model, page, language and preview scripts of menu_editor.html"


def t_menu_editor_preview(_o):
    """The game preview of the menu editor (tools/menu_editor/preview_test.js): for the built-in layout it gives
    the pages, labels, values and help lines of every menu_dump baseline (en, uk, es; PC and Switch), the box
    geometry of DrawMain/Box and the width check. The page inlines the three shipped languages. With the Linux
    build (SOTN_MENU_EXE or build/linux-static/sotn) the nine rows the C handlers draw are also compared with a
    live --dump-menu for every accepted default, in en, uk and es (the es pack when build/lang/es has one)."""
    node = shutil.which("node")
    if not node:
        raise Skip("no Node")
    sys.path.insert(0, os.path.join(REPO, "tools/lang"))
    import menu_lang
    layout = json.loads(MENU_DEFAULT.read_text(encoding="utf-8"))
    over = [f"{lang} {view} {r['page']} {r['row']}" for lang in menu_lang.LANGS for view in ("pc", "switch")
            for r in menu_lang.check(lang, layout, view)[0] if r["over"] > 0]
    with tempfile.TemporaryDirectory() as tmp:
        f = os.path.join(tmp, "over.txt")
        Path(f).write_text("\n".join(over) + "\n", encoding="utf-8")
        cmd = [node, str(Path(REPO) / "tools/menu_editor/preview_test.js"), "--over", f]
        exe, es_pack = Path(os.environ.get("SOTN_MENU_EXE", MENU_EXE)), Path(REPO) / "build/lang/es"
        if "SOTN_MENU_EXE" in os.environ:
            assert exe.is_file(), f"SOTN_MENU_EXE is not a file: {os.environ['SOTN_MENU_EXE']!r}"
        if exe.is_file():
            cmd += ["--dump-menu", str(exe)]
            if (es_pack / "cmap.bin").is_file():
                cmd += ["--es-pack", str(es_pack)]
        r = sh(cmd)
    assert r.returncode == 0 and "preview_test ok" in r.stdout, (r.stdout + r.stderr)[-1500:]
    live = [x for x in r.stdout.splitlines() if "live dumps" in x]
    tail = "; " + live[0].split(": ", 1)[1] if live else "; no Linux build, the live dump check is skipped"
    return r.stdout.strip().splitlines()[-1] + f"; {len(over)} too wide rows as menu_lang.py width" + tail


def menu_values(out):
    """--dump-menu stdout -> {row id: value text}."""
    rows = {}
    for line in out.decode("utf-8", "replace").splitlines():
        f = line.split("\t")
        if len(f) >= 4 and not line.startswith("#"):
            rows[f[1]] = f[3]
    return rows


def t_menu_json_defaults(_o):
    """The "defaults" section of menu.json (docs/MENU_JSON.md): a file with none or an empty one
    gives no defaults; values change the dump of those keys; pc and switch sections override all;
    an unknown, denied, out-of-range or wrongly typed entry is skipped with one log line; a broken
    or oversized file gives the built-in menu and its defaults. (A sotn.ini that wins and a missing
    one that is written: the ini_round_trip test.)"""
    import random
    if not MENU_EXE.is_file():
        raise Skip("Linux preset build is required (build/linux-static/sotn)")
    base = json.loads(MENU_DEFAULT.read_text())
    base.pop("defaults")
    plain, want = {}, {}

    def dump(tmp, defaults, switch=False, raw=None):
        doc = dict(base)
        if defaults is not None:
            doc["defaults"] = defaults
        path = os.path.join(tmp, "defaults.json")
        Path(path).write_bytes(raw if raw is not None else menu_text(doc))
        return menu_dump(tmp, "en", switch, ["--menu-json", path])

    with tempfile.TemporaryDirectory() as tmp:
        for switch in (False, True):  # no section, or an empty one: no defaults, no log line
            view = "switch" if switch else "pc"
            for defaults in (None, {}, {"all": {}, "pc": {}, "switch": {}}):
                rc, out, err = dump(tmp, defaults, switch)
                assert rc == 0 and out == plain.setdefault(view, out), f"switch={switch} {defaults}"
                assert "[defaults]" not in err and "built-in menu" not in err, err[-300:]
            want[view] = menu_values(plain[view])
            built_in = menu_values(menu_baseline("en", switch))
            changed = {k for k in built_in if built_in[k] != want[view][k]}
            # the Saturn preset: its row and the rules the port set leaves on PS1
            saturn = {"balance_" + n for n in ("set", "terminus_est", "mourneblade", "bare_hand", "star_flail",
                                               "runesword", "bat_pentagram", "nunchaku", "crouch_backdash",
                                               "wing_smash")}
            assert changed == {"scale", "minimap", "skip_cd_rooms", "dialogue_skip"} | saturn | \
                (set() if switch else {"fullscreen"}), (view, changed)
        section = {
            "all": {"glitch_ring": 1, "overlay": "1", "scale": 3, "aspect": "16:9", "stick_dead": 50,
                    "balance_set": "saturn", "editor": 1, "minimap_x": 9999, "nokey": 1, "spawn": "x",
                    "look_stick_dead": "lots", "fps": True, "key_l2": "Q", "music_files": 1},
            "pc": {"scale": 7},
            "switch": {"scale": 2, "glitch_ring": 0},
        }
        for variant in ("pc", "switch"):
            rc, out, err = dump(tmp, section, variant == "switch")
            assert rc == 0, err[-400:]
            got, base_rows = menu_values(out), want[variant]
            expect = {"overlay": "< On >", "aspect": "< 16:9 >", "stick_dead": "< 50% >",
                      "balance_set": "< Saturn >", "scale": "< 7 >" if variant == "pc" else "< 2 >",
                      "glitch_ring": "< On >" if variant == "pc" else "< Off >"}
            for row, value in expect.items():
                assert got[row] == value, f"{variant} {row}: {got[row]!r}, wanted {value!r}"
            for row in ("editor", "minimap_x", "look_stick_dead", "fps", "stick_dpad"):
                assert got[row] == base_rows[row], f"{variant} {row} must stay {base_rows[row]!r}"
            log = [l for l in err.splitlines() if l.startswith("[defaults]")]
            skipped = sorted(l.split('"')[1] for l in log if l.endswith(", skipped"))
            assert skipped == ["editor", "fps", "key_l2", "look_stick_dead", "minimap_x", "music_files",
                               "nokey", "spawn"], log
            assert any(l.startswith("[defaults] menu.json: ") and l.endswith(" defaults") for l in log), log
            assert "denied" in next(l for l in log if '"editor"' in l), log
            assert len(log) == 9 and "built-in menu" not in err, log
        rc, out, err = dump(tmp, section)  # only the values differ: the layout is the same
        assert [l.split("\t")[:3] for l in out.decode().splitlines()] == \
               [l.split("\t")[:3] for l in menu_baseline("en").decode().splitlines()]

        def ignored(name, rc, out, err):  # one "ignored" line, then the built-in defaults
            log = [l for l in err.splitlines() if l.startswith("[defaults]")]
            assert rc == 0 and out == menu_baseline("en"), name
            assert len(log) == 2 and log[0].endswith("defaults ignored") and \
                log[1].startswith("[defaults] built-in: "), (name, log)

        # a defaults section of the wrong shape; the menu itself still loads
        for name, bad in (("array", []), ("section", {"all": 5}), ("string", "x")):
            ignored(name, *dump(tmp, bad))
        # a broken or oversized file
        good = menu_text(dict(base, defaults={"all": {"glitch_ring": 1}}))
        for name, data in (("truncated", good[: len(good) // 2]),
                           ("oversized", good + b" " * (65536 - len(good) + 1)),
                           ("version", good.replace(b'"version": 1', b'"version": 2')),
                           ("zero byte", good[:100] + b"\0" + good[101:])):
            ignored(name, *dump(tmp, None, raw=data))
        # a seeded fuzz of a file with defaults: never a crash, never a hang
        rng = random.Random(41)
        text = menu_text(dict(base, defaults=section))
        for _ in range(40):
            data = bytearray(text)
            for _ in range(rng.randint(1, 6)):
                at = rng.randrange(len(data))
                data[at] = rng.choice(b'{}[]",:\\-0a ') if rng.random() < 0.7 else rng.randrange(256)
            rc, out, err = dump(tmp, None, raw=bytes(data))
            assert rc == 0, err[-300:]
    return "defaults show in the dump, pc and switch override, bad entries are skipped"


def menu_bad_files():
    """name -> file bytes. Each one must be refused as a whole."""
    import random
    good = MENU_DEFAULT.read_bytes()
    return {
        "empty": b"",
        "truncated": good[: len(good) // 2],
        "oversized": good + b" " * (65536 - len(good) + 1),
        "nested": b'{"version":1,"x":' + b"[" * 100 + b"]" * 100 + b"}",
        "array": b"[1,2,3]",
        "binary": bytes(random.Random(7).randrange(256) for _ in range(3000)),
        "zero byte": good[:100] + b"\0" + good[101:],
        "version text": good.replace(b'"version": 1', b'"version": "1"'),
        "version 2": good.replace(b'"version": 1', b'"version": 2'),
        "label number": good.replace(b'"label": "Scale"', b'"label": 5'),
        "rows array": good.replace(b'"rows": {', b'"rows": [', 1),
        "many tokens": b'{"version":1,"x":[' + b",".join([b"1"] * 5000) + b"]}",
        # it keeps the defaults of the built-in file: only the menu is refused
        "no top rows": menu_text(dict(json.loads(good), categories=[{"id": "top", "rows": []}], rows={})),
        "trailing text": good + b" {}",
    }


def t_menu_json_broken(_o):
    """A broken, truncated, oversized, nested or wrongly typed menu.json is refused as a whole:
    one log line, the built-in menu, exit 0. A seeded fuzz of the default text never crashes."""
    import random
    if not MENU_EXE.is_file():
        raise Skip("Linux preset build is required (build/linux-static/sotn)")
    want = menu_baseline("en")
    good = MENU_DEFAULT.read_bytes()
    bad = menu_bad_files()
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "menu.json")
        for name, data in bad.items():
            Path(path).write_bytes(data)
            rc, out, err = menu_dump(tmp, "en")
            assert rc == 0, f"{name}: exit {rc}: {err[-300:]}"
            assert out == want, f"{name}: the dump is not the built-in menu"
            lines = [l for l in err.splitlines() if l.startswith("[menu] menu.json: ")]
            assert len(lines) == 1 and lines[0].endswith(", built-in menu"), f"{name}: log {lines}"
        os.remove(path)
        for name, make in (("fifo", os.mkfifo), ("directory", os.mkdir)):  # a FIFO must not block
            make(path)
            rc, out, err = menu_dump(tmp, "en")
            assert rc == 0 and out == want and "not a plain file, built-in menu" in err, f"{name}: {err[-300:]}"
            os.remove(path) if name == "fifo" else os.rmdir(path)
        rng = random.Random(2026)
        refused = 0
        for i in range(60):
            data = bytearray(good)
            for _ in range(rng.randint(1, 5)):
                at = rng.randrange(len(data))
                kind = rng.randrange(4)
                if kind == 0:
                    data[at] = rng.randrange(256)
                elif kind == 1:
                    del data[at:]
                elif kind == 2:
                    data[at] = rng.choice(b'{}[]",:\\-0a')
                else:
                    del data[at]
                if not data:
                    data = bytearray(b"{")
            Path(path).write_bytes(bytes(data))
            rc, out, err = menu_dump(tmp, "en")
            assert rc == 0 and out.startswith(b"# lang en"), f"fuzz {i}: exit {rc}: {err[-300:]}"
            if "built-in menu" in err:
                refused += 1
                # the defaults are read apart from the menu: a change there can show in the values
                if not any(l.startswith("[defaults]") and l.endswith("skipped") for l in err.splitlines()):
                    assert out == want, f"fuzz {i}: refused file but the dump is not the built-in menu"
        return f"{len(bad)} broken files, 60 fuzz files ({refused} refused)"


def t_menu_json_items(_o):
    """One wrong item is skipped with one log line and the rest of the file stays: a duplicate
    id, an unknown handler, an unknown ini key, a menu inside itself, an unknown row."""
    if not MENU_EXE.is_file():
        raise Skip("Linux preset build is required (build/linux-static/sotn)")
    want = menu_baseline("en")
    default = json.loads(MENU_DEFAULT.read_text())
    cases = []

    def case(name, edit, part):
        obj = json.loads(json.dumps(default))
        edit(obj)
        cases.append((name, menu_text(obj), part))

    def qol(o):
        return next(c for c in o["categories"] if c["id"] == "qol")["rows"]

    def add_row(o, rid, row):
        o["rows"][rid] = row
        qol(o).insert(0, rid)

    case("unknown handler", lambda o: add_row(o, "x1", {"type": "action", "label": "X", "handler": "nope"}),
         'row "x1": unknown handler')
    case("unknown ini", lambda o: add_row(o, "x2", {"type": "toggle", "label": "X", "ini": "nope_key"}),
         'row "x2": unknown ini key')
    case("text key", lambda o: add_row(o, "x3", {"type": "toggle", "label": "X", "ini": "spawn"}),
         'row "x3": unknown ini key')
    case("not a toggle key", lambda o: add_row(o, "x4", {"type": "toggle", "label": "X", "ini": "stick_dead"}),
         'row "x4": not a toggle key')
    case("unknown type", lambda o: add_row(o, "x5", {"type": "slider", "label": "X"}),
         'row "x5": unknown type')
    case("bad format", lambda o: add_row(o, "x6", {"type": "number", "label": "X", "ini": "stick_dead",
                                                   "format": "%s"}),
         'row "x6": format must hold one %d')
    case("key with a handler", lambda o: add_row(o, "x7", {"type": "choice", "label": "X", "ini": "voice"}),
         'row "x7": this key needs its custom row')
    case("menu in itself", lambda o: qol(o).insert(0, "cat_quality_of_life"), "opens its own page")
    case("page in a page", lambda o: qol(o).insert(0, {"id": "inner", "rows": ["back"]}),
         "category inside page")
    case("unknown row", lambda o: qol(o).insert(0, "no_such_row"), 'row "no_such_row" is not defined')
    with tempfile.TemporaryDirectory() as tmp:
        path = os.path.join(tmp, "menu.json")
        for name, text, part in cases:
            Path(path).write_bytes(text)
            rc, out, err = menu_dump(tmp, "en")
            assert rc == 0, f"{name}: exit {rc}"
            assert part in err, f"{name}: no log line with {part!r}: {err[-500:]}"
            assert "built-in menu" not in err, f"{name}: the whole file was refused: {err[-300:]}"
            assert out == want, f"{name}: the rest of the menu changed"
        # a duplicate id (a JSON object cannot hold one: edit the text): the first row stays
        text = MENU_DEFAULT.read_text().replace(
            ' "rows": {\n',
            ' "rows": {\n  "scale": {"type": "toggle", "ini": "hd_dump", "label": "DUPFIRST"},\n', 1)
        text = text.replace('  "cat_display": {',
                            '  "scale": {"type": "custom", "label": "DUPOTHER", "handler": "scale"},\n'
                            '  "cat_display": {', 1)
        Path(path).write_text(text)
        rc, out, err = menu_dump(tmp, "en")
        assert rc == 0 and 'row "scale": duplicate id' in err, err[-500:]
        assert "DUPFIRST" in out.decode() and "DUPOTHER" not in out.decode()
    return f"{len(cases) + 1} skipped items"


def t_menu_json_custom(_o):
    """A custom menu.json: rows reordered, one hidden, generic rows added for ini keys that have no
    row in the built-in menu (a toggle, a number, a choice); PC-only rows hidden on the Switch."""
    if not MENU_EXE.is_file():
        raise Skip("Linux preset build is required (build/linux-static/sotn)")
    obj = json.loads(MENU_DEFAULT.read_text())

    def page(pid):
        return next(c for c in obj["categories"] if c["id"] == pid)["rows"]

    display, qol, controls = page("display"), page("qol"), page("controls")
    display.insert(0, display.pop(display.index("hd_textures")))  # reorder: HD first
    display.remove("aspect")                                       # hide
    page("title_image").remove("aspect")                           # on the title screen too
    qol.insert(qol.index("warp_map") + 1, "quick_item")
    controls[controls.index("rumble") + 1:controls.index("rumble") + 1] = ["rumble_strength", "stereo_pan"]
    display.append("pc_note")
    obj["rows"].update({
        "quick_item": {"type": "toggle", "ini": "quick_item", "label": "POCKET ITEM",
                       "help": "THE POCKET SLOT OF THE EQUIP SCREEN."},
        "rumble_strength": {"type": "number", "ini": "rumble_strength", "step": 10, "format": "< %d%% >",
                            "label": "RUMBLE STRENGTH", "help": "VIBRATION STRENGTH IN PERCENT."},
        "stereo_pan": {"type": "choice", "ini": "stereo_pan", "label": "STEREO PAN", "help": "SOUND PANNING."},
        "pc_note": {"type": "toggle", "ini": "fps", "platform": "pc", "label": "FPS (PC)",
                    "help": "ONLY ON THE PC."},
        "not_listed": {"type": "toggle", "ini": "quick_item", "label": "NOT LISTED", "help": "H"},
    })

    def expect(switch):
        lines = menu_baseline("en", switch).decode().split("\n")
        head, rows = lines[:2], [l for l in lines[2:] if l]

        def at(prefix):
            return next(i for i, l in enumerate(rows) if l.startswith(prefix))

        hd = rows.pop(at("display\thd_textures\t"))
        rows.insert(at("display\t"), hd)
        aspect = rows.pop(at("display\taspect\t"))  # hidden: defined, listed nowhere
        rows.pop(at("title_image\taspect\t"))
        if not switch:
            rows.insert(at("display\tback\t") + 1, "display\tpc_note\tFPS (PC)\t< Off >\tONLY ON THE PC.")
        rows.insert(at("qol\twarp_map\t") + 1,
                    "qol\tquick_item\tPOCKET ITEM\t< On >\tTHE POCKET SLOT OF THE EQUIP SCREEN.")
        rows[at("controls\trumble\t") + 1:at("controls\trumble\t") + 1] = [
            "controls\trumble_strength\tRUMBLE STRENGTH\t< 100% >\tVIBRATION STRENGTH IN PERCENT.",
            "controls\tstereo_pan\tSTEREO PAN\t< Strong >\tSOUND PANNING."]
        rows.insert(at("none\t"), aspect.replace("display\t", "none\t", 1))  # defined before the others
        rows.append("none\tnot_listed\tNOT LISTED\t< On >\tH")
        return "\n".join(head + rows) + "\n"

    with tempfile.TemporaryDirectory() as tmp:
        Path(os.path.join(tmp, "menu.json")).write_bytes(menu_text(obj))
        for switch in (False, True):
            rc, out, err = menu_dump(tmp, "en", switch)
            assert rc == 0, err[-500:]
            got, want = out.decode().split("\n"), expect(switch).split("\n")
            n = next((i for i, (a, b) in enumerate(zip(got, want)) if a != b), min(len(got), len(want)))
            assert got == want, f"switch={switch}: line {n + 1}\n  got:  {got[n:n + 1]}\n  want: {want[n:n + 1]}"
            assert "built-in menu" not in err and "skipped" not in err, err[-500:]
    return "reorder, hide, 3 added rows, platform filter"


def t_menu_lang_unit(_o):
    """The translation file parser alone (src/pc/menu_lang_test.c): bad UTF-8, bad escapes, limits,
    skipped entries, FIFO and folder, and a seeded fuzz run. Built with ASan and UBSan when the
    compiler has them."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "menu_lang_test")
        base = [cc, "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-Isrc/pc",
                "src/pc/menu_lang.c", "src/pc/menu_lang_test.c", "-o", exe]
        san = sh(base[:1] + ["-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] + base[1:],
                 cwd=REPO)
        note = "ASan and UBSan"
        if san.returncode != 0:
            plain = sh(base, cwd=REPO)
            assert plain.returncode == 0, "compile: " + plain.stderr[-3000:]
            note = "no sanitizers"
        r = sh([exe])
        assert r.returncode == 0 and "menu_lang_test ok" in r.stdout, (r.stdout + r.stderr)[-1500:]
        return note


MENU_LANG_TOOL = os.path.join(REPO, "tools", "lang", "menu_lang.py")


def menu_lang_export(lang, path):
    """The translation file of a language: uk and es from their port words, en from the layout."""
    if lang == "en":
        rows = json.loads(MENU_DEFAULT.read_text())["rows"]
        obj = {}
        for rid, r in rows.items():
            for key, field in ((rid, "label"), (rid + ".help", "help")):
                if r.get(field):
                    obj[key] = r[field]
        # a category row that takes its text from its page: the page's text under the row id
        pages = {c["id"]: c for c in json.loads(MENU_DEFAULT.read_text())["categories"]}
        for rid, r in rows.items():
            if r.get("opens") and rid not in obj:
                obj[rid], obj[rid + ".help"] = pages[r["opens"]]["label"], pages[r["opens"]]["help"]
        Path(path).write_text(json.dumps(obj, indent=1))
        return
    r = sh([sys.executable, MENU_LANG_TOOL, "export", lang, "-o", path])
    assert r.returncode == 0, r.stdout + r.stderr


def swap_field(baseline, row, field, text):
    """The baseline dump with one field (2 label, 4 help) of every line of this row id replaced."""
    out = []
    for line in baseline.decode().split("\n"):
        f = line.split("\t")
        if len(f) == 5 and f[1] == row and not line.startswith("#"):
            f[field] = text
            line = "\t".join(f)
        out.append(line)
    return "\n".join(out).encode()


def t_menu_lang(_o):
    """The translation file lang/<xx>/menu.json (docs/MENU_JSON.md). A file with exactly today's words
    of uk and es (made by menu_lang.py export), and the English texts of the layout, gives the byte
    equal dumps of every baseline. A changed word changes only its field. A broken, oversized,
    non-UTF-8, FIFO or folder file is ignored with one log line; a wrong entry is skipped; a fuzz run
    never crashes. The loose lang/uk/menu.json and lang/es/menu.json are read without --menu-lang."""
    import random
    if not MENU_EXE.is_file():
        raise Skip("Linux preset build is required (build/linux-static/sotn)")
    es_pack = Path(REPO) / "build/lang/es"
    if es_pack.is_dir() and not (es_pack / "cmap.bin").is_file():
        raise Skip("the es pack in build/lang/es is old (no cmap.bin): SOTN_LANG=es sotn_lang.py pack")
    done = 0
    with tempfile.TemporaryDirectory() as tmp:
        if es_pack.is_dir():
            os.makedirs(os.path.join(tmp, "lang"))
            os.symlink(es_pack, os.path.join(tmp, "lang", "es"))
        files = {}
        for lang in ("en", "uk", "es"):
            files[lang] = os.path.join(tmp, f"{lang}.json")
            menu_lang_export(lang, files[lang])
            for switch in (False, True):
                rc, out, err = menu_dump(tmp, lang, switch, ["--menu-lang", files[lang]])
                if rc == 3:
                    break
                assert rc == 0, f"{lang} exit {rc}: {err[-400:]}"
                assert out == menu_baseline(lang, switch), f"{lang} switch={switch}: the dump differs"
                assert "texts" in err and "ignored" not in err and "skipped" not in err, err[-600:]
                done += 1
        langs = [l for l in ("en", "uk", "es") if not (l == "es" and not es_pack.is_dir())]
        # a changed label, a changed help; en drops the letter it has no font for
        want = {"en": ("shut é", "shut ", "shut it."),"uk": ("ТЕСТ", "34 25 23 34", "34 25 23 34"),
                "es": ("ТЕСТ", None, None)}
        for lang in langs:
            if lang == "es":  # es has no Cyrillic cells: Latin letters, which are the same cells in uk
                want["es"] = ("TEST", "34 25 33 34", "34 25 33 34")
            label, label_out, help_out = want[lang]
            obj = json.loads(Path(files[lang]).read_text())
            obj["close"], obj["close.help"] = label, label if lang != "en" else "shut it."
            Path(os.path.join(tmp, "changed.json")).write_text(json.dumps(obj, ensure_ascii=False), encoding="utf-8")
            rc, out, err = menu_dump(tmp, lang, False, ["--menu-lang", os.path.join(tmp, "changed.json")])
            assert rc == 0, err[-400:]
            exp = swap_field(swap_field(menu_baseline(lang), "close", 2, label_out), "close", 4, help_out)
            assert out == exp, f"{lang}: a changed word does not change exactly its fields"
            if lang == "en":
                assert "no font cell for U+00E9" in err and err.count("no font cell") == 1, err[-400:]
        # a loose lang/<xx>/menu.json is read without --menu-lang: uk with its compiled pack, es beside its pack
        loose = os.path.join(tmp, "loose")
        os.makedirs(os.path.join(loose, "lang", "uk"))
        shutil.copy(files["uk"], os.path.join(loose, "lang", "uk", "menu.json"))
        obj = json.loads(Path(files["uk"]).read_text())
        obj["back"] = "ТЕСТ"
        Path(os.path.join(loose, "lang", "uk", "menu.json")).write_text(json.dumps(obj, ensure_ascii=False),
                                                                        encoding="utf-8")
        rc, out, err = menu_dump(loose, "uk")
        assert rc == 0 and out == swap_field(menu_baseline("uk"), "back", 2, "34 25 23 34"), err[-400:]
        if es_pack.is_dir():
            os.makedirs(os.path.join(loose, "lang", "es"))
            for f in es_pack.iterdir():
                os.symlink(f, os.path.join(loose, "lang", "es", f.name))
            shutil.copy(files["es"], os.path.join(loose, "lang", "es", "menu.json"))
            rc, out, err = menu_dump(loose, "es")
            assert rc == 0 and out == menu_baseline("es") and "texts" in err, err[-400:]
        # a file that is wrong as a whole: ignored, one log line, the words of the pack stay
        good = Path(files["uk"]).read_bytes()
        bad = {
            "empty": b"", "array": b"[1,2]", "truncated": good[: len(good) // 2],
            "oversized": good + b" " * (65536 - len(good) + 1),
            "latin1": b'{"back": "\xe9"}', "overlong": b'{"back": "\xc0\x80"}', "surrogate": b'{"back": "\xed\xa0\x80"}',
            "zero byte": good[:50] + b"\0" + good[51:],
            "binary": bytes(random.Random(5).randrange(256) for _ in range(2000)),
            "nested": b'{"a": ' + b"[" * 3000 + b"]" * 3000 + b"}",
            "many keys": b"{" + b",".join(b'"k%d": "x"' % i for i in range(700)) + b"}",
        }
        path = os.path.join(tmp, "bad.json")
        for name, data in bad.items():
            Path(path).write_bytes(data)
            rc, out, err = menu_dump(tmp, "uk", False, ["--menu-lang", path])
            assert rc == 0 and out == menu_baseline("uk"), f"{name}: exit {rc} or the dump changed: {err[-300:]}"
            lines = [l for l in err.splitlines() if l.startswith("[menu] ") and "bad.json" in l]
            assert len(lines) == 1 and lines[0].endswith(", ignored"), f"{name}: log {lines}"
        os.remove(path)
        for name, make in (("fifo", os.mkfifo), ("directory", os.mkdir)):  # a FIFO must not block
            make(path)
            rc, out, err = menu_dump(tmp, "uk", False, ["--menu-lang", path])
            assert rc == 0 and out == menu_baseline("uk") and "not a plain file, ignored" in err, f"{name}: {err[-300:]}"
            os.remove(path) if name == "fifo" else os.rmdir(path)
        rc, out, err = menu_dump(tmp, "uk", False, ["--menu-lang", os.path.join(tmp, "no_such.json")])
        assert rc == 0 and out == menu_baseline("uk") and "no_such" not in err, "a missing file is normal"
        # a wrong entry: skipped with one line, the rest stays
        Path(path).write_text('{"back": "ТЕСТ", "back": "X", "nope": "X", "bad key": "X", "close": 5, '
                              '"scale": "", "hd_dump": "ТЕСТ ТЕСТ ТЕСТ ТЕСТ ТЕСТ ТЕСТ ТЕСТ ТЕСТ ТЕСТ ТЕСТ ТЕСТ ТЕСТ ТЕСТ ТЕСТ ТЕСТ ТЕСТ"}',
                              encoding="utf-8")
        rc, out, err = menu_dump(tmp, "uk", False, ["--menu-lang", path])
        assert rc == 0 and out == swap_field(menu_baseline("uk"), "back", 2, "34 25 23 34"), err[-500:]
        for part in ('"back": duplicate key', '"nope" matches no row or page', '"bad key": bad key',
                     '"close": the value is not a string', '"scale": the text is empty',
                     '"hd_dump": the text is too long'):
            assert part in err, f"no log line with {part!r}: {err[-700:]}"
        # a seeded fuzz of the uk file
        rng, ignored = random.Random(2026), 0
        for i in range(60):
            data = bytearray(good)
            for _ in range(rng.randint(1, 5)):
                at = rng.randrange(len(data))
                kind = rng.randrange(8)  # mostly ASCII changes: a raw byte in a Cyrillic letter refuses the file
                if kind == 0:
                    data[at] = rng.randrange(256)
                elif kind == 1:
                    del data[at:]
                elif kind in (2, 3):
                    data[at] = rng.choice(b'{}[]",:\\-0a')
                elif kind in (4, 5):
                    data[at:at] = rng.choice((b'\\u0416', b'\\ud800', b'\\"', b'"x":"', b" "))
                else:
                    data[at:at + 1] = b"" if data[at] < 128 else data[at:at + 1]
                if not data:
                    data = bytearray(b"{")
            Path(path).write_bytes(bytes(data))
            rc, out, err = menu_dump(tmp, "uk", False, ["--menu-lang", path])
            assert rc == 0 and out.startswith(b"# lang uk"), f"fuzz {i}: exit {rc}: {err[-300:]}"
            if re.search(r"bad\.json: [^\"\n]*, ignored$", err, re.M):  # not a '"id" matches no row' line
                ignored += 1
                assert out == menu_baseline("uk"), f"fuzz {i}: refused file but the dump changed"
    return f"{done} dumps equal, changed words, loose files, {len(bad)} broken files, 60 fuzz ({ignored} refused)"


KNOWN_WIDTH = os.path.join(REPO, "tools", "lang", "menu_width_known.txt")


def t_menu_width(_o):
    """tools/lang/menu_lang.py width on the shipped menu in en, uk and es: no row is wider than the box
    except the ones in tools/lang/menu_width_known.txt (they print as warnings); the widths agree with
    the baselines of menu_dump. Then the tool on a menu and a translation file of the owner's kind:
    a label that is too long is flagged, a short one is not."""
    tool = [sys.executable, MENU_LANG_TOOL, "width"]
    r = sh(tool + ["--dump", "--known", KNOWN_WIDTH])
    assert r.returncode == 0 and "menu width: ok" in r.stdout, r.stdout[-2500:] + r.stderr[-500:]
    known = r.stdout.count("WARN known")
    assert "MISMATCH" not in r.stdout and "OVER " not in r.stdout, r.stdout[-1500:]
    with tempfile.TemporaryDirectory() as tmp:
        tr = os.path.join(tmp, "tr.json")
        menu_lang_export("uk", tr)
        r = sh(tool + ["--lang", "uk", "--translation", tr, "--known", KNOWN_WIDTH])
        assert r.returncode == 0, r.stdout[-1500:]
        obj = json.loads(Path(tr).read_text())
        obj["scale"] = "Дуже довга назва масштабу картинки"  # 34 letters, 272 px
        Path(tr).write_text(json.dumps(obj, ensure_ascii=False), encoding="utf-8")
        r = sh(tool + ["--lang", "uk", "--translation", tr, "--known", KNOWN_WIDTH])
        assert r.returncode == 1 and "display/scale" in r.stdout and "OVER" in r.stdout, r.stdout[-1500:]
        # the owner's own menu.json: a row added with a long English label under en (6 px a letter)
        obj = json.loads(MENU_DEFAULT.read_text())
        obj["rows"]["quick_item"] = {"type": "toggle", "ini": "quick_item", "label": "POCKET ITEM " + "X" * 28}
        obj["categories"][1]["rows"].insert(0, "quick_item")
        menu = os.path.join(tmp, "menu.json")
        Path(menu).write_text(json.dumps(obj))
        r = sh(tool + ["--lang", "en", "--menu", menu, "--platform", "pc"])
        assert r.returncode == 1 and "display/quick_item" in r.stdout, r.stdout[-800:]
    return f"{known} known overflows as warnings, widths agree with the dumps"


def t_spanish_gameover_assets(_o):
    import importlib.util
    root = Path(REPO) / "tools/lang/textures/es"
    for suffix, wide in (("", False), ("_169", True)):
        stem = "gameover_es" + suffix + "__640_0_128x240_8_ba7f2e46"
        w, h = png_size(root / (stem + ".png"))
        assert (w * 3 > h * 4) == wide, (stem, w, h)
        data = (root / (stem + ".hdt")).read_bytes()
        assert data[:8] == b"PSYZHDT1" and len(data) >= 28, stem
        fmt, hw, hh, levels, codec, raw, packed = struct.unpack_from("<IHHHHII", data, 8)
        assert (hw, hh) == (w, h) and fmt in (1, 3) and levels and codec in (0, 1), stem
        assert raw and packed == len(data) - 28, stem
    module_path = Path(REPO) / "tools/lang/es/gameover_lowres.py"
    spec = importlib.util.spec_from_file_location("gameover_lowres", module_path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    fake = bytearray(0x1A200)
    colors = [(i & 31) * 0x421 for i in range(256)]
    colors[1] = 0x8000  # visible black shares its RGB with transparent 0x0000
    struct.pack_into("<256H", fake, 0x1A000, *colors)
    rec = mod.records(lambda _: fake, REPO, lambda _: 0xBA7F2E46)
    assert len(rec) == 1 and rec[0]["name"] == "go_es_low"
    assert (rec[0]["x"], rec[0]["y"], rec[0]["w"], rec[0]["h"]) == (640, 0, 128, 240)
    assert len(rec[0]["le"]) == 256 * 240 and len(set(rec[0]["le"])) > 1
    used = set(rec[0]["le"])
    assert all(colors[i] != 0 for i in used)
    from PIL import Image
    with tempfile.TemporaryDirectory() as tmp:
        fixture = Path(tmp) / root.relative_to(REPO) / (
            "gameover_es__640_0_128x240_8_ba7f2e46.png")
        fixture.parent.mkdir(parents=True)
        Image.new("RGB", (256, 240), "black").save(fixture)
        black = mod.records(lambda _: fake, tmp, lambda _: 0xBA7F2E46)[0]["le"]
        assert set(black) == {1}, set(black)
    return "HD pairs match; 1x uses visible CLUT entries, including black"


def t_small_save_width(_o):
    """Compile the real text layout and check its boxes against the menu geometry."""
    cc = shutil.which("cc")
    if not cc:
        raise Skip("no C compiler")
    repo = Path(REPO)
    src = (repo / "src/st/sel/select.c").read_text(encoding="utf-8")
    constants = re.search(r"enum \{\s+SMALL_SAVE_X\b.*?\};", src, re.S)[0]
    values = {name: int(value, 0) for name, value in
              re.findall(r"(SMALL_\w+)\s*=\s*(0x[0-9A-Fa-f]+|\d+)", constants)}

    def function(name):
        return re.search(rf"^\w[^\n]*\b{name}\([^;]*?\)\s*\{{.*?^\}}", src, re.M | re.S)[0]

    def panel(name, offset=0):
        body = function(name)
        if name == "SetSaveWindow":
            body = body.split("return;", 1)[0]
        args = re.search(r"SetTexturedPrimRect\(prim,\s*"
                         r"(SMALL_\w+),\s*(?:y \+ )?(SMALL_\w+),\s*"
                         r"(SMALL_\w+),\s*(SMALL_\w+), 0, 0\);", body)
        assert args and not re.search(r"prim->x[0123]\s*=", body), name
        x, y, w, h = [values[key] for key in args.groups()]
        assert (w, h) == (176, 80), (name, w, h)
        return x, y + offset, w, h

    def overlap(a, b):
        x, y, w, h = a
        u, v, p, q = b
        return x < u + p and u < x + w and y < v + q and v < y + h

    def inside(a, b):
        x, y, w, h = a
        u, v, p, q = b
        return u <= x and v <= y and x + w <= u + p and y + h <= v + q

    select = function("func_801ADF94")
    copy_step = src.split("case Upd_Eng_84:", 1)[1]
    y_offset = int(re.search(r"func_801ADF94\(2, (\d+)\)", copy_step)[1])
    stride = int(re.search(r"y = yOffset \* (0x[0-9A-F]+);", select)[1], 0)
    top = panel("func_801AE6D0")
    bottom = panel("SetSaveWindow", y_offset * stride)
    single = panel("SetSaveWindow")
    assert not overlap(top, bottom), (top, bottom)

    obstacles = []
    for card in ("GFX_WND_CARD_1", "GFX_WND_CARD_2"):
        rect = src.split(f"prim = &g_PrimBuf[D_801BAF18[{card}][0]];", 1)[1]
        rect = rect.split("func_801B1D88", 1)[0]
        obstacles.append(tuple(int(re.search(fr"prim->{k} = (0x[0-9A-F]+);",
                                              rect)[1], 0)
                               for k in ("x0", "y0", "u1", "v1")))
    hints = re.findall(r"DrawHint8x8\(STR_(\w+), (0x\w+), (0x\w+), 1\);", select)
    # The first calls are the actual port positions. Reserve eight cells for
    # the localized hints (the English hints have six).
    assert [name for name, *_ in hints[:3]] == ["SELECT", "DECIDE", "CANCEL"]
    obstacles += [(int(x, 0), int(y, 0) - 3, 8 * 8, 11) for _, x, y in hints[:3]]
    for rect in (single, top, bottom):
        assert not any(overlap(rect, other) for other in obstacles), (rect, obstacles)
    for dialog, x, y in re.findall(
            r'DrawString16x16\("(.*)", (0x\w+|\d+), (?:y \+ )?(0x\w+|\d+)(?: \+ y)?, 1\);',
            select):
        for offset, rect in ((0, single), (y_offset * stride, bottom)):
            box = int(x, 0), int(y, 0) + offset, len(dialog) * 16, 16
            assert inside(box, rect), (dialog, box, rect)

    langs = [("en", {"45": "Richter", "46": "Maria", "657": "Name",
                     "658": "Place", "659": "Time", "660": "Map",
                     "661": "Replay", "662": "Clear", "663": "Level",
                     "664": "Gold"}, [])]
    for code, prefix in (("uk", "ua"), ("es", "es")):
        lang = repo / "tools/lang" / code
        words = json.loads((lang / (prefix + "_port.json")).read_text(encoding="utf-8"))
        zones = json.loads((lang / (prefix + "_zones.json")).read_text(encoding="utf-8"))
        langs.append((code, words, [v for k, v in zones.items() if not k.startswith("_")]))

    def cells(text):
        # Preserve spaces and one input byte per translated cell.
        return bytes(32 if c == " " else 88 for c in text) + b"\xff"

    queue = (repo / "src/pc/port_menu.c").read_text()
    cap = int(re.search(r"} queued\[(\d+)\]", queue)[1])
    with tempfile.TemporaryDirectory() as tmp:
        names = ("DrawCheatMark", "SummaryCells", "CellCount", "SummaryText",
                 "SummaryAscii", "SummaryWord", "SmallLineLength",
                 "SmallNextLine", "SmallNumber", "DrawSmallSave")
        (Path(tmp) / "small_save_impl.h").write_text(
            "\n\n".join((constants, *(function(n) for n in names))), encoding="utf-8")
        exe = os.path.join(tmp, "small_save_layout")
        result = sh([cc, "-std=c99", "-I", tmp, os.path.join(HERE, "small_save_layout.c"),
                     "-o", exe])
        assert result.returncode == 0, result.stderr[-3000:]
        for code, words, zones in langs:
            word_cells = [cells(words[str(i)]) for i in (45, 46, *range(657, 665))]
            max_cells = 0
            for zone in ("", *zones):
                for kind in (1, 2):
                    result = sh([exe, str(kind), cells(zone), str(bottom[1]), *word_cells])
                    assert result.returncode == 0, (code, zone, result.stderr)
                    boxes = [tuple(map(int, line.split())) for line in result.stdout.splitlines()]
                    for index, box in enumerate(boxes):
                        assert inside(box, bottom), (code, zone, box)
                        assert not any(overlap(box, other) for other in boxes[:index]), (
                            code, zone, box, boxes[:index])
                    first = bottom[1] + values["SMALL_SAVE_FIRST_ROW"] - 3
                    row_h = values["SMALL_SAVE_ROW_H"]
                    if code == "uk" and kind == 2:
                        right = bottom[0] + bottom[2] - values["SMALL_SAVE_RIGHT"]
                        widths = [w for x, y, w, _ in boxes if x + w == right
                                  and y in (first, first + row_h)]
                        assert widths == [len("Друге") * 8, len("проходження") * 8]
                    if zone:
                        zone_boxes = [box for box in boxes if
                                      box[1] in (first + 2 * row_h, first + 3 * row_h)]
                        drawn = sum(box[2] // 8 for box in zone_boxes) - len(words["658"])
                        assert drawn >= len(zone) - 1, (code, zone, drawn)
                    max_cells = max(max_cells, sum((w + 7) // 8 for _, _, w, _ in boxes))
            # Reserve all block marks and a full eight cells per hint.
            assert max_cells * 2 + 2 * 15 + 3 * 8 <= cap, (code, max_cells, cap)
    return "real panel, card and hint bounds fit; text and copy queue checked in en, uk, es"


def t_ring_decode(_o):
    r = sh([sys.executable, os.path.join(REPO, "tools", "pc", "ring_decode.py"), "selftest"])
    assert r.returncode == 0 and "selftest ok" in r.stdout, (r.stdout + r.stderr)[-800:]


def t_ring_decode_browser(_o):
    if not shutil.which("node"):
        raise Skip("Node.js is required for the browser decoder test")
    r = sh([sys.executable, os.path.join(HERE, "ring_decode_browser.py")])
    assert r.returncode == 0, (r.stdout + r.stderr)[-1200:]
    return r.stdout.strip()


def t_ringview(_o):
    r = sh([sys.executable, os.path.join(REPO, "tools", "pc", "ringview.py"), "selftest"])
    assert r.returncode == 0 and "selftest ok" in r.stdout, (r.stdout + r.stderr)[-800:]


def t_room_stitch(_o):
    """src/pc/room_stitch_test.c: the asset-free tests (pair list parser, replay fingerprint,
    ArrivalDx, graphics bank overlap); the pair scan of every stage too when assets/st exists."""
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not cc:
        raise Skip("no C compiler")
    psyz_include = Path(REPO) / "tools" / "psyz" / "psyz" / "include"
    if not psyz_include.is_dir():
        raise Skip("tools/psyz is not initialized")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "room_stitch_test")
        r = sh([cc, "-O1", "-w", "-Iinclude", "-Isrc/dra", "-Isrc/pc", "-I", str(psyz_include),
                "-DPLATFORM_PSYZ", "-D_internal_version_us", "-D__psyz",
                "src/pc/room_stitch_test.c", "-o", exe], cwd=REPO)
        assert r.returncode == 0, "compile: " + r.stderr[-1500:]
        r = sh([exe, "--offline"], cwd=REPO)
        assert r.returncode == 0, (r.stdout + r.stderr)[-1500:]
        if (Path(REPO) / "assets" / "st").is_dir():
            r = sh([exe, "src/dra/5087C.c", "assets/st"], cwd=REPO)
            assert r.returncode == 0, (r.stdout + r.stderr)[-1500:]
        else:
            return "offline part only (no assets/st)"


def t_ost_map(_o):
    r = sh([sys.executable, "-I", os.path.join(REPO, "tools", "music", "ost_map_test.py")])
    assert r.returncode == 0, (r.stdout + r.stderr)[-1200:]


OFFLINE = [t_room_music, t_spanish_gameover_assets,t_small_save_width, t_lang_selftest, t_cheat_save, t_saturn_maria_fidelity, t_saturn_sym_case, t_saturn_assets, t_wide_maths, t_room_fog, t_room_light, t_room_stitch_rank, t_full_map, t_map_hints, t_room_patch, t_room_patch_gen, t_room_patch_stage_names, t_web_serve, t_web_panel, t_music_bar, t_audio_swap, t_audio_mix, t_hwtest, t_wide_decide, t_sfx_panel, t_sound_settings, t_haptic, t_ftp_server, t_sfx_rumble, t_equip_sort, t_music_hall_layout, t_minimap, t_second_screen, t_ini_docs, t_edge_fill_table, t_edge_fill_rows, t_castle_map, t_rumble_tables, t_ini_defaults_json, t_no_pause, t_ini_round_trip,
           t_full_map_clip, t_saturn_balance, t_move_stats, t_menu_dump, t_menu_json_unit, t_menu_json_default, t_menu_json_broken, t_menu_json_defaults,
           t_stitch_editor, t_menu_editor, t_menu_editor_artifact, t_menu_editor_preview, t_menu_json_items, t_menu_json_custom, t_menu_lang_unit, t_menu_lang, t_menu_width, t_prim_alloc, t_dialogue_pad, t_simple_spells, t_quick_item, t_kill_stats, t_bestiary, t_script_tables, t_hd_names, t_hd_parity,
           t_stock_guard_selftest, t_no_stock_in_git, t_pcdata_runs, t_ring_decode, t_ring_decode_browser, t_ringview, t_ost_map, t_room_stitch]


def main(argv):
    if not argv or argv[0] in ("-h", "--help"):
        sys.exit(__doc__)
    levels = [a for a in argv if a in ("offline", "game", "build")]
    o = {"textures": None, "k": ""}
    if "--textures" in argv:
        o["textures"] = argv[argv.index("--textures") + 1]
    if "-k" in argv:
        o["k"] = argv[argv.index("-k") + 1]
    if not levels:
        sys.exit(__doc__)
    planned = [lv for lv in levels if lv != "offline"]
    if planned:
        print("level", " and ".join(planned), "is PLANNED: no tests yet (docs/TESTING.md)")
        sys.exit(2)
    fails = 0
    for t in OFFLINE:
        name = t.__name__[2:]
        if o["k"] not in name:
            continue
        try:
            note = t(o)
            print(f"PASS {name}" + (f": {note}" if note else ""))
        except Skip as e:
            print(f"SKIP {name}: {e}")
        except AssertionError as e:
            fails += 1
            print(f"FAIL {name}: {e}")
        except Exception as e:  # a broken test is a failure too
            fails += 1
            print(f"FAIL {name}: {type(e).__name__}: {e}")
    print("failed:", fails)
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main(sys.argv[1:])
