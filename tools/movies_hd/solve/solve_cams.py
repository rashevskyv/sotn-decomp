"""Cameras from marked points: python solve_cams.py [shot..]  (marks.json -> cams.json)
marks.json: shot -> t -> {name: [u, v] or [u, v, half width]} in pixels of the 320x240 frame. One smooth path per shot, one constant field of view.
Far shots may have "free" points: unknown places in the world, solved together with the camera."""
import json, os, sys
import cv2, numpy as np
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation as Rot
import shots
HERE = os.path.dirname(os.path.abspath(__file__))
P = {"k": (0, 0, 100, 0), "c": (0, 0, 69.9, 7.18), "roof": (0, 0, 73.36, 3.86), "l": (0, 0, 60.36, 7.04), "h": (-13.69, -19.81, 87.15, 0), "p": (-13.69, -19.81, 66.58, 0),
     "a": (1.63, 40.08, 85.49, 0), "ae": (1.63, 40.08, 64.12, 4.48), "b": (7.93, 40.37, 79.45, 0), "be": (7.93, 40.37, 48.54, 6.19), "mini": (12.31, 45.79, 45.74, 0),
     "pole": (-10.09, -17.61, 74.15, 0), "q": (-20.9, 4.69, 45.49, 0), "t": (13.4, -24.17, 32.76, 0), "e": (50.67, -2.23, 29.84, 0),
     "wA": (-34.68, -7.51, 3.74, 0), "wB": (-15.7, -34.07, 3.0, 0), "wC": (16.19, -39.35, 0.6, 0), "wD": (64.3, -1.59, 12.4, 0), "s": (118.13, 64.91, 8.1, 0), "wE": (-28.63, 26.53, 3, 0)}
WEIGHT = {"q": .5, "wD": .6, "s": .15, "wE": .5, "pole": .5, "c": .7, "mini": .5}


def project(X, eye, R, f):
    """R rows: right, down, look"""
    q = (X - eye) @ R.T
    return np.stack([160 + f * q[..., 0] / q[..., 2], 120 + f * q[..., 1] / q[..., 2]], -1), q[..., 2]


