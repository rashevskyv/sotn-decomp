"""KONAMI breaks out of the ground: the picture. Takes the simulation of cache/burst (burst_sim.py = earth and stones, burst_dust.py = dust) and builds the set round it.
bash r.sh burst 4.4 tmp/x/b_{t}.png --res 960x540 --spp 32 --blur
plates of dry clay, broken rocks, loose soil as millions of small grains, steel letters, two enamel ribbons, dust as a real volume, low sun under a storm sky"""
import math, os
import bpy
import numpy as np
import scan
from burst_set import BACK, CACHE, CUT, DEEP, END, EYE, FPS, GROW, HERE, S, THICK, V2, camera as view, hash2, lift, noise2, pit, plates, thick
from env import Nodes, fbm, material, mesh_obj, smooth
from logo import boulder, solid
from logo_shape import outlines

G_ = 12.5                                                      # the gravity of the simulation
SRC = os.environ.get("BURST", CACHE); LOOK, TONE = "AgX - Medium High Contrast", "AgX"
SUN = np.array([-.85, -.36, .38]); SUN /= np.linalg.norm(SUN)          # to the sun: low, from the left, a little in front of the letters
BACKSUN = np.array([-.64, .60, .48]); BACKSUN /= np.linalg.norm(BACKSUN)      # a gap in the clouds behind the word, left of the picture: rims of light, glowing dust, long shadows to the camera
HAZE = (.27, .235, .215)
G = {}                                                         # what update() needs


# ---------------------------------------------------------------- camera
def camera(t):
    """for scene.py: eye, look, up, horizontal field of a 4:3 picture"""
    if V2:
        from burst_set import pose; eye, d, up = pose(t); return tuple(eye), tuple(d), tuple(up), math.degrees(2 * math.atan(18 / view(t)[6] * 9 / 16 / .75))
    c = view(t); d = c[3:6] - c[:3]; d /= np.linalg.norm(d); r = np.cross(d, (0, 0, 1)); r /= np.linalg.norm(r); return tuple(c[:3]), tuple(d), tuple(np.cross(r, d)), math.degrees(2 * math.atan(18 / c[6] * 9 / 16 / .75))


# ---------------------------------------------------------------- moving meshes
def turn(q, v):
    """v turned by the quaternions q (w x y z)"""
    w, u = q[:, :1], q[:, 1:]; c = 2 * np.cross(u, v); return v + w * c + np.cross(u, c)


class Swarm:
    """many small bodies in one mesh. P = points round the middle of their body, who = body of every point"""
    def __init__(self, col, name, P, F, who, rest, mat, sharp=38):
        self.P, self.who = P.astype(np.float32), who; self.o = mesh_obj(col, name, P, F, mat, True); me = self.o.data; a = me.attributes.new("rest", "FLOAT_VECTOR", "POINT"); a.data.foreach_set("vector", rest.astype(np.float32).ravel()); me.attributes.new("velocity", "FLOAT_VECTOR", "POINT")
        if sharp: me.set_sharp_from_angle(angle=math.radians(sharp))

    def place(self, c, q, c0, q0, c1, q1):
        """poses now, one frame before and one after (for the blur)"""
        w = self.who; put = lambda c, q: c[w] + turn(q[w], self.P); me = self.o.data; me.vertices.foreach_set("co", put(c, q).astype(np.float32).ravel()); me.attributes["velocity"].data.foreach_set("vector", (np.where(abs(c1 - c0).max(1)[w, None] < 40, put(c1, q1) - put(c0, q0), 0) * (FPS / 2)).astype(np.float32).ravel()); me.update()


def join(parts):
    """[(points, triangles)] -> one body, and the number of the part of every point"""
    n = np.cumsum([0] + [len(p) for p, _ in parts]); return np.concatenate([p for p, _ in parts]), np.concatenate([f + k for (_, f), k in zip(parts, n)]), np.repeat(np.arange(len(parts)), np.diff(n))


# ---------------------------------------------------------------- plates of dry clay
def slabs(c, r, h, fine=True):
    """bodies of the plates: a slightly bowled top with a worn edge, rough broken sides. c middles, r outline (n, RAYS), h thickness -> points (n, k, 3) round the middle of the top, triangles of one plate"""
    r = r if fine else r[:, ::2]; n, RAYS = r.shape; a = np.arange(RAYS) * 2 * np.pi / RAYS; D = np.stack([np.cos(a), np.sin(a)], -1); ring = [(.30, 0), (.58, 0), (.80, 0), (.92, 0), (.975, 0), (1.0, .035), (1.0, .09), (.97, .30), (.955, .55), (.93, .8), (.84, 1.0)]; ring = ring if fine else [ring[i] for i in (1, 3, 5, 6, 8)]; P = [np.zeros((n, 1, 3))]
    for k, (f, z) in enumerate(ring):
        xy = c[:, None] + D * (r * f)[..., None]; edge = f ** 6 if z == 0 else 1; up = .055 * edge * (.4 + hash2(c[:, 0], c[:, 1], 3.0))[:, None] + .05 * (noise2(xy[..., 0] / 1.3, xy[..., 1] / 1.3, 41) - .5) + .02 * (noise2(xy[..., 0] / .35, xy[..., 1] / .35, 42) - .5)
        if z > .05: w = noise2(xy[..., 0] * 1.4 + 9 * z, xy[..., 1] * 1.4 - 7 * z, 43) - .5; w2 = noise2(xy[..., 0] * 5 + 31 * z, xy[..., 1] * 5, 44) - .5; xy = xy + D * (.20 * w + .09 * w2)[..., None]
        P.append(np.concatenate([xy - c[:, None], (np.where(z > .05, 0, up) - z * h[:, None])[..., None]], -1))
    P.append(np.concatenate([np.zeros((n, 1, 2)), np.broadcast_to(-h[:, None, None], (n, 1, 1))], -1)); P = np.concatenate(P, 1); j = np.arange(RAYS); k = (j + 1) % RAYS; F = [np.stack([0 * j, 1 + j, 1 + k], -1)]
    for i in range(len(ring) - 1): a0, a1 = 1 + i * RAYS, 1 + (i + 1) * RAYS; F += [np.stack([a0 + j, a1 + j, a1 + k], -1), np.stack([a0 + j, a1 + k, a0 + k], -1)]
    F.append(np.stack([a1 + k, a1 + j, 0 * j + a1 + RAYS], -1)); return P, np.concatenate(F)


def build_plates(col, d):
    c, r = plates(); h = thick(np.arange(len(c))); T = np.c_[c, np.zeros(len(c))]; moving = np.zeros(len(c), bool); pl = d["plate"]; moving[pl[pl >= 0]] = True; still = ~moving & (pit(c[:, 0], c[:, 1]) <= .3); way = np.array([view(t)[:2] for t in np.arange(0, 9.5, .25)]); near = np.linalg.norm(c[:, None] - way, axis=2).min(1) < 26
    def tri(F, m, k): return (F[None] + np.arange(m)[:, None, None] * k).reshape(-1, 3)
    x, y = c.T; dist = np.hypot(np.maximum(abs(x) - 62, 0), np.where(y < 9, np.minimum(y - 2, 0), np.maximum(y - 24, 0))) - 14; quake = dist < 95; mat = earth("plates_still", "plate"); G["quake"] = []
    for name, who, fine in (("plates_near", still & near, True), ("plates_far", still & ~near & ~quake, False), ("plates_quake", still & ~near & quake, False)):      # far ones with a sixth of the points
        P, F = slabs(c[who], r[who], h[who], fine); m, k = P.shape[:2]; W = (P + T[who][:, None]).reshape(-1, 3)
        if name != "plates_far": G["quake"].append((Swarm(col, name, P.reshape(-1, 3), tri(F, m, k), np.repeat(np.arange(m), k), W, mat, 50), T[who], dist[who], r[who].mean(1))); continue
        o = mesh_obj(col, name, W, tri(F, m, k), mat, True); at = o.data.attributes.new("rest", "FLOAT_VECTOR", "POINT"); at.data.foreach_set("vector", W.astype(np.float32).ravel()); o.data.set_sharp_from_angle(angle=math.radians(50))
    who = np.flatnonzero(pl >= 0); q = pl[who]; P, F = slabs(c[q], r[q], h[q]); k = P.shape[1]; W = P + T[q][:, None]; G["plates"] = Swarm(col, "plates", (W - d["Xc"][who][:, None]).reshape(-1, 3), tri(F, len(q), k), np.repeat(who, k), W.reshape(-1, 3), earth("plates", "plate"), 50); return int(still.sum()), int((still & (quake | near)).sum()), len(q)


