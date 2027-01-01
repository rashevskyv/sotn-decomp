"""The shot table of the three movies and the cameras. Times = seconds in the movie. `python shots.py` checks it.
A shot has handles: it is longer than what is seen alone, because the dissolves need both pictures."""
import json, os
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
FPS = 24                                                 # as in a cinema, and one to one with the old-film version
LENGTH = {"OPN": 1475, "TYK": 876, "END": 1188}   # frames; 61.47 s, 36.5 s and 49.53 s (the last 0.5 s of the TYK file is broken data)
# movie, from, to, modules (build(col, shot) and update(t)), degree of the smooth camera path, castle in the picture
SHOTS = {
    "map":      dict(movie="OPN", t=(0.0, 12.9), mods=["papermap"], castle=0),
    "lakeA":    dict(movie="OPN", t=(9.9, 29.8), mods=["shore"], castle=1),
    "orbit":    dict(movie="OPN", t=(28.0, 41.8), mods=["env"], deg=7, castle=1),
    "towers":   dict(movie="OPN", t=(40.2, 61.467), mods=["env"], castle=1),
    "lakeT":    dict(movie="TYK", t=(0.0, 5.2), mods=["shore"], castle=1),
    "pair":     dict(movie="TYK", t=(4.4, 8.8), mods=["storm"], castle=1),
    "vortex":   dict(movie="TYK", t=(7.0, 26.0), mods=["storm"], castle=2),   # look up along the keep, then the second castle
    "inverted": dict(movie="TYK", t=(24.3, 36.5), mods=["storm"], castle=2),
    "end":      dict(movie="END", t=(0.0, 49.533), mods=["shore", "beam"], castle=1),
    "under":    dict(movie="END", t=(20.0, 33.1), mods=["under"], castle=1),
    "burst":    dict(movie="LOGO", t=(0.0, 9.5), mods=["burst"], castle=0),      # KONAMI breaks out of the ground, only for this computer
    "logo":     dict(movie="LOGO", t=(0.0, 5.9), mods=["logo"], castle=0),       # the Konami movie, only for this computer
}
# what is on the screen: movie -> [(shot, fade in from, to, fade out from, to)], later rows lie over earlier rows
EDIT = {
    # the paper has holes: the lake fades in behind it first, then the paper fades away
    "OPN": [("lakeA", 10.2, 11.6, 99, 99), ("orbit", 28.1, 29.7, 99, 99), ("towers", 40.3, 41.7, 58.0, 61.3), ("map", 0.0, 1.2, 11.3, 12.9)],
    "TYK": [("lakeT", 0, 0, 99, 99), ("pair", 4.5, 5.0, 99, 99), ("vortex", 7.05, 8.75, 99, 99), ("inverted", 24.5, 25.8, 33.6, 34.6)],
    "END": [("end", 0, 0, 99, 99), ("under", 20.1, 20.9, 23.3, 24.6), ("under", 26.6, 27.4, 31.6, 32.9)],
}


def keys(shot):
    """measured cameras of a shot: t, eye, look direction, up, horizontal field of the 4:3 frame"""
    if shot in ("orbit", "towers") and not os.path.exists(os.path.join(HERE, "cams.json")):
        shot += "_camera"
    f = "castle.json" if shot.endswith("_camera") else "cams.json"
    with open(os.path.join(HERE, f), encoding="utf-8") as h:
        d = json.load(h)[shot]
    if shot.endswith("_camera"):
        t0, dt = (28.5, .5) if shot == "orbit_camera" else (41.0, 1.0)
        d = [dict(t=t0 + dt * (int(c["frame"].split("_")[1]) - 1), eye=[c["x"], c["y"], c["z"]], look_at=c["look_at"], fov_deg=c["fov_deg"]) for c in d]
    eye = np.array([c["eye"] for c in d], float); look = np.array([c["look_at"] for c in d], float) - eye
    look /= np.linalg.norm(look, axis=1)[:, None]
    up = np.array([c.get("up", (0, 0, 1)) for c in d], float)
    up -= look * (up * look).sum(1)[:, None]; up /= np.linalg.norm(up, axis=1)[:, None]
    return np.array([c["t"] for c in d], float), eye, look, up, np.array([c["fov_deg"] for c in d], float)


