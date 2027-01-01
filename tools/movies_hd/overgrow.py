"""Growth on the old castle: ivy grown on the finished meshes, tufts and small trees on the ledges and the wall foot.
Roots are snapped to the castle with a BVH. Each stem is a random walk, pushed up (hanging ones down), re-snapped to the
surface at every step, and stopped at windows. Leaves are quads in merged chunk meshes. Fixed seeds: same plants every run."""
import math, random
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
import castle, env, land, scan

IVY_A, IVY_B = (.42, .52, .33), (.62, .58, .38)      # green brown, per chunk the tint changes (ObjectInfo random)
DRY_A, DRY_B = (.90, .50, .28), (.70, .42, .22)
UP = np.array((0, 0, 1.0))
STEP = .3            # growth step, m
LEAF_M = 55          # leaves per metre of stem, on average (about 1.1 M leaves: 2.2 M triangles)
CHUNKS = 12
FAR = False           # shots from 400 m and more: a fifth of the leaves, each of them larger


def surface(col):
    """one BVH of all castle triangles (world space) and the material of each triangle"""
    V, F, M, base = [], [], [], 0
    for o in col.objects:
        if o.type != "MESH":
            continue
        me = o.data; me.calc_loop_triangles()
        co = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3).astype(float)
        W = np.array(o.matrix_world, float); co = co @ W[:3, :3].T + W[:3, 3]
        nt = len(me.loop_triangles)
        vi = np.empty(nt * 3, np.int32); me.loop_triangles.foreach_get("vertices", vi)
        pi = np.empty(nt, np.int32); me.loop_triangles.foreach_get("polygon_index", pi)
        pm = np.empty(len(me.polygons), np.int32); me.polygons.foreach_get("material_index", pm)
        V.append(co); F.append(vi.reshape(-1, 3) + base); M.append(pm[pi]); base += len(co)
    V, F, M = np.concatenate(V), np.concatenate(F), np.concatenate(M)
    return BVHTree.FromPolygons(V.tolist(), F.tolist()), M


def hit_on(tree, p, n, reach=6.0):
    """where a ray from 3 m out along n, pointing back at the castle, meets the surface: (point, normal, triangle) or None"""
    loc, nrm, idx, _ = tree.ray_cast(Vector(p + n * 3), Vector(-n), reach)
    return None if idx is None else (np.array(loc), np.array(nrm), idx)


def roots(tree, data, rng):
    """(point, normal, bias, cap) of each stem start: climbing from the foot, some higher up, hanging from the parapets"""
    wall = data["wall"]; P = np.array(wall["points"], float); z0, z1 = wall["bottom_z"], wall["top_z"]; out = []
    for i, p in enumerate(P):
        d = P[(i + 1) % len(P)] - p; L = np.linalg.norm(d); u = d / L; o = np.array((u[1], -u[0], 0.0))
        for t in np.arange(0, L, 1.5):
            if rng.random() > .5:
                continue
            z = z0 + rng.uniform(0, 2.0) if rng.random() < .85 else z0 + rng.uniform(4, 12)
            h = hit_on(tree, np.array((p[0] + u[0] * t, p[1] + u[1] * t, z)), o)
            if h is not None:
                out.append((h[0], h[1], UP, z1))
                if rng.random() < .5:                              # a second stem beside it: a clump
                    h2 = hit_on(tree, np.array((p[0] + u[0] * (t + .5), p[1] + u[1] * (t + .5), z)), o)
                    if h2 is not None:
                        out.append((h2[0], h2[1], UP, z1))
        for t in np.arange(0, L, 12.0):                       # dead vines hanging from the parapet
            if rng.random() < .2:
                h = hit_on(tree, np.array((p[0] + u[0] * (t + 6), p[1] + u[1] * (t + 6), z1 - .6)), o)
                if h is not None:
                    out.append((h[0], h[1], -UP, z1 - 20))
    for _ in range(6):                                        # a few big masses: 8-15 m wide, from the foot to the parapet
        i = int(rng.integers(len(P))); p = P[i]; d = P[(i + 1) % len(P)] - p; L = np.linalg.norm(d)
        if L < 18:
            continue
        u = d / L; o = np.array((u[1], -u[0], 0.0)); t0 = rng.uniform(0, L - 16); w = rng.uniform(8, 15)
        for t in np.arange(t0, t0 + w, .6):
            h = hit_on(tree, np.array((p[0] + u[0] * t, p[1] + u[1] * t, z0 + rng.uniform(0, 3))), o)
            if h is not None:
                out.append((h[0], h[1], UP, z1))
    for d in data["parts"]:                                   # lower towers, not the keep
        if d["kind"] not in ("round_tower", "turret") or d["id"] == "keep" or not d.get("rings") or rng.random() > .6:
            continue
        r, c = d["r"], np.array((d["x"], d["y"]))
        lo = min(z for z, q in d["rings"] if q > 0)
        for _ in range(int(rng.integers(6, 15))):
            a = rng.uniform(0, 2 * math.pi); n = np.array((math.cos(a), math.sin(a), 0.0))
            h = hit_on(tree, np.array((c[0] + n[0] * (r + .6), c[1] + n[1] * (r + .6), lo + rng.uniform(0, 4))), n)
            if h is not None:
                out.append((h[0], h[1], UP, d["z1"] - 2))
    return out


