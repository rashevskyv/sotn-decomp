"""Dracula's castle as the movies of the game show it. Positions come from castle.json (measured on the movie frames).
build(col, data=None). 1 unit = 1 m, Z up, z = 0 = top of the curtain wall, X right, Y away from the start of the orbit."""
import json, math, os, random
import bpy
import numpy as np
import scan

HERE = os.path.dirname(os.path.abspath(__file__))
R = random.Random(7)
DECAY = random.Random(5)      # missing slates and merlons: own stream, so the lit windows of R stay the same
CHIP = random.Random(9)       # broken arch bays and wall cracks: own stream too
TAU = math.tau
MATS = []          # stone, slate, glass, candle, iron, pale trim
STONE, SLATE, GLASS, WARM, IRON, TRIM = range(6)


# ---------- materials ----------
def node(nt, t, **inp):
    n = nt.nodes.new(t)
    for k, v in inp.items():
        if k.startswith("_"):
            setattr(n, k[1:], v)
        else:
            sock = n.inputs[int(k[1:])] if k[0] == "i" and k[1:].isdigit() else n.inputs[k.replace("__", " ")]
            if isinstance(v, bpy.types.NodeSocket):
                nt.links.new(v, sock)
            else:
                sock.default_value = v
    return n


KINDS = ("Diffuse", "Rough", "Displacement")


def stone_place(nt):
    """(geometry node, the point of the stone where the castle stands at rest). Textures are laid on that point: laid on the world they run over the castle that comes down (vsky.py puts "drift" on it)"""
    geo = node(nt, "ShaderNodeNewGeometry"); drift = node(nt, "ShaderNodeAttribute", _attribute_type="INSTANCER", _attribute_name="drift")      # the first castle has none: 0
    return geo, node(nt, "ShaderNodeVectorMath", _operation="SUBTRACT", i0=geo.outputs["Position"], i1=drift.outputs["Vector"]).outputs[0]


def stone_mat(name, tint, rough=0.85):
    """ashlar from photographs (t_medieval_blocks_05, and t_mossy_stone_wall for rubble and repairs, in patches).
    Dirt comes from the geometry: wet runs in the shade, lime on the faces, cracks in patches, moss low on the wall."""
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree
    bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    n = scan._Tree(nt)
    geo, pos = stone_place(nt)
    xyz = node(nt, "ShaderNodeSeparateXYZ", i0=pos)
    nz = node(nt, "ShaderNodeSeparateXYZ", i0=geo.outputs["True Normal"])
    ao = node(nt, "ShaderNodeAmbientOcclusion", Distance=2.5)
    mask = n.ramp(n.noise(pos, .8, 3, .6), .44, .56)
    a = {k: scan.box(n, "medieval_blocks_05", k, 2.6, pos) for k in KINDS}
    b = {k: scan.box(n, "mossy_stone_wall", k, 1.9, pos, .6, (.37, .11, .53)) for k in KINDS}
    soft = node(nt, "ShaderNodeMapRange", Value=mask, From__Min=0, From__Max=1, To__Min=.3, To__Max=.7)   # half the contrast of the patches
    col = n("HueSaturation", {"Saturation": .25, "Color": n.mix(soft.outputs[0], a["Diffuse"], b["Diffuse"])}).outputs[0]
    col = n("VectorMath", {0: col, 1: tint}, operation="MULTIPLY").outputs[0]
    tone = node(nt, "ShaderNodeMapRange", Value=xyz.outputs[2], From__Min=-17.0, From__Max=0.0, To__Min=.8, To__Max=1.15)   # darker low, paler high
    col = node(nt, "ShaderNodeVectorMath", _operation="SCALE", i0=col, Scale=tone.outputs[0]).outputs[0]
    # courses of another quarry and another century: great fields of warmer, colder, darker stone
    field = n.noise(pos, .085, 4, .6); col = n("VectorMath", {0: col, 1: n.mix(n.ramp(field, .40, .60), (.80, .87, .95, 1), (1.14, 1.05, .92, 1))}, operation="MULTIPLY").outputs[0]
    # wet runs: vertical streaks, only where the stone is shaded (under ledges, sills, drains)
    stretched = node(nt, "ShaderNodeVectorMath", _operation="MULTIPLY", i0=pos, i1=(1.3, 1.3, .07))
    streak = node(nt, "ShaderNodeTexNoise", Vector=stretched.outputs[0], Scale=1.0, Detail=4.0)
    run = node(nt, "ShaderNodeMapRange", Value=streak.outputs["Fac"], From__Min=.42, From__Max=.6)
    shade = node(nt, "ShaderNodeMapRange", Value=ao.outputs["AO"], From__Min=.6, From__Max=.95, To__Min=1.0, To__Max=0.0)
    wet = node(nt, "ShaderNodeMath", _operation="MULTIPLY_ADD", i0=shade.outputs[0], i1=.75, i2=.25)
    wet = node(nt, "ShaderNodeMath", _operation="MULTIPLY", i0=run.outputs[0], i1=wet.outputs[0])
    dk = node(nt, "ShaderNodeMath", _operation="SUBTRACT", i0=1.0, i1=node(nt, "ShaderNodeMath", _operation="MULTIPLY", i0=wet.outputs[0], i1=1.0).outputs[0])
    col = node(nt, "ShaderNodeVectorMath", _operation="SCALE", i0=col, Scale=dk.outputs[0]).outputs[0]
    # lime runs on the vertical faces
    lime_n = node(nt, "ShaderNodeTexNoise", Vector=node(nt, "ShaderNodeVectorMath", _operation="MULTIPLY", i0=pos, i1=(3, 3, .2)).outputs[0], Scale=1.0, Detail=3.0)
    lime = node(nt, "ShaderNodeMapRange", Value=lime_n.outputs["Fac"], From__Min=.58, From__Max=.7)
    vert = node(nt, "ShaderNodeMath", _operation="SUBTRACT", i0=1.0, i1=node(nt, "ShaderNodeMath", _operation="ABSOLUTE", i0=nz.outputs[2]).outputs[0])
    lf = node(nt, "ShaderNodeMath", _operation="MULTIPLY", i0=lime.outputs[0], i1=vert.outputs[0])
    col = n.mix(node(nt, "ShaderNodeMath", _operation="MULTIPLY", i0=lf.outputs[0], i1=.35).outputs[0], col, (.66, .66, .63, 1))
    # cracks: thin cell edges, only in some patches
    vor = node(nt, "ShaderNodeTexVoronoi", Vector=pos, Scale=1.2, _feature="DISTANCE_TO_EDGE")
    edge = node(nt, "ShaderNodeMapRange", Value=vor.outputs["Distance"], From__Min=.012, From__Max=.03, To__Min=1.0, To__Max=0.0)
    gate = n.ramp(n.noise(pos, .25, 3, .6), .66, .74)
    crack = node(nt, "ShaderNodeMath", _operation="MULTIPLY", i0=edge.outputs[0], i1=gate)
    keep_c = node(nt, "ShaderNodeMath", _operation="SUBTRACT", i0=1.0, i1=node(nt, "ShaderNodeMath", _operation="MULTIPLY", i0=crack.outputs[0], i1=.6).outputs[0])
    col = node(nt, "ShaderNodeVectorMath", _operation="SCALE", i0=col, Scale=keep_c.outputs[0]).outputs[0]
    # algae and moss low on the wall
    mid = node(nt, "ShaderNodeTexNoise", Vector=pos, Scale=0.45, Detail=7.0, Roughness=0.7)
    t = node(nt, "ShaderNodeMapRange", Value=mid.outputs["Fac"], From__Min=0.44, From__Max=0.6)
    low = node(nt, "ShaderNodeMapRange", Value=xyz.outputs[2], From__Min=-12.5, From__Max=-17.0, To__Max=1.0)   # black mould in the lowest 4 m
    moss = node(nt, "ShaderNodeMath", _operation="MULTIPLY", i0=low.outputs[0], i1=t.outputs[0])
    col = n.mix(moss.outputs[0], col, (.03, .04, .03, 1))
    nt.links.new(col, bsdf.inputs["Base Color"])
    # relief from the photographs, cracks cut into it
    h = n("Mix", {0: mask, 2: a["Displacement"], 3: b["Displacement"]}).outputs[0]
    h = node(nt, "ShaderNodeMath", _operation="SUBTRACT", i0=h, i1=node(nt, "ShaderNodeMath", _operation="MULTIPLY", i0=crack.outputs[0], i1=.3).outputs[0])
    rr = n("Mix", {0: mask, 2: a["Rough"], 3: b["Rough"]}).outputs[0]
    rough_map = node(nt, "ShaderNodeMapRange", Value=rr, From__Min=0, From__Max=1, To__Min=rough - .25, To__Max=rough + .1)
    nt.links.new(rough_map.outputs[0], bsdf.inputs["Roughness"])
    bev = node(nt, "ShaderNodeBevel", Radius=0.07, _samples=3)
    bump = node(nt, "ShaderNodeBump", Strength=0.6, Distance=0.07, Height=h.outputs[0], Normal=bev.outputs[0])
    nt.links.new(bump.outputs[0], bsdf.inputs["Normal"])
    return m


