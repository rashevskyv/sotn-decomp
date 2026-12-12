#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Build the voice lines of the PSP Maria boss scene from the PSP files.

    python3 -I extract_boss_voice.py --iso DXC.iso [--saturn SAT] --out DIR
    python3 -I extract_boss_voice.py --psp EXTRACTED_DISC [--saturn SAT] --out DIR

Writes DIR/voice/psp/boss/<PSP id>.pcm: raw s16le, mono, 37800 Hz, the
format of src/pc/voice.c. <PSP id> is the PSP XA id the PSP scripts play
(3B8.pcm); src/st/cen/e_maria_pc.c asks for it. The .at3 names come from
the PSP XA table (src/dra_psp/63C08.c at3FileNames, index = id - 0x300).
--saturn (the Saturn files: 0.BIN, SD/SDF0.PCM) also writes the Japanese
lines DIR/voice/jp/boss/<PSP id>.pcm from the Saturn fight (stage 14), for
the jp voice set. The Saturn has no "help him" scene: those two lines stay
the PSP's. The files are only read. Needs ffmpeg with the atrac3p decoder.
Copy DIR/voice next to the game, as for extract_voice.py.
"""
import argparse
import os
import struct
import subprocess
import sys

RATE = 37800
XA = "PSP_GAME/USRDIR/res/ps/snd_e/XA"

# The Saturn clips: SDF0.PCM, headerless mono IMA ADPCM at 22050 Hz
# (tools/saturn/assets/src/adpcm.rs decode_mono). Clip n is the {u32 offset,
# size} (big endian) at 0x0603941C + (n - 1) * 8 in 0.BIN (_VoxCdLoad).
SAT_LOAD, SAT_TABLE, SAT_RATE = 0x06004080, 0x0603941C, 22050
# PSP id -> its Saturn clips (gemini/g7_out/DIALOGUE.md): the Saturn says
# 0x3C9 in two clips
SATURN = {
    0x3B8: [0x7C], 0x3B9: [0x7D], 0x3BA: [0x7E], 0x3BB: [0x7F],
    0x3BC: [0x80], 0x3BD: [0x81], 0x3BE: [0x82], 0x3BF: [0x83],
    0x3C0: [0x84], 0x3C1: [0x85], 0x3C9: [0x86, 0x8E], 0x3C4: [0x8F],
    0x3CC: [0x90], 0x3C6: [0x91],
}
STEPS = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37,
         41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173,
         190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
         724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
         2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
         6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289,
         16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]
ADJUST = [-1, -1, -1, -1, 2, 4, 6, 8] * 2


def ima_mono(data):
    """SDF0.PCM bytes -> s16le bytes: high nibble first"""
    out, acc, scale = [], 0, 0
    for b in data:
        for n in (b >> 4, b & 15):
            s = STEPS[scale]
            d = (s >> 3) + (s if n & 4 else 0) + (s >> 1 if n & 2 else 0) + \
                (s >> 2 if n & 1 else 0)
            acc = max(-0x8000, min(0x7FFF, acc - d if n & 8 else acc + d))
            scale = max(0, min(len(STEPS) - 1, scale + ADJUST[n]))
            out.append(acc)
    return struct.pack(f"<{len(out)}h", *out)


def saturn(a, out):
    """voice/jp/boss from the Saturn files; the number of lines missing"""
    game = open(os.path.join(a.saturn, "0.BIN"), "rb").read()
    pcm = open(os.path.join(a.saturn, "SD", "SDF0.PCM"), "rb")
    os.makedirs(out, exist_ok=True)
    bad = 0
    for pid, clips in sorted(SATURN.items()):
        raw = b""
        for n in clips:
            at = SAT_TABLE - SAT_LOAD + (n - 1) * 8
            off, size = struct.unpack(">II", game[at:at + 8])
            pcm.seek(off)
            raw += ima_mono(pcm.read(size))
        dst = os.path.join(out, f"{pid:03X}.pcm")
        r = subprocess.run(
            [a.ffmpeg, "-v", "error", "-y", "-f", "s16le", "-ar", str(SAT_RATE),
             "-ac", "1", "-i", "pipe:0", "-ar", str(RATE), "-f", "s16le", dst],
            input=raw, capture_output=True)
        if r.returncode:
            print(f"jp {pid:03X}: {r.stderr.decode()[-200:].strip()}")
            bad += 1
            continue
        ms = os.path.getsize(dst) * 1000 // (RATE * 2)
        print(f"jp {pid:03X} Saturn clip {'+'.join('%X' % n for n in clips)}: "
              f"{ms} ms")
    print(f"{len(SATURN) - bad} of {len(SATURN)} Japanese lines in {out}")
    return bad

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
    ap.add_argument("--saturn", help="the Saturn files (0.BIN, SD/SDF0.PCM)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--ffmpeg", default="ffmpeg")
    a = ap.parse_args()
    bad = saturn(a, os.path.join(a.out, "voice", "jp", "boss")) \
        if a.saturn else 0
    out = os.path.join(a.out, "voice", "psp", "boss")
    os.makedirs(out, exist_ok=True)
    iso = open(a.iso, "rb") if a.iso else None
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
