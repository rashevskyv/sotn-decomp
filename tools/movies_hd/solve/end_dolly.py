"""END: the camera runs at the castle from 13.6 s to 26 s and back until 36 s. Fits it on the towers (tmp/x/dolly*.py had free cameras: a straight line fits within 1-2 px),
writes the keys of "end" in cams.json and prints the table BEAM of beam.py for the new camera. Run once in the main folder: python solve/end_dolly.py"""
import json, os, sys
import numpy as np
from scipy.optimize import least_squares
from scipy.interpolate import PchipInterpolator
sys.path[:0] = [os.getcwd()]
import shots
d = json.load(open("castle.json", encoding="utf-8")); P = {p["id"]: p for p in d["parts"]}; S = d["survey"]["controls"]
def top(i):
    p = P[i]; r = p.get("rings"); return np.array([p["x"], p["y"], (r[-1][0] if r else p.get("top_z", 0)) + p.get("roof_h", 0)], float)
X = {i: top(i) for i in ("twinA", "twinB", "east", "wall_D", "spur_tower")}; X["tip"] = np.array([0, 0, 100.]); X["cham"] = (np.array(S["chamber"], float) + np.array(S["pendant"], float)) / 2
M = {15: dict(tip=(131.7, 150), cham=(121, 160), twinA=(143.3, 168), twinB=(148, 169), east=(160, 193.3), wall_D=(169, 203.5)), 16: dict(tip=(131.3, 145), cham=(117.3, 156), twinA=(144, 162.7), twinB=(148.7, 165), east=(162, 188.3), wall_D=(171.7, 201)),
     17: dict(tip=(130.3, 138.3), cham=(115, 149.3), twinA=(143.3, 157.3), twinB=(149, 159.3), east=(164, 185), wall_D=(174, 198.3)), 18: dict(tip=(129.3, 131.7), cham=(113.3, 143.3), twinA=(143.3, 152.3), twinB=(149.3, 154.7), east=(165.3, 181.7), wall_D=(175.7, 196)),
     19: dict(tip=(128, 124), cham=(110.7, 139.3), twinB=(149, 151.7), east=(167, 180), wall_D=(178.7, 194)), 20: dict(twinB=(149, 150.7), east=(166.7, 179.3), wall_D=(180, 195.3), spur_tower=(243.5, 214)), 24.6: dict(east=(168.3, 195), wall_D=(183.3, 213)), 26.2: dict(east=(167.7, 200), wall_D=(182.3, 218))}
E0, L0, U0, F = [np.array(x, float) if i < 3 else x for i, x in enumerate(shots.camera("end")(12.0))]; LINE = np.array([-76, 201, 35.]); K = np.tan(np.radians(F) / 2) / 160
AZ0, EL0 = np.degrees(np.arctan2(L0[1], L0[0])), np.degrees(np.arcsin(L0[2])); roll0 = None
def cam(s, az, el):
    a, e = np.radians(az), np.radians(el); l = np.array([np.cos(a) * np.cos(e), np.sin(a) * np.cos(e), np.sin(e)]); r = np.cross(l, [0, 0, 1.]); r /= np.linalg.norm(r); return E0 + LINE * s, l, r, np.cross(r, l)
def proj(x, c):
    e, l, r, u = c; v = np.asarray(x, float) - e; z = v @ l; return np.array([160 + v @ r / z / K, 120 - v @ u / z / K])
sys_argv, sys.argv = sys.argv, ["x"]; src = open("solve/beam_old.py", encoding="utf-8").read(); g = {}; exec("import numpy as np\n" + src[src.index("BEAM = "):src.index("VIEW, FINE")], g); FOOT, RIGHT = np.array([64., -4, -17]), np.array([.934, .357, 0]); sys.argv = sys_argv
def edges(c, R, side):
    a = np.linspace(0, 2 * np.pi, 361); x = [proj([FOOT[0] + RIGHT[0] * side + R * np.cos(b), FOOT[1] + RIGHT[1] * side + R * np.sin(b), 60], c)[0] for b in a]; return np.array([min(x), max(x)])
def old(t): return edges(cam(0, AZ0, EL0), *(np.interp(t, g["BEAM"][:, 0], g["BEAM"][:, i]) for i in (1, 2)))
keys = {0: (0, AZ0, EL0)}; p = np.array([.3, AZ0, EL0])
for t, m in M.items():
    q = p.copy(); r = least_squares(lambda p: np.concatenate([np.ravel([proj(X[k], cam(*p)) - np.array(v) for k, v in m.items()]), .3 * (p - q) * (5, 1, 1), (edges(cam(*p), 72, -14) - old(t)) * (t > 17.5)]), p); p = r.x; keys[t] = tuple(p); print(t, "s %.2f az %.1f el %.1f" % tuple(p), "error", np.round([np.linalg.norm(proj(X[k], cam(*p)) - v) for k, v in m.items()], 1))
for t in (33, 34, 35):                     # on the way back only the beam is left to measure
    tilt = lambda s: EL0 + (keys[26.2][2] - EL0) * s
    f = lambda p: edges(cam(p[0], p[1], tilt(p[0])), 72, -14) - old(t); p = least_squares(f, (.3, AZ0 + .5)).x
    keys[t] = (p[0], p[1], tilt(p[0])); print(t, "s %.2f az %.1f el %.1f" % keys[t], "error", np.round(f(p), 1))
T = [0, 13.4, 14] + list(M) + [28, 33, 34, 35, 36, 60]
Y = [keys[0], keys[0], (.09, AZ0 + .1, EL0)] + [keys[t] for t in M] + [keys[26.2], keys[33], keys[34], keys[35], keys[0], keys[0]]; path = PchipInterpolator(T, np.array(Y))
up0 = np.cross(np.cross(L0, [0, 0, 1.]) / np.linalg.norm(np.cross(L0, [0, 0, 1.])), L0); print("the camera is level:", np.round(U0 - up0, 3))
if "--write" in sys.argv:
    c = json.load(open("cams.json", encoding="utf-8")); head = [k for k in c["end"] if k["t"] < 13.35]; tail = [k for k in c["end"] if k["t"] > 36.65]; new = []
    for t in np.arange(134, 367) / 10:     # shots.camera wants even steps
        e, l, r, u = cam(*path(t)); new.append({"t": float(t), "eye": np.round(e, 4).tolist(), "look_at": np.round(e + 50 * l, 4).tolist(), "up": np.round(u, 5).tolist(), "fov_deg": 51.6})
    c["end"] = head + new + tail; assert np.allclose(np.diff([k["t"] for k in c["end"]]), .1)
    with open("cams.json", "w", encoding="utf-8") as h:
        json.dump(c, h, indent=1)
# the beam: the same edges in the picture (height 60 m) with the new camera
out = []
for t, R, side, light in g["BEAM"]:
    want = edges(cam(*keys[0]), R, side); q = least_squares(lambda q: edges(cam(*path(t)), q[0], q[1]) - want, [R * .8, side], diff_step=1e-3).x; out.append((float(t), round(float(q[0]), 1), round(float(q[1]), 1), float(light)))
print("BEAM = np.array(" + str(out) + ")")
for t in (20, 26.2): print(t, "near foot of the beam in the picture (game: 222 at 20 s):", np.round(proj(FOOT + RIGHT * 0 - np.array([-.357, .934, 0]) * np.interp(t, [o[0] for o in out], [o[1] for o in out]), cam(*path(t))), 1))
