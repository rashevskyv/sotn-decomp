#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copy of research/haptic_patterns/extract_patterns.py: the sample decoder
# that tools/dev/sfx_rumble_textures.py uses as a library.
"""Prototype: HD rumble patterns from the game's own SFX samples.

Reads the PS1 VAB banks and the SFX tables of a sotn-decomp tree, decodes
the SPU-ADPCM samples each rumble sound plays, and turns each key-on (one
bank + program + tone pair + note) into a "note pattern": one byte per
1/60 s frame, low band in the high nibble, high band in the low nibble.
Then it writes, next to this file:
  patterns.json  per chosen SFX id: step_ms, low[], high[], env[], ...
  index.html     a self-contained page (plots + WebAudio + Joy-Con bars)

Read-only for the repo. Python 3 standard library only.
  python3 extract_patterns.py --repo ~/sotn/sotn-decomp
  python3 extract_patterns.py --repo ~/sotn/sotn-decomp --list   (all ids)
"""
import argparse
import base64
import hashlib
import json
import math
import re
import struct
import sys
from array import array
from collections import Counter
from pathlib import Path

FS = 22050            # analysis and preview sample rate
STEP_HZ = 60          # one pattern step per game frame = one haptic packet
CAP_S = 3.0           # longest preview of a sound that sustains
LOW_HZ = (20, 300)    # low band: boom, thump  -> LF actuator
HIGH_HZ = (300, 3000)  # high band: hiss, clang, crackle -> HF actuator
RELEASE = 0.55        # per-step release of the envelope (about 25 ms)
FIRST = 0x600

# The 40 sounds of the page, picked from sfx_rumble_table.h.
PICK = [
    0x60A, 0x63F, 0x6A8, 0x6BA,                # sword swings
    0x678, 0x62D, 0x622,                       # hits
    0x60D, 0x610, 0x6AF, 0x689,                # clangs, tinks
    0x6A5, 0x634, 0x619,                       # skull knock, candle, glass
    0x654, 0x65A, 0x697, 0x680, 0x65E, 0x629,  # explosions
    0x642, 0x64F, 0x676,                       # doors, switch
    0x64B, 0x646, 0x63C, 0x615,                # footsteps, landings, slam
    0x660, 0x6B5,                              # fire
    0x664,                                     # thunder
    0x668, 0x69F, 0x69A,                       # magic
    0x643,                                     # rubble
    0x7D2, 0x7D3, 0x7A5, 0x70B,                # boss
    0x67A, 0x687,                              # pickup, level up
]


# ------------------------------------------------------------ repo tables
def parse_tables(repo):
    sys.dont_write_bytecode = True  # leave no __pycache__ in the repo
    sys.path.insert(0, str(repo / "tools"))
    import gen_sfx_rumble as gen  # the repo's own name and class reader
    names = gen.read_names()

    rows = []  # vab, prog, note, volume, mode, tone, unk6
    for row in (repo / "src/dra/gen/us/sfx_config.h").read_text().splitlines():
        row = row.split("//", 1)[0].strip()
        if row:
            rows.append(tuple(int(v) for v in row.strip("{},").split(",")))

    table = (repo / "src/pc/sfx_rumble_table.h").read_text()
    table = table[table.index("s_SfxRumbleClasses"):]
    classes = re.findall(r"SFX_RUMBLE_(\w+)", table[:table.index("};")])

    profiles = {}  # class -> low, low_hz, high, high_hz, hold, decay, ..., tail
    rumble_c = (repo / "src/pc/sfx_rumble.c").read_text()
    for cls, body in re.findall(
            r"^\s*\[SFX_RUMBLE_(\w+)\]\s*=\s*\{([^{}]*)\}", rumble_c, re.M):
        v = [float(x) for x in body.split(",")]
        profiles[cls] = dict(low=v[0], low_hz=v[1], high=v[2], high_hz=v[3],
                             hold=v[4], decay=v[5], notes=v[9], tail=v[10])

    data = re.sub(r"//.*", "", (repo / "src/dra/sound_data.c").read_text())
    arrays = {n: [int(x, 0) & 0xFF for x in b.split(",") if x.strip()]
              for n, b in re.findall(r"s8 (\w+)\[\]\s*=\s*\{([^}]*)\};", data)}
    order = re.search(r"s8\*\s*g_SfxScripts\[\]\s*=\s*\{(.*?)\};", data, re.S)[1]
    scripts = [arrays[n] for n in re.findall(r"\w+", re.sub(r"#.*", "", order))]

    vm = (repo / "src/main/psxsdk/libsnd/vmanager.c").read_text()
    pitch = [int(x, 0) for x in re.findall(
        r"0x[0-9A-Fa-f]+", re.search(r"D_80032F14\[\]\s*=\s*\{(.*?)\};", vm, re.S)[1])]
    assert len(pitch) >= 12 * 16, "libsnd pitch table"
    return names, rows, classes, profiles, scripts, pitch


