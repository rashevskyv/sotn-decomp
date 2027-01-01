"""The castle as loose shards.  c = Crumble(size=2.5, seed=1);  c.pose(offset, turn, scale).  Crumble(1.7, 3, near=f): for a camera among the shards (see there)
c.center (n,3) and c.rand (n,4) describe the shards. `python dust.py` checks the geometry."""
import os, sys
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))


def cut(P, tag, most):
    """splits triangles (n,3,3) at the longest edge until no edge is longer than `most`; tag = index of the first triangle"""
    done = []
    while len(P):
        e = np.linalg.norm(np.roll(P, -1, 1) - P, axis=2); k = e.argmax(1); big = e[np.arange(len(P)), k] > most
        done.append((P[~big], tag[~big])); P, tag, k = P[big], tag[big], k[big]; i = np.arange(len(P))
        a, b, c = P[i, k], P[i, (k + 1) % 3], P[i, (k + 2) % 3]; m = (a + b) / 2
        P = np.concatenate([np.stack([a, m, c], 1), np.stack([m, b, c], 1)]); tag = np.concatenate([tag, tag])
    return np.concatenate([d[0] for d in done]), np.concatenate([d[1] for d in done])


def cells(C, size, seed, box=None):
    """number of the nearest point of a shaken grid for every point C (n,3). box = (low, high) corner of everything: the same grid for several calls"""
    lo, hi = box if box is not None else (C.min(0), C.max(0)); rng = np.random.default_rng(seed); q = (C - lo) / size + 1; g = np.floor(q).astype(np.int64); dim = np.floor((hi - lo) / size + 1).astype(np.int64) + 2
    jit = rng.random((*dim, 3), np.float32); best = np.full(len(C), 9e9, np.float32); own = np.zeros(len(C), np.int64)
    for d in np.ndindex(3, 3, 3):
        k = g + np.array(d) - 1; p = k + jit[k[:, 0], k[:, 1], k[:, 2]]; r = ((p - q) ** 2).sum(1); w = r < best
        best[w] = r[w]; own[w] = np.ravel_multi_index(k[w].T, dim)
    return own


def ragged(P, tag, size, seed, box, near=None):
    """the triangles which lie across the border of two shards are cut small, so that the break has no long straight teeth"""
    for most in (size / 2,) + ((size / 4, size / 8) if near else ()):          # the finer steps would double the mesh of the whole castle: only where f(points) of near is true
        big = np.linalg.norm(np.roll(P, -1, 1) - P, axis=2).max(1) > most
        if most < size / 2: big[big] = near(P[big].mean(1))
        i = np.flatnonzero(big); own = cells(P[i].reshape(-1, 3), size, seed, box).reshape(-1, 3); i = i[(own != own[:, :1]).any(1)]
        rest = np.ones(len(P), bool); rest[i] = False; Q, k = cut(P[i], tag[i], most); P, tag = np.concatenate([P[rest], Q]), np.concatenate([tag[rest], k])
    return P, tag


def wild(p):
    """a number 0..1 that belongs to the place p"""
    w = np.sin(p @ np.array([12.9898, 78.233, 37.719])) * 43758.5; return w - np.floor(w)


def inward(V, tri):
    """the normal (length 1) of every point of a mesh"""
    A = V[tri]; f = np.cross(A[:, 1] - A[:, 0], A[:, 2] - A[:, 0]); N = np.stack([np.bincount(tri.ravel(), np.repeat(f[:, i], 3), len(V)) for i in range(3)], 1); return N / (np.linalg.norm(N, axis=1, keepdims=True) + 1e-9)


