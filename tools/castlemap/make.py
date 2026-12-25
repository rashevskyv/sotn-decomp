#!/usr/bin/env python3
"""The disc pictures of the painted castle map (src/pc/castle_view.c): tiles_C_T.png, fog_C_L_T.png, save_C_N_*.png.

  python3 tools/castlemap/make.py --repo ROOT --out DIR [--saturn DIR] [--check REFDIR]

ROOT: the decomp repository after "sotn-assets extract-assets" and "build-assets". --saturn: the converted
Saturn files (a folder with saturn_stitches/ and data/ST/, like build/win); without it only the PS1 rooms.
It writes to --out only. --check: fail when a written picture differs from the one in REFDIR.
"""
import argparse, glob, json, lzma, os, re, struct, sys
import numpy as np
from PIL import Image

sys.dont_write_bytecode = True  # nothing is written next to the scripts
import halls

HERE = os.path.dirname(os.path.abspath(__file__))
RECIPE = os.path.join(HERE, "fog_recipe.xz")  # make_recipe.py
NONE = 255  # room number of a black block in the recipe
STITCHED = ("no0", "no4", "np3", "rno0", "rno3", "rno4")  # PS1 stages with Saturn rooms added: the old rooms keep their numbers
# the stages of the Saturn only: name here, the rooms to take, the save room. The sixth teleport and its loading room join WRP as rooms 45 and 51
SATURN = {"STAGE15": ("gdn", range(7), 6), "STAGE16": ("prs", range(5), 4), "RSTAGE15": ("rgdn", range(7), 6),
          "RSTAGE16": ("rprs", range(5), 4), "STAGEWARP": ("wrp", (5, 11), -1)}
V5 = np.array([(c << 3) | (c >> 2) for c in range(32)], np.uint8)
# the objects of save and loading rooms: (over the hero, sprite bank, frame, x, y, turned by 180 degrees)
OBJECTS = {"save": ((0, "D_800D327C", 1, 128, 192, 0), (1, "D_800D327C", 2, 128, 48, 0)),
           "rsave": ((0, "D_800D327C", 1, 128, 64, 1), (1, "D_800D327C", 3, 128, 208, 0)),
           "load": ((1, "D_800D2FFC", 1, 0, 56, 0),), "rload": ((1, "D_800D2FFC", 2, 0, 56, 0),)}


def read(path):
    with open(path, "rb") as f:
        return f.read()


