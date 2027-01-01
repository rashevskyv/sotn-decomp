"""python solve/sky_map.py: the sky of the second movie as a map of world directions (tmp/x/sky_*.jpg), and the turn of the vortex.
pair, inverted: x = azimuth (deg, from +X to +Y), y = elevation. vortex: polar map round the zenith, x = angle, y = distance from the zenith."""
import os, sys
import cv2, numpy as np
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + "/"; sys.path.insert(0, R); import shots
cap = cv2.VideoCapture(R + "refs/fmv/TYK_WS.mp4")
def frame(t): cap.set(1, round(t * 15)); return cap.read()[1].astype(np.float32)
def look(shot, t, D):
    e, l, u, f = shots.camera(shot)(t); r = np.cross(l, u); k = 160 / np.tan(np.radians(f / 2)); z = D @ l
    x = 160 + k * (D @ r) / np.maximum(z, 1e-3); y = 120 - k * (D @ u) / np.maximum(z, 1e-3)
    ok = (z > .05) & (x > 3) & (x < 316) & (y > 3) & (y < 236); p = cv2.remap(frame(t), x.astype("f4"), y.astype("f4"), cv2.INTER_LINEAR); p[~ok] = np.nan; return p
def draw(name, p, xs, ys, sx, sy):
    g = np.nan_to_num(p, nan=0) * 1.8; g = np.clip(g, 0, 255).astype("uint8"); g[np.isnan(p[:, :, 0])] = (70, 0, 0)
    for v, i in xs: g[:, i] = (0, 160, 160); cv2.putText(g, str(v), (i + 2, 12), 0, .4, (0, 255, 0), 1)
    for v, i in ys: g[i] = (0, 160, 160); cv2.putText(g, str(v), (2, i - 2), 0, .4, (0, 255, 0), 1)
    cv2.imwrite(R + f"tmp/x/sky_{name}.jpg", g)
def dirs(az, el): a, e = np.meshgrid(np.radians(az), np.radians(el)); return np.stack([np.cos(e) * np.cos(a), np.cos(e) * np.sin(a), np.sin(e)], 2)
def equi(shot, T, name):
    P = [look(shot, t, D0) for t in T]; ok = [~np.isnan(p[:, :, 0]) for p in P]; any_ = np.any(ok, 0); a = np.where(any_[:, :, None], np.nanmax(np.stack([p if o.any() else p for p, o in zip(P, ok)]), 0), np.nan)
    draw(name, a, [(int(v), int((v + 180) * 4)) for v in range(-180, 180, 20)], [(int(v), int((90 - v) * 4)) for v in range(80, -90, -20)], 4, 4)
import warnings; warnings.simplefilter("ignore")
D0 = dirs(np.arange(-180, 180, .25), np.arange(90, -90, -.25))
equi("pair", [5.4, 5.8], "pair"); equi("pair", [6.6], "pair_flash"); equi("inverted", np.arange(26, 30.6, .4), "inv"); equi("inverted", [32.0, 32.2], "inv_flash"); equi("inverted", np.arange(32.8, 33.6, .2), "inv_late")
az = np.arange(0, 360, .5); th = np.arange(0, 60, .25); Dp = dirs(az, 90 - th); rows = []; prev = None
for t in np.arange(9, 16.6, .5):
    p = look("vortex", t, Dp)
    if abs(t % 2.5) < .01 or t == 9: rows.append(p[:180])
    q = cv2.cvtColor(np.nan_to_num(p), cv2.COLOR_BGR2GRAY)[70:130]; m = ~np.isnan(p[70:130, :, 0])
    if prev is not None:
        q0, m0 = prev; s = {}
        for d in range(-30, 31): a, b = np.roll(q0, d, 1), np.roll(m0, d, 1) & m; s[d] = np.corrcoef(a[b], q[b])[0, 1]
        d = max(s, key=s.get); print(f"{t:4.1f} turn {d * .5:+.1f} deg in half a second, match {s[d]:.2f}")
    prev = (q, m)
P0 = np.vstack(rows); draw("vortex", P0, [(v, v * 2) for v in range(0, 360, 30)], [(f"{v}", k * 180 + v * 4) for k in range(len(rows)) for v in range(0, 45, 15)], 2, 4)