def rims(V, tri, deep, ok=True, least=.3, VN=None):
    """open edges of a mesh (V points, tri (n,3)) go inwards: shell of masonry with a thickness deep(points). ok = triangles that may get it, least = of this size, VN = normals of the points, else those of the faces. Returns new points (m,2,3), faces as (m,2) old points, triangle (m,)"""
    A = V[tri]; big = np.flatnonzero(np.linalg.norm(np.roll(A, -1, 1) - A, axis=2).max(1) * ok > least); T = tri[big].astype(np.int64); E = np.stack([T, np.roll(T, -1, 1)], 2).reshape(-1, 2); key = E.min(1) * len(V) + E.max(1)
    _, first, hits = np.unique(key, return_index=True, return_counts=True); e = first[hits == 1]; E, k = E[e], big[e // 3]; N = np.cross(V[tri[k, 1]] - V[tri[k, 0]], V[tri[k, 2]] - V[tri[k, 0]]); N /= np.linalg.norm(N, axis=1, keepdims=True) + 1e-9
    p = V[E]; return p - (N[:, None] if VN is None else VN[E]) * deep(p)[..., None], E, k


def pin(nt):
    """a photograph laid from three sides takes its side from the face as it is turned now, so on a shard that turns it smears to stripes. Here the side comes from the face at rest"""
    new = nt.nodes.new; at = new("ShaderNodeAttribute"); at.attribute_name = "side"; link = nt.links.new; got = {}
    for q in [q for q in nt.nodes if q.type == "TEX_IMAGE" and q.projection == "BOX" and q.inputs[0].links]:
        src = q.inputs[0].links[0].from_socket; key = src.node.name, src.name
        if key not in got:
            s, c = new("ShaderNodeSeparateXYZ"), new("ShaderNodeCombineXYZ"); link(src, s.inputs[0])
            for i, side in enumerate((1.0, 2.0)):          # wall that looks along x: y, z; along y: x, z; floor: y, x
                on, m = new("ShaderNodeMath"), new("ShaderNodeMix"); on.operation = "COMPARE"; link(at.outputs["Fac"], on.inputs[0]); on.inputs[1].default_value = side; on.inputs[2].default_value = .5
                link(on.outputs[0], m.inputs[0]); link(s.outputs[1 + i], m.inputs[2]); link(s.outputs[0], m.inputs[3]); link(m.outputs[0], c.inputs[i])
            got[key] = c.outputs[0]
        q.projection = "FLAT"; link(got[key], q.inputs[0])


def ride(m, pinned=False):
    """the pattern of a material travels with the body: places come from the attribute "rest", with pinned=True the sides of the photographs from "side" (sides())"""
    nt = m.node_tree; at = nt.nodes.new("ShaderNodeAttribute"); at.attribute_name = "rest"
    for l in [l for l in nt.links if l.from_node.type == "NEW_GEOMETRY" and l.from_socket.name == "Position"]: nt.links.new(at.outputs["Vector"], l.to_socket)
    if pinned: pin(nt)
    return m


def sides(me, A):
    """A = three points of every face at rest"""
    a = me.attributes.new("side", "FLOAT", "FACE"); a.data.foreach_set("value", np.abs(np.cross(A[:, 1] - A[:, 0], A[:, 2] - A[:, 0])).argmax(1).astype(np.float32))


def core():
    """the inside of a wall where it is broken: rubble and pale mortar"""
    from env import material
    import scan
    m, n = material("core"); pos = n("NewGeometry").outputs["Position"]; A = scan.surface(n, "rock_face", 3.4, pos, (1.0, .97, .92), .45); B = scan.surface(n, "mossy_stone_wall", 1.7, pos, (.90, .87, .82), .3)
    k = n.ramp(n.noise(pos, .7, 4, .6), .42, .58); mix = lambda i: n("Mix", {0: k, 2: A[i], 3: B[i]}).outputs[0]; tone = n("MapRange", {0: n.noise(pos, 1.6, 4, .65), 1: .3, 2: .7, 3: .5, 4: 1.35}).outputs[0]
    p = n("BsdfPrincipled", {"Base Color": n("VectorMath", {0: n.mix(k, A[0], B[0]), "Scale": tone}, operation="SCALE").outputs[0], "Roughness": .94, "Specular IOR Level": .2, "Normal": n("Bump", {"Height": mix(2), "Strength": .9, "Distance": .16}).outputs[0]}); n("OutputMaterial", {"Surface": p.outputs[0]}); return m


def spin(v, turn):
    """turns the vectors v (n,3) by turn (n,3) = axis * angle"""
    a = np.linalg.norm(turn, axis=1, keepdims=True); k = turn / np.maximum(a, 1e-9); c, s = np.cos(a), np.sin(a)
    return v * c + np.cross(k, v) * s + k * (k * v).sum(1, keepdims=True) * (1 - c)


def body(center, part, pivot, shift, turn):
    """offset and turn (n,3) for the shards of `part` (n, bool) which fly together as one piece; 0 for the others"""
    off = np.zeros((len(center), 3)); rot = np.zeros_like(off); rot[part] = turn; arm = center[part] - pivot; off[part] = pivot + spin(arm, rot[part]) + shift - center[part]
    return off, rot


class Crumble:
    def __init__(self, size=2.5, seed=1, near=None, solid=None):
        """near(points (n,3)) -> bool: for a camera among the shards. Every wall gets a closed, rough back, the photographs turn with the shard, and where near is true the shards are thicker and broken finer. solid(points) -> bool: a thin round tower, all its faces get the thickness, so it breaks like a full column"""
        import bpy
        keep = bpy.data.collections["castle"]; P, mat, smooth, slots, done = [], [], [], [], {}
        for o in list(keep.all_objects):
            if o.type != "MESH" or o.hide_render:
                continue
            me = o.data; me.calc_loop_triangles(); n = len(me.loop_triangles)
            if not n:
                continue
            co = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3); M = np.array(o.matrix_world, np.float32); co = co @ M[:3, :3].T + M[:3, 3]
            tri = np.empty(n * 3, np.int32); me.loop_triangles.foreach_get("vertices", tri); pi = np.empty(n, np.int32); me.loop_triangles.foreach_get("polygon_index", pi)
            mi = np.empty(len(me.polygons), np.int32); me.polygons.foreach_get("material_index", mi); sm = np.empty(len(me.polygons), bool); me.polygons.foreach_get("use_smooth", sm)
            own = [s.material for s in o.material_slots] or [None]; look = []
            for m in own:
                if m not in slots:
                    slots.append(m)
                look.append(slots.index(m))
            P.append(co[tri].reshape(-1, 3, 3)); mat.append(np.array(look)[np.minimum(mi[pi], len(look) - 1)]); smooth.append(sm[pi]); o.hide_render = True; done[me] = done.get(me, 0) + 1
        for me, k in done.items():                  # the whole castle is not needed any more: 1 GB less; plants that the land uses too stay
            if me.users == k: me.clear_geometry()
        print("NOTE crumble keeps", [me.name for me, k in done.items() if me.users != k])
        P, mat, smooth = np.concatenate(P), np.concatenate(mat), np.concatenate(smooth); long = np.linalg.norm(np.roll(P, -1, 1) - P, axis=2).max(1); wide = np.linalg.norm(np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]), axis=1) / (long + 1e-9)
        wall = (long > 1.2) & (wide > .45) & np.array([m is not None and m.name.split(".")[0] in ("stone", "slate", "trim") for m in slots])[mat]; wall |= solid(P.mean(1)) if solid else False          # only a wall gets a thickness, not a tile, a bar or a leaf
        P, tag = cut(P, np.arange(len(P)), size); box = P.min((0, 1)), P.max((0, 1))
        if near: i = near(P.mean(1)) & wall[tag]; Q, k = cut(P[i], tag[i], .55); P, tag = np.concatenate([P[~i], Q]), np.concatenate([tag[~i], k])
        P, tag = ragged(P, tag, size, seed, box, near); mat, smooth = mat[tag], smooth[tag]
        own = np.unique(cells(P.mean(1), size, seed, box), return_inverse=True)[1]; n = own.max() + 1; hits = np.bincount(own)
        self.center = np.stack([np.bincount(own, P.mean(1)[:, i]) / hits for i in range(3)], 1).astype(np.float32); self.rand = np.random.default_rng(seed + 1).random((n, 4), np.float32)
        V = P.reshape(-1, 3); q = np.round(V / .004).astype(np.int64) + (1 << 19); key = np.uint64(0)      # one vertex for the triangles of one shard which touch
        for part, k in zip((*q.T, np.repeat(own, 3)), (0x9E3779B97F4A7C15, 0xC2B2AE3D27D4EB4F, 0x165667B19E3779F9, 0xD6E8FEB86659FD93)):
            key = (key ^ (part.astype(np.uint64) * np.uint64(k))) * np.uint64(0xFF51AFD7ED558CCD); key ^= key >> np.uint64(31)
        _, first, inv = np.unique(key, return_index=True, return_inverse=True); self.shard = np.repeat(own, 3)[first]; V = V[first]; tri = inv.reshape(-1, 3); wall = wall[tag]; VN = None; deep = lambda p: .42 * (.55 + .9 * wild(p))
        if near: import land; slots.append(core()); VN = inward(V, tri[wall]); deep = lambda p: np.where(near(p.reshape(-1, 3)).reshape(p.shape[:-1]), .95, .5) * (1 + .55 * land.planes(p, (1.3, 1.3, 1.0), 71)[0] + .25 * (wild(p) - .5))
        R, E, k = rims(V, tri, deep, wall, *((0, VN) if near else ())); w = len(V); r = np.arange(len(R)) * 2 + w
        V = np.concatenate([V, R.reshape(-1, 3)]).astype(np.float32); self.shard = np.concatenate([self.shard, np.repeat(own[k], 2)]); self.arm = V - self.center[self.shard]; self.back = (R - V[E]).reshape(-1, 3).astype(np.float32); loops = np.concatenate([tri.ravel(), np.stack([E[:, 1], E[:, 0], r, r + 1], 1).ravel()]); mat = np.concatenate([mat, np.full(len(k), len(slots) - 1) if near else mat[k]]); smooth = np.concatenate([smooth, np.zeros(len(k), bool)]); t = len(P); self.lid = len(V); count = [np.full(t, 3), np.full(len(k), 4)]
        if near:                                    # the back: the points of the wall once more, inwards
            use, inv = np.unique(tri[wall], return_inverse=True); D = -VN[use] * deep(V[use])[:, None]; B = (V[use] + D).astype(np.float32); V = np.concatenate([V, B]); s = self.shard[use]; self.shard = np.concatenate([self.shard, s]); self.arm = np.concatenate([self.arm, B - self.center[s]]); self.back = np.concatenate([self.back, D.astype(np.float32)])
            loops = np.concatenate([loops, (inv.reshape(-1, 3)[:, ::-1] + self.lid).ravel()]); n2 = int(wall.sum()); mat = np.concatenate([mat, np.full(n2, len(slots) - 1)]); smooth = np.concatenate([smooth, np.zeros(n2, bool)]); count.append(np.full(n2, 3))
        count = np.concatenate(count); begin = np.cumsum(count) - count
        me = self.mesh = bpy.data.meshes.new("shards"); me.vertices.add(len(V)); me.loops.add(len(loops)); me.polygons.add(len(count))
        me.vertices.foreach_set("co", V.ravel()); me.loops.foreach_set("vertex_index", loops.astype(np.int32)); me.polygons.foreach_set("loop_start", begin.astype(np.int32))
        for m in slots:
            me.materials.append(m)
        me.polygons.foreach_set("material_index", mat.astype(np.int32)); me.polygons.foreach_set("use_smooth", smooth)
        a = me.attributes.new("rest", "FLOAT_VECTOR", "POINT"); a.data.foreach_set("vector", V.ravel())
        if near: sides(me, V[loops[begin[:, None] + np.arange(3)]]); me.attributes.new("velocity", "FLOAT_VECTOR", "POINT")
        me.update(calc_edges=True); me.validate()
        self.object = bpy.data.objects.new("shards", me); keep.objects.link(self.object)
        for m in filter(None, slots): ride(m, bool(near))
        print(f"NOTE crumble {n} shards, {t} triangles, {len(k)} rims, {len(count) - t - len(k)} backs, {len(V)} vertices")

    def pose(self, offset, turn, scale):
        """returns the points; those of a back that is folded away are nan. The thickness of a shard appears when it comes loose: some walls of the model are thin or face the other way, there it would stick out"""
        s = self.shard; w = len(s) - len(self.back); arm = self.arm.copy(); far = np.linalg.norm(offset, axis=1); free = np.clip(far / .6, 0, 1); lids = self.lid < len(s)
        if lids: free = np.where(far > 0, np.maximum(free, .12), 0)
        arm[w:] -= self.back * (1 - free[s[w:], None]).astype(np.float32); v = spin(arm * np.asarray(scale, np.float32)[s, None], np.asarray(turn, np.float32)[s]) + (self.center + offset).astype(np.float32)[s]
        if lids: k = self.lid + np.flatnonzero(free[s[self.lid:]] == 0); v[k] = self.center[s[k]]          # the back of a shard that still sits in the wall is folded away: it would lie in the face
        self.mesh.vertices.foreach_set("co", v.astype(np.float32).ravel()); self.mesh.update()
        if lids: v[k] = np.nan
        return v

    def blur(self, before, after):
        """speed of the points for the motion blur, from two poses that lie two frames of 1/24 s apart"""
        self.mesh.attributes["velocity"].data.foreach_set("vector", np.nan_to_num((after - before) * 12).astype(np.float32).ravel())


