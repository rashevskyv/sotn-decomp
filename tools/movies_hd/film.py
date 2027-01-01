"""The old film: a worn silver print of about 1930, 24 pictures a second. look(pic, k): pic = float BGR 0..1, k = number of the film picture; the same k gives the same dirt.
`python film.py IN.png OUT.jpg [k]` shows it on one picture, `python film.py` = check."""
import sys
import cv2
import numpy as np

RATE = 24


def slow(k, length, seed):
    """smooth random -1..1 which changes in about `length` pictures"""
    i, f = divmod(k / length, 1); f = f * f * (3 - 2 * f); r = lambda j: np.random.default_rng((seed, int(j))).uniform(-1, 1)
    return r(i) * (1 - f) + r(i + 1) * f


def look(pic, k):
    h, w = pic.shape[:2]; s = h / 1080; rng = np.random.default_rng((77, k)); blur = lambda a, r: cv2.GaussianBlur(a, (0, 0), max(r * s, .3))
    g = pic @ np.float32((.42, .44, .14))                                                # the film of that time hardly saw red
    g = blur(1.12 * g, 1.25)
    small = cv2.resize(np.maximum(g - .42, 0), (w // 8, h // 8), interpolation=cv2.INTER_AREA); g = g + cv2.resize(cv2.GaussianBlur(small, (0, 0), 3.2 * s + .3) * .5 + cv2.GaussianBlur(small, (0, 0), 14 * s + .3) * .6, (w, h))      # light runs over in the silver
    g = np.where(g > .4, .4 + .52 * np.tanh((g - .4) / .8), np.maximum(g, 0)).astype(np.float32) ** .92; g = g + .55 * g * (1 - g) * (2 * g - .75)                # deep blacks, chalky whites
    y, x = np.mgrid[-1:1:h * 1j, -1:1:w * 1j].astype(np.float32); edge = x * x * .55 + y * y * .45
    beat = 1 + .035 * rng.normal() + .05 * slow(k, 5, 1) + .04 * slow(k, 40, 2); g = g * (1 - .42 * edge ** 1.3) * beat + .018
    grain = rng.normal(0, 1, (h // 2 + 1, w // 2 + 1)).astype(np.float32); grain = cv2.resize(cv2.GaussianBlur(grain, (0, 0), .7), (w, h), interpolation=cv2.INTER_CUBIC); g = g + grain * (.034 + .046 * np.sqrt(np.clip(g, 0, 1)) * (1 - .6 * np.clip(g, 0, 1)))
    dirt = np.zeros((h, w), np.float32); shift = 8                                        # plus = white (dust on the negative), minus = black (dirt on the print)
    P = lambda p: tuple(int(v * (1 << shift)) for v in p)
    for j in range(5):                                                                    # long scratches: they stay for a second or two and wander
        for a in (k // 41, k // 41 - 1):
            r = np.random.default_rng((9, j, a + 1)); born, life = a * 41 + r.integers(0, 41), r.integers(6, 46)
            if r.random() < .45 and born <= k < born + life:
                x0 = r.uniform(.03, .97) * w + slow(k, 9, 100 + j) * 5 * s; cv2.line(dirt, P((x0, 0)), P((x0 + r.uniform(-6, 6) * s, h)), float(r.choice((-.22, .16, .28)) * rng.uniform(.5, 1)), max(1, round(r.uniform(.8, 2.2) * s)), cv2.LINE_AA, shift)
    for _ in range(rng.poisson(7)):
        p = rng.uniform(0, 1, 2) * (w, h); size = rng.gamma(1.3, 2.4) * s + .6; pts = p + np.stack([np.cos(b := np.linspace(0, 6.28, 9)[:-1]), np.sin(b)], 1) * size * rng.uniform(.4, 1.4, (8, 1)); cv2.fillPoly(dirt, [np.int32(pts * (1 << shift))], float(rng.choice((-.75, -.6, .7), p=(.45, .25, .30))), cv2.LINE_AA, shift)
    if rng.random() < .16:                                                                # a hair
        p = rng.uniform(0, 1, 2) * (w, h); a = rng.uniform(0, 6.28) + np.cumsum(rng.normal(0, .22, 26)); pts = p + np.cumsum(np.stack([np.cos(a), np.sin(a)], 1), 0) * rng.uniform(2, 7) * s; cv2.polylines(dirt, [np.int32(pts * (1 << shift))], False, float(rng.choice((-.6, .5))), max(1, round(1.6 * s)), cv2.LINE_AA, shift)
    g = np.clip(g + blur(dirt, .8), 0, 1)
    jump = 7 * s * (np.random.default_rng((5, k)).random() < .006); dx, dy = (1.5 * slow(k, 7, 3) + .35 * rng.normal()) * s, (2.0 * slow(k, 6, 4) + .5 * rng.normal()) * s + jump          # the picture is never quite still in the gate
    g = cv2.warpAffine(g, np.float32([[1.008, 0, dx - .004 * w], [0, 1.008, dy - .004 * h]]), (w, h), flags=cv2.INTER_LINEAR, borderMode=cv2.BORDER_REPLICATE)
    c = 1 - np.clip((((np.abs(x) - .965) / .035).clip(0) ** 2 + ((np.abs(y) - .94) / .06).clip(0) ** 2 - .75) * 4, 0, 1)      # round corners of the gate
    return np.clip(np.stack([g * .90 + .004, g * .965 + .008, g * 1.0 + .012], 2) * c[..., None], 0, 1).astype(np.float32)   # warm silver


if __name__ == "__main__":
    if len(sys.argv) > 2:
        a = cv2.imread(sys.argv[1], cv2.IMREAD_UNCHANGED); a = a[..., :3].astype(np.float32) / (65535 if a.dtype == np.uint16 else 255); cv2.imwrite(sys.argv[2], look(a, int(sys.argv[3]) if len(sys.argv) > 3 else 30) * 255); sys.exit()
    a = np.full((270, 480, 3), .5, np.float32); b, c = look(a, 3), look(a, 3); assert (b == c).all() and b.shape == a.shape and .2 < b.mean() < .8 and (look(a, 4) != b).any(); print("film ok", round(float(b.mean()), 3))
