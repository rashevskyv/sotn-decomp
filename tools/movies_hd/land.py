"""The land of the film look: photographed limestone for the measured rock, a real forest of scanned trees, far ridges, the photographed sky. Used by shore.py and env.py."""
import math, os
import bpy
import numpy as np
from mathutils import Vector
import env
from env import Nodes, material, mesh_obj, inst, fbm, vnoise, smooth
from scan import surface, grab

PALE = 90.0       # degrees: photo longitude 0 = azimuth -90


# ---------------------------------------------------------------- rock
def rock(name, water, wet=5.0):
    """grey limestone: jointed faces and beds from photographs, dark water runs, moss and grass on the ledges, a wet foot"""
    m, n = material(name); geo = n("NewGeometry"); pos = geo.outputs["Position"]; z = n("SeparateXYZ", {0: pos}).outputs["Z"]; up = n("SeparateXYZ", {0: geo.outputs["Normal"]}).outputs["Z"]
    A = surface(n, "marble_cliff_04", 46.0, pos, (.105, .115, .12), .15); B = surface(n, "cliff_side", 31.0, pos, (.165, .185, .20), .12); C = surface(n, "rock_face_03", 8.5, pos, (1.0, 1.04, 1.06), .2)
    bed = n.ramp(n.math("ADD", n.noise(pos, 1.0, 4, .6, stretch=(.012, .012, .03)), n.math("MULTIPLY", n.math("SUBTRACT", n.noise(pos, .09, 4, .6), .5), .5)), .46, .56)
    col = n.mix(bed, A[0], B[0]); high = n("Mix", {0: bed, 2: A[2], 3: B[2]}).outputs[0]
    fine = n("VectorMath", {0: n("VectorMath", {0: C[0], "Scale": 2.6}, operation="SCALE").outputs[0], 1: (.5, .5, .5)}, operation="ADD").outputs[0]; col = n("VectorMath", {0: col, 1: fine}, operation="MULTIPLY").outputs[0]
    tone = n("MapRange", {0: n.noise(pos, .016, 5, .6), 1: .3, 2: .7, 3: .55, 4: 1.35}).outputs[0]; col = n("VectorMath", {0: col, "Scale": tone}, operation="SCALE").outputs[0]
    runs = n.math("MULTIPLY", n.ramp(n.noise(pos, 1.0, 5, .62, stretch=(.20, .20, .016)), .50, .66), n.ramp(n.noise(pos, .02, 3), .38, .58))
    col = n.mix(n.math("MULTIPLY", runs, .72), col, (.012, .014, .014, 1))
    # great dark wet areas, and cracks across the beds
    dark = n.ramp(n.math("ADD", n.noise(pos, .034, 3, .5), n.math("MULTIPLY", n.math("SUBTRACT", n.noise(pos, .30, 5, .65), .5), .22)), .50, .57); col = n.mix(n.math("MULTIPLY", dark, .70), col, (.018, .021, .023, 1))
    split = n.math("MULTIPLY", n.ramp(n.math("ABSOLUTE", n.math("SUBTRACT", n.noise(pos, 1.0, 4, .6, stretch=(.045, .045, .30)), .5)), .016, .004), n.ramp(n.noise(pos, .06, 3), .46, .56)); col = n.mix(n.math("MULTIPLY", split, .8), col, (.008, .009, .010, 1))
    moss = surface(n, "aerial_grass_rock", 13.0, pos, (.32, .40, .34), .55); steep = n.math("ADD", up, n.math("MULTIPLY", n.math("SUBTRACT", n.noise(pos, .16, 6, .7), .5), 1.1)); green = n.ramp(steep, .34, .66)
    col = n.mix(green, col, moss[0]); damp = n.math("MULTIPLY", n.ramp(n.noise(pos, .05, 5, .65), .50, .68), .5); col = n.mix(damp, col, (.020, .028, .016, 1))
    foot = n.ramp(n.math("ADD", z, n.math("MULTIPLY", n.noise(pos, .22, 4), 4.0)), water + wet + 2, water + wet - 2); col = n.mix(n.math("MULTIPLY", foot, .75), col, (.008, .010, .009, 1))
    b = n("Bump", {"Height": high, "Strength": .30, "Distance": 2.0}); b = n("Bump", {"Height": C[2], "Strength": .28, "Distance": .35, "Normal": b.outputs[0]}); b = n("Bump", {"Height": n.math("SUBTRACT", 1.0, split), "Strength": .5, "Distance": .8, "Normal": b.outputs[0]})
    b = n("Bump", {"Height": moss[2], "Strength": n.math("MULTIPLY", green, .6), "Distance": .5, "Normal": b.outputs[0]})
    rough = n("Mix", {0: n.math("MAXIMUM", foot, n.math("MAXIMUM", n.math("MULTIPLY", runs, .7), n.math("MULTIPLY", dark, .8))), 2: n.math("MULTIPLY", C[1], .95), 3: .52}).outputs[0]
    p = n("BsdfPrincipled", {"Base Color": col, "Roughness": rough, "Specular IOR Level": .32, "Normal": b.outputs[0]}); n("OutputMaterial", {"Surface": p.outputs[0]}); return m


