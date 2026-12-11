#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Build the voice lines of the PSP Maria boss scene from the PSP files.

    python3 -I extract_boss_voice.py --iso DXC.iso --out DIR
    python3 -I extract_boss_voice.py --psp EXTRACTED_DISC --out DIR

Writes DIR/voice/psp/boss/<PSP id>.pcm: raw s16le, mono, 37800 Hz, the
format of src/pc/voice.c. <PSP id> is the PSP XA id the PSP scripts play
(3B8.pcm); src/st/cen/e_maria_pc.c asks for it. The .at3 names come from
the PSP XA table (src/dra_psp/63C08.c at3FileNames, index = id - 0x300).
The files are only read. Needs ffmpeg with the atrac3p decoder. Copy
DIR/voice next to the game, as for extract_voice.py.
"""
import argparse
import os
import subprocess
import sys

RATE = 37800
XA = "PSP_GAME/USRDIR/res/ps/snd_e/XA"

# PSP id -> .at3 name: the lines of the four scenes (prefight, postfight,
# glasses, help him)
LINES = {
    0x3B8: "190a", 0x3B9: "190b", 0x3BA: "190c", 0x3BB: "190d",
    0x3BC: "190e", 0x3BD: "190f", 0x3BE: "190g", 0x3BF: "190g1",
    0x3C0: "201a", 0x3C1: "201b", 0x3C4: "201d", 0x3C6: "201f",
    0x3C9: "202c1", 0x3CC: "202e", 0x3CF: "220a", 0x3D0: "220b",
}


def iso_dir(f, lba, size):
    """{NAME: (lba, size)} of an ISO 9660 directory"""
    f.seek(lba * 2048)
    data = f.read(size)
    out, i = {}, 0
    while i < len(data):
        n = data[i]
        if n == 0:  # the rest of this sector is padding
            i = (i // 2048 + 1) * 2048
            continue
        name = data[i + 33:i + 33 + data[i + 32]].decode("ascii", "replace")
        out[name.split(";")[0].upper()] = (
            int.from_bytes(data[i + 2:i + 6], "little"),
            int.from_bytes(data[i + 10:i + 14], "little"))
        i += n
    return out


def iso_read(f, path):
    f.seek(16 * 2048 + 156)  # the root directory record of the PVD
    root = f.read(34)
    entry = (int.from_bytes(root[2:6], "little"),
             int.from_bytes(root[10:14], "little"))
    for part in path.upper().split("/"):
        entry = iso_dir(f, *entry).get(part)
        if not entry:
            return None
    f.seek(entry[0] * 2048)
    return f.read(entry[1])


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    src = ap.add_mutually_exclusive_group(required=True)
    src.add_argument("--psp", help="the extracted PSP disc (with snd_e/XA)")
    src.add_argument("--iso", help="the PSP disc image")
    ap.add_argument("--out", required=True)
    ap.add_argument("--ffmpeg", default="ffmpeg")
    a = ap.parse_args()
    out = os.path.join(a.out, "voice", "psp", "boss")
    os.makedirs(out, exist_ok=True)
    iso = open(a.iso, "rb") if a.iso else None
    bad = 0
    for pid, name in sorted(LINES.items()):
        dst = os.path.join(out, f"{pid:03X}.pcm")
        if iso:
            data = iso_read(iso, f"{XA}/{name}.at3")
            if data is None:
                print(f"{pid:03X} {name}.at3: not in the image")
                bad += 1
                continue
            cmd = [a.ffmpeg, "-v", "error", "-y", "-i", "pipe:0"]
        else:
            data = None
            cmd = [a.ffmpeg, "-v", "error", "-y", "-i",
                   os.path.join(a.psp, XA, name + ".at3")]
        r = subprocess.run(
            cmd + ["-ac", "1", "-ar", str(RATE), "-f", "s16le", "-acodec",
                   "pcm_s16le", dst],
            input=data, capture_output=True)
        if r.returncode:
            print(f"{pid:03X} {name}: {r.stderr.decode()[-200:].strip()}")
            bad += 1
            continue
        ms = os.path.getsize(dst) * 1000 // (RATE * 2)
        print(f"{pid:03X} {name}.at3: {ms} ms")
    print(f"{len(LINES) - bad} of {len(LINES)} lines in {out}")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