def heave(t, T, dist, size):
    """the strongest hit runs through the plain as a wave: the plates jump and come to rest a little crooked"""
    h = lambda k: hash2(T[:, 0], T[:, 1], k); u = 7.5 * np.exp(-np.maximum(dist, 0) / 34) * (.3 + .7 * h(1)) * (dist < 95); end = 2 * u / G_; q = np.clip(t - (3.55 if V2 else 3.86) - np.maximum(dist, 0) / 150, 0, end); p = q / np.maximum(end, 1e-6); a = h(2) * 2 * np.pi; tilt = np.radians(13) * h(3) ** 1.6 * np.exp(-np.maximum(dist, 0) / 30); w = tilt * p * p * (3 - 2 * p) + np.radians(5) * (u / 7.5) * np.sin(np.pi * p) * (h(4) - .5)
    return T + np.c_[0 * q, 0 * q, u * q - G_ / 2 * q * q + .55 * size * np.sin(tilt) * p], np.c_[np.cos(w / 2), np.c_[np.cos(a), np.sin(a), 0 * a] * np.sin(w / 2)[:, None]]


def build_rocks(col, d):
    """the rocks under the plates: every one is the cell round its middle, cut by the faces to its neighbours, with broken flakes on it"""
    C, who = d["C"], np.flatnonzero(d["plate"] < 0); R = C[who]; f = os.path.join(CACHE, "rocks.npz") if V2 else os.path.join(HERE, "cache", "burst_rocks.npz"); old = np.load(f) if os.path.exists(f) else None      # they need minutes. A cell that stayed open gives a stone of any size: such stones shrink to a point
    if old is not None and np.array_equal(old["Xc"], d["Xc"][who]): P, F, w, rest = (old[k] for k in ("P", "F", "w", "rest")); size = np.zeros(len(who)); np.maximum.at(size, w, np.linalg.norm(P, axis=1)); P = P * (size < 7.5)[w, None]; G["rocks"] = Swarm(col, "rocks", P, F, who[w], rest, earth("rocks", "rock")); return len(who)
    size = np.cbrt(d["size"][who] * float(d["dx"]) ** 3 / 8); parts, rest = [], []; Xc = d["Xc"][who]
    for i in range(len(who)):
        v = R - R[i]; l = np.linalg.norm(v, axis=1); k = np.argsort(l)[1:15]; n = v[k] / l[k, None]; off = Xc[i] - R[i]; e = np.maximum(l[k] / 2 - .10 - n @ off, .22); rng = np.random.default_rng(i); m = rng.normal(size=(6, 3)); m /= np.linalg.norm(m, axis=1)[:, None]; n = np.r_[n, [(0, 0, 1), (0, 0, -1)], m]; e = np.r_[e, max(-1.0 - Xc[i][2], .25), max(Xc[i][2] + 2.75, .3), size[i] * rng.uniform(.50, .72, 6)]
        P, F = boulder(n, e, 4 if size[i] > .8 else 3, Xc[i], .8, i % 50); parts.append((P, F)); rest.append(P + Xc[i])
    P, F, w = join(parts); rest = np.concatenate(rest); np.savez(f, P=P.astype(np.float32), F=F.astype(np.int32), w=w.astype(np.int32), rest=rest.astype(np.float32), Xc=Xc); G["rocks"] = Swarm(col, "rocks", P, F, who[w], rest, earth("rocks", "rock")); return len(who)


# ---------------------------------------------------------------- loose soil
KIDS = 26                                                      # so many small grains at most for one point of the simulation
CLOD = 54                                                      # every CLOD-th point carries a lump of earth


def build_soil(col, d):
    lo, hi = d["lo"], d["hi"]; X = lo + d["loose"] / 65535 * (hi - lo); G.update(lo=lo, step=(hi - lo) / 65535, home=X.astype(np.float32), dx=float(d["dx"])); rng = np.random.default_rng(3); n = 1 << 16
    G["off"] = rng.normal(size=(n, KIDS, 3)).astype(np.float32); G["grain"] = np.exp(rng.normal(-.1, .72, (n, KIDS))).clip(.25, 4.2).astype(np.float32); G["soil"] = earth("soil", "soil")
    if V2:      # a big grain is a smooth ball; the ridge is laid flat after 4.25 but for a few patches
        from burst2_set import ridge; G["grain"] = np.minimum(G["grain"], 2.2); m = ridge(X[:, 0], X[:, 1]); patch = noise2(X[:, 0] / 3.5, X[:, 1] / 3.5, 51) > .78; G["flat"], G["patch"] = m & ~patch, m & patch
    tone = .5 + .5 * (fbm(X[:, 0] / 6, X[:, 1] / 6, X[:, 2] / 2, 3, 77) - .5) * 2; G["tone"] = np.clip(tone + .22 * np.clip((X[:, 2] + 1.2) / 1.2, 0, 1) - .1, 0, 1).astype(np.float32); G["tone"] *= np.interp(X[:, 2], [-4.5, -1.6, -.35], [.42, .62, 1.0]).astype(np.float32)      # the earth from below is dark and damp
    o = bpy.data.objects.new("soil", bpy.data.pointclouds.new("soil")); col.objects.link(o); o.data.materials.append(G["soil"]); G["cloud"] = o
    kinds = []
    for k in range(12): r = np.random.default_rng(100 + k); e = r.normal(size=(14, 3)); e /= np.linalg.norm(e, axis=1)[:, None]; kinds.append(boulder(e, r.uniform(.62, 1.0, 14), 2, np.full(3, 9.0 * k), .8, k))
    u = fbm(X[:, 0] / 3.0, X[:, 1] / 9, 0 * X[:, 0], 3, 91); u = u.argsort().argsort() / len(u); G["jet"] = np.where(u < .33, 1.2 + 2 * rng.random(len(X)), np.where(u < .56, 5 + 4 * rng.random(len(X)), 1e9)).astype(np.float32); G["late"] = (lo[2] + frame(210)["x"][:, 2] * G["step"][2] > (2.5 if V2 else 6)) & (u < (2 if V2 else .7))
    if V2: G["late"] = np.any([lo[2] + frame(i)["x"][:, 2] * G["step"][2] > 3 for i in (102, 108, 115, 122, 130)], 0)      # the earth goes up in jets with gaps between them, not as a hedge; most of what still flies over the finished sign is left out
    G["who"] = w = np.arange(0, len(X), CLOD); s = .05 + .36 * rng.random(len(w)) ** 5; G["axis"] = rng.normal(size=(len(w), 3)); G["axis"] /= np.linalg.norm(G["axis"], axis=1)[:, None]; pick = rng.integers(0, 12, len(w)); s = np.minimum(s, .27) if V2 else s; P, F, b = join([(kinds[k][0] * z * ((1.25, .85, .6) if V2 else 1), kinds[k][1]) for k, z in zip(pick, s)]); G["clods"] = Swarm(col, "clods", P, F, b, P * 2 + X[w][b], earth("clods", "clod"), 28 if V2 else 0); return len(X), len(w)


