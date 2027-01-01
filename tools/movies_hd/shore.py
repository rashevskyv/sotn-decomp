"""Landscape of the shots lakeA, lakeT and end, film look: the rock with the overhanging head under the castle, the low headland, the far bank with a real forest,
the bridge with two banded towers, the moving lake, fog. Places measured in the game frames (solve/tri.py). Surfaces, trees and sky: land.py, fog: air.py.
build(col, shot) once, update(t) moves water and fog. `python shore.py` checks the table."""
import math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
WATER = -166.0
_s = {}
# The rock face from the back left, round the head, to the right. Upper outline, lower outline, z of the top, z where the upper part ends, z where
# the lower part begins. Lower outline inside the upper one = overhang, outside = shelf.
FACE = np.array([
    #  xA    yA     xB    yB   top   zA    zB
    [90, 420, -420, 640, -20, -92, -100], [10, 230, -330, 470, -20, -92, -101], [-22, 120, -250, 350, -20, -92, -103], [-36, 45, -165, 232, -17, -90, -112],
    [-39, 12, -92, 158, -17, -84, -107], [-38, -9, -30, 98, -17, -84, -105], [-29, -23, -2, 66, -17, -92, -106], [-17, -38, 14, 48, -17, -97, -107],
    [0, -42, 26, 38, -17, -98, -108], [17, -44, 38, 31, -17, -98, -110], [42, -25, 55, 22, -17, -99, -116], [68, -4, 74, 14, -17, -101, -127],
    [92, 20, 88, 8, -17, -101, -132], [119, 40, 116, -4, -18, -78, -84], [146, -20, 146, -58, -31, -60, -72], [186, -48, 178, -140, -46, -66, -78],
    [246, -52, 226, -196, -68, -84, -90], [340, -75, 320, -225, -84, -98, -104], [480, -150, 470, -300, -96, -108, -114], [900, -420, 880, -560, -100, -112, -118]], float)
BANK = np.array([      # the far bank with the wood
    [-250, 520, -250, 392, -100, -103, -108], [-440, 640, -440, 512, -96, -100, -106], [-740, 660, -740, 530, -94, -99, -106], [-1010, 640, -1020, 510, -98, -102, -110],
    [-1200, 640, -1210, 520, -112, -114, -120], [-1330, 700, -1370, 600, -135, -137, -140], [-1390, 900, -1450, 880, -140, -142, -146]], float)
BRIDGE = np.array([(-1330, -592), (-595.3, 6.8), (-230.6, 297.4), (-158, 238)], float)
DECK = -124.0
ROWS = (0, .34, .70, 1), (0, .48, .64, 1)      # share of the rows of a face -> place on its profile: the overhang and the shelf (.48 to .64) are wide and need a third of the rows


def table(tab, n, soft=7.0):
    """n rows between the rows of a table at even steps along the face, corners rounded; also the arc length"""
    mid = (tab[:, :2] + tab[:, 2:4]) / 2
    arc = np.r_[0, np.cumsum(np.hypot(*np.diff(mid, axis=0).T))]
    fine = np.linspace(0, arc[-1], int(arc[-1]) + 1)
    T = np.stack([np.interp(fine, arc, c) for c in tab.T], 1)
    k = np.exp(-.5 * (np.arange(-3 * soft, 3 * soft + 1) / soft) ** 2); k /= k.sum(); h = len(k) // 2
    T = np.stack([np.convolve(np.r_[2 * c[0] - c[h:0:-1], c, 2 * c[-1] - c[-2:-h - 2:-1]], k, "valid") for c in T.T], 1)
    dens = 1 / (1 + np.maximum(np.hypot(T[:, 0], T[:, 1]) - 120, 0) / 260)          # finer near the castle
    cw = np.r_[0, np.cumsum(dens[1:])]; at = np.interp(np.linspace(0, cw[-1], n), cw, fine)
    return np.stack([np.interp(at, fine, c) for c in T.T], 1), at


if __name__ == "__main__":
    for t in (FACE, BANK):
        assert (t[:, 4] > t[:, 5]).all() and (t[:, 5] > t[:, 6]).all() and (t[:, 6] > WATER).all()
        r, s = table(t, 500); assert (np.diff(s) > 0).all() and np.hypot(*(r[-1, :2] - t[-1, :2])) < 1
    print("shore ok"); sys.exit()

import bpy
import env
from env import material, mesh_obj, inst, fbm, worley, smooth
import air, land


