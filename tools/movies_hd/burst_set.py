"""The set of "KONAMI breaks out of the ground", shared by the simulation, the cheap viewer and Blender (numpy only; cv2 and scipy are loaded where the shapes are built).
1 unit = 1 m. Letters 20 m high, front y = 0, feet z = 0 at the end. The two ribbons of the sign stand 19 m behind and are as much larger, so that from the last camera all fits the official logo."""
import os
import numpy as np
from logo_shape import outlines

HERE = os.path.dirname(os.path.abspath(__file__)); FPS, END, CUT = 24, 9.5, 4.75
S = 20 / 196; EYE = np.array([0.0, -218.0, 7.0]); BACK, THICK, DEEP = 19.0, 5.0, 13.0; GROW = 1 - BACK / EYE[1]
DEPTH, CRUST = 4.0, 2.6                                        # how deep the ground can break; rocks down to CRUST, under it soft soil


def curve(t, keys):
    """smooth line through the keys (time, value ...), never beyond them"""
    k = np.array(keys, float); x, Y = k[:, 0], k[:, 1:]; t = np.clip(np.atleast_1d(t).astype(float), x[0], x[-1]); h = np.diff(x)[:, None]; d = np.diff(Y, axis=0) / h; m = np.zeros_like(Y); a, b = d[:-1], d[1:]; w1, w2 = 2 * h[1:] + h[:-1], h[1:] + 2 * h[:-1]; ok = a * b > 0
    m[1:-1][ok] = ((w1 + w2) / (w1 / np.where(ok, a, 1) + w2 / np.where(ok, b, 1)))[ok]; i = np.clip(np.searchsorted(x, t, "right") - 1, 0, len(x) - 2); u = ((t - x[i]) / h[i, 0])[:, None]; H = h[i]; return (2 * u**3 - 3 * u**2 + 1) * Y[i] + (u**3 - 2 * u**2 + u) * H * m[i] + (3 * u**2 - 2 * u**3) * Y[i + 1] + (u**3 - u**2) * H * m[i + 1]


# ---------------------------------------------------------------- noise and the place that breaks
def hash2(x, y, s): return np.modf(np.sin(x * 127.1 + y * 311.7 + s * 74.7) * 43758.5453)[0] % 1.0


def noise2(x, y, s=0.0):
    ix, iy = np.floor(x), np.floor(y); fx, fy = x - ix, y - iy; fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    return (hash2(ix, iy, s) * (1 - fx) + hash2(ix + 1, iy, s) * fx) * (1 - fy) + (hash2(ix, iy + 1, s) * (1 - fx) + hash2(ix + 1, iy + 1, s) * fx) * fy


def pit(x, y):
    """how deep the ground can break here: DEPTH round the letters and the ribbons, 0 outside, with a ragged border"""
    wob = 7.0 * (noise2(x / 13, y / 13, 1) - .5) + 3.0 * (noise2(x / 4.5, y / 4.5, 2) - .5); q = np.hypot(np.maximum(abs(x) - 62, 0) / 17, np.where(y < 9, np.minimum(y - 2, 0) / 17, np.maximum(y - 24, 0) / 15)) + wob / 17
    u = np.clip((1.0 - q) / .42, 0, 1); b = np.clip((y - 14.5) / 5, 0, 1); return DEPTH * u * u * (3 - 2 * u) * (1 - .72 * b * b * (3 - 2 * b))      # thinner behind the letters: less earth on the ribbons, that rains on the word at the end


# ---------------------------------------------------------------- letters and ribbons
#  seconds, height of the top of a letter over the plain. The bumps of the sound at .9, 1.3 and 1.9 lift the crust; from 2.3 on the letters break through one after another; at 3.85 (the strongest hit) all lock
TOP = 21.3                                                     # the letters stand a little out of the ground at the end: heaps of earth must not cover the word
FIRST = (2.30, 2.70, 2.48, 2.80, 2.58, 2.38)                   # when K O N A M I break the crust


def rise(p): return [(0, -3.5), (.8, -3.45), (.95, -3.1), (1.25, -3.0), (1.4, -2.4), (1.8, -2.3), (1.98, -1.5), (p, -1.1), (p + .2, 2.4), (p + .6, 11.0), (3.62, TOP - 3.6), (3.80, TOP - .7), (3.86, TOP)]      # a faster end would throw the earth on the letters up to the sign


GOLD = [(3.90, 0), (4.05, .02), (4.35, .28), (4.7, .66), (4.95, .89), (5.12, .985), (5.2, 1)]; RED = [(4.12, 0), (4.3, .02), (4.65, .26), (5.05, .65), (5.32, .885), (5.5, .985), (5.6, 1)]      # part of the way of the two ribbons: locked at 5.2 and 5.6


