#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""List empty backdrop tile rows from the generated PC room data."""

import argparse
import re
from functools import cache
from pathlib import Path
from struct import iter_unpack

TILE = 16
CELL = 256
TOP_END = 20
BOTTOM_START = 226
FRAME_END = 240
SATURN_STAGES = ("stage15", "stage16", "rstage15", "rstage16", "stagewarp")
STITCHED = ("no0", "no4", "np3", "rno0", "rno3", "rno4")
LAYER = re.compile(
    r"\{\s*(\w+)\s*,\s*&?\w+\s*,\s*\{([^{}]+)\}\s*,\s*([^{}]+)\}"
)
ROOM_LAYER = re.compile(r"\{\s*([^,{}]+),\s*([^,{}]+)\}")


@cache
def source(path):
    return re.sub(r"/\*.*?\*/|//[^\n]*", "", path.read_text(), flags=re.S)


def initializer(path, name):
    match = re.search(
        rf"\b{re.escape(name)}\s*\[[^\]]*\]\s*=\s*\{{(.*?)\}}\s*;",
        source(path),
        re.S,
    )
    if not match:
        raise ValueError(f"{path}: missing array {name}")
    return match[1]


def numbers(text):
    return [int(word.strip(), 0) for word in text.split(",") if word.strip()]


def rooms(path, saturn):
    name = "s_SaturnStageRooms" if saturn else "rooms"
    body = initializer(path, name)
    if saturn:
        body = body.replace("{", "").replace("}", "")
    values = numbers(body)
    for i in range(0, len(values), 8):
        if values[i] == 0x40:
            return
        left, top, right, bottom, layout, tileset, _, _ = values[i : i + 8]
        # Transition triggers and Saturn room-index placeholders are not rooms.
        if tileset & 0xFF != 0xFF and left <= right and top <= bottom:
            yield i // 8, layout & 0xFF, (top, bottom)
    raise ValueError(f"{path}: missing room terminator")


@cache
def tile_rows(path, symbol, w, h):
    values = numbers(initializer(path, symbol))
    stride = w * TILE
    if len(values) != stride * h * TILE:
        raise ValueError(f"{path}: {symbol} has {len(values)} tiles for {w}×{h}")
    return tuple(any(values[i : i + stride]) for i in range(0, len(values), stride))


def empty_edges(rows):
    top = next((i for i, used in enumerate(rows) if used), len(rows))
    bottom = next((i for i, used in enumerate(reversed(rows)) if used), len(rows))
    return top, bottom


def native_bg_note(header, layout):
    # The native renderer uses plane 1 for the fixed, wrapping Saturn sky.
    prefix = header.parent / f"native_room{layout}_layer1"
    map_file = prefix.with_suffix(".map.bin")
    if not map_file.is_file():
        return ""
    width, height, *entries = (n for (n,) in iter_unpack("<H", map_file.read_bytes()))
    # bit 14 of the height: the cells are in layer 0's chars file (narrow.rs)
    shared, height = height & 0x4000, height & 0x3FFF
    cells = header.parent / f"native_room{layout}_layer0" if shared else prefix
    chars = cells.with_suffix(".chars.bin").read_bytes()
    palettes = prefix.with_suffix(".pal.bin").stat().st_size // 32
    if not width or not height or len(entries) != width * height:
        raise ValueError(f"{map_file}: invalid Saturn plane size")

    @cache
    def visible(entry):
        if entry >> 12 >= palettes:
            return False
        page, tile = divmod(entry & 0xFFF, 31 * 31)
        y, x = divmod(tile, 31)
        offset = page * (256 * 128) + y * 8 * 128 + x * 4
        return any(any(chars[offset + row : offset + row + 4])
                   for row in range(0, 8 * 128, 128))

    rows = [any(map(visible, entries[i : i + width]))
            for i in range(0, len(entries), width)]
    top, bottom = empty_edges(rows)
    return f" / шар Saturn 8×8 {width}×{height}, порожні {top}/{bottom}"


def layer_index(ref):
    match = re.fullmatch(r"&\w+\[(\d+)\]", ref.strip())
    return int(match[1]) if match else None


def scroll_y(kind, camera, room_h, layer_h, stage):
    # src/dra/5087C.c, with the PS1 camera and no draw offset.
    if kind in (1, 3):
        return camera
    if kind == 2:
        return camera // 2 + 0x76
    if kind == 4 and stage == "rchi":
        return camera // 2 + 0x80
    if kind == 6 and stage != "rdai":
        return camera // 2 - (room_h - 1) * 128 + layer_h * 128
    if kind in (4, 5, 6):
        return camera // 2
    return 4


