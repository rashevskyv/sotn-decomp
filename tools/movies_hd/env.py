"""Environment of Dracula's castle: cliff, lake, long bridge, mist, sky, moon, lightning, bats.

build(col, shot)  shot in {"lake", "orbit", "towers"}
flash(frame)      frame = movie frame of OPN_WS at 15 fps (37 s -> 555). Sets light, sky,
                  bolt and bats for that frame, returns the lightning strength 0..1.

Test: blender -b --factory-startup -P env.py -- --shot lake --res 640x360 --spp 24 --out tmp/x.png
"""
import hashlib
import inspect
import json
import math
import os
import sys

import bpy
import bmesh
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
CACHE = os.path.join(HERE, "cache")
LAKE_Z = -150.0
ROCK_TOP = -17.0  # the curtain wall goes down to -23, the rock covers its foot
# direction TO the moon: behind (+Y) and left (-X) of the start of the orbit
MOON = np.array((-0.50, 0.80, 0.34)) / np.linalg.norm((-0.50, 0.80, 0.34))
# wall footprint, used when castle.json is missing
WALL = [(-55, -30), (-30, -55), (20, -58), (55, -35), (62, 10), (40, 50), (-10, 62), (-48, 35)]
# lightning measured in OPN_WS, frame by frame: second, then the strength of this and the next frames (15 a second)
FLASH = [(37.40, .06, 1, .75, .95, .80, .60, .72, .62, .54, .45, .36, .25, .14, .05), (42.73, .8, 1, 1, .8, 1, 1, 1, 1, 1, .6), (44.33, .8, 1, 1, .5, 1, .5), (45.20, .6, .2, 1, .7), (45.93, .4, .4, .4, .8, .8, .7, .5, .5, .4, .5, .5, .5, .5, .6, 1, .9, .7, .9, .9, .9, .8, .8, .6, .4),
         (48.73, 1, .8, .5, .4, .6, .8, .8, .8, .7, .5, .3), (52.20, .10, .09, .08, .05, .04, .07) + (.07,) * 12 + (.05, .03), (54.33, .45, .15, 1, .97, .70, .07, .03), (56.40, .70, .45, .05, 1, .80, .05, .95, .75)]
FILL = 0.5                          # soft front light
_state = {}


# ---------------------------------------------------------------- noise (numpy)
def _hash(ix, iy, iz, seed):
    h = (ix * 374761393 + iy * 668265263 + iz * 1274126177 + seed * 1442695041) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1103515245) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFFFF).astype(np.float32) / 16777215.0


def vnoise(x, y, z, seed=0):
    """value noise, -1..1"""
    ix, iy, iz = (np.floor(a).astype(np.int64) for a in (x, y, z))
    fx, fy, fz = ((a - i).astype(np.float32) for a, i in ((x, ix), (y, iy), (z, iz)))
    fx, fy, fz = (f * f * (3 - 2 * f) for f in (fx, fy, fz))
    r = 0
    for dz, wz in ((0, 1 - fz), (1, fz)):
        for dy, wy in ((0, 1 - fy), (1, fy)):
            for dx, wx in ((0, 1 - fx), (1, fx)):
                r = r + _hash(ix + dx, iy + dy, iz + dz, seed) * (wx * wy * wz)
    return r * 2 - 1


def fbm(x, y, z, octaves=4, seed=0):
    r, a = 0, 0.5
    for o in range(octaves):
        r = r + a * vnoise(x, y, z, seed + o)
        x, y, z, a = x * 2.03, y * 2.03, z * 2.03, a * 0.5
    return r


def worley(x, y, z, seed=0):
    """F1, F2 and a random value of the nearest cell"""
    ix, iy, iz = (np.floor(a).astype(np.int64) for a in (x, y, z))
    f1 = np.full(x.shape, 9.0, np.float32)
    f2 = f1.copy()
    cell = np.zeros(x.shape, np.float32)
    sx, sy, sz = (np.where(a - i > 0.5, 1, -1) for a, i in ((x, ix), (y, iy), (z, iz)))
    for dz in (0, 1):  # ponytail: only the 8 nearest cells, rare wrong F2 is invisible on rock
        for dy in (0, 1):
            for dx in (0, 1):
                cx, cy, cz = ix + dx * sx, iy + dy * sy, iz + dz * sz
                d = ((cx + _hash(cx, cy, cz, seed) - x) ** 2 + (cy + _hash(cx, cy, cz, seed + 1) - y) ** 2
                     + (cz + _hash(cx, cy, cz, seed + 2) - z) ** 2).astype(np.float32)
                near = d < f1
                f2 = np.where(near, f1, np.minimum(f2, d))
                cell = np.where(near, _hash(cx, cy, cz, seed + 3), cell)
                f1 = np.where(near, d, f1)
    return np.sqrt(f1), np.sqrt(f2), cell


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


# ---------------------------------------------------------------- mesh, material helpers
def mesh_obj(col, name, verts, faces, mat=None, shade_smooth=False):
    """verts (n,3), faces (m,k) numpy, k = 3 or 4"""
    verts = np.asarray(verts, np.float32)
    faces = np.asarray(faces, np.int32)
    m, k = faces.shape
    me = bpy.data.meshes.new(name)
    me.vertices.add(len(verts))
    me.vertices.foreach_set("co", verts.ravel())
    me.loops.add(m * k)
    me.loops.foreach_set("vertex_index", faces.ravel())
    me.polygons.add(m)
    me.polygons.foreach_set("loop_start", np.arange(0, m * k, k, dtype=np.int32))
    if shade_smooth:
        me.polygons.foreach_set("use_smooth", np.ones(m, bool))
    else:
        me.shade_flat()  # a new mesh is smooth by default since Blender 4.1: rock looked like melted wax
    me.update(calc_edges=True)
    if mat:
        me.materials.append(mat)
    ob = bpy.data.objects.new(name, me)
    col.objects.link(ob)
    return ob


def inst(col, me, loc, rot=(0, 0, 0), scale=(1, 1, 1), name="i"):
    ob = bpy.data.objects.new(name, me)
    ob.location, ob.rotation_euler, ob.scale = loc, rot, scale
    col.objects.link(ob)
    return ob


class Nodes:
    """tiny helper: n(type, inputs{}, **attributes) -> node"""

    def __init__(self, tree):
        self.t = tree
        tree.nodes.clear()

    def __call__(self, kind, inp=None, **attr):
        n = self.t.nodes.new("ShaderNode" + kind)
        for k, v in attr.items():
            setattr(n, k, v)
        for k, v in (inp or {}).items():
            if isinstance(v, bpy.types.NodeSocket):
                self.t.links.new(v, n.inputs[k])
            else:
                n.inputs[k].default_value = v
        return n

    def math(self, op, a, b=0.0, clamp=False):
        return self("Math", {0: a, 1: b}, operation=op, use_clamp=clamp).outputs[0]

    def mix(self, fac, a, b):
        n = self("Mix", data_type="RGBA")
        for i, v in ((0, fac), (6, a), (7, b)):
            if isinstance(v, bpy.types.NodeSocket):
                self.t.links.new(v, n.inputs[i])
            else:
                n.inputs[i].default_value = v
        return n.outputs[2]

    def ramp(self, fac, lo, hi):
        return self("MapRange", {0: fac, 1: lo, 2: hi}, interpolation_type="SMOOTHSTEP").outputs[0]

    def noise(self, vec, scale, detail=4.0, rough=0.55, stretch=None):
        if stretch:
            vec = self("VectorMath", {0: vec, 1: stretch}, operation="MULTIPLY").outputs[0]
        return self("TexNoise", {"Vector": vec, "Scale": scale, "Detail": detail, "Roughness": rough}).outputs["Fac"]


