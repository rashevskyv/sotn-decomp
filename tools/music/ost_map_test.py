#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Offline tests of ost_map.py with synthetic tones (numpy only):

    python3 -I tools/music/ost_map_test.py
"""
import os
import sys
import unittest

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ost_map as m  # noqa: E402

S = m.RATE
P = 8 * S           # one loop pass
PRE = S             # music before the loop pass
LEAD = int(0.7 * S)  # soundtrack lead-in that the PS1 track does not have


def melody(seed, seconds, note=0.4):
    """random notes, one pitch class at a time"""
    rng = np.random.default_rng(seed)
    out = []
    for _ in range(int(seconds / note)):
        f = 130.81 * 2 ** (rng.integers(0, 24) / 12)
        t = np.arange(int(note * S)) / S
        out.append(6000 * np.sin(2 * np.pi * f * t) + 2500 * np.sin(4 * np.pi * f * t))
    return np.concatenate(out).astype(np.float32)


PRE_X, BODY = melody(1, 1.5)[:PRE], melody(2, 8.0)[:P]
LEAD_X = melody(3, 1.0)[:LEAD]
# the PS1 track: PRE, then a loop pass of P twice, once more; intro = PRE + 2P
XA = np.concatenate([PRE_X, BODY, BODY, BODY])
REF = m.Ref(0x303, XA, PRE + 2 * P, P, PRE + 3 * P)


def analyse(x, ref=REF):
    c, _ = m.chroma(x)
    lag = m.identify(c, {ref.id: ref})[0][2]
    return m.analyse(x, c, ref, lag)


def c_table_loop(line, intro, loop):
    """src/pc/music.c Loops + TableLoop of a loops.txt line, one loop track"""
    _, s, a, b, _ = line.split()
    s, a, b = int(s), int(a), int(b)
    return bool(b and abs((b - a) - loop) <= S and (a > s or abs(intro - loop) <= S))


class Tones(unittest.TestCase):
    def test_two_passes_fit(self):
        x = np.concatenate([LEAD_X, PRE_X, BODY, BODY])
        r = analyse(x)
        self.assertEqual(r["class"], "fits")
        self.assertLess(abs(r["start"] - LEAD), S // 20)
        self.assertLess(abs(r["loop_start"] - (LEAD + PRE)), S // 20)
        self.assertLess(abs(r["loop_end"] - (LEAD + PRE + P)), S // 20)
        line = m.loop_line(dict(id="303", start=r["start"], loop_start=r["loop_start"],
                                loop_end=r["loop_end"], level=r["level"]))
        self.assertTrue(c_table_loop(line, REF.intro, REF.loop), line)
        self.assertLessEqual(abs(r["loop_end"] - r["loop_start"] - P), 3)  # samples

    def test_one_pass_and_fade_is_in_fade(self):
        x = np.concatenate([LEAD_X, PRE_X, BODY, BODY[:3 * S]])
        b = LEAD + PRE + P
        u = np.clip((np.arange(len(x)) - (b - 3 * S)) / (6 * S), 0, 1)
        r = analyse(x * (1 - u) ** 3)
        self.assertEqual(r["class"], "fade", r)
        self.assertLess(abs(r["loop_end"] - b), S // 20)

    def test_defade_restores_the_level(self):
        x = np.concatenate([LEAD_X, PRE_X, BODY, BODY[:6 * S]])
        a, b = LEAD + PRE, LEAD + PRE + P
        u = np.clip((np.arange(len(x)) - (b - 4 * S)) / (len(x) - b + 4 * S), 0, 1)
        faded = (x * (1 - 0.7 * u)).astype(np.int16)  # to 0.3, no more than 12 dB
        st = np.stack([faded, faded], 1)
        y = m.defade(st, a, b, b - 4 * S, REF.lenv, 256)
        rms = lambda v: float(np.sqrt((v.astype(np.float64) ** 2).mean()))
        want = rms(x[b - S:b])
        self.assertLess(abs(20 * np.log10(rms(y[b - S:b, 0]) / want)), 3)
        self.assertLess(rms(faded[b - S:b]) / want, 0.85)

    def test_short_file_is_short(self):
        x = np.concatenate([LEAD_X, PRE_X, BODY[:4 * S]])
        self.assertEqual(analyse(x)["class"], "short")

    def test_one_pass_without_the_loop_end_is_short(self):
        x = np.concatenate([LEAD_X, PRE_X, BODY[:7 * S]])
        self.assertEqual(analyse(x)["class"], "short")

    def test_one_shot(self):
        one = m.Ref(0x328, XA[:P], 0, 0, P)
        r = analyse(np.concatenate([LEAD_X, XA[:P]]), one)
        self.assertEqual(r["class"], "oneshot")
        self.assertLess(abs(r["start"] - LEAD), S // 20)
        self.assertEqual(analyse(np.concatenate([LEAD_X, XA[:P // 2]]), one)["class"],
                         "short")

    def test_identify_and_two_similar_files(self):
        a = np.concatenate([melody(10, 12), melody(11, 12)])
        b = np.concatenate([melody(12, 12), melody(13, 12)])
        a2 = a.copy()  # one note of 24 differs: a similar track
        a2[5 * S:5 * S + S // 2] = melody(14, 0.9)[:S // 2]
        refs = {1: m.Ref(1, a, 0, 0, len(a)), 2: m.Ref(2, b, 0, 0, len(b)),
                3: m.Ref(3, a2, 0, 0, len(a2))}
        c, _ = m.chroma(np.concatenate([LEAD_X, b]))
        ranks = m.identify(c, refs)
        self.assertEqual(ranks[0][1], 2)
        self.assertTrue(m.decide(ranks)[0])
        c, _ = m.chroma(np.concatenate([LEAD_X, a]))
        ranks = m.identify(c, refs)
        self.assertEqual({r[1] for r in ranks[:2]}, {1, 3})
        self.assertFalse(m.decide(ranks)[0], ranks)  # human

    def test_quality(self):
        good = dict(lossless=False, rate=S, channels=2, kbps=320, bw=19000, clip=0.0)
        self.assertEqual(m.quality_gate(good), "")
        for bad in (dict(channels=1), dict(rate=48000), dict(clip=0.001),
                    dict(bw=12000, cliff=12000),  # lowpass at 12 kHz
                    dict(bw=6000, cliff=0),
                    dict(bw=16250, cliff=16250, rolloff=30)):  # no cliff, narrow: resampled
            self.assertNotEqual(m.quality_gate(dict(good, **bad)), "", bad)
        self.assertEqual(m.quality_gate(dict(good, bw=16250, cliff=16250)), "")
        flac = dict(good, lossless=True, kbps=900)
        narrow = dict(good, lossless=True, bw=16000)
        self.assertGreater(m.quality_key(flac), m.quality_key(good))
        self.assertGreater(m.quality_key(good), m.quality_key(dict(good, bw=16000)))
        self.assertGreater(m.quality_key(flac), m.quality_key(narrow))
        self.assertGreater(m.quality_key(good), m.quality_key(dict(good, clip=0.001)))

    def test_copy_writes_the_line_of_the_file_it_copies(self):
        import json
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            for name, data in (("11 A.mp3", b"stock"),):
                with open(os.path.join(d, name), "wb") as f:
                    f.write(data)
            ent = lambda sha, a, b: dict(id="309", title="", album="x", album_track=11,
                                         start=1, loop_start=a, loop_end=b, level=200,
                                         confidence=1, source_sha1=sha, note="",
                                         **{"class": "fits"})
            import hashlib
            sha = hashlib.sha1(b"stock").hexdigest()
            mp = os.path.join(d, "map.json")
            m.write_map(mp, [ent("edit", 5, 6), ent(sha, 7, 8)])
            out = os.path.join(d, "out")
            m.copy(d, out, mp)
            with open(os.path.join(out, "loops.txt")) as f:
                text = f.read()
            self.assertIn("309 1 7 8 200", text)
            self.assertNotIn("309 1 5 6", text)
            os.remove(os.path.join(out, "309.mp3"))
            m.write_map(mp, [ent("edit", 5, 6)])  # another file: the XA plays
            m.copy(d, out, mp)
            with open(os.path.join(out, "loops.txt")) as f:
                self.assertNotIn("309 1", f.read())
            self.assertFalse(os.path.exists(os.path.join(out, "309.mp3")))

    def test_quality_of_real_files(self):
        """noise to 20 kHz passes the gate; noise cut at 10 kHz or at 4 kHz (a
        file resampled from 8 kHz) does not, with a cliff or without"""
        import shutil
        import tempfile
        import wave
        if not shutil.which("ffmpeg") or not shutil.which("ffprobe"):
            self.skipTest("no ffmpeg")
        rng = np.random.default_rng(5)
        n = 8 * S
        spec = np.fft.rfft(rng.standard_normal(n))
        f = np.fft.rfftfreq(n, 1 / S)
        with tempfile.TemporaryDirectory() as d:
            # lp10c16: a gentle rolloff from 8 kHz (8 dB/kHz) to -40 dB, then a
            # cliff at 16 kHz, as in a lowpassed file that was encoded again
            roll = np.where(f < 8000, 1.0, 10 ** (-8 * np.clip(f - 8000, 0, 5000)
                                                  / 1000 / 20))
            roll = np.where(f < 16000, roll, 0)
            for name, top, ok in (("full", 20000, True), ("lp10", 10000, False),
                                  ("lp4", 4000, False), ("lp10c16", 16000, False)):
                x = np.fft.irfft(np.where(f < top, spec * (roll if name == "lp10c16"
                                                           else 1), 0), n)
                pcm = (x / np.abs(x).max() * 12000).astype("<i2")
                path = os.path.join(d, name + ".wav")
                with wave.open(path, "wb") as w:
                    w.setnchannels(2)
                    w.setsampwidth(2)
                    w.setframerate(S)
                    w.writeframes(np.stack([pcm, pcm], 1).tobytes())
                q = m.quality(path)
                if name == "lp10c16":  # the cliff alone would pass
                    self.assertGreaterEqual(q["cliff"], 15000, q)
                self.assertEqual(m.quality_gate(q) == "", ok, (name, q))


if __name__ == "__main__":
    unittest.main(verbosity=2)