def planes(p, size, seed, slope=1.0, gap=.10, edge=.09):
    """broken rock: every cell has its own depth and its own flat, tilted face; between two cells is a flat broken edge (edge = its width), else the grid would tear there. p (..., 3) in metres, size = (across, across, up).
    Returns the depth in parts of the width of a cell (about -1..1) and the joints between the cells, 0..1"""
    size = np.asarray(size, np.float32); q = (p / size).astype(np.float32); i = np.floor(q).astype(np.int64); near = np.where(q - i > .5, 1, -1); f1 = np.full(q.shape[:-1], 9.0, np.float32); f2 = f1.copy(); h = f1 * 0; h2 = f1 * 0; k = slope * size / size[0]
    for n in np.ndindex(2, 2, 2):
        c = [i[..., a] + n[a] * near[..., a] for a in range(3)]; r = [env._hash(*c, seed + j).astype(np.float32) for j in range(7)]; d = [q[..., a] - c[a] - r[a] for a in range(3)]; g = d[0] ** 2 + d[1] ** 2 + d[2] ** 2
        z = r[3] - .5 + sum((r[4 + a] - .5) * 2 * d[a] * float(k[a]) * (1, 1, .30)[a] for a in range(3)); m = g < f1; h2 = np.where(m, h, np.where(g < f2, z, h2)); f2 = np.where(m, f1, np.minimum(f2, g)); h = np.where(m, z, h); f1 = np.where(m, g, f1)
    f = np.sqrt(f2) - np.sqrt(f1); return h + (h2 - h) * .5 * np.clip(1 - f / edge, 0, 1), 1 - smooth(0, gap, f)


def blocks(X, Y, Z, wide, tall, seed, slope=.25, lean=.05, edge=.05):
    """jointed limestone: straight upright joints cut the rock into prisms, beds cut every prism into blocks, each block has its own depth and its own flat face.
    Joints and beds are straight lines: cells in three directions (planes) gave winding ribs like wax. Returns depth (about -.5..5) and the joints, 0..1"""
    x, y = ((X + lean * Z) / wide).astype(np.float32), ((Y - lean * Z) / wide).astype(np.float32); i, j = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64); f = [np.full(x.shape, 9.0, np.float32) for _ in "ab"]; at = [[np.zeros(x.shape, t) for t in (np.int64, np.int64, np.float32, np.float32)] for _ in "ab"]
    for a in (-1, 0, 1):
        for b in (-1, 0, 1):
            c, e = i + a, j + b; dx = x - c - env._hash(c, e, 0 * c, seed).astype(np.float32); dy = y - e - env._hash(c, e, 0 * c, seed + 1).astype(np.float32); g = np.hypot(dx, dy); m, k = g < f[0], g < f[1]
            at[1] = [np.where(m, p, np.where(k, q, r)) for p, q, r in zip(at[0], (c, e, dx, dy), at[1])]; f[1] = np.where(m, f[0], np.where(k, g, f[1])); at[0] = [np.where(m, q, p) for p, q in zip(at[0], (c, e, dx, dy))]; f[0] = np.where(m, g, f[0])
    def face(c, e, dx, dy):
        z = Z / tall + env._hash(c, e, 0 * c, seed + 2) * 5; k = np.floor(z).astype(np.int64); cut = k + .15 + .7 * env._hash(c, e, k, seed + 3); k = k - (z < cut); r = [env._hash(c, e, k, seed + 4 + q) - .5 for q in range(4)]
        return r[0] + 2 * slope * (r[1] * dx + r[2] * dy + .6 * r[3] * (z - k - 1))
    h, h2 = face(*at[0]), face(*at[1]); q = f[1] - f[0]; return (h + (h2 - h) * .5 * np.clip(1 - q / edge, 0, 1)).astype(np.float32), 1 - smooth(0, edge * 1.5, q)