def material(name):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    return m, Nodes(m.node_tree)


def simple(name, color, rough=0.8, emit=None, strength=0.0):
    m, n = material(name)
    p = n("BsdfPrincipled", {"Base Color": (*color, 1), "Roughness": rough})
    if emit:
        p.inputs["Emission Color"].default_value = (*emit, 1)
        p.inputs["Emission Strength"].default_value = strength
    n("OutputMaterial", {"Surface": p.outputs[0]})
    return m


def stone_material():
    m, n = material("env_stone")
    pos = n("NewGeometry").outputs["Position"]
    col = n.mix(n.noise(pos, 0.3, 5), (0.035, 0.032, 0.040, 1), (0.11, 0.095, 0.105, 1))
    brick = n("TexBrick", {"Vector": n("CombineXYZ", {0: n("SeparateXYZ", {0: pos}).outputs[0],
                                                       1: n("SeparateXYZ", {0: pos}).outputs[2]}).outputs[0],
                           "Scale": 1.0, "Mortar Size": 0.06, "Brick Width": 2.2, "Row Height": 0.9})
    bump = n("Bump", {"Height": brick.outputs["Fac"], "Strength": 0.6, "Distance": -0.25})
    p = n("BsdfPrincipled", {"Base Color": col, "Roughness": 0.55, "Normal": bump.outputs[0]})
    n("OutputMaterial", {"Surface": p.outputs[0]})
    return m


# ---------------------------------------------------------------- cliff
def wall_points():
    for name in ("castle.json", os.path.join("..", "..", "codex", "c228_out", "castle.json")):
        try:
            with open(os.path.join(HERE, name), encoding="utf-8") as f:
                pts = [(p[0], p[1]) for p in json.load(f)["wall"]["points"]]
            if len(pts) > 2:
                return pts
        except (OSError, KeyError, ValueError, TypeError, IndexError):
            pass
    return WALL


def hull(points):
    pts = sorted(set((float(x), float(y)) for x, y in points))

    def half(seq):
        out = []
        for p in seq:
            while len(out) > 1 and ((out[-1][0] - out[-2][0]) * (p[1] - out[-2][1])
                                    - (out[-1][1] - out[-2][1]) * (p[0] - out[-2][0])) <= 0:
                out.pop()
            out.append(p)
        return out[:-1]

    return np.array(half(pts) + half(pts[::-1]))  # counter-clockwise


def outline(shot, n):
    """n points round the promontory, with normals"""
    wall = wall_points()
    tail = ([(175, -22), (330, 25), (560, 150), (640, 330), (420, 330), (170, 190)] if shot == "lake"
            else [(122, 63), (116, 78), (90, 95), (30, 80)])  # shelf under spur_wall, spur_tower
    h = hull(wall + tail)
    h = np.vstack([h, h[:1]])
    length = np.r_[0, np.cumsum(np.linalg.norm(np.diff(h, axis=0), axis=1))]
    # more points near the castle and on the front face
    fine = np.linspace(0, length[-1], 4000, endpoint=False)
    fx, fy = np.interp(fine, length, h[:, 0]), np.interp(fine, length, h[:, 1])
    weight = 1.0 / (1 + np.maximum(np.hypot(fx, fy) - 90, 0) / 110) * np.where(fy < 90, 1.0, 0.35)
    cw = np.cumsum(weight)
    s = np.interp(np.linspace(0, cw[-1], n, endpoint=False), cw, fine)
    p = np.stack([np.interp(s, length, h[:, 0]), np.interp(s, length, h[:, 1])], 1)
    # smooth normals from a wide window of the arc
    a = np.stack([np.interp((s - 12) % length[-1], length, h[:, i]) for i in (0, 1)], 1)
    b = np.stack([np.interp((s + 12) % length[-1], length, h[:, i]) for i in (0, 1)], 1)
    t = b - a
    normal = np.stack([t[:, 1], -t[:, 0]], 1)
    return p, normal / np.linalg.norm(normal, axis=1)[:, None]


def top_height(x, y):
    d = np.maximum(np.hypot(x, y) - 135, 0)
    return ROCK_TOP - np.minimum(d * 0.13, 55) + fbm(x / 34, y / 34, x * 0 + 0.5, 4, 40) * 14 * smooth(0, 60, d)