# ---------------------------------------------------------------- materials
def stone_material():
    """old wet bridge stone: photographed blocks, dark runs, moss, a black foot where the water stands"""
    from scan import surface
    m, n = material("shore_stone"); pos = n("NewGeometry").outputs["Position"]; z = n("SeparateXYZ", {0: pos}).outputs["Z"]
    A = surface(n, "medieval_blocks_05", 5.5, pos, (.50, .54, .58), .3); B = surface(n, "mossy_stone_wall", 6.5, pos, (.45, .50, .48), .4); k = n.ramp(n.noise(pos, .07, 5, .65), .46, .58)
    col = n.mix(k, A[0], B[0]); high = n("Mix", {0: k, 2: A[2], 3: B[2]}).outputs[0]; run = n.ramp(n.noise(pos, 1.0, 5, .65, stretch=(.5, .5, .035)), .46, .68)
    col = n.mix(n.math("MULTIPLY", run, .75), col, (.010, .012, .012, 1)); wet = n.ramp(n.math("ADD", z, n.math("MULTIPLY", n.noise(pos, .5, 4), 2.0)), WATER + 5.5, WATER + 2.5); col = n.mix(n.math("MULTIPLY", wet, .85), col, (.006, .008, .007, 1))
    b = n("Bump", {"Height": high, "Strength": .8, "Distance": .25}); rough = n("Mix", {0: n.math("MAXIMUM", wet, n.math("MULTIPLY", run, .6)), 2: .75, 3: .18}).outputs[0]
    n("OutputMaterial", {"Surface": n("BsdfPrincipled", {"Base Color": col, "Roughness": rough, "Normal": b.outputs[0]}).outputs[0]}); return m


def water_material():
    """dark, deep lake. Five sizes of waves that change (4D noise) and run; small ones fade with the distance, there the water gets rougher"""
    m, n = material("shore_water"); pos = n("NewGeometry").outputs["Position"]; clock = n("Value"); _s["clock"] = clock; now = clock.outputs[0]
    far = n("LightPath").outputs["Ray Length"]; bump = None
    for size, (sx, sy), run, boil, dist, a, b in ((46, (1, 1.7), (2.4, 3.1), .10, 4.6, 2500, 7000), (13, (1, 2.0), (1.5, 1.7), .22, .85, 800, 3200), (4.2, (1, 1.6), (-.7, 1.1), .45, .20, 170, 900), (1.1, (1, 1.3), (.3, .5), .9, .045, 50, 260), (.30, (1, 1.2), (.12, -.2), 1.6, .013, 24, 110)):
        go = n("CombineXYZ", {0: n.math("MULTIPLY", now, -run[0]), 1: n.math("MULTIPLY", now, -run[1]), 2: 0.0})
        v = n("VectorMath", {0: n("VectorMath", {0: pos, 1: go.outputs[0]}, operation="ADD").outputs[0], 1: (sx / size, sy / size, 0)}, operation="MULTIPLY").outputs[0]
        h = n("TexNoise", {"Vector": v, "W": n.math("MULTIPLY", now, boil), "Scale": 1.0, "Detail": 2.5, "Roughness": .5, "Distortion": .35}, noise_dimensions="4D").outputs["Fac"]
        inp = {"Height": h, "Strength": n.ramp(far, b, a), "Distance": dist * 2.2}
        if bump:
            inp["Normal"] = bump.outputs[0]
        bump = n("Bump", inp)
    p = n("BsdfPrincipled", {"Base Color": (.010, .017, .021, 1), "Roughness": n("MapRange", {0: far, 1: 40.0, 2: 2500.0, 3: .03, 4: .22}).outputs[0], "IOR": 1.33, "Specular IOR Level": .62, "Normal": bump.outputs[0]})
    n("OutputMaterial", {"Surface": p.outputs[0]}); return m


