"""python edit.py OPN frames/draft out.mp4 [--step 2] [--crf 15] [--film]   cuts the shots of a movie together (shots.EDIT) and adds the sound of the game.
Frames: DIR/SHOT/00123.png (frame number of the movie at 24 a second, 16-bit PNG, RGBA for the paper map). `python edit.py` = self-check."""
import argparse, os, subprocess, sys
import cv2
import numpy as np
import film, shots

HERE = os.path.dirname(os.path.abspath(__file__))


def weight(t, row):
    """how much of a layer is seen at second t"""
    def up(a, b):
        u = min(max((t - a) / max(b - a, 1e-6), 0), 1)
        return u * u * (3 - 2 * u)
    return (up(row[1], row[2]) if row[2] > 0 else 1) * (1 - up(row[3], row[4]))


def layers(movie, t):
    """[(shot, weight)] from the bottom to the top; what lies under a full opaque layer is left out"""
    out = []
    for row in shots.EDIT[movie]:
        w = weight(t, row) if t <= shots.SHOTS[row[0]]["t"][1] + .04 else 0      # after its end a shot is black
        if w >= 1 and row[0] != "map":
            out = []
        if w > 0:
            out.append((row[0], w))
    return out


def frame(path):
    a = cv2.imread(path, cv2.IMREAD_UNCHANGED) if os.path.exists(path) else None
    return a if a is None else a.astype(np.float32) / (65535 if a.dtype == np.uint16 else 255)


SMEAR = ("orbit", "towers")      # rendered sharp, because motion blur in Cycles takes twice the time; the picture moves up to 12 pixels a frame here
ACCEPTED = {"lakeT": os.path.join(HERE, "frames", "storm", "lakeT")}      # the storm shot the owner accepted on 2026-12-30: in the final build, not the old render


def smear(a, b, step=1):
    """motion blur of a film camera (shutter open for half a frame): the picture a is smeared along its movement to the next picture b"""
    g = [cv2.resize(cv2.cvtColor((np.clip(x[:, :, :3], 0, 1) * 255).astype(np.uint8), cv2.COLOR_BGR2GRAY), None, fx=.5, fy=.5, interpolation=cv2.INTER_AREA) for x in (a, b)]
    h, w = a.shape[:2]; f = cv2.resize(cv2.DISOpticalFlow_create(cv2.DISOPTICAL_FLOW_PRESET_MEDIUM).calc(g[0], g[1], None), (w, h)) * 2 / step
    f *= np.minimum(1, 30 / (np.linalg.norm(f, axis=2, keepdims=True) + 1e-6)); y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    return sum(cv2.remap(a, x + k * f[:, :, 0], y + k * f[:, :, 1], cv2.INTER_LINEAR, borderMode=cv2.BORDER_REPLICATE) for k in np.linspace(-.25, .25, 7).tolist()) / 7


def picture(movie, n, folder, step=1, size=(1, 1)):
    pic = np.zeros((*size, 3), np.float32)      # no layer = black
    for shot, w in layers(movie, n / shots.FPS):
        first = -(-round(shots.SHOTS[shot]["t"][0] * shots.FPS) // step) * step
        k = max(n - n % step, first)
        d = ACCEPTED.get(shot) if os.path.basename(os.path.normpath(folder)) == "final" else None
        at = lambda i: frame(os.path.join(d or os.path.join(folder, shot), f"{i:05d}.png")); a = at(k)
        if a is None:
            raise SystemExit(f"no frame {shot} {k}")
        if shot in SMEAR:
            b = at(k + step); b = at(k - step) if b is None else b
            a = a if b is None else smear(a, b, step)
        if a.shape[2] == 4:
            w = w * a[:, :, 3:]; a = a[:, :, :3]
        pic = pic * (1 - w) + a * w
    return pic


def bloom(pic, k=1.0):
    """light runs over from the bright parts, as in a lens"""
    h, w = pic.shape[:2]; s = np.maximum(cv2.resize(pic, (w // 4, h // 4), interpolation=cv2.INTER_AREA) - .32, 0)
    s = .5 * cv2.GaussianBlur(s, (0, 0), w * .003) + .5 * cv2.GaussianBlur(s, (0, 0), w * .016); return 1 - (1 - pic) * (1 - np.clip(cv2.resize(s, (w, h)) * k, 0, 1))


def main():
    ap = argparse.ArgumentParser(); ap.add_argument("movie"); ap.add_argument("folder"); ap.add_argument("out")
    ap.add_argument("--step", type=int, default=1); ap.add_argument("--crf", default="15"); ap.add_argument("--grain", type=float, default=1.1); ap.add_argument("--film", action="store_true", help="old black and white print, 24 pictures a second")
    a = ap.parse_args(); N = shots.LENGTH[a.movie]; rate = film.RATE if a.film else shots.FPS; rng = np.random.default_rng(1)
    h, w = next(x for x in (picture(a.movie, n, a.folder, a.step) for n in range(60, 90)) if x.shape[0] > 1).shape[:2]
    p = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "bgr24", "-s", f"{w}x{h}", "-r", str(rate), "-i", "-", "-i", os.path.join(HERE, "snd", a.movie + ".wav"),
                          "-af", "apad", "-t", f"{N / shots.FPS:.4f}", "-c:v", "libx264", "-crf", a.crf, "-preset", "slow", "-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", a.out], stdin=subprocess.PIPE)
    for k in range(N * rate // shots.FPS):
        pic = picture(a.movie, k * shots.FPS // rate, a.folder, a.step, (h, w)); assert pic.shape == (h, w, 3)
        pic = bloom(np.clip(pic, 0, 1), 1.0 if a.movie == "END" else .45)                  # most for the column of light
        if a.film:
            pic = film.look(pic, k)
        noise = rng.normal(0, a.grain, (h, w, 1)).astype(np.float32)      # fine grain, it also hides the steps of 8 bits in dark skies
        p.stdin.write(np.clip(pic * 255 + noise + .5, 0, 255).astype(np.uint8).tobytes())
    p.stdin.close(); sys.exit(p.wait())


if __name__ == "__main__":
    if len(sys.argv) > 1:
        main()
    for m in shots.EDIT:                     # every moment has a picture, and every layer lies inside its shot
        for n in range(shots.LENGTH[m]):
            t = n / shots.FPS; L = layers(m, t)
            assert L or n == 0 or t > 61.2 or (m == "TYK" and t > 34.5), (m, t)
            for s, w in L:
                lo, hi = shots.SHOTS[s]["t"]; assert lo - .04 <= t <= hi + .04, (m, t, s)
    assert [s for s, _ in layers("OPN", 12.0)] == ["lakeA", "map"] and layers("OPN", 35) == [("orbit", 1.0)]
    a = cv2.GaussianBlur(np.random.default_rng(3).random((360, 640, 3)).astype(np.float32), (0, 0), 3); a = (a - a.min()) / np.ptp(a); q = smear(a, np.roll(a, 8, 1))[60:300, 80:560]
    want = np.mean([np.roll(a, k, 1) for k in (-2, -1, 0, 1, 2)], 0)[60:300, 80:560]; assert np.abs(q - want).mean() < .25 * np.abs(a[60:300, 80:560] - want).mean()      # 8 pixels a frame = a smear 4 pixels long
    print("edit ok")