def shapes():
    """six letters and two ribbons: x0, z0 = the corner of the picture at the end, y0, y1 = front and back, im = distance to the outline in metres (negative inside), h = its step, low, high"""
    p = os.path.join(HERE, "cache", "burst_shapes.npy"); src = os.path.join(HERE, "burst_set.py")
    if os.path.exists(p) and os.path.getmtime(p) > os.path.getmtime(src): return list(np.load(p, allow_pickle=True))      # our own file; the Python of Blender has no cv2
    import cv2
    h = .1; L, sign = outlines(); out = []
    for k, rings in enumerate(list(L.values()) + [[s] for s in sign]):
        P = [np.column_stack([(r[:, 0] - 642.5) * S, (1372 - r[:, 1]) * S]) for r in rings]
        if k > 5: P = [np.column_stack([p[:, 0] * GROW, EYE[2] + (p[:, 1] - EYE[2]) * GROW]) for p in P]
        A = np.concatenate(P); lo, hi = A.min(0), A.max(0); x0, z0 = lo - 4; nx, nz = ((hi - lo + 8) / h).astype(int) + 1; im = np.zeros((nz, nx), np.uint8); cv2.fillPoly(im, [np.round((p - (x0, z0)) / h * 16).astype(np.int32) for p in P], 1, shift=4)
        if k < 6: im[:int((4.3) / h)] = im[int(4.4 / h)]        # under its feet a letter goes on into the ground
        d = cv2.distanceTransform(1 - im, cv2.DIST_L2, 5) - cv2.distanceTransform(im, cv2.DIST_L2, 5); y = (0.0, DEEP) if k < 6 else (BACK, BACK + THICK); out.append(dict(x0=x0, z0=z0, y0=y[0], y1=y[1], im=cv2.GaussianBlur(d, (0, 0), 1.5) * h, h=h, low=lo[1], high=hi[1]))
    np.save(p, np.array(out, object), allow_pickle=True); return out


def lift(t, tops=(143.8, 108.5)):
    """how far the eight shapes stand from their place in the logo (metres), for an array of times -> (len(t), 8)"""
    t = np.atleast_1d(np.asarray(t, float)); out = []
    for i in range(6): wave = np.where((t > 1) & (t < 3.5), .35 * np.sin(t * 5 + i * 2.1) * np.sin(np.pi * np.clip((t - 1) / 2.5, 0, 1)) ** 2, 0); out.append(np.minimum(curve(t, rise(FIRST[i]))[:, 0] + wave, TOP) - 20)
    for z, k in zip(tops, (GOLD, RED)): out.append((curve(t, k)[:, 0] - 1) * (z + 4.6))
    return np.stack(out, 1)


# ---------------------------------------------------------------- the dry plates of the plain
def warp(x, y): return np.stack([x + 1.5 * (noise2(x / 2.6, y / 2.6, 21) - .5) + .5 * (noise2(x / .8, y / .8, 22) - .5), y + 1.5 * (noise2(x / 2.6, y / 2.6, 23) - .5) + .5 * (noise2(x / .8, y / .8, 24) - .5)], -1)


