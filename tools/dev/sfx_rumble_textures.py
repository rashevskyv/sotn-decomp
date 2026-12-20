#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Rumble texture per sound: measure each rumble SFX, pick a texture row.

For every SFX id with a rumble class (src/pc/sfx_rumble_table.h) this renders
the sound as the SPU plays it (played pitch, ADSR, script key-ons; uses
extract_patterns.py as a library), measures pitch, noisiness, length, attack
and separate strokes, and maps them to one of the texture rows of
src/pc/sfx_rumble.c. A percussive sound (2 or more strokes that each die out
fast: bones, knocks, stomps, chimes) becomes one tap per stroke at the
stroke's frame. Writes the committed inputs of tools/gen_sfx_rumble.py, so
its --check needs no disc:
  tools/sfx_rumble_textures.txt two hex digits per id from 0x600: burst
                                length and row
  tools/sfx_rumble_hits.txt     the stroke frames of the tap trains
  --json FILE                   per id: the features and the chosen row
Needs numpy and the US disc files (REPO/disks/us). From the repo root:
  python3 -B tools/dev/sfx_rumble_textures.py --repo ~/sotn/sotn-decomp
Origin: research/haptic_patterns/texture_features.py (TEXTURE_DESIGN.md).
"""
import argparse
import json
import math
import re
import sys
from collections import Counter, defaultdict
from pathlib import Path

sys.dont_write_bytecode = True  # no __pycache__ next to the research files
import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import extract_patterns as ep

FS = ep.FS
CAP_S = ep.CAP_S
FRAME = FS // 60  # samples per haptic packet

# ---------------------------------------------------------------- mapping
# Bucket edges, set from the measured distribution (see TEXTURE_DESIGN.md).
TAP_FRAMES = 8      # heard length up to this: one tap
LONG_FRAMES = 30    # rough textures need at least this length (or a loop)
LOW_HZ = 500        # spectral median under this: low
HIGH_HZ = 1400      # spectral median over this: high
NOISY = 0.25        # pitch strength under this: noise
# Strokes: a frame RMS peak at least STROKE_DB near the top of the sound,
# STROKE_DIP dB over the dip since the stroke before. A stroke is percussive
# when it falls 12 dB within RING_FRAMES. 2 or more strokes, all
# percussive: a tap train, one tap per stroke; a stroke under WEAK_DB is a
# weak tap. Strokes closer than the tap plus the gap of sfx_rumble.c merge;
# strokes after HIT_FRAMES are dropped (the table holds 64 bits).
STROKE_DB = -12
STROKE_DIP = 10
RING_FRAMES = 5
# In these classes one percussive stroke is enough: a hit or a tink is one
# tap. Other classes (a swish, a grunt) keep their row.
IMPACT = ("HIT", "CLANG", "BREAK_SMALL", "PICKUP")
# Ringing impacts (clinks, tinks, coins, glass): one tap per stroke however
# long the stroke rings; the ringing tail gives no rumble. Per id: True = a
# ringing impact of another class, False = never a tap train (a swish or a
# whoosh in an impact class; the class row stays).
RINGING = ("CLANG", "BREAK_SMALL", "PICKUP")
TAPS = {"66B": True,   # AXE_KNIGHT_WEAPON_BREAK
        "6E1": True,   # RCEN_GLASS_BREAKS
        "67E": False,  # CANDLE_HIT_WHOOSH_A
        "67F": False,  # CANDLE_HIT_WHOOSH_B
        "689": False,  # WEAPON_SCRAPE_ECHO
        "68E": False,  # HEALTH_PICKUP: a long jingle
        "7A0": False,  # DEATH_TAKES_ITEMS
        "7A2": False,  # ITEM_YOINK
        "6A8": False}  # ALUCARD_SWORD_SWISH
WEAK_DB = -6
HIT_FRAMES = 64
GAP_FRAMES = 2      # still frames after every tick (sfx_rumble.c)
# The texture rows: one pattern per row, one letter per frame (1/60 s):
# X = strong tick frame, x = weak tick frame, . = still frame. Every tick is
# followed by 2 still frames or more (the gap rule of sfx_rumble.c).
# amp = share of the span rumble_min..rumble_max the row may use; weak = the
# level of an x frame; fall = level factor per pattern pass; low, high = the
# share of the class peak each band gets; then the two band frequencies.
#        name          pattern             amp  weak fall  low high  Hz   Hz
ROWS = [("CLASS",      "X..",              .50, 1.0, 1.0, None, None, 0, 0),
        ("TAP_LOW",    "XX",               1.0, 0.5, 1.0, 1.0, 0.4, 110, 250),
        ("TAP_HIGH",   "X",                .50, 0.5, 1.0, 0.0, 1.0, 160, 400),
        ("DEEP",       "XX......",         1.0, 1.0, .75, 1.0, 0.0,  90, 250),
        ("LOW",        "XX....",           .80, 1.0, .80, 1.0, 0.3, 120, 250),
        ("MID",        "X...",             .60, 1.0, .85, 0.6, 1.0, 160, 320),
        ("HIGH",       "X..x..",           .40, 0.5, .85, 0.0, 1.0, 160, 360),
        ("FINE",       "X..",              .15, 1.0, .90, 0.0, 1.0, 160, 480),
        ("ROUGH_LOW",  "X..x...X..x.....", .70, 0.5, .90, 1.0, 0.5, 110, 280),
        ("ROUGH_HIGH", "X..x..x...X..x..", .40, 0.5, .90, 0.3, 1.0, 160, 420)]
NAMES = [r[0] for r in ROWS]
# The longest burst of a class, in frames: the class says how much a sound
# matters, the sample says how it feels. Long classes keep their tail.
CLASS_FRAMES = dict(
    SWING=9, HIT=9, CLANG=12, BREAK_SMALL=15, EXPLODE_SMALL=18,
    EXPLODE_BIG=48, FIRE=24, ELECTRIC=24, STOMP_SOFT=6, STOMP_HARD=16,
    DOOR=30, RUBBLE=36, MAGIC=30, WING=9, PICKUP=12, LEVEL_UP=60,
    BOSS_BIG=60, BOSS_HURT=18)


def pick_row(f):
    """The texture row of a sound from its features. Keep in step with the
    decision list of TEXTURE_DESIGN.md."""
    hz, length = f["f50"], f["frames"]
    long_ = f["sustained"] or length >= LONG_FRAMES
    train = tap_train(f)
    if train:
        return train[0]
    if length <= TAP_FRAMES:
        return "TAP_LOW" if hz < LOW_HZ else "TAP_HIGH"
    if long_ and f["pitch_strength"] < NOISY:
        return "ROUGH_LOW" if hz < HIGH_HZ else "ROUGH_HIGH"
    if hz < LOW_HZ / 2:
        return "DEEP"
    if hz < LOW_HZ:
        return "LOW"
    if hz < HIGH_HZ:
        return "MID"
    if hz < 2 * HIGH_HZ:
        return "HIGH"
    return "FINE"


def strokes(db):
    """[(frame, dB, ring)] of the heard part: the separate strokes."""
    found, dip = [], 0.0
    for f, v in enumerate(db):
        peak = f + 1 >= len(db) or v >= db[f + 1]
        if peak and v >= STROKE_DB and (not found or v >= dip + STROKE_DIP):
            found.append(f)
            dip = v
        dip = min(dip, v)
    out = []
    for i, f in enumerate(found):
        stop = found[i + 1] if i + 1 < len(found) else len(db)
        ring = next((k for k in range(f, stop) if db[k] < db[f] - 12), stop) - f
        out.append((f, round(float(db[f]), 1), ring))
    return out


def tap_train(f):
    """A percussive sound with 2 or more strokes -> (tap row, on bits, weak
    bits): one tap per stroke, the first at frame 0. Else None."""
    st = f["strokes"]
    taps = TAPS.get(f["id"])
    ringing = f["cls"] in RINGING if taps is None else taps
    if (taps is False or len(st) < (1 if ringing or f["cls"] in IMPACT else 2)
            or (not ringing and any(r > RING_FRAMES for _f, _db, r in st))):
        return None
    row = "TAP_LOW" if f["f50"] < LOW_HZ else "TAP_HIGH"
    space = len(ROWS[NAMES.index(row)][1]) + GAP_FRAMES
    on = weak = 0
    last = None
    for frame, db, _ring in st:
        at = frame - st[0][0]
        if at >= HIT_FRAMES or (last is not None and at - last < space):
            continue
        on |= 1 << at
        weak |= (db < WEAK_DB) << at
        last = at
    return row, on, weak


BURST_UNIT = 4  # frames per step of the burst length in the table


def burst(f, cls, row):
    """Length of the burst in steps of BURST_UNIT frames, 1..15: the loud
    part of the sound, not longer than the class allows. 0: a tap row, one
    pass of its pattern."""
    if "." not in ROWS[NAMES.index(row)][1]:
        return 0
    frames = min(f["loud"], CLASS_FRAMES[cls])
    return max(1, min(15, math.ceil(frames / BURST_UNIT)))


# ---------------------------------------------------------------- render
# Sounds the stage code plays by number, so the extractor does not know their
# stage: name prefix -> the bank of that stage (src/boss/bo6/richter.c).
STAGE_OF = {"SFX_BOSS_RIC_": "SD_ZKBO6"}


def render(game, sfx_id, variant=0, prefer=None):
    """-> (audio at FS, stage variants, sustained) or None. prefer: the name
    of the bank to take where it holds the sound (then one variant)."""
    total = int(CAP_S * FS)
    out, used, variants, sustained = np.zeros(total), False, 1, False
    for frame, vab, prog, tone, note, vol in game.key_ons(sfx_id):
        banks = game.banks_for(vab, prog, tone, sfx_id)
        if not banks:
            continue
        named = [b for b in banks if b.name == prefer]
        if named:
            banks = named
        variants = max(variants, len(banks))
        bank = banks[min(variant, len(banks) - 1)]
        start = frame * FS // 60
        for t in (tone, tone + 1):
            v = ep.render_voice(bank, game.pitch, prog, t, note,
                                CAP_S - frame / 60)
            if not v:
                continue
            samples, loop, attr = v
            n = min(len(samples), total - start)
            if n <= 0:
                continue
            env = np.array(ep.adsr_levels(attr["adsr1"], attr["adsr2"], n))
            out[start:start + n] += np.array(samples[:n]) * env * vol * attr["vol"]
            sustained |= bool(loop) and env[-1] > 0.002
            used = True
    return (out, variants, sustained) if used else None


def features(x, sustained):
    n_frames = len(x) // FRAME
    rms = np.sqrt((x[:n_frames * FRAME].reshape(n_frames, FRAME) ** 2).mean(1))
    peak = rms.max()
    if peak <= 0:
        return None
    loud = np.nonzero(rms > 0.05 * peak)[0]  # -26 dB: what is heard
    first, last = int(loud[0]), int(loud[-1])
    seg = x[first * FRAME:(last + 1) * FRAME]
    # attack: 2 ms RMS, from 10 % to 90 % of the top
    w = FS // 500
    fine = np.sqrt((seg[:len(seg) // w * w].reshape(-1, w) ** 2).mean(1))
    a10 = int(np.argmax(fine > 0.1 * fine.max()))
    a90 = int(np.argmax(fine > 0.9 * fine.max()))
    # power spectrum: Hann frames of 1024, hop 512, zero padded for clicks
    size = 1024
    if len(seg) < size:
        seg = np.pad(seg, (0, size - len(seg)))
    hops = range(0, len(seg) - size + 1, size // 2)
    win = np.hanning(size)
    power = sum(np.abs(np.fft.rfft(seg[h:h + size] * win)) ** 2 for h in hops)
    freq = np.fft.rfftfreq(size, 1 / FS)
    band = (freq >= 40) & (freq <= 8000)
    p, fr = power[band], freq[band]
    total = p.sum() or 1.0
    cum = np.cumsum(p) / total
    f50 = float(fr[np.searchsorted(cum, 0.5)])
    # noisiness: the autocorrelation top of the loudest 4096 samples, for
    # periods of 50..2000 Hz (1 = a clean tone, 0 = noise)
    top = int(np.argmax(rms)) * FRAME
    chunk = x[max(0, top - 1024):max(0, top - 1024) + 4096]
    chunk = chunk - chunk.mean()
    ac = np.correlate(chunk, chunk, "full")[len(chunk) - 1:]
    lo, hi = FS // 2000, min(FS // 50, len(ac) - 1)
    strength, pitch = 0.0, 0.0
    if ac[0] > 0 and hi > lo:
        norm = ac[lo:hi] / ac[0] * len(chunk) / (len(chunk) - np.arange(lo, hi))
        k = int(np.argmax(norm))
        strength, pitch = float(max(0.0, min(1.0, norm[k]))), FS / (lo + k)
    # third octave flatness 100..6300 Hz (1 = white, 0 = one band)
    edges = 100 * 2 ** (np.arange(0, 19) / 3)
    thirds = np.array([power[(freq >= a) & (freq < b)].sum()
                       for a, b in zip(edges, edges[1:])]) + 1e-12
    flat = float(np.exp(np.log(thirds).mean()) / thirds.mean())
    # separate strokes: frame RMS peaks that rise 6 dB over the dip before
    db = 20 * np.log10(np.maximum(rms[first:last + 1], peak * 1e-3) / peak)
    onsets, dip, armed = 1, db[0], False
    for v in db[1:]:
        dip = min(dip, v)
        if v > dip + 6 and v > -20 and armed:
            onsets, dip, armed = onsets + 1, v, False
        if v < dip + 1:
            armed = True
        if not armed:
            dip = v
    return dict(
        frames=last - first + 1, loud=int((rms > 0.25 * peak).sum()),
        attack_ms=round((a90 - a10) * 2),
        f50=round(f50), centroid=round(float((fr * p).sum() / total)),
        low_share=round(float(p[fr < 300].sum() / total), 2),
        pitch_hz=round(pitch), pitch_strength=round(strength, 2),
        flatness=round(flat, 2), onsets=onsets, sustained=bool(sustained),
        strokes=strokes(20 * np.log10(np.maximum(rms[:last + 1], peak * 1e-3) / peak)))


def quantiles(values):
    q = np.percentile(values, [0, 10, 25, 50, 75, 90, 100])
    return " ".join(f"{v:7.0f}" if v >= 10 else f"{v:7.2f}" for v in q)


def measure(game, sfx_id, cls, name):
    """-> the features of the id with its row and burst, or None."""
    prefer = next((b for n, b in STAGE_OF.items() if name.startswith(n)), None)
    first = render(game, sfx_id, 0, prefer)
    if not first:
        return None
    found = []
    for v in range(first[1]):  # each stage's sample of the slot
        r = first if v == 0 else render(game, sfx_id, v, prefer)
        f = r and features(r[0], r[2])
        if f:
            f.update(cls=cls, id=f"{sfx_id:03X}")
            f["row"] = pick_row(f)
            found.append(f)
    if not found:
        return None
    rows = [f["row"] for f in found]
    # the row most samples of the slot agree on (the first of equals); a
    # sound of Richter comes from his bank, the second player bank
    want = Counter(rows).most_common(1)[0][0]
    if name.startswith("SFX_RIC_") and len(found) == 2:
        want = rows[1]
    f = next(f for f in found if f["row"] == want)
    train = tap_train(f)
    f.update(id=f"{sfx_id:03X}", name=name, cls=cls, variants=first[1],
             variant_rows=rows, burst=burst(f, cls, want),
             hits=list(train[1:]) if train and train[1] != 1 else None)
    return f


def felt(row, peak, lo=0.01, hi=0.07):
    """Amplitude in percent of the strong and the weak tick of a row for a
    class peak at full volume, at the default rumble_min and rumble_max."""
    _n, _pat, amp, weak, _fall, low, high, _lh, _hh = row
    share = 1.0 if low is None else max(low, high)
    span = (hi - lo) * amp
    return [100 * (lo + span * (peak * share * g) ** 1.5) for g in (1.0, weak)]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--repo", type=Path, default=Path.home() / "sotn/sotn-decomp")
    ap.add_argument("--out", type=Path, default=HERE.parent,
                    help="folder of the two tables (default: tools/)")
    ap.add_argument("--json", type=Path, help="also write the features here")
    args = ap.parse_args()
    for _n, pat, *_rest in ROWS:  # the gap rule: 2 still frames after a tick
        assert len(pat) <= 16 and pat[0] == "X"
        if "." in pat:  # a tap has one pass: no gap of its own
            runs = re.findall(r"\.+|[Xx]+", pat.lstrip(".") * 2)[1:-1]
            assert all(len(r) >= 2 if r[0] == "." else len(r) <= 2
                       for r in runs), pat
    data = args.repo / "disks/us"
    if not (data / "SD_J010.VB").is_file():
        ap.exit(1, f"NO VAB DATA at {data}: nothing written.\n")
    game = ep.Game(args.repo, data)

    sounds, no_sample = [], []
    for sfx_id in range(ep.FIRST, ep.FIRST + len(game.rows)):
        cls = game.cls(sfx_id)
        if cls == "NONE":
            continue
        name = "SFX_" + game.names.get(sfx_id, "?")
        f = measure(game, sfx_id, cls, name)
        if f:
            sounds.append(f)
        else:
            no_sample.append(f"{sfx_id:03X} {cls} {name}")
    disagree = [s for s in sounds if len(set(s["variant_rows"])) > 1]

    print(f"rumble sounds with a sample: {len(sounds)}; without: {len(no_sample)}")
    print("\n".join("  no sample: " + s for s in no_sample))
    print("\nquantiles            min     10%     25%     50%     75%     90%     max")
    for key in ("frames", "loud", "attack_ms", "f50", "centroid", "low_share",
                "pitch_strength", "flatness", "onsets"):
        print(f"{key:15s} {quantiles([s[key] for s in sounds])}")

    by = defaultdict(list)
    for s in sounds:
        by[s["cls"]].append(s)
    print("\nper class: n, f50 min/median/max, frames, loud frames, pitch "
          "strength (medians), rows")
    for cls, group in sorted(by.items()):
        hz = sorted(s["f50"] for s in group)
        print(f"{cls:14s} {len(group):3d} {hz[0]:5d} {hz[len(hz) // 2]:5d} "
              f"{hz[-1]:5d}  {int(np.median([s['frames'] for s in group])):4d} "
              f"{int(np.median([s['loud'] for s in group])):4d} "
              f"{np.median([s['pitch_strength'] for s in group]):.2f}  "
              + " ".join(f"{k}:{v}" for k, v in Counter(
                  s["row"] for s in group).most_common()))
    # is a per-sound row worth it? octaves of f50 inside and between classes
    logs = {c: np.log2([s["f50"] for s in g]) for c, g in by.items()}
    allv = np.concatenate(list(logs.values()))
    within = math.sqrt(sum(((v - v.mean()) ** 2).sum() for v in logs.values())
                       / len(allv))
    between = math.sqrt(sum(len(v) * (v.mean() - allv.mean()) ** 2
                            for v in logs.values()) / len(allv))
    print(f"\nlog2(f50) spread in octaves: inside a class {within:.2f}, "
          f"between class means {between:.2f}")
    multi = [s for s in sounds if s["variants"] > 1]
    print(f"\nids with more than one stage sample: {len(multi)}; "
          f"their samples fall in different rows: {len(disagree)}")
    print("\n".join(f"  {s['id']} {s['cls']} {s['name']}: took {s['row']} of "
                    + " ".join(f"{k}:{v}" for k, v in Counter(
                        s["variant_rows"]).most_common()) for s in disagree))
    print("\nrows: " + " ".join(f"{k}:{v}" for k, v in Counter(
        s["row"] for s in sounds).most_common()))
    print("\nfelt amplitude in percent (strong/weak tick) per row for a class "
          "peak of 0.2, 0.4, 0.7:")
    for row in ROWS:
        print(f"{row[0]:11s} " + "  ".join(
            "{:.2f}/{:.2f}".format(*felt(row, p)) for p in (0.2, 0.4, 0.7)))

    trains = [s for s in sounds if s["hits"]]
    print(f"\ntap trains ({len(trains)}): id name row taps at frames (w = weak)")
    for s in trains:
        on, weak = s["hits"]
        print(f"  {s['id']} {s['name']:32s} {s['row']:8s} " + " ".join(
            f"{b}{'w' * (weak >> b & 1)}" for b in range(HIT_FRAMES) if on >> b & 1))

    if args.json:
        args.json.write_text(json.dumps(
            dict(meta=dict(fs=FS, tap_frames=TAP_FRAMES, long_frames=LONG_FRAMES,
                           low_hz=LOW_HZ, high_hz=HIGH_HZ, noisy=NOISY, rows=ROWS,
                           class_frames=CLASS_FRAMES, burst_unit=BURST_UNIT,
                           ring_frames=RING_FRAMES),
                 sounds=sounds), separators=(",", ":")))
    hits = ["# Generated by tools/dev/sfx_rumble_textures.py.",
            "# Tap trains: SFX id, then 64-bit masks in hex: bit n = a tap",
            "# starts n frames after the play; the second mask marks weak taps."]
    hits += [f"{s['id']} {s['hits'][0]:X} {s['hits'][1]:X}" for s in trains]
    (args.out / "sfx_rumble_hits.txt").write_text("\n".join(hits) + "\n")
    cells = ["00"] * len(game.rows)
    for s in sounds:
        cells[int(s["id"], 16) - ep.FIRST] = (
            f"{s['burst']:X}{NAMES.index(s['row']):X}")
    lines = ["# Generated by tools/dev/sfx_rumble_textures.py.",
             "# Two hex digits per SFX id from 0x600: the burst length in steps",
             "# of 4 frames (0 = one pass of a tap row) and the rumble texture",
             "# row. 00 = no sample: the row of the class. 16 ids per line."]
    lines += [" ".join(cells[i:i + 16]) for i in range(0, len(cells), 16)]
    (args.out / "sfx_rumble_textures.txt").write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
