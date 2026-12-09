#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Generate tools/menu_editor/ini_defaults.json: the sotn.ini keys a menu.json "defaults"
section can set (docs/MENU_JSON.md), from src/pc/ini_keys.h and the denied / Switch tables of
src/pc/ini_keys.c. tools/menu_editor/build_page.py embeds it in the menu editor page (rebuild the page after a
change). Run with --check to test for drift."""
import argparse
import json
import re
from pathlib import Path

from gen_ini_docs import ROOT, raw_rows

SOURCE = ROOT / "src/pc/ini_keys.c"
OUT = ROOT / "tools/menu_editor/ini_defaults.json"


def source_tables():
    """(denied {key: reason}, switch built-in {key: value text}) from ini_keys.c."""
    text = SOURCE.read_text(encoding="utf-8")
    denied = dict(re.findall(r'\{"(\w+)", "([^"]+)"\}', text.split("denied[] = {")[1].split("};")[0]))
    builtin = re.findall(r'\{MJ_SWITCH, "(\w+)", "([^"]+)"\}',
                         text.split("platform_builtin[] = {")[1].split("};")[0])
    return denied, dict(builtin)


def generate():
    denied, switch = source_tables()
    keys, excluded = [], {"text": [], "binding": [], "legacy": []}
    for kind, f in raw_rows():
        if kind == "TEXT":
            excluded["text"].append(f[0])
        elif kind == "BIND":
            excluded["binding"] += [f"key_{f[0]}", f"pad_{f[0]}"]
        elif kind == "NUMBER":
            key, _, default, lo, hi, rule, save, desc = f
            if save == "LEGACY":
                excluded["legacy"].append(key)
                continue
            entry = {"key": key, "type": "int", "min": int(lo), "max": int(hi),
                     "extra": ["max"] if rule == "SCALE" else [], "pc": int(default),
                     "switch": int(switch.get(key, default)), "description": desc}
            if save == "DESKTOP":
                entry["saved_on_switch"] = False
            keys.append(entry)
        elif kind == "CHOICE":
            key, _, index, rule, desc, _, *choices = f
            index = int(index)
            auto = choices[index] if index >= 0 else "auto"
            names = list(choices)
            extra = ["right", "bottom"] if rule == "CONFIRM" else []
            if index < 0:
                extra.append("auto")  # no name of its own: the ini takes it as the default
            keys.append({"key": key, "type": "choice", "choices": names, "extra": extra,
                         "pc": auto, "switch": switch.get(key, auto), "description": desc})
    for entry in keys:
        entry["denied"] = entry["key"] in denied
        if entry["denied"]:
            entry["reason"] = denied[entry["key"]]
    missing = set(denied) - {e["key"] for e in keys} - set(excluded["text"])
    assert not missing, f"denied keys that are not in ini_keys.h: {missing}"
    doc = {
        "generated_by": "tools/pc/gen_ini_defaults.py from src/pc/ini_keys.h and src/pc/ini_keys.c",
        "how": "menu.json: \"defaults\": {\"all\"|\"pc\"|\"switch\": {key: value}}. An int key takes an "
               "integer in min..max (a number or a string of digits; the extra words are also taken). "
               "A choice key takes one of choices or extra (a string). pc and switch are the built-in "
               "defaults. A denied key is refused by the game.",
        "keys": keys,
        "not_defaultable": excluded,
    }
    return (json.dumps(doc, indent=1, ensure_ascii=True) + "\n").encode("utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Check the committed file for drift")
    args = parser.parse_args()
    generated = generate()
    if args.check:
        if not OUT.is_file() or OUT.read_bytes() != generated:
            parser.exit(1, "tools/menu_editor/ini_defaults.json is stale. "
                           "Run python3 tools/pc/gen_ini_defaults.py.\n")
    else:
        OUT.write_bytes(generated)


if __name__ == "__main__":
    main()