def soil(f, f0, f1, t):
    """points of the simulation that the picture can show, each as a handful of grains"""
    X = G["lo"] + f["x"] * G["step"]; v = f["v"].astype(np.float32); h = G["dx"]; I = ((X - G["lo"]) / h).astype(np.int32); n = I.max(0) + 3; occ = np.zeros(n, bool); I += 1; gone = G["late"] if t >= (4.25 if V2 else CUT) else X[:, 2] - G["home"][:, 2] > G["jet"]
    if V2 and t >= 2.2: gone = gone | (np.linalg.norm(X - view(t)[:3], axis=1) < 17)
    if V2 and t >= 3.75: gone = gone | ((X[:, 1] < -3) & (X[:, 2] > 3))      # the low view of the letters stays open
    if V2 and t >= 4.25: gone = gone | ((X[:, 1] < 0) & (X[:, 2] > .6))      # nor on the feet of the word
    if V2 and t >= 4.25:
        m = G["flat"]; X[m] = G["home"][m]; v[m] = 0; X[G["patch"], 2] = np.minimum(X[G["patch"], 2], .12); gone = gone & ~(m | G["patch"]); I = ((X - G["lo"]) / h).astype(np.int32) + 1; n = np.maximum(n, I.max(0) + 2); occ = np.zeros(n, bool)
    occ[tuple(I[~gone].T)] = True; full = occ[1:-1, 1:-1, 1:-1] & occ[2:, 1:-1, 1:-1] & occ[:-2, 1:-1, 1:-1] & occ[1:-1, 2:, 1:-1] & occ[1:-1, :-2, 1:-1] & occ[1:-1, 1:-1, 2:] & occ[1:-1, 1:-1, :-2]; inner = np.zeros(n, bool); inner[1:-1, 1:-1, 1:-1] = full; keep = np.flatnonzero(~gone & ~inner[tuple(I.T)] & ((G["home"][:, 2] < -.7) | (np.linalg.norm(X - G["home"], axis=1) > .45)))      # the crust lies whole until it moves
    c = view(t); eye = c[:3]; d = c[3:6] - eye; d /= np.linalg.norm(d); r = np.cross(d, (0, 0, 1)); r /= np.linalg.norm(r); u = np.cross(r, d); p = X[keep] - eye; z = p @ d; x, y = (p @ r) / np.maximum(z, .1) * c[6] / 36 - 0, (p @ u) / np.maximum(z, .1) * c[6] / 36 - c[7]; seen = (z > .3) & (abs(x) < .53) & (abs(y) < .31); D = np.maximum(z, 4)
    few = np.interp(D, [15, 40, 90, 220], [KIDS, 20, 13, 9]).astype(np.float32); few[~seen] = 1.0; cell = ((x + .53) * 640).astype(np.int64) * 4096 + ((y + .31) * 640).astype(np.int64); cell[~seen] = -1 - np.flatnonzero(~seen); cover = few * (.095 / np.sqrt(np.maximum(few, 4) / 4) * c[6] / 36 * 640 / D) ** 2 * 3.1; k = np.lexsort((z, cell)); a = np.cumsum(cover[k], dtype=np.float64) - cover[k]; first = np.r_[True, cell[k][1:] != cell[k][:-1]]; a -= np.repeat(a[first], np.diff(np.r_[np.flatnonzero(first), len(k)])); few[k[a > 5]] = 1.0      # what lies behind five layers of grains needs no small grains
    loose = np.clip(1.1 - f["rho"][keep] * .01, 0, 1).astype(np.float32); base = (.105 / np.sqrt(np.maximum(few, 4) / 4)).astype(np.float32); spread = (h * (.30 + 1.3 * loose ** 2 + 2.2 * np.clip(1 - f["rho"][keep] / 9, 0, 1))).astype(np.float32)
    slot = (keep * 40503 >> 7) & 65535; P, R, V, T = [(X[keep] + G["off"][slot, -1] * spread[:, None]).astype(np.float32)], [(.105 - .045 * loose).astype(np.float32)], [v[keep]], [G["tone"][keep]]      # without the random step a stretched sheet of earth shows the grid of the simulation
    for j in range(KIDS):
        w = np.clip(few - j, 0, 1); k = np.flatnonzero(w > .02) if j else np.flatnonzero(seen); g = G["grain"][slot[k], j]; o = G["off"][slot[k], j] * spread[k, None]; P.append(P[0][k] + o); R.append(base[k] * g * .62 * np.sqrt(w[k])); V.append(v[keep[k]]); T.append(np.clip(T[0][k] + .25 * (G["off"][slot[k], j, 0] * .5), 0, 1))
    P, R, V, T = map(np.concatenate, (P, R, V, T))
    if V2: R = (R * np.clip(np.linalg.norm(P - eye, axis=1) / 40, .4, 1)).astype(np.float32)      # near the lens a grain of the far views is a ball
    o = G["cloud"]; old = o.data; pc = bpy.data.pointclouds.new("soil"); pc.resize(len(P)); pc.points.foreach_set("co", P.ravel()); pc.points.foreach_set("radius", R); a = pc.attributes.new("velocity", "FLOAT_VECTOR", "POINT"); a.data.foreach_set("vector", V.ravel()); a = pc.attributes.new("tone", "FLOAT", "POINT"); a.data.foreach_set("value", T); pc.materials.append(G["soil"]); o.data = pc; bpy.data.pointclouds.remove(old)
    w = G["who"]; show = ~gone[w] & ~inner[tuple(I[w].T)] & (np.linalg.norm(X[w] - G["home"][w], axis=1) > 1.1); at = [G["lo"] + q["x"][w] * G["step"] for q in (f, f0, f1)]; s = G["clods"]; q = []
    for a in at[1:]: far = np.abs(a - at[0]).max(1) > 9; a[far] = at[0][far]      # a lump that leaves the box is put away under the floor: no streak in the blur
    for a in at: roll = np.linalg.norm(a - G["home"][w], axis=1) * 1.7; q.append(np.c_[np.cos(roll / 2), G["axis"] * np.sin(roll / 2)[:, None]])
    away = np.where(show[:, None], 0, np.array([0, 0, -900.0])); s.place(at[0] + away, q[0], at[1] + away, q[1], at[2] + away, q[2]); return len(P), int(show.sum())


# ---------------------------------------------------------------- the plain
def build_plain(col):
    """soil in the cracks, the pit under the letters, the plain to an empty horizon"""
    def axis(a, b, step, far, n): u = np.arange(1, n + 1) / n; g = (far * u ** 4 + 40 * u); return np.r_[a - g[::-1], np.arange(a, b, step), b + g]
    x, y = np.meshgrid(axis(-172, 172, .55, 6500, 170), axis(-232, 102, .55, 6500, 170)); far = np.hypot(x, y); p = pit(x, y); near = np.clip(np.minimum(np.minimum(172 - abs(x), y + 232), 102 - y) / 8, 0, 1); z = -np.maximum(p, .62 * near) + .16 * (fbm(x / 1.1, y / 1.1, 0 * x, 4, 5) - .5)
    z = z + smooth(260, 900, far) * 9 * (fbm(x / 160, y / 160, 0 * x, 4, 61) - .5)
    P = np.stack([x, y, z], -1); nv, nu = x.shape; i = np.arange((nv - 1) * nu).reshape(nv - 1, nu)[:, :-1]; o = mesh_obj(col, "plain", P.reshape(-1, 3), np.stack([i, i + 1, i + nu + 1, i + nu], -1).reshape(-1, 4), earth("plain", "plain"), True); a = o.data.attributes.new("rest", "FLOAT_VECTOR", "POINT"); a.data.foreach_set("vector", P.astype(np.float32).ravel())