def plain_mat(name, col, rough, metal=0.0, emit=None, strength=0.0, noise=0.0):
    m = bpy.data.materials.new(name); m.use_nodes = True
    nt = m.node_tree
    b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    b.inputs["Base Color"].default_value = (*col, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if noise:  # per-tile colour from world noise
        n = node(nt, "ShaderNodeTexNoise", Vector=stone_place(nt)[1], Scale=1.7, Detail=3.0)
        k = node(nt, "ShaderNodeMapRange", Value=n.outputs["Fac"], From__Min=0.35, From__Max=0.65, To__Min=1 - noise, To__Max=1 + noise)
        c = node(nt, "ShaderNodeVectorMath", _operation="SCALE", i0=col, Scale=k.outputs[0])
        nt.links.new(c.outputs[0], b.inputs["Base Color"])
    if emit:
        b.inputs["Emission Color"].default_value = (*emit, 1)
        b.inputs["Emission Strength"].default_value = strength
    return m


def slate_mat():
    """old slate: every tile has its own tone and shine, rain has left long runs, lichen sits in great patches"""
    m = bpy.data.materials.new("slate"); m.use_nodes = True; n = scan._Tree(m.node_tree); p = next(q for q in m.node_tree.nodes if q.type == "BSDF_PRINCIPLED"); g, pos = stone_place(m.node_tree); tile = g.outputs["Random Per Island"]
    col = n.mix(tile, (.044, .047, .064, 1), (.112, .106, .112, 1)); col = n.mix(n.ramp(n.math("FRACT", n.math("MULTIPLY", tile, 31.7)), .86, .93), col, (.088, .066, .052, 1)); run = n.ramp(n.noise(pos, 1.0, 4, .6, stretch=(.9, .9, .06)), .40, .66); col = n.mix(n.math("MULTIPLY", run, .5), col, (.030, .032, .038, 1))
    lichen = n.math("MULTIPLY", n.ramp(n.noise(pos, .16, 3, .55), .52, .66), n.ramp(n.noise(pos, 2.6, 4, .7), .42, .60)); col = n.mix(n.math("MULTIPLY", lichen, .55), col, (.135, .140, .105, 1))
    # inside a tile: the split face of the stone and worn, pale edges; without it every tile is a small flat mirror
    split = n.noise(pos, 3.2, 5, .68, stretch=(1, 1, .45)); worn = n.ramp(n.noise(pos, 6.5, 4, .7), .54, .70); col = n.mix(n.math("MULTIPLY", worn, .38), col, (.150, .150, .152, 1)); col = n.mix(n.math("MULTIPLY", n.ramp(split, .56, .36), .55), col, (.026, .028, .034, 1))
    L = m.node_tree.links.new; L(col, p.inputs["Base Color"]); p.inputs["Specular IOR Level"].default_value = .24
    L(n.math("MINIMUM", 1.0, n.math("ADD", n("MapRange", {0: n.math("FRACT", n.math("MULTIPLY", tile, 7.3)), 3: .50, 4: .80}).outputs[0], n.math("MULTIPLY", split, .28))), p.inputs["Roughness"])
    lean = n("VectorMath", {0: n("VectorMath", {0: n("TexWhiteNoise", {"W": tile}, noise_dimensions="1D").outputs["Color"], 1: (.5, .5, .5)}, operation="SUBTRACT").outputs[0], "Scale": .11}, operation="SCALE").outputs[0]      # no two tiles lie at the same angle
    tilt = n("VectorMath", {0: n("VectorMath", {0: g.outputs["Normal"], 1: lean}).outputs[0]}, operation="NORMALIZE").outputs[0]; L(n("Bump", {"Height": split, "Strength": .75, "Distance": .10, "Normal": tilt}).outputs[0], p.inputs["Normal"]); return m


def make_mats():
    MATS[:] = [
        stone_mat("stone", (.60, .64, .70)),
        slate_mat(),
        plain_mat("glass", (.008, .01, .018), .55),       # old blind glass: clean glass shows the lightning as a white card
        plain_mat("candle", (.2, .08, .02), .5, emit=(1.0, .42, .09), strength=5.0),
        plain_mat("iron", (.030, .024, .022), .72, metal=.35),
        stone_mat("trim", (.80, .83, .87), .8),
    ]


# ---------- mesh builder ----------
class M:
    def __init__(s):
        s.v, s.f, s.m = [], [], []

    def add(s, verts, faces, mat):
        n = len(s.v)
        s.v.extend(verts)
        s.f.extend([tuple(i + n for i in f) for f in faces])
        s.m.extend([mat] * len(faces))

    def quad(s, a, b, c, d, mat=STONE):
        s.add([a, b, c, d], [(0, 1, 2, 3)], mat)

    def box(s, c, size, mat=STONE, rz=0.0, top=1.0):
        """c = centre of the bottom face; top = scale of the top face."""
        cx, cy, cz = c; sx, sy, sz = size[0] / 2, size[1] / 2, size[2]
        ca, sa = math.cos(rz), math.sin(rz)
        v = []
        for z, k in ((0, 1.0), (sz, top)):
            for x, y in ((-sx, -sy), (sx, -sy), (sx, sy), (-sx, sy)):
                x, y = x * k, y * k
                v.append((cx + x * ca - y * sa, cy + x * sa + y * ca, cz + z))
        s.add(v, [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], mat)

    def beam(s, a, b, w, t, mat=TRIM):
        """bar from a to b, section w x t."""
        a, b = np.array(a, float), np.array(b, float)
        d = b - a; d /= np.linalg.norm(d) or 1
        side = np.cross(d, (0, 0, 1) if abs(d[2]) < .9 else (0, 1, 0)); side /= np.linalg.norm(side)
        up = np.cross(side, d)
        o = [side * w / 2 + up * t / 2, -side * w / 2 + up * t / 2, -side * w / 2 - up * t / 2, side * w / 2 - up * t / 2]
        s.add([tuple(a + k) for k in o] + [tuple(b + k) for k in o],
              [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)], mat)

    def lathe(s, c, rings, n=32, mat=STONE, a0=0.0):
        """rings = [(radius, z), ...] turned round the vertical axis at c=(x,y)."""
        v = [(c[0] + r * math.cos(a0 + TAU * i / n), c[1] + r * math.sin(a0 + TAU * i / n), z) for r, z in rings for i in range(n)]
        f = [(j * n + i, j * n + (i + 1) % n, (j + 1) * n + (i + 1) % n, (j + 1) * n + i)
             for j in range(len(rings) - 1) for i in range(n)]
        s.add(v, f, mat)

    def mesh(s, name):
        me = bpy.data.meshes.new(name)
        me.from_pydata(s.v, [], s.f)
        for m in MATS:
            me.materials.append(m)
        me.polygons.foreach_set("material_index", np.array(s.m, np.int32))
        me.polygons.foreach_set("use_smooth", np.ones(len(s.f), bool))
        me.set_sharp_from_angle(angle=.5)
        me.update()
        return me


def obj(col, name, me, loc=(0, 0, 0), rz=0.0, pid=1):
    o = bpy.data.objects.new(name, me)
    o.location = loc; o.rotation_euler.z = rz; o.pass_index = pid
    col.objects.link(o)
    return o


# ---------- bay module ----------
def arch_z(x, a, spring, k):
    rad = 2 * a * k
    return spring + math.sqrt(max(rad * rad - (abs(x) + rad - a) ** 2, 0))


def bay(w, h, warm=False, frac=0.46, k=0.8, depth=0.55, chip=0):
    """flat wall module, x in [-w/2, w/2], z in [0, h], wall face at y=0, outward = -y.
    chip 1..5 breaks the arch stone in one place: that piece of the head drops 45 cm."""
    g = M()
    a = w * frac / 2
    sill, spring = h * 0.2, h * 0.62
    peak = arch_z(0, a, spring, k)
    if peak > h - .4:
        spring -= peak - (h - .4)
    xs = [-a + 2 * a * i / 12 for i in range(13)]
    for x0, x1 in ((-w / 2, -a), (a, w / 2)):
        g.quad((x0, 0, 0), (x1, 0, 0), (x1, 0, h), (x0, 0, h))
    top = [(x, arch_z(x, a, spring, k)) for x in xs]
    for s, ((x0, z0), (x1, z1)) in enumerate(zip(top, top[1:])):
        dz = .45 if s == 2 * chip else 0.0
        g.quad((x0, 0, 0), (x1, 0, 0), (x1, 0, sill), (x0, 0, sill))
        g.quad((x0, 0, z0 - dz), (x1, 0, z1 - dz), (x1, 0, h), (x0, 0, h))
        g.quad((x0, 0, z0), (x0, depth, z0), (x1, depth, z1), (x1, 0, z1), TRIM)          # soffit
        g.quad((x0, depth, sill), (x1, depth, sill), (x1, depth, z1), (x0, depth, z0), WARM if warm else GLASS)
        g.beam((x0 * 1.14, -.09, z0 + .2), (x1 * 1.14, -.09, z1 + .2), .22, .2)          # hood mould
    zs = arch_z(a, a, spring, k)
    for x in (-a, a):
        g.quad((x, 0, sill), (x, depth, sill), (x, depth, zs), (x, 0, zs), TRIM)        # jambs
        g.beam((x * 1.1, -.05, sill), (x * 1.1, -.05, zs), .2, .18)
    if warm:                                                                            # soot from the lamp over the arch
        g.quad((-a, -.01, zs + .05), (a, -.01, zs + .05), (a, -.01, zs + .9), (-a, -.01, zs + .9), GLASS)
    g.box((0, -.08, sill - .22), (2 * a + .7, .55, .24), TRIM)                          # sill
    y = depth * .6
    g.beam((0, y, sill), (0, y, arch_z(0, a, spring, k) - a * .55), .14, .16)            # mullion
    g.beam((-a, y, (sill + zs) / 2), (a, y, (sill + zs) / 2), .1, .1)                    # transom
    for cx in (-a / 2, a / 2):                                                           # tracery lancets
        p = [(cx + t * a / 2, y, arch_z(t * a / 2, a / 2, zs - a * .2, k)) for t in (-1, -.6, -.25, 0, .25, .6, 1)]
        for p0, p1 in zip(p, p[1:]):
            g.beam(p0, p1, .1, .12)
    zc, rc = arch_z(0, a, spring, k) - a * .55, a * .22                                   # oculus
    ring = [(rc * math.cos(TAU * i / 8), y, zc + rc * math.sin(TAU * i / 8)) for i in range(9)]
    for p0, p1 in zip(ring, ring[1:]):
        g.beam(p0, p1, .09, .1)
    return g