def carve(X, Y, Z, big=1.0):
    """metres out of the wall: limestone split by upright joints, like the cliff in the game. Buttresses with sharp gullies between them, tall columns, beds, blocks, chips; the small ones only in broken places, between them the wall is calm.
    Two parts: the big one must push the wall sideways only (along a tilted normal it bends the edges into round fingers), the small one goes along the normal"""
    x = X + 1.5 * vnoise(X / 70, Y / 70, Z / 140, 7); y = Y + 1.5 * vnoise(X / 70, Y / 70, Z / 140, 8); z = Z + .13 * X - .05 * Y + 3 * vnoise(X / 110, Y / 110, Z / 200, 9); P = np.stack([x, y, z], -1); d = [0, 0]          # the beds dip, else the cliff looks like masonry
    broken = .25 + .75 * smooth(-.12, .16, fbm(X / 48, Y / 48, Z / 60, 3, 77)); chip, crack = planes(P, (8, 8, 11), 31, .9); bite = 5.0 * chip      # the joints are straight, but pieces have fallen off their edges
    for wide, tall, deep, joint, slope, seed in ((52, 260, 13 * big, 5 * big, .55, 4), (22, 80, 7.0, 2.6, .5, 11), (10, 34, 2.6, .8, .5, 61)):
        h, j = blocks(x + bite * min(1, wide / 30), y, z + bite, wide, tall, seed, slope); d[0] = d[0] + deep * h - joint * j
    for size, deep, slope, seed in (((60, 60, 9), 2.4, .15, 21), ((24, 24, 3.1), .8, .15, 41)): d[0] = d[0] + deep * planes(P, size, seed, slope)[0]
    d[0] = d[0] + (2.2 * chip - .5 * crack) * broken
    for size, deep, joint, slope, seed in (((3.6, 3.6, 5.0), 1.1, .2, 1.1, 51), ((1.5, 1.5, 2.2), .35, 0, 1.3, 71)): h, j = planes(P, size, seed, slope); d[1] = d[1] + (deep * h - joint * j) * broken
    return d