def build_pebbles(col):
    """small stones on the plates, most of them near the way of the camera"""
    r = np.random.default_rng(12); n = 5200; k = n * 2 // 3; x = np.r_[r.normal(-10, 16, k), r.uniform(-150, 150, n - k)]; y = np.r_[r.uniform(-122, -26, k), r.uniform(-222, 90, n - k)]; ok = pit(x, y) < .05; x, y = x[ok], y[ok]; s = .012 + .20 * r.random(len(x)) ** 11; s = np.where(np.hypot(x + 16, y + 42) < 9, np.minimum(s, .10), s); kinds = []
    for j in range(10): e = np.random.default_rng(300 + j).normal(size=(12, 3)); e /= np.linalg.norm(e, axis=1)[:, None]; kinds.append(boulder(e, np.random.default_rng(j).uniform(.55, 1.0, 12), 2, np.full(3, 7.0 * j), .8, j))
    yaw = r.uniform(0, np.pi, len(x)); q = np.c_[np.cos(yaw), r.normal(0, .13, (len(x), 2)), np.sin(yaw)]; q /= np.linalg.norm(q, axis=1)[:, None]; P, F, w = join([(kinds[a][0] * b * (1.0, .8, .42), kinds[a][1]) for a, b in zip(r.integers(0, 10, len(x)), s)]); P = turn(q[w], P); M = np.c_[x, y, s * .22 + .01]; G["pebbles"] = Swarm(col, "pebbles", P + M[w], F, w, P * 3 + M[w], earth("pebbles", "clod"), 24); G["pebbles"].P = P.astype(np.float32); a = r.normal(size=(len(x), 3)); G["hop"] = M, a / np.linalg.norm(a, axis=1)[:, None], r.random((len(x), len(JOLT))) ** 2 * np.exp(-np.maximum(-y - 26, 0) / 55)[:, None] * np.clip(.05 / s, .15, 1.3)[:, None]


JOLT = ((.92, 1.2), (1.33, 1.5), (1.92, 2.0), (2.42, 2.4), (2.75, 1.6), (3.1, 2.4), (3.45, 1.8), (3.86, 6.5), (4.25, 3.0))      # the bumps of the sound: time, speed upwards


if V2: JOLT = ((.92, 1.2), (1.33, 2.4), (1.92, 2.0), (2.42, 2.4), (3.1, 2.6), (3.55, 6.0), (3.9, 3.5), (4.17, 2.5), (4.65, 1.6), (5.55, 2.0))


def hop(t):
    """the small stones on the plain jump at every bump: place and turn at the time t"""
    M, a, k = G["hop"]; z = 0; w = 0
    for i, (h, v) in enumerate(JOLT): u = v * k[:, i]; q = np.clip(t - h, 0, u / 6.25); z = np.maximum(z, u * q - 6.25 * q * q); w = w + q * 9
    return M + np.c_[0 * z, 0 * z, z], np.c_[np.cos(w / 2), a * np.sin(w / 2)[:, None]]


# ---------------------------------------------------------------- materials
def haze(n, color):
    """far things fade into the bright air"""
    d = n("CameraData").outputs["View Distance"]; k = n.math("SUBTRACT", 1.0, n.math("EXPONENT", n.math("DIVIDE", n.math("MAXIMUM", n.math("SUBTRACT", d, 240.0), 0.0), -1500.0))); return k, n("Emission", {"Color": (*HAZE, 1), "Strength": 1.0}).outputs[0]


def outside(n, at):
    """1 past the plate field, 0 on it. The round dark middle of the plain showed as an arc in the high views of the second take"""
    M = n.math; s = n("SeparateXYZ", {0: at}).outputs; return n.ramp(M("MAXIMUM", M("SUBTRACT", M("ABSOLUTE", s[0]), 168.0), M("MAXIMUM", M("SUBTRACT", s[1], 98.0), M("SUBTRACT", -228.0, s[1]))), 0, 6)


def earth(name, kind):
    """dry earth from photographs. Every body keeps its own place in the photograph (attribute rest)"""
    m, n = material(name); M = n.math; at = n("Attribute", attribute_name="rest").outputs["Vector"]; geo = n("NewGeometry")
    if kind == "soil":                                          # grains: too small for a photograph
        t = n("Attribute", attribute_name="tone").outputs["Fac"]; col = n.mix(t, (.085, .060, .043, 1), (.32, .25, .18, 1)); p = n("BsdfPrincipled", {"Base Color": col, "Roughness": .95, "Specular IOR Level": .15}); n("OutputMaterial", {"Surface": p.outputs[0]}); return m
    A = scan.surface(n, "forest_ground_05", 3.2, at, (2.35, 2.2, 2.0), .55); B = scan.surface(n, "rock_face_03", 4.5, at, (1.6, 1.38, 1.16), .6); k = n.ramp(n.noise(at, .13, 5, .62), .46, .62); depth = n("SeparateXYZ", {0: at}).outputs[2]
    if kind in ("rock", "clod"): k = n.ramp(n.noise(at, .3, 4, .6), .30, .5)
    col = n.mix(k, A[0], B[0]); high = n("Mix", {0: k, 2: A[2], 3: B[2]}).outputs[0]; tone = n("MapRange", {0: n.noise(at, .06, 5, .6), 1: .3, 2: .7, 3: .72, 4: 1.25}).outputs[0]; tone = M("MULTIPLY", tone, n("MapRange", {0: high, 1: .25, 2: .75, 3: .55, 4: 1.3}).outputs[0]); fine = n.noise(at, 6.0, 8, .72); bump, dist = high, .05
    if kind in ("plate", "plain"):                                # small cracks in the skin of the clay
        w = n("VectorMath", {0: at, 1: n("VectorMath", {0: n("TexNoise", {"Vector": at, "Scale": 1.7, "Detail": 4.0}).outputs["Color"], "Scale": .55}, operation="SCALE").outputs[0]}).outputs[0]
        def crack(s, a, b): return n.ramp(n("TexVoronoi", {"Vector": w, "Scale": s}, feature="DISTANCE_TO_EDGE", voronoi_dimensions="2D").outputs["Distance"], a, b)
        thin = M("MAXIMUM", crack(1.15, 0, .028), M("SUBTRACT", 1.0, n.ramp(n.noise(at, .35, 3, .5), .42, .54))); hair = M("MAXIMUM", crack(4.2, 0, .035), M("SUBTRACT", 1.0, n.ramp(n.noise(at, .8, 3, .5), .48, .6))); gap = M("MULTIPLY", thin, n("MapRange", {0: hair, 3: .6, 4: 1.0}).outputs[0])
        if kind == "plain": big = crack(.30, 0, .03); far = n.ramp(n("VectorMath", {0: at}, operation="LENGTH").outputs["Value"], 235, 260) if not V2 else outside(n, at); gap = M("MULTIPLY", gap, n("MapRange", {0: M("MAXIMUM", big, M("SUBTRACT", 1.0, far)), 3: .25, 4: 1.0}).outputs[0]); tone = M("MULTIPLY", tone, n("MapRange", {0: far, 3: .45, 4: 1.0}).outputs[0])
        if V2: wide = M("MULTIPLY", n.ramp(n("CameraData").outputs["View Distance"], 60, 130), M("SUBTRACT", 1.0, crack(.11, .012, .05))); tone = M("MULTIPLY", tone, n("MapRange", {0: wide, 3: 1.0, 4: .45}).outputs[0])
        bump = M("ADD", M("MULTIPLY", high, .5), M("MULTIPLY", gap, .9)); tone = M("MULTIPLY", tone, n("MapRange", {0: gap, 3: .35, 4: 1.0}).outputs[0])
        if kind == "plate": tone = M("MULTIPLY", tone, n("MapRange", {0: depth, 1: -.45, 2: -.04, 3: .42, 4: 1.0}).outputs[0])      # damp and dark below
    else:                                                        # broken stone keeps earth in its hollows and dust on top
        up = n("SeparateXYZ", {0: geo.outputs["Normal"]}).outputs[2]; dust = n.ramp(M("ADD", up, M("MULTIPLY", M("SUBTRACT", n.noise(at, .9, 5, .65), .5), 1.4)), .45, 1.0); col = n.mix(M("MULTIPLY", dust, .7), col, (.29, .20, .13, 1)); tone = M("MULTIPLY", tone, n("MapRange", {0: n.noise(at, .55, 5, .6), 1: .3, 2: .7, 3: .6, 4: 1.15}).outputs[0]); dist = .09
    col = n("VectorMath", {0: col, "Scale": tone}, operation="SCALE").outputs[0]; b = n("Bump", {"Height": bump, "Strength": 1.0, "Distance": dist}); b = n("Bump", {"Height": fine, "Strength": .5, "Distance": .025, "Normal": b.outputs[0]})
    p = n("BsdfPrincipled", {"Base Color": col, "Roughness": .92, "Specular IOR Level": .22, "Normal": b.outputs[0]}).outputs[0]
    if kind == "plain": k, e = haze(n, HAZE); p = n("MixShader", {0: k, 1: p, 2: e}).outputs[0]
    n("OutputMaterial", {"Surface": p}); return m