def cliff(col, shot, mat):
    nu, nv = 2000, 520
    base, nrm = outline(shot, nu)
    t = np.linspace(0, 1, nv)[:, None]  # 0 = top
    top = top_height(base[:, 0], base[:, 1])
    # under the curtain wall the rock stands 1-4 m in front of the face and hides its foot: a broken line
    # between z = -6 and -16. At the wall towers it stays low and back, their pointed ends hang in front.
    arc = np.r_[0, np.cumsum(np.linalg.norm(np.diff(base, axis=0), axis=1))].astype(np.float32)
    _, _, step = worley(arc / 6.5, arc * 0 + 0.5, arc * 0 + 0.5, 90)
    line = -10.5 + (step - 0.5) * 7 + 3.0 * fbm(arc / 9, arc * 0 + 1.5, arc * 0 + 0.5, 3, 91) + 1.2 * vnoise(arc / 1.7, arc * 0, arc * 0, 92)
    line = np.clip(line, -16, -6)
    towers = np.array(wall_points())[[0, 1, 2, 3, -1]]  # the corners A-E carry wall towers
    near = np.sqrt(((base[:, None, :] - towers[None]) ** 2).sum(-1)).min(1)
    free = np.exp(-(near / 5.0) ** 6)
    notched = np.exp(-((((base[:, 0] + 2.15) ** 2 + (base[:, 1] + 36.3) ** 2) / 4.0) ** 2))  # notch_BC
    built = smooth(100.0, 80.0, np.hypot(base[:, 0], base[:, 1]))  # only where the curtain wall is
    top = top + built * (line * (1 - notched) - 20.0 * notched - top)
    front = 1.5 + 1.2 * vnoise(arc / 4.5, arc * 0 + 2.5, arc * 0, 93)
    free = np.maximum(free, notched)
    front = front * (1 - free) - 1.8 * free
    z = top[None, :] + (LAKE_Z - 6 - top[None, :]) * t
    x = np.broadcast_to(base[:, 0], z.shape).copy()
    y = np.broadcast_to(base[:, 1], z.shape).copy()
    wx = x + 9 * vnoise(x / 30, y / 30, z / 45, 7)  # domain warp
    wy = y + 9 * vnoise(x / 30, y / 30, z / 45, 8)
    wz = z + 4 * vnoise(x / 17, y / 17, z / 17, 9)

    # big buttresses and gullies
    d = fbm(wx / 62, wy / 62, z / 260, 3, 1) * 34
    d += (0.5 - np.abs(fbm(wx / 27, wy / 27, z / 150, 3, 4))) ** 2 * 34 - 5
    # tall broken columns
    f1, f2, cell = worley(wx / 11.5, wy / 11.5, wz / 62, 11)
    d += (cell - 0.5) * 13.0 - 6.0 * (1 - smooth(0.02, 0.26, f2 - f1))
    # blocks
    f1, f2, cell = worley(wx / 4.6, wy / 4.6, wz / 10.5, 21)
    d += (cell - 0.5) * 2.6 - 1.2 * (1 - smooth(0.02, 0.18, f2 - f1))
    # ledges: a saw tooth in z, each ledge sticks out and then goes back
    lz = wz / 23 + 0.8 * vnoise(x / 40, y / 40, z / 90, 30)
    saw = lz - np.floor(lz)
    d += (smooth(0.0, 0.85, 1 - saw) - 0.5) * 4.5 * smooth(-0.3, 0.35, vnoise(x / 28, y / 28, z / 23, 31))
    d += fbm(wx / 3.1, wy / 3.1, wz / 5.5, 4, 50) * 0.9

    # cliff rock: flat faces 2-5 m with sharp breaks (vertical columns, stepped ledges), and calm areas
    s2 = np.broadcast_to(arc, z.shape)
    zero = s2 * 0 + 0.5
    f1, f2, cell = worley(s2 / 3.6 + 0.6 * vnoise(x / 8, y / 8, z / 14, 95), zero, z / 17 + 0.3 * vnoise(x / 5, y / 5, z / 9, 96), 98)
    facet = (cell - 0.5) * 1.5 - 0.6 * (1 - smooth(0.0, 0.07, f2 - f1))
    _, _, ledge = worley(s2 / 6.5 + 0.4 * vnoise(x / 6, y / 6, z / 6, 97), zero, z / 3.8 + 0.45 * vnoise(s2 / 7, zero, z / 19, 94), 99)
    facet += (ledge - 0.5) * 0.9
    f1, f2, _ = worley(wx / 1.1, wy / 1.1, wz / 2.6, 100)  # cracks 0.5-1.5 m, only in some areas
    facet -= 0.18 * (1 - smooth(0.02, 0.13, f2 - f1)) * smooth(0.05, 0.3, vnoise(x / 9, y / 9, z / 9, 101))
    # profile: close to the top the face stands just in front of the wall, lower down it is free
    depth = np.clip((ROCK_TOP - z) / (ROCK_TOP - LAKE_Z), 0, 1)
    profile = -7.0 * np.sin(np.clip(depth * 1.5, 0, 1) * math.pi) + 26 * smooth(0.55, 1.0, depth) ** 1.5
    grow = smooth(0.0, 1.0, (-z - 24.0) / 22.0)
    under = front[None, :] + np.clip(d * 0.04, -0.3, 0.3)
    d = under * (1 - grow) + (d + profile) * grow + facet
    # hollow under the spur tower
    d -= 6.0 * np.exp(-((((base[None, :, 0] - 118.1) ** 2 + (base[None, :, 1] - 64.9) ** 2) / 26.0) ** 2)) * (1 - smooth(0.11, 0.24, depth))
    # the dark crevice under the gap notch_BC
    notch = ((base[None, :, 0] + 2.15) ** 2 + (base[None, :, 1] + 36.3) ** 2) / (4.0 + 14 * depth)
    d -= 11.0 * np.exp(-notch) * (1 - smooth(0.45, 0.75, depth))
    x += nrm[:, 0] * d
    y += nrm[:, 1] * d
    z = z + smooth(0.02, 0.2, t) * fbm(x / 9, y / 9, z / 9, 3, 60) * 2.5

    idx = np.arange(nu * nv).reshape(nv, nu)
    nxt = np.roll(idx, -1, axis=1)
    faces = np.stack([idx[:-1], idx[1:], nxt[1:], nxt[:-1]], -1).reshape(-1, 4)
    verts = np.stack([x, y, z], -1).reshape(-1, 3)
    mesh_obj(col, "env_cliff", verts, faces, mat)

    # plateau: rings from the top edge to the middle
    rim = np.stack([x[0], y[0], z[0]], -1)
    mid = np.array((45.0, 40.0)) if shot != "lake" else np.array((150.0, 90.0))
    k = np.linspace(0, 1, 70)[:, None]
    px = rim[:, 0] + (mid[0] - rim[:, 0]) * k
    py = rim[:, 1] + (mid[1] - rim[:, 1]) * k
    inner = smooth(0.0, 0.12, k)
    lift = 5.0 * smooth(0.15, 0.4, k)  # inside the walls the ground rises a little
    pz = rim[:, 2] * (1 - inner) + (top_height(px, py) + lift + 1.5 * fbm(px / 8, py / 8, px * 0, 3, 61)) * inner
    idx = np.arange(px.size).reshape(px.shape)
    nxt = np.roll(idx, -1, axis=1)
    faces = np.stack([idx[:-1], nxt[:-1], nxt[1:], idx[1:]], -1).reshape(-1, 4)
    mesh_obj(col, "env_plateau", np.stack([px, py, pz], -1).reshape(-1, 3), faces, mat)
    return verts, nrm, (px, py, pz)


def rock_mesh(name, seed, mat):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=4, radius=1.0)
    v = np.array([p.co for p in bm.verts], np.float32)
    f1, _, cell = worley(*(v.T * 1.7), seed)
    r = 1 + 0.55 * fbm(*(v.T * 1.3), 4, seed) + 0.45 * (cell - 0.5)
    for p, k in zip(bm.verts, r):
        p.co *= float(k)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat)
    return me


def fallen_blocks(col, cliff_verts, nrm, mat):
    rng = np.random.default_rng(3)
    nu = len(nrm)
    meshes = [rock_mesh(f"env_block{i}", 70 + i, mat) for i in range(6)]
    foot = cliff_verts.reshape(-1, nu, 3)[-12]  # row just above the water
    for _ in range(650):
        i = rng.integers(nu)
        p = foot[i]
        out = rng.uniform(-3, 16) ** 1.0
        s = 0.8 + 8.0 * rng.random() ** 3.5
        loc = (p[0] + nrm[i, 0] * out + rng.normal() * 3, p[1] + nrm[i, 1] * out + rng.normal() * 3,
               LAKE_Z + s * 0.25 - max(out, 0) * 0.08)
        inst(col, meshes[rng.integers(6)], loc, tuple(rng.uniform(-0.6, 0.6, 3)),
             (s, s * rng.uniform(0.7, 1.3), s * rng.uniform(0.6, 1.7)))


# ---------------------------------------------------------------- lake, shore, bridge
def lake(col):
    m, n = material("env_water")
    pos = n("NewGeometry").outputs["Position"]
    bump = n("Bump", {"Height": n.noise(pos, 1.0, 2, 0.5, stretch=(0.035, 0.055, 1)), "Strength": 0.35,
                      "Distance": 3.0})
    bump = n("Bump", {"Height": n.noise(pos, 1.0, 3, 0.55, stretch=(0.16, 0.27, 1)), "Strength": 0.30,
                      "Distance": 1.0, "Normal": bump.outputs[0]})
    bump = n("Bump", {"Height": n.noise(pos, 0.9, 2), "Strength": 0.12, "Distance": 0.4,
                      "Normal": bump.outputs[0]})
    p = n("BsdfPrincipled", {"Base Color": (0.004, 0.008, 0.012, 1), "Roughness": 0.07, "IOR": 1.33,
                             "Specular IOR Level": 0.8, "Normal": bump.outputs[0]})
    n("OutputMaterial", {"Surface": p.outputs[0]})
    r = 9000.0
    mesh_obj(col, "env_lake", [(-r, -r, LAKE_Z), (r, -r, LAKE_Z), (r, r, LAKE_Z), (-r, r, LAKE_Z)],
             [(0, 1, 2, 3)], m)


