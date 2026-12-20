#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The data of tools/stitch_editor/stitch_editor.html (the room stitch pair editor).

The page is one file with no network use. Its data is candidates.json, inlined between the marks
/*DATA*/ and /*END*/: per stage the rooms (map cells) and every pair of side-by-side rooms of the
same height with the result of the checks of src/pc/room_stitch.c.

usage: build_page.py [--check] [--scan REPO [--edge-fill FILE]]
  (none)       inline candidates.json into stitch_editor.html
  --check      write nothing; exit 1 when the page does not hold candidates.json
  --scan REPO  first make candidates.json: compile src/pc/room_stitch_test.c of this tree and run it
               with --json on the extracted tables of REPO (assets/st, and
               build/switch/saturn_stitches/assets when it is there; REPO also gives tools/psyz).
               The assets are not in git, so --check cannot do this step.
  --edge-fill  with --scan: a seam art scan (research/room_stitch/edge_fill_scan.json) that gives
               "art" (SEAMLESS, NEAR, VISIBLE, IMPOSSIBLE) to the pairs with a one-cell room

Classes ("cls") of a pair, from the reason the checks give:
  ok       it merges
  boss     it merges after the boss of a door cell in it is defeated
  wall     the border is closed (no walk across it)
  never    a save, loading or redirect room, another tile set or palette, a boss stage
  blocked  another check fails (layers, graphics banks, entity slots): a code change could lift it
"""
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
PAGE = HERE / "stitch_editor.html"
DATA = HERE / "candidates.json"
NEVER = {"a save, loading or redirect room", "the tile sets differ", "the room palettes differ",
         "a boss stage"}
BOSS = "a boss door cell, the boss is not defeated"
ART = ["SEAMLESS", "NEAR", "VISIBLE", "IMPOSSIBLE"]  # best to worst


def cls(why, done):
    if not why:
        return "ok"
    if why == BOSS and not done:
        return "boss"
    last = done or why
    return "never" if last in NEVER else "wall" if last == "the border is closed" else "blocked"


def scan(assets_repo, edge_fill):
    cc = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    assert cc, "no C compiler"
    st = assets_repo / "assets/st"
    sat = assets_repo / "build/switch/saturn_stitches/assets"
    assert st.is_dir(), f"no extracted tables in {st}"
    with tempfile.TemporaryDirectory() as tmp:
        exe, out = Path(tmp) / "room_stitch_test", Path(tmp) / "scan.json"
        subprocess.run([cc, "-O1", "-w", "-Iinclude", "-Isrc/dra", "-Isrc/pc",
                        "-I", str(assets_repo / "tools/psyz/psyz/include"),
                        "-DPLATFORM_PSYZ", "-D_internal_version_us", "-D__psyz",
                        "src/pc/room_stitch_test.c", "-o", str(exe)], cwd=REPO, check=True)
        subprocess.run([str(exe), "--json", str(out), str(REPO / "src/dra/5087C.c"), str(st)]
                       + ([str(sat)] if sat.is_dir() else []),
                       cwd=REPO, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        stages = json.loads(out.read_text(encoding="utf-8"))
    art = {}  # (stage, left room, right room) -> the worst class of its rows
    for r in json.loads(Path(edge_fill).read_text(encoding="utf-8")) if edge_fill else []:
        if r["neighbour"] is None or r["cls"] not in ART:
            continue
        key = (r["stage"], r["room"], r["neighbour"]) if r["side"] == "R" else (r["stage"], r["neighbour"], r["room"])
        art[key] = max(art.get(key, r["cls"]), r["cls"], key=ART.index)
    for s in stages:
        for p in s["pairs"]:
            p["cls"] = cls(p["why"], p["why_done"])
            if (s["stage"], p["a"], p["b"]) in art:
                p["art"] = art[(s["stage"], p["a"], p["b"])]
    stages = [s for s in stages if s["rooms"]]
    lines = ",\n".join("  " + json.dumps(s, separators=(",", ":")) for s in stages)
    DATA.write_text('{"version": 1, "stages": [\n' + lines + "\n]}\n", encoding="utf-8", newline="\n")
    print(f"wrote {DATA} ({len(stages)} stages, {sum(len(s['pairs']) for s in stages)} pairs)")


def page():
    """The page text with candidates.json inlined."""
    text = PAGE.read_text(encoding="utf-8")
    head, rest = text.split("/*DATA*/", 1)
    tail = rest.split("/*END*/", 1)[1]
    data = json.dumps(json.loads(DATA.read_text(encoding="utf-8")), separators=(",", ":"), ensure_ascii=True)
    return text, head + "/*DATA*/" + data.replace("</", "<\\/") + "/*END*/" + tail


def main(argv):
    if "--scan" in argv:
        fill = argv[argv.index("--edge-fill") + 1] if "--edge-fill" in argv else None
        scan(Path(argv[argv.index("--scan") + 1]).resolve(), fill)
    old, new = page()
    if "--check" in argv:
        if old != new:
            sys.exit("stitch_editor.html does not hold candidates.json: run tools/stitch_editor/build_page.py")
        print("stitch_editor.html is current")
    elif old != new:
        PAGE.write_text(new, encoding="utf-8", newline="\n")
        print(f"wrote {PAGE} ({len(new.encode('utf-8'))} bytes)")
    else:
        print("stitch_editor.html is current")


if __name__ == "__main__":
    main(sys.argv[1:])