def grime(n, pos, low, seed):
    """earth that sticks to a thing which came out of the ground: much in the corners and at the foot, runs down in streaks. low = height above the ground of its foot (socket)"""
    M = n.math; geo = n("NewGeometry"); spot = n.noise(pos, .16, 7, .66); run = n.noise(pos, 1.0, 5, .62, stretch=(1.1, 1.1, .07)); fine = n.noise(pos, 2.6, 6, .7); up = n("SeparateXYZ", {0: geo.outputs["Normal"]}).outputs[2]; hollow = n.ramp(n("AmbientOcclusion", {"Distance": 2.5}, samples=4).outputs["AO"], .95, .45)
    a = M("ADD", M("MULTIPLY", spot, .85), M("MULTIPLY", run, .55)); a = M("ADD", a, M("MULTIPLY", M("SUBTRACT", fine, .5), .55)); a = M("ADD", a, M("MULTIPLY", low, .55)); a = M("ADD", a, M("MULTIPLY", n.ramp(up, .3, .9), .45)); return M("ADD", a, M("MULTIPLY", hollow, .22))


def steel():
    """heavy cast and ground steel, scratched by the stones, earth in the corners"""
    m, n = material("steel"); M = n.math; pos = n("TexCoord").outputs["Object"]; z = n("SeparateXYZ", {0: pos}).outputs[2]; low = n.ramp(M("ADD", M("ADD", z, M("MULTIPLY", M("SUBTRACT", n("ObjectInfo").outputs["Random"], .5), 7.0)), M("MULTIPLY", M("SUBTRACT", n.noise(pos, .13, 6, .7), .5), 20.0)), 4.5, -2.5) if V2 else n.ramp(z, 9.0, 0.0); g = grime(n, pos, low, 1); dirt = n.ramp(g, .86, 1.06); film = n.ramp(g, .60, 1.05)
    brush = n.noise(pos, 1.0, 5, .7, stretch=(.5, 5.0, 26.0)); s1 = n.ramp(n.noise(pos, 1.0, 3, .6, stretch=(3.2, 1.0, .10)), .68, .73); s2 = n.ramp(n.noise(n("Mapping", {"Vector": pos, "Rotation": (0, .5, 0)}).outputs[0], 1.0, 3, .6, stretch=(4.5, 1.0, .16)), .70, .745); scratch = M("MAXIMUM", s1, s2); pits = n.ramp(n.noise(pos, 3.5, 5, .6), .66, .72)
    rough = M("ADD", n("MapRange", {0: brush, 1: .3, 2: .7, 3: .30, 4: .44}).outputs[0], M("ADD", M("MULTIPLY", film, .22), M("MULTIPLY", scratch, .12))); col = n.mix(film, (.70, .70, .69, 1), (.42, .36, .30, 1)); col = n.mix(M("MULTIPLY", pits, .7), col, (.13, .10, .08, 1))
    if V2:      # from 4.2 the flat fronts mirror a sky of dark and bright bands: steel, not plaster
        G["env"] = n("Value"); s = n("SeparateXYZ", {0: pos}).outputs; u = M("ADD", M("ADD", M("MULTIPLY", s[2], .34), M("MULTIPLY", s[0], .085)), M("MULTIPLY", n.noise(pos, .09, 3, .55, stretch=(.5, 1.0, 3.0)), 3.5)); band = n("MapRange", {0: M("SINE", u), 1: -.85, 2: .85, 3: .24, 4: 1.05}).outputs[0]; band = M("MULTIPLY", band, n("MapRange", {0: brush, 1: .3, 2: .7, 3: .8, 4: 1.15}).outputs[0]); col = n("VectorMath", {0: col, "Scale": M("ADD", 1.0, M("MULTIPLY", M("SUBTRACT", band, 1.0), G["env"].outputs[0]))}, operation="SCALE").outputs[0]
    b = n("Bump", {"Height": n.noise(pos, .10, 3, .5), "Strength": .35, "Distance": .5}); b = n("Bump", {"Height": M("SUBTRACT", M("MULTIPLY", brush, .15), M("ADD", scratch, pits)), "Strength": .35, "Distance": .02, "Normal": b.outputs[0]}); p = n("BsdfPrincipled", {"Base Color": col, "Metallic": 1.0, "Roughness": rough, "Normal": b.outputs[0]})
    n("OutputMaterial", {"Surface": crusted(n, pos, dirt, p)}); return m


def crusted(n, pos, dirt, p):
    """a crust of dry earth over the clean surface p"""
    A = scan.surface(n, "forest_ground_05", 2.4, pos, (1.7, 1.5, 1.3), .55); b = n("Bump", {"Height": n.math("ADD", A[2], n.math("MULTIPLY", dirt, 1.4)), "Strength": 1.0, "Distance": .09}); e = n("BsdfPrincipled", {"Base Color": A[0], "Roughness": .95, "Specular IOR Level": .15, "Normal": b.outputs[0]}); return n("MixShader", {0: dirt, 1: p.outputs[0], 2: e.outputs[0]}).outputs[0]


WAVE = [100.0, 5.0, 0.0, 0.0]                                    # length and height of the wave in the ribbons (metres), its place in the gold and the red one


def enamel(name, color):
    """thick gloss paint on steel plate, dust on it, chips at the edges"""
    m, n = material(name); M = n.math; pos = n("TexCoord").outputs["Object"]; g = grime(n, pos, 0.0, 2); film = n.ramp(g, .50, 1.0); dirt = n.ramp(g, .95, 1.10); chip = n.ramp(M("ADD", n.noise(pos, .8, 6, .7), M("MULTIPLY", n.ramp(n("AmbientOcclusion", {"Distance": .8}, samples=4, inside=True).outputs["AO"], .9, .5), .22)), .80, .82)
    along = n("VectorMath", {0: pos, 1: (.72, 0, .69)}, operation="DOT_PRODUCT").outputs["Value"]; wave = M("SINE", M("ADD", M("MULTIPLY", along, 2 * math.pi / WAVE[0]), WAVE[2 if name == "gold" else 3])); b = n("Bump", {"Height": wave, "Strength": 1.0, "Distance": WAVE[1]}); b = n("Bump", {"Height": n.noise(pos, .07, 2, .5), "Strength": .25, "Distance": 1.2, "Normal": b.outputs[0]}); b = n("Bump", {"Height": M("MULTIPLY", chip, -1.0), "Strength": .8, "Distance": .06, "Normal": b.outputs[0]});      # the light sees a ribbon that waves in the wind
    col = n.mix(M("MULTIPLY", film, .34), (*color, 1), (.22, .155, .105, 1)); col = n.mix(chip, col, (.20, .185, .17, 1))
    p = n("BsdfPrincipled", {"Base Color": col, "Roughness": M("ADD", n("MapRange", {0: n.noise(pos, 1.0, 5, .7, stretch=(.4, 3.0, 9.0)), 1: .3, 2: .7, 3: .24, 4: .40}).outputs[0], M("MULTIPLY", film, .3)), "Coat Weight": M("SUBTRACT", 1.0, M("MAXIMUM", film, chip)), "Coat Roughness": .10, "Metallic": .78, "Normal": b.outputs[0]}); n("OutputMaterial", {"Surface": crusted(n, pos, dirt, p)}); return m