def crags(col, P, mat, rng, n, ok, tall=(26, 60)):
    """scanned cliffs set into a measured face P (nv, nu, 3), front outwards: the big real shapes. ok(points, normal z) -> weight.
    Returns places on their ledges: rows of x, y, z, normal z, square metres"""
    kit = [grab("mountainside", "mountainside_LOD1"), grab("coastal_cliff_02", "coastal_cliff_02_LOD2"), grab("coastal_cliff_04", "coastal_cliff_04_LOD2"), grab("rock_face_01", "rock_face_01"), grab("rock_face_02", "rock_face_02")]; size, faces, out = [], [], []
    for me in kit:
        me.materials.clear(); me.materials.append(mat); c = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", c); c = c.reshape(-1, 3); size.append((c.min(0), c.max(0))); f = {}
        for a, w in (("center", 3), ("normal", 3), ("area", 1)): f[a] = np.empty(len(me.polygons) * w, np.float32); me.polygons.foreach_get(a, f[a])
        faces.append((f["center"].reshape(-1, 3), f["normal"].reshape(-1, 3), f["area"]))
    N = np.cross(P[1:, :-1] - P[:-1, :-1], P[:-1, 1:] - P[:-1, :-1]); a = np.linalg.norm(N, axis=2); N /= a[..., None] + 1e-9; Q = P[:-1, :-1]; w = (a * ok(Q, np.abs(N[..., 2]))).ravel(); k = 40
    for q in rng.choice(w.size, n, p=w / w.sum()):
        i, j = np.unravel_index(q, a.shape); h = N[max(i - k, 0):i + k, max(j - k, 0):j + k, :2].mean((0, 1)); h = h / (np.linalg.norm(h) + 1e-9); h = h if h[1] < 0 or abs(h[0]) > .8 and h[0] < 0 else -h
        m = int(rng.choice(5, p=(.34, .22, .22, .12, .10))); lo, hi = size[m]; d = hi - lo; s = float(rng.uniform(*tall)) * (.6 if m in (1, 2) else 1) / d[2]; rz = math.atan2(h[0], -h[1]) + float(rng.normal(0, .16))
        mid = (lo + hi) / 2 * s; c, z = math.cos(rz), math.sin(rz); off = np.array([c * mid[0] - z * mid[1], z * mid[0] + c * mid[1], mid[2]]); at = Q[i, j] - off - np.array([h[0], h[1], 0]) * d[1] * s * .42
        inst(col, kit[m], tuple(at.tolist()), (float(rng.normal(0, .06)), float(rng.normal(0, .06)), rz), (s, s, s), "crag")
        C, M, A = faces[m]; e = np.flatnonzero(M[:, 2] > .3); e = rng.choice(e, min(len(e), 1500), replace=False); C, z1 = C[e] * s, M[e, 2]; W = np.stack([c * C[:, 0] - z * C[:, 1], z * C[:, 0] + c * C[:, 1], C[:, 2]], 1); front = (W[:, :2] - off[:2]) @ h > -.05 * d[1] * s
        out.append(np.column_stack([W + at, z1, A[e] * s * s * np.sum(M[:, 2] > .3) / len(e)])[front])
    return np.concatenate(out)


# ---------------------------------------------------------------- forest
def pick(me, *ends):
    return {e: next((q.image for m in me.materials if m for q in m.node_tree.nodes if getattr(q, "image", None) and q.image.name.split(".")[0].endswith(e)), None) for e in ends}


def leaf(name, diff, alpha, a, b, thin=.35):
    """a leaf from a scan: photographed colour times a tint that differs from tree to tree, light comes through, cut out by its alpha"""
    m, n = material(name); uv = n("Attribute", attribute_name="UVMap").outputs["Vector"]; t = n("TexImage", {"Vector": uv}); t.image = diff; k = n("TexImage", {"Vector": uv}); k.image = alpha
    alpha.colorspace_settings.name = "Non-Color"; rnd = n("ObjectInfo").outputs["Random"]; col = n("VectorMath", {0: t.outputs[0], 1: n.mix(rnd, (*a, 1), (*b, 1))}, operation="MULTIPLY").outputs[0]
    s = n("MixShader", {0: thin, 1: n("BsdfDiffuse", {"Color": col}).outputs[0], 2: n("BsdfTranslucent", {"Color": col}).outputs[0]}); gloss = n("BsdfGlossy", {"Color": (.5, .55, .6, 1), "Roughness": .45}); s = n("MixShader", {0: .05, 1: s.outputs[0], 2: gloss.outputs[0]})
    n("OutputMaterial", {"Surface": n("MixShader", {0: k.outputs[0], 1: n("BsdfTransparent").outputs[0], 2: s.outputs[0]}).outputs[0]}); return m


def bark(name, diff, tint):
    m, n = material(name); t = n("TexImage", {"Vector": n("Attribute", attribute_name="UVMap").outputs["Vector"]}); t.image = diff; col = n("VectorMath", {0: t.outputs[0], 1: tint}, operation="MULTIPLY").outputs[0]
    n("OutputMaterial", {"Surface": n("BsdfPrincipled", {"Base Color": col, "Roughness": .75}).outputs[0]}); return m


_trees = {}