def grow(tree, M, starts, rnd):
    """random walks: returns segments (a, b, normal at b, root index, depth). Stops at windows (GLASS, WARM), at caps, on the ground."""
    tips = []                                                   # [pos, dir, remaining, depth, root, bias, cap]
    for k, (p, n, bias, cap) in enumerate(starts):
        tips.append([p, np.array([0, 0, 1.0]), rnd.uniform(12, 35) if bias[2] > 0 else rnd.uniform(4, 12), 0, k, bias, cap])
    segs = []
    for step in range(int(36 / STEP)):
        nxt = []
        for pos, d, rem, dep, k, bias, cap in tips:
            v = d * .45 + np.array([rnd.gauss(0, .7) for _ in range(3)]) + bias * .3
            v = v / (np.linalg.norm(v) + 1e-9)
            q = pos + v * STEP
            loc, nrm, idx, dist = tree.find_nearest(Vector(q.tolist()), 1.2)
            if idx is None or M[idx] in (castle.GLASS, castle.WARM) or loc[2] > cap:
                continue
            nrm = np.array(nrm); new = np.array(loc) + nrm * .04
            segs.append((pos, new, nrm, k, dep))
            rem -= STEP
            if rem > 0:
                nxt.append([new, v - nrm * (v @ nrm), rem, dep, k, bias, cap])
            if dep < 3 and rem > 4 and rnd.random() < .05:      # side branch
                s = np.array([rnd.gauss(0, 1) for _ in range(3)]); s = s - nrm * (s @ nrm)
                nxt.append([new, s / (np.linalg.norm(s) + 1e-9), rnd.uniform(3, 12), dep + 1, k, bias, cap])
        tips = nxt
        if not tips:
            break
    return segs


def leaves_of(segs, rng, dry_p=.25):
    """leaves along the segments: normals near the wall normal (25-40 degrees), standing 3-25 cm off, denser in clumps"""
    A = np.array([s[0] for s in segs]); B = np.array([s[1] for s in segs]); N = np.array([s[2] for s in segs]); K = np.array([s[3] for s in segs])
    ln = np.linalg.norm(B - A, axis=1)
    cnt = rng.poisson(ln * LEAF_M * rng.uniform(.5, 1.5, len(ln)))
    seg = np.repeat(np.arange(len(segs)), cnt); t = rng.uniform(0, 1, len(seg))[:, None]
    base = A[seg] + (B - A)[seg] * t
    n = N[seg] + rng.normal(0, .5, (len(seg), 3)); n /= np.linalg.norm(n, axis=1, keepdims=True)
    r = rng.normal(size=(len(seg), 3)); e1 = r - n * (r * n).sum(1, keepdims=True); e1 /= np.linalg.norm(e1, axis=1, keepdims=True)
    e2 = np.cross(n, e1)
    L = rng.uniform(.2, .34, len(seg))[:, None]; W = L * rng.uniform(.55, .8, len(seg))[:, None]
    c = base + n * rng.uniform(.03, .25, len(seg))[:, None]
    v = np.stack([c - e1 * L / 2, c + e2 * W / 2 + n * W * .15, c + e1 * L / 2, c - e2 * W / 2 + n * W * .15], 1)
    return v, K[seg], rng.random(len(seg)) < dry_p


def mesh_quads(name, V, dry, mats):
    """quads with the leaf UV (tip at the top) and a material index per leaf"""
    m = len(V); me = bpy.data.meshes.new(name)
    me.from_pydata(V.reshape(-1, 3).tolist(), [], (4 * np.arange(m)[:, None] + np.arange(4)).tolist())
    for mt in mats:
        me.materials.append(mt)
    me.polygons.foreach_set("material_index", dry.astype(np.int32))
    uv = me.uv_layers.new(name="UVMap")
    uv.data.foreach_set("uv", np.tile(np.array([.5, 0, 1, .5, .5, 1, 0, .5], float), m))
    me.update(); return me