# ------------------------------------------------------------------ VAB
ADPCM_F0 = (0, 60, 115, 98, 122)
ADPCM_F1 = (0, 0, -52, -55, -60)


def decode_adpcm(data):
    """PS1 SPU-ADPCM -> (samples, loop_start or None, loops)."""
    out, s1, s2, loop_start, loops = [], 0, 0, None, False
    for off in range(0, len(data) - 15, 16):
        shift, flt = data[off] & 15, min(data[off] >> 4, 4)
        flags = data[off + 1]
        if flags & 4:
            loop_start = len(out)
        if shift > 12:
            shift = 9
        f0, f1 = ADPCM_F0[flt], ADPCM_F1[flt]
        for byte in data[off + 2:off + 16]:
            for nib in (byte & 15, byte >> 4):
                s = ((nib - 16 if nib & 8 else nib) << 12) >> shift
                s += (s1 * f0 + s2 * f1 + 32) >> 6
                s = max(-32768, min(32767, s))
                out.append(s)
                s2, s1 = s1, s
        if flags & 1:
            loops = bool(flags & 2)
            break
    return out, loop_start if loops else None, loops


class Bank:
    def __init__(self, vh_path, vb_path):
        vh, self.vb = vh_path.read_bytes(), vb_path.read_bytes()
        self.name = vh_path.stem
        form, _ver, _id, _fsize, _r, ps, _ts, vs = struct.unpack_from("<4sIIIHHHH", vh)
        assert form == b"pBAV", f"{vh_path}: not a VAB header"
        tn = 32 + 128 * 16
        assert len(vh) >= tn + ps * 512 + 512, f"{vh_path}: short header"
        self.progs, fake = [], 0  # (tones, mvol, fake index)
        for i in range(128):
            tones, mvol = struct.unpack_from("<BB", vh, 32 + 16 * i)
            self.progs.append((tones, mvol, fake))
            fake += tones != 0
        self.ps = ps
        # vol, center, shift, adsr1, adsr2, vag
        self.tones = [struct.unpack_from("<2xB1xBB10xHH2xh", vh, tn + 32 * i)
                      for i in range(ps * 16)]
        sizes = struct.unpack_from("<256H", vh, tn + ps * 512)
        self.vags, off = {}, 0
        for i in range(1, vs + 1):
            self.vags[i] = (off, sizes[i] << 3)
            off += sizes[i] << 3
        assert off == len(self.vb), f"{vb_path}: body is not the sum of its VAGs"
        self._pcm = {}

    def tone(self, prog, tone):
        """The tone a key-on of (prog, tone) plays, or None (libsnd: vag 0)."""
        tones, mvol, fake = self.progs[prog] if prog < 128 else (0, 0, 0)
        if not tones or fake >= self.ps or not 0 <= tone < 16:
            return None
        vol, center, shift, adsr1, adsr2, vag = self.tones[fake * 16 + tone]
        if vag not in self.vags or not vol:  # vol 0: an empty slot of a stage
            return None
        return dict(vol=vol * mvol / 127 / 127, center=center, shift=shift,
                    adsr1=adsr1, adsr2=adsr2, vag=vag)

    def pcm(self, vag):
        if vag not in self._pcm:
            off, size = self.vags[vag]
            self._pcm[vag] = decode_adpcm(self.vb[off:off + size])
        return self._pcm[vag]

    def digest(self, prog, tone):
        """Identity of what (prog, tone) and (prog, tone + 1) sound like."""
        h = hashlib.sha1()
        for t in (tone, tone + 1):
            a = self.tone(prog, t)
            if a:
                off, size = self.vags[a["vag"]]
                h.update(self.vb[off:off + size])
                h.update(repr(sorted(a.items())).encode())
        return h.hexdigest()[:12]