def trees(lod=2):
    """kinds of the forest: name -> [(mesh, height in metres)]"""
    if lod in _trees: return _trees[lod]
    firs = [grab("fir_tree_01", f"fir_tree_01_{c}_LOD{lod}") for c in "abc"]; young = [grab("fir_sapling_medium", f"fir_sapling_medium_{c}_LOD{lod}") for c in "abc"]; broad = grab("tree_small_02", "tree_small_02_LOD1"); low = grab("island_tree_02", "island_tree_02_LOD1")
    T = pick(firs[0], "twig_diff", "twig_alpha", "bark_diff"); fir = leaf("fir_twig", T["twig_diff"], T["twig_alpha"], (.42, .60, .58), (.70, .86, .70), .25); wood = bark("fir_wood", T["bark_diff"], (.55, .55, .56))
    for me in firs + young:
        for i, m in enumerate(me.materials): me.materials[i] = fir if "twig" in m.name else wood
    def kind(me, name, a, b):
        c = me.copy(); Q = pick(me, "leaves_diff", "leaves_alpha"); w = pick(me, "02_diff")["02_diff"]; lf = leaf(name, Q["leaves_diff"], Q["leaves_alpha"], a, b, .45); wd = bark(name + "_wood", w, (.45, .45, .46))
        for i, m in enumerate(c.materials): c.materials[i] = lf if "leaves" in m.name else wd
        return c
    def top(me):
        c = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", c); return float(c[2::3].max())
    r = {"fir": [(q, top(q)) for q in firs], "young": [(q, top(q)) for q in young]}
    for name, me, a, b in (("beech", broad, (.75, .80, .55), (1.0, .85, .50)), ("rust", broad, (2.3, 1.05, .42), (1.7, 1.15, .50)), ("alder", low, (.75, .85, .65), (1.1, .95, .55)), ("bush", low, (1.5, .95, .42), (.8, .8, .55))):
        c = kind(me, name, a, b); r[name] = [(c, top(c))]
    _trees[lod] = r; return r


def plant(col, places, mix, rng, lod=2, tag="tree"):
    """places (n,3); mix = {kind: (share, height from, to)}: every place gets one tree"""
    T = trees(lod); names = list(mix); share = np.array([mix[k][0] for k in names], float); which = rng.choice(len(names), len(places), p=share / share.sum())
    for (x, y, z), w in zip(places, which):
        k = names[w]; me, tall = T[k][rng.integers(len(T[k]))]; _, lo, hi = mix[k]; s = float(rng.uniform(lo, hi)) / tall; q = s * float(rng.uniform(.85, 1.15))
        inst(col, me, (float(x), float(y), float(z) - .4), (float(rng.normal(0, .03)), float(rng.normal(0, .03)), float(rng.uniform(0, 6.283))), (q, q, s), tag)


def spots(G, n, rng, ok=None, gap=0.0):
    """n random points of a grid (nv, nu, 3), even by area; ok(points, normal z) -> mask; gap = clearings of this size in metres"""
    e1, e2 = G[1:, :-1] - G[:-1, :-1], G[:-1, 1:] - G[:-1, :-1]; N = np.cross(e1, e2); area = np.linalg.norm(N, axis=2); nz = np.abs(N[:, :, 2]) / (area + 1e-9); P = G[:-1, :-1]; w = area.copy()
    if ok is not None: w *= ok(P, nz)
    if gap: w *= smooth(-.12, .10, fbm(P[:, :, 0] / gap, P[:, :, 1] / gap, P[:, :, 0] * 0 + .5, 3, 17))
    w = w.ravel(); assert w.sum() > 0; i, j = np.unravel_index(rng.choice(w.size, n, p=w / w.sum()), P.shape[:2]); u, v = rng.uniform(0, 1, (2, n, 1)); return P[i, j] + e1[i, j] * u + e2[i, j] * v