if __name__ == "__main__":
    T = np.random.default_rng(0).random((50, 3, 3)) * 9; A, k = cut(T, np.arange(50), 2.0)
    area = lambda P: np.linalg.norm(np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]), axis=1) / 2
    assert np.allclose(np.bincount(k, area(A)), area(T)) and np.linalg.norm(np.roll(A, -1, 1) - A, axis=2).max() <= 2.0
    assert np.allclose(spin(np.array([[1., 0, 0]]), np.array([[0, 0, np.pi / 2]])), [[0, 1, 0]]); box = A.min((0, 1)), A.max((0, 1)); c = cells(A.mean(1), 2.5, 1, box); assert (c[:9] == cells(A.mean(1)[:9], 2.5, 1, box)).all()
    B, j = ragged(A, k, 2.5, 1, box); assert len(B) > len(A) and np.allclose(np.bincount(j, area(B)), area(T))
    R, E, j = rims(np.array([[0., 0, 0], [1, 0, 0], [1, 1, 0], [0, 1, 0]]), np.array([[0, 1, 2], [0, 2, 3]]), lambda p: .55 + .9 * wild(p)); assert len(R) == 4 and (R[:, :, 2] < -.5).all() and (R[:, :, 2] > -1.5).all()      # a square plate: four edges, all go down
    assert np.allclose(inward(np.array([[0., 0, 0], [1, 0, 0], [1, 1, 0]]), np.array([[0, 1, 2]])), [0, 0, 1])
    C = np.array([[1., 0, 0], [5, 5, 5]]); o, r = body(C, np.array([True, False]), np.zeros(3), (0, 0, 7), (0, 0, np.pi / 2)); assert np.allclose(C + o, [[0, 1, 7], [5, 5, 5]]) and not r[1].any()
    print("dust ok")