def box(bm, x0, x1, y0, y1, z0, z1):
    v = [bm.verts.new((x, y, z)) for z in (z0, z1) for y in (y0, y1) for x in (x0, x1)]
    for f in ((0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)):
        bm.faces.new([v[i] for i in f])


def finish(bm, name, mat, bevel=0.0):
    if bevel:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, affect="EDGES", segments=1)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat)
    return me


def bridge(col, mat):
    span, pier, spring, deck, width = 24.0, 6.0, 9.0, 27.0, 11.0  # z above the water
    half = (span - pier) / 2
    bm = bmesh.new()
    # arch wall of one bay: quads from the pointed arch up to the deck
    steps = 24
    xs = np.linspace(-half, half, steps + 1)
    arch = spring + np.sqrt(np.maximum((1.5 * half) ** 2 - (np.abs(xs) + 0.5 * half) ** 2, 0)) * 0.9
    for i in range(steps):
        box_pts = [(xs[i], arch[i]), (xs[i + 1], arch[i + 1]), (xs[i + 1], deck), (xs[i], deck)]
        front = [bm.verts.new((x, -width / 2, z)) for x, z in box_pts]
        back = [bm.verts.new((x, width / 2, z)) for x, z in box_pts]
        bm.faces.new(front)
        bm.faces.new(back[::-1])
        bm.faces.new((front[0], back[0], back[1], front[1]))  # soffit
    for s in (-1, 1):
        box(bm, *sorted((s * half, s * span / 2)), -width / 2, width / 2, -4, deck)
        # cutwater buttress
        box(bm, *sorted((s * (half + 0.8), s * span / 2)), -width / 2 - 3.5, width / 2 + 3.5, -4, spring + 2)
        box(bm, *sorted((s * (half + 1.6), s * span / 2)), -width / 2 - 1.4, width / 2 + 1.4, spring + 2, deck)
    for y in (-width / 2 - 0.5, width / 2 - 0.5):
        box(bm, -span / 2, span / 2, y, y + 1.0, deck, deck + 0.8)         # string course
        box(bm, -span / 2, span / 2, y + 0.2, y + 0.8, deck + 2.6, deck + 3.3)  # rail
        for k in range(8):
            box(bm, -span / 2 + 3 * k + 0.6, -span / 2 + 3 * k + 2.0, y + 0.2, y + 0.8, deck + 0.8, deck + 2.6)
    bay = finish(bm, "env_bay", mat)

    bm = bmesh.new()  # gate tower
    box(bm, -10, 10, -10, 10, -4, 56)
    box(bm, -11.5, 11.5, -11.5, 11.5, 50, 53)
    for sx in (-1, 1):
        for sy in (-1, 1):
            box(bm, sx * 9 - 3, sx * 9 + 3, sy * 9 - 3, sy * 9 + 3, -4, 66)
    for k in range(-2, 3):
        for y in (-11, 9.8):
            box(bm, k * 4 - 1, k * 4 + 1, y, y + 1.2, 56, 58.5)
    tower = finish(bm, "env_gate", mat, 0.3)
    cone = bmesh.new()
    bmesh.ops.create_cone(cone, cap_ends=True, segments=10, radius1=4.6, radius2=0.0, depth=17)
    cone = finish(cone, "env_cone", simple("env_slate", (0.018, 0.018, 0.028), 0.45))

    # from the left end of the cliff to the far left, slowly going back
    a, b = Vector((-62.0, 75.0)), Vector((-1500.0, 370.0))
    direction = (b - a).normalized()
    angle = math.atan2(-direction.y, -direction.x)
    for i in range(int((b - a).length / span) + 1):
        p = a + direction * (i * span + span / 2)
        inst(col, bay, (p.x, p.y, LAKE_Z), (0, 0, angle))
    for dist in (170.0, 440.0, 900.0):
        p = a + direction * dist
        inst(col, tower, (p.x, p.y, LAKE_Z), (0, 0, angle))
        for sx in (-9, 9):
            for sy in (-9, 9):
                off = Vector((sx * math.cos(angle) - sy * math.sin(angle), sx * math.sin(angle) + sy * math.cos(angle)))
                inst(col, cone, (p.x + off.x, p.y + off.y, LAKE_Z + 74.5))
        lamp = simple("env_gate_window", (0, 0, 0), 1, (1.0, 0.5, 0.16), 6.0)
        bm = bmesh.new()
        box(bm, -1.0, 1.0, -10.1, 10.1, 38, 42)
        inst(col, finish(bm, "env_gatelight", lamp), (p.x, p.y, LAKE_Z), (0, 0, angle))


def front_mist(card):
    """pale blue bank in front of the rock and the foot of the wall, gone at 31 s (OPN_WS)"""
    rng = np.random.default_rng(44)
    cards = []
    for _ in range(30):
        a = math.radians(rng.uniform(-145, -35))
        r = rng.uniform(68, 125)
        ob = card(10 + r * math.cos(a), r * math.sin(a), rng.uniform(60, 120), rng.uniform(28, 62), a + math.pi / 2,
                  rng.uniform(0.55, 0.95), rng.uniform(1.1, 2.0), rng.uniform(-95, -48))
        cards.append((ob, ob.color[3]))
    return cards


def mist(col, shot, mat):
    rng = np.random.default_rng(12)
    me = bpy.data.meshes.new("env_card")
    me.from_pydata([(-0.5, 0, 0), (0.5, 0, 0), (0.5, 0, 1), (-0.5, 0, 1)], [], [(0, 1, 2, 3)])
    uvs = me.uv_layers.new()
    for i, uv in enumerate(((0, 0), (1, 0), (1, 1), (0, 1))):
        uvs.data[i].uv = uv
    me.materials.append(mat)

    def card(x, y, w, h, angle, alpha, light, z=LAKE_Z - 1):
        ob = inst(col, me, (x, y, z), (0, 0, angle), (w, 1, h), "env_mist")
        ob.color = (light, light, light, alpha)
        ob.visible_shadow = False
        ob.visible_diffuse = False
        return ob

    if shot == "lake":  # cards face -Y
        for _ in range(120):
            y = rng.uniform(-520, 260)
            card(rng.uniform(-750, 450), y, rng.uniform(70, 220), rng.uniform(9, 30) + max(y, 0) * 0.06,
                 rng.uniform(-0.15, 0.15), rng.uniform(0.55, 1.0), rng.uniform(0.6, 1.5))
        for x in range(-70, 420, 55):  # thick bank at the foot of the cliff
            card(x, -115 + rng.uniform(-20, 20) + max(x - 150, 0) * 0.35, 130, rng.uniform(22, 46), 0, 0.7, 0.8)
    else:  # rings round the promontory
        for radius, count, alpha in ((110, 16, 0.6), (170, 18, 0.45), (330, 26, 0.6)):
            for i in range(count):
                a = 2 * math.pi * (i + rng.random()) / count
                card(35 + radius * math.cos(a), 30 + radius * math.sin(a), radius * 0.8, rng.uniform(18, 44),
                     a + math.pi / 2, alpha, rng.uniform(0.5, 1.0))
    return front_mist(card) if shot == "orbit" else []


# ---------------------------------------------------------------- sky
# the moon seen by the clouds: behind the castle and left of it in the whole orbit
GLOW = Vector((math.cos(math.radians(98)), math.sin(math.radians(98)), math.tan(math.radians(20)))).normalized()
FINAL = os.environ.get("FINAL") == "1"      # the clouds are baked fine enough for 1920 x 1080
SKY_W = 12288 if FINAL else 4096
HOLE = (-0.183, 0.862, 0.473)  # thin clouds round this direction: azimuth 102, 28 degrees up
SKY_LOW = -5.0  # degrees; the map is baked from here to the zenith