def sites(seed=5):
    """middles of the dry plates (in warped coordinates), for the whole near plain; saved, because it takes some seconds"""
    p = os.path.join(HERE, "cache", "burst_sites.npy")
    if os.path.exists(p): return np.load(p)
    rng = np.random.default_rng(seed); n = 150000; P = np.column_stack([rng.uniform(-170, 170, n), rng.uniform(-225, 100, n)]); r = 1.35 + 2.6 * noise2(P[:, 0] / 11, P[:, 1] / 11, 31) ** 1.5 + 1.5 * (noise2(P[:, 0] / 3, P[:, 1] / 3, 32) - .5); out, cell = [], {}
    for p0, q in zip(P, np.maximum(r, 1.0)):
        k = (int(p0[0] // 5), int(p0[1] // 5)); near = [j for a in (-1, 0, 1) for b in (-1, 0, 1) for j in cell.get((k[0] + a, k[1] + b), ())]
        if all((p0[0] - out[j][0]) ** 2 + (p0[1] - out[j][1]) ** 2 > (.5 * (q + out[j][2])) ** 2 * 1.6 for j in near): cell.setdefault(k, []).append(len(out)); out.append((*p0, q))
    a = np.array(out)[:, :2]; np.save(p, a); return a


RAYS = 64


def plates():
    """outline of every plate: its middle on the plain and the distance to its edge in RAYS directions. The same rule as in the simulation, so the picture and the physics agree; saved, because it needs scipy"""
    p = os.path.join(HERE, "cache", "burst_plates.npz")
    if os.path.exists(p): r = np.load(p); return r["c"], r["r"]
    from scipy.spatial import cKDTree
    P = sites(); T = cKDTree(P); c = P.copy()
    for _ in range(40): c -= .7 * (warp(c[:, 0], c[:, 1]) - P)      # back from the warped plane
    a = np.arange(RAYS) * 2 * np.pi / RAYS; D = np.stack([np.cos(a), np.sin(a)], -1); r = np.full((len(P), RAYS), .05); live = np.ones(r.shape, bool); me = np.arange(len(P))[:, None]
    def inside(r, who): i, j = np.nonzero(who); q = c[i] + D[j] * r[i, j][:, None]; d, k = T.query(warp(q[:, 0], q[:, 1]), k=2); out = np.zeros(who.shape, bool); out[i, j] = (k[:, 0] == i) & (d[:, 1] - d[:, 0] > .22); return out
    for _ in range(22): live &= inside(r + .2, live); r[live] += .2      # at most 4.4 m: the plates at the border have no end
    for h in (.1, .05, .025, .0125): k = inside(r + h, np.ones(r.shape, bool)); r[k] += h
    np.savez(p, c=c, r=r); return c, r


def thick(i): return .85 + .35 * hash2(np.asarray(i, float), 3.0, 8)      # thickness of plate number i


# ---------------------------------------------------------------- the camera: one low shot that flies back before the wave of dust, a cut inside the dust, the last wide shot
#        time, place x y z, looks at x y z, lens, vertical shift of the picture (part of its width)
NEAR = [(0, -17, -43, 1.45, 1, 0, 1.2, 28, 0), (2.2, -15, -40, 1.45, 0, 0, 2.6, 28, 0), (2.7, -14.6, -43, 1.6, 0, 2, 5.2, 28, 0), (3.2, -13.5, -58, 2.0, 0, 4, 9.0, 28, 0), (3.85, -11, -93, 3.2, 0, 6, 12.5, 28, 0), (4.3, -9.5, -108, 4.2, 0, 8, 16.5, 28, 0), (CUT, -8, -116, 5.2, 0, 10, 24, 28, 0)]
FAR = [(CUT, EYE[0] - 2.5, EYE[1] - 5, 7, -2.5, 0, 7, 26, .221), (6.2, EYE[0] - .8, EYE[1] - 1.5, 7, -.8, 0, 7, 26, .221), (9.5, EYE[0], EYE[1], EYE[2], 0, 0, 7, 26, .221)]


def camera(t):
    """x y z, tx ty tz, lens, shift; with the shake of the hits"""
    c = curve(t, NEAR if t < CUT else FAR)[0]; a = sum(k * np.exp(-(t - h) / .22) * (t >= h) for h, k in ((.92, .05), (1.33, .07), (1.92, .10), (2.42, .16), (3.1, .16), (3.85, .55), (4.22, .25), (5.2, .5), (5.6, .7))); a += .035 * np.clip(t / 2, 0, 1) * (t < CUT); f = np.array([np.sin(t * 61 + 1) + .6 * np.sin(t * 97 + 2), np.sin(t * 53 + 4) + .6 * np.sin(t * 89), np.sin(t * 71 + 3) + .6 * np.sin(t * 103 + 5)]); d = np.linalg.norm(c[3:6] - c[:3]); c[3:6] += f * a * d / 130; return c


V2 = os.environ.get("BURSTSET") == "2"                             # the second take: burst2_set.py, output in cache/burst2
if V2:
    import sys; sys.modules.setdefault("burst_set", sys.modules[__name__])
    from burst2_set import CACHE, CUT, END, FIRST, GOLD, RED, STONES, Y0, camera, pit, pose, rise, sign
else:
    CACHE, Y0, STONES = os.path.join(HERE, "cache", "burst"), -24.0, 60000


if __name__ == "__main__":
    s = shapes(); z = lift(np.arange(0, END, 1 / 240)); assert V2 or np.all(np.diff(z[:, 6:], axis=0) >= -1e-9) and np.allclose(z[-1], [TOP - 20] * 6 + [0, 0]) and abs(s[6]["high"] - 143.8) < .3 and abs(s[7]["high"] - 108.5) < .3, [q["high"] for q in s]; print("PASS", len(sites()), "plates, fastest", (np.diff(z, axis=0) * 240).max(0).round(0), "m/s")