# ---------------------------------------------------------------- far land and sky
def ridges(col, base, eye, az0, az1, rows):
    """wooded ridges far away: rows = [(distance, height, roughness of the skyline)]; they stand in the haze"""
    m, n = material("film_ridge"); pos = n("NewGeometry").outputs["Position"]; c = n.mix(n.ramp(n.noise(pos, .02, 8, .7), .4, .62), (.010, .017, .015, 1), (.026, .034, .030, 1)); b = n("Bump", {"Height": n.noise(pos, .05, 8, .75), "Strength": 1.0, "Distance": 22.0})
    n("OutputMaterial", {"Surface": n("BsdfDiffuse", {"Color": c, "Normal": b.outputs[0]}).outputs[0]})
    for i, (dist, tall, rough) in enumerate(rows):
        a = np.radians(np.linspace(az0, az1, 1500)); k = np.linspace(0, 1, 26)[:, None]; s = a * dist; o = 0 * a + .5
        line = tall * np.clip(.62 + rough * fbm(s / 1500, o, o + i, 6, 200 + i), .12, 1.6) + 9 * np.abs(vnoise(s / 7.0, o, o, 210 + i))          # the crowns of the trees on the skyline
        r = dist * (1 + .25 * k); z = base + line[None] * np.sin(k * math.pi / 2) ** 1.3 * (1 - .15 * k) + 30 * fbm(s[None] / 260 + 0 * k, k * 6, 0 * k + i, 4, 220 + i) * k * (1 - k) * 4
        V = np.stack([eye[0] + r * np.sin(a)[None], eye[1] + r * np.cos(a)[None], z], -1); idx = np.arange(V.shape[0] * V.shape[1]).reshape(V.shape[:2])
        mesh_obj(col, "ridge", V.reshape(-1, 3), np.stack([idx[:-1, :-1], idx[:-1, 1:], idx[1:, 1:], idx[1:, :-1]], -1).reshape(-1, 4), m, shade_smooth=True)


def key(col, name, energy, skip=("-",), angle=2.0, az=-60, el=9):
    """the last sun after the rain, through the gap in the clouds: one direction and one colour for every shot (az 0 = +Y, minus = left). skip = first letters of the names of the volumes it does not light, else the whole sky glows; volumes that overlap must all be in the list or all out of it"""
    a, e = math.radians(az), math.radians(el); o = env.sun(col, name, (math.sin(a) * math.cos(e), math.cos(a) * math.cos(e), math.sin(e)), (1.0, .81, .64), energy, angle)
    c = bpy.data.collections.new(name + "_skip"); o.light_linking.receiver_collection = c
    for k in bpy.data.objects:
        if k.name.startswith(tuple(skip)): c.objects.link(k)
    for k in c.collection_objects: k.light_linking.link_state = "EXCLUDE"
    return o


def shades(col, az, el, open_at=(0, 0, 20), window=75.0, dark=.28, size=190.0):
    """shadows of the clouds on the land: a sheet with holes far out towards the sun, seen by shadow rays only. Round open_at the sun always comes through. Returns move(t)"""
    a, e = math.radians(az), math.radians(el); d = Vector((math.sin(a) * math.cos(e), math.cos(a) * math.cos(e), math.sin(e))); r = d.cross((0, 0, 1)).normalized(); u = r.cross(d); c = Vector(open_at) + d * 3500.0
    m, n = material("cloud_shades"); p = n("VectorMath", {0: n("NewGeometry").outputs["Position"], 1: tuple(c)}, operation="SUBTRACT").outputs[0]; x, y = (n("VectorMath", {0: p, 1: tuple(k)}, operation="DOT_PRODUCT").outputs["Value"] for k in (r, u))
    move = n("Value").outputs[0]; v = n("CombineXYZ", {0: n.math("ADD", x, move), 1: n.math("MULTIPLY", y, 1.6)}).outputs[0]; holes = n.ramp(n.noise(v, 1 / size, 4, .55), .45, .58)
    near = n.ramp(n.math("SQRT", n.math("ADD", n.math("MULTIPLY", x, x), n.math("MULTIPLY", y, y))), window * 1.5, window * .8); g = n("MapRange", {0: n.math("MAXIMUM", holes, near), 1: 0.0, 2: 1.0, 3: dark, 4: 1.0}).outputs[0]
    n("OutputMaterial", {"Surface": n("BsdfTransparent", {"Color": n("CombineXYZ", {0: g, 1: g, 2: g}).outputs[0]}).outputs[0]})
    o = env.mesh_obj(col, "cloud_shades", [tuple(c + r * i * 1100 + u * j * 420) for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))], [(0, 1, 2, 3)], m); o.visible_camera = o.visible_diffuse = o.visible_glossy = o.visible_transmission = o.visible_volume_scatter = False
    return lambda t: setattr(move, "default_value", 5.0 * t)