# ---------------------------------------------------------------- letters, ribbons
def build_sign(col):
    from mathutils import Matrix
    L, sign = outlines(); mat = steel(); out = []
    if V2: k1 = L["K"][0]; k1[2] = 167.4, 1242.0; k1[8] = 153.3, 1280.0      # the traced arm and leg join the stem in the wrong order (the outline crossed itself: the odd triangle)
    for k, rings in L.items():
        P =[np.column_stack([(r[:, 0] - 642.5) * S, (1372 - r[:, 1]) * S]) for r in rings]
        for p in P: p[p[:, 1] < .03, 1] = -5.0                       # the feet go on into the ground
        out.append((cut if V2 else solid)("letter_" + k, P, DEEP, .42, mat))
    for r, name, c in zip(sign, ("gold", "red"), ((.62, .27, .004), (.46, .007, .005))): p = np.column_stack([(r[:, 0] - 642.5) * S * GROW, EYE[2] + ((1372 - r[:, 1]) * S - EYE[2]) * GROW]); me = solid("ribbon_" + name, [p], THICK, 2.0, enamel(name, c)); me.transform(Matrix.Translation((0, BACK, 0))); out.append(me)
    c = bpy.data.curves.new("mark", "FONT"); c.body = "\u00ae"; c.extrude = 1.2; c.bevel_depth = .07; o = bpy.data.objects.new("mark", c); me = bpy.data.meshes.new_from_object(o); bpy.data.objects.remove(o); q = np.array([v.co for v in me.vertices]); a, b = q.min(0), q.max(0); k = 8.7 / (b[1] - a[1])      # the small R in a ring, on the ground beside the word
    me.transform(Matrix(((k, 0, 0, 63.1 - k * (a[0] + b[0]) / 2), (0, 0, -1, 1.3), (0, k, 0, 4.73 - k * (a[1] + b[1]) / 2), (0, 0, 0, 1)))); me.name = "letter_mark"; me.materials.clear(); me.materials.append(mat); out.append(me)
    if V2: me.transform(Matrix.Translation((0, 0, -500)))      # the movie shows the small R only on the flat card
    if V2: G["ribbons"] = out[6:8]
    T = np.arange(-2, int(END * FPS) + 4); z = lift(np.clip(T, 0, None) / FPS); z = np.c_[z, z[:, 5]]
    for i, me in enumerate(out):
        o = bpy.data.objects.new(me.name, me); col.objects.link(o)
        if V2 and i in (6, 7): G.setdefault("fly", []).append(o); continue
        for n, h in zip(T, z[:, i]): o.location = (0, 0, h); o.keyframe_insert("location", index=2, frame=int(n))
        for c in curves(o.animation_data.action):
            for p in c.keyframe_points: p.interpolation = "LINEAR"


def cut(name, rings, deep, bevel, mat):
    """a letter as a mesh with a real bevel. The curve offset of logo.solid folds over in a sharp inner corner (the dark triangle in the K)"""
    import bmesh
    bm = bmesh.new()
    for r in rings:
        v = [bm.verts.new((x, 0, z)) for x, z in r]; [bm.edges.new((v[i - 1], v[i])) for i in range(len(v))]
    bmesh.ops.triangle_fill(bm, use_beauty=True, use_dissolve=True, edges=bm.edges[:], normal=(0, -1, 0))
    bm.normal_update(); up = bmesh.ops.extrude_face_region(bm, geom=bm.faces[:])["geom"]; bmesh.ops.translate(bm, verts=[v for v in up if isinstance(v, bmesh.types.BMVert)], vec=(0, deep, 0)); bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bmesh.ops.bevel(bm, geom=[e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(35)], offset=bevel * .8, segments=4, profile=.5, affect="EDGES", clamp_overlap=True)
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free(); me.materials.append(mat); me.update(); me.polygons.foreach_set("use_smooth", np.array([abs(p.normal.y) < .999 for p in me.polygons])); me.set_sharp_from_angle(angle=math.radians(35)); me.update(); return me      # the flat front is flat: smooth shading drew its triangles (a facet in the K)


def fly(t):
    """second take: the two ribbons as one sign that comes from behind the word"""
    from mathutils import Matrix
    from burst_set import sign
    P = np.concatenate([np.array([v.co for v in o.data.vertices]) for o in G["fly"]]); lo, hi = P.min(0), P.max(0); mid = (lo + hi) / 2; s = sign(t)
    for o in G["fly"]:
        o.hide_render = s is None; o.visible_shadow = False
        if s is not None:
            at, h, R = s; k = h / (hi[2] - lo[2]); o.matrix_world = Matrix.Translation(at) @ Matrix(R.tolist()).to_4x4() @ Matrix.Scale(k, 4) @ Matrix.Translation(-mid)


def curves(action):
    """Blender 5 keeps the curves of an action in layers"""
    if getattr(action, "fcurves", None): return action.fcurves
    return [c for l in action.layers for s in l.strips for b in s.channelbags for c in b.fcurves]


