#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The art of the Music Hall (src/st/sel/music_hall_menu.h) as a C header.

usage: music_hall_gfx.py <disks/saturn> <art dir> <out.h>

<art dir> (git-ignored, disks/titlemenu/ by default) may hold the owner's
  musichall_bg_hd.jpg (4:3)
  hd/musichall_panel.png (1344x504)
  hd/button_frame_small.png (168x168), hd/button_frame_exit.png (264x192)
  hd/icon_prev.png, icon_stop.png, icon_play.png, icon_next.png,
  icon_repeat.png, icon_pause.png (88x88 at most)
A missing piece comes from the Saturn disc's TITLE.PRG, TITLE.CHR and
TITLE.MAP, and without those it is a plain shape drawn here.

The header has one 2048x2048 PNG atlas and where each piece is, in texels of
the 256x256 4 bpp rect it replaces (8 atlas pixels each). The font is the
title menu's (title_menu_gfx.py). The output may hold Konami's art: it goes
into the build dir, never into git.
"""
import io
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "saturn"))

SIZE = 2048  # psyz takes no larger HD picture
T = 8        # atlas pixels per texel
ICON = 88    # the cell of an icon
ICONS = ["prev", "stop", "play", "pause", "next", "repeat"]
# name: x, y, width, height in the atlas, all whole texels. Nothing may reach
# the last texel: a texture coordinate is a byte.
BOXES = {
    "BG": (0, 0, 1984, 1488),
    "PANEL": (0, 1496, 1344, 504),
    "BLUR": (1360, 1496, 384, 288),  # the background again, for the backings
    "EXIT": (1760, 1496, 264, 192),
    "BUTTON": (1360, 1800, 168, 168),
}
OWNER = {
    "BG": "musichall_bg_hd.jpg",
    "PANEL": "hd/musichall_panel.png",
    "EXIT": "hd/button_frame_exit.png",
    "BUTTON": "hd/button_frame_small.png",
    **{n: f"hd/icon_{n}.png" for n in ICONS},
}

# Saturn: RAM addresses of TITLE.PRG, which loads at BASE
BASE = 0x060A5000
# the background's top and bottom half, each {address, packed size} of its 8bpp
# tiles, 256 colours and 40x32 cell map, all LZSS in TITLE.MAP
BG_TABLE = 0x060B2E4C
MAP_DELTA = 0x4000
# the Music Hall's 4bpp sprites: {w/2, h/2, u16 offset in 8-byte units}
BANK = 0x060B2928
BANK_CHR = 0x30360  # their pixels in TITLE.CHR
PALETTE = 0x060B236C  # a u16 header, then RGB555
# sprite number: its size. The captions and track names are not used.
FRAME_LEFT, FRAME_RIGHT, EXIT_FRAME, SMALL_FRAME = 0, 1, 14, 34
SPRITES = {FRAME_LEFT: (128, 88), FRAME_RIGHT: (96, 88),
           EXIT_FRAME: (48, 32), SMALL_FRAME: (32, 32)}
ICON_SPRITES = {"play": (2, (16, 16)), "next": (3, (16, 16)),
                "prev": (4, (16, 16)), "pause": (5, (32, 16)),
                "stop": (6, (32, 16)), "repeat": (8, (16, 16))}


def write(path, text):
    os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
    with open(path, "w", newline="\n") as f:
        f.write(text)


def plain_art():
    """{piece: picture} of plain shapes, for what has no art"""
    from PIL import Image, ImageDraw

    gold, white = (200, 160, 64, 255), (255, 255, 255, 255)
    out = {"BG": Image.new("RGBA", BOXES["BG"][2:], (48, 44, 68, 255))}
    for key, rect, width in (("PANEL", (0, 0, 1343, 503), 12),
                             ("EXIT", (4, 36, 259, 155), 8),
                             ("BUTTON", (0, 0, 167, 167), 10)):
        out[key] = Image.new("RGBA", BOXES[key][2:])
        ImageDraw.Draw(out[key]).rectangle(rect, outline=gold, width=width)

    draw = {}
    for name in ICONS:
        out[name] = Image.new("RGBA", (ICON, ICON))
        draw[name] = ImageDraw.Draw(out[name])
    draw["play"].polygon([(24, 16), (72, 44), (24, 72)], fill=white)
    for x in (22, 52):
        draw["pause"].rectangle((x, 18, x + 13, 70), fill=white)
    draw["stop"].rectangle((20, 20, 68, 68), fill=white)
    draw["next"].polygon([(10, 20), (40, 44), (10, 68)], fill=white)
    draw["next"].polygon([(40, 20), (70, 44), (40, 68)], fill=white)
    draw["next"].rectangle((70, 20, 78, 68), fill=white)
    out["prev"] = out["next"].transpose(Image.FLIP_LEFT_RIGHT)
    draw["repeat"].arc((16, 16, 72, 72), 30, 320, fill=white, width=9)
    draw["repeat"].polygon([(56, 32), (80, 36), (76, 12)], fill=white)
    return out


def saturn_art(disc):
    """{piece: picture} from the Saturn disc, in its own pixels (nearest)"""
    from PIL import Image
    from tile_dumper import decompress_lzss

    def read(name):
        with open(os.path.join(disc, name), "rb") as f:
            return f.read()

    prg, chr_, mp = read("TITLE.PRG"), read("TITLE.CHR"), read("TITLE.MAP")

    def rgb(c):
        return ((c & 31) << 3, (c >> 5 & 31) << 3, (c >> 10 & 31) << 3, 255)

    def stream(at, size):
        start = at - MAP_DELTA
        if start < 0 or not size or start + size > len(mp):
            raise ValueError(f"invalid TITLE.MAP stream at {at:#x} ({size} bytes)")
        return decompress_lzss(mp[start:start + size])

    screen = Image.new("RGBA", (320, 256), (0, 0, 0, 255))
    for half in range(2):
        table = struct.unpack_from(">6I", prg, BG_TABLE - BASE + 24 * half)
        tiles, pal, cells = (
            stream(at, size) for at, size in zip(table[::2], table[1::2]))
        colours = struct.unpack_from(">256H", pal)
        # a 4-byte header, then a word per cell: 0 is empty, else the tile
        # starts at word * 32
        for i, word in enumerate(struct.unpack_from(">1280H", cells, 4)):
            if not word:
                continue
            tile = tiles[word * 32:word * 32 + 64]
            if len(tile) != 64:
                raise ValueError(f"invalid background tile {word} in layer {half}, cell {i}")
            for p, c in enumerate(tile):
                if c:
                    screen.putpixel((i % 40 * 8 + p % 8, i // 40 * 8 + p // 8),
                                    rgb(colours[c]))

    colours = struct.unpack_from(">16H", prg, PALETTE - BASE + 2)

    def sprite(number, size):
        w, h, off = struct.unpack_from(">BBH", prg, BANK - BASE + 4 * number)
        if (w * 2, h * 2) != size:
            raise ValueError(f"unexpected size of sprite {number}: {w * 2}x{h * 2}")
        n = size[0] * size[1] // 2
        data = chr_[BANK_CHR + off * 8:BANK_CHR + off * 8 + n]
        if len(data) != n:
            raise ValueError(f"truncated sprite {number}")
        im = Image.new("RGBA", size)
        im.putdata([rgb(colours[c]) if c else (0, 0, 0, 0)
                    for b in data for c in (b >> 4, b & 15)])
        return im

    def trim(im):
        box = im.getbbox()
        if box is None:
            raise ValueError("empty Music Hall sprite")
        return im.crop(box)

    def boxed(im, key):
        return im.resize(BOXES[key][2:], Image.NEAREST)

    frame = Image.new("RGBA", (224, 88))
    frame.paste(sprite(FRAME_LEFT, SPRITES[FRAME_LEFT]), (0, 0))
    frame.paste(sprite(FRAME_RIGHT, SPRITES[FRAME_RIGHT]), (128, 0))
    frame = trim(frame)
    # only the border: inside are the Saturn's time captions
    frame.paste((0, 0, 0, 0), (12, 12, frame.width - 12, frame.height - 12))
    out = {
        # 320x240 of the 320x256 layer: 4:3 with square pixels
        "BG": boxed(screen.crop((0, 8, 320, 248)), "BG"),
        "PANEL": boxed(frame, "PANEL"),
        "EXIT": boxed(trim(sprite(EXIT_FRAME, SPRITES[EXIT_FRAME])), "EXIT"),
        "BUTTON": boxed(trim(sprite(SMALL_FRAME, SPRITES[SMALL_FRAME])),
                        "BUTTON"),
    }
    for name, (number, size) in ICON_SPRITES.items():
        im = trim(sprite(number, size))
        k = min(5, ICON // max(im.size))
        out[name] = im.resize((im.width * k, im.height * k), Image.NEAREST)
    return out


def main(disc, art, out):
    try:
        from PIL import Image, ImageFilter
    except ImportError:
        # only a build with the title menu art includes this header, and
        # title_menu_gfx.py needs PIL for that too
        write(out, "// no PIL: no title menu, so no Music Hall\n")
        return

    paths = {key: os.path.join(art, name) for key, name in OWNER.items()}
    owner = {key for key, path in paths.items() if os.path.isfile(path)}
    saturn = {}
    if len(owner) < len(OWNER):
        try:
            saturn = saturn_art(disc)
        except FileNotFoundError as e:
            print(f"music hall: no Saturn art: {e.filename}")
        except (OSError, AssertionError, struct.error, IndexError, ValueError) as e:
            sys.exit(f"music hall: invalid Saturn art in {disc}: {e}")
    pieces = plain_art() if len(owner.union(saturn)) < len(OWNER) else {}
    pieces.update(saturn)
    for key, path in paths.items():
        if key not in owner:
            continue
        im = Image.open(path).convert("RGBA")
        if key in BOXES:
            im = im.resize(BOXES[key][2:], Image.LANCZOS)
        elif im.width > ICON or im.height > ICON:
            sys.exit(f"music hall: {path} is larger than {ICON}x{ICON}")
        pieces[key] = im
    # no pause picture at all: the owner's play icon stays
    if "play" in owner and "pause" not in owner and "pause" not in saturn:
        pieces["pause"] = pieces["play"]
    for key in OWNER:
        source = ("owner" if key in owner else
                  "Saturn" if key in saturn else "plain")
        print(f"music hall: {key} <- {source}")

    atlas = Image.new("RGBA", (SIZE, SIZE))
    pieces["BLUR"] = (pieces["BG"].resize(BOXES["BLUR"][2:], Image.LANCZOS)
                      .filter(ImageFilter.GaussianBlur(2)))
    for key, (x, y, w, h) in BOXES.items():
        if key in ("BG", "BLUR"):
            # a stretched copy under it: the filter at the right and bottom
            # edge then reads the picture, not transparent pixels
            atlas.paste(pieces[key].resize((w + T, h + T), Image.NEAREST),
                        (x, y))
        atlas.paste(pieces[key], (x, y))
    c = ["// generated by tools/music_hall_gfx.py: do not commit (game-derived art)",
         f"#define MH_ICON {ICON}"]
    for key, (x, y, w, h) in BOXES.items():
        c += [f"#define MH_{key}_U {x // T}", f"#define MH_{key}_V {y // T}",
              f"#define MH_{key}_W {w // T}", f"#define MH_{key}_H {h // T}"]
    for i, name in enumerate(ICONS):
        im = pieces[name]
        x, y = 1536 + i % 3 * (ICON + T), 1800 + i // 3 * (ICON + T)
        atlas.paste(im, (x + (ICON - im.width) // 2, y + (ICON - im.height) // 2))
        c += [f"#define MH_{name.upper()}_U {x // T}",
              f"#define MH_{name.upper()}_V {y // T}"]
    png = io.BytesIO()
    atlas.save(png, "PNG", optimize=True)
    data = png.getvalue()
    c.append("static const unsigned char g_MhPng[] = {")
    c += ["    " + ",".join(str(b) for b in data[i:i + 32]) + "," for i in range(0, len(data), 32)]
    c.append("};")
    write(out, "\n".join(c) + "\n")
    print(f"music hall: atlas {len(data) // 1024} KB")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(*sys.argv[1:])