def stems_mesh(name, segs, mat):
    """thin strips along the segments (2 cm half width, across the wall)"""
    A = np.array([s[0] for s in segs]); B = np.array([s[1] for s in segs]); N = np.array([s[2] for s in segs])
    w = np.cross(N, B - A); w = w / (np.linalg.norm(w, axis=1, keepdims=True) + 1e-9) * .02
    v = np.stack([A + w, A - w, B - w, B + w], 1).reshape(-1, 3); m = len(segs)
    me = bpy.data.meshes.new(name); me.from_pydata(v.tolist(), [], (4 * np.arange(m)[:, None] + np.arange(4)).tolist()); me.materials.append(mat)
    me.update(); return me


def build(col, data):
    rnd = random.Random(11); nprng = np.random.default_rng(11)
    tree, M = surface(col)
    starts = roots(tree, data, nprng)
    segs = grow(tree, M, starts, rnd)
    print(f"OVERGROW roots={len(starts)} segments={len(segs)} stem_m={sum(np.linalg.norm(s[1]-s[0]) for s in segs):.0f}")
    diff_alpha = land.pick(scan.grab("island_tree_02", "island_tree_02_LOD1"), "leaves_diff", "leaves_alpha")
    ivy_leaf = land.leaf("ivy_leaf", diff_alpha["leaves_diff"], diff_alpha["leaves_alpha"], IVY_A, IVY_B, .45)
    ivy_dry = land.leaf("ivy_dry", diff_alpha["leaves_diff"], diff_alpha["leaves_alpha"], DRY_A, DRY_B, .45)
    stem = castle.plain_mat("ivy_stem", (.10, .12, .07), .7)
    castle.obj(col, "ivy_stems", stems_mesh("ivy_stems", segs, stem), pid=6)
    V, K, dry = leaves_of(segs, nprng)
    if FAR:
        V, K, dry = V[::5], K[::5], dry[::5]; mid = V.mean(1, keepdims=True); V = mid + (V - mid) * 2.1
    chunk = K % CHUNKS
    for c in range(CHUNKS):
        sel = chunk == c
        if sel.any():
            castle.obj(col, f"ivy_{c}", mesh_quads(f"ivy_{c}", V[sel], dry[sel], [ivy_leaf, ivy_dry]), pid=6)
    print(f"OVERGROW leaves={len(V)}")
    # tufts on the wall foot and on the parapets; the scanned plants are instances
    fern = scan.grab("fern_02", "fern_02_a"); shrub = scan.grab("shrub_03", "shrub_03_a_LOD1"); shrub4 = scan.grab("shrub_04", "shrub_04_a_LOD1")
    grass = [scan.grab("grass_medium_01", f"grass_medium_01_{k}_LOD1") for k in ("tall_a", "mid_a", "small_a")]
    foot = [r[0] for r in starts if r[2][2] > 0][::4][:70]
    for p in foot:
        g = grass[nprng.integers(3)] if nprng.random() < .6 else (fern if nprng.random() < .6 else shrub)
        s = float(nprng.uniform(.8, 1.4))
        env.inst(col, g, tuple(p.tolist()), (0, 0, float(nprng.uniform(0, 6.28))), (s, s, s), "tuft")
    wall = data["wall"]; z1 = wall["top_z"]; top = []
    P = np.array(wall["points"], float)
    for i, p in enumerate(P):
        d = P[(i + 1) % len(P)] - p; L = np.linalg.norm(d); u = d / L
        for t in np.arange(0, L, 4.0):
            if nprng.random() < .3:
                loc, nrm, idx, _ = tree.ray_cast(Vector((p[0] + u[0] * t, p[1] + u[1] * t, z1 + 4)), Vector((0, 0, -1)), 12.0)
                if idx is not None and nrm[2] > .6:
                    top.append(tuple(np.array(loc)))
    top = np.array(top) if top else np.zeros((0, 3))
    for p in top[::3]:
        g = shrub4 if nprng.random() < .5 else shrub
        s = float(nprng.uniform(.7, 1.2))
        env.inst(col, g, tuple(p.tolist()), (0, 0, float(nprng.uniform(0, 6.28))), (s, s, s), "tuft")
    if len(top):
        land.plant(col, top[::max(1, len(top) // 20)][:20], {"young": (.6, 1.5, 4.0), "bush": (.4, 1.5, 3.0)}, nprng, lod=1, tag="tree")
    print(f"OVERGROW tufts={len(foot) + len(top[::3])} tops={len(top)}")