def swirl(n, x, y, photo, twist=1.2, depth=300.0, rot=0.0, contrast=1.8, tint=(1, 1, 1), hue=.6):
    """a real photographed cloud ceiling wound round the point (0, 0) of its plane: x, y = sockets, metres from the eye of the storm. depth = how many metres of cloud one step of the photo covers.
    Colour of about .10 in the middle of the clouds"""
    r = n.math("SQRT", n.math("ADD", n.math("ADD", n.math("MULTIPLY", x, x), n.math("MULTIPLY", y, y)), 1.0)); a = n.math("ADD", n.math("ADD", n.math("ARCTAN2", y, x), n.math("MULTIPLY", n.math("LOGARITHM", n.math("DIVIDE", r, 60.0), math.e), twist)), rot)
    r = n.math("PINGPONG", r, 2.6 * depth)      # never down to the land in the photo
    v = n("CombineXYZ", {0: n.math("MULTIPLY", r, n.math("COSINE", a)), 1: n.math("MULTIPLY", n.math("MULTIPLY", r, n.math("SINE", a)), -1.0), 2: depth}).outputs[0]
    f = os.path.join(env.CACHE, f"film_{photo}{'' if os.environ.get('FINAL') == '1' else '_m'}.exr"); t = n("TexEnvironment", {"Vector": v}); t.image = bpy.data.images.load(f, check_existing=True)
    grey = n("RGBToBW", {0: t.outputs[0]}).outputs[0]; c = n("SeparateXYZ", {0: n.mix(hue, n("CombineXYZ", {0: grey, 1: grey, 2: grey}).outputs[0], t.outputs[0])})
    return n("CombineXYZ", {i: n.math("MULTIPLY", n.math("POWER", n.math("MULTIPLY", c.outputs[i], 10.0), contrast), .1 * tint[i]) for i in range(3)}).outputs[0]


def sky(name, light_az, photo_lon, strength, contrast=1.25, tint=(1, 1, 1), low=(.055, .064, .072), drift=.10, squash=1.8, mist=.11):
    """the photographed sky turned so that photo longitude photo_lon stands at azimuth light_az (0 = +Y, minus = left). low = colour at the horizon, up to mist (sine of the elevation);
    squash: the clouds stand lower and farther. Returns at(t, degrees to turn further, strength)"""
    w = bpy.data.worlds.new("film_world"); bpy.context.scene.world = w; w.use_nodes = True; w.cycles.sampling_method = "MANUAL"; w.cycles.sample_map_resolution = 1024; n = Nodes(w.node_tree); ray = n("TexCoord").outputs["Generated"]; turn = n("Value"); base = math.radians(-(photo_lon - 90 - light_az))
    v = n("VectorRotate", {"Vector": n("VectorMath", {0: ray, 1: (1, 1, squash)}, operation="MULTIPLY").outputs[0], "Angle": turn.outputs[0]}, rotation_type="Z_AXIS").outputs[0]; t = n.t.nodes.new("ShaderNodeTexEnvironment"); n.t.links.new(v, t.inputs["Vector"])
    f = os.path.join(env.CACHE, f"film_{name}{'' if os.environ.get('FINAL') == '1' else '_m'}.exr"); assert os.path.exists(f), "run skyphoto.py"; t.image = bpy.data.images.load(f, check_existing=True)
    c = n("VectorMath", {0: t.outputs[0], "Scale": 10.0}, operation="SCALE").outputs[0]; x = n("SeparateXYZ", {0: c}); c = n("CombineXYZ", {i: n.math("MULTIPLY", n.math("POWER", x.outputs[i], contrast), .1 * strength * tint[i]) for i in range(3)}).outputs[0]
    z = n("SeparateXYZ", {0: ray}).outputs["Z"]; c = n.mix(n.ramp(z, mist, -.01), c, (*low, 1))
    bright = n("Value"); n("OutputWorld", {"Surface": n("Background", {"Color": c, "Strength": bright.outputs[0]}).outputs[0]})
    def at(s, more=0.0, boost=1.0): turn.outputs[0].default_value = base + math.radians(drift * s + more); bright.outputs[0].default_value = boost
    at(0); return at