def cloud_material(name, zlo, zhi, shape, density, gap):
    """volume material: density from layered noise, a height profile and a hole round the moon"""
    m, n = material(name)
    pos = n("NewGeometry").outputs["Position"]
    z = n("SeparateXYZ", {0: pos}).outputs["Z"]
    h = n("MapRange", {0: z, 1: zlo, 2: zhi}).outputs[0]
    warp = n("TexNoise", {"Vector": pos, "Scale": 1.1, "Detail": 3.0}).outputs["Color"]
    p = n("VectorMath", {0: pos, 1: n("VectorMath", {0: warp, "Scale": 0.55}, operation="SCALE").outputs[0]},
          operation="ADD").outputs[0]
    d = shape(n, p, h)
    # measured in view angle from the camera, so it opens the sky at every height of the slab
    ray = n("VectorMath", {0: pos}, operation="NORMALIZE").outputs[0]
    near = n("VectorMath", {0: ray, 1: HOLE}, operation="DOT_PRODUCT").outputs["Value"]
    near = n.math("ADD", near, n.math("MULTIPLY", n.math("SUBTRACT", n.noise(p, 2.6, 6, 0.65), 0.5), 0.45))  # torn edge
    d = n.math("SUBTRACT", d, n.math("MULTIPLY", n.ramp(near, math.cos(math.radians(32)), math.cos(math.radians(6))), gap))
    d = n.math("MULTIPLY", d, n.math("MULTIPLY", n.ramp(h, 0.0, 0.10), n.ramp(h, 1.0, 0.75)))
    d = n.math("MULTIPLY", n.ramp(d, 0.0, 0.10), density)
    vol = n("VolumePrincipled", {"Color": (0.82, 0.84, 0.88, 1), "Density": d, "Anisotropy": 0.55})
    n("OutputMaterial", {"Volume": vol.outputs[0]})
    return m


def deck_shape(n, p, h):
    """main storm deck, towers where the coverage is high"""
    cover = n.noise(p, 1.0, 4, 0.55, stretch=(0.62, 0.62, 0.0))
    billow = n.noise(p, 2.3, 7, 0.66)
    d = n.math("ADD", cover, n.math("MULTIPLY", n.math("SUBTRACT", billow, 0.5), 0.75))
    return n.math("SUBTRACT", d, n.math("ADD", 0.435, n.math("MULTIPLY", h, 0.22)))


def scud_shape(n, p, h):
    """thin torn clouds below the deck"""
    q = n("VectorMath", {0: p, 1: (1.0, 2.1, 3.0)}, operation="MULTIPLY").outputs[0]
    return n.math("SUBTRACT", n.noise(q, 1.25, 8, 0.70), 0.585)


def bake_sky(path, width=SKY_W):
    """render the cloud volumes once, equirectangular, linear EXR"""
    sc = bpy.data.scenes.new("env_bake")
    made = []

    def add(data, name):
        ob = bpy.data.objects.new(name, data)
        sc.collection.objects.link(ob)
        made.append(ob)
        return ob

    mats = []
    for name, zlo, zhi, shape, density, gap, half in (("env_deck", 1.0, 2.2, deck_shape, 22.0, 0.14, 16.0),
                                                      ("env_scud", 0.55, 0.80, scud_shape, 7.0, 0.05, 9.0)):
        bm = bmesh.new()
        box(bm, -half, half, -half, half, zlo, zhi)
        mats.append(cloud_material(name, zlo, zhi, shape, density, gap))
        add(finish(bm, name, mats[-1]), name)
    moon = bpy.data.lights.new("env_bake_moon", "SUN")
    moon.color, moon.energy, moon.angle = (0.90, 0.95, 1.0), 9.0, math.radians(1)
    ob = add(moon, "env_bake_moon")
    ob.rotation_euler = Vector((GLOW.x, GLOW.y, 0.52)).to_track_quat("Z", "Y").to_euler()

    world = bpy.data.worlds.new("env_bake_world")
    sc.world = world
    world.use_nodes = True
    n = Nodes(world.node_tree)
    ray = n("TexCoord").outputs["Generated"]
    z = n("SeparateXYZ", {0: ray}).outputs["Z"]
    sky_color = n.mix(n.ramp(z, 0.0, 0.75), (0.16, 0.20, 0.24, 1), (0.012, 0.018, 0.045, 1))
    dot = n.math("MAXIMUM", n("VectorMath", {0: ray, 1: tuple(GLOW)}, operation="DOT_PRODUCT").outputs["Value"], 0.0)
    halo = n.math("ADD", n.math("MULTIPLY", n.math("POWER", dot, 60.0), 2.2),
                  n.math("MULTIPLY", n.math("POWER", dot, 7.0), 0.55))
    color = n("VectorMath", {0: sky_color, 1: n("VectorMath", {0: (0.85, 0.93, 1.0), "Scale": halo},
                                                 operation="SCALE").outputs[0]}).outputs[0]
    n("OutputWorld", {"Surface": n("Background", {"Color": color}).outputs[0]})

    cam = bpy.data.cameras.new("env_bake_cam")
    cam.type = "PANO"
    cam.panorama_type = "EQUIRECTANGULAR"
    cam.latitude_min, cam.latitude_max = math.radians(SKY_LOW), math.pi / 2
    ob = add(cam, "env_bake_cam")
    ob.rotation_euler = (math.pi / 2, 0, -math.pi / 2)  # middle of the picture = +X, as in an environment map
    sc.camera = ob

    sc.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = "OPTIX"
    prefs.get_devices()
    for d in prefs.devices:
        d.use = d.type == "OPTIX"
    cy = sc.cycles
    cy.device, cy.samples, cy.use_denoising = "GPU", 48, True
    cy.use_adaptive_sampling, cy.adaptive_threshold = True, 0.03
    cy.max_bounces, cy.volume_bounces = 6, 3
    cy.volume_biased, cy.volume_step_rate, cy.volume_max_steps = True, 1.0, 256
    for m in mats:
        m.cycles.volume_step_rate = 0.12
    sc.render.resolution_x = width
    sc.render.resolution_y = int(round(width * (90 - SKY_LOW) / 360))
    img = sc.render.image_settings
    if hasattr(img, "media_type"):
        img.media_type = "IMAGE"
    img.file_format, img.color_depth, img.color_mode = "OPEN_EXR", "16", "RGB"
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True, scene=sc.name)
    for ob in made:
        bpy.data.objects.remove(ob)
    bpy.data.scenes.remove(sc)


def sky_key():
    src = "".join(inspect.getsource(f) for f in (cloud_material, deck_shape, scud_shape, bake_sky))
    return hashlib.md5((src + str((tuple(GLOW), HOLE))).encode()).hexdigest()[:8]


def sky_raw():
    """the baked clouds as (rows, width, 3), row 0 = SKY_LOW"""
    key = sky_key()
    path = os.path.join(CACHE, f"sky_{key}{'_final' * FINAL}.exr")
    if not os.path.exists(path):
        os.makedirs(CACHE, exist_ok=True)
        for old in os.listdir(CACHE):
            if old.startswith("sky_") and not old.startswith("sky_" + key):
                os.remove(os.path.join(CACHE, old))
        bake_sky(path)
    img = bpy.data.images.load(path)
    w, h = img.size
    a = np.empty(w * h * 4, np.float32)
    img.pixels.foreach_get(a)
    bpy.data.images.remove(img)
    return a.reshape(h, w, 4)[..., :3]


