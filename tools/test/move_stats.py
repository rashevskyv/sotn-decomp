#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Run after the Linux preset build with CMAKE_EXPORT_COMPILE_COMMANDS=ON."""

import json
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile


def main():
    repo = Path(__file__).resolve().parents[2]
    build = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else repo / "build/linux-static"
    commands = json.loads((build / "compile_commands.json").read_text())
    sources = [
        "src/pc/saturn_balance.c",
        "src/pc/woodland_spell.c",
        "src/dra/menu.c",
        "src/maria/pl_blueprints.c",
        "src/maria/pl_subweapons.c",
        "src/ric/pl_blueprints.c",
        "src/pc/pl_maria_saturn.c",
        "src/pc/maria_saturn_c.c",
    ]
    with tempfile.TemporaryDirectory() as tmp:
        objects = []
        for source in sources:
            entry = next(row for row in commands if Path(row["file"]) == repo / source)
            cmd = shlex.split(entry["command"])
            output = cmd.index("-o")
            obj = Path(tmp) / f"{len(objects)}.o"
            objects.append(obj)
            cmd[output + 1] = str(obj)
            cmd.extend(["-ffunction-sections", "-fdata-sections"])
            subprocess.run(cmd, cwd=entry["directory"], check=True)

        # Use the same headers and defines as the last game source.
        test_obj = Path(tmp) / "test.o"
        cmd[output + 1] = str(test_obj)
        cmd[cmd.index("-c") + 1] = str(repo / "tools/test/move_stats.c")
        subprocess.run(cmd + ["-UNDEBUG"], cwd=entry["directory"], check=True)
        exe = Path(tmp) / "move_stats"
        subprocess.run(
            [cmd[0], "-Wl,--gc-sections", test_obj, *objects, "-o", exe], check=True
        )
        subprocess.run([exe, repo / "disks/saturn/MARIA.PRG"], check=True)


if __name__ == "__main__":
    main()
