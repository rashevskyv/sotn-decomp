#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The port menu is one overlay over the display (port_menu.c OverlaySpace):
its box and the help plates under it must not move with the game frame.
Hidden runs (drive.py, uk): compare the box and help plates over the title,
file select and gameplay in 16:9 and 4:3 at 1280x720. Repeat gameplay at
1920x1080 with the rounded-up overlay unit of five pixels.

usage: tools/test/menu_overlay.py [<build dir>]   (default: build/linux-static)
env:   SOTN_TEST_OUT (default ~/sotn/runs/test/menu_overlay), and drive.py's
Needs Pillow, Xvfb and xdotool, as drive.py.
"""
import os
import subprocess
import sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.expanduser(os.environ.get("SOTN_TEST_OUT", "~/sotn/runs/test/menu_overlay"))
OPEN = ["h:1+2:0.3", "w:1.5"]  # L3+R3 (keys 1 and 2) opens the port menu
RUNS = {  # name: aspect, game arguments, steps to the shot
    "title": ("auto", "", ["w:15", "f", "w:2"] + OPEN),
    "select": ("auto", "", ["w:15", "f", "w:2", "k:Return", "w:4"] + OPEN),
    "play": ("auto", "--stage no0", ["w:15", "f", "w:6"] + OPEN),
    "play43": ("4:3", "--stage no0", ["w:15", "f", "w:6"] + OPEN),
}


def runs(px, w, y, rgb, min_len):
    """The runs of x on row y in colour rgb (PSX 5-bit: compared >> 3)."""
    want, out, x = tuple(c >> 3 for c in rgb), [], 0
    while x < w:
        s = x
        while x < w and tuple(c >> 3 for c in px[x, y][:3]) == want:
            x += 1
        if x - s >= min_len:
            out.append((s, x))
        x += 1
    return out


def layout(path, unit):
    """(box x0, x1, top, bottom, plates x0, x1) in overlay units, or None."""
    im = Image.open(path).convert("RGB")
    (w, h), px = im.size, im.load()
    top = next((y for y in range(h) if runs(px, w, y, (200, 200, 200), w // 6)), None)
    if top is None:
        return None
    x0, x1 = runs(px, w, top, (200, 200, 200), w // 6)[0]
    bottom = top
    while bottom + 1 < h and tuple(c >> 3 for c in px[x0, bottom + 1][:3]) == (25, 25, 25):
        bottom += 1
    # the hint and help plates (8, 8, 24): 30 units under the box, above the
    # SOUND/RUMBLE plates
    rs = [r for y in range(bottom + 1, min(h, bottom + 1 + 30 * unit))
          for r in runs(px, w, y, (8, 8, 24), w // 8)]
    if not rs:
        return None
    ox, oy = (w - 256 * unit) // 2, (h - 240 * unit) // 2
    return ((x0 - ox) / unit, (x1 - ox) / unit,
            (top - oy) / unit, (bottom + 1 - oy) / unit,
            (min(r[0] for r in rs) - ox) / unit,
            (max(r[1] for r in rs) - ox) / unit)


def main():
    build = sys.argv[1] if len(sys.argv) > 1 else None
    subprocess.run(["bash", os.path.join(HERE, "setup.sh")] + ([build] if build else []),
                   check=True, stdout=subprocess.DEVNULL)
    os.makedirs(OUT, exist_ok=True)
    got = {}
    cases = [(name, "1280x720", 3, run) for name, run in RUNS.items()]
    cases.append(("play1080", "1920x1080", 5, RUNS["play"]))
    for name, display, unit, (aspect, args, steps) in cases:
        ini = os.path.join(OUT, name + ".ini")
        with open(ini, "w") as f:
            f.write("scale = 3\nfullscreen = 0\nlanguage = uk\nhd_textures = 0\n"
                    "music_files = 0\noverlay = 1\nfps = 0\nglitch_ring = 0\n"
                    "title_menu = 0\n"  # "select": START leaves the title at once
                    "aspect = %s\n" % aspect)  # no PAD panel by the help plates
        env = dict(os.environ, SOTN_ARGS=args)
        subprocess.run([sys.executable, "-I", os.path.join(HERE, "drive.py"), display, ini,
                        os.path.join(OUT, name)] + steps + ["s:menu"],
                       check=True, env=env, stdout=subprocess.DEVNULL)
        got[name] = layout(os.path.join(OUT, name, "menu.png"), unit)
        print(name, got[name])
    ref = got["play"]
    bad = [name for name, rect in got.items()
           if not rect or not ref or rect[:4] != ref[:4]
           or any(abs(a - b) > 1 for a, b in zip(rect[4:], ref[4:]))]
    print("FAIL menu_overlay: " + " ".join(bad) if bad else "PASS menu_overlay")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
