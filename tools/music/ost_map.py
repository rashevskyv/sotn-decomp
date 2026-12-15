#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Music files for the native port from the official soundtrack (KICA-7760)
or from any set of replacement files.

    python3 -I ost_map.py match SRC_DIR XA_STR1 OUT_DIR [--defade]
    python3 -I ost_map.py copy OST_DIR OUT_DIR
    python3 -I ost_map.py verify OST_DIR XA_STR1
    python3 -I ost_map.py import SOURCE_DIR OUT_DIR

match: SRC_DIR holds audio files with any names. Each file is identified by
its chroma (12 pitch classes) against every track of XA_STR1 (the US disc
file data/SD/XA_STR1), the PS1 start and a loop that the game accepts
(src/pc/music.c TableLoop) are measured, and OUT_DIR gets <ID>.<ext> for
each track that fits, loops.txt, music_map.json and match_report.md. Tracks
that are too short, or whose loop end lies in the fade-out, are not copied:
the XA stays. --defade restores the level of the fade-out (FLAC, listen).

copy: OUT_DIR/<ID>.mp3 for each track of music_map.json (the table that
match wrote, tools/datamaker/music_map.json) and OUT_DIR/loops.txt.
OST_DIR holds the 34 files "NN Title.mp3"; only the track number counts.

verify: the same measure for the files named by track number (see copy);
prints one line per track. Nothing is written.

import: use files named by game id (30F, SD2C, etc.) with any extension.
FFprobe identifies audio streams. Select the best source per id and write
lossless 44100 Hz stereo FLAC files for the game. Requires FFmpeg/FFprobe.