def jload(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def text(path):
    with open(path, encoding="utf-8", errors="ignore") as f:
        return f.read()


def rgba(path):
    return np.array(Image.open(path).convert("RGBA"))


def ps1_colours(words):
    """u16 PS1 colours -> (rgb uint8 [n,3], opaque bool [n], stp bool [n])."""
    w = np.asarray(words, np.uint16)
    rgb = np.stack([V5[w & 31], V5[(w >> 5) & 31], V5[(w >> 10) & 31]], -1)
    return rgb, w != 0, (w & 0x8000) != 0


def bin_pages(raw):
    pages = np.zeros((8, 256, 256), np.uint8)
    for p in range(8):
        for q in range(4):
            b = raw[(p * 4 + q) * 0x2000:][:0x2000].reshape(128, 64)
            px = np.stack([b & 15, b >> 4], -1).reshape(128, 128)
            pages[p, (q >> 1) * 128:(q >> 1) * 128 + 128, (q & 1) * 128:(q & 1) * 128 + 128] = px
    return pages


def read_bin(path):
    """8 sheet pages and the 256 palettes of a stage file F_<STAGE>.BIN: the palettes lie in the last rows of the first 4 pages."""
    pages = bin_pages(np.frombuffer(read(path), np.uint8))
    b = pages[:4, 240:].astype(np.uint16)
    return (pages, *ps1_colours((b[..., 0::4] | b[..., 1::4] << 4 | b[..., 2::4] << 8 | b[..., 3::4] << 12).transpose(1, 0, 2).reshape(256, 16)))


def read_fgame(path):
    """The shared sheet: 8 pages like a stage file, then 256 palettes of 16 colours."""
    raw = np.frombuffer(read(path), np.uint8)
    rgb, op, stp = ps1_colours(np.frombuffer(raw[0x40000:0x42000].tobytes(), "<u2"))
    return bin_pages(raw), rgb.reshape(256, 16, 3), op.reshape(256, 16), stp.reshape(256, 16)


def shared_sheet(repo, fgame, kind):
    """The shared sheet as it is in a "save" or a "load" room."""
    pages = fgame[0].copy()
    for part, page, x, y in (("obj", 4, 128, 0), ("tile", 7, 128, 112)):
        a = np.array(Image.open(os.path.join(repo, "assets/dra/us/%s_room_%s.png" % (kind, part))))
        pages[page, y:y + a.shape[0], x:x + a.shape[1]] = a
    return pages


def room_objects(repo, fgame, kind):
    """[back, front] of a room kind, RGBA 256x256 (sprite parts as src/dra/4B758.c draws them)."""
    pages, out = shared_sheet(repo, fgame, kind[-4:]), np.zeros((2, 256, 256, 4), np.uint8)
    for front, bank, frame, X, Y, turn in OBJECTS[kind]:
        for p in reversed(jload(os.path.join(repo, "assets/dra/us/%s.animset.json" % bank))[frame]):
            f, x, y, u0, v0, u1, v1 = (p[k] for k in ("flags", "x", "y", "left", "top", "right", "bottom"))
            # 1: upside down, 2: mirrored; 4, 8, 16, 32: without its last or first column or row
            x += (f >> 1 & 1) * (f >> 2 & 1) + (~f >> 1 & 1) * (f >> 4 & 1)
            y += (f & 1) * (f >> 3 & 1) + (~f & 1) * (f >> 5 & 1)
            q = pages[4, v0 + (f >> 5 & 1):v1 - (f >> 3 & 1), u0 + (f >> 4 & 1):u1 - (f >> 2 & 1)]
            c = p["clut"] - 256
            px = np.concatenate([fgame[1][c][q], fgame[2][c][q][..., None] * np.uint8(255)], -1)
            px = px[::-1 if f & 1 else 1, ::-1 if f & 2 else 1]
            if turn:
                px, x, y = px[::-1, ::-1], -x - px.shape[1], -y - px.shape[0]
            for (j, i) in np.argwhere(px[..., 3] > 0):
                if 0 <= Y + y + j < 256 and 0 <= X + x + i < 256:
                    out[front, Y + y + j, X + x + i] = px[j, i]
    return out


def palette_ops(repo, name):
    """The palette entries of a stage: [[(dst colour index, u16 words)], ...] in the order of cluts[].
    A copy entry gives its data, an animation its first frame. Entries that cannot be read: []."""
    d = os.path.join(repo, "src/st", name)
    src = "".join(text(os.path.join(d, f)) for f in ("palette_def.c", "gen/palette_def.h", "gen/us/palette_def.h")
                  if os.path.exists(os.path.join(d, f)))
    order = re.search(r"cluts\)?\[\]\s*=\s*\{(.*?)\};", src, re.S)
    assert order, "no palettes in %s (sotn-assets build-assets makes them)" % d

    def data(expr):
        m = re.fullmatch(r"(\w+)(?:\+(\w+))?", re.sub(r"\(u16\*\)|\(u_long\*\)|[()&\s]", "", expr))
        if not m:
            return None
        for sub in ("gen", "gen/us"):
            f = os.path.join(d, sub, m.group(1) + ".h")
            if os.path.exists(f):
                words = re.findall(r"0x[0-9A-Fa-f]+|\b\d+\b", re.sub(r"//.*", "", text(f)))
                return [int(x, 0) for x in words][int(m.group(2) or "0", 0):]
        return None

    out = []
    for ent in re.findall(r"&?(pal_def_\w+)", order.group(1)):
        body = re.search(re.escape(ent) + r"\[\]\s*=\s*\{(.*?)\};", src, re.S).group(1)
        body = re.sub(r"//.*", "", body)
        ops = []
        if "PAL_BULK_COPY" in body:  # PAL_BULK_(dst, src, len), PAL_COPY_DATA_(dst, src, len)
            for dst, s, n in re.findall(r"PAL_(?:BULK_|COPY_DATA_)\(\s*(\w+)\s*,\s*(.+?)\s*,\s*(\w+)\s*\)", body):
                w = data(s)
                if w is not None:
                    ops.append((int(dst, 0), w[:int(n, 0)]))
        else:  # an animation: dst, length, frames. The first frame stands for it.
            items = [i for i in re.sub(r"MAKE_PAL_OP\(.*?\)|PAL_TERMINATE\(\)", "", body).split(",") if i.strip()]
            w = data(items[2]) if len(items) > 2 else None
            num = lambda t: int(re.sub(r"\(u_long\*\)|[()\s]", "", t), 0)
            if w is not None:
                ops.append((num(items[0]), w[:num(items[1])]))
        out.append(ops)
    return out


class Gfx:
    """Sheets and palettes of one stage, and the tile atlases made from them."""

    def __init__(self, repo, name, fgame, sheet):
        self.pages = np.zeros((32, 256, 256), np.uint8)
        self.pages[:8], rgb, op, stp = sheet
        self.pages[16:24] = fgame[0]
        self.sheets = {k: np.concatenate([self.pages[:16], shared_sheet(repo, fgame, k), self.pages[24:]]) for k in ("save", "load")}
        self.valid = np.zeros(256, bool)
        self.valid[:8] = self.valid[16:24] = True
        self.stage, self.shared = (rgb, op, stp), fgame[1:]
        self.ops = palette_ops(repo, name)
        self.atlases = {}

    def atlas(self, d, tiledef, alt, pal):
        """(rgba [n,16,16,4], stp [n,16,16], collision bytes) of a tile set under a palette choice."""
        key = (d, tiledef, bool(alt), pal)
        if key in self.atlases:
            return self.atlases[key]
        td = jload(os.path.join(d, tiledef))
        # the file named "tiles" holds the sheet page of each tile, "pages" its place in the page
        page, gfx, clut = (np.frombuffer(read(os.path.join(d, td[k])), np.uint8).astype(np.intp) for k in ("tiles", "pages", "cluts"))
        rgb, op, stp = self.shared if alt else self.stage
        if pal > 0 and not alt:
            rgb, op, stp = rgb.copy().reshape(-1, 3), op.copy().reshape(-1), stp.copy().reshape(-1)
            for dst, words in self.ops[pal - 1] if pal - 1 < len(self.ops) else []:
                if dst + len(words) <= 0x1000:  # a tile palette (the others are entity palettes)
                    rgb[dst:dst + len(words)], op[dst:dst + len(words)], stp[dst:dst + len(words)] = ps1_colours(words)
            rgb, op, stp = rgb.reshape(256, 16, 3), op.reshape(256, 16), stp.reshape(256, 16)
        ar = np.arange(16)
        yy = (gfx & 0xF0)[:, None, None] + ar[None, :, None]
        xx = ((gfx & 15) * 16)[:, None, None] + ar[None, None, :]
        ok = self.valid[page]
        shared = re.search(r"tiledef_r?(save|load)\.json$", tiledef)
        idx = (self.sheets[shared.group(1)] if shared else self.pages)[np.where(ok, page, 31)[:, None, None], yy, xx]
        c = clut[:, None, None]
        a = op[c, idx] & ok[:, None, None]
        a[0] = False
        px = np.concatenate([rgb[c, idx], (a * 255).astype(np.uint8)[..., None]], -1)
        px[~a] = 0
        self.atlases[key] = px, stp[c, idx] & a, np.frombuffer(read(os.path.join(d, td["collisions"])), np.uint8)
        return self.atlases[key]


def load_rooms(folder):
    """{number: room} of the stage assets in the folder. A door stub to another stage is left out."""
    found = sorted(glob.glob(os.path.join(glob.escape(folder), "**", "rooms.json"), recursive=True))
    if not found:
        return {}
    d = os.path.dirname(found[0])
    layers = jload(os.path.join(d, "layers.json"))
    out = {}
    for i, r in enumerate(jload(found[0])):
        if r["tileDefId"] >= 0:
            lay = layers[r["layerId"]]
            fg = lay.get("fg")
            kind = "save" if fg and fg["isSaveRoom"] else "loading" if fg and fg["isLoadingRoom"] else ""
            out[i] = dict(l=r["left"], t=r["top"], w=(r["right"] - r["left"] + 1) * 16, h=(r["bottom"] - r["top"] + 1) * 16,
                          pal=r["tileDefId"], lay=lay, dir=d, kind=kind)
    return out


def saturn_rooms(d, name, take, save):
    """The rooms of a converted Saturn stage: the converter's pictures of their layers."""
    lays = jload(os.path.join(d, "rooms.layers.json"))
    out = {}
    for i, r in enumerate(jload(os.path.join(d, "rooms.roomdef.json"))):
        if i not in take:
            continue
        lay = lays[r["tileLayoutId"]]
        warp = i == 5 and name == "wrp"
        kind = "save" if i == save else "" if warp else "loading" if lay["fg"]["data"].startswith("special") else ""
        out[i + 40 * (name == "wrp")] = dict(l=r["left"], t=r["top"], w=(r["right"] - r["left"] + 1) * 16,
                                             h=(r["bottom"] - r["top"] + 1) * 16, dir=d, kind=kind, warp=warp,
                                             data=(lay["bg"]["data"], lay["fg"]["data"]))
    return out


def room_layers(g, room):
    """The drawn layers of a room, bottom first: (k: 0 front, map [h,w], atlas, blend, wrap)."""
    out = []
    lay = room["lay"]
    for k in sorted((k for k in ("bg", "fg") if lay.get(k)), key=lambda k: lay[k]["zPriority"]):  # stable: bg first on a tie
        l = lay[k]
        lw, lh = (l["right"] - l["left"] + 1) * 16, (l["bottom"] - l["top"] + 1) * 16
        raw = read(os.path.join(room["dir"], l["data"]))
        same = (lw, lh) == (room["w"], room["h"])
        wrap = not same and bool(l["flags"] & 0x1000)
        if len(raw) != lw * lh * 2 or not (same or wrap) or not l["flags"] & 1:  # parallax and hidden layers
            continue
        blend = (l["flags"] >> 5) & 3 if l["flags"] & 0x80 else -1
        a = g.atlas(room["dir"], l["tiledef"], l["flags"] & 0x200, room["pal"])
        m = np.frombuffer(raw, "<u2").reshape(lh, lw).astype(np.intp)
        out.append((int(k == "bg"), np.where(m < len(a[0]), m, 0), a, blend, wrap))
    return out


def draw(room, layers):
    """The layers as RGB [h*16, w*16, 3]. Empty stays black."""
    H, W = room["h"] * 16, room["w"] * 16
    img = np.zeros((H, W, 3), np.uint8)
    for _, m, atlas, blend, wrap in layers:
        if wrap:
            m = np.tile(m, (-(-room["h"] // m.shape[0]), -(-room["w"] // m.shape[1])))[:room["h"], :room["w"]]
        px = atlas[0][m].transpose(0, 2, 1, 3, 4).reshape(H, W, 4)
        a = px[..., 3] > 0
        if blend < 0:
            img[a] = px[..., :3][a]
            continue
        # PS1 blend of the texels with the mask bit; the others are opaque
        s = atlas[1][m].transpose(0, 2, 1, 3).reshape(H, W) & a
        img[a & ~s] = px[..., :3][a & ~s]
        b, f = img[s].astype(np.int32), px[..., :3][s].astype(np.int32)
        img[s] = np.clip([(b + f) >> 1, b + f, b - f, b + (f >> 2)][blend], 0, 255)
    return img


class Castle:
    """The rooms the player has, drawn when asked for."""

    def __init__(self, repo, saturn):
        self.repo, self.saturn = repo, saturn
        self.fgame = read_fgame(os.path.join(repo, "disks/us/BIN/F_GAME.BIN"))
        self.objects = {k: room_objects(repo, self.fgame, k) for k in OBJECTS}
        self.stages, self.gfxs, self.pics = {}, {}, {}

    def rooms(self, name):
        if name not in self.stages:
            folder = os.path.join(self.saturn, "saturn_stitches/assets", name) if self.saturn and name in STITCHED else \
                os.path.join(self.repo, "assets/st", name)
            out = load_rooms(folder)
            assert out or name in ("gdn", "prs", "rgdn", "rprs"), "no rooms in " + folder
            for d, (n, take, save) in SATURN.items():
                if n == name and self.saturn:
                    out.update(saturn_rooms(os.path.join(self.saturn, "data/ST", d), name, take, save))
            self.stages[name] = out
        return self.stages[name]

    def gfx(self, name, stitched):
        if (name, stitched) not in self.gfxs:
            n = name.upper()
            # the stage's own file of the disc, or the stitched one with the Saturn tiles in it
            root = os.path.join(self.saturn, "saturn_stitches") if stitched else self.repo
            sheet = read_bin(os.path.join(root, "disks/us/ST/%s/F_%s.BIN" % (n, n)))
            self.gfxs[name, stitched] = Gfx(self.repo, name, self.fgame, sheet)
        return self.gfxs[name, stitched]

    def picture(self, name, i, plain=False):
        """RGB of a room, None when the player does not have it. plain: as the tiles of the reference map show a room
        with Saturn parts (research saturn.py): a stitched stage without its stitched sheet, a Saturn room without objects."""
        plain = bool(plain and self.saturn)
        if (name, i, plain) not in self.pics:
            room = self.rooms(name).get(i)
            if room is None:
                return None
            if "data" in room:
                img = self.saturn_picture(room, plain)
            else:
                g = self.gfx(name, bool(self.saturn) and name in STITCHED and not plain)
                img = draw(room, room_layers(g, room))
            self.pics[name, i, plain] = self.furnish(name, room, img, plain)
        return self.pics[name, i, plain]

    def furnish(self, name, room, img, plain):
        if "data" in room:
            kind = None if plain or not room["kind"] else "r" * (name[0] == "r") + room["kind"][:4]
        else:
            lay = room["lay"].get("fg") or room["lay"].get("bg") or {}
            ob = re.search(r"tiledef_(r?(?:save|load))\.json$", lay.get("tiledef") or "")
            kind = ob.group(1) if ob and room["kind"] else None
        for o in self.objects[kind] if kind else ():
            img[o[..., 3] > 0] = o[..., :3][o[..., 3] > 0]
        return img

    def saturn_picture(self, room, plain):
        d, H, W = room["dir"], room["h"] * 16, room["w"] * 16
        look = lambda f: Image.open(os.path.join(d, f + ".preview.png")).convert("RGBA")
        sky = not room["kind"] and not (plain and room["warp"]) and os.path.exists(os.path.join(d, "shared_backdrop.preview.png"))
        if plain:  # the sky once along the top only, the alpha blended
            img = Image.new("RGBA", (W, H), (0, 0, 0, 255))
            if sky:
                for u in range(room["w"] // 16):
                    img.alpha_composite(look("shared_backdrop"), (u * 256, 0))
            for f in room["data"]:
                img.alpha_composite(look(f))
            return np.array(img.convert("RGB"))
        img = np.zeros((H, W, 3), np.uint8)
        for f in (("shared_backdrop",) if sky else ()) + room["data"]:
            px = np.array(look(f))
            if f == "shared_backdrop":
                px = np.tile(px, (-(-H // px.shape[0]), -(-W // px.shape[1]), 1))[:H, :W]
            a = px[..., 3] > 0
            img[a] = px[..., :3][a]
        return img

    def bare(self, name, i):
        """(picture of the tiles alone, with the empty first and last tile rows filled from their neighbour; solid [h,w])"""
        room = self.rooms(name)[i]
        layers = room_layers(self.gfx(name, False), room)
        img = draw(room, [l for l in layers if not l[4]])
        H = room["h"]
        for ty, q in ((0, 1), (H - 1, H - 2)):
            for tx in range(room["w"]):
                if not img[ty * 16:ty * 16 + 16, tx * 16:tx * 16 + 16].any():
                    img[ty * 16:ty * 16 + 16, tx * 16:tx * 16 + 16] = img[q * 16:q * 16 + 16, tx * 16:tx * 16 + 16]
        _, m, (_, _, col), _, _ = next(l for l in layers if l[0] == 0)
        return img, (col[np.where(m < len(col), m, 0)] > 0) & (m > 0)


def tiles(castle, c, table, out):
    """tiles_C_64 and tiles_C_128: the map cells with a room in reading order, 32 in a row (research bake_game.py)."""
    path = os.path.join(HERE, "art/map_%d.bin" % c)
    data = read(path)
    assert struct.unpack_from("<H", data, 3 * 4096)[0] == len(table), "%s does not match the recipe" % path
    cell = np.frombuffer(data, "<u2", 4096).reshape(64, 64)
    cells = np.argwhere(cell > 0)
    written = []
    for T in (64, 128):
        sheet = Image.new("RGBA", (32 * T, -(-len(cells) // 32) * T))
        pics, black = {}, 0
        for k, (y, x) in enumerate(cells):
            n = cell[y, x]
            name, i, plain = table[n - 1]
            if n not in pics:
                img, pics[n] = castle.picture(name, i, plain), None
                if img is not None:
                    room = castle.rooms(name)[i]
                    p = Image.fromarray(img)
                    # not reduce(2): it rounds in another way than the reference
                    p = p.reduce(4) if T == 64 else p.resize((p.width // 2, p.height // 2), Image.BOX)
                    pics[n] = p, room["l"], room["t"]
            at = (int(k % 32) * T, int(k // 32) * T)
            p, left, top = pics[n] or (None, 0, 0)
            a, b = int(x - left) * T, int(y - top) * T
            # no room, or a room that has fewer map cells without its Saturn part
            if p and 0 <= a < p.width and 0 <= b < p.height:
                sheet.paste(p.crop((a, b, a + T, b + T)), at)
            else:
                sheet.paste((0, 0, 0, 255), (*at, at[0] + T, at[1] + T))
                black += 1
        a = np.asarray(sheet)
        written.append("tiles_%d_%d.png" % (c, T))
        # 5 bits a colour: what the game keeps of it. The alpha is 0 or 255 and stays
        Image.fromarray(a & 0xF8 | a >> 5).save(os.path.join(out, written[-1]), compress_level=9)  # smaller than optimize here
        print("%s: %d cells, %d black" % (written[-1], len(cells), black), flush=True)
    return written


def blank(pic):
    """What the research strips.py paints black in a strip of this room, as a mask of the fog picture [h, 112]."""
    h = len(pic)
    m = np.zeros((h, 112), bool)
    m[~pic.any(axis=(1, 2))] = True
    for y in (slice(0, 16), slice(h - 16, h)):
        if not pic[y, :16].any():
            m[y, :56] = True
        if not pic[y, -16:].any():
            m[y, 56:] = True
    return m


def load_recipe():
    """(header, cells [n, 3]: room, tx, ty). A fog file takes h*16 rows of 8 blocks: columns 2..9 of the 12 of a strip."""
    head, raw = lzma.decompress(read(RECIPE)).split(b"\n", 1)
    return json.loads(head), np.frombuffer(raw, np.uint8).reshape(3, -1).T


def fog_one(castle, name, i, h, cells):
    """RGB of one fog file, None when the player lacks a room of it."""
    own = castle.picture(name, i)
    if own is None or len(own) != h * 256:  # np3_1 and rno3_1 have another shape without the Saturn part
        return None
    img = np.zeros((h * 256, 128, 3), np.uint8)
    for k, (room, tx, ty) in enumerate(cells.tolist()):
        if room == NONE:
            continue
        src = castle.picture(name, room)
        if src is None or src.shape[0] < ty * 16 + 16 or src.shape[1] < tx * 16 + 16:
            return None
        y, x = k // 8 * 16, k % 8 * 16
        img[y:y + 16, x:x + 16] = src[ty * 16:ty * 16 + 16, tx * 16:tx * 16 + 16]
    img = img[:, 8:120].copy()  # 56 px on each side of the room
    img[blank(own)] = 0
    return img


def fog(castle, head, cells, out):
    written, left_out, at = [], 0, 0
    for c, l, t, name, i, h in head["fog"]:
        n = h * 16 * 8
        img = fog_one(castle, name, i, h, cells[at:at + n])
        at += n
        if img is None:
            left_out += 1
            continue
        o = Image.fromarray(img)
        if o.getcolors(256):
            p = o.quantize(256, dither=0)
            if p.convert("RGB").tobytes() == o.tobytes():
                o = p
        written.append("fog_%d_%d_%d.png" % (c, l, t))
        o.save(os.path.join(out, written[-1]), optimize=True)
    print("fog: %d files, %d left out" % (len(written), left_out), flush=True)
    return written


def saves(castle, out):
    """save_C_N_{open,shut,front}.png, 896x256; the room is px 320..575 (research make_save_pics.py). A room's left half
    comes from open or shut by its left side, the right half by its right side (every save room has the same tiles)."""
    ext, width, written = halls.EXT, 896, []

    def lay(base, im, x=0):
        part = base[:, x:x + im.shape[1]]
        part[:] = np.where(im[..., 3:] > 0, im, part)

    def save(name, im):
        written.append(name + ".png")
        Image.fromarray(im if name.endswith("front") else im[..., :3]).save(os.path.join(out, written[-1]), optimize=True)

    for c, (kind, stage, cat) in enumerate((("save", "are", "cat"), ("rsave", "rare", "rcat")), 1):
        half = {"open": [None, None], "shut": [None, None]}
        for n in (16, 17):  # two rooms that have the four halves between them
            img, solid = castle.bare(stage, n)
            for s in (0, 1):  # the passage tile at the room edge, row 8
                half["shut" if solid[8, 15 * s] else "open"][s] = img[:, 128 * s:128 * s + 128]
        half = {k: np.dstack([np.concatenate(v, 1), np.full((256, 256, 1), 255, np.uint8)]) for k, v in half.items()}
        back, front = castle.objects[kind]
        # the bricks behind the arcade: the first layer of catacombs room 7
        at = room_layers(castle.gfx(cat, False), castle.rooms(cat)[7])[0][2][0].copy()
        at[at[..., 3] > 0, 3] = 255
        for n, hall in enumerate(halls.looks(kind, front, at)):
            for k in ("open", "shut"):
                im = np.zeros((256, width, 4), np.uint8)
                lay(im, half[k], ext)
                lay(im, hall["back" if k == "open" else "shut"])
                lay(im, back, ext)
                assert (im[..., 3] == 255).all()
                save("save_%d_%d_%s" % (c, n, k), im)
            im = np.zeros((256, width, 4), np.uint8)
            lay(im, front, ext)
            lay(im, hall["front"])
            im[im[..., 3] == 0] = 0  # premultiplied
            save("save_%d_%d_front" % (c, n), im)
    print("save: %d files" % len(written), flush=True)
    return written


def check(out, ref, written, all_wanted):
    """Number of written pictures that differ from REFDIR; with all_wanted also of those not written."""
    bad = [f for f in written
           if not os.path.exists(os.path.join(ref, f)) or not np.array_equal(rgba(os.path.join(out, f)), rgba(os.path.join(ref, f)))]
    if all_wanted:
        bad += [f for f in os.listdir(ref) if re.match(r"(tiles|fog|save)_.*\.png$", f) and f not in written]
    for f in bad[:40]:
        print("DIFFERS", f)
    print("check: %d written, %d differ or are missing" % (len(written), len(bad)))
    return len(bad)


def main():
    ap = argparse.ArgumentParser(description="the disc pictures of the painted castle map")
    ap.add_argument("--repo", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--saturn")
    ap.add_argument("--check", metavar="REFDIR")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    castle = Castle(a.repo, a.saturn)
    head, cells = load_recipe()
    written = []
    for c, table in enumerate(head["map"], 1):
        written += tiles(castle, c, table, a.out)
    written += fog(castle, head, cells, a.out)
    written += saves(castle, a.out)
    print("%d files, %.1f MB" % (len(written), sum(os.path.getsize(os.path.join(a.out, f)) for f in written) / 1e6))
    return 1 if a.check and check(a.out, a.check, written, bool(a.saturn)) else 0


if __name__ == "__main__":
    sys.exit(main())