# ---------------------------------------------------------------- sky, sun, dust
def build_light(col):
    """a dark storm sky from a photograph; the low sun comes under the clouds from the left"""
    w = bpy.data.worlds.new("burst"); bpy.context.scene.world = w; w.use_nodes = True; n = Nodes(w.node_tree); M = n.math; d = n("VectorMath", {0: n("TexCoord").outputs["Generated"]}, operation="NORMALIZE").outputs[0]; up = n("SeparateXYZ", {0: d}).outputs[2]
    e = n("TexEnvironment", {"Vector": n("Mapping", {"Vector": d, "Rotation": (0, 0, math.radians(G.get("spin", 190)))}, vector_type="POINT").outputs[0]}); e.image = scan.image(os.path.join(HERE, "cache", "film_overcast_m.exr" if scan.HALF else "film_overcast.exr"), True); e.image.colorspace_settings.name = "Linear Rec.709"
    g = n("RGBToBW", {0: e.outputs[0]}).outputs[0]; k = n("MapRange", {0: g, 1: .036, 2: .112, 3: 0.0, 4: 1.0}).outputs[0]; k = M("POWER", M("MAXIMUM", k, 0.0), 1.5); c = n.mix(M("MINIMUM", k, 1.0), (.012, .016, .024, 1), (.215, .24, .285, 1)); side = n("VectorMath", {0: d, 1: tuple(float(q) for q in SUN)}, operation="DOT_PRODUCT").outputs["Value"]
    clear = M("MULTIPLY", n.ramp(side, .22, .97), n("MapRange", {0: up, 1: 0.0, 2: .8, 3: 1.0, 4: .35}).outputs[0]); c = n.mix(clear, c, (1.75, 1.18, .72, 1)); gap = n.ramp(n("VectorMath", {0: d, 1: tuple(float(q) for q in BACKSUN)}, operation="DOT_PRODUCT").outputs["Value"], .90, .998); c = n.mix(gap, c, n.mix(M("MINIMUM", k, 1.0), (.55, .38, .24, 1), (1.7, 1.2, .74, 1)))      # where the sun comes from the sky is open and bright: the steel shows it
    band = M("MULTIPLY", n.ramp(up, .13, .0), .85); c = n.mix(M("MULTIPLY", band, M("SUBTRACT", 1.0, clear)), c, (*HAZE, 1)); G["flash"] = n("Value"); near = M("POWER", M("MAXIMUM", n("VectorMath", {0: d, 1: (.33, .92, .20)}, operation="DOT_PRODUCT").outputs["Value"], 0.0), 14.0); glow = M("MULTIPLY", M("MULTIPLY", G["flash"].outputs[0], near), n("MapRange", {0: g, 1: .036, 2: .112, 3: .25, 4: 2.4}).outputs[0]); c = n("VectorMath", {0: c, 1: n("VectorMath", {0: (.62, .74, 1.0), "Scale": glow}, operation="SCALE").outputs[0]}).outputs[0]      # lightning inside the clouds behind the word
    n("OutputWorld", {"Surface": n("Background", {"Color": c, "Strength": 1.0}).outputs[0]})
    from mathutils import Vector
    if V2:                                                      # 4.2: the low sun breaks through the dust right behind the word
        G["burst"] = n("Value"); w_out = w.node_tree.nodes; bg = next(q for q in w_out if q.type == "BACKGROUND"); at = n("VectorMath", {0: d, 1: (.07, .995, .07)}, operation="DOT_PRODUCT").outputs["Value"]; at = M("MAXIMUM", at, 0.0)
        g2 = M("ADD", M("MULTIPLY", M("POWER", at, 900.0), 14.0), M("MULTIPLY", M("POWER", at, 40.0), 1.4)); add = n("VectorMath", {0: (1.0, .70, .38), "Scale": M("MULTIPLY", g2, G["burst"].outputs[0])}, operation="SCALE").outputs[0]
        w.node_tree.links.new(n("VectorMath", {0: c, 1: add}).outputs[0], bg.inputs["Color"])
    s = bpy.data.lights.new("sun", "SUN"); s.energy = 7.0; s.color = (1.0, .81, .60); s.angle = math.radians(1.2); o = bpy.data.objects.new("sun", s); col.objects.link(o); o.rotation_euler = Vector(SUN).to_track_quat("Z", "Y").to_euler()
    b = bpy.data.lights.new("back", "SUN"); b.color = (1.0, .76, .50); b.angle = math.radians(1.6); o = bpy.data.objects.new("back", b); col.objects.link(o); o.rotation_euler = Vector(BACKSUN).to_track_quat("Z", "Y").to_euler(); G["back"] = b
    b = bpy.data.lights.new("bolt", "SUN"); b.color = (.62, .76, 1.0); b.angle = math.radians(9); o = bpy.data.objects.new("bolt", b); col.objects.link(o); o.rotation_euler = Vector((.45, .85, .55)).to_track_quat("Z", "Y").to_euler(); G["bolt"] = b
    if V2: b = bpy.data.lights.new("fill", "SUN"); b.color = (.80, .84, 1.0); b.angle = math.radians(20); b.energy = 0; o = bpy.data.objects.new("fill", b); col.objects.link(o); o.rotation_euler = Vector((-.55, -.75, .35)).to_track_quat("Z", "Y").to_euler(); G["fill"] = b
    a = bpy.data.lights.new("glint", "AREA"); a.shape = "RECTANGLE"; a.size = 34; a.size_y = 260; a.color = (1.0, .90, .76); o = bpy.data.objects.new("glint", a); col.objects.link(o); o.rotation_euler = Vector((0, -1, 0)).to_track_quat("Z", "Y").to_euler(); G["glint"] = o      # a bright strip behind the camera that only the metal shows
    for k in ("visible_camera", "visible_diffuse", "visible_volume_scatter", "visible_shadow"): setattr(o, k, False)
    a = bpy.data.lights.new("word", "AREA"); a.shape = "RECTANGLE"; a.size = 230; a.size_y = 90; a.color = (1.0, .95, .88); o = bpy.data.objects.new("word", a); col.objects.link(o); o.location = (-70, -262, 42); o.rotation_euler = Vector((-.12, -1, .12)).to_track_quat("Z", "Y").to_euler(); o.visible_camera = o.visible_volume_scatter = False; G["word"] = a      # the sun comes through for the steel letters only
    c = bpy.data.lights.new("card", "AREA"); c.shape = "RECTANGLE"; c.size = 330; c.size_y = 130; c.color = (1.0, .93, .84); c.energy = 1.2e5; k = bpy.data.objects.new("card", c); col.objects.link(k); k.location = (-330, -330, 190); k.rotation_euler = Vector((-.62, -.68, .30)).to_track_quat("Z", "Y").to_euler(); k.visible_camera = k.visible_volume_scatter = k.visible_shadow = False      # the bright sky on the left that the ribbons show
    for lamp, name, start in ((o, "word", "letter_"), (k, "ribbons", "ribbon_")): only = bpy.data.collections.get(name) or bpy.data.collections.new(name); [only.objects.link(q) for q in col.objects if q.name.startswith(start) and q.name not in only.objects]; lamp.light_linking.receiver_collection = only


def flash(t):
    """lightning in the clouds with the hits of the sound"""
    return sum(k * math.exp(-(t - h) / .075) for h, k in (((1.33, .30), (2.42, .35), (3.10, .5), (3.55, .9), (3.9, .7), (4.65, .35), (5.55, 1.0)) if V2 else ((1.32, .30), (1.40, .22), (2.42, .35), (3.86, .8), (3.99, 1.0), (5.22, .55), (5.60, 1.0), (5.74, .7))) if t >= h - 1e-6)


def build_dust(col):
    m, n = material("dust"); d = n("Attribute", attribute_name="density").outputs["Fac"]; G["thick"] = n("Value"); G["thick"].outputs[0].default_value = 1.0; M = n.math; dens = M("MULTIPLY", d, G["thick"].outputs[0])
    if V2:      # unequal puffs behind the word; less of the near dust over the feet on the right at 4.0
        G["vary"], G["near"] = n("Value"), n("Value"); at = n("NewGeometry").outputs["Position"]; s = n("SeparateXYZ", {0: at}).outputs; k = M("MINIMUM", M("MAXIMUM", M("MULTIPLY", M("SUBTRACT", n.noise(at, .055, 3, .55, stretch=(1.0, .35, .45)), .45), 9.0), 0.08), 2.4); dens = M("MULTIPLY", dens, M("ADD", 1.0, M("MULTIPLY", M("SUBTRACT", k, 1.0), G["vary"].outputs[0])))
        right = M("MULTIPLY", n.ramp(s[0], -2.0, 14.0), n.ramp(s[1], 0.0, -10.0)); dens = M("MULTIPLY", dens, M("SUBTRACT", 1.0, M("MULTIPLY", right, G["near"].outputs[0])))
    n("OutputMaterial", {"Volume": n("VolumePrincipled", {"Color": (.82, .71, .585, 1), "Density": dens, "Density Attribute": "", "Anisotropy": .45}).outputs[0]})
    v = bpy.data.volumes.new("dust"); v.materials.append(m); o = bpy.data.objects.new("dust", v); col.objects.link(o); G["dust"] = v


# ---------------------------------------------------------------- the module for scene.py
def build(col, shot):
    d = np.load(os.path.join(SRC, "rest.npz")); d = {k: d[k] for k in d.files}; a = build_plates(col, d); b = build_rocks(col, d); c = build_soil(col, d); build_plain(col); build_pebbles(col); build_sign(col); build_light(col); build_dust(col); print("NOTE plates", a, "rocks", b, "loose points, clods", c, "| points of meshes, million", round(sum(len(o.data.vertices) for o in col.objects if o.type == "MESH") / 1e6, 1))


def frame(n): return dict(np.load(os.path.join(SRC, f"f{min(max(n, 0), int(END * FPS)):04d}.npz")))


EXPOSURE = (.35, .0)                                            # before and after the cut


def d_rest():
    d = np.load(os.path.join(SRC, "rest.npz")); return d["Xc"], d["plate"]