Needs ffmpeg and numpy. No audio is in this repository. The owner rips or
buys the soundtrack.
"""
import glob
import hashlib
import json
from pathlib import Path
import tempfile
import os
import re
import shutil
import subprocess
import sys

RATE = 44100
HERE = os.path.dirname(os.path.abspath(__file__))
XA_CONFIG = os.path.join(HERE, "../../src/dra/gen/us/xa_music_config.h")
MAP_JSON = os.path.join(HERE, "../datamaker/music_map.json")
HALL_INC = os.path.join(HERE, "../datamaker/music_hall_tracks.inc")

HOP = RATE // 10         # chroma hop: 0.1 s
CWIN = 8192              # chroma window at 22050 Hz (0.37 s)
SIM_MIN = 0.9            # chroma similarity of a loop pass
ID_SIM = 0.8             # auto identification. 34 known pairs: true >= 0.87,
                         # best wrong <= 0.58, margin >= 0.41 (match_report.md)
HUMAN_SIM = 0.8          # a loop pass this similar is taken, with "listen"
MARGIN_MIN = 0.2         # best minus second best track
MIN_PASS = 50            # frames (5 s) a loop pass is compared over
SELF_B = 0.25            # mean score of the agreeing pieces, and of the 6 s window, to move b
ROLLOFF_MAX = 23.0       # dB, 8-9 kHz over 13-14 kHz; stock files 3-17, lowpassed 29+
SELF_OK = 0.7           # a file repeats itself this well from a loop start
TAIL_MIN = 0.6           # level of the last 3 s of a pass to the XA: no fade
FADE_SLACK = 0.6        # s: a loop end this far into the fade still fits
LOOP_SLACK = RATE        # src/pc/music.c LOOP_SLACK
AUDIO_EXT = (".mp3", ".flac", ".wav", ".ogg", ".m4a", ".opus", ".aac")


def load_map(path=MAP_JSON):
    with open(path) as f:
        return json.load(f)["tracks"]


def write_map(path, tracks):
    with open(path, "w") as f:
        f.write('{"version":1,"rate":%d,"tracks":[\n' % RATE)
        f.write(",\n".join(" " + json.dumps(t) for t in tracks))
        f.write("\n]}\n")


def loop_line(t):
    return "%s %d %d %d %d" % (t["id"], t["start"], t["loop_start"],
                               t["loop_end"], t["level"])


def ost_files(ost_dir):
    out = {}
    for p in glob.glob(os.path.join(ost_dir, "*")):
        m = re.match(r"(\d+)\s", os.path.basename(p))
        if m and p.lower().endswith((".mp3", ".flac")):
            out[int(m.group(1))] = p
    return out


def copy(ost_dir, out_dir, map_path=MAP_JSON):
    """each file is copied with the loop line of the entry that has its sha1
    (the console holds the stock album files; an edited file has another
    entry). A file of another sha1 is skipped: the XA plays."""
    files = ost_files(ost_dir)
    os.makedirs(out_dir, exist_ok=True)
    lines = ["# id start loop_start loop_end (44100 Hz frames) level (1/256),"
             " ost_map.py"]
    tracks = load_map(map_path)
    ok = ("fits", "oneshot")
    for tid in dict.fromkeys(t["id"] for t in tracks):
        ents = [t for t in tracks if t["id"] == tid]
        n = max(t["album_track"] for t in ents)
        src = files.get(n)
        if not src:
            print("%s: track %d missing, the game plays the XA" % (tid, n))
            continue
        hit = [t for t in ents if t["source_sha1"] == sha1(src)]
        if not hit:
            print("%s: %s is not a measured file (sha1), the game plays the XA"
                  % (tid, os.path.basename(src)))
            continue
        if hit[0]["class"] not in ok:
            print("%s: %s, the game plays the XA" % (tid, hit[0]["class"]))
            continue
        shutil.copyfile(src, os.path.join(out_dir, tid + os.path.splitext(src)[1].lower()))
        lines.append(loop_line(hit[0]))
        print("%s <- %s" % (tid, os.path.basename(src)))
    with open(os.path.join(out_dir, "loops.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")


def xa_config():
    rows = []
    for line in open(XA_CONFIG):
        m = re.match(r"\{(0x[0-9A-Fa-f]+),\s*(0x[0-9A-Fa-f]+),\s*(0x[0-9A-Fa-f]+),"
                     r"\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+)\}", line.strip())
        if m:
            a, fr, fi, ch, vol, _, mode = (int(x, 0) for x in m.groups())
            rows.append(dict(addr=a, frames=fr, file=fi, ch=ch, mode=mode))
    return rows


def pcm(args, ac=1):
    import numpy as np
    out = subprocess.run(["ffmpeg", "-v", "error", "-nostdin"] + args +
                         ["-f", "s16le", "-ac", str(ac), "-ar", str(RATE), "-"],
                         capture_output=True, check=True).stdout
    x = np.frombuffer(out, "<i2").astype(np.float32)
    return x if ac == 1 else x.reshape(-1, ac)


def ncc(w, s):
    """normalised cross-correlation of s over every lag of w"""
    import numpy as np
    n = 1 << int(np.ceil(np.log2(len(w) + len(s))))
    c = np.fft.irfft(np.fft.rfft(w, n) * np.conj(np.fft.rfft(s, n)), n)
    c = c[:len(w) - len(s) + 1]
    e = np.concatenate([[0.0], np.cumsum(w.astype(np.float64) ** 2)])
    e = e[len(s):] - e[:len(e) - len(s)]
    return c / (np.sqrt(np.maximum(e, 1e-9)) * np.sqrt((s.astype(np.float64)
                                                        ** 2).sum()) + 1e-9)


def find(w, s, lo, hi):
    """best lag of s in w[lo:hi + len(s)], and its score"""
    lo, hi = max(0, lo), min(len(w) - len(s), hi)
    if hi <= lo or len(s) < 1000:
        return None, 0.0
    c = ncc(w[lo:hi + len(s)], s)
    k = int(c.argmax())
    return lo + k, float(c[k])


# ---- chroma -----------------------------------------------------------

def chroma(x):
    """(C, rms): C is one unit 12-vector per 0.1 s (zero when silent), rms
    the level of each frame. Frame j starts at j * HOP at 44100 Hz."""
    import numpy as np
    d = x[:len(x) // 2 * 2].reshape(-1, 2).mean(1)  # 22050 Hz
    ch = HOP // 2
    if len(d) < CWIN:
        d = np.pad(d, (0, CWIN - len(d)))
    nfr = (len(d) - CWIN) // ch + 1
    win = np.hanning(CWIN).astype(np.float32)
    f = np.arange(CWIN // 2 + 1) * 22050.0 / CWIN
    ok = (f >= 100) & (f <= 2000)
    pc = np.round(12 * np.log2(f[ok] / 261.6256)).astype(int) % 12
    m = np.zeros((int(ok.sum()), 12), np.float32)
    m[np.arange(len(pc)), pc] = 1
    c = np.empty((nfr, 12), np.float32)
    rms = np.empty(nfr, np.float32)
    for i in range(0, nfr, 256):
        idx = np.arange(i, min(i + 256, nfr))
        fr = d[idx[:, None] * ch + np.arange(CWIN)]
        rms[idx] = np.sqrt((fr ** 2).mean(1))
        c[idx] = np.sqrt(np.abs(np.fft.rfft(fr * win, axis=1))[:, ok] @ m)
    c -= c.mean(1, keepdims=True)  # cosine becomes a correlation: unrelated
    c /= np.maximum(np.linalg.norm(c, axis=1), 1e-9)[:, None]  # music ~0.4
    c[rms < max(1.0, 0.02 * float(np.median(rms)))] = 0  # silence
    return c, rms


def ref_sims(c, r, lags=400):
    """similarity of the reference chroma r at each lag 0..lags of c"""
    import numpy as np
    n = len(r)
    if len(c) < n + 1 or not r.any():
        return np.zeros(1)
    lags = min(lags, len(c) - n)
    win = np.lib.stride_tricks.sliding_window_view(c, n, axis=0)[:lags + 1]
    return np.einsum("lcn,nc->l", win, r) / max(int(r.any(1).sum()), 1)


def pass_sim(lc, c, ia):
    """similarity of the PS1 loop pass lc (chroma) and the file c at frame
    ia, shifted by up to 4 s; (similarity, frames compared, shift in frames)"""
    best = (0.0, 0, 0)
    for d in range(-40, 41):
        j = ia + d
        n = min(len(lc), len(c) - j) - 12  # the last frames fade out
        if j < 0 or n < MIN_PASS:
            continue
        a, b = lc[:n], c[j:j + n]
        w = a.any(1) & b.any(1)
        if w.sum() >= MIN_PASS and (a * b).sum(1)[w].mean() > best[0]:
            best = (float((a * b).sum(1)[w].mean()), int(w.sum()), d)
    return best


# ---- reference tracks of the XA -------------------------------------------

class Ref:
    """one PS1 track from its decoded start (pcm_): intro and loop are the
    samples of the PS1 intro and of one loop pass (loop 0: plays once). Keeps
    the first 30 s, the chroma of the pass and its first 8 s and last 6 s."""
    def __init__(self, tid, pcm_, intro, loop, xa_len):
        self.id, self.intro, self.loop, self.xa_len = tid, intro, loop, xa_len
        self.pcm = pcm_[:30 * RATE]
        self.c, _ = chroma(pcm_[:min(20 * RATE, xa_len)])
        if loop:
            lp = pcm_[intro:intro + loop]
            self.lc, _ = chroma(lp)
            self.lstart, self.lend = lp[:8 * RATE], lp[-6 * RATE:]
            k = RATE // 4
            self.lenv = ((lp[:len(lp) // k * k].reshape(-1, k).astype(
                "float64") ** 2).mean(1)) ** 0.5


def track_ids(rows):
    return [0x300 + i for i in range(1, 0x41)
            if i < len(rows) and rows[i]["mode"] in (1, 2)]


def xa_refs(xa_path, rows, ids):
    refs, chans = {}, {}
    for tid in ids:
        r = rows[tid - 0x300]
        loop = r["mode"] == 1
        nxt = rows[tid - 0x300 + 1] if loop else None
        intro = (nxt["addr"] - r["addr"]) // 8 * 2352 if loop else 0
        xa_len = intro + nxt["frames"] * 735 if loop else r["frames"] * 735
        if r["ch"] not in chans:
            chans.clear()  # one channel in memory at a time (100 MB)
            chans[r["ch"]] = pcm(["-f", "psxstr", "-i", xa_path,
                                  "-map", "0:%d" % r["ch"]])
        x0 = r["addr"] // 8 * 2352  # 2016 frames at 37800 Hz per sector
        seg = chans[r["ch"]][x0:x0 + xa_len]
        refs[tid] = Ref(tid, seg, intro, nxt["frames"] * 735 if loop else 0,
                        xa_len)
    return refs


# ---- identify ---------------------------------------------------------

def identify(c, refs):
    """[(similarity, id, lag in frames)] best first"""
    out = []
    for tid, ref in refs.items():
        s = ref_sims(c, ref.c)
        k = int(s.argmax())
        out.append((float(s[k]), tid, k))
    return sorted(out, reverse=True)


def decide(ranks):
    """(auto?, margin) of the best track in ranks"""
    margin = ranks[0][0] - (ranks[1][0] if len(ranks) > 1 else 0.0)
    return ranks[0][0] >= ID_SIM and margin >= MARGIN_MIN, margin


# ---- loop -------------------------------------------------------------

def table_loop_ok(start, a, b, intro, loop):
    """src/pc/music.c TableLoop: the loops.txt line is taken as it is"""
    return bool(b and abs((b - a) - loop) <= LOOP_SLACK and
                (a > start or abs(intro - loop) <= LOOP_SLACK))


def fade_start(ost):
    """end of the last half second at 0.6 of the median level or more: the
    fade-out of the soundtrack edit starts there"""
    import numpy as np
    blk = RATE // 2
    r = np.sqrt((ost[:len(ost) // blk * blk].reshape(-1, blk) ** 2).mean(1))
    return int(np.where(r > 0.6 * np.median(r))[0][-1] + 1) * blk


def self_match(ost, a, P):
    """(b, score): where the music from a repeats within 0.3 s of a + P, from
    a 6 s window; (None, 0) when the file ends within 2 s of a + P. Scores
    choose a; the window fails when the second pass has another tempo."""
    S = RATE
    n = min(6 * S, len(ost) - a - P)
    if n < 2 * S:
        return None, 0.0
    return find(ost, ost[a:a + n], a + P - 3 * S // 10, a + P + 3 * S // 10)


def seam_lag(ost, a, P):
    """b at the seam: the file is compared in 1 s pieces every 0.5 s over the
    first 4 s of the pass. Each piece gives a lag within 0.3 s; the lag
    counts when at least 3 pieces agree within 2 ms (the most pieces, the
    earliest on a tie) and their mean score is SELF_B or more. Returns a + P
    + the median lag, or None. Follows a tempo drift where the 6 s window of
    self_match fails."""
    import numpy as np
    S = RATE
    pieces = []
    for off in range(0, 4 * S, S // 2):
        if a + P + off + S > len(ost):
            break
        x, sc = find(ost, ost[a + off:a + off + S], a + P + off - 3 * S // 10,
                     a + P + off + 3 * S // 10)
        if x is not None:
            pieces.append((x - (a + P + off), sc))
    best = []
    for lag, _ in pieces:
        mem = [q for q in pieces if abs(q[0] - lag) <= S // 500]
        if len(mem) > len(best):
            best = mem
    if len(best) < 3 or np.mean([q[1] for q in best]) < SELF_B:
        return None
    return a + P + int(np.median([q[0] for q in best]))


def refine_self(ost, a, b, P, start):
    """(a, b, score): b is where the file repeats itself from a, to the
    sample. a stays when the file repeats well from it (score SELF_OK or
    more). When it repeats poorly, a is tried up to 4 s away in 0.25 s steps;
    a better repeat (SELF_OK or more, 0.05 above a) wins, the nearest a among
    the best (0.005), then 20 ms steps. b is then seam_lag, else the 6 s
    match when its score is SELF_B or more, else the XA's. No score (None)
    when the file has no 2 s after the loop end: a and b stay."""
    S = RATE
    Pn = b - a  # the period of the XA pass in this file
    b2, s0 = self_match(ost, a, Pn)
    if b2 is None:
        return a, b, None
    best = (s0, a, b2)
    if s0 < SELF_OK:
        cand = []
        for da in range(-4 * S, 4 * S + 1, S // 4):
            if da and a + da > start:
                bb, sc = self_match(ost, a + da, Pn)
                if bb is not None:
                    cand.append((sc, a + da, bb))
        if cand and max(cand)[0] >= max(SELF_OK, s0 + 0.05):
            top = max(cand)[0]
            best = min((c for c in cand if c[0] >= top - 0.005),
                       key=lambda c: abs(c[1] - a))
            for da in range(-S // 4, S // 4 + 1, S // 50):
                if da and best[1] + da > start:
                    bb, sc = self_match(ost, best[1] + da, Pn)
                    if bb is not None and sc > best[0] + 0.005:
                        best = (sc, best[1] + da, bb)
    sc, a, b2 = best
    b3 = seam_lag(ost, a, Pn)
    if b3 is None:
        b3 = b2 if sc >= SELF_B else a + Pn  # the XA's b (moved with a)
    return a, b3, sc


def find_loop(ost, c, ref, start):
    """the loop (a, b) of a file for the PS1 loop of ref: the music at a is
    the start of the PS1 loop pass and b is its end, so the jump from b to a
    keeps the phrase. Candidates b = start + intro - k * loop, a = b - loop
    (k = 2, 1, 0; the earliest a first, so the longest pass is compared). The
    file from a (up to 4 s off) must be the PS1 pass (chroma similarity >=
    SIM_MIN over the whole pass) and b must lie in the file. When the edit
    is not on the PS1 timeline, the earliest pass found by a scan of the file
    is taken (note "scan"). A pass with similarity 0.8-0.9 whose first and
    last 10 s match is taken as "listen". a is refined by waveform within
    0.9 s, b within 0.3 s. Returns dict(a, b, sim, how) or a string."""
    import numpy as np
    S, best, P = RATE, 0.0, ref.loop
    why = "no candidate: file ends before the loop end"
    cands = []
    for k in (2, 1, 0):
        a0 = start + ref.intro - (k + 1) * P
        if a0 >= start - 4 * S:
            sim, _, d = pass_sim(ref.lc, c, a0 // HOP)
            cands.append((a0 + d * HOP, sim, "k=%d" % k))
    j0 = start // HOP
    sc = ref_sims(c[j0:], ref.lc, lags=len(c))
    if len(sc) > 1:
        hit = np.where(sc >= SIM_MIN)[0]
        i = int(hit[0]) if len(hit) else int(sc.argmax())
        i += int(sc[i:i + 40].argmax())
        cands.append(((j0 + i) * HOP, float(sc[i]),
                      "scan: PS1 pass at %.1f s" % (
                          (start + ref.intro - P) / S)))
    for a0, sim, how in cands:
        best, b0 = max(best, sim), a0 + P
        if a0 < start:
            continue
        if b0 > len(ost) + S // 10:
            why = "loop end %.1f s is past the file end %.1f s (chroma %.2f)" % (
                b0 / S, len(ost) / S, sim)
            continue
        why = "no pass like the PS1 loop (best chroma similarity %.2f)" % best
        if sim < SIM_MIN:
            j = a0 // HOP
            n = min(len(ref.lc), len(c) - j)
            ends = [(ref.lc[i:i + 100] * c[j + i:j + i + 100]).sum(1).mean()
                    for i in (0, n - 100)] if n >= 200 else [0]
            if sim < HUMAN_SIM or min(ends) < SIM_MIN - 0.05:
                continue
            how += ", chroma %.2f, listen" % sim
        a, b = a0, min(b0, len(ost))
        x, sc = find(ost, ref.lstart, a0 - 9 * S // 10, a0 + 9 * S // 10)
        if x is not None and sc > 0.3:
            a = x
        e = len(ref.lend)
        x, sc = find(ost, ref.lend, b - e - 3 * S // 10, b - e + 3 * S // 10)
        if x is not None and sc > 0.3:
            b = x + e
        a, b, own = refine_self(ost, a, b, P, start)
        if not table_loop_ok(start, a, b, ref.intro, P):
            a, b, own = a0, a0 + P, None
        if b <= len(ost) and table_loop_ok(start, a, b, ref.intro, P):
            return dict(a=a, b=b, sim=sim, how=how, own=own)
        why = "loop %.1f-%.1f s is not accepted" % (a / S, b / S)
    return why


def analyse(ost, c, ref, lag):
    """start, level, loop and class ("fits", "fade", "short", "oneshot") of
    one file for one PS1 track; lag is the coarse start in chroma frames"""
    import numpy as np
    S = RATE
    st, sc = find(ost, ref.pcm[:8 * S], lag * HOP - S, lag * HOP + S)
    if st is None:
        st = lag * HOP
    fade = fade_start(ost)
    n = min(30 * S, len(ost) - st, len(ref.pcm), max(fade - st, S))
    a = ref.pcm[:n].astype(np.float64)
    b = ost[st:st + n].astype(np.float64)
    gain = np.sqrt((a ** 2).mean() / max((b ** 2).mean(), 1e-9))
    res = dict(start=st, level=max(1, min(1024, round(gain * 256))),
               loop_start=0, loop_end=0, wave=sc, sim=0.0, note="")
    if not ref.loop:
        ok = len(ost) - st >= 0.9 * ref.xa_len
        res["class"] = "oneshot" if ok else "short"
        res["note"] = "" if ok else "file shorter than the XA track"
        return res
    lp = find_loop(ost, c, ref, st)
    if isinstance(lp, str):
        res.update({"class": "short", "note": lp})
        return res
    res.update(loop_start=lp["a"], loop_end=lp["b"], sim=lp["sim"])
    note = [] if lp["how"].startswith("k=") else [lp["how"]]
    if lp["b"] <= fade:
        res["class"] = "fits"
    elif lp["b"] <= fade + FADE_SLACK * S:
        res["class"] = "fits"
        note.append("loop end %.1f s in the fade, listen" % ((lp["b"] - fade) / S))
    else:
        # past the fade start by the level of the file. A quiet phrase end
        # is quiet in the XA too: the fade is real only below TAIL_MIN of it
        blk = S // 4
        js = range(max(0, min(len(ref.lenv), (lp["b"] - lp["a"]) // blk) - 12),
                   min(len(ref.lenv), (lp["b"] - lp["a"]) // blk))
        o = sum(np.mean(ost[lp["a"] + j * blk:lp["a"] + (j + 1) * blk].astype(
            np.float64) ** 2) for j in js) * (res["level"] / 256) ** 2
        tail = float(np.sqrt(o / max(sum(ref.lenv[j] ** 2 for j in js), 1e-9)))
        text = "loop end %.1f s past the fade start, last 3 s at %.2f of the XA" % (
            (lp["b"] - fade) / S, tail)
        res["class"] = "fits" if tail >= TAIL_MIN else "fade"
        note.append(text + (", listen" if tail >= TAIL_MIN else ""))
    res["note"] = "; ".join(note)
    res["fade"] = fade
    return res


def defade(x, a, b, fade, env, level):
    """x (stereo int16 frames): from 1 s before the fade to the end, each
    quarter second gets the gain that makes its level the level of the same
    music in the PS1 loop pass (env: its rms per quarter second, level: the
    file's gain to the XA in 1/256); at most 12 dB. Returns int16. The file
    has only one pass before b, so the XA is the unfaded copy."""
    import numpy as np
    blk = RATE // 4
    t0 = max(fade - RATE, a)
    t = np.arange(t0, len(x) - blk, blk)
    xf = x.astype(np.float64)
    g = np.array([min(4.0, max(1.0, env[min((i - a) // blk, len(env) - 1)]
                               * 256 / level /
                               np.sqrt((xf[i:i + blk] ** 2).mean() + 1e-9)))
                  for i in t])
    g = np.convolve(np.pad(g, 2, mode="edge"), np.ones(5) / 5, "valid")
    g = np.interp(np.arange(len(x)), t + blk // 2, g)
    g[:t0] = 1.0
    return np.clip(xf * g[:, None], -32768, 32767).astype(np.int16)


# ---- source quality ---------------------------------------------------

LOSSLESS = {"alac", "ape", "flac", "mlp", "shorten", "tak", "truehd",
            "tta", "wavpack"}
LOSSY_TIE = {"mp3": 1, "aac": 2, "vorbis": 3, "opus": 4}


def quality(path):
    """dict(lossless, rate, channels, kbps, bw, clip): bw is the highest
    frequency within 60 dB of the spectrum peak, clip the part of the
    samples at full scale"""
    import numpy as np
    pr = subprocess.run(
        ["ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries",
         "stream=codec_name,channels,sample_rate,bit_rate,duration:"
         "format=duration,size", "-of", "json", str(path)],
        capture_output=True, text=True, check=True)
    info = json.loads(pr.stdout)
    s, fm = info["streams"][0], info.get("format", {})
    codec = s["codec_name"]
    dur = float(s.get("duration", fm.get("duration", 0)) or 0)
    kbps = int(s["bit_rate"]) // 1000 if s.get("bit_rate", "N/A") != "N/A" else (
        round(int(fm.get("size", 0)) * 8 / dur / 1000) if dur else 0)
    rate = int(s["sample_rate"])
    raw = subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-i", str(path),
                          "-map", "0:a:0", "-f", "f32le", "-ac", "2", "-"],
                         capture_output=True, check=True).stdout
    x = np.frombuffer(raw, "<f4").reshape(-1, 2)
    clip = float((np.abs(x) >= 0.9995).mean())
    m = x.mean(1)
    n = 8192
    starts = np.linspace(0, max(len(m) - n, 0), 200).astype(int)
    fr = m[starts[:, None] + np.arange(n)] * np.hanning(n)
    psd = (np.abs(np.fft.rfft(fr, axis=1)) ** 2).mean(0)
    psd = np.convolve(psd, np.ones(16) / 16, "same")
    db = 10 * np.log10(psd + 1e-20)
    bw = float(np.where(db >= db.max() - 60)[0][-1]) * rate / n
    # an encoder lowpass: the spectrum falls 25 dB within 1 kHz above 8 kHz
    k = max(1, round(250 * n / rate))  # bins in 250 Hz
    nb = len(psd) // k
    band = 10 * np.log10(psd[:nb * k].reshape(nb, k).mean(1) + 1e-20)
    cliff = 0.0
    for i in range(8000 // 250, nb - 4):
        if band[i] - band[i + 4] >= 25:
            j = i + int(np.argmax(band[i:i + 4] - band[i + 1:i + 5]))
            cliff = (j + 1) * 250.0
            break
    # a band-limited source re-encoded keeps a late cliff: the music itself
    # falls away between 8-9 kHz and 13-14 kHz (stock files: 3 to 17 dB)
    lvl = lambda lo, hi: 10 * np.log10(
        psd[int(lo * n / rate):int(hi * n / rate)].mean() + 1e-20)
    rolloff = float(lvl(8000, 9000) - lvl(13000, 14000))
    pcm_ = codec.startswith("pcm_") and codec not in {"pcm_alaw", "pcm_mulaw"}
    return dict(lossless=codec in LOSSLESS or pcm_, rate=rate,
                channels=int(s["channels"]), kbps=kbps, bw=cliff or bw,
                cliff=cliff, rolloff=rolloff, clip=clip)


def quality_key(q):
    return (q["lossless"], round(q["bw"] / 1000), -q["clip"], q["kbps"])


def quality_gate(q):
    """why the file may not replace the XA, or ''"""
    if q["channels"] != 2:
        return "not stereo"
    if q["rate"] != RATE:
        return "%d Hz" % q["rate"]
    if q["bw"] < 15000:  # bw: the lowpass cliff, else the -60 dB point
        return "bandwidth %.1f kHz" % (q["bw"] / 1000)
    if q.get("rolloff", 0) > ROLLOFF_MAX:
        return "rolloff %.0f dB below 14 kHz" % q["rolloff"]
    if q["clip"] >= 1e-4:
        return "clipping %.3f%%" % (q["clip"] * 100)
    return ""


# ---- match ------------------------------------------------------------

def sha1(path):
    h = hashlib.sha1()
    with open(path, "rb") as f:
        for blk in iter(lambda: f.read(1 << 20), b""):
            h.update(blk)
    return h.hexdigest()


def hall_titles():
    """US XA id -> English title, from the Saturn Music Hall table"""
    out = {}
    with open(HALL_INC, encoding="utf-8") as f:
        for line in f:
            m = re.match(r'MUSIC_HALL_TRACK\(\d+, "\w+", u8"[^"]*", "([^"]*)", '
                         r'[\d.]+, 0x([0-9A-Fa-f]+)\)', line)
            if m:
                out[int(m.group(2), 16)] = m.group(1)
    return out


def title_of(path):
    m = re.match(r"\d+\s+(.*)\.\w+$", os.path.basename(path))
    return m.group(1) if m else ""


def match(src_dir, xa_path, out_dir, defade_on=False):
    rows = xa_config()
    ids = track_ids(rows)
    refs = xa_refs(xa_path, rows, ids)
    paths = sorted(p for p in glob.glob(os.path.join(src_dir, "*"))
                   if p.lower().endswith(AUDIO_EXT))
    data, ranks, human, cand = {}, {}, [], {}
    calib = []  # (file, true id, rank of true id, sim, margin)
    for p in paths:
        x = pcm(["-i", p])
        c, _ = chroma(x)
        data[p] = (x, c)
        ranks[p] = identify(c, refs)
        auto, margin = decide(ranks[p])
        top = ranks[p][0]
        m = re.match(r"([0-9A-Fa-f]{3})\.\w+$", os.path.basename(p))
        if m and int(m.group(1), 16) in refs:
            true = int(m.group(1), 16)
            pos = [r[1] for r in ranks[p]].index(true)
            calib.append((os.path.basename(p), true, pos,
                          [r[0] for r in ranks[p] if r[1] == true][0], margin,
                          max([r[0] for r in ranks[p] if r[1] != true]), auto))
        if auto:
            cand.setdefault(top[1], []).append((p, top[2], top[0], margin))
        else:
            human.append((p, ranks[p][:3], margin))
        print("%s: %s %.2f margin %.2f %s" % (os.path.basename(p),
              "%03X" % top[1], top[0], margin, "auto" if auto else "human"),
              file=sys.stderr, flush=True)
    os.makedirs(out_dir, exist_ok=True)
    tracks, notes, kept, copied = [], [], [], []
    hall = hall_titles()
    usable = ("fits", "oneshot") + (("fade",) if defade_on else ())
    for tid in ids:
        res = []
        for p, lag, sim, margin in cand.get(tid, []):
            q = quality(p)
            r = analyse(*data[p], refs[tid], lag)
            r.update(path=p, q=q, sim_id=sim)
            res.append(r)
        res.sort(key=lambda r: (r["class"] in usable, quality_key(r["q"])),
                 reverse=True)
        if not res:
            tracks.append(dict(id="%03X" % tid, title=hall.get(tid, ""),
                               album="KICA-7760", album_track=0, start=0,
                               loop_start=0, loop_end=0, level=256,
                               confidence=0.0, source_sha1="", note="",
                               **{"class": "missing"}))
        for n, r in enumerate(res):  # one entry per file: copy picks by sha1
            m = re.match(r"(\d+)\s", os.path.basename(r["path"]))
            t = dict(id="%03X" % tid, title=hall.get(tid) or title_of(r["path"]),
                     album="KICA-7760", album_track=int(m.group(1)) if m else 0,
                     start=r["start"], loop_start=r["loop_start"],
                     loop_end=r["loop_end"], level=r["level"],
                     confidence=round(r["sim_id"], 3),
                     source_sha1=sha1(r["path"]), note=r["note"],
                     **{"class": r["class"]})
            if n:
                t["note"] = ("same track as the first entry, not copied; "
                             + t["note"]).strip("; ")
            tracks.append(t)
            gate = quality_gate(r["q"])
            if n or r["class"] not in usable:
                continue
            if gate:
                kept.append((t["id"], "XA kept: " + gate))
                t["note"] = ("XA kept: " + gate + "; " + t["note"]).strip("; ")
                t["class"] = "kept"
                continue
            ext = os.path.splitext(r["path"])[1].lower()
            dst = os.path.join(out_dir, t["id"] + ext)
            if r["class"] == "fade":
                y = defade(pcm(["-i", r["path"]], 2), r["loop_start"],
                           r["loop_end"], r["fade"], refs[tid].lenv, r["level"])
                dst = os.path.join(out_dir, t["id"] + ".flac")
                subprocess.run(["ffmpeg", "-v", "error", "-nostdin", "-y",
                                "-f", "s16le", "-ar", str(RATE), "-ac", "2",
                                "-i", "-", "-c:a", "flac", dst],
                               input=y.tobytes(), check=True)
                t["note"] = ("defaded, listen; " + t["note"]).strip("; ")
            else:
                shutil.copyfile(r["path"], dst)
            copied.append(t)
    write_map(os.path.join(out_dir, "music_map.json"), tracks)
    with open(os.path.join(out_dir, "loops.txt"), "w") as f:
        f.write("# id start loop_start loop_end (44100 Hz frames) level (1/256),"
                " ost_map.py match\n")
        for t in copied:
            f.write(loop_line(t) + "\n")
    report(os.path.join(out_dir, "match_report.md"), tracks, copied, human,
           calib, ranks, cand)
    return tracks


def report(path, tracks, copied, human, calib, ranks, cand):
    S = float(RATE)
    out = ["# match report", "",
           "Identification: chroma similarity >= %.2f, margin >= %.2f. Loop "
           "pass: similarity >= %.2f over the pass (at least %d s)." %
           (ID_SIM, MARGIN_MIN, SIM_MIN, MIN_PASS // 10), "",
           "## Auto (copied)", "",
           "| ID | file | sim | start s | loop s | level | class | note |",
           "|---|---|---|---|---|---|---|---|"]
    for t in copied:
        loop = "%.2f-%.2f" % (t["loop_start"] / S, t["loop_end"] / S) \
            if t["loop_end"] else "once"
        out.append("| %s | %s | %.2f | %.2f | %s | %d | %s | %s |"
                   % (t["id"], t["source_sha1"][:8], t["confidence"],
                      t["start"] / S, loop, t["level"], t["class"], t["note"]))
    out += ["", "## Human check", ""]
    for t in copied:
        if "listen" in t["note"]:
            out.append("- %s: %s" % (t["id"], t["note"]))
    for p, top, margin in human:
        out.append("- %s: best %s; margin %.2f" % (
            os.path.basename(p),
            ", ".join("%03X %.2f" % (i, s) for s, i, _ in top), margin))
    out += ["", "## XA stays", ""]
    for t in tracks:
        if t not in copied and t["id"] not in [c["id"] for c in copied]:
            out.append("- %s: %s %s%s" % (
                t["id"], t["class"], t["note"], " (loop %.2f-%.2f s)" % (
                    t["loop_start"] / S, t["loop_end"] / S) if t["loop_end"] else ""))
    if calib:
        ok = [c for c in calib if c[2] == 0]
        out += ["", "## Calibration (files named by ID)", "",
                "%d files, %d identified as their ID, %d auto." %
                (len(calib), len(ok), sum(1 for c in calib if c[6] and c[2] == 0)),
                "True-pair similarity: min %.3f, median %.3f." %
                (min(c[3] for c in calib),
                 sorted(c[3] for c in calib)[len(calib) // 2]),
                "Best wrong track: max %.3f, median %.3f. Margin: min %.3f." %
                (max(c[5] for c in calib),
                 sorted(c[5] for c in calib)[len(calib) // 2],
                 min(c[4] for c in calib))]
        for c in calib:
            if c[2] != 0 or not c[6]:
                out.append("- %s: rank %d, sim %.3f, margin %.3f" %
                           (c[0], c[2] + 1, c[3], c[4]))
    with open(path, "w") as f:
        f.write("\n".join(out) + "\n")


def verify(ost_dir, xa_path):
    tracks = load_map()
    files = ost_files(ost_dir)
    rows = xa_config()
    refs = xa_refs(xa_path, rows, [int(t["id"], 16) for t in tracks])
    print("| ID | OST | OST s | start s | loop s | level | class | note |")
    print("|---|---|---|---|---|---|---|---|")
    for t in tracks:
        tid = int(t["id"], 16)
        if t["album_track"] not in files:
            print("| %s | missing |" % t["id"])
            continue
        x = pcm(["-i", files[t["album_track"]]])
        c, _ = chroma(x)
        s, _, lag = [r for r in identify(c, {tid: refs[tid]})][0]
        r = analyse(x, c, refs[tid], lag)
        print("| %s | %d | %.1f | %.3f | %s | %d | %s | %s |"
              % (t["id"], t["album_track"], len(x) / RATE, r["start"] / RATE,
                 "%.2f-%.2f" % (r["loop_start"] / RATE, r["loop_end"] / RATE)
                 if r["loop_end"] else "-", r["level"], r["class"], r["note"]),
              flush=True)


def import_quality(path):
    probe = subprocess.run(
        ["ffprobe", "-v", "error", "-select_streams", "a:0",
         "-show_entries", "stream=codec_name,bit_rate,duration:format=duration,size",
         "-of", "json", str(path)], capture_output=True, text=True)
    if probe.returncode:
        return None
    info = json.loads(probe.stdout)
    streams = info.get("streams", [])
    if not streams:
        return None
    stream = streams[0]
    codec = stream["codec_name"]
    file_info = info.get("format", {})
    bitrate = stream.get("bit_rate")
    duration = stream.get("duration", file_info.get("duration", "N/A"))
    if bitrate not in (None, "N/A"):
        rate = round(int(bitrate) / 1000)
    elif duration != "N/A" and float(duration) > 0:
        rate = round(int(file_info.get("size", path.stat().st_size)) * 8 /
                     float(duration) / 1000)
    else:
        rate = 0
    uncompressed = codec.startswith("pcm_") and codec not in {"pcm_alaw", "pcm_mulaw"}
    lossless = codec in LOSSLESS or uncompressed
    return lossless, codec == "flac", rate, LOSSY_TIE.get(codec, 0)


def import_audio(source_dir, output_dir):
    source, output = Path(source_dir).resolve(), Path(output_dir).resolve()
    if source == output:
        raise SystemExit("Use a separate output directory for the music import.")
    stems = {t["id"] for t in load_map()}
    stems.update(f"SD{number:02X}" for number in range(0x23, 0x2E))
    best = {}
    for path in sorted(source.iterdir()):
        stem = path.stem.upper()
        if stem not in stems or not path.is_file():
            continue
        quality = import_quality(path)
        if quality is not None and (stem not in best or quality > best[stem][0]):
            best[stem] = quality, path
    if not best:
        raise SystemExit("No audio found with a known PS1 or Saturn track id.")
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as scratch:
        for stem, (_, path) in sorted(best.items()):
            target = Path(scratch) / f"{stem}.flac"
            subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-i", str(path),
                            "-map", "0:a:0", "-ar", str(RATE), "-ac", "2",
                            "-c:a", "flac", "-sample_fmt", "s16", str(target)],
                           check=True)
            target.replace(output / target.name)
            print(f"{path.name} -> {target.name}")


if __name__ == "__main__":
    a = [x for x in sys.argv[1:] if x != "--defade"]
    if len(a) == 4 and a[0] == "match":
        match(a[1], a[2], a[3], "--defade" in sys.argv)
    elif len(a) == 3 and a[0] == "copy":
        copy(a[1], a[2])
    elif len(a) == 3 and a[0] == "import":
        import_audio(a[1], a[2])
    elif len(a) == 3 and a[0] == "verify":
        verify(a[1], a[2])
    else:
        print(__doc__)
        sys.exit(1)
