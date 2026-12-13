#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Compile the Spanish Game Over picture for the original 8-bit palette."""
import os
import struct

from PIL import Image


def records(disc, root, fnv):
    data = disc("F_GO.BIN")
    if not data or len(data) < 0x1A200:
        print("game over es: no F_GO.BIN; the non-HD picture stays English")
        return []
    stock = data[0x8000:0x17000]
    if fnv(stock) != 0xBA7F2E46:
        print("game over es: unknown F_GO.BIN; the non-HD picture stays English")
        return []
    colors = struct.unpack_from("<256H", data, 0x1A000)
    palette = []
    for c in colors:
        palette.extend(((c & 31) * 255 // 31, ((c >> 5) & 31) * 255 // 31,
                        ((c >> 10) & 31) * 255 // 31))
    pal = Image.new("P", (1, 1))
    pal.putpalette(palette)
    source = os.path.join(root, "tools", "lang", "textures", "es",
                          "gameover_es__640_0_128x240_8_ba7f2e46.png")
    image = Image.open(source).convert("RGB").resize((256, 240), Image.Resampling.LANCZOS)
    pixels = image.quantize(palette=pal, dither=Image.Dither.FLOYDSTEINBERG).tobytes()
    assert len(pixels) == len(stock)
    return [{"name": "go_es_low", "x": 640, "y": 0, "w": 128, "h": 240,
             "first": fnv(stock[:256]), "whole": fnv(stock), "le": pixels}]
