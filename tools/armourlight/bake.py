#!/usr/bin/env python3
"""disks/armour_light.inc for src/pc/armour_draw.c: every piece of the Axe Knight, lit from 16 sides.

The pictures come from the data.js of the relight generator. They are the game's art, relit: the output is a local
file, never published. Run: python3 bake.py <data.js> [out.inc]
"""
import base64
import json
import sys
from pathlib import Path


def quads(picture, painted, w):
    """as many as ArmourDraw_Part draws: row by row, from a changed dot on over the dots of the same number; the same
    run in the next row makes the quad taller"""
    runs = []
    for row in range(0, len(painted), w):
        i = 0
        while i < w:
            number = picture[row + i]
            if number != painted[row + i]:
                start = i
                while i + 1 < w and picture[row + i + 1] == number:
                    i += 1
                runs.append((row, start, i, number))
            i += 1
    above = set(runs)
    return sum((row - w, start, end, number) not in above for row, start, end, number in runs)


def main():
    data = json.loads(Path(sys.argv[1]).read_text(encoding="utf8").split("=", 1)[1].strip().rstrip(";"))
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else Path(__file__).resolve().parents[2] / "disks/armour_light.inc"
    blob, cost, seen = bytearray(), [], set()
    for piece in data["pieces"]:
        w, h, row, key = piece["w"], piece["h"], piece["bank"], piece["key"]
        dots = base64.b64decode(piece["pixels"])
        assert len(dots) == 16 * w * h, key
        turns = [dots[t * w * h:(t + 1) * w * h] for t in range(16)]
        painted = turns[0]
        for picture in turns:
            assert set(picture) <= set(painted), key  # the game takes a number from a texel of the piece
            assert [n != 0 for n in picture] == [n != 0 for n in painted], key  # the outline stays
        assert (w, h, row, painted) not in seen, key  # the game knows a piece by its painted picture
        seen.add((w, h, row, painted))
        blob += bytes((w, h, row)) + dots
        cost.append([quads(picture, painted, w) for picture in turns])
    blob.append(0)  # no more pieces
    worst = max(sum(cost[part[0]][t] for part in parts) for parts in data["frames"].values() for t in range(16))
    lines = "".join(",".join(map(str, blob[i:i + 40])) + ",\n" for i in range(0, len(blob), 40))
    out.write_text("// tools/armourlight/bake.py: the game's art, relit. A local file, never published.\n"
                   "static const unsigned char s_Light[] = {\n" + lines + "};\n", encoding="ascii", newline="\n")
    print(f"{out}: {len(data['pieces'])} pieces, {len(blob)} bytes, {sum(map(sum, cost))} quads in all, "
          f"{worst} in the worst frame")


if __name__ == "__main__":
    main()