def bent(g, radius):
    """wrap a flat bay round a vertical axis; face at y=0 goes to the given radius, facing -y at angle 0."""
    out = M(); out.f, out.m = g.f, g.m
    out.v = [((radius - y) * math.sin(x / radius), -(radius - y) * math.cos(x / radius), z) for x, y, z in g.v]
    return out


BAYS = {}


def wall_bay(col, name, w, h, loc, rz, radius=None, warm_p=0.045):
    warm = R.random() < warm_p
    chip = CHIP.randint(1, 5) if CHIP.random() < .12 else 0          # 12% of the bays broken, in 5 ways
    key = (round(w, 2), round(h, 2), warm, chip, radius and round(radius, 2))
    if key not in BAYS:
        g = bay(w, h, warm, chip=chip)
        BAYS[key] = (bent(g, radius) if radius else g).mesh(f"bay{len(BAYS)}")
    obj(col, name, BAYS[key], loc, rz, pid=2)


def facade(col, p0, p1, z, h, rows=1, wb=4.0):
    """rows of bays on a straight wall from p0 to p1 (xy), outward = right side of p0->p1."""
    dx, dy = p1[0] - p0[0], p1[1] - p0[1]
    length = math.hypot(dx, dy); n = max(1, int(length // wb)); w = length / n
    rz = math.atan2(dy, dx)
    for j in range(rows):
        for i in range(n):
            t = (i + .5) / n
            wall_bay(col, "facade", w, h, (p0[0] + dx * t, p0[1] + dy * t, z + j * h), rz)


# ---------- roofs ----------
def tiles(g, P, U, V, N, w, h):
    """vectorised slate slabs: centres P, along-eave U, up-slope V, normal N (all (k,3))."""
    keep = np.array([DECAY.random() > .03 for _ in range(len(P))])
    P, U, V, N, w = P[keep], U[keep], V[keep], N[keep], w[keep]
    slip = np.array([DECAY.random() < .06 for _ in range(len(P))])      # slipped: pushed out of the course
    P = P + N * (.07 * slip)[:, None]
    jit = np.random.default_rng(len(P)).uniform(-1, 1, (len(P), 3))
    U = U + V * jit[:, :1] * .05
    hw = (w * .47)[:, None] * U
    low = P + N * (.085 + jit[:, 1:2] * .02) - V * (h * jit[:, 2:] * .08)
    high = P + V * h * 1.55 + N * .02
    q = [low - hw, low + hw, high + hw, high - hw]
    v = np.stack(q + [x - N * .045 for x in q], 1).reshape(-1, 3)
    faces = [(0, 1, 2, 3), (4, 5, 1, 0), (5, 6, 2, 1), (7, 4, 0, 3)]
    g.add(list(map(tuple, v)), [tuple(8 * i + a for a in f) for i in range(len(P)) for f in faces], SLATE)


def cone_roof(g, c, r, z, height, n=32, th=.34, finial=True, prof=None):
    """r = radius of the eave; prof = measured [[z, radius], ...] instead of the usual witch hat."""
    prof = [(q, zz) for zz, q in prof] if prof else [(r, z), (r * .83, z + height * .07), (r * .57, z + height * .33), (r * .29, z + height * .66), (.06, z + height)]
    prof[-1] = (.06, prof[-1][1])
    g.lathe(c, [(a - .05, b) for a, b in prof], n, SLATE)
    P, U, V, N, W = [], [], [], [], []
    for (r0, z0), (r1, z1) in zip(prof, prof[1:]):
        L = math.hypot(r0 - r1, z1 - z0); rows = max(1, int(L / th))
        for j in range(rows):
            t = j / rows
            rr, zz = r0 + (r1 - r0) * t, z0 + (z1 - z0) * t
            cnt = max(5, int(TAU * rr / .42))
            a = (np.arange(cnt) + .5 * (j % 2) + R.random() * .2) * TAU / cnt
            ca, sa, o = np.cos(a), np.sin(a), np.zeros(cnt)
            vr, vz = (r1 - r0) / L, (z1 - z0) / L
            P.append(np.stack([c[0] + rr * ca, c[1] + rr * sa, o + zz], 1))
            U.append(np.stack([-sa, ca, o], 1))
            V.append(np.stack([vr * ca, vr * sa, o + vz], 1))
            N.append(np.stack([vz * ca, vz * sa, o - vr], 1))
            W.append(o + TAU * rr / cnt)
    tiles(g, *map(np.concatenate, (P, U, V, N, W)), L / rows)
    g.lathe(c, [(r * .9, z - .25), (r * 1.02, z - .2), (r * 1.02, z + .08)], n, TRIM)
    if finial:
        top = z + height
        g.lathe(c, [(.3, top - .7), (.1, top), (.34, top + .35), (.07, top + .8), (.04, top + 3.0), (0, top + 3.3)], 8, IRON)
        g.beam((c[0] - .7, c[1], top + 2.2), (c[0] + .7, c[1], top + 2.2), .09, .09, IRON)


def slope(g, a, b, c, d, th=.34):
    """tiled roof plane: eave a->b, ridge d->c (seen from outside, counter clockwise a,b,c,d)."""
    a, b, c, d = (np.array(p, float) for p in (a, b, c, d))
    n = np.cross(b - a, d - a); n /= np.linalg.norm(n)
    g.quad(*(tuple(p - n * .05) for p in (a, b, c, d)), SLATE)
    rows = max(1, int(np.linalg.norm((d + c) / 2 - (a + b) / 2) / th))
    P, U, V, W = [], [], [], []
    for j in range(rows):
        t = j / rows
        l, r = a + (d - a) * t, b + (c - b) * t
        length = np.linalg.norm(r - l); cnt = max(1, int(length / .45))
        s = ((np.arange(cnt) + .5) / cnt)[:, None]
        P.append(l + (r - l) * s)
        u = (r - l) / (length or 1)
        v = (d - a) * (1 - .5) + (c - b) * .5
        v = v - u * v.dot(u); v /= np.linalg.norm(v)
        U.append(np.tile(u, (cnt, 1))); V.append(np.tile(v, (cnt, 1))); W.append(np.full(cnt, length / cnt))
    P, U, V, W = map(np.concatenate, (P, U, V, W))
    tiles(g, P, U, V, np.tile(n, (len(P), 1)), W, np.linalg.norm((d + c) / 2 - (a + b) / 2) / rows)


def pinnacle(g, x, y, z, s=1.0):
    g.box((x, y, z), (1.1 * s, 1.1 * s, 2.6 * s), TRIM)
    g.box((x, y, z + 2.6 * s), (1.45 * s, 1.45 * s, .3 * s), TRIM)
    g.box((x, y, z + 2.9 * s), (1.0 * s, 1.0 * s, 4.2 * s), TRIM, top=.03)
    for k in (1.0, 2.0, 2.9):
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            q = .55 * s * (1 - k / 4.2)
            g.box((x + dx * q, y + dy * q, z + 2.9 * s + k * s), (.2 * s, .2 * s, .25 * s), TRIM)


def crown(g, c, r, z, n=32):
    """corbel table, gallery floor, parapet with merlons; returns parapet top."""
    g.lathe(c, [(r, z - 2.0), (r + .15, z - 1.9), (r + .15, z - 1.75)], n, TRIM)
    cnt = max(10, int(TAU * r / 1.25))
    for i in range(cnt):
        a = TAU * i / cnt
        for k, (out, zz) in enumerate(((.35, -1.7), (.65, -1.2), (.95, -.7))):
            rr = r + out / 2
            g.box((c[0] + rr * math.cos(a), c[1] + rr * math.sin(a), z + zz), (out + .2, .42, .5), TRIM, rz=a)
    R1 = r + 1.05
    g.lathe(c, [(r - .2, z - .25), (R1, z - .25), (R1, z + .2), (R1 - .15, z + .2), (R1 - .15, z + 1.2),
                (R1 - .65, z + 1.2), (R1 - .65, z + .2), (r - .2, z + .2)], n)
    mc = max(8, int(TAU * R1 / 1.8))
    for i in range(mc):
        a = TAU * i / mc; rr = R1 - .4
        p = (c[0] + rr * math.cos(a), c[1] + rr * math.sin(a))
        g.box((*p, z + 1.2), (.55, .95, .85), rz=a)
        g.box((*p, z + 2.05), (.75, 1.05, .16), TRIM, rz=a)
    return z + 2.2


# ---------- tower ----------
def tower(col, name, c, r, z0, z1, roof=None, bays=(), ribs=0, pointed=False, n=None):
    g = M(); n = n or (32 if r > 4 else 16)
    base = [(r * 1.22, z0), (r * 1.22, z0 + 1.2), (r, z0 + 3.4)]
    if pointed:  # hanging lower end: stepped cone of corbels
        base = [(0, z0 - r * 2.6), (r * .18, z0 - r * 2.2), (r * .35, z0 - r * 1.5), (r * .3, z0 - r * 1.4), (r * .7, z0 - r * .7), (r * .65, z0 - r * .6), (r * 1.08, z0), (r, z0 + .5)]
    g.lathe(c, base, n)
    # core wall: full radius between bay bands, recessed behind them
    z = base[-1][1]
    for bz, bh in bays:
        g.lathe(c, [(r, z), (r, bz), (r - 1.0, bz)], n)
        g.lathe(c, [(r - 1.0, bz + bh), (r, bz + bh)], n)
        for zz in (bz - .35, bz + bh):
            g.lathe(c, [(r, zz), (r + .38, zz + .12), (r + .38, zz + .3), (r, zz + .42)], n, TRIM)
        cnt = max(5, int(TAU * r / 3.6)); w = TAU * r / cnt
        for i in range(cnt):
            wall_bay(col, name + "_bay", w, bh, (c[0], c[1], bz), TAU * i / cnt, radius=r)
        z = bz + bh
    g.lathe(c, [(r, z), (r, z1)], n)
    for i in range(ribs):
        a = TAU * (i + .5) / ribs
        for k, (zz0, zz1, d) in enumerate(((z0, z0 + (z1 - z0) * .4, 2.4), (z0 + (z1 - z0) * .4, z0 + (z1 - z0) * .72, 1.6), (z0 + (z1 - z0) * .72, z1 - 2, 1.0))):
            p = (c[0] + (r + d / 2 - .1) * math.cos(a), c[1] + (r + d / 2 - .1) * math.sin(a))
            g.box((*p, zz0), (d, 1.3, zz1 - zz0), rz=a)
            q = (c[0] + (r + d * .35) * math.cos(a), c[1] + (r + d * .35) * math.sin(a))
            g.box((*q, zz1), (d, 1.4, 1.5), TRIM, rz=a, top=.15)
        pinnacle(g, c[0] + (r + .7) * math.cos(a), c[1] + (r + .7) * math.sin(a), z1 - 2.5, .8)
    top = crown(g, c, r, z1, n)
    if roof:
        rr = r * .93
        g.lathe(c, [(rr, z1), (rr, z1 + 4.2)], n)
        for i in range(max(4, int(r * 1.3))):   # dark lancets in the drum under the roof
            a = TAU * i / max(4, int(r * 1.3))
            g.box((c[0] + rr * math.cos(a), c[1] + rr * math.sin(a), z1 + 1.2), (.12, min(.8, r * .25), 2.4), GLASS, rz=a)
        cone_roof(g, c, r, z1 + 4.2, roof, n)
        if r > 3 and z1 < 30:            # the twins stay clean: the camera passes close to them
            for i in range(4):
                dormer(g, c, r * .86, z1 + 4.2 + roof * .14, TAU * i / 4 + .4, min(1.6, r * .26))
    obj(col, name, g.mesh(name), pid=3)
    return top


def dormer(g, c, r, z, a, s):
    ca, sa = math.cos(a), math.sin(a)
    P = lambda out, side, up: (c[0] + (r + out) * ca - side * sa, c[1] + (r + out) * sa + side * ca, z + up)
    g.box(P(-s * .2, 0, 0), (s * 1.6, s, s * 1.3), rz=a)
    g.quad(P(s * .62, -s * .3, .2), P(s * .62, s * .3, .2), P(s * .62, s * .3, s), P(s * .62, -s * .3, s), GLASS)
    for k in (1, -1):
        g.quad(P(s * .9, k * s * .65, s * 1.2), P(-s, k * s * .65, s * 1.2), P(-s, 0, s * 2.3), P(s * .9, 0, s * 2.3), SLATE)
    g.add([P(s * .6, -s * .5, s * 1.3), P(s * .6, s * .5, s * 1.3), P(s * .6, 0, s * 2.2)], [(0, 1, 2)], STONE)
    g.beam(P(s * .9, 0, s * 2.2), P(s * .9, 0, s * 3.1), .08, .08, IRON)


# ---------- hall with gable roof ----------
def hall(col, name, c, rz, L, W, z0, wall, ridge, bays=((2.0, 8.0),), buttress=True, rose=True):
    """long axis = local x. built at origin, then placed."""
    g = M()
    hx, hy = L / 2, W / 2
    g.box((0, 0, z0), (L - 1.2, W - 1.2, wall))
    for z, t in ((z0, .7), (z0 + wall - .5, .6)):
        g.box((0, 0, z), (L + .7, W + .7, t), TRIM)
    for y, s in ((-hy, -1), (hy, 1)):
        e = z0 + wall
        if s < 0:
            slope(g, (-hx, y - .5, e), (hx, y - .5, e), (hx, 0, e + ridge), (-hx, 0, e + ridge))
        else:
            slope(g, (hx, y + .5, e), (-hx, y + .5, e), (-hx, 0, e + ridge), (hx, 0, e + ridge))
        if buttress:
            n = int(L // 4.6)
            for i in range(n + 1):
                x = -hx + L * i / n
                g.box((x, y + s * 2.6, z0), (1.0, 1.6, wall * .72))
                pinnacle(g, x, y + s * 2.6, z0 + wall * .72, .75)
                g.beam((x, y + s * 2.4, z0 + wall * .66), (x, y, z0 + wall * .94), .55, .7)   # flying strut
                g.box((x, y + s * .35, z0), (.8, .8, wall))
                pinnacle(g, x, y + s * .35, e, .5)
    for i in range(int(L * 1.4)):   # ridge crest
        x = -hx + i / 1.4
        g.box((x, 0, z0 + wall + ridge), (.12, .12, .55 + .5 * (i % 4 == 0)), IRON, top=.2)
    for x, s in ((-hx, -1), (hx, 1)):   # gable ends
        e = z0 + wall
        g.add([(x, -hy - .2, e), (x, hy + .2, e), (x, 0, e + ridge + .6)], [(0, 1, 2)], STONE)
        for y in (-hy - .4, hy + .4):
            g.beam((x + s * .2, y, e), (x + s * .2, 0, e + ridge + 1.0), .6, .5)
        pinnacle(g, x, 0, e + ridge + .4, .8)
        if rose:
            zc, rr = e + ridge * .28, min(W, ridge) * .19
            disc = [(x + s * .06, rr * math.cos(TAU * i / 24), zc + rr * math.sin(TAU * i / 24)) for i in range(24)]
            g.add(disc, [tuple(range(24))], GLASS)
            for q, t in ((1.0, .45), (.45, .2)):
                p = [(x + s * .2, q * rr * math.cos(TAU * i / 24), zc + q * rr * math.sin(TAU * i / 24)) for i in range(25)]
                for p0, p1 in zip(p, p[1:]):
                    g.beam(p0, p1, t, t)
            for i in range(12):
                a = TAU * i / 12
                g.beam((x + s * .15, .45 * rr * math.cos(a), zc + .45 * rr * math.sin(a)), (x + s * .15, rr * math.cos(a), zc + rr * math.sin(a)), .18, .18)
    o = obj(col, name, g.mesh(name), (c[0], c[1], 0), rz, pid=4)
    ca, sa = math.cos(rz), math.sin(rz)
    W2 = lambda x, y: (c[0] + x * ca - y * sa, c[1] + x * sa + y * ca)
    for bz, bh in bays:
        facade(col, W2(-hx, -hy - .02), W2(hx, -hy - .02), z0 + bz, bh, wb=4.6)
        facade(col, W2(hx, hy + .02), W2(-hx, hy + .02), z0 + bz, bh, wb=4.6)
        facade(col, W2(hx + .02, -hy), W2(hx + .02, hy), z0 + bz, bh, wb=4.6)
        facade(col, W2(-hx - .02, hy), W2(-hx - .02, -hy), z0 + bz, bh, wb=4.6)
    return o


# ---------- parts of the movie castle, measured by Astra (castle.json) ----------
def merlons(g, c, r, z, h=1.5, w=1.5, t=.6, a0=0.0):
    n = max(6, int(TAU * r / (w * 1.75)))
    g.lathe(c, [(r + .12, z - .35), (r + .12, z), (r + .02, z), (r + .02, z + .7), (r - t, z + .7), (r - t, z - .35)], 40)
    for i in range(n):
        a = a0 + TAU * i / n
        p = (c[0] + (r - t / 2) * math.cos(a), c[1] + (r - t / 2) * math.sin(a))
        g.box((*p, z + .7), (t, w, h - .7), rz=a)
        g.box((*p, z + h), (t + .25, w + .2, .16), TRIM, rz=a, top=.8)


def corbels(g, c, r0, r1, z0, z1, w=.42, step=1.25):
    n = max(8, int(TAU * r1 / step))
    for i in range(n):
        a = TAU * i / n
        for k in range(3):
            out = (r1 - r0) * (k + 1) / 3
            rr = r0 + out / 2 - .1
            g.box((c[0] + rr * math.cos(a), c[1] + rr * math.sin(a), z0 + (z1 - z0) * k / 3), (out + .2, w, (z1 - z0) / 3 + .02), TRIM, rz=a)


def fill_rows(z0, z1, h=2.4, group=3, blank=2.4):
    """window rows from the top down: three rows, a blank band, three rows ..."""
    rows, z, k = [], z1, 0
    while z - h > z0:
        z -= h; rows.append((z, h - .15)); k += 1
        if k % group == 0:
            z -= blank
    return rows[::-1]


def rtower(col, name, c, rings, rows=(), n=48, bw=2.2, ribs=0, pid=3, warm_p=.025):
    """round tower from a [z, radius] profile; the windows are cut into it as instanced bays."""
    g = M()
    zs, rs = [p[0] for p in rings], [p[1] for p in rings]
    R_ = lambda z: float(np.interp(z, zs, rs))
    edges = [zs[0]] + [e for z, h in rows for e in (z, z + h)] + [zs[-1]]
    for za, zb in zip(edges[::2], edges[1::2]):
        g.lathe(c, [(R_(za), za)] + [(r, z) for z, r in rings if za < z < zb] + [(R_(zb), zb)], n)
    prev = None
    for z, h in rows:
        r = min(R_(z), R_(z + h))
        g.lathe(c, [(R_(z), z), (r - 1.0, z), (r - 1.0, z + h), (R_(z + h), z + h)], n)
        cnt = max(6, round(TAU * r / bw)); w = TAU * r / cnt
        for i in range(cnt):
            wall_bay(col, name + "_bay", w, h, (c[0], c[1], z), TAU * (i + .5) / cnt, radius=r, warm_p=warm_p)
        if prev is None or z - prev > .5:      # string course under each group
            g.lathe(c, [(r, z - .32), (r + .26, z - .24), (r + .26, z - .1), (r, z)], n, TRIM)
        prev = z + h
    for i in range(ribs):                       # slim engaged shafts
        a = TAU * i / ribs
        for (za, ra), (zb, rb) in zip(rings, rings[1:]):
            if zb - za > 1:
                g.beam((c[0] + (ra + .1) * math.cos(a), c[1] + (ra + .1) * math.sin(a), za), (c[0] + (rb + .1) * math.cos(a), c[1] + (rb + .1) * math.sin(a), zb), .5, .5)
    obj(col, name, g.mesh(name), pid=pid)


def hang(g, c, r, z, h, n=32, steps=4):
    """stepped cone that hangs under a turret, from radius r at z down to a tip at z - h."""
    prof = [(0, z - h), (r * .1, z - h * .96)]
    for k in range(steps):
        t = (k + 1) / steps
        q = r * (.14 + .86 * t ** .8)
        zz = z - h * (1 - t) ** 1.0 - h * .12 * (1 - t)
        prof += [(q * .84, zz - .55), (q, zz - .3), (q, zz)] if k < steps - 1 else [(r * .9, z - .7), (r * 1.06, z - .4), (r * 1.06, z)]
    g.lathe(c, prof, n, TRIM if r < 3 else STONE)


def turret(col, d, bw=1.7, n=40):
    """any round tower of castle.json except the keep: shaft, hanging lower end, roof or crenels."""
    c = (d["x"], d["y"]); z1 = d["z1"]; r = d["r"]; name = d["id"]
    hangs = d["rings"][0][1] == 0
    z0 = next(z for z, q in d["rings"] if q >= r - .01) if hangs else d["z0"]
    rtower(col, name, c, [[z0, r], [z1, r]], fill_rows(z0 + .8, z1 - .7, 2.4 if r > 3 else 2.0), n, bw=bw if r < 3 else 2.1)
    g = M()
    if hangs:
        hang(g, c, r, z0, z0 - d["rings"][0][0], n, 5 if r > 3 else 3)
    if d["crenels"]:
        corbels(g, c, r, r + .5, z1 - 1.3, z1, .3, .9)
        merlons(g, c, r + .5, z1 + .3, 1.5, 1.1, .45)
        g.lathe(c, [(0, z1 + .2), (r + .3, z1 + .2)], n)
    if d["roof"] == "cone":
        corbels(g, c, r, max(d["roof_r"] - .15, r + .1), z1 - .9, z1, .28, .85)
        cone_roof(g, c, d["roof_r"], z1, d["roof_h"], n, prof=d.get("roof_profile"))
        if r > 3 and z1 < 30:            # the twins stay clean: the camera passes close to them
            for i in range(4):
                dormer(g, c, d["roof_r"] * .62, z1 + d["roof_h"] * .16, TAU * i / 4 + .6, min(1.15, r * .24))
    obj(col, name + "_top", g.mesh(name + "_top"), pid=3)


def hip_roof(g, c, rz, hx, hy, z, h, ridge=0.0, over=1.2, flare=.12, crest=True):
    """tiled hip roof with a witch-hat eave; ridge = half length of the ridge along local x."""
    ca, sa = math.cos(rz), math.sin(rz)
    W = lambda x, y, zz: (c[0] + x * ca - y * sa, c[1] + x * sa + y * ca, zz)
    def ring(x, y, zz):
        return [W(-x, -y, zz), W(x, -y, zz), W(x, y, zz), W(-x, y, zz)]
    k = .86
    rs = [ring(hx + over, hy + over, z - over * .25), ring(ridge + (hx - ridge) * k, hy * k, z + h * flare), ring(max(ridge, .03), .03, z + h)]
    for lo, hi in zip(rs, rs[1:]):
        for i in range(4):
            slope(g, lo[i], lo[(i + 1) % 4], hi[(i + 1) % 4], hi[i])
            g.beam(lo[i], hi[i], .3, .3, IRON)
    g.add(ring(hx + over, hy + over, z - over * .25 - .25), [(3, 2, 1, 0)], TRIM)
    for i in range(4):
        g.beam(rs[0][i], rs[0][(i + 1) % 4], .28, .4, TRIM)
    if crest:
        for x in ([-ridge, ridge] if ridge > .5 else [0]):
            g.lathe(W(x, 0, 0)[:2], [(.26, z + h - .4), (.1, z + h + .4), (.3, z + h + .8), (.06, z + h + 1.2), (0, z + h + 3.0)], 8, IRON)
        for i in range(int(ridge * 2 / .7)):
            p = W(-ridge + .7 * i, 0, z + h)
            g.box(p, (.1, .1, .8), IRON, top=.2)


def block(col, name, c, rz, L, W_, z0, z1, rows=(), roof=0.0, ridge=0.0, over=1.0, wb=3.4, crenels=False, dormers=0, pid=4, butt=1, lv=(.2, .45), ds=1.25):
    """rectangular building: corner buttresses, windows, hip roof or crenels."""
    g = M()
    hx, hy = L / 2, W_ / 2
    ca, sa = math.cos(rz), math.sin(rz)
    P = lambda x, y: (c[0] + x * ca - y * sa, c[1] + x * sa + y * ca)
    edges = [z0] + [e for z, h in rows for e in (z, z + h)] + [z1]
    for za, zb in zip(edges[::2], edges[1::2]):
        g.box((*c, za), (L, W_, zb - za), rz=rz)
    for z, h in rows:
        g.box((*c, z - .1), (L - 1.4, W_ - 1.4, h + .2), rz=rz)
        g.box((*c, z - .4), (L + .5, W_ + .5, .3), TRIM, rz=rz)
        for a, b in (((-hx, -hy), (hx, -hy)), ((hx, -hy), (hx, hy)), ((hx, hy), (-hx, hy)), ((-hx, hy), (-hx, -hy))):
            facade(col, P(*a), P(*b), z, h, wb=wb)
    for x, y in ((-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy)):
        for k, s in ((1.0, 1.5), (.66, 2.1), (.36, 2.7)) if butt else ((1.0, .7),):
            g.box((*P(x, y), z0), (s, s, (z1 - z0) * k - .6), rz=rz)
            if k < 1:
                g.box((*P(x, y), z0 + (z1 - z0) * k - .6), (s, s, .9), TRIM, rz=rz, top=.6)
    for i, a in enumerate((L, W_, L, W_)):       # corbel frieze under the eave
        n = int(a / 1.1)
        for j in range(n):
            t = -a / 2 + a * (j + .5) / n
            x, y, r2 = ((t, -hy - .3, 0), (hx + .3, t, math.pi / 2), (t, hy + .3, 0), (-hx - .3, t, math.pi / 2))[i]
            g.box((*P(x, y), z1 - 1.3), (.4, .7, 1.0), TRIM, rz=rz + r2)
    g.box((*c, z1 - .35), (L + 1.3, W_ + 1.3, .4), TRIM, rz=rz)
    if roof:
        hip_roof(g, c, rz, hx, hy, z1 + .05, roof, ridge, over)
        for i in range(dormers):
            for s in (-1, 1):
                for v in lv:
                    x = (-ridge if ridge else 0) + (2 * ridge * (i + .5) / dormers if ridge else 0)
                    y = s * (hy * (1 - v) * .98)
                    p = P(x, y)
                    dormer(g, p, 0.0, z1 + roof * v, rz + s * math.pi / 2, ds)
    if crenels:
        g.box((*c, z1), (L + .8, W_ + .8, .3), rz=rz)
        for i, a in enumerate((L, W_, L, W_)):
            n = max(1, int(a / 2.0))
            for j in range(n + 1):
                t = -a / 2 + a * j / n
                x, y, r2 = ((t, -hy, 0), (hx, t, math.pi / 2), (t, hy, 0), (-hx, t, math.pi / 2))[i]
                g.box((*P(x, y), z1 + .3), (1.1, .6, 1.3), rz=rz + r2)
                g.box((*P(x, y), z1 + 1.6), (1.25, .75, .15), TRIM, rz=rz + r2)
    obj(col, name, g.mesh(name), pid=pid)


def walk(col, name, a, b, width, bulge=0.0, arch=0.0, depth=.6, n=28):
    """covered-wall walk between two towers: deck, parapets, balusters, ribs or an arch below."""
    g = M()
    a, b = np.array(a, float), np.array(b, float)
    d = b - a; hor = np.array((d[0], d[1], 0)); L = np.linalg.norm(hor); hor /= L
    side = np.array((-hor[1], hor[0], 0)); rz = math.atan2(hor[1], hor[0]); up = np.array((0, 0, 1.0))
    at = lambda t: a + d * t + up * bulge * 4 * t * (1 - t)
    lo = lambda t: at(t) - up * (depth + arch * (1 - math.sin(math.pi * t)))
    for i in range(n):
        t0, t1 = i / n, (i + 1) / n
        p0, p1, q0, q1 = at(t0), at(t1), lo(t0), lo(t1)
        s = side * width / 2
        for u0, u1, v0, v1, m in ((p0 - s, p1 - s, p1 + s, p0 + s, TRIM), (q0 + s, q1 + s, q1 - s, q0 - s, STONE), (q0 - s, q1 - s, p1 - s, p0 - s, STONE), (p0 + s, p1 + s, q1 + s, q0 + s, STONE)):
            g.quad(tuple(u0), tuple(u1), tuple(v0), tuple(v1), m)
        for k in (-1, 1):
            e = side * k * (width / 2 - .05)
            g.beam(tuple(p0 + e + up * 1.15), tuple(p1 + e + up * 1.15), .32, .2)
            g.beam(tuple(p0 + e * 1.08 - up * .15), tuple(p1 + e * 1.08 - up * .15), .3, .28)
            for w in (.25, .75):
                p = at(t0 + (t1 - t0) * w) + e
                g.box((p[0], p[1], p[2]), (.24, .2, 1.1), TRIM, rz=rz)
            if i % 4 == 0 and name != "high_walk":      # this one is plain in the movie
                g.box((p0[0] + e[0], p0[1] + e[1], p0[2] - .3), (.5, .5, 1.9), TRIM, rz=rz)
                g.box((p0[0] + e[0], p0[1] + e[1], p0[2] + 1.6), (.4, .4, .5), TRIM, rz=rz, top=.05)
        if i % 2 == 0:      # ribs below
            g.beam(tuple(q0 - s * .8 - up * .12), tuple(q0 + s * .8 - up * .12), .3, .3)
    obj(col, name, g.mesh(name), pid=5)


def corbel_mass(col, d):
    """the stepped wedge that carries the terrace beside the keep."""
    g = M(); rz = math.radians(d["angle_deg"]); c = (d["x"], d["y"])
    (za, wa, da), (zb, wb, db), (zc, _, _) = d["levels"]
    for k in range(6):
        t0, t1 = k / 6, (k + 1) / 6
        g.box((*c, za + (zb - za) * t0), (wa + (wb - wa) * t1, da + (db - da) * t1, (zb - za) / 6 - .25), rz=rz, top=1.0)
        g.box((*c, za + (zb - za) * t1 - .25), (wa + (wb - wa) * t1 + .4, da + (db - da) * t1 + .4, .25), TRIM, rz=rz)
    obj(col, d["id"], g.mesh(d["id"]), pid=4)
    block(col, d["id"] + "_top", c, rz, wb, db, zb, zc + 1.2, crenels=True)


def arcade(col, d):
    """curved gallery with rows of open windows and a crenellated terrace."""
    a, b, k = (np.array(d[q][:2], float) for q in ("start", "end", "control"))
    n = d["bays"]; w = d["width"]; z0 = d["z0"]; H = d["height"]; rh = (H - 1.2) / d["rows"]
    P = lambda t: a * (1 - t) ** 2 + k * 2 * t * (1 - t) + b * t * t
    pts = [P(i / n) for i in range(n + 1)]
    g = M()
    for p, q in zip(pts, pts[1:]):
        L = math.hypot(*(q - p)); rz = math.atan2(q[1] - p[1], q[0] - p[0]); u = (q - p) / L; o = np.array((u[1], -u[0]))
        m = (p + q) / 2
        g.box((*(m - o * (w / 2 + .5)), z0 - 8), (L + .8, w - 1, H + 8), rz=rz)
        g.box((*(m - o * .55), z0 - 8), (L + .1, 1.1, 8), rz=rz)
        for r in range(d["rows"] + 1):
            g.box((*(m + o * .1), z0 + r * rh - .15), (L + .15, 1.4, .3), TRIM, rz=rz)
        for r in range(d["rows"]):
            for j in range(2):
                c = p + (q - p) * (j + .5) / 2
                wall_bay(col, "gallery_bay", L / 2, rh, (*c, z0 + r * rh), rz, warm_p=.03)
        g.box((*(p + o * .12), z0 - 8), (.42, .7, H + 8), rz=rz)
        g.box((*(m + o * .1), z0 + H - 1.0), (L + .1, 1.0, 1.4), rz=rz)
        for j in (.25, .75):
            g.box((*(p + (q - p) * j + o * .2), z0 + H + .4), (L * .3, .6, 1.1), rz=rz)
    obj(col, d["id"], g.mesh(d["id"]), pid=4)


def low_wall(col, d):
    """plain crenellated wall from start to end; the top may slope."""
    g = M(); a, b = np.array(d["start"], float), np.array(d["end"], float); n = max(2, int(np.linalg.norm(b - a) / 2.2))
    rz = math.atan2(b[1] - a[1], b[0] - a[0]); L = math.hypot(*(b - a)[:2]) / n
    for i in range(n):
        p = a + (b - a) * (i + .5) / n
        g.box((p[0], p[1], p[2] - d["depth"]), (L + .02, d["width"], d["depth"]), rz=rz)
        g.box((p[0], p[1], p[2] - .1), (L + .02, d["width"] + .4, .25), TRIM, rz=rz)
        g.box((p[0], p[1], p[2]), (L * .55, d["width"] * .5, 1.2), rz=rz)
    obj(col, d["id"], g.mesh(d["id"]), pid=6)


def curtain(col, wall, gaps=()):
    """gaps = [(edge index, from, to)] in metres along the edge."""
    g = M()
    pts, z0, z1, th = wall["points"], wall["bottom_z"], wall["top_z"], wall["thickness"]
    H = z1 - z0
    cracks = []                                                 # 4 cracks: edge, start along the edge, length
    for _ in range(4):
        i = CHIP.randrange(len(pts)); q = pts[(i + 1) % len(pts)]
        ln = math.hypot(q[0] - pts[i][0], q[1] - pts[i][1])
        cracks.append((i, CHIP.uniform(0, max(1.0, ln - 20)), CHIP.uniform(6, 20)))
    for i, p in enumerate(pts):
        q = pts[(i + 1) % len(pts)]
        full = math.hypot(q[0] - p[0], q[1] - p[1])
        ux, uy = (q[0] - p[0]) / full, (q[1] - p[1]) / full
        rz = math.atan2(uy, ux)
        cut = sorted((a, b) for e, a, b in gaps if e == i)
        s = [0] + [x for ab in cut for x in ab] + [full]
        for a, b in zip(s[::2], s[1::2]):
            L = b - a
            at = lambda t, out=0.0: (p[0] + ux * (a + t) + uy * out, p[1] + uy * (a + t) - ux * out)
            g.box((*at(L / 2, -th / 2), z0 - 6), (L, th, H + 6 - 1.6), rz=rz)
            g.box((*at(L / 2, .25), z0 - 7), (L, 1.2, 4.5), rz=rz, top=.75)
            for z, t, o in ((z0 + 4, .4, .3), (z1 - 5.2, .35, .25), (z1 - 2.3, .4, .75)):
                g.box((*at(L / 2, o / 2 - .2), z), (L, o + .4, t), TRIM, rz=rz)
            n = int(L / 1.2)
            for k in range(n):
                for j in range(3):
                    g.box((*at((k + .5) * L / n, .1 + .13 * j), z1 - 3.7 + .45 * j), (.4, .35 + .26 * j, .5), TRIM, rz=rz)
            g.box((*at(L / 2, .45), z1 - 1.9), (L, .55, 1.9), rz=rz)          # parapet
            n = max(1, int(L / 2.1))
            for k in range(n):
                t = (k + .5) * L / n
                if DECAY.random() < .08:      # knocked off
                    continue
                hm = .95 if DECAY.random() > .15 else .5          # or the top corner knocked down
                g.box((*at(t, .45), z1), (1.15, .55, hm), rz=rz)
                g.box((*at(t, .45), z1 + hm), (1.3, .72, .16), TRIM, rz=rz, top=.85)
            n = int(L // 7.5)
            for k in range(1, n):
                t = k * L / n
                g.box((*at(t, .7), z0 - 7), (1.6, 1.8, H * .5 + 7), rz=rz)
                g.box((*at(t, .7), z0 + H * .5), (1.6, 1.8, 2.2), TRIM, rz=rz, top=.35)
            for k in range(int(L // 3.6)):
                t = (k + .5) * L / int(L // 3.6)
                g.box((*at(t, .03), z1 - 8.6), (.24, .1, 2.0), GLASS, rz=rz)
                g.box((*at(t, .03), z1 - 7.8), (.7, .1, .22), GLASS, rz=rz)
        for a, b in cut:                                                         # the dark notch: a recessed wall
            at = lambda t, out=0.0: (p[0] + ux * t + uy * out, p[1] + uy * t - ux * out)
            g.box((*at((a + b) / 2, -th - 2.4), z0 - 10), (b - a + 3, 1.6, H + 6), rz=rz)
    for i, s0, lc in cracks:                                     # dark cracks down the face, rubble at the foot
        p = pts[i]; q = pts[(i + 1) % len(pts)]; ux, uy = (q[0] - p[0]) / math.hypot(q[0] - p[0], q[1] - p[1]), (q[1] - p[1]) / math.hypot(q[0] - p[0], q[1] - p[1])
        rz = math.atan2(uy, ux); at = lambda s, out=0.0: (p[0] + ux * s + uy * out, p[1] + uy * s - ux * out)
        for j in range(int(lc / .9)):
            x, y = at(s0 + CHIP.uniform(-.15, .15), .03)
            g.box((x, y, z1 - 2.0 - .9 * j - .9), (.22, .05, .9), GLASS, rz=rz)
        for fx in (-1.2, 1.4):
            x, y = at(s0 + fx, 1.2)
            g.box((x, y, z0 - 1.0), (1.3, .7, .9), STONE, rz=rz + CHIP.uniform(-.2, .2))
    obj(col, "curtain", g.mesh("curtain"), pid=6)


def wall_tower(col, d):
    c = (d["x"], d["y"]); g = M(); n = d.get("sides", 8); a0 = math.pi / 8
    top = d["rings"][-1][0]; r, rb = 4.2, 4.9      # the shaft gets wider downwards
    z0 = d["rings"][1][0]
    g.lathe(c, [(rb, z0), (r, top)], n, STONE, a0)
    # lower end: stepped pointed cone, as in the movie, with ledges
    z0, zt = d["rings"][1][0], d["rings"][0][0]
    prof = [(0, zt)]
    for t in (.12, .3, .52, .76):
        prof += [(5 * t * .97, zt + (z0 - zt) * t - .3), (5 * t + .28, zt + (z0 - zt) * t), (5 * t + .28, zt + (z0 - zt) * t + .35), (5 * t * 1.02, zt + (z0 - zt) * t + .5)]
    g.lathe(c, prof + [(5.0, z0 - .6), (5.25, z0 - .2), (5.25, z0 + .3), (4.85, z0 + .5)], n, STONE, a0)
    for z in (z0 + 6.5, top - 7.5):
        q = rb + (r - rb) * (z - z0) / (top - z0)
        g.lathe(c, [(q, z), (q + .3, z + .1), (q + .3, z + .35), (q, z + .5)], n, TRIM, a0)
    for i in range(n):
        a = a0 + TAU * i / n                        # corner shafts
        g.beam((c[0] + rb * math.cos(a), c[1] + rb * math.sin(a), z0), (c[0] + r * math.cos(a), c[1] + r * math.sin(a), top), .42, .42)
        a += TAU / n / 2
        for z in (top - 6.2, top - 13):             # slits on the flat sides
            ap = (rb + (r - rb) * (z + 1 - z0) / (top - z0)) * math.cos(TAU / n / 2)
            if z > z0 + 2:
                g.box((c[0] + (ap + .02) * math.cos(a), c[1] + (ap + .02) * math.sin(a), z), (.14, .3, 2.4), GLASS, rz=a)
                g.box((c[0] + (ap + .1) * math.cos(a), c[1] + (ap + .1) * math.sin(a), z - .3), (.3, .8, .25), TRIM, rz=a)
                g.box((c[0] + (ap + .1) * math.cos(a), c[1] + (ap + .1) * math.sin(a), z + 2.45), (.3, .8, .25), TRIM, rz=a, top=.4)
    corbels(g, c, r - .2, 4.8, top - 1.6, top - .2, .35, 1.0)
    if d["roof"] == "cone":
        g.lathe(c, [(4.85, top - .2), (4.85, top + .2)], n, TRIM, a0)
        cone_roof(g, c, d["roof_r"], top + .1, d["roof_h"], 24)
    else:
        merlons(g, c, 4.95, top + .1, 1.7, 1.5, .55)
        g.lathe(c, [(0, top), (4.7, top)], n)
    obj(col, d["id"], g.mesh(d["id"]), pid=6)


KEEP_ROWS = [(1, 2.2), (3.4, 2.2), (8.5, 2.3), (10.9, 2.3), (13.3, 2.3), (19.6, 1.9), (21.7, 1.9), (28.6, 2.35), (31.1, 2.35), (33.6, 2.35),
             (36.1, 2.35), (42.4, 2.35), (44.9, 2.35), (47.3, 2.35), (53.2, 1.9), (55.2, 1.9), (57.2, 1.9), (61.6, 2.1)]


def keep(col, d):
    c = (d["x"], d["y"])
    rings = [p for p in d["rings"] if p[0] < 67.8] + [[67.8, 6.98]]     # compared at 52, 55 and 57.5 s of the intro
    rtower(col, "keep", c, rings, KEEP_ROWS, n=64, bw=1.9, ribs=0, warm_p=0)      # no light in this tower in the game
    g = M()
    at = dict(map(tuple, d["rings"])); S = at[53]; D = max(q for z, q in d["rings"] if 61 < z < 71.4); q0 = d["roof_r"]
    corbels(g, c, S, D + .1, 58.7, 60.4, .45, 1.1)
    for i in range(16):                             # blind panels on the drum
        a = TAU * i / 16
        g.box((c[0] + (D + .02) * math.cos(a), c[1] + (D + .02) * math.sin(a), 64.2), (.45, .5, 2.9), TRIM, rz=a)
        b = a + TAU / 32
        for k in range(7):                          # pointed head of each panel
            t0, t1 = -1 + 2 * k / 7, -1 + 2 * (k + 1) / 7
            P = lambda t: (c[0] + (D + .06) * math.cos(b + t * TAU / 34), c[1] + (D + .06) * math.sin(b + t * TAU / 34), 64.9 + 1.7 * (1 - abs(t) ** 1.7))
            g.beam(P(t0), P(t1), .3, .3)
    for z in (64.0, 67.1):
        g.lathe(c, [(D, z - .2), (D + .35, z - .1), (D + .35, z + .15), (D, z + .3)], 64, TRIM)
    corbels(g, c, D - .05, D + .5, 66.6, 67.8, .35, .95)
    merlons(g, c, D + .5, 67.9, 1.15, 1.7, .6)
    for i in range(6):                              # raised corner pieces
        a = TAU * (i + .3) / 6; p = (c[0] + (D + .2) * math.cos(a), c[1] + (D + .2) * math.sin(a))
        g.box((*p, 67.6), (.9, 1.9, 2.2), rz=a); g.box((*p, 69.8), (1.2, 2.2, .3), TRIM, rz=a, top=.8)
    g.lathe(c, [(0, 68.0), (D + .2, 68.0)], 48)
    # small arcade under the spire
    g.lathe(c, [(q0 - .55, 68.0), (q0 - .55, 71.6)], 32, STONE)
    for i in range(16):
        a = TAU * i / 16
        g.lathe((c[0] + (q0 - .15) * math.cos(a), c[1] + (q0 - .15) * math.sin(a)), [(.22, 68.0), (.15, 68.3), (.15, 71.3), (.25, 71.55)], 8, TRIM)
        g.box((c[0] + (q0 + .05) * math.cos(a), c[1] + (q0 + .05) * math.sin(a), 71.6), (.9, .5, 1.5), TRIM, rz=a, top=.1)
    g.lathe(c, [(q0 - .6, 71.5), (q0 + .15, 71.5), (q0 + .15, 71.85), (q0 - .5, 71.85)], 32, TRIM)
    cone_roof(g, c, d["roof_r"], 71.8, 100 - 71.8, 32, th=.3)
    for i in range(4):
        dormer(g, c, q0 * .62, 76.6, TAU * i / 4 + .4, 1.0)
    obj(col, "keep_top", g.mesh("keep_top"), pid=3)


def chamber(col, d, pole):
    c = (d["x"], d["y"]); rz = math.radians(d["angle_deg"]); L, W_ = d["width"], d["depth"]
    z0, zb, z1 = (p[0] for p in d["levels"])
    block(col, "chamber", c, rz, L, W_, zb, z1, [(zb + .45, 2.2), (zb + 2.95, 2.2)], d["roof_h"], d["ridge_length"] / 2, .78, wb=1.6, pid=7, butt=0, dormers=3, lv=(.5,), ds=.6)
    g = M()
    ca, sa = math.cos(rz), math.sin(rz)
    lv = [(1.0, zb), (1.06, zb - .1), (1.06, zb - .5), (.86, zb - .8), (.86, zb - 1.1), (.62, zb - 2.6), (.66, zb - 2.7), (.66, zb - 3.0), (.5, zb - 3.2), (.34, zb - 4.1), (.37, zb - 4.2), (.37, zb - 4.45), (.27, zb - 4.6), (.02, z0)]
    ring = [[(c[0] + x * k * ca - y * k * sa, c[1] + x * k * sa + y * k * ca, z) for x, y in ((-L / 2, -W_ / 2), (L / 2, -W_ / 2), (L / 2, W_ / 2), (-L / 2, W_ / 2))] for k, z in lv]
    for hi, lo in zip(ring, ring[1:]):
        for i in range(4):
            g.quad(lo[i], lo[(i + 1) % 4], hi[(i + 1) % 4], hi[i], STONE)
    for i in range(4):                              # ribs on the hanging pyramid
        g.beam(ring[4][i], ring[-1][i], .35, .35)
    # stone mast with an eight-sided turret on top, at the corner of the chamber
    p = (pole["x"], pole["y"]); r, q, z0, z1, tip = pole["r"], pole["turret_r"], pole["turret_z0"], pole["turret_z1"], pole["tip_z"]
    prof = [(r * 1.8, pole["z0"]), (r * 1.8, pole["z0"] + 2), (r, pole["z0"] + 3)]
    z = pole["z0"] + 6
    while z < z0 - 4:                               # drums and rings
        prof += [(r, z), (r * 1.3, z + .08), (r * 1.3, z + .4), (r, z + .5)]
        z += 3.2
    g.lathe(p, prof + [(r, z0 - 2.6), (r * 1.5, z0 - 2.4), (r * 1.4, z0 - 1.9), (q * .62, z0 - 1.5), (q * .66, z0 - 1.2), (q * .9, z0 - .6), (q + .22, z0 - .3), (q + .22, z0), (q, z0 + .1)], 16, TRIM)
    n, a0, h = 8, rz + math.pi / 8, (z1 - z0) / 4
    g.lathe(p, [(q - .6, z0), (q - .6, z1)], n, STONE, a0)
    V = [(p[0] + q * math.cos(a0 + TAU * i / n), p[1] + q * math.sin(a0 + TAU * i / n)) for i in range(n + 1)]
    for k in range(4):
        g.lathe(p, [(q - .5, z0 + h * k), (q + .08, z0 + h * k), (q + .08, z0 + h * k + .2), (q - .5, z0 + h * k + .2)], n, TRIM, a0)
        for i in range(n):
            facade(col, V[i], V[i + 1], z0 + h * k + .2, h - .2, wb=2.4)
    for i in range(n):
        g.box((*V[i], z0), (.3, .3, z1 - z0), TRIM, rz=a0 + TAU * i / n)
    g.lathe(p, [(q - .5, z1 - .1), (q + .3, z1), (q + .3, z1 + .2), (q - .5, z1 + .2)], n, TRIM, a0)
    cone_roof(g, p, q + .45, z1 + .1, tip - z1, 16)
    obj(col, "chamber_foot", g.mesh("chamber_foot"), pid=7)


def build(col, data=None):
    if data is None:
        with open(os.path.join(HERE, "castle.json"), encoding="utf-8") as f:
            data = json.load(f)
    R.seed(7); BAYS.clear(); make_mats()
    P = {p["id"]: {**p, **FIX.get(p["id"], {})} for p in data["parts"] + EXTRA}
    wall = data["wall"]; W = [np.array(p, float) for p in wall["points"]]
    gaps = []
    for d in P.values():                            # a gap lies on the wall edge nearest to it
        if d["kind"] == "gap":
            a, b = np.array(d["start"][:2]), np.array(d["end"][:2])
            off = lambda i: abs(np.linalg.norm(W[i] - a) + np.linalg.norm(W[(i + 1) % len(W)] - a) - np.linalg.norm(W[i] - W[(i + 1) % len(W)]))
            i = min(range(len(W)), key=off)
            gaps.append((i, float(np.linalg.norm(a - W[i])), float(np.linalg.norm(b - W[i]))))
    curtain(col, wall, gaps)
    keep(col, P["keep"])
    chamber(col, P["chamber"], P["pole"])
    b = P["high_walk"]; walk(col, "high_walk", b["start"], b["end"], b["width"], bulge=.4, depth=1.7)      # z = deck, the parapet is 1.3 higher
    b = P["twin_walk"]; walk(col, "twin_walk", (*b["start"][:2], b["start"][2] - 1.6), (*b["end"][:2], b["end"][2] - 1.6), b["width"], bulge=0, arch=1.6)
    for d in P.values():
        k = d["kind"]; ang = math.radians(d.get("angle_deg", 0)); c = (d["x"], d["y"])
        if k == "wall_tower" and "pier" not in d["id"]:
            wall_tower(col, d)
        elif k in ("round_tower", "turret") and d["id"] != "keep":
            turret(col, d)
        elif k == "corbel":
            corbel_mass(col, d)
        elif k == "arcade":
            arcade(col, d)
        elif k == "wall":
            low_wall(col, d)
        elif k == "square_tower":
            z = d["top_z"]
            block(col, d["id"], c, ang, d["width"], d["depth"], d["z0"], z, [(z - 21, 4.6), (z - 13.4, 4.6), (z - 7, 5.2)], d["roof_h"], 0, d["overhang"], wb=3.0, dormers=1)
        elif k in ("hip_roof_hall", "block"):
            z, L = d["top_z"], d["width"]
            rows = [(z - 7.5, 5.6)] + ([(z - 15, 5.6)] if z - 15 > d["z0"] + 1 else [])
            ridge = d.get("ridge_length", L * .96 if d["roof"] == "gable" else 0) / 2
            block(col, d["id"], c, ang, L, d["depth"], d["z0"], z, rows, d["roof_h"], ridge, .9, wb=3.2, crenels=d["roof"] == "flat", dormers=int(ridge / 1.5))
        elif d["id"] == "court_post":
            block(col, d["id"], c, ang, d["width"], d["depth"], d["z0"], d["top_z"], crenels=True)
    g = M()
    g.add([(x, y, -8) for x, y in W], [tuple(range(len(W)))], STONE)
    obj(col, "yard", g.mesh("yard"), pid=6)
    import overgrow                                 # ivy and dead vines; imports castle, so it is loaded here
    overgrow.build(col, data)


# corrections on top of castle.json: solved together with the cameras of five shots (solve/ba.py, solve/small.py), error about 1 pixel of 320
FIX = {
    "keep": {"roof_r": 4.16},
    "chamber": {"x": -13.58, "y": -19.89, "angle_deg": 54.6, "width": 7.3, "depth": 6.44, "levels": [[65.8, 0, 0], [71.7, 7.3, 6.44], [77.45, 7.3, 6.44]], "roof_h": 8.7, "ridge_length": 4.48},
    "pole": {"x": -9.13, "y": -17.84, "r": .72, "turret_r": 2.5, "turret_z0": 70.95, "turret_z1": 77.3, "tip_z": 83.4},
    "high_walk": {"start": [-8.2, -16.0, 74.0], "end": [-3.2, -6.25, 65.4]},
    "twin_walk": {"start": [0, 0, 55.6], "end": [-.2, 36.0, 56.9]},
    "twinA": {"x": -.22, "y": 37.57, "r": 4.4, "z1": 65.1, "roof_r": 4.6, "roof_h": 22.7, "rings": [[36, 0], [40, 4.4], [65.1, 4.4]]},
    "twinB": {"x": 7.92, "y": 39.18, "r": 7.0, "z1": 45.9, "roof_r": 7.97, "roof_h": 36.3, "rings": [[-9, 7.0], [45.9, 7.0]],
              "roof_profile": [[45.9 + 36.3 * t, 7.97 * r] for t, r in ((0, 1), (.04, .9), (.085, .77), (.13, .67), (.22, .57), (.31, .49), (.55, .31), (.78, .155), (1, 0))]},
    "twin_bartizan": {"x": 13.74, "y": 44.74, "r": 2.09, "z1": 34.5, "roof_r": 2.3, "roof_h": 8.1, "rings": [[26.7, 0], [28.4, 2.09], [34.5, 2.09]]},
    "spur_tower": {"x": 118.0, "y": 46.0},
    "spur_wall": {"start": [64.3, -1.6, -6], "end": [118.0, 46.0, -6]},
}
EXTRA = [{"id": "needle", "kind": "round_tower", "x": 57, "y": 60, "z0": -9, "z1": 20, "r": 1.9, "rings": [[-9, 1.9], [20, 1.9]], "roof": "cone", "roof_r": 2.2, "roof_h": 26, "crenels": False}]


def tri_count(col):
    cache = {}
    def t(me):
        if me.name not in cache:
            cache[me.name] = sum(len(p.vertices) - 2 for p in me.polygons)
        return cache[me.name]
    return sum(t(o.data) for o in col.objects if o.type == "MESH")


if __name__ == "__main__":
    import time
    t0 = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    build(bpy.context.scene.collection)
    n = tri_count(bpy.context.scene.collection)
    assert 0 < n < 8_000_000, n
    print(f"OK tris={n} build={time.time() - t0:.1f}s")