def band_gap(rows, scrolls, start, end, wrap):
    # The reachable scroll offsets are contiguous for all current scroll kinds.
    for row in range((start + min(scrolls)) // TILE, (end - 1 + max(scrolls)) // TILE + 1):
        index = row % TILE if wrap else row
        if not 0 <= index < len(rows) or not rows[index]:
            return True
    return False


def audit_stage(stage, header, room_file, layers_name, mapping_name, saturn=False):
    defs = LAYER.findall(initializer(header, layers_name))
    mappings = ROOM_LAYER.findall(initializer(header, mapping_name))
    for room, layout, (top, bottom) in rooms(room_file, saturn):
        fg, bg = mappings[layout]
        fg_index = layer_index(fg)
        # The renderer takes its dimensions from the foreground definition.
        room_h = bottom - top + 1
        if fg_index is not None:
            _, fg_top, _, fg_bottom, _ = numbers(defs[fg_index][1])
            room_h = fg_bottom - fg_top + 1
        size = "висока" if room_h > 1 else "одноекранна"
        index = layer_index(bg)
        native_note = native_bg_note(header, layout) if saturn else ""
        if index is None:
            if bg.strip() not in ("NULL", "&layer_empty"):
                raise ValueError(f"{header}: unknown background {bg}")
            band = "смуга Saturn" if saturn else "смуга PS1" if room_h == 1 else "—"
            yield stage, room, size, "—", "—", "—", "—", "—", band, band, "без BG 0" + native_note
            continue
        symbol, rect, properties = defs[index]
        left, top, right, bottom, kind = numbers(rect)
        w, h = right - left + 1, bottom - top + 1
        _, flags = numbers(properties)
        tile_file = header
        if not saturn:
            tile_file = header.parent / f"{symbol}.h"
            if not tile_file.is_file() and header.parent.name == "us":
                tile_file = header.parent.parent / tile_file.name
        rows = tile_rows(tile_file, symbol, w, h)
        empty_top, empty_bottom = empty_edges(rows)
        scrolls = (scroll_y(kind, 4, room_h, h, stage),
                   scroll_y(kind, room_h * CELL - 252, room_h, h, stage))
        wrap = bool(flags & 0x1000)
        gaps = []
        for start, end in ((0, TOP_END), (BOTTOM_START, FRAME_END)):
            if saturn:
                label = "смуга Saturn"
            elif room_h == 1:
                label = "смуга PS1"
            elif flags & 1 and band_gap(rows, scrolls, start, end, wrap):
                label = "так"
            else:
                label = "—"
            gaps.append(label)
        note = symbol if flags & 1 else f"{symbol} (прихований)"
        yield stage, room, size, kind, w, h, empty_top, empty_bottom, *gaps, note + native_note


def audit(root, build):
    for group in ("st", "boss"):
        for gen in sorted((root / "src" / group).glob("*/gen")):
            stage = gen.parent.name
            if build and stage in STITCHED:
                gen = build / "saturn_stitches" / "src" / stage / "gen"
            header = gen / "layers.h"
            if not header.is_file():
                header = gen / "us" / "layers.h"
            if not header.is_file() and stage == "sel":
                continue  # The file select overlay has no stage tilemaps.
            room_file = header.with_name("rooms.c")
            if not room_file.is_file() and header.parent.name == "us":
                room_file = gen / "rooms.c"
            yield from audit_stage(stage, header, room_file, "layers", "rooms_layers")
    if build:
        for stage in SATURN_STAGES:
            header = build / "data" / "ST" / stage.upper() / "saturn_stage_data.h"
            yield from audit_stage(stage, header, header, "s_SaturnStageLayerDefs",
                                   "s_SaturnStageTileLayers", saturn=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--saturn-build", type=Path, metavar="DIR",
                        help="ENABLE_SATURN_STAGES=ON build with converted stage data")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[2]
    try:
        rows = list(audit(root, args.saturn_build))
    except (OSError, ValueError, IndexError) as error:
        parser.exit(1, f"{error}\n")
    if not rows:
        parser.exit(1, "No generated room data. Run make VERSION=us extract first.\n")
    print("| Зона | № | Кімната | scrollKind | w | h | Порожні зверху | Порожні знизу | 0–19 | 226–239 | BG 0 |")
    print("|" + " --- |" * 11)
    for row in rows:
        print("| " + " | ".join(map(str, row)) + " |")


if __name__ == "__main__":
    main()
