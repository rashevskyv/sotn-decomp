"""the outlines of the Konami logo, measured on the last picture of the movie (konami/shapes.json). No Blender needed: logo.py and logo_card.py both read them."""
import json, os
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))


def oval(p, k=160):
    cx, cy, a, b, n, s = p; t = np.linspace(0, 2 * np.pi, k, endpoint=False); c, q = np.cos(t), np.sin(t); y = b * np.sign(q) * abs(q) ** (2 / n); return np.stack([cx + a * np.sign(c) * abs(c) ** (2 / n) - s * y, cy + y], 1)


def bez(p, k=24):
    u = np.linspace(0, 1, k, endpoint=False)[:, None]; p = np.array(p, float); return (1 - u) ** 3 * p[0] + 3 * u * (1 - u) ** 2 * p[1] + 3 * u * u * (1 - u) * p[2] + u ** 3 * p[3]


def outlines():
    """letters {name: [outer, hole]} and the two halves of the sign, in units of shapes.json"""
    d = json.load(open(os.path.join(HERE, "konami", "shapes.json"))); q = {k: np.array(v, float) for k, v in d["letters"].items()}
    for v in q.values(): v[:, 1] = np.where(v[:, 1] < 1180, 1176, np.where(v[:, 1] > 1366, 1372, v[:, 1]))
    L = dict(K=[q["K1"]], O=[oval(d["O"][0]), oval(d["O"][1])], N=[q["N"]], A=[q["A"], q["A_"]], M=[q["M"]], I=[q["I"]])
    c = np.array(d["sign"], float); m = c[7]; f = lambda i: 2 * m - c[i]; half = np.concatenate([bez(c[0:4]), bez(c[3:7]), c[6:7], bez([f(0), f(1), f(2), f(3)]), bez([f(3), f(4), f(5), f(6)]), [f(6)]]); return L, [half, half + np.array(d["shift"])]