# ---------------------------------------------------------------- rock
def sheet(col, name, tab, nu, nv, mat, castle_foot=False):
    """a rock face from a table; returns the grid of points"""
    T, arc = table(tab, nu); A, B, top, zA, zB = T[:, :2], T[:, 2:4], T[:, 4].copy(), T[:, 5], T[:, 6]
    if castle_foot:            # the rock hides the lower edge of the curtain wall with a broken line, like in env.cliff
        _, _, step = worley(arc / 6.5, arc * 0 + .5, arc * 0 + .5, 90)
        line = np.clip(-10.5 + (step - .5) * 7 + 3.0 * fbm(arc / 9, arc * 0 + 1.5, arc * 0 + .5, 3, 91), -16, -6)
        near = smooth(92, 74, np.hypot(*A.T)); top += near * (line - top)
        top += (1 - near) * (6 * fbm(arc / 23, arc * 0 + .5, arc * 0 + .5, 4, 40) + (step - .5) * 3)
    else:
        near = 0 * arc
    v = np.interp(np.linspace(0, 1, nv), *ROWS)[:, None]; w = smooth(.48, .64, v); lo = np.clip(v / .48, 0, 1); hi = np.clip((v - .64) / .36, 0, 1)
    z = np.where(v < .48, top + (zA - top) * lo, np.where(v < .64, zA + (zB - zA) * w, zB + (WATER - 7 - zB) * hi))
    P = np.stack([A[None, :, i] + (B - A)[None, :, i] * w for i in (0, 1)] + [z], -1)
    if castle_foot:            # under the castle the head gets narrow like a drop: more at the left end, little at the front
        k = smooth(-52, -100, z)[:, :, None] * smooth(105, 60, A[:, 0])[None, :, None] * smooth(60, 25, A[:, 1])[None, :, None] * (1 - w)[:, :, None]
        P[:, :, :2] += (np.array([30.0, 10.0]) - P[:, :, :2]) * k * np.array([.62, .30])
    dx, dz = np.gradient(P, axis=1), np.gradient(P, axis=0)
    N = np.cross(dx, dz); N /= np.linalg.norm(N, axis=2)[:, :, None] + 1e-9
    k = np.array([1, 4, 6, 4, 1]) / 16
    for _ in range(14):        # soft normals, so that the noise does not fold at the corners
        E = np.pad(N, ((2, 2), (2, 2), (0, 0)), "edge"); E = sum(c * E[i:i + nv] for i, c in enumerate(k)); N = sum(c * E[:, i:i + nu] for i, c in enumerate(k))
    N /= np.linalg.norm(N, axis=2)[:, :, None]
    if (N[nv // 5] * np.array([0, -1, 0])).sum(1).mean() < 0:
        N = -N
    X, Y, Z = P[:, :, 0], P[:, :, 1], P[:, :, 2]; d, small = land.carve(X, Y, Z, smooth(60, 130, np.hypot(X, Y)) * .75 + .25)
    if not castle_foot: d *= .3          # the far bank is low: big columns would stand there like stalagmites
    h, j = land.planes(P, (30, 30, 27), 91, 1.3); d += smooth(70, 20, np.hypot(X + 5, Y + 20)) * smooth(-45, -62, Z) * (10 * h - 3 * j)          # the head ends in big broken lumps
    grow = np.clip((top[None] - Z) / 20, 0, 1) if castle_foot else np.clip((top[None] - Z) / 8 + .2, 0, 1)
    d = d * (grow * near + np.clip(grow * 2, 0, 1) * (1 - near)) + 2.4 * near * (1 - grow)
    H = np.gradient((A + B) / 2, axis=0); H = np.stack([H[:, 1], -H[:, 0]], 1); H /= np.linalg.norm(H, axis=1)[:, None]; H *= np.sign((H * N[nv // 5, :, :2]).sum(1).mean()); H = np.concatenate([H, H[:, :1] * 0], 1)[None]
    P = P + H * d[:, :, None] + N * (small * np.clip(grow * 2, 0, 1))[:, :, None]
    P[:, :, 2] = np.minimum(P[:, :, 2], P[0, :, 2][None] + .0 * z + 3)
    idx = np.arange(nu * nv).reshape(nv, nu)
    f = np.stack([idx[:-1, :-1], idx[1:, :-1], idx[1:, 1:], idx[:-1, 1:]], -1).reshape(-1, 4)
    mesh_obj(col, name, P.reshape(-1, 3), f, mat)
    return P, A, B


def ground(col, name, rim, back, mat, nk=60):
    """land behind the top edge of a face: rim (n,3) to back (n,3)"""
    k = np.linspace(0, 1, nk)[:, None, None] ** 1.6; G = rim[None] * (1 - k) + back[None] * k
    G[:, :, 2] += smooth(0, .15, k[:, :, 0]) * 3.0 * fbm(G[:, :, 0] / 22, G[:, :, 1] / 22, G[:, :, 0] * 0 + .5, 4, 61)
    idx = np.arange(G.shape[0] * G.shape[1]).reshape(G.shape[:2])
    mesh_obj(col, name, G.reshape(-1, 3), np.stack([idx[:-1, :-1], idx[:-1, 1:], idx[1:, 1:], idx[1:, :-1]], -1).reshape(-1, 4), mat, shade_smooth=True)
    return G


def scree(col, A, B, mat):
    """wooded slopes of fallen earth at the foot of the cliff, between bare parts. A = line of the foot, B = normal inwards. Returns the grid (nv, nu, 3)"""
    A = A[::5]; n = np.gradient(A[:, :2], axis=0); n = np.stack([n[:, 1], -n[:, 0]], 1); n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-9
    k = np.ones(31) / 31; n = np.stack([np.convolve(np.pad(n[:, i], 15, "edge"), k, "valid") for i in (0, 1)], 1); s = np.r_[0, np.cumsum(np.linalg.norm(np.diff(A[:, :2], axis=0), axis=1))]
    if np.median(n[:, 1]) > 0: n = -n
    o = s * 0 + .5; big = smooth(-.12, .22, fbm(s / 120, o, o, 3, 61)); turn = np.abs(np.gradient(np.unwrap(np.arctan2(n[:, 1], n[:, 0])), s)); big = big * np.convolve(np.pad(smooth(1 / 45, 1 / 110, turn), 15, "edge"), k, "valid") * smooth(5, 50, A[:, 0])          # at a sharp corner the slope would fold into a bare sheet
    v = np.linspace(0, 1, 34)[:, None]; wide = 6 + 52 * big; tall = 2 + 40 * big * (.7 + .6 * fbm(s / 40, o, o + 3, 3, 62))
    r = (1 - v) * wide - v * 14; P = np.stack([A[:, 0] + n[:, 0] * r, A[:, 1] + n[:, 1] * r, WATER - 2 + (tall + 2) * v ** .8], -1); P[:, :, 2] += 3.2 * fbm(P[:, :, 0] / 14, P[:, :, 1] / 14, P[:, :, 2] / 14, 4, 63) * np.minimum(1, v * 5)
    idx = np.arange(P.shape[0] * P.shape[1]).reshape(P.shape[:2]); mesh_obj(col, "shore_scree", P.reshape(-1, 3), np.stack([idx[:-1, :-1], idx[:-1, 1:], idx[1:, 1:], idx[1:, :-1]], -1).reshape(-1, 4), mat, shade_smooth=True); return P


def woods(col, head, plateau, bank, ledge):
    """silver firs in uneven stands, beech and rust-coloured beech between them, alders at the water, young trees on the ledges"""
    rng = np.random.default_rng(4); P, A, B = head; nv, nu = P.shape[:2]; spots = land.spots; row = lambda v: int(nv * np.interp(v, *ROWS[::-1]))
    old = {"fir": (6, 12, 31), "young": (2.5, 5, 12), "beech": (.9, 9, 17), "rust": (.6, 8, 15)}; mixed = {"fir": (3, 14, 26), "young": (2, 6, 12), "beech": (2.5, 11, 19), "rust": (2, 9, 16), "bush": (1, 4, 7)}
    # the crest at the right of the castle: the forest stands behind the edge, single trees come to it
    crest = lambda p, nz: smooth(150, 240, p[:, :, 0]) * (nz > .5); land.plant(col, spots(plateau[6:], 2600, rng, crest, 60), old, rng); land.plant(col, spots(plateau[:6], 2600, rng, crest, 26), {"fir": (6, 11, 35), "young": (4, 4, 12), "beech": (1.6, 7, 18), "bush": (1.5, 2, 5)}, rng)
    # the headland under the head of the rock and its slope to the water
    shelf = P[row(.50):]; low = lambda p, nz: (p[:, :, 2] > WATER + 2.5) * smooth(.45, .75, nz) * (p[:, :, 1] > 20); land.plant(col, spots(shelf, 1500, rng, low, 35), mixed, rng)
    foot = lambda p, nz: (p[:, :, 2] > WATER + .8) * (p[:, :, 2] < WATER + 9) * (nz > .25); land.plant(col, spots(shelf, 520, rng, foot), {"alder": (3, 5, 9), "bush": (3, 2.5, 5)}, rng)
    slope = scree(col, A, B, _s["rock"]); land.crags(col, slope, _s["rock"], np.random.default_rng(5), 90, lambda p, nz: (p[:, :, 2] > WATER - 1) * 1.0, (4, 13)); dry = lambda p, nz: (p[:, :, 2] > WATER + 1.2) * 1.0; land.plant(col, spots(slope, 1900, rng, dry, 40), {"fir": (4, 8, 29), "young": (3, 3, 11), "beech": (1.5, 7, 18), "rust": (1.2, 6, 14)}, rng)
    land.plant(col, spots(slope[:8], 700, rng, dry), {"alder": (3, 4, 8), "bush": (4, 2, 5)}, rng)
    # the face of the cliff: the wood climbs in strips up the gullies
    side = P[row(.12):row(.75)]; strip = lambda p, nz: smooth(60, 130, np.hypot(p[:, :, 0], np.minimum(p[:, :, 2] + 60, 0))) * smooth(-.02, .16, fbm(p[:, :, 0] / 55, p[:, :, 2] / 130, p[:, :, 0] * 0 + .5, 3, 23)) * smooth(.10, .35, nz) * (p[:, :, 2] > WATER + 4)
    land.plant(col, spots(side, 2600, rng, strip), {"fir": (3, 7, 18), "young": (4, 3, 10), "beech": (1, 6, 12), "rust": (.8, 5, 10), "bush": (4, 1.5, 4.5)}, rng)
    # the ledges
    L = ledge[(ledge[:, 2] > WATER + 3) & ~((np.hypot(ledge[:, 0], ledge[:, 1]) < 85) & (ledge[:, 2] > -40))]; w = L[:, 4] * smooth(.30, .75, L[:, 3]); L = L[rng.choice(len(L), 2600, False, w / w.sum())]
    flat = (L[:, 3] > .62) & (rng.uniform(0, 1, len(L)) < .6); print("NOTE ledges", len(L), int(flat.sum()))
    land.plant(col, L[flat, :3], {"fir": (3, 9, 22), "young": (3, 5, 11), "beech": (1, 8, 14), "rust": (1, 7, 12)}, rng); land.plant(col, L[~flat, :3], {"bush": (5, 1.5, 4.5), "young": (2, 3, 7)}, rng)
    # stands of trees on the ledges under the crest, at the right
    for _ in range(9):
        q = ledge[(ledge[:, 3] > .5) & (ledge[:, 0] > 95) & (ledge[:, 2] > WATER + 25) & (ledge[:, 1] < 120)]; c = q[rng.integers(len(q)), :3]; d = np.linalg.norm((ledge[:, :3] - c) * (1, .6, 1.2), axis=1); near = ledge[(d < 17) & (ledge[:, 3] > .3), :3]
        land.plant(col, near[rng.choice(len(near), min(26, len(near)), False)], {"fir": (4, 6, 22), "young": (2, 3, 8), "beech": (1.5, 5, 13), "bush": (2, 2, 4)}, rng)
    # the far bank
    land.plant(col, spots(bank[1:], 4200, rng, None, 90), old, rng); face, _, _ = _s["far"]; land.plant(col, spots(face, 420, rng, lambda p, nz: (p[:, :, 2] > WATER + .8) * (nz > .2)), {"alder": (3, 5, 9), "bush": (3, 3, 6), "beech": (1, 8, 14)}, rng)


# ---------------------------------------------------------------- bridge
def bridge(col, stone):
    V, F, UV = [], [], []

    def quad(p, uv):
        F.append(tuple(range(len(V), len(V) + 4))); V.extend(tuple(map(float, q)) for q in p); UV.extend(uv)
    W = 5.5
    for a, b in zip(BRIDGE[:-1], BRIDGE[1:]):
        L = float(np.hypot(*(b - a))); d = (b - a) / L; s = np.array([-d[1], d[0]]); n = max(round(L / 38), 1); bay = L / n
        at = lambda u, side, z: (*(a + d * u + s * side), z)
        for i in range(n):
            u0 = i * bay; r = bay / 2 - 4.5; us = np.r_[u0, u0 + bay / 2 - r * np.cos(np.linspace(0, np.pi, 19)), u0 + bay]
            spring = DECK - 6 - r * .95; zs = np.r_[WATER - 4, spring + r * .95 * np.sin(np.linspace(0, np.pi, 19)), WATER - 4]
            for side in (-1, 1):
                w = side * W
                quad([at(u0, w, WATER - 4), at(us[1], w, WATER - 4), at(us[1], w, DECK), at(u0, w, DECK)], [(0, 0), (4.5, 0), (4.5, 42), (0, 42)])
                quad([at(us[-2], w, WATER - 4), at(us[-1], w, WATER - 4), at(us[-1], w, DECK), at(us[-2], w, DECK)], [(0, 0), (4.5, 0), (4.5, 42), (0, 42)])
                for j in range(1, len(us) - 2):
                    quad([at(us[j], w, zs[j]), at(us[j + 1], w, zs[j + 1]), at(us[j + 1], w, DECK), at(us[j], w, DECK)], [(us[j], zs[j]), (us[j + 1], zs[j + 1]), (us[j + 1], DECK), (us[j], DECK)])
                e = side * (W + 1.3)                                     # pointed pier and cornice
                for c0, c1 in ((-4.5, 0), (0, 4.5)):
                    k0, k1 = (0, 1) if c0 < 0 else (1, 0)
                    quad([at(u0 + c0, w + k0 * side * 4, WATER - 4), at(u0 + c1, w + k1 * side * 4, WATER - 4), at(u0 + c1, w + k1 * side * 2.4, DECK - 12), at(u0 + c0, w + k0 * side * 2.4, DECK - 12)], [(0, 0), (5, 0), (5, 30), (0, 30)])
                for z0, z1, y0, y1 in ((DECK - 1.2, DECK, w, e), (DECK, DECK + .8, e, e), (DECK + .8, DECK + .8, e, w * .94), (DECK + .8, DECK + 3.4, w * .94, w * .94)):
                    quad([at(u0, y0, z0), at(u0 + bay, y0, z0), at(u0 + bay, y1, z1), at(u0, y1, z1)], [(u0, 0), (u0 + bay, 0), (u0 + bay, 1.5), (u0, 1.5)])
            for u in (us[1], us[-2]):
                quad([at(u, -W, WATER - 4), at(u, W, WATER - 4), at(u, W, zs[1]), at(u, -W, zs[1])], [(0, 0), (11, 0), (11, 25), (0, 25)])
            for j in range(1, len(us) - 2):
                quad([at(us[j], -W, zs[j]), at(us[j], W, zs[j]), at(us[j + 1], W, zs[j + 1]), at(us[j + 1], -W, zs[j + 1])], [(0, 2 * j), (11, 2 * j), (11, 2 * j + 2), (0, 2 * j + 2)])
        quad([at(0, -W, DECK + .8), at(L, -W, DECK + .8), at(L, W, DECK + .8), at(0, W, DECK + .8)], [(0, 0), (L, 0), (L, 11), (0, 11)])
    for (cx, cy), r, top in ((BRIDGE[1], 12.0, -84.0), (BRIDGE[2], 10.5, -76.0)):       # round towers: bands of drums, a gallery, a broken crown
        prof = [(WATER - 4, r + 2.5), (WATER + 6, r + 1.6)]; z = WATER + 6
        while z < top - 12:
            prof += [(z, r * .90), (z + 6.2, r * .88), (z + 6.8, r), (z + 8.6, r), (z + 9.2, r * .9)]; z += 9.2
        prof += [(top - 9, r * .9), (top - 5, r * 1.22), (top - 2, r * 1.22), (top - 2, r * 1.08), (top - 2, 0)]; g = np.linspace(0, 2 * np.pi, 37)
        for (z0, r0), (z1, r1) in zip(prof[:-1], prof[1:]):
            for g0, g1 in zip(g[:-1], g[1:]):
                quad([(cx + r0 * np.cos(g0), cy + r0 * np.sin(g0), z0), (cx + r0 * np.cos(g1), cy + r0 * np.sin(g1), z0), (cx + r1 * np.cos(g1), cy + r1 * np.sin(g1), z1), (cx + r1 * np.cos(g0), cy + r1 * np.sin(g0), z1)],
                     [(g0 * r, z0), (g1 * r, z0), (g1 * r, z1 + abs(r1 - r0)), (g0 * r, z1 + abs(r1 - r0))])
        for i in range(0, 36, 3):                                          # merlons
            h = 3.4 if i % 5 else 1.4
            for ra, rb in ((1.22, 1.22), (1.04, 1.04)):
                quad([(cx + r * q * np.cos(g[j]), cy + r * q * np.sin(g[j]), zz) for j, zz, q in ((i, top - 2, ra), (i + 2, top - 2, ra), (i + 2, top + h, rb), (i, top + h, rb))], [(0, 0), (4, 0), (4, 5), (0, 5)])
            quad([(cx + r * q * np.cos(g[j]), cy + r * q * np.sin(g[j]), top + h) for j, q in ((i, 1.22), (i + 2, 1.22), (i + 2, 1.04), (i, 1.04))], [(0, 0), (4, 0), (4, 2), (0, 2)])
            for j in (i, i + 2):
                quad([(cx + r * q * np.cos(g[j]), cy + r * q * np.sin(g[j]), zz) for q, zz in ((1.22, top - 2), (1.04, top - 2), (1.04, top + h), (1.22, top + h))], [(0, 0), (2, 0), (2, 5), (0, 5)])
    ob = mesh_obj(col, "shore_bridge", np.array(V), np.array(F), stone); l = ob.data.uv_layers.new(); l.data.foreach_set("uv", np.array(UV, np.float32).ravel())


# ---------------------------------------------------------------- fog
# single clouds of mist in the game: second, x, y in the 320x240 picture, metres from the camera, radius in pixels, strength
PUFFS = [(13.0, 195, 160, 70, 75, .55), (13.4, 262, 215, 80, 70, .5), (13.2, 105, 30, 100, 45, .5), (14.5, 128, 108, 75, 48, .75), (16.0, 80, 205, 75, 85, .6), (17.5, 95, 105, 560, 26, .45), (19.4, 45, 128, 330, 34, .7),
         (19.8, 285, 165, 420, 34, .45), (20.5, 40, 140, 230, 60, .5), (21.25, 205, 108, 190, 52, .6), (21.4, 278, 126, 260, 34, .4), (22.0, 188, 78, 150, 58, .55), (22.0, 268, 108, 170, 34, .7), (22.6, 235, 60, 150, 80, .45),
         (25.0, 27, 156, 260, 22, .95), (24.8, 125, 158, 330, 50, .5), (25.75, 215, 92, 220, 55, .5), (26.5, 88, 46, 180, 55, .4), (26.4, 195, 60, 210, 60, .4), (27.2, 50, 175, 260, 60, .6), (27.0, 285, 190, 330, 50, .6), (28.0, 90, 150, 240, 70, .5)]


def fog(col, shot):
    W = WATER; box = (-3000, 1500, -1750, 1400, W + .2, W + 125)
    layers = {"lakeA": [(.027, W, 19, 1.2, 150), (.0080, W, 60, 1.0, 300), (.016, W + 25, 75, 1.25, 150)], "lakeT": [(.022, W, 17, 1.15, 140), (.0055, W, 60, 1.0, 300), (.009, W + 25, 70, 1.25, 150)], "end": [(.018, W, 15, 1.1, 130), (.0042, W, 58, 1.0, 290)]}[shot]
    air.fog(col, "lake_fog", box, layers, wind=(1.9, -.8, .05), near=(40, 420), glow=.09); air.fog(col, "haze", (-9000, 9000, -3000, 12000, W - 1, 900), [], haze=.00010, g=.6); air.setup(1.0, 160)
    if shot == "lakeA": puffs(col)


def puffs(col):
    """the single clouds of mist at their places and times; each one is a soft ball of real fog"""
    import bmesh, shots
    m, n = material("puff"); info = n("ObjectInfo"); p = n("TexCoord").outputs["Object"]; w = n("NewGeometry").outputs["Position"]
    d = n.math("ADD", n.math("SUBTRACT", 1.0, n("VectorMath", {0: p}, operation="LENGTH").outputs["Value"]), n.math("MULTIPLY", n.math("SUBTRACT", n.noise(n("VectorMath", {0: w, "Scale": .045}, operation="SCALE").outputs[0], 1.0, 5, .6), .5), 3.4))
    # its sunlight is painted in: a lamp that skips the haze but lights the mist would light the haze inside every ball and show the ball's edge on the water
    rho = n.math("MULTIPLY", n.math("MULTIPLY", n.ramp(d, .15, .9), n.math("MULTIPLY", n.ramp(n("SeparateXYZ", {0: w}).outputs["Z"], WATER, WATER + 14), n.ramp(n("VectorMath", {0: p}, operation="LENGTH").outputs["Value"], 1.0, .3))), info.outputs["Alpha"])
    see = lambda off: n.noise(n("VectorMath", {0: n("VectorMath", {0: w, 1: off}, operation="ADD").outputs[0], "Scale": .045}, operation="SCALE").outputs[0], 1.0, 3, .6)
    lit = n.ramp(n.math("SUBTRACT", see((0, 0, 0)), see((-13, 2, 7))), -.10, .13)
    glow = n("Emission", {"Color": n.mix(lit, (.30, .37, .46, 1), (1.0, .86, .72, 1)), "Strength": n.math("MULTIPLY", rho, n("Value", name="puff_light").outputs[0])}); bpy.data.materials["puff"].node_tree.nodes["puff_light"].outputs[0].default_value = .55
    n("OutputMaterial", {"Volume": n("AddShader", {0: n("VolumeScatter", {"Color": (.86, .90, .96, 1), "Density": rho, "Anisotropy": .45}).outputs[0], 1: glow.outputs[0]}).outputs[0]})
    b = bmesh.new(); bmesh.ops.create_icosphere(b, subdivisions=2, radius=1.0); me = bpy.data.meshes.new("puff"); b.to_mesh(me); b.free(); me.materials.append(m); at = shots.camera("lakeA"); _s["puffs"] = []
    for t, x, y, dist, r, strength in PUFFS:
        eye, look, up, f = at(t)[:4]; look, up = np.array(look), np.array(up); k = math.tan(math.radians(f) / 2) / 120; R = dist * r * k
        q = np.array(eye) + dist * (look + np.cross(look, up) * (x - 160) * k + up * (120 - y) * k); q[2] = max(q[2], WATER + .4 * R); _s["puffs"].append((inst(col, me, tuple(q), (0, 0, x), (R * 2.1, R * 2.1, R * 1.0), "puff"), q, t, strength * .63 / R))


# ---------------------------------------------------------------- module
def build(col, shot):
    _s.clear(); _s["shot"] = shot; bpy.context.scene.cycles.transparent_max_bounces = 24
    rock = _s["rock"] = land.rock("shore_rock", WATER); head = sheet(col, "shore_rock", FACE, 5000, 760, rock, True); P, A, B = head
    back = np.stack([A[:, 0] * .55 + 60, np.maximum(A[:, 1], 0) + 330, P[0, :, 2] * .5 - 12], 1); plateau = ground(col, "shore_plateau", P[0], back, rock)
    far = _s["far"] = sheet(col, "shore_bank", BANK, 900, 160, rock); bank = ground(col, "shore_bank_top", far[0][0], far[0][0] + np.array([0, 420.0, 30]), rock)
    rng = np.random.default_rng(11); ledge = land.crags(col, P, rock, rng, 150, lambda p, nz: (nz < .55) * (p[:, :, 2] > WATER + 6) * (p[:, :, 2] < -34) * smooth(60, 110, np.hypot(p[:, :, 0], np.minimum(p[:, :, 2] + 70, 0) * 1.5)), (12, 30))
    land.crags(col, P, rock, rng, 60, lambda p, nz: (p[:, :, 2] < WATER + 5) * (p[:, :, 2] > WATER - 2) * 1.0, (3, 11))
    woods(col, head, plateau, bank, ledge); bridge(col, stone_material()); land.ridges(col, WATER, (0, -800), -75, 40, [(2300, 95, .5), (3900, 210, .7), (7000, 420, .8)])
    r = 12000.0; mesh_obj(col, "shore_lake", [(-r, -r, WATER), (r, -r, WATER), (r, r, WATER), (-r, r, WATER)], [(0, 1, 2, 3)], water_material()); fog(col, shot)
    _s["sky"] = land.sky("overcast", -38, 168, .75, contrast=2.0, tint=(.92, 1.0, 1.10), low=(.05, .06, .07))
    land.key(col, "shore_key", 15.0, ["haze", "puff"], az=-98); _s["shades"] = land.shades(col, -98, 9)
    b = env.sun(col, "shore_bounce", *(((.45, -.85, .15), (.62, .78, 1.0), 2.5) if shot == "lakeT" else ((-.35, -.85, -.22), (.62, .78, 1.0), .80)), 70); b.visible_volume_scatter = False                      # the lake lights the hanging rock from below
    if "candle" in bpy.data.materials: next(q for q in bpy.data.materials["candle"].node_tree.nodes if q.type == "BSDF_PRINCIPLED").inputs["Emission Strength"].default_value = {"lakeA": 45, "lakeT": 14, "end": 14}[shot]       # fire behind the windows, seen from afar
    g = env.sun(col, "shore_glint", (-.50, .70, .62), (.80, .90, 1.0), 1.2, 1.5); g.visible_diffuse = g.visible_volume_scatter = False       # only the path of light on the water, where the game has it
    wet = g.light_linking.receiver_collection = bpy.data.collections.new("sees_glint"); wet.objects.link(bpy.data.objects["shore_lake"])


def update(t):
    import shots
    for ob, q, t0, d in _s.get("puffs", ()):
        ob.hide_render = abs(t - t0) > 2.4; ob.color = (1, 1, 1, d * math.exp(-((t - t0) / 1.1) ** 2)); ob.location = q + (t - t0) * np.array((1.9, -.8, .3))
    _s["sky"](t); _s["shades"](t); _s["clock"].outputs[0].default_value = t + 50.0; air.clock(t, shots.camera(_s["shot"])(t)[0])