def rest(d):
    """the poses from 4.25 on: which bodies are laid (place, turn) and which are left out"""
    from burst2_set import pose, ridge, FOCAL
    Xc, pl = d; n = len(Xc); r = np.random.default_rng(8); m = ridge(Xc[:, 0], Xc[:, 1]); M = Xc.copy(); a = r.uniform(0, 2 * np.pi, n); w = r.uniform(0, .07, n) * (pl >= 0); Q = np.c_[np.cos(w / 2), np.cos(a) * np.sin(w / 2), np.sin(a) * np.sin(w / 2), 0 * a]
    stone = (pl < 0) & (Xc[:, 1] < -3) & (Xc[:, 1] > -38) & (abs(Xc[:, 0]) < 78) & (r.random(n) < .08); M[stone, 2] = r.uniform(.1, .9, stone.sum()); m = m | stone      # single stones that came to rest beside and in front of the word
    hide = np.zeros(n, bool)
    for i in (102, 108, 115, 122, 130, 138): hide |= frame(i)["c"][:, 2] > 3
    for tv, i in ((4.4, 106), (4.8, 115), (5.35, 128)):      # in front of the letters in the picture
        eye, l, up = pose(tv); rt = np.cross(l, up); c = np.where(m[:, None], M, frame(i)["c"])
        def px(p): q = p - eye; z = q @ l; return FOCAL * (q @ rt) / z, -FOCAL * (q @ up) / z
        u, v = px(c); feet = px(np.array([[0, 0, 1.5]]))[1][0]; left, right = px(np.array([[-62, 0, 10], [62, 0, 10]]))[0]
        hide |= (c[:, 1] < 0) & (c[:, 2] > .8) & (u > left - 3) & (u < right + 3) & (v < feet)
    G.update(lay=m, layc=M, layq=Q, hide=hide & ~(m & ~stone)); print("NOTE laid flat", int(m.sum()), "single stones", int((stone & ~hide).sum()), "left out", int(hide.sum()))


def second(t):
    """what the second take sets over update"""
    from mathutils import Vector
    b = float(np.interp(t, [4.12, 4.22, 4.34, 4.45, 4.62], [0, 1.1, 1.5, .6, 0])); G["burst"].outputs[0].default_value = b; o = G["bolt"]
    if b > .01: o.color = (1.0, .66, .34); o.energy = 9 * b; o.angle = math.radians(2); d = (.07, .97, .22)
    else: o.color = (.62, .76, 1.0); o.angle = math.radians(9); d = (.45, .85, .55)
    for q in bpy.data.objects:
        if q.name == "bolt": q.rotation_euler = Vector(d).to_track_quat("Z", "Y").to_euler()
    bpy.context.scene.view_settings.exposure = float(np.interp(t, [1.4, 1.9, 2.8, 3.1, 3.7, 5.0], [.35, 1.0, 1.0, .3, .35, .05])); bpy.context.scene.render.motion_blur_shutter = float(np.interp(t, [1.4, 1.9, 2.8, 3.1, 3.6, 3.75, 4.15, 4.25], [.25, .06, .06, .25, .2, .07, .07, .12])); G["thick"].outputs[0].default_value = float(np.interp(t, [0, 1.3, 2.3, 2.9, 3.25, 3.6, 4.0, 4.6, 5.33], [1.2, 1.5, 1.1, .12, .18, .35, .14, .12, .14]))
    G["word"].energy = 2.6e5 * float(np.interp(t, [2.6, 3.2, 4.2, 4.4, 5.0], [.1, .4, .33, .10, .09])); fly(t)
    ramp = lambda a, b: float(np.interp(t, a, b)); G["env"].outputs[0].default_value = ramp([4.2, 4.4], [0, 1]); G["vary"].outputs[0].default_value = ramp([4.15, 4.35], [0, 1]); G["near"].outputs[0].default_value = ramp([3.5, 3.8, 4.15, 4.4, 5.35], [0, .85, .85, .65, .65]); G["fill"].energy = ramp([1.5, 1.75, 2.15, 2.35], [0, 2.4, 2.4, 0])


def update(t):
    n = min(round(t * FPS), int(END * FPS)); sc = bpy.context.scene; sc.render.fps = FPS; sc.view_settings.exposure = EXPOSURE[t >= CUT]; sc.render.motion_blur_shutter = (.25, .4)[t >= CUT]; G["thick"].outputs[0].default_value = float(np.interp(t, [2.3, 3.0, 3.9, 4.7, 6.0, 6.5, 7.5, 8.3], [1.3, 2.0, 2.0, 1.0, 1.0, .6, .3, .13])); G["flash"].outputs[0].default_value = flash(t); G["bolt"].energy = 7 * flash(t); G["back"].energy = float(np.interp(t, [0, 3.6, 5.2], [4, 5, 7])); u = (t - 6.5) / 1.5; G["word"].energy = 2.6e5 * float(np.interp(t, [2.2, 3.0, 4.74, 4.75, 5.6, 8.0], [.1, .6, .6, .2, .2, 1.0])); G["glint"].location = (-260 + 520 * u, -300, 60); G["glint"].data.energy = 4.0e5 if 0 < u < 1 else 0.0; cam = sc.camera.data; cam.shift_y = float(view(t)[7]) * 16 / 9; f, f0, f1 = frame(n), frame(n - 1), frame(n + 1); k = [q[a].astype(float) for q in (f, f0, f1) for a in ("c", "q")]
    if t >= CUT:                                                 # stones that would fly past the lens or land before it are left out of the last shot
        if "hide" not in G: G["hide"] = np.any([np.linalg.norm(np.load(os.path.join(SRC, f"f{i:04d}.npz"))["c"] - EYE, axis=1) < 45 for i in range(int(CUT * FPS), int(END * FPS) + 1, 5)], 0) | ((frame(200)["c"][:, 2] > 8) & (np.random.default_rng(6).random(len(k[0])) < .85))      # and most of those that still fly over the finished word
        for c in k[::2]: c[G["hide"], 2] = -999
    if V2:
        if t >= 4.25:                                            # in the flash of 4.2 - 4.45: the ridge lies flat again, what still flies or covers the word is left out, the rest stays
            if "hide" not in G: rest(d_rest())
            m, M, Q, hide = G["lay"], G["layc"], G["layq"], G["hide"]
            for c, q in zip(k[::2], k[1::2]): c[m] = M[m]; q[m] = Q[m]; c[hide, 2] = -999
        if t >= 1.75:                                            # a plate that would fill the picture round 2.6 s falls back into the ground before the camera reaches it
            for c in k[::2]: c[[i for i in (210, 84) if t < 4.25 or not G["lay"][i]], 2] -= 14 * min((t - 1.75) / .6, 1.0) ** 2      # (taken out at one stroke it popped in plain view); the numbers hold for the present simulation of cache/burst2
        for body, t0 in ((773, 3.0), (10, 3.55)):               # a beam-like plate lower right at 3.6, a log lower left at 4.0; present simulation only
            if t >= t0:
                for c in k[::2]: c[body, 2] -= 9 * (t < 4.25 or not G["lay"][body]) * min((t - t0) / .35, 1.0) ** 2
        if t >= 2.85:                                            # nothing sits on the lens
            eye = view(t)[:3]
            for c in k[::2]: d = np.linalg.norm(c - eye, axis=1); c[(d < 11) | ((t >= 2.95) & (d < 20) & (c[:, 1] < -6) & (c[:, 2] > .8)) | ((t >= 3.5) & (d < 26) & (c[:, 1] < -8) & (c[:, 2] > .8)) | ((t >= 3.75) & (c[:, 1] < -3) & (c[:, 2] > 3)), 2] = -999
    G["plates"].place(*k); G["rocks"].place(*k); e = 1 / FPS; [q[0].place(*heave(t, *q[1:]), *heave(t - e, *q[1:]), *heave(t + e, *q[1:])) for q in G["quake"]]; G["pebbles"].place(*hop(t), *hop(t - e), *hop(t + e)); a = soil(f, f0, f1, t); sc.frame_set(n)
    p = os.path.join(SRC, f"d{max(n - 1, 0):04d}.vdb"); v = G["dust"]      # burst_dust.py writes a file at the end of its frame, so file n - 1 is the air at time n
    if os.path.exists(p): v.filepath = p; v.grids.load()
    if V2: second(t)
    print(f"NOTE frame {n}: grains {a[0] / 1e6:.1f} million, clods {a[1]}")
