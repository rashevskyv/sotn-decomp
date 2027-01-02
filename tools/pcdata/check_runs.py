#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Check generated PC data at the US disc offsets of its destination symbols."""

import itertools
import re
import sys
import tempfile
from functools import cache
from pathlib import Path

import pcdata


ROOT = Path(__file__).resolve().parents[2]
TEMPLATES = Path("tools/pcdata/src")
BOSS_VRAM = 0x80180000
WEAPON_VRAM = 0x8017A000
# BO2 extents come from boss_bo2.c's script/portrait relocation table.
# BO6 extents come from the raw data and BSS regions backing its .set aliases.
FIXED_SPANS = {
    "cutscene_data_bo2": (0x1CCC, 0x180),
    "gfx_portrait_bo2_0": (0x11E14, 0xD80),
    "gfx_portrait_bo2_1": (0x12B94, 0xD80),
    "bo6_pc_data_blob": (0x614, 0x2F70 - 0x614),
    "bo6_pc_sprites_blob": (0x303C, 0x26320 - 0x303C),
    "bo6_pc_bss_blob": (0x4E758, 0x516A8 - 0x4E758),
    # RNO4 water tables have shared C names and no address in symbols.us:
    # each starts where the D_us_ table before it ends.
    "water_surface_lines": (0x1094, 0xFC),
    "water_tile_rects": (0x1190, 0xF0),
    "water_slow_zones": (0x15F8, 0x18),
}
INITIALIZER = re.compile(
    r"^(?:(?:static|const)[ \t]+)*(\w+)[ \t]+(\w+)(?:\[([^=\n]*)\])?"
    r"(?:[ \t]+__attribute__\(\(aligned\(\d+\)\)\))?\s*=\s*\{\n(.*?)^\};",
    re.MULTILINE | re.DOTALL,
)
ELEMENT_SIZE = {"u8": 1, "s8": 1, "u16": 2, "s16": 2, "u32": 4, "s32": 4}
WEAPON_POINTER = re.compile(r"&\w+(?:\.\w+)?|\bNULL\b")
ADDRESS = re.compile(r"_(80[0-9A-F]{6})$")


def expected_layout(root, template, text):
    """Map template line numbers to disc offsets without using @@PCDATA offsets."""
    relative = template.relative_to(TEMPLATES)
    weapon = relative.parts[:2] == ("pc", "weapons")
    sizes = {}
    if weapon:
        # splat.us.weapon.yaml: 0x4000 bytes of graphics before each code
        # overlay, at a 0x7000 stride for the slots in WEAPON0.BIN.
        slot = int(relative.name.removeprefix("w_").removesuffix(".c.in"))
        base = 0x4000 + slot * 0x7000
        disc = Path("disks/us/BIN/WEAPON0.BIN")
        symbols = {}
    else:
        kind, stage = relative.parts[:2]
        folder, prefix = ("ST", "st") if kind == "st" else ("BOSS", "bo")
        disc = Path(f"disks/us/{folder}/{stage.upper()}/{stage.upper()}.BIN")
        config = (root / f"config/symbols.us.{prefix}{stage}.txt").read_text()
        symbols = {
            name: int(addr, 16)
            for name, addr in re.findall(r"(?m)^(\w+)\s*=\s*0x([0-9a-fA-F]+);", config)
        }

        sizes = {
            name: int(size, 0)
            for name, size in re.findall(
                r"(?m)^(\w+)\s*=\s*0x[\da-fA-F]+;[^\n]*?\bsize:(0x[\da-fA-F]+|[0-9]+)",
                config,
            )
        }

    # Only numeric C bounds and PSX symbol metadata give independent sizes.
    # Unsized arrays and host-only structs may have no reliable disc extent.
    types = dict(ELEMENT_SIZE)
    array_sizes = {}
    for element, alias, bound in re.findall(
        r"(?m)^typedef (\w+) (\w+)\[(0x[\da-fA-F]+|[0-9]+)\];", text
    ):
        if element in ELEMENT_SIZE:
            types[alias] = ELEMENT_SIZE[element]
            array_sizes[alias] = int(bound, 0) * types[alias]

    palette_table = re.search(r"\bg_WeaponCluts\b[^;\n]*=\s*\{([^}]+)\}", text)
    # N_ARRAY_PAL reserves 768 host bytes even for smaller US palettes.
    padded_palettes = set(re.findall(r"&(\w+)", palette_table[1])) if weapon and palette_table else set()
    locations = {}
    errors = []
    for match in INITIALIZER.finditer(text):
        ctype, symbol, bound, body = match.groups()
        lines = body.splitlines()
        if symbol not in FIXED_SPANS and not any(line.startswith("@@PCDATA ") for line in lines):
            continue
        line_no = text.count("\n", 0, match.start(4)) + 1
        if symbol in FIXED_SPANS:
            start, expected_size = FIXED_SPANS[symbol]
        elif weapon:
            address = re.fullmatch(r"D_([0-9A-F]+)_(80[0-9A-F]{6})", symbol)
            if not address:
                raise ValueError(f"no US address for {symbol}")
            encoded_base, addr = address.groups()
            if int(encoded_base, 16) != base:
                raise ValueError(f"{symbol} is in a different weapon slot")
            start, expected_size = base + int(addr, 16) - WEAPON_VRAM, None
        else:
            addr = ADDRESS.search(symbol)
            start = (int(addr[1], 16) if addr else symbols[symbol]) - BOSS_VRAM
            expected_size = None

        element_size = types.get(ctype)
        if element_size is None and weapon and WEAPON_POINTER.search(body):
            # WeaponAnimation stores its numeric payload in a byte array.
            element_size = 1

        if expected_size is None:
            expected_size = sizes.get(symbol)
            if expected_size is None and bound is None:
                expected_size = array_sizes.get(ctype)
            if (
                expected_size is None
                and ctype in ELEMENT_SIZE
                and bound
                and re.fullmatch(r"0x[\da-fA-F]+|[0-9]+", bound)
            ):
                expected_size = int(bound, 0) * element_size
            if expected_size == 768 and symbol in padded_palettes:
                expected_size = None

        offset = start
        for n, line in enumerate(lines, line_no):
            if line.startswith("@@PCDATA "):
                _, _, _, fmt, _, rows, *_ = line.split()
                if pcdata.FORMATS[fmt][0] != element_size:
                    raise ValueError(f"line {n}: {fmt} does not match {symbol}'s initializer width")
                locations[n] = (symbol, offset)
                offset += sum(pcdata.decode_rows(rows)) * element_size
            elif weapon:
                # Typed pointer fields occupy four bytes each on PSX.
                offset += 4 * len(WEAPON_POINTER.findall(line.partition("//")[0]))
        if expected_size is not None and offset - start != expected_size:
            errors.append(f"{symbol} at 0x{start:X}: expected {expected_size} bytes, got {offset - start}")
    return disc, locations, errors