def note2pitch(pitch_table, note, center, shift):
    """libsnd note2pitch2(note, fine 0), as SsUtKeyOnV calls it: SPU pitch,
    0x1000 = 44100 Hz. 0: a note below the table (libsnd reads garbage)."""
    fine = shift // 8
    n = note + 60 - center + fine // 16
    if n < 0:
        return 0
    octave, pos = n // 12, n % 12
    p = pitch_table[pos * 16 + fine % 16]
    octave -= 5
    return p << octave if octave > 0 else p >> -octave


def adsr_levels(adsr1, adsr2, n_out):
    """SPU envelope 0..1 of a held key, one value per output sample."""
    def rate(shift, step, expo, inc, level):
        cycles = 1 << max(0, shift - 11)
        st = step << max(0, 11 - shift)
        if expo and inc and level > 0x6000:
            cycles *= 4
        if expo and not inc:
            st = (st * level) >> 15
        return cycles, st
    ticks_per = 44100 // FS
    sustain_at = ((adsr1 & 15) + 1) * 0x800
    sus_dec = bool(adsr2 & 0x4000)
    out, level, phase, t = [], 0, 0, 0
    while len(out) < n_out:
        if phase == 0:
            cyc, st = rate((adsr1 >> 10) & 31, 7 - ((adsr1 >> 8) & 3),
                           adsr1 & 0x8000, True, level)
        elif phase == 1:
            cyc, st = rate((adsr1 >> 4) & 15, -8, True, False, level)
        else:
            step = (adsr2 >> 6) & 3
            cyc, st = rate((adsr2 >> 8) & 31, -8 + step if sus_dec else 7 - step,
                           adsr2 & 0x8000, not sus_dec, level)
            if st == 0 or (st > 0 and level >= 0x7FFF) or (st < 0 and level <= 0):
                out.extend([level / 0x7FFF] * (n_out - len(out)))
                break
        t += cyc
        want = min(n_out, t // ticks_per)
        out.extend([level / 0x7FFF] * (want - len(out)))
        level = max(0, min(0x7FFF, level + st))
        if phase == 0 and level >= 0x7FFF:
            phase = 1
        if phase == 1 and level <= sustain_at:
            phase = 2
    return out


def render_voice(bank, pitch_table, prog, tone, note, cap):
    """One SPU voice at FS, unit gain, no envelope.
    -> (samples, loop (start, end) in output samples or None, tone attrs)."""
    attr = bank.tone(prog, tone)
    if not attr:
        return None
    src, loop_start, loops = bank.pcm(attr["vag"])
    if not src:
        return None
    step = note2pitch(pitch_table, note, attr["center"], attr["shift"]) / 4096 * 44100 / FS
    if step <= 0:
        return None
    n_src = len(src)
    n_out = int(cap * FS) if loops else min(int(cap * FS), int(n_src / step))
    out, pos = [0.0] * n_out, 0.0
    span = n_src - (loop_start or 0)
    for i in range(n_out):
        j = int(pos)
        if j >= n_src:
            if not loops:
                break
            pos -= span * ((j - n_src) // span + 1)
            j = int(pos)
        a = src[j]
        b = src[j + 1] if j + 1 < n_src else (src[loop_start] if loops else 0)
        out[i] = (a + (b - a) * (pos - j)) / 32768.0
        pos += step
    loop = (int(loop_start / step), int(n_src / step)) if loops else None
    return out, loop, attr


# ------------------------------------------------------------- analysis
def one_pole(x, fc, highpass=False):
    a, y, out = 1.0 - math.exp(-2.0 * math.pi * fc / FS), 0.0, [0.0] * len(x)
    for i, v in enumerate(x):
        y += a * (v - y)
        out[i] = v - y if highpass else y
    return out


def bands(x):
    """-> (low band, high band) signals. Simple IIR: two poles per edge."""
    lp = one_pole(one_pole(x, LOW_HZ[1]), LOW_HZ[1])
    low = one_pole(lp, LOW_HZ[0], highpass=True)
    high = one_pole(one_pole(x, HIGH_HZ[0], True), HIGH_HZ[0], True)
    high = one_pole(one_pole(high, HIGH_HZ[1]), HIGH_HZ[1])
    return low, high


def step_edges(n_samples):
    steps = max(1, math.ceil(n_samples * STEP_HZ / FS))
    return [min(n_samples, round(i * FS / STEP_HZ)) for i in range(steps + 1)]


def envelope(x):
    """Peak of |x| per step, so a short attack survives a 16.7 ms step."""
    edges = step_edges(len(x))
    return [max((abs(v) for v in x[a:b]), default=0.0)
            for a, b in zip(edges, edges[1:])]


def dominant_hz(x):
    """Zero-crossing pitch of the loud part of a band signal (a hint)."""
    peak = max((abs(v) for v in x), default=0.0)
    if peak <= 0:
        return 0.0
    loud = [i for i, v in enumerate(x) if abs(v) > 0.25 * peak]
    seg = x[loud[0]:loud[-1] + 1]
    zc = sum(1 for a, b in zip(seg, seg[1:]) if (a < 0) != (b < 0))
    return zc * FS / (2.0 * max(1, len(seg)))


def fold(hz, lo, hi):
    """Octave-fold a frequency into the range an actuator renders well."""
    if hz <= 0:
        return 0
    while hz > hi:
        hz /= 2
    while hz < lo:
        hz *= 2
    return round(min(hz, hi))


class Patterns:
    """Note patterns, one per distinct (sample pair, note)."""

    def __init__(self, pitch_table):
        self.pitch, self.cache = pitch_table, {}

    def voices(self, bank, prog, tone, note, cap=CAP_S):
        return [v for v in (render_voice(bank, self.pitch, prog, t, note, cap)
                            for t in (tone, tone + 1)) if v]

    def get(self, bank, prog, tone, note):
        key = (bank.digest(prog, tone), note)
        if key in self.cache:
            return self.cache[key]
        voices = self.voices(bank, prog, tone, note)
        pat = None
        if voices:
            n = max(len(v[0]) for v in voices)
            mix = [0.0] * n
            for samples, _loop, _attr in voices:
                for i, v in enumerate(samples):
                    mix[i] += v
            low_sig, high_sig = bands(mix)
            low, high = envelope(low_sig), envelope(high_sig)
            # the loop of the voice with the longest loop body
            loops = [v[1] for v in voices if v[1]]
            loop = max(loops, key=lambda l: l[1] - l[0]) if loops else None
            length, loop_step = len(low), None
            if loop:
                end = max(1, math.ceil(loop[1] * STEP_HZ / FS))
                start = min(end - 1, loop[0] * STEP_HZ // FS)
                # a second pass of the body, so its envelope has settled
                end2 = min(len(low), end + (end - start))
                low = low[:start] + low[end2 - (end - start):end2]
                high = high[:start] + high[end2 - (end - start):end2]
                length, loop_step = len(low), start
            # one scale for both bands: the tone of the sound sets their
            # balance, the class row sets the strength
            peak = max(max(low), max(high)) or 1.0
            for env in (low, high):
                for i in range(len(env)):
                    v = env[i] / peak
                    env[i] = max(v, env[i - 1] * RELEASE) if i and not loop else v
            # drop the silent tail (below 1/2 step of 4 bits)
            while length > 1 and not loop and max(low[length - 1], high[length - 1]) < 1 / 30:
                length -= 1
            pat = dict(
                key=key, low=[round(v * 15) for v in low[:length]],
                high=[round(v * 15) for v in high[:length]], loop=loop_step,
                low_hz=fold(dominant_hz(low_sig), 80, 200),
                high_hz=fold(dominant_hz(high_sig), 226, 453),
                index=len(self.cache))
        self.cache[key] = pat
        return pat

    def table_bytes(self):
        """Size of the table: 1 byte per step + 4 bytes per pattern header
        (length, loop step, the two frequency hints)."""
        pats = [p for p in self.cache.values() if p]
        raw = sum(len(p["low"]) for p in pats)
        rle = 0
        for p in pats:  # (value, run) pairs
            steps = list(zip(p["low"], p["high"]))
            rle += 2 * (1 + sum(1 for a, b in zip(steps, steps[1:]) if a != b))
        return len(pats), raw, rle


def at(pat, band, step):
    """The runtime lookup: one table read, looping sounds wrap."""
    env, loop = pat[band], pat["loop"]
    if step < len(env):
        return env[step]
    if loop is None:
        return 0
    return env[loop + (step - loop) % (len(env) - loop)]


# --------------------------------------------------------------- sounds
class Game:
    def __init__(self, repo, data):
        (self.names, self.rows, self.classes, self.profiles, self.scripts,
         self.pitch) = parse_tables(repo)
        self.vab0 = Bank(data / "SD_J010.VH", data / "SD_J010.VB")
        self.stage = [Bank(vh, vh.with_suffix(".VB")) for vh in sorted(
            list(data.glob("ST/*/SD_Z*.VH")) + list(data.glob("BOSS/*/SD_Z*.VH")))]
        self.player = [Bank(data / f"VAB/{n}.VH", data / f"VAB/{n}.VB")
                       for n in ("SD_ALK", "SD_RIH")]
        self.patterns = Patterns(self.pitch)
        # SFX name -> stage banks whose overlay source names it (its own
        # files and the shared ../x.h files they include)
        self.usage = {}
        for kind in ("st", "boss"):
            for d in sorted((repo / "src" / kind).iterdir()):
                if not d.is_dir():
                    continue
                text = "".join(f.read_text(errors="replace")
                               for f in d.iterdir() if f.suffix in (".c", ".h"))
                for inc in set(re.findall(r'#include "\.\./(\w+\.h)"', text)):
                    if (d.parent / inc).is_file():
                        text += (d.parent / inc).read_text(errors="replace")
                stage = d.name.upper()
                for name in set(re.findall(r"\bSFX_(\w+)", text)):
                    self.usage.setdefault(name, set()).update(
                        (f"SD_ZK{stage}", f"SD_Z{stage}"))

    def cls(self, sfx_id):
        return self.classes[sfx_id - FIRST]

    def banks_for(self, vab, prog, tone, sfx_id):
        """Banks where a key-on of (vab, prog, tone) sounds, one per distinct
        sample, the most common first. Vab 1 is the bank of the player.
        Vab 3 is the bank of the stage: a slot holds another sound in each
        stage, so only the stages whose source names the sound count (all
        stages when none does: shared code)."""
        banks = {0: [self.vab0], 1: self.player, 3: self.stage}.get(vab, [])
        banks = [b for b in banks if b.tone(prog, tone)]
        used = self.usage.get(self.names.get(sfx_id, ""), ())
        if vab == 3 and any(b.name in used for b in banks):
            banks = [b for b in banks if b.name in used]
        by = {}
        for b in banks:
            by.setdefault(b.digest(prog, tone), []).append(b)
        return [v[0] for v in sorted(by.values(), key=len, reverse=True)]

    def key_ons(self, sfx_id):
        """-> [(frame, vab, prog, tone, note, volume 0..1)] of one play."""
        vab, prog, note, volume, _mode, tone, _unk = self.rows[sfx_id - FIRST]
        if vab != 9:
            return [(0, vab, prog, tone, note, volume / 127)]
        # a script: 6 bytes per note, 0xFF ends; the next note comes
        # timer + 1 frames later (sound.c: the script step runs each frame)
        out, frame, s = [], 0, self.scripts[prog + 1]
        for i in range(0, len(s) - 5, 6):
            if s[i] == 0xFF:
                break
            out.append((frame, s[i], s[i + 1], s[i + 3], s[i + 2],
                        volume / 127 * s[i + 4] / 127))
            frame += s[i + 5] + 1
        return out

    def render(self, sfx_id, want_audio=False):
        """One play of the sound as the runtime would rumble it.
        -> dict or None (no sample found)."""
        events, variants = [], 1
        for frame, vab, prog, tone, note, vol in self.key_ons(sfx_id):
            banks = self.banks_for(vab, prog, tone, sfx_id)
            if not banks:
                continue
            variants = max(variants, len(banks))
            for b in banks[1:]:  # the other stages' samples count for size
                self.patterns.get(b, prog, tone, note)
            pat = self.patterns.get(banks[0], prog, tone, note)
            if pat:
                events.append((frame, banks[0], prog, tone, note, vol, pat))
        if not events:
            return None

        # the voices as the SPU plays them: envelope and volume (for the
        # preview sound and for what Follow() reads from the live voice)
        total = int(CAP_S * FS)
        audio = [0.0] * total if want_audio else None
        level = [0.0] * (int(CAP_S * STEP_HZ) + 1)  # per frame, max of voices
        end, sustained = 0, False
        for frame, bank, prog, tone, note, vol, _pat in events:
            start = frame * FS // STEP_HZ
            for samples, loop, attr in self.patterns.voices(
                    bank, prog, tone, note, CAP_S - frame / STEP_HZ):
                n = min(len(samples), total - start)
                if n <= 0:
                    continue
                env = adsr_levels(attr["adsr1"], attr["adsr2"], n)
                gain = vol * attr["vol"]
                last = 0
                for i in range(n):
                    if env[i] > 0.002:
                        last = i
                    if audio is not None:
                        audio[start + i] += samples[i] * env[i] * gain
                sustained |= bool(loop) and last >= n - 2
                end = max(end, start + last + 1)
                for f in range(frame, min(len(level), (start + last) * STEP_HZ // FS + 1)):
                    i = min(n - 1, max(0, f * FS // STEP_HZ - start + FS // STEP_HZ // 2))
                    # volume registers are squared (libsnd)
                    level[f] = max(level[f], env[i] * gain * gain)

        steps = max(1, math.ceil(end * STEP_HZ / FS))
        low, high, follow, top = [], [], [], 0.0
        for f in range(steps):
            # the newest key-on restarts the pattern (SfxRumble_OnKeyOn)
            frame, *_rest, pat = [e for e in events if e[0] <= f][-1] if any(
                e[0] <= f for e in events) else (0, None)
            top = max(top, level[f])
            follow.append(round(100 * level[f] / top) if top > 0 else 0)
            low.append(at(pat, "low", f - frame) if pat else 0)
            high.append(at(pat, "high", f - frame) if pat else 0)
        first = events[0][6]
        info = dict(
            id=f"{sfx_id:03X}", name="SFX_" + self.names.get(sfx_id, "?"),
            cls=self.cls(sfx_id), step_ms=round(1000 / STEP_HZ, 3),
            duration=round(end / FS, 3),
            looping=any(e[6]["loop"] is not None for e in events),
            sustained=sustained,
            low=low, high=high, env=follow,
            low_hz=first["low_hz"], high_hz=first["high_hz"],
            bank=events[0][1].name, key_ons=len(events),
            key_on_frames=[e[0] for e in events], stage_variants=variants,
            bytes=sum(len(p["low"]) for p in {id(e[6]): e[6] for e in events}.values()),
            real_sample=True)
        if want_audio:
            audio = audio[:end]
            peak = max((abs(v) for v in audio), default=0.0) or 1.0
            pcm = array("h", (int(v / peak * 32000) for v in audio))
            if sys.byteorder == "big":
                pcm.byteswap()
            info["_pcm"] = base64.b64encode(pcm.tobytes()).decode()
        return info


def self_check():
    """The smallest checks that fail if the decoder or the envelope break."""
    # filter 0, shift 12: the nibbles are the samples; 0x7 -> 7, 0xF -> -1
    pcm, loop, loops = decode_adpcm(bytes([0x0C, 0x01] + [0xF7] * 14))
    assert pcm[:2] == [7, -1] and len(pcm) == 28 and not loops, pcm[:4]
    pcm, loop, loops = decode_adpcm(bytes([0x0C, 0x07] + [0] * 14))
    assert loops and loop == 0
    # a held key with the fastest attack and no decay reaches full level
    assert adsr_levels(0x00FF, 0x5FC0, 400)[-1] > 0.99
    # a 100 Hz tone is low band, a 1 kHz tone is high band
    for hz, want_low in ((100, True), (1000, False)):
        x = [math.sin(2 * math.pi * hz * i / FS) for i in range(FS // 4)]
        low, high = (max(envelope(b)) for b in bands(x))
        assert (low > 2 * high) == want_low and (high > 2 * low) != want_low, (hz, low, high)
    assert at(dict(low=[9, 5, 3], loop=1), "low", 6) == 3
    assert at(dict(low=[9, 5, 3], loop=None), "low", 6) == 0


def main():
    here = Path(__file__).resolve().parent
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--repo", type=Path, default=Path.home() / "sotn/sotn-decomp")
    ap.add_argument("--data", type=Path, help="disc files (default: REPO/disks/us)")
    ap.add_argument("--out", type=Path, default=here)
    ap.add_argument("--list", action="store_true",
                    help="print every rumble sound and the table size, write nothing")
    args = ap.parse_args()
    self_check()
    data = args.data or args.repo / "disks/us"
    if not (data / "SD_J010.VB").is_file():
        ap.exit(1, f"NO VAB DATA at {data}: nothing written. Extract the disc first.\n")
    game = Game(args.repo, data)

    if args.list:
        missing, by_vab, looping, sustained, variants = [], Counter(), [], [], 0
        for sfx_id in range(FIRST, FIRST + len(game.rows)):
            if game.cls(sfx_id) == "NONE":
                continue
            r = game.render(sfx_id)
            vab = game.rows[sfx_id - FIRST][0]
            by_vab[vab] += 1
            if not r:
                missing.append(f"{sfx_id:03X}")
                continue
            variants += r["stage_variants"] > 1
            if r["looping"]:
                looping.append(r["id"])
            if r["sustained"]:
                sustained.append(r["id"])
            print(f'{r["id"]} vab {vab} {r["cls"]:13} {r["duration"]:5.2f}s '
                  f'{"LOOP" if r["looping"] else "    "} notes {r["key_ons"]:2} '
                  f'bank {r["bank"]:9} x{r["stage_variants"]} {r["bytes"]:4}B {r["name"]}')
        count, raw, rle = game.patterns.table_bytes()
        print(f"\nrumble ids by vab: {dict(by_vab)}; no sample found: {missing}")
        print(f"looping sample ({len(looping)}): {' '.join(looping)}")
        print(f"sustain until key-off: {sustained}")
        print(f"ids whose sample differs by stage: {variants}")
        print(f"note patterns: {count}; steps (1 byte each): {raw}; "
              f"run-length: {rle} bytes; + {4 * count} bytes of headers")
        return

    sounds = []
    for sfx_id in PICK:
        r = game.render(sfx_id, want_audio=True)
        if not r:
            print(f"skip {sfx_id:03X}: no sample", file=sys.stderr)
            continue
        p = game.profiles[r["cls"]]
        r["profile"] = {k: p[k] for k in ("low", "high", "hold", "decay", "notes", "tail")}
        sounds.append(r)
        print(f'{r["id"]} {r["cls"]:13} {r["duration"]:.2f}s {r["name"]}')
    meta = dict(source=f"real VAB data: {data}", fs=FS, step_ms=round(1000 / STEP_HZ, 3),
                low_band_hz=LOW_HZ, high_band_hz=HIGH_HZ, levels=16,
                rumble_min=0.01, rumble_max=0.07, gamma=1.5)
    args.out.mkdir(parents=True, exist_ok=True)
    plain = [{k: v for k, v in s.items() if k != "_pcm"} for s in sounds]
    (args.out / "patterns.json").write_text(
        json.dumps(dict(meta=meta, sounds=plain), separators=(",", ":")))
    page = (here / "page_template.html").read_text(encoding="utf-8")
    (args.out / "index.html").write_text(page.replace("/*DATA*/null", json.dumps(
        dict(meta=meta, sounds=sounds), separators=(",", ":"))), encoding="utf-8")
    print(f"wrote {args.out / 'patterns.json'} and {args.out / 'index.html'}")


if __name__ == "__main__":
    main()