# tint for dark, middle and bright parts of the sky; wanted median and brightest values (linear)
GRADES = {"orbit": ((0.72, 0.95, 1.16), (0.84, 1.02, 1.04), (0.95, 1.01, 1.03), 0.085, 0.55),
          "towers": ((0.88, 0.82, 1.55), (0.90, 0.90, 1.34), (0.98, 0.96, 1.14), 0.050, 0.34)}


def sky_image(shot):
    """grade the baked map and put it into a full equirect image; kept in cache, because the fine map takes minutes and 10 GB"""
    grade = hashlib.md5((inspect.getsource(sky_image) + str(GRADES)).encode()).hexdigest()[:6]
    done = os.path.join(CACHE, f"sky_{sky_key()}_{grade}_{shot}{'_final' * FINAL}.exr")
    if os.path.exists(done):
        return bpy.data.images.load(done)
    raw = sky_raw()
    rows, w = raw.shape[:2]
    lum = raw @ np.float32((0.2126, 0.7152, 0.0722))
    el = np.radians(SKY_LOW + (np.arange(rows, dtype=np.float32) + 0.5) / rows * (90 - SKY_LOW))[:, None]
    dark, mid, bright, want50, want99 = GRADES.get(shot, GRADES["orbit"])
    u = (0.5 - np.arange(w) / w) * 360  # azimuth of each column, degrees
    if shot == "towers":
        view = lum[(el[:, 0] > 0.2) & (el[:, 0] < 1.1)]
    else:
        # night: bright only round the hidden moon, the right side and the top fall off
        a = np.radians(u).astype(np.float32)[None, :]
        cos = (np.cos(el) * (np.cos(a) * GLOW.x + np.sin(a) * GLOW.y) + np.sin(el) * GLOW.z)
        ang = np.arccos(np.clip(cos, -1, 1))
        lum = lum * (0.22 + 0.78 * np.exp(-(ang / 0.58) ** 2))
        view = lum[(el[:, 0] > 0.05) & (el[:, 0] < 0.75)][:, (u > 57) & (u < 123)]
    p50, p99 = np.percentile(view, (50, 98.5))
    power = float(np.clip(math.log(want99 / want50) / math.log(max(p99 / p50, 1.05)), 0.8, 2.6))
    lum = want50 * (lum / p50) ** power
    lum = np.where(lum > want99, want99 + 0.25 * (1 - np.exp(-(lum - want99) / 0.25)), lum)  # soft top
    f = smooth(0.0, 0.08, lum)[..., None]
    g = smooth(0.08, 0.5, lum)[..., None]
    tint = np.float32(dark) * (1 - f) + np.float32(mid) * f
    tint = tint * (1 - g) + np.float32(bright) * g
    c = lum[..., None] * tint
    # hazy horizon
    off = np.angle(np.exp(1j * (np.radians(u) - math.atan2(GLOW.y, GLOW.x))))
    near = np.exp(-(off / 1.1) ** 2).astype(np.float32)
    haze = (np.float32(mid) * (0.022 + 0.075 * near)[:, None] * (1.0 if shot != "towers" else 0.6))[None]
    # its upper edge is torn by noise: the baked deck ends a few degrees up and must not show as a line
    a = np.radians(u).astype(np.float32)[None, :]
    x, y, e = np.cos(a) + 0 * el, np.sin(a) + 0 * el, el + 0 * a
    torn = fbm(x * 7, y * 7, e * 40, 5, 55)
    haze = haze * (1 + 0.5 * torn)[..., None]
    c += (haze - c) * ((1 - smooth(0.035, 0.20, e + 0.09 * torn)) * 0.9)[..., None]
    h = w // 2
    rgba = np.ones((h, w, 4), np.float32)
    rgba[h - rows:, :, :3] = c
    rgba[:h - rows, :, :3] = c[0] * 0.5
    img = bpy.data.images.new("env_sky", w, h, alpha=True, float_buffer=True)
    img.pixels.foreach_set(rgba.ravel())
    img.update()
    img.file_format, img.filepath_raw = "OPEN_EXR", done + ".part"
    img.save()
    bpy.data.images.remove(img)
    os.replace(done + ".part", done)
    return bpy.data.images.load(done)


def sky(shot):
    world = bpy.data.worlds.new("env_world")
    bpy.context.scene.world = world
    world.use_nodes = True
    n = Nodes(world.node_tree)
    ray = n("TexCoord").outputs["Generated"]
    # fine wobble of the lookup: ragged cloud edges at 1080p, more than the map has pixels for
    fine = n("TexNoise", {"Vector": ray, "Scale": 45.0, "Detail": 5.0, "Roughness": 0.6}).outputs["Color"]
    fine = n("VectorMath", {0: fine, 1: (0.5, 0.5, 0.5)}, operation="SUBTRACT").outputs[0]
    fine = n("VectorMath", {0: fine, 1: (0.010, 0.010, 0.006)}, operation="MULTIPLY").outputs[0]
    tex = n.t.nodes.new("ShaderNodeTexEnvironment")
    tex.image = sky_image(shot)
    n.t.links.new(n("VectorMath", {0: ray, 1: fine}).outputs[0], tex.inputs["Vector"])
    boost = n("Value")
    boost.outputs[0].default_value = 1.0
    turn = n("Value")
    turn.outputs[0].default_value = 0.0
    spin = n("VectorRotate", {"Vector": tex.inputs["Vector"].links[0].from_socket, "Angle": turn.outputs[0]},
             rotation_type="Z_AXIS")
    n.t.links.new(spin.outputs[0], tex.inputs["Vector"])
    back = n("Value")  # 0..1, end of the orbit: violet sky, black castle
    back.outputs[0].default_value = 0.0
    violet = n.mix(back.outputs[0], (1.0, 1.0, 1.0, 1), (1.05, 0.90, 1.40, 1))
    color = n("VectorMath", {0: tex.outputs[0], 1: violet}, operation="MULTIPLY").outputs[0]
    # at the end the sky gives less light to the castle front than the camera sees
    seen = n("LightPath").outputs["Is Camera Ray"]
    dim = n.math("SUBTRACT", 1.0, n.math("MULTIPLY", back.outputs[0], 0.70))
    share = n.math("ADD", dim, n.math("MULTIPLY", seen, n.math("SUBTRACT", 1.0, dim)))
    bg = n("Background", {"Color": color, "Strength": n.math("MULTIPLY", boost.outputs[0], share)})
    n("OutputWorld", {"Surface": bg.outputs[0]})
    return boost.outputs[0], back.outputs[0], turn.outputs[0]


def sun(col, name, direction, color, energy, angle=2.0):
    light = bpy.data.lights.new(name, "SUN")
    light.color, light.energy, light.angle = color, energy, math.radians(angle)
    ob = inst(col, light, (0, 0, 0), name=name)
    ob.rotation_euler = Vector(direction).to_track_quat("Z", "Y").to_euler()
    return ob