def solve(name, marks, deg, fov=None, fov_free=True, deg_rot=None, free=(), init=None, horizon=None, verbose=True):
    deg_rot = deg if deg_rot is None else deg_rot
    T = sorted(marks, key=float); t = np.array([float(x) for x in T]); mid = (t[0] + t[-1]) / 2; half = max((t[-1] - t[0]) / 2, 1e-6); x = (t - mid) / half
    fr = {n: i for i, n in enumerate(free)}
    row = [(i, n, m) for i, k in enumerate(T) for n, m in marks[k].items()]
    best = None
    V = np.polynomial.chebyshev.chebvander(x, deg); Vr = np.polynomial.chebyshev.chebvander(x, deg_rot)
    for fv in ([fov] if fov else [28, 38, 48, 58, 70]):
        f = 160 / np.tan(np.radians(fv) / 2); K = np.array([[f, 0, 160], [0, f, 120], [0, 0, 1.]])
        E, Q, ok = [], [], []
        for i, k in enumerate(T):                                     # one frame alone: a start
            m = [(P[n][:3], v[:2]) for n, v in marks[k].items() if n in P]
            if len(m) < 4: continue
            A, B = (np.array(v, float) for v in zip(*m))
            g, rv, tv = cv2.solvePnP(A, B, K, None, flags=cv2.SOLVEPNP_SQPNP)
            if g:
                R = cv2.Rodrigues(rv)[0]; E.append((-R.T @ tv).ravel()); Q.append(R); ok.append(i)
        if init: E, Q, ok = [np.array(init[0], float)], [init[1]], [len(T) // 2]
        for s in range(len(ok)):
            R0 = Q[s]; n = (deg + 1) * 3 + (deg_rot + 1) * 3
            p0 = np.zeros(n + 1 + 3 * len(free)); p0[:3] = E[s]; p0[n] = np.log(f)
            for j, nm in enumerate(free): p0[n + 1 + 3 * j:n + 4 + 3 * j] = P[nm][:3] if nm in P else free[nm]

            def unpack(p):
                e = V @ p[:(deg + 1) * 3].reshape(deg + 1, 3); r = Vr @ p[(deg + 1) * 3:n].reshape(deg_rot + 1, 3)
                return e, Rot.from_rotvec(r).as_matrix() @ R0, np.exp(p[n]), p[n + 1:].reshape(-1, 3)

            def res(p):
                e, R, f, X = unpack(p); out = []
                for i, nm, v in row:
                    w = WEIGHT.get(nm, 1); pt = X[fr[nm]] if nm in fr else np.array(P[nm][:3])
                    uv, z = project(pt, e[i], R[i], f)
                    d = (uv - v[:2]) * w if z > .5 else np.array([300., 300.])
                    out += list(d)
                    if len(v) > 2 and P[nm][3]: out.append((f * P[nm][3] / max(z, .5) - v[2]) * w)
                out += list(p[3:(deg + 1) * 3] * .004)                # a weak wish for a slow camera
                if horizon:                                           # no roll; row of the horizon where it is seen
                    for i, k in enumerate(T):
                        out.append(R[i][0][2] * 200)
                        if k in horizon: out.append((120 + f * R[i][2][2] / np.hypot(*R[i][2][:2]) - horizon[k]) * .5)
                if not fov_free: out.append((p[n] - np.log(160 / np.tan(np.radians(fv) / 2))) * 1000)
                return np.array(out)
            r = least_squares(res, p0, loss="soft_l1", f_scale=2.0, max_nfev=60 if len(ok) > 3 else 300)
            if best is None or r.cost < best[0]: best = (r.cost, r.x, unpack, res)
    r = least_squares(best[3], best[1], loss="soft_l1", f_scale=2.0, max_nfev=2000)
    e, R, f, X = best[2](r.x); fv = 2 * np.degrees(np.arctan(160 / f)); err = {}
    for i, nm, v in row:
        pt = X[fr[nm]] if nm in fr else np.array(P[nm][:3]); uv, z = project(pt, e[i], R[i], f)
        err.setdefault(nm, []).append(np.hypot(*(uv - v[:2])))
    a = np.concatenate(list(err.values()))
    if verbose:
        print(f"{name}: fov {fv:.1f}, mean {a.mean():.2f} px, median {np.median(a):.2f}, worst {a.max():.1f};", {k: round(float(np.mean(v)), 1) for k, v in err.items()})
        for i in (0, len(T) // 2, len(T) - 1): print("   t", T[i], "eye", e[i].round(1), "look", R[i][2].round(2), "up", (-R[i][1]).round(2))
        for nm, j in fr.items(): print("   place", nm, X[j].round(1))
    return dict(cams=[dict(t=float(t[i]), eye=[round(float(q), 4) for q in e[i]], look_at=[round(float(q), 4) for q in e[i] + 50 * R[i][2]], up=[round(float(-q), 5) for q in R[i][1]], fov_deg=round(float(fv), 4)) for i in range(len(T))],
                err=float(a.mean()), eye=e, R=R, f=f, X=X)


if __name__ == "__main__":
    M = json.load(open(os.path.join(HERE, "marks.json"))); out = os.path.join(HERE, "cams.json")
    C = json.load(open(out)) if os.path.exists(out) else {}
    todo = sys.argv[1:] or list(M)
    for s in todo:
        o = M[s].get("_", {}); m = {k: v for k, v in M[s].items() if k != "_"}
        C[s] = solve(s, m, o.get("deg", 3), o.get("fov"), o.get("fov_free", True), o.get("deg_rot"), o.get("free", {}), horizon=o.get("horizon"))["cams"]
    json.dump(C, open(out, "w"), indent=1)