@cache
def read_disc(path):
    return path.read_bytes()


def check_template(root, template, output):
    text = pcdata.read_text(root / template)
    disc, locations, errors = expected_layout(root, template, text)
    reference = read_disc(root / disc) if locations else b""
    pcdata.cmd_generate(root / template, output, root)
    generated = iter(pcdata.read_text(output).split("\n"))
    sources = {}
    runs = size = mismatches = overwrites = equivalent = 0
    for n, line in enumerate(text.split("\n"), 1):
        if line.startswith("@@PCDATA-SOURCE "):
            _, sid, file, _ = line.split()
            sources[sid] = root / file
            continue
        if not line.startswith("@@PCDATA "):
            if line.startswith("@@PCDATA"):
                raise ValueError(f"line {n}: malformed pcdata directive")
            if next(generated) != line:
                raise ValueError(f"line {n}: generator changed text outside a run")
            continue

        _, sid, off, fmt, _, rows, _, *patches = line.split()
        data = bytearray()
        for count in pcdata.decode_rows(rows):
            parsed = pcdata.parse_line(next(generated))
            if not parsed or parsed[1] != fmt or len(parsed[2]) != count:
                raise ValueError(f"line {n}: generator emitted an invalid numeric row")
            data.extend(pcdata.to_bytes(fmt, parsed[2]))
        if n not in locations:
            raise ValueError(f"line {n}: no US symbol layout for the run")
        symbol, offset = locations[n]
        if not data or offset < 0:
            raise ValueError(f"line {n}: invalid run span at 0x{offset:X}")
        expected = reference[offset:offset + len(data)]
        runs += 1
        size += len(data)

        source_offset = int(off, 16)
        if source_offset < 0:
            raise ValueError(f"line {n}: negative source offset")
        source = sources.get(sid)
        source_name = f"{source.relative_to(root)}+0x{source_offset:X}" if source else "zero fill"
        for patch in patches:
            for item in patch.split(","):
                pos, byte = (int(value, 16) for value in item.split(":"))
                if not 0 <= pos < len(data):
                    raise ValueError(f"line {n}: patch outside the run")
                old = read_disc(source)[source_offset + pos] if source else 0
                if old != byte:
                    overwrites += 1
                    print(f"  {template}:{n} patch {source_name} +0x{pos:X}: {old:02X} -> {byte:02X}")
        if expected != data:
            mismatches += 1
            diff = next(i for i, (a, b) in enumerate(itertools.zip_longest(expected, data)) if a != b)
            errors.append(
                f"line {n} {symbol}, run 0x{offset:X}, first difference 0x{offset + diff:X} "
                f"({source_name}): expected {expected[diff:diff + 8].hex() or '<end>'}, "
                f"got {data[diff:diff + 8].hex() or '<end>'}"
            )
        elif source != root / disc or source_offset != offset:
            equivalent += 1
    if next(generated, None) is not None:
        raise ValueError("generator emitted unexpected trailing text")
    print(f"{template.relative_to(TEMPLATES)}\t{runs}\t{size}\t{mismatches}\t{overwrites}\t{equivalent}")
    if not runs:
        print(f"  warning: {template}: no @@PCDATA runs")
    for error in errors:
        print(f"  {template}: {error}")
    return len(errors) + overwrites


def main():
    templates = sorted(path.relative_to(ROOT) for path in (ROOT / TEMPLATES).rglob("*.c.in"))
    if not templates:
        sys.exit("pcdata: no templates found")
    print("template\truns\tbytes\tmismatching runs\tpatch overwrites\tequivalent source runs")
    errors = 0
    with tempfile.TemporaryDirectory() as tmp:
        for template in templates:
            try:
                errors += check_template(ROOT, template, Path(tmp) / "generated.c")
            except (OSError, ValueError, KeyError, IndexError, StopIteration, SystemExit) as error:
                print(f"  {template}: invalid template or disc data: {error}")
                errors += 1
    print(f"pcdata: checked {len(templates)} templates, {errors} errors")
    return bool(errors)


if __name__ == "__main__":
    sys.exit(main())