# ---------------------------------------------------------------- lightning, bats
def bats(col):
    rng = np.random.default_rng(31)
    black = simple("env_bat", (0.004, 0.003, 0.005), 0.8)
    # right wing: arm to the wrist and thumb claw, then fingers with skin scalloped between them
    wing = [(0.22, 0.30), (0.95, 0.72), (1.45, 0.95), (1.62, 1.14), (1.70, 0.86), (2.55, 0.72), (3.45, 0.05),
            (2.72, 0.16), (2.55, -0.72), (2.02, -0.22), (1.55, -0.90), (1.15, -0.34), (0.70, -0.74), (0.20, -0.45)]
    meshes = []
    for i in range(8):  # eight wing poses
        a = math.sin(i / 8 * 2 * math.pi) * 0.75
        verts, faces = [], []
        for s in (1, -1):
            base = len(verts)
            for x, y in wing:
                outer = max(x - 1.45, 0)
                verts.append((s * (x * math.cos(a) - outer * (1 - math.cos(a * 0.8))), y,
                              x * math.sin(a) + outer * math.sin(a * 0.8 - 0.25)))
            faces.append(tuple(range(base, base + len(wing)))[::s])
        for cy, cz, rx, ry, rz in ((-0.1, 0.0, 0.30, 0.72, 0.28), (0.72, 0.10, 0.22, 0.26, 0.20)):  # body, head
            base = len(verts)
            verts += [(rx, cy, cz), (0, cy + ry, cz), (-rx, cy, cz), (0, cy - ry, cz), (0, cy, cz + rz), (0, cy, cz - rz)]
            for k in range(4):
                faces += [(base + k, base + (k + 1) % 4, base + 4), (base + (k + 1) % 4, base + k, base + 5)]
        for s in (-1, 1):  # ears
            base = len(verts)
            verts += [(s * 0.06, 0.80, 0.24), (s * 0.20, 0.66, 0.22), (s * 0.24, 0.80, 0.62)]
            faces.append((base, base + 1, base + 2))
        me = bpy.data.meshes.new(f"env_bat{i}")
        me.from_pydata(verts, [], faces)
        me.materials.append(black)
        meshes.append(me)
    flock = []
    for i in range(130):
        ob = inst(col, meshes[0], (0, 0, 0), name="env_bat")
        ob["size"] = rng.uniform(0.36, 0.80)
        flock.append((ob, 1.7 * (i / 130) ** 1.4, rng.normal(0, 1, 3) * (5, 5, 3.5), rng.uniform(0, 8), rng.uniform(1.6, 2.4)))
    return meshes, flock


# The flock breaks out of the top of the keep in the light of the flash and comes over the camera (the owner's wish; in the game it comes from below the
# picture): second, x, y in the 320x240 picture, metres from the camera. The first row is the platform behind the battlements.
FLOCK = np.array([(37.45, 160, 74, 197), (37.75, 157, 66, 190), (38.1, 143, 56, 174), (38.5, 116, 47, 150), (38.9, 88, 42, 126), (39.3, 71, 41, 104), (39.7, 74, 41, 84),
                  (40.1, 95, 34, 66), (40.5, 120, 12, 50), (41.0, 148, -34, 38), (41.8, 190, -130, 26)], float)


def bat_place(t, late, off):
    """where a bat of the flock is: it leaves the tower "late" seconds after the first one, then the flock opens"""
    u = t - late + np.linspace(-0.12, 0.12, 9)
    x, y, dist = (np.interp(u, FLOCK[:, 0], c).mean() for c in FLOCK[:, 1:].T)
    eye, look, up, fov = _state["view"](t)
    k = math.tan(math.radians(fov / 2)) / 160
    ray = look + np.cross(look, up) * (x - 160) * k + up * (120 - y) * k
    sway = np.array([math.sin(2.1 * t + 9 * late), math.cos(1.7 * t + 14 * late), math.sin(2.9 * t + 21 * late)]) * 1.6
    age = t - late - FLOCK[0, 0]; free = float(smooth(0.0, 1.5, age)); ring = 5.0 * off / (np.hypot(*off[:2]) + .1) * (1, 1, 0)   # first a ring round the spire
    if off[2] > 5.2: dist *= 1 - .6 * float(smooth(.8, 2.4, age))                          # a few come close to the lens
    return Vector(eye + ray * dist + (off + sway) * free * max(dist, 60) / 50 + ring * (1 - free))


KEY = 16.0  # the last sun on the castle in the orbit
STRIKE, GLINT = 40.0, 40.0  # sun strength of the two kinds of flash in the towers shot


def camera_view(t):
    """horizontal look direction of the camera"""
    look = _state["view"](t)[1]
    return Vector((look[0], look[1], 0)).normalized()


def flash(frame):
    """lightning strength 0..1 at this OPN_WS frame (15 fps); also moves the bats"""
    t = frame / 15.0
    s = max(float(np.interp(t, a + np.arange(-1, len(v) + 1) / 15, (0, *v, 0))) for a, *v in FLASH)
    if not _state:
        return s
    towers = _state["shot"] == "towers"
    boost = 1.0 + (.4 * float(smooth(50.0, 53.0, t)) + .4 * s * (t > 50) if towers else 2.5 * s)
    late = float(smooth(49.0, 53.0, t))  # the towers are almost black until the camera goes round to the lit side
    end = float(smooth(33.0, 38.0, t)) if _state["shot"] == "orbit" else 0.0
    _state["fill"].energy = FILL * (0.6 if not towers else 0.07 + 0.23 * late) * (1 - 0.88 * end)
    if _state["key"]:
        _state["key"].data.energy = KEY * (1 - float(smooth(34.5, 37.0, t)))
    # the sky turns a little with the camera, so the glow stays behind the castle and left of it
    _state["sky"](t, 35 * float(smooth(29.0, 39.0, t) - smooth(29.0, 39.0, 33.0)) if not towers else 0.0, boost)
    # at the end the moon goes further behind the castle: only a thin cool rim stays
    az = math.atan2(MOON[1], MOON[0]) - math.radians(40) * end
    _state["moon"].energy = 5.0 if not towers else 0.35 + 1.65 * late
    _state["moon_ob"].rotation_euler = Vector((math.cos(az) * 0.94, math.sin(az) * 0.94, 0.34)).to_track_quat("Z", "Y").to_euler()
    if _state["shot"] == "towers":
        strike = t > 50  # late flashes hit the stone from the camera side; early ones only glint on the slate
        v = camera_view(t)
        left = Vector((-v.y, v.x, 0))
        side, up = (math.radians(66), math.radians(15)) if strike else (math.radians(40), math.radians(35))
        to_sun = (v * -math.cos(side) if strike else v * math.cos(side)) + left * math.sin(side)
        to_sun = to_sun * math.cos(up) + Vector((0, 0, math.sin(up)))
        _state["flash"].rotation_euler = to_sun.to_track_quat("Z", "Y").to_euler()
        _state["flash"].data.energy = (STRIKE * s if strike else GLINT * s ** 2.4)      # a weak flash only glints, as in the game
        if strike:  # the side away from the lightning goes black
            for k in ("fill", "moon"):
                _state[k].energy *= 1 - 0.95 * s
    else:
        _state["flash"].data.energy = 9.0 * s
    if _state["veil"]: _state["veil"].outputs[0].default_value = 1 - float(smooth(28.8, 31.2, t))
    meshes, flock = _state["bats"]
    for ob, late, off, phase, speed in flock:
        age = t - late - FLOCK[0, 0]
        ob.hide_render = ob.hide_viewport = not (_state["shot"] == "orbit" and 0 <= age and t < 41.8)
        ob.scale = (ob["size"] * (0.6 + 0.4 * float(smooth(0.0, 1.6, age))),) * 3
        if not ob.hide_render:
            ob.location = bat_place(t, late, off)
            go = bat_place(t + 0.05, late, off) - ob.location
            ob.rotation_euler = (0.5 * math.atan2(go.z, go.xy.length), 0.5 * math.sin(t * 3 + phase), math.atan2(go.y, go.x) - math.pi / 2)
            ob.data = meshes[int(t * 15 * speed + phase) % 8]
    return s


