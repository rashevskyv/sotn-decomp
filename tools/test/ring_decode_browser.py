#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Compare the browser decoder with the Python reference on generated rings."""

import json
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS / "pc"))
import ring_decode


DECODE = """
const fs = require("node:fs");
const {RingDecoder, rgb565ToRgba} = require(process.argv[1]);
const bytes = fs.readFileSync(process.argv[2]);
const data = new Uint8Array(bytes.length);
data.set(bytes.subarray(0, 84));
const decoder = new RingDecoder(data);
// Exercise the optional header extension, records and pixels arriving in parts.
for (let n = 84; n < bytes.length; n++) {
  data[n] = bytes[n];
  decoder.readAvailable(n + 1);
}
const frames = decoder.frames.map(([record, pixels]) => {
  const rgba = new Uint8Array(pixels.length * 2);
  rgb565ToRgba(pixels, rgba);
  return [record, [...pixels], [...rgba].filter((_, i) => i % 4 !== 3)];
});
console.log(JSON.stringify([decoder.header, frames]));
"""


def main():
    colors = struct.pack("<6H", 0xF800, 0x07E0, 0x001F, 0x840F, 0xFFFF, 0x0000)
    record = dict(frame=1234, ms=4321, player_x=-510, player_y=1023,
                  camera_x=256, camera_y=-90, w=3, h=2, room=-1, cell_x=32,
                  cell_y=-1, stage=131, inverted=1, game_state=2, engine_step=20,
                  pad=0xA442, stage_name="RNO3", aspect="16:9", character="ALUCARD", lang="uk")
    frames = [(record, colors), (dict(record, pad=0, w=2, h=1), colors[:4]),
              (dict(record, w=1, h=2), colors[-4:])]
    with tempfile.TemporaryDirectory() as tmp:
        ring = Path(tmp) / "ring.bin"
        legacy = [({k: v for k, v in rec.items() if k != "pad"}, pixels) for rec, pixels in frames]
        for version, with_pad in ((1, False), (2, False), (2, True)):
            ring_decode.encode(ring, frames if with_pad else legacy, file_version=version)
            for cut in (False, True):
                if cut:
                    ring.write_bytes(ring.read_bytes()[:-1])
                expected_header, expected_frames = ring_decode.read(ring)
                assert len(expected_frames) == (2 if cut else 3)
                assert expected_frames[0][0]["pad"] == (record["pad"] if with_pad else "")
                expected = [[rec, list(px), list(ring_decode.rgb565_to_rgb(px))]
                            for rec, px in expected_frames]
                actual = subprocess.check_output(
                    ["node", "-e", DECODE, TOOLS / "editor" / "ring_decode.js", ring], text=True
                )
                assert json.loads(actual) == [expected_header, expected], (version, with_pad, cut)
    print("JS/Python v1 and v2 (with and without pad data) and RGB565 agree, including truncated files")


if __name__ == "__main__":
    main()