def castle2(shot):
    """4x4 matrix of the second castle in the world of the shot"""
    with open(os.path.join(HERE, "cams.json"), encoding="utf-8") as h:
        return json.load(h)["castle2"][shot]


def camera(shot):
    """smooth path through the keys: at(t) -> eye, look, up, fov. Outside the keys it goes on with the speed of the end and slows down."""
    t, eye, look, up, fov = keys(shot)
    v = np.hstack([eye, look, up, fov[:, None]])
    if "deg" not in SHOTS[shot]:                      # keys at even steps, smooth already: a cubic between them
        dt = t[1] - t[0]

        def cubic(x):
            i = int(min(max((x - t[0]) // dt, 0), len(t) - 2)); u = min(max((x - t[i]) / dt, 0), 1)
            p0, p1, p2, p3 = v[max(i - 1, 0)], v[i], v[i + 1], v[min(i + 2, len(t) - 1)]
            y = p1 + .5 * u * (p2 - p0 + u * (2 * p0 - 5 * p1 + 4 * p2 - p3 + u * (3 * (p1 - p2) + p3 - p0)))
            l = y[3:6] / np.linalg.norm(y[3:6]); w = y[6:9] - l * (y[6:9] @ l)
            return y[:3], l, w / np.linalg.norm(w), float(y[9])
        cubic.error = 0.0
        return cubic
    lo, hi = t[0], t[-1]; mid, half = (lo + hi) / 2, max((hi - lo) / 2, 1e-6)
    fit = np.polynomial.chebyshev.chebfit((t - mid) / half, v, min(SHOTS[shot]["deg"], len(t) - 1)) if len(t) > 1 else v
    val = lambda x: np.polynomial.chebyshev.chebval((x - mid) / half, fit)

    def at(x):
        c = min(max(x, lo), hi); y = val(c)
        if x != c:
            e = .05 if x > c else -.05
            y = y + (y - val(c - e)) / e * 2.5 * np.tanh((x - c) / 2.5)
        l = y[3:6] / np.linalg.norm(y[3:6]); u = y[6:9] - l * (y[6:9] @ l)
        return y[:3], l, u / np.linalg.norm(u), float(y[9])
    at.error = max(np.linalg.norm(at(a)[0] - e) for a, e in zip(t, eye))
    return at


if __name__ == "__main__":
    for m, rows in EDIT.items():
        for s, a, b, c, d in rows:
            lo, hi = SHOTS[s]["t"]
            assert SHOTS[s]["movie"] == m and lo <= a <= b, (m, s)
            end = min([d, LENGTH[m] / FPS] + [r[2] for r in rows if r[1] > a and r[0] != s])
            assert hi >= min(end, LENGTH[m] / FPS) - 1.5 / FPS, (m, s, end)
        assert min(r[1] for r in rows) == 0
    for s in SHOTS:
        try:
            at = camera(s)
        except (KeyError, FileNotFoundError):
            print(f"{s:9} no camera yet"); continue
        lo, hi = SHOTS[s]["t"]; p = np.array([at(x)[0] for x in np.arange(lo, hi, 1 / FPS)])
        step = np.linalg.norm(np.diff(p, axis=0), axis=1); jerk = np.linalg.norm(np.diff(p, 2, axis=0), axis=1)
        print(f"{s:9} keys {len(keys(s)[0]):3}  off the keys at most {at.error:5.2f}  step a frame at most {step.max():.3f}  change of the step at most {jerk.max():.4f}")
    print("frames to render:", sum(round((b - a) * FPS) for a, b in (s["t"] for s in SHOTS.values())))
