#!/usr/bin/env python3
"""Makes fog_recipe.xz for make.py. It runs only on the author's PC: it reads the local research files.

  python3 tools/castlemap/make_recipe.py RESEARCH_WEB REPO

The recipe holds no pixels: which room shows in which map cell (research map.js), and for every fog picture which
16x16 block of which room of the same stage stands in each of its cells (matched against the research strips).
"""
import glob, json, lzma, os, sys
import numpy as np
from PIL import Image

sys.dont_write_bytecode = True
import make

# The research strips of these save rooms are scrambled or show the neighbour at once. All save rooms of a castle
# have the same tiles: these take the corridor of a room with the same open and shut sides.
DONORS = {"no1_14": "nz0_23", "no1_17": "nz0_23", "chi_15": "np3_22", "no2_16": "np3_22", "top_9": "np3_22",
          "gdn_6": "cat_7", "prs_4": "cat_7",
          "rno1_14": "rno4_34", "rno1_17": "rno4_34", "rchi_15": "rno4_35", "rno2_16": "rno4_35", "rtop_9": "rno4_35",
          "rgdn_6": "rcat_7", "rprs_4": "rcat_7"}


def js(path):
    s = make.text(path)
    return json.loads(s[s.index("{"):s.rindex("}") + 1])


def rgb(path):
    return np.array(Image.open(path).convert("RGB"))


def blocks(img):
    """[h*16, w*16, 3] -> [h*w, 16, 16, 3], reading order"""
    h, w = img.shape[0] // 16, img.shape[1] // 16
    return img.reshape(h, 16, w, 16, 3).swapaxes(1, 2).reshape(h * w, 16, 16, 3)


def main(research, repo):
    canvas = os.path.join(research, "castle_canvas")
    data = js(os.path.join(canvas, "data.js"))
    world = js(os.path.join(research, "castle_map/map.js"))
    # these rooms have pictures of their own on the map (sat/): make.py draws them the plain way
    plain = {(r["stage"], r["i"]) for r in js(os.path.join(research, "castle_map/sat/data.js"))["rooms"]}
    table = [[[s, i, int((s, i) in plain)] for s, i, lo, hi in world["rooms"][c]] for c in (0, 1)]

    at = {(data["stages"][r["s"]]["name"], r["i"]): r for r in data["rooms"]}
    files = {}  # (castle, left, top) -> strip; of two strips of one place the later name wins, as fogpng.py wrote them
    for f in sorted(glob.glob(os.path.join(canvas, "strips/*.png"))):
        room = os.path.basename(f)[:-4]
        name, i = room.rsplit("_", 1)
        r = at[name, int(i)]
        f = os.path.join(canvas, "strips/%s.png" % DONORS.get(room, room))
        name, i = os.path.basename(f)[:-4].rsplit("_", 1)
        files[data["stages"][r["s"]]["castle"], r["l"], r["t"]] = name, int(i), f

    ps1 = make.Castle(repo, None)
    stages, fogs, wanted = {}, [], {}  # wanted: (stage, mask) -> {block: numbers of the room blocks equal to it}
    for (c, l, t), (name, i, f) in sorted(files.items()):
        if name not in stages:  # every block of the stage's rooms, and whether a player without the Saturn disc has it
            where, blk, same = [], [], []
            for r in data["rooms"]:
                if data["stages"][r["s"]]["name"] != name:
                    continue
                j = r["i"]
                pic = rgb(os.path.join(canvas, "rooms/%s_%d.png" % (name, j)))
                b, p = blocks(pic), ps1.picture(name, j)
                w = pic.shape[1] // 16
                where += [(j, k % w, k // w) for k in range(len(b))]
                blk.append(b)
                same.append((b == blocks(p)).all((1, 2, 3)) if p is not None and p.shape == pic.shape else np.zeros(len(b), bool))
            assert max(max(w) for w in where) < make.NONE
            stages[name] = where, np.concatenate(blk), np.concatenate(same)

        strip = rgb(f)
        h = len(strip) // 256
        own = rgb(os.path.join(canvas, "rooms/%s_%d.png" % (name, i)))
        assert strip.shape[1] == 192 and len(own) == h * 256, f
        care = np.zeros((h * 256, 128), bool)  # the pixels that fog_one() keeps of the columns 32..159
        care[:, 8:120] = ~make.blank(own)
        want = strip[:, 32:160]
        keys = []  # one per cell: None for black
        for k in range(h * 16 * 8):
            y, x = k // 8 * 16, k % 8 * 16
            m = care[y:y + 16, x:x + 16]
            block = want[y:y + 16, x:x + 16] * m[..., None]
            keys.append((m.tobytes(), block.tobytes()) if block.any() else None)
            if keys[-1]:
                wanted.setdefault((name, keys[-1][0]), {}).setdefault(keys[-1][1], [])
        fogs.append(([c, l, t, name, i, h], keys))

    for (name, mask), found in wanted.items():
        m = np.frombuffer(mask, bool).reshape(16, 16)
        for n, b in enumerate(stages[name][1] * m[None, ..., None]):
            hit = found.get(b.tobytes())
            if hit is not None:
                hit.append(n)

    head, out, missed = [], [], 0
    for h, keys in fogs:
        name, i = h[3], h[4]
        where, _, same = stages[name]
        cells = np.zeros((len(keys), 3), np.uint8)
        for k, key in enumerate(keys):
            if key is None:
                cells[k] = make.NONE, 0, 0
                continue
            found = wanted[name, key[0]][key[1]]
            if not found:
                print("no block for %s_%d cell %d,%d" % (name, i, k % 8, k // 8))
                missed += 1
                continue
            # without the Saturn disc first, then the room's own blocks
            cells[k] = where[min(found, key=lambda n: (not same[n], where[n][0] != i, n))]
        head.append(h)
        out.append(cells)

    assert not missed, "%d cells without a block" % missed
    planes = np.concatenate(out).T.tobytes()
    recipe = json.dumps(dict(map=table, fog=head), separators=(",", ":")).encode() + b"\n" + planes
    with open(make.RECIPE, "wb") as f:
        f.write(lzma.compress(recipe, preset=9))
    print("%d fog files, %d cells, %d bytes" % (len(head), len(planes) // 3, os.path.getsize(make.RECIPE)))


if __name__ == "__main__":
    main(*sys.argv[1:])
