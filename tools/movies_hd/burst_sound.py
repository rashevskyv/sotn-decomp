"""python burst_sound.py   the sound of the Konami movie -> snd/LOGO_long.wav
The sound of the disc stays as it is. It stops at 6.3 s, but the earth still falls. So a quiet tail goes under it: stones that knock when they land in the simulation, falling earth, a far echo of the last hit."""
import os, wave
import numpy as np
from burst_set import END, FPS, HERE

SR = 44100; SRC = os.path.join(HERE, "cache", "burst"); rng = np.random.default_rng(3)


def band(x, lo, hi):
    """soft band filter along the last axis"""
    f = np.fft.rfftfreq(x.shape[-1], 1 / SR); g = 1 / np.sqrt(1 + (f / hi) ** 6) * (1 / np.sqrt(1 + (lo / np.maximum(f, 1e-3)) ** 4) if lo else 1); return np.fft.irfft(np.fft.rfft(x) * g, x.shape[-1])


def echo(x, long, dark):
    """an open plain: thick quiet echo, darker than the sound"""
    n = int(long * 2.2 * SR); ir = band(rng.normal(size=(2, n)) * np.exp(-np.arange(n) / SR / (long / 3)), 25, dark); m = x.shape[1] + n; y = np.fft.irfft(np.fft.rfft(x, m) * np.fft.rfft(ir, m), m)[:, :x.shape[1]]; return y / np.sqrt((ir ** 2).sum(1, keepdims=True))


def landings(c):
    """(stone, frame, speed) for every stone that falls and is stopped"""
    v = np.diff(c[..., 2], axis=0) * FPS; hit = (v[:-1] < -6) & (v[1:] > .45 * v[:-1]) & (c[1:-1, :, 2] < 12) & (c[1:-1, :, 2] > -30); n, i = np.nonzero(hit); return i, n + 1, -v[n, i]


def main():
    w = wave.open(os.path.join(HERE, "snd", "LOGO.wav")); disc = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, 2).T.astype(np.float64); assert w.getframerate() == SR; N = max(disc.shape[1], int(END * SR)); disc = np.pad(disc, ((0, 0), (0, N - disc.shape[1]))); t = np.arange(N) / SR
    r = np.load(os.path.join(SRC, "rest.npz")); count = int(END * FPS) + 1; c, dust = [], []
    for n in range(count):
        with np.load(os.path.join(SRC, f"f{n:04d}.npz")) as f: c.append(f["c"]); v = f["v"][::16, 2].astype(np.float32); dust.append(np.clip(-v - 4, 0, 60).mean())
    i, n, speed = landings(np.stack(c)); size = np.cbrt(r["size"][i]); x = c[60][i, 0]; knock = np.zeros((2, N + SR)); print(f"{len(i)} landings, stones {np.quantile(size, [.1, .5, .9]).round(1)} m, first {n.min() / FPS:.2f} s")
    kinds = np.linspace(size.min(), size.max(), 9); shots = [[band(rng.normal(size=SR // 2) * np.exp(-np.arange(SR // 2) / SR / (.018 + .010 * k)) * np.minimum(np.arange(SR // 2) / 60, 1), 40, float(np.clip(1500 / k, 130, 900))) for _ in range(6)] for k in kinds]
    for j in range(len(i)): s = shots[int(abs(kinds - size[j]).argmin())][rng.integers(6)]; a = int((n[j] + rng.random()) / FPS * SR); p = np.clip(.5 + x[j] / 260, .1, .9); k = size[j] ** 2 * speed[j]; knock[0, a:a + len(s)] += s * k * np.sqrt(1 - p); knock[1, a:a + len(s)] += s * k * np.sqrt(p)
    unit = lambda q, a, b: q / np.sqrt((q[:, int(a * SR):int(b * SR)] ** 2).mean()); knock = knock[:, :N]; fall = np.interp(t, np.arange(count) / FPS, dust)
    sand = band(rng.normal(size=(2, N)), 500, 3800) * fall; low = band(rng.normal(size=(2, N)), 28, 95) * fall; far = echo(disc * (t < 6.2) * (t > 4.6), 3.2, 420)
    tail = 620 * unit(knock + .5 * echo(knock, 1.2, 900) * np.sqrt((knock ** 2).mean()) / np.sqrt((echo(knock, 1.2, 900) ** 2).mean()), 6.3, 7.3) + 230 * unit(sand, 6.3, 7.3) + 620 * unit(low, 6.3, 7.3) + 900 * unit(far, 6.3, 6.8)
    tail *= np.interp(t, [5.2, 6.1, 7.0, 8.0, 9.0, END - .05], [0, 1, .75, .45, .15, 0]); y = disc + tail; assert np.abs(y).max() < 32767, "too loud"; assert np.array_equal(y[:, :int(5.2 * SR)], disc[:, :int(5.2 * SR)])
    o = wave.open(os.path.join(HERE, "snd", "LOGO_long.wav"), "wb"); o.setparams((2, 2, SR, 0, "NONE", "")); o.writeframes(np.round(y).T.astype(np.int16).tobytes()); o.close()
    for a in np.arange(5, END, .25): s = slice(int(a * SR), int((a + .25) * SR)); q = lambda z: int(np.sqrt((z[:, s] ** 2).mean())); print(f"{a:.2f} disc {q(disc):5d} tail {q(tail):5d} {'*' * (q(y) // 120)}")


if __name__ == "__main__": main()
