#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Build tools/menu_editor/menu_editor.html from menu_editor.src.html.

The page is one file with no network use. Three things are inlined, so the page never drifts from the game:
  default   data/menu/menu_default.json (the built-in layout, byte for byte)
  keys      the menu keys of src/pc/ini_keys.h (PORT_INI_KEYS): NUMBER and CHOICE keys that are not legacy
  handlers  the table `handlers` of src/pc/port_menu.c: the names a row can give as "handler"

usage: build_page.py [--check] [--out FILE] [--copy DIR]
  --check  write nothing; exit 1 when menu_editor.html is not what this script makes now
  --copy   also copy the page into DIR (play\\win next to sotn.exe)
"""
import json
import re
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent.parent
SRC = HERE / "menu_editor.src.html"
OUT = HERE / "menu_editor.html"
DEFAULT = REPO / "data/menu/menu_default.json"
INI_KEYS = REPO / "src/pc/ini_keys.h"
PORT_MENU = REPO / "src/pc/port_menu.c"


def ini_keys():
    """[{key, kind: number|choice, min, max, names, desc}] in the order of the table."""
    out = []
    for line in INI_KEYS.read_text(encoding="utf-8").splitlines():
        m = re.match(r'\s*NUMBER\((\w+), [\w.]+, (-?\d+), (-?\d+), (-?\d+), \w+, (\w+), "(.*)"\)\s*\\?$', line)
        if m:
            key, _dflt, lo, hi, save, desc = m.groups()
            if save != "LEGACY":
                out.append({"key": key, "kind": "number", "min": int(lo), "max": int(hi), "names": None,
                            "desc": desc})
            continue
        m = re.match(r'\s*CHOICE\((\w+), [\w.]+, -?\d+, \w+, "(.*?)", \w+, ((?:"[^"]*"(?:, )?)+)\)\s*\\?$', line)
        if m:
            key, desc, names = m.groups()
            names = re.findall(r'"([^"]*)"', names)
            out.append({"key": key, "kind": "choice", "min": 0, "max": len(names) - 1, "names": names,
                        "desc": desc})
    assert len(out) > 40, "ini_keys.h: the table was not read"
    return out


def handlers():
    """[{name, kind: action|value|custom, pc}]. action: Cross runs it. value: only the text of the
    value (a toggle, number or choice row). custom: the value and the change (a custom row)."""
    text = PORT_MENU.read_text(encoding="utf-8")
    body = text[text.index("static const MenuHandler handlers[] = {"):]
    body = body[:body.index("\n};")]
    out = []
    for line in body.splitlines():
        s = line.strip()
        m = re.match(r'BAL\((\w+),', s)
        if m:
            out.append({"name": "balance_" + m.group(1), "kind": "custom", "pc": False, "balance": True})
            continue
        m = re.match(r'\{"(\w+)",\s*(\w+)(?:,\s*(\w+))?(?:,\s*(\w+))?', s)
        if not m:
            continue
        name, val, ch, act = m.groups()
        if val == "NULL":
            kind = "action"
        elif ch and ch != "NULL":
            kind = "custom"
        else:
            kind = "value"
        out.append({"name": name, "kind": kind, "pc": name == "fullscreen"})
    assert len(out) >= 30 and any(h["kind"] == "action" for h in out), "port_menu.c: handlers not read"
    return out


def js(value):
    # safe inside <script>: no "</"; ensure_ascii keeps U+2028/9 escaped
    s = json.dumps(value, ensure_ascii=True, indent=None)
    return s.replace("</", "<\\/")


def build():
    page = SRC.read_text(encoding="utf-8")
    repl = {
        "/*@@DEFAULT@@*/": js(DEFAULT.read_text(encoding="utf-8")),
        "/*@@KEYS@@*/": js(ini_keys()),
        "/*@@HANDLERS@@*/": js(handlers()),
    }
    for marker, value in repl.items():
        quoted = '"' + marker + '"'  # the source holds the marker as a string, so it is valid JS
        assert page.count(quoted) == 1, marker
        page = page.replace(quoted, value)
    return page


def main(argv):
    page = build()
    out = OUT
    if "--out" in argv:
        out = Path(argv[argv.index("--out") + 1])
    if "--check" in argv:
        if not OUT.is_file() or OUT.read_text(encoding="utf-8") != page:
            print("menu_editor.html is out of date: run tools/menu_editor/build_page.py")
            return 1
        print("menu_editor.html is current")
        return 0
    out.write_text(page, encoding="utf-8", newline="\n")
    print(f"wrote {out} ({len(page)} bytes)")
    if "--copy" in argv:
        dest = Path(argv[argv.index("--copy") + 1])
        shutil.copy(out, dest / "menu_editor.html")
        print(f"copied to {dest / 'menu_editor.html'}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
