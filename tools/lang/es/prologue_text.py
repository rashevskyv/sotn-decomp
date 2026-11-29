#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The Spanish prologue scroll script for the pack (prologue.bin).

The text is the project's own translation of the US scroll (prologue.txt): paragraphs split by a
blank line, one scroll line a text line, the same lines per paragraph as the English one so the
scroll keeps its timing with the narration. The script format and the placement are those of
tools/lang/uk/prologue_text.py: a byte 0x80 + i is the glyph map[i] (a Shift-JIS code drawn by
func_80106A28), 0x20 a space, then after each line 1 (new line) or 2 (new paragraph) and the
start column of the next line.

prologue.bin: "SOTNPRL1", u32 first column, u32 n, n x u16 map, u32 size, size script bytes
(the last one 0). Little endian. src/pc/lang.c reads it.
"""
import importlib.util
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("prologue_uk", os.path.join(HERE, "..", "uk", "prologue_text.py"))
uk = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(uk)

MARKS = {",": 0x8143, ".": 0x8144, ":": 0x8146, ";": 0x8147, "?": 0x8148, "!": 0x8149,
         "'": 0x8166, "-": 0x815D}


def code(ch, custom):
    if ch in custom:
        return custom[ch]
    if ch in MARKS:
        return MARKS[ch]
    if "A" <= ch <= "Z":
        return 0x8260 + ord(ch) - ord("A")
    if "a" <= ch <= "z":
        return 0x8281 + ord(ch) - ord("a")
    if "0" <= ch <= "9":
        return 0x824F + ord(ch) - ord("0")
    sys.exit(f"prologue: no glyph for {ch!r}")


def pack_bytes(path, custom):
    """prologue.bin from prologue.txt; custom: {char: private code} of the 12x16 font."""
    text = open(path, encoding="utf-8").read().strip().replace("\r", "")
    paras = [p.split("\n") for p in text.split("\n\n")]
    lines = [(line, pi < len(paras) - 1 and li == len(p) - 1)
             for pi, p in enumerate(paras) for li, line in enumerate(p)]
    chars, script = [], bytearray()
    for i, (line, para_end) in enumerate(lines):
        if uk.end_column(line) > uk.LAST_COL:
            sys.exit(f"prologue line {i + 1} is too long: {line}")
        for ch in line:
            if ch == " ":
                script.append(0x20)
                continue
            if ch not in chars:
                chars.append(ch)
            script.append(0x80 + chars.index(ch))
        if i + 1 < len(lines):
            script += bytes([2 if para_end else 1, uk.column(lines[i + 1][0])])
    script.append(0)
    if len(chars) > 0x80:
        sys.exit(f"prologue: {len(chars)} different characters, at most 128")
    return (b"SOTNPRL1" + struct.pack("<II", uk.column(lines[0][0]), len(chars))
            + b"".join(struct.pack("<H", code(c, custom)) for c in chars)
            + struct.pack("<I", len(script)) + bytes(script))
