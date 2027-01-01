"""python grade.py [OPN TYK END]   out/M_new.mp4 -> game_hd/M_HD.mp4, the movie of the game port (no sound: the game plays the disc sound).
The brightness follows the original movie frame by frame: darker where it is darker, and its lightning flashes (the sky lights up,
the castle stays black). `python grade.py` does all three."""
import os, subprocess, sys
import cv2
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
MIX = .75          # how far to the darkness of the original (1 = as dark as the original)
# shots with lightning of our own, which the original has not: (first second, last second) of the dissolve to the next shot. A gamma for each
# frame would make the castle black in every flash, so such a shot gets one exposure that follows the dimming of the original.
OWN_FLASH = {"TYK": (4.5, 5.0)}
# (first, last second) of shots whose frames already hold their lightning, the measured flashes too: no flash of the original on top,
# and the gamma of a moment is the middle one of 3 s, which a short flash cannot move
BAKED = {"TYK": (5.0, 25.8)}


def small(f):
    return cv2.resize(f, (96, 72), interpolation=cv2.INTER_AREA).astype(np.float32) / 255


def lum(path, wide):
    c = cv2.VideoCapture(path); out = []
    while True:
        ok, f = c.read()
        if not ok:
            break
        if wide:                                        # the 4:3 frame of the game is the centre of our picture
            h, w = f.shape[:2]; x = (w - h * 4 // 3) // 2; f = f[:, x:w - x]
        out.append(float(small(f).mean()))
    return np.array(out), c.get(cv2.CAP_PROP_FPS)


def curves(orig, rate, n, fps=24):
    """per frame of ours: the usual brightness of the original (median of 3 s) and the strength 0..1 of a flash above it"""
    k = int(rate * 1.5)
    base = np.array([np.median(orig[max(i - k, 0):i + k + 1]) for i in range(len(orig))])
    jump = orig - base
    flash = np.clip((jump - .08) / .4, 0, 1)            # a jump of .08 is the picture itself, .48 is a full flash
    at = np.minimum((np.arange(n) * rate / fps).astype(int), len(orig) - 1)
    return base[at], flash[at]


def gamma_for(thumb, target):
    lo, hi = 1.0, 3.0                                   # never brighter, never a black picture
    for _ in range(12):
        mid = (lo + hi) / 2
        lo, hi = (mid, hi) if (thumb ** mid).mean() > target else (lo, mid)
    return lo


def lightning(p, f):
    """the sky lights up, what is dark stays dark"""
    sky = np.clip((p - .2) * 2.4, 0, 1)
    return 1 - (1 - p * (1 - .55 * f)) * (1 - sky * np.float32([.72, .68, .66]) * f)


def steady(g, flash, a, b):
    """the gammas and flashes of a shot with its lightning in the frames: a flash of ours stays bright, and no second one comes on top"""
    g, flash = g.copy(), flash.copy()
    g[a:b] = [np.median(g[max(i - 36, a):min(i + 37, b)]) for i in range(a, min(b, len(g)))]
    flash[a:b] = 0
    return g, flash


def grade(m, src=None, dst=None):
    src = src or os.path.join(HERE, "out", m + "_new.mp4"); dst = dst or os.path.join(HERE, "game_hd", m + "_HD.mp4")
    orig, rate = lum(os.path.join(HERE, "orig", m + ".mp4"), False); ours, _ = lum(src, True)
    base, flash = curves(orig, rate, len(ours))
    g = np.array([1.0] * len(ours))
    c = cv2.VideoCapture(src); i = 0
    thumbs = []
    while True:
        ok, f = c.read()
        if not ok:
            break
        h, w = f.shape[:2]; x = (w - h * 4 // 3) // 2; thumbs.append(small(f[:, x:w - x]))
    g = np.array([gamma_for(t, max(t.mean(), 1e-3) ** (1 - MIX) * min(t.mean(), b) ** MIX) for t, b in zip(thumbs, base)])
    own = np.zeros(len(ours)); k = own.copy()                                  # per frame: how much it is the shot with its own flashes, its exposure
    if m in OWN_FLASH:
        a, b = OWN_FLASH[m]; u = np.clip((np.arange(len(ours)) / 24 - a) / (b - a), 0, 1); own = 1 - u * u * (3 - 2 * u)
        full, end = int(a * 24), int(b * 24)
        k = min(1.0, base[0] / np.percentile([t.mean() for t in thumbs[:full]], 10)) * base / base[0]      # the 10th percentile is the picture without a flash
        g[:end] = g[end]                                                       # the gammas of that shot must not reach the next one through the smoothing
    if m in BAKED:
        g, flash = steady(g, flash, *(int(v * 24) for v in BAKED[m]))
    g = np.convolve(np.pad(g, 6, mode="edge"), np.ones(13) / 13, "valid")      # no flicker
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    c = cv2.VideoCapture(src); w, h = int(c.get(3)), int(c.get(4))
    p = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "bgr24", "-s", f"{w}x{h}", "-r", "24", "-i", "-",
                          "-c:v", "libx264", "-preset", "slow", "-crf", "18", "-maxrate", "20M", "-bufsize", "20M", "-pix_fmt", "yuv420p", "-movflags", "+faststart", dst], stdin=subprocess.PIPE)
    rng = np.random.default_rng(1)
    while True:
        ok, f = c.read()
        if not ok:
            break
        a = f.astype(np.float32) / 255; d = a ** g[i] * (1 - own[i]) + a * k[i] * own[i]
        if flash[i] > 0:
            d = d * (1 - flash[i]) + lightning(a, flash[i]) * flash[i]
        noise = rng.normal(0, .6, (h, w, 1)).astype(np.float32)                 # hides the steps of 8 bits in dark skies
        p.stdin.write(np.clip(d * 255 + noise + .5, 0, 255).astype(np.uint8).tobytes()); i += 1
    p.stdin.close(); assert p.wait() == 0
    after, _ = lum(dst, True)
    print(m, "frames", i, "brightness: original", round(orig.mean() * 255), "before", round(ours.mean() * 255), "after", round(after.mean() * 255), "flash frames", int((flash > .3).sum()))


if __name__ == "__main__":
    d, f = curves(np.r_[np.full(60, .2), [.7, .6], np.full(60, .2)], 15, 190)
    assert f.max() == 1 and f[:80].max() == 0 and abs(d[0] - .2) < 1e-6
    g, f = steady(np.r_[np.full(100, 1.5), np.full(5, 3.0), np.full(100, 1.5)], np.ones(205), 24, 180)
    assert g.max() == 1.5 and f[24:180].max() == 0 and f[:24].min() == 1
    for m in sys.argv[1:] or ["OPN", "TYK", "END"]:
        grade(m)