def update(t):
    import air
    flash(t * 15); air.clock(t, _state["view"](t)[0])
    if _state["shades"]: _state["shades"](t)


# ---------------------------------------------------------------- build
def build(col, shot="orbit"):
    import shots, air, land
    _state["view"] = shots.camera(shot); rng = np.random.default_rng(5)
    rock = land.rock("env_rock", LAKE_Z); verts, nrm, plateau = cliff(col, shot, rock); fallen_blocks(col, verts, nrm, rock); lake(col); bridge(col, stone_material())
    # the wood behind the castle, wooded ridges all round with fog in the valleys
    G = np.stack(plateau, -1); far = lambda p, nz: smooth(95, 150, np.hypot(p[:, :, 0], p[:, :, 1])) * (nz > .4)
    land.plant(col, land.spots(G, 1800, rng, far, 60), {"fir": (6, 14, 30), "young": (2, 6, 12), "beech": (1.5, 12, 20), "rust": (.7, 10, 16)}, rng)
    land.ridges(col, LAKE_Z, (0, 0), -180, 180, [(1900, 120, .6), (3400, 270, .7), (7000, 520, .8)])
    W = LAKE_Z; air.fog(col, "env_fog", (-2600, 2600, -2600, 2600, W + .2, W + 120), [(.010, W, 34, .8, 160), (.0060, W, 95, 1.2, 330)], wind=(2.4, -1.0, .1), near=(90, 420)); air.fog(col, "env_haze", (-9000, 9000, -9000, 9000, W - 1, 900), [], haze=.00010, g=.6)
    _state["veil"] = air.fog(col, "env_veil", (-120, 150, -140, 30, -120, 8), [(.030, -100, 100, .9, 46)], wind=(3.0, 1.2, .6), near=(8, 60), gate=True)[2] if shot == "orbit" else None      # the bank in front of the wall, gone at 31 s
    air.fog(col, "env_low", (-420, 420, -420, 420, -112, 30), [(.012, -110, 130, .7, 58)], wind=(2.6, -.8, .3), near=(60, 150))      # torn mist round the foot of the wall
    if shot == "towers": air.fog(col, "env_wisps", (-190, 190, -190, 190, 12, 150), [(.040, 12, 120, 1.9, 40)], wind=(4.5, 1.6, .5), near=(20, 85), glow=.07)      # torn cloud that drifts between the towers
    air.setup(1.0, 160)
    v = camera_view(33.0); az = math.degrees(math.atan2(v.x, v.y))
    _state["sky"] = land.sky("overcast", az - 17, 168, .38, contrast=2.0, tint=(.92, 1.0, 1.10), low=(.05, .06, .07)) if shot == "orbit" else land.sky("overcast", -150, 168, .38, contrast=2.0, tint=(.92, 1.0, 1.10), low=(.05, .06, .07))
    moon = sun(col, "env_moon", MOON, (.80, .89, 1.0), 8.0, 1.5); fill = sun(col, "env_fill", (-.60, -.72, .35), (.72, .84, 1.0), FILL, 25)
    light = sun(col, "env_flash", (-.5, .5, .7) if shot == "towers" else (-.25, .9, .45), (.80, .88, 1.0), 0.0, 1.0)
    key = land.key(col, "env_key", KEY, ["env_haze"]) if shot == "orbit" else None; _state["shades"] = land.shades(col, -60, 9, window=85, dark=.2) if key else None
    if shot == "towers": light.data.angle = math.radians(.3); light.data.cycles.max_bounces = 0          # hard: no light from wall to wall
    _state.update(key=key, moon=moon.data, moon_ob=moon, shot=shot, fill=fill.data, flash=light, bats=bats(col)); bpy.context.scene.cycles.transparent_max_bounces = 24
    flash(0)


# ---------------------------------------------------------------- test
def stand_in(col):
    mat = simple("test_grey", (0.12, 0.11, 0.13), 0.7)

    def prim(op, loc, **kw):
        op(location=loc, **kw)
        ob = bpy.context.object
        ob.data.materials.append(mat)

    cyl, cone, cube = (bpy.ops.mesh.primitive_cylinder_add, bpy.ops.mesh.primitive_cone_add,
                       bpy.ops.mesh.primitive_cube_add)
    for x, y, r, h, roof in ((0, 0, 9, 76, 24), (-32, -18, 6, 34, 20), (30, -24, 6, 28, 18), (26, 26, 7, 46, 22),
                             (-22, 24, 5, 52, 18)):
        prim(cyl, (x, y, h / 2 - 6), radius=r, depth=h + 12)
        prim(cone, (x, y, h + roof / 2), radius1=r * 1.15, depth=roof)
    for x, y in WALL:
        prim(cyl, (x, y, -4), radius=4.5, depth=26)
        prim(cone, (x, y, 16), radius1=5.2, depth=14)
    for (x0, y0), (x1, y1) in zip(WALL, WALL[1:] + WALL[:1]):
        prim(cube, ((x0 + x1) / 2, (y0 + y1) / 2, -7), size=1)
        ob = bpy.context.object
        ob.scale = (math.hypot(x1 - x0, y1 - y0), 4, 14)
        ob.rotation_euler.z = math.atan2(y1 - y0, x1 - x0)
    prim(cube, (-4, -6, 10), size=1)
    bpy.context.object.scale = (34, 26, 28)


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    opt = dict(zip(args[::2], args[1::2]))
    shot = opt.get("--shot", "lake")
    w, h = map(int, opt.get("--res", "640x360").split("x"))
    scene = bpy.context.scene
    for ob in list(bpy.data.objects):
        bpy.data.objects.remove(ob)
    import time
    t0 = time.time()
    sky_raw()
    print("SKY_S", round(time.time() - t0, 1))
    t0 = time.time()
    build(scene.collection, shot)
    print("BUILD_S", round(time.time() - t0, 1))
    stand_in(scene.collection)
    flash(int(opt.get("--frame", "0")))

    cam = bpy.data.cameras.new("cam")
    cam.sensor_fit, cam.clip_end = "VERTICAL", 30000
    ob = inst(scene.collection, cam, (0, 0, 0), name="cam")
    if shot == "lake":
        ob.location, ob.rotation_euler = (-178, -620, -137), (math.pi / 2, 0, 0)
        cam.angle, cam.shift_y = math.radians(48), 0.096
    else:
        eye = Vector((-60, -212, -62))
        ob.location = eye
        ob.rotation_euler = (eye - Vector((2, 0, 14))).to_track_quat("Z", "Y").to_euler()
        cam.angle = math.radians(52)
    scene.camera = ob

    scene.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = "OPTIX"
    prefs.get_devices()
    for d in prefs.devices:
        d.use = d.type == "OPTIX"
    scene.cycles.device = "GPU"
    scene.cycles.samples = int(opt.get("--spp", "24"))
    scene.cycles.use_denoising = True
    scene.render.resolution_x, scene.render.resolution_y = w, h
    scene.view_settings.view_transform = "AgX"
    scene.render.filepath = os.path.abspath(opt.get("--out", os.path.join(HERE, "tmp", "env", "test.png")))
    t0 = time.time()
    bpy.ops.render.render(write_still=True)
    print("RENDER_S", round(time.time() - t0, 1))


if __name__ == "__main__":
    main()
