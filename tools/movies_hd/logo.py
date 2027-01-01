"""Remake of the Konami logo movie of the PlayStation and the PSP, 0.0-5.9 s; the flat logo after the white flash is made by logo_card.py. Only for this computer, never for the public page.
The letters push up the crust of a dry plain, it breaks (rigid bodies, 48 steps a second, kept in cache/logo_sim.npz), the letters hang in the air, fall, and the sign flies out of a star.
1 unit = 1 m. The front of the letters stands at y = 0, their feet at z = 0. build(col, shot), update(t), camera(t). Sizes: konami/shapes.json, camera from 3.7 s: konami/camera.json (solved from the movie)"""
import json, math, os, sys
import numpy as np
import bpy, bmesh
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import air, land, scan
from logo_shape import outlines
from scan import surface
from env import Nodes, material, mesh_obj, smooth, fbm, vnoise

HERE = os.path.dirname(os.path.abspath(__file__)); SIM, SKY = os.path.join(HERE, "cache", "logo_sim.npz"), os.path.join(HERE, "cache", "logo_sky.hdr")      # SKY: assets/sky/kloofendal_overcast_puresky.hdr made smaller to 6144 x 3072, the full one takes 6 GB
TONE, LOOK = "AgX", "AgX - Punchy"
RATE, LAST = 48, 6.0                                           # steps of the rigid bodies a second, end
X0, X1, Y0, Y1, THICK = -72.0, 72.0, -13.0, 27.0, 6.5          # the slab of crust that breaks
S = 20 / 196; DEEP = 13.0                                      # one unit of shapes.json in metres; the letters are 20 m high
FOCAL = 313.7                                                  # in pixels of the 320 x 240 frame
_s = {}


# ---------------------------------------------------------------- time
def curve(t, keys):
    """smooth line through [(t, value ...)], without overshoot at rest"""
    k = np.array(keys, float); x, y = k[:, 0], k[:, 1:]; t = min(max(t, x[0]), x[-1]); i = int(min(np.searchsorted(x, t, "right") - 1, len(x) - 2)); h = np.diff(x)[:, None]; d = np.diff(y, axis=0) / h
    m = np.zeros_like(y); w = np.maximum(h[:-1], h[1:]) / (h[:-1] + h[1:]); m[1:-1] = np.where(d[:-1] * d[1:] > 0, d[:-1] * d[1:] / (w * np.maximum(abs(d[:-1]), abs(d[1:])) * np.sign(d[1:]) + (1 - w) * np.minimum(abs(d[:-1]), abs(d[1:])) * np.sign(d[1:]) + 1e-12), 0)
    m[0], m[-1] = d[0], d[-1]; u = (t - x[i]) / h[i, 0]; a, b = y[i], y[i + 1]
    return a + (b - a) * (3 * u * u - 2 * u ** 3) + h[i, 0] * (m[i] * (u ** 3 - 2 * u * u + u) + m[i + 1] * (u ** 3 - u * u))


FEET = [(0, -35.5), (.30, -35.0), (.50, -29.0), (.80, -20.0), (1.1, -14.0), (1.5, -9.5), (2.0, -4.0), (2.5, 4.0), (2.95, 11.5), (3.12, 12.0), (3.30, 7.5), (3.44, 0), (3.50, .5), (3.56, 0), (9, 0)]
LATE = dict(K=0.0, O=.03, N=.07, A=.03, M=.09, I=.12)          # not all at once
LEAN = dict(K=(7, 4), O=(-6, -5), N=(5, 6), A=(-7, -3), M=(6, -5), I=(-6, 7))      # degrees round x and round y while they hang in the air


def letter(name, t):
    """height of the feet, turn round x, turn round y (radians)"""
    z = float(curve(t - LATE[name], FEET)[0]); a = float(smooth(1.5, 2.8, t) * (1 - smooth(3.12, 3.42, t - LATE[name]))); return z, *(math.radians(q) * a for q in LEAN[name])


def floor(t):
    """the bottom of the trench: full of light, it comes up and closes the ground before the letters land"""
    return float(curve(t, [(0, -THICK - .1), (1.5, -THICK - .1), (2.95, 0), (9, 0)])[0])


# ---------------------------------------------------------------- camera
EARLY = [(0.0, -69, -33, 2.0, 38, 10, 0), (.7, -68.5, -33, 2.1, 38, 10.8, 0), (1.5, -66, -33, 2.2, 37, 12, 0), (2.1, -60, -32.5, 2.3, 34, 13.5, 0), (2.6, -49, -32, 2.6, 28, 12, .5), (3.0, -36, -32, 2.8, 21, 11, 1), (3.33, -25, -32.5, 3.0, 14.5, 8.5, 1.4)]


def camera(t):
    if "cam" not in _s:
        d = json.load(open(os.path.join(HERE, "konami", "camera.json")))["keys"]; q = [list(k[:4]) + [math.degrees(a) for a in k[4:]] for k in d]; _s["cam"] = EARLY + q
    k = _s["cam"]; w = np.linspace(-.12, .12, 9); g = np.exp(-(w / .07) ** 2); x, y, z, yaw, pitch, roll = sum(g[i] * curve(t + w[i], k) for i in range(9)) / g.sum()
    hit = sum(a * math.exp(-max(t - b, 0) / c) * (t > b) for a, b, c in ((.9, 3.47, .22), (.35, .55, .5), (.45, 1.0, .5)))      # the ground shakes
    yaw += .55 * hit * math.sin(t * 61); pitch += .7 * hit * math.sin(t * 73 + 1); roll += .4 * hit * math.sin(t * 53 + 2); yaw, pitch, roll = (math.radians(a) for a in (yaw, pitch, roll))
    l = np.array([math.sin(yaw) * math.cos(pitch), math.cos(yaw) * math.cos(pitch), math.sin(pitch)]); r = np.array([math.cos(yaw), -math.sin(yaw), 0]); u = np.cross(r, l)
    return np.array([x, y, z]), l, u * math.cos(roll) - r * math.sin(roll), math.degrees(2 * math.atan(160 / FOCAL))


# ---------------------------------------------------------------- shapes
def solid(name, rings, deep, bevel, mat):
    """flat outlines (metres, y up) -> a body with a round edge that stands upright: front at y = 0, back at y = deep"""
    c = bpy.data.curves.new(name, "CURVE"); c.dimensions = "2D"; c.fill_mode = "BOTH"; c.extrude = deep / 2 - bevel; c.bevel_depth = bevel; c.bevel_resolution = 3 if bevel < .6 else 9; c.offset = -bevel
    for r in rings:
        s = c.splines.new("POLY"); s.points.add(len(r) - 1); s.points.foreach_set("co", np.column_stack([r, np.zeros(len(r)), np.ones(len(r))]).astype(np.float32).ravel()); s.use_cyclic_u = True
    o = bpy.data.objects.new(name, c); bpy.context.scene.collection.objects.link(o); me = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get())); bpy.data.objects.remove(o); me.name = name
    v = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", v); v = v.reshape(-1, 3); me.vertices.foreach_set("co", np.column_stack([v[:, 0], deep / 2 - v[:, 2], v[:, 1]]).astype(np.float32).ravel()); me.materials.clear(); me.materials.append(mat)
    me.set_sharp_from_angle(angle=math.radians(35)); me.update(); return me


def letters(col, mat):
    out = {}
    for k, rings in outlines()[0].items():
        P = [np.column_stack([(r[:, 0] - 642.5) * S, (1372 - r[:, 1]) * S]) for r in rings]; mid = float((P[0][:, 0].min() + P[0][:, 0].max()) / 2); me = solid("letter_" + k, [p - (mid, 10) for p in P], DEEP, .16, mat)
        me.transform(((1, 0, 0, 0), (0, 1, 0, -DEEP / 2), (0, 0, 1, 0), (0, 0, 0, 1))); o = bpy.data.objects.new("letter_" + k, me); col.objects.link(o); o["mid"] = mid; out[k] = o      # origin in the middle: it leans round that point
    return out


def put(objects, t):
    for k, o in objects.items():
        z, a, b = letter(k, t); o.location = (o["mid"], DEEP / 2, z + 10); o.rotation_euler = (a, b, 0)


# ---------------------------------------------------------------- the crust: cells of a shaken grid, cut out of a box
def crust(seed=5):
    """[(centre, points, triangles)] of the pieces"""
    rng = np.random.default_rng(seed); P = []
    while len(P) < 430:                                         # big pieces over the letters, small ones at the rim
        p = np.array([rng.uniform(X0, X1), rng.uniform(Y0, Y1), rng.uniform(-THICK, 0)]); near = 4.3 if -4 < p[1] < DEEP + 4 else 3.0; near *= rng.choice([.62, 1.0, 1.25])
        if all(((p - q) * (1, 1, .8) @ ((p - q) * (1, 1, .8))) > near ** 2 for q in P[-400:]) or rng.random() < .004: P.append(p)
    P = np.array(P); out = []
    for i, p in enumerate(P):
        bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1.0)
        for v in bm.verts: v.co = (X0 + (v.co.x + .5) * (X1 - X0), Y0 + (v.co.y + .5) * (Y1 - Y0), (v.co.z - .5) * THICK)
        d = np.linalg.norm(P - p, axis=1)
        for j in np.argsort(d)[1:40]:
            r = max((np.array(v.co) - p) @ (np.array(v.co) - p) for v in bm.verts) ** .5
            if d[j] > 2 * r: break
            g = bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-4, plane_co=(P[j] + p) / 2, plane_no=P[j] - p, clear_outer=True); e = [x for x in g["geom_cut"] if isinstance(x, bmesh.types.BMEdge)]
            if e: bmesh.ops.contextual_create(bm, geom=e)
        bmesh.ops.triangulate(bm, faces=bm.faces[:]); bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:]); bm.verts.index_update(); V = np.array([v.co for v in bm.verts], np.float32); F = np.array([[v.index for v in f.verts] for f in bm.faces], np.int32); bm.free(); out.append((V.mean(0), V, F))
    return out


def simulate():
    """the pieces as rigid bodies: place and turn at 48 steps a second"""
    sc = bpy.context.scene; box = bpy.data.collections.new("sim"); sc.collection.children.link(box); R = crust(); bpy.ops.rigidbody.world_add(); w = sc.rigidbody_world; w.collection = bpy.data.collections.new("bodies"); w.substeps_per_frame = 12; w.solver_iterations = 24
    fps = sc.render.fps; sc.render.fps = RATE; n = int(LAST * RATE) + 1; w.point_cache.frame_start, w.point_cache.frame_end = 0, n; sc.frame_start, sc.frame_end = 0, n; w.use_split_impulse = True; sc.use_gravity = True; sc.gravity = (0, 0, -19)      # heavier than on earth: the movie is short

    def body(o, kind, shape, mass=1.0, moving=False):
        w.collection.objects.link(o); b = o.rigid_body; b.type = kind; b.collision_shape = shape; b.friction = .75; b.restitution = .05; b.use_margin = True; b.collision_margin = .02; b.kinematic = moving
        if kind == "ACTIVE": b.mass = mass; b.linear_damping = .08; b.angular_damping = .15
        return b

    def block(name, lo, hi):
        lo, hi = np.array(lo, float), np.array(hi, float); mid = (lo + hi) / 2; lo, hi = lo - mid, hi - mid; me = bpy.data.meshes.new(name); me.from_pydata([[(lo, hi)[(i >> k) & 1][k] for k in range(3)] for i in range(8)], [], [(0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)])
        o = bpy.data.objects.new(name, me); o.location = mid; box.objects.link(o); return o      # a box shape lies round the origin
    objects = []
    for i, (c, V, F) in enumerate(R):
        me = bpy.data.meshes.new(f"p{i}"); me.from_pydata(((V - c) * .975).tolist(), [], F.tolist()); o = bpy.data.objects.new(f"p{i}", me); o.location = c; box.objects.link(o); objects.append(o)
    bpy.context.view_layer.update()
    for o in objects: body(o, "ACTIVE", "CONVEX_HULL", 10.0)      # one mass for all, so that the push below moves all of them alike
    G = 400
    for lo, hi in (((-G, -G, -40), (G, Y0, 0)), ((-G, Y1, -40), (G, G, 0)), ((-G, Y0, -40), (X0, Y1, 0)), ((X1, Y0, -40), (G, Y1, 0))): body(block("ground", lo, hi), "PASSIVE", "BOX")
    lift = block("floor", (X0, Y0, -3), (X1, Y1, 0)); L = letters(box, None); body(lift, "PASSIVE", "BOX", moving=True); [body(o, "PASSIVE", "CONVEX_HULL", moving=True) for o in L.values()]
    roofs = {}                                                  # a steep roof on every letter, only for the bodies: the crust slides down on both sides and nothing stays on top
    for k, o in L.items():
        x = np.array([v.co.x for v in o.data.vertices]); a, b, d = x.min() - .6, x.max() + .6, DEEP / 2; me = bpy.data.meshes.new("roof"); me.from_pydata([(a, -d, 9.9), (b, -d, 9.9), (b, d, 9.9), (a, d, 9.9), (a, -1, 18), (b, -1, 18)], [], [(3, 2, 1, 0), (0, 1, 5, 4), (2, 3, 4, 5), (0, 4, 3), (1, 2, 5)])
        q = roofs[k] = bpy.data.objects.new("roof", me); q["mid"] = o["mid"]; box.objects.link(q); body(q, "PASSIVE", "CONVEX_HULL", moving=True).friction = .02
    bpy.ops.object.effector_add(type="FORCE", location=(0, DEEP / 2, 0), rotation=(math.radians(90), 0, 0)); wind = bpy.context.object; wind.field.shape = "PLANE"; wind.field.noise = 25; keep = [(0, 0), (.8, 0), (1.3, 90), (2.0, 200), (2.5, 420), (3.3, 420), (3.5, 0), (9, 0)]      # away from the ridge on both sides, else a heap stays on the letters
    for f in range(n + 1):
        wind.field.strength = float(curve(f / RATE, keep)[0]); wind.field.keyframe_insert("strength", frame=f)
        sc.gravity = (0, 0, -float(np.interp(f / RATE, (0, 2.2, 2.7), (19, 19, 62)))); sc.keyframe_insert("gravity", frame=f)      # the stones must lie when the letters land
        lift.location.z = floor(f / RATE) - 1.5; lift.keyframe_insert("location", frame=f); put(L, f / RATE); put(roofs, f / RATE)
        for o in [*L.values(), *roofs.values()]: o.keyframe_insert("location", frame=f); o.keyframe_insert("rotation_euler", frame=f)
    out = np.zeros((n, len(R), 7), np.float32)
    for f in range(n):
        sc.frame_set(f); g = bpy.context.evaluated_depsgraph_get()
        for i, o in enumerate(objects): M = o.evaluated_get(g).matrix_world; out[f, i, :3] = M.translation; out[f, i, 3:] = M.to_quaternion()
    size = np.array([[len(V), len(F)] for _, V, F in R]); np.savez(SIM, path=out, size=size, V=np.concatenate([V for _, V, _ in R]), F=np.concatenate([F for *_, F in R]), C=np.array([c for c, *_ in R]))
    bpy.ops.rigidbody.world_remove(); bpy.data.objects.remove(wind); [bpy.data.objects.remove(o) for o in list(box.objects)]; bpy.data.collections.remove(box); sc.render.fps = fps; sc.frame_set(0); print("NOTE simulated", len(R), "pieces")


# ---------------------------------------------------------------- the plain and the stones
def height(x, y):
    """the dry plain: flat at the letters, low humps in front of the first camera, rings in the sand far out, as in the movie"""
    far = smooth(30, 160, np.hypot(x, (y - 6) * 1.3)); z = x * 0
    z = z + .22 * fbm(x / 9, y / 9, z + .5, 5, 3) + .09 * fbm(x / 1.3, y / 1.3, z + 2.5, 5, 6) + 1.5 * far * fbm(x / 60, y / 60, z + 1.5, 4, 5)
    for a, b, h, r in ((-47, -23.5, .95, 3.2), (-40, -22, .75, 4.0), (-28, -19, .7, 5.0), (-58, -26.5, .5, 2.4)): z = z + h * np.exp(-(((x - a) / 1.7) ** 2 + (y - b) ** 2) / r ** 2)
    for a, b, r, h in ((62, -118, 30, .75), (-96, -96, 44, .65), (150, -40, 46, .8), (-160, 40, 60, .8), (20, 190, 90, .9)):      # rings run out from a point, bent a little
        q = np.hypot(x - a, y - b) + 3.0 * vnoise(x / 17, y / 17, z * 0 + r, 9); z = z + h * smooth(r, r * .75, q) * (np.sin(q * 1.15) * .5 + .28 * np.sin(q * 2.3 + 1))
    return z.astype(np.float32)


def ball(level):
    """directions and triangles of an even ball"""
    if level not in _s: bm = bmesh.new(); bmesh.ops.create_icosphere(bm, subdivisions=level, radius=1.0); _s[level] = np.array([v.co for v in bm.verts], np.float32), np.array([[v.index for v in f.verts] for f in bm.faces], np.int32); bm.free()
    return _s[level]


def boulder(n, d, level, at, layer=1.0, seed=0):
    """a broken stone round 0: flat faces n * p = d with worn edges, then flakes in three sizes and a rough skin. Every point moves only in or out, so nothing folds like paper. at = place in the unbroken rock"""
    D, F = ball(level); r = (np.maximum(D @ n.T, 0) / d) ** 22; r = r.sum(1) ** (-1 / 22); P = D * r[:, None] + at; big = np.minimum(r, 2.5)
    h, g = land.planes(P, (1.7, 1.7, 1.0 * layer), 33 + seed, .8); h2, _ = land.planes(P, (.62, .62, .34 * layer), 35 + seed, .9); h3, _ = land.planes(P, (.23, .23, .13 * layer), 37 + seed, .8)
    r = r + big * (.15 * h - .05 * g + .055 * h2 + .020 * h3 + .05 * fbm(*(P.T / 1.1), 6, 41 + seed)); return D * r[:, None], F


def soil(name, broken):
    """dry earth; the inside of the crust is brown sandstone. The photographs stick to the piece (Object coordinates)"""
    m, n = material(name); at = n("Attribute", attribute_name="rest").outputs["Vector"] if broken else n("NewGeometry").outputs["Position"]
    A = surface(n, "forest_ground_05", 5.5, at, (.62, .45, .315), .55) if not broken else surface(n, "rock_face_03", 3.4, at, (.42, .285, .19), .6); B = surface(n, "rock_face", 5.5, at, (.38, .25, .165), .55)
    k = n.ramp(n.noise(at, .11, 5, .62), .42, .60); col = n.mix(k, A[0], B[0]); high = n("Mix", {0: k, 2: A[2], 3: B[2]}).outputs[0]; tone = n("MapRange", {0: n.noise(at, .05, 5, .6), 1: .3, 2: .7, 3: .55, 4: 1.25}).outputs[0]
    tone = n.math("MULTIPLY", tone, n("MapRange", {0: high, 1: .25, 2: .75, 3: .30, 4: 1.45}).outputs[0]); up = n("SeparateXYZ", {0: n("NewGeometry").outputs["Normal"]}).outputs[2]; sand = n.ramp(n.math("ADD", up, n.math("MULTIPLY", n.math("SUBTRACT", n.noise(at, .8, 5, .65), .5), 1.3)), .55, .95)
    col = n.mix(n.math("MULTIPLY", sand, .55 if broken else .3), col, (.20, .128, .074, 1))
    col = n("VectorMath", {0: col, "Scale": tone}, operation="SCALE").outputs[0]
    b = n("Bump", {"Height": high, "Strength": 1.0, "Distance": .22 if broken else .12}); b = n("Bump", {"Height": n.noise(at, 9.0, 6, .7), "Strength": .35, "Distance": .05, "Normal": b.outputs[0]})
    p = n("BsdfPrincipled", {"Base Color": col, "Roughness": .88, "Specular IOR Level": .25, "Normal": b.outputs[0]}); out = p.outputs[0]
    if name == "trench":                                        # the bottom of the trench gives the gold light of the movie, then it is only earth
        e = n("Emission", {"Color": (1.0, .60, .16, 1), "Strength": value(n, "gold")}); out = n("AddShader", {0: out, 1: e.outputs[0]}).outputs[0]
    n("OutputMaterial", {"Surface": out}); return m


def value(n, k):
    v = n("Value"); _s.setdefault("v", {})[k] = v.outputs[0]; return v.outputs[0]


def stones(col, mat):
    """the pieces of the crust as broken boulders; they still fill their cell, so the crust is whole before it breaks"""
    d = np.load(SIM); size, C = d["size"], d["C"]; v0 = f0 = 0; out = []; rng = np.random.default_rng(2); eyes = np.array([camera(t)[0] for t in np.arange(0, 3.7, .1)]); at = d["path"][(np.arange(0, 3.7, .1) * RATE).astype(int), :, :3]; near = np.linalg.norm(at - eyes[:, None], axis=2).min(0)
    for i, (a, b) in enumerate(size):
        V, F = d["V"][v0:v0 + a] - C[i], d["F"][f0:f0 + b]; v0 += a; f0 += b; T = V[F]; n = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]); area = np.linalg.norm(n, axis=1); n = n[area > 1e-3] / area[area > 1e-3, None]; h = (n * T[area > 1e-3, 0]).sum(1); n, h = n * np.sign(h)[:, None], abs(h)
        _, k = np.unique(np.round(np.c_[n, h] * 50), axis=0, return_index=True); n, h = n[k], np.maximum(h[k], .15); e = rng.normal(size=(9, 3)); e /= np.linalg.norm(e, axis=1)[:, None]; e = e[e[:, 2] < .5]; far = (e @ V.T).max(1) * rng.uniform(.74, .95, len(e))      # more cuts take the corners off
        P, T = boulder(np.r_[n, e], np.r_[h, far] * 1.03, 4 + (near[i] < 45) + (near[i] < 24) + (near[i] < 9), C[i]); rest = P + C[i]; top = rest[:, 2] > -.4; P[top, 2] += height(rest[top, 0], rest[top, 1]); o = mesh_obj(col, f"stone{i}", P, T, mat, True)
        o.data.attributes.new("rest", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", rest.astype(np.float32).ravel()); o.data.set_sharp_from_angle(angle=math.radians(38)); o.rotation_mode = "QUATERNION"; out.append(o)
    print("NOTE stones", len(out), "triangles", sum(len(o.data.polygons) for o in out) // 1000, "thousand")
    _s["path"] = settle(d["path"], np.array([np.ptp(np.array(o.bound_box), 0) for o in out])); return out


SMALL = [(0, 1), (2.0, 1), (3.1, .68), (9, .68)]               # the stones crumble while they fall


def settle(path, size):
    """from 2 s the stones make room for the letters: out of their way to both sides, not too near to the camera, down below the letters. At 3.35 s they fall at once and sink into the dust"""
    p, r, t = path.copy(), np.linalg.norm(size, axis=1) * .30, np.arange(len(path))[:, None] / RATE; rng = np.random.default_rng(4); y = p[:, :, 1]; y = np.where(y < -8, -8 - 7 * np.tanh((-8 - y) / 7), y); side = np.where(y[int(2.2 * RATE)] > DEEP / 2, 1, -1)
    p[:, :, 1] = y + side * np.maximum(DEEP / 2 + 1 + r * .7 - abs(y - DEEP / 2), 0) * smooth(2.0, 2.9, t); cap = np.array([curve(q, [(0, 70), (1.9, 70), (2.5, 17), (2.95, 5.0), (3.35, 3.6), (9, 3.6)])[0] for q in t[:, 0]])[:, None] * rng.uniform(.45, 1.25, len(r)) * np.clip(3.2 / r, .7, 2.0) ** .5
    z = p[:, :, 2]; z = np.where(z > .6 * cap, .6 * cap + .4 * cap * np.tanh((z - .6 * cap) / (.4 * cap)), z); k = int(3.35 * RATE); q = t[k:] - t[k]; rest = rng.uniform(.10, .9, len(r)) - r * .7; z[k:] = np.minimum(z[k:], np.maximum(z[k] - 55 * q ** 2, rest + np.maximum(z[k] - rest, 0) * (1 - smooth(0, .9, q)))); p[:, :, 2] = z; return p


def ground(col):
    """the plain with a hole for the trench, and the bottom of the trench"""
    def axis(n, near, far): u = np.linspace(-1, 1, n); return near * u + (far - near) * np.sign(u) * abs(u) ** 5
    x, y = np.meshgrid(axis(1500, 190, 3000) - 10, axis(1300, 150, 3000) - 45); P = np.stack([x, y, height(x, y)], -1); nv, nu = x.shape; i = np.arange((nv - 1) * nu).reshape(nv - 1, nu)[:, :-1]; F = np.stack([i, i + 1, i + nu + 1, i + nu], -1).reshape(-1, 4)
    c = P.reshape(-1, 3)[F].mean(1); hole = (c[:, 0] > X0 + .3) & (c[:, 0] < X1 - .3) & (c[:, 1] > Y0 + .3) & (c[:, 1] < Y1 - .3); mesh_obj(col, "plain", P.reshape(-1, 3), F[~hole], soil("plain", False), True)
    x, y = np.meshgrid(np.linspace(X0, X1, 560), np.linspace(Y0, Y1, 170)); P = np.stack([x, y, height(x, y)], -1); nv, nu = x.shape; i = np.arange((nv - 1) * nu).reshape(nv - 1, nu)[:, :-1]; return mesh_obj(col, "trench", P.reshape(-1, 3), np.stack([i, i + 1, i + nu + 1, i + nu], -1).reshape(-1, 4), soil("trench", False), True)


def debris(col, kinds, n=900):
    """small stones thrown out of the ridge: they fly free, fall and lie still. Each: start, place, speed, turn, size"""
    r = np.random.default_rng(8); t0 = np.where(r.random(n) < .75, r.uniform(.55, 2.3, n), r.uniform(3.44, 3.56, n)); late = t0 > 3; p = np.stack([r.uniform(X0 + 6, X1 - 6, n), np.where(late, r.choice([-1.0, DEEP + 1], n), r.uniform(-7, DEEP + 7, n)), np.where(late, .3, np.interp(t0, [.5, 1.1, 1.7, 2.4], [0, 9, 14, 12]) * r.uniform(.3, 1.1, n))], 1)
    out = np.sign(p[:, 1] - DEEP / 2); v = np.stack([r.normal(0, 4, n), out * abs(r.normal(6, 5, n)) * np.where(late, 1.6, 1), np.where(late, r.uniform(3, 12, n), r.uniform(4, 17, n))], 1); size = .10 + .75 * r.random(n) ** 4; obs = []
    for i in range(n): o = bpy.data.objects.new("chip", kinds[int(r.integers(len(kinds)))][2]); col.objects.link(o); o.scale = (size[i],) * 3; obs.append(o)
    _s["chips"] = (obs, t0, p, v, r.normal(0, 5, (n, 3)), size)


def gravel(col, kinds, n=6500):
    """stones that lie on the plain, most of them near the trench and in front of the first camera. One mesh: thousands of objects cost 15 s a frame"""
    r = np.random.default_rng(12); a = n * 3 // 5; x = np.r_[r.uniform(-76, 20, a), r.normal(0, 60, n - a)]; y = np.r_[Y0 - 1 - 24 * r.random(a) ** 1.6, r.normal(0, 45, n - a)]; ok = ~((x > X0) & (x < X1) & (y > Y0) & (y < Y1)) & (np.hypot(x + 68, y + 33) > 1.6); x, y = x[ok], y[ok]; size = .05 + .62 * r.random(len(x)) ** 6; z = height(x, y)
    from mathutils import Euler
    VV, FF, RR, c = [], [], [], 0
    for i in range(len(x)):
        V, F, R = kinds[int(r.integers(len(kinds)))][0 if size[i] > .3 and np.hypot(x[i] + 50, y[i] + 33) < 40 else 1]; VV.append(V * size[i] @ np.array(Euler(r.uniform(0, 6.3, 3)).to_matrix()).T + (x[i], y[i], z[i] + size[i] * .12)); FF.append(F + c); RR.append(R); c += len(V)
    o = mesh_obj(col, "gravel", np.concatenate(VV), np.concatenate(FF), kinds[0][2].materials[0], True); o.data.attributes.new("rest", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", np.concatenate(RR).astype(np.float32).ravel()); o.data.set_sharp_from_angle(angle=math.radians(38))


def chip_shapes(mat):
    """twelve small broken stones about 1 m wide: [(fine points, triangles, place), (coarse ones), mesh]"""
    out = []
    for k in range(12):
        r = np.random.default_rng(k); e = r.normal(size=(15, 3)); e[:6] = e[:6] * .25 + np.r_[np.eye(3), -np.eye(3)]; e /= np.linalg.norm(e, axis=1)[:, None]; long = r.uniform(.65, 1.2, 3); d = np.sqrt(((e * long) ** 2).sum(1)) * .5 * r.uniform(.7, 1.0, 15); both = []
        for level in (5, 3): V, F = boulder(e, d, level, np.full(3, 11.0 * k), .8, k); both.append((V, F, V * .8 + 11 * k))
        o = mesh_obj(bpy.context.scene.collection, f"chip{k}", *both[0][:2], mat, True); me = o.data; bpy.data.objects.remove(o); me.attributes.new("rest", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", both[0][2].astype(np.float32).ravel()); me.set_sharp_from_angle(angle=math.radians(38)); out.append((*both, me))
    return out


# ---------------------------------------------------------------- metal, enamel
def metal():
    """steel of the letters: brushed, scratched, dusty at the feet"""
    m, n = material("steel"); pos = n("TexCoord").outputs["Object"]; z = n("SeparateXYZ", {0: pos}).outputs[2]; line = n.noise(pos, 1.0, 4, .7, stretch=(.35, 6.0, 22.0)); spot = n.noise(pos, .35, 6, .68); scratch = n.ramp(n.noise(pos, 1.0, 3, .6, stretch=(2.6, 1.0, .10)), .66, .72)
    dirt = n.math("MULTIPLY", n.ramp(n.math("ADD", n.math("MULTIPLY", n.math("ADD", z, 10.0), .085), n.math("MULTIPLY", n.math("SUBTRACT", spot, .5), 1.5)), .75, .10), .75); dirt = n.math("MAXIMUM", dirt, n.math("MULTIPLY", n.ramp(spot, .60, .74), .45))
    rough = n.math("ADD", n("MapRange", {0: line, 1: .3, 2: .7, 3: .13, 4: .27}).outputs[0], n.math("MULTIPLY", scratch, .18)); b = n("Bump", {"Height": line, "Strength": .06, "Distance": .02}); b = n("Bump", {"Height": n.noise(pos, .12, 2, .5), "Strength": .10, "Distance": .6, "Normal": b.outputs[0]})
    s = n("BsdfPrincipled", {"Base Color": (.63, .64, .67, 1), "Metallic": 1.0, "Roughness": rough, "Normal": b.outputs[0]}); e = n("BsdfPrincipled", {"Base Color": (.20, .135, .085, 1), "Roughness": .9}); n("OutputMaterial", {"Surface": n("MixShader", {0: dirt, 1: s.outputs[0], 2: e.outputs[0]}).outputs[0]}); return m


def enamel(name, color):
    m, n = material(name); b = n("Bump", {"Height": n.noise(n("TexCoord").outputs["Object"], .05, 2, .5), "Strength": .05, "Distance": 4.0})
    p = n("BsdfPrincipled", {"Base Color": (*color, 1), "Roughness": .32, "Coat Weight": 1.0, "Coat Roughness": .04, "Normal": b.outputs[0], "Emission Color": (*color, 1), "Emission Strength": value(n, name)}); n("OutputMaterial", {"Surface": p.outputs[0]}); return m


# ---------------------------------------------------------------- sky, light, dust
STAR = np.array([.012, 1.0, .055]) / np.linalg.norm([.012, 1.0, .055])      # the rays come from here, behind the letters


def sky():
    """evening storm clouds from a photograph; blue, violet and orange rays run out from the star behind the letters"""
    w = bpy.data.worlds.new("logo"); bpy.context.scene.world = w; w.use_nodes = True; n = Nodes(w.node_tree); M = n.math; d = n("VectorMath", {0: n("TexCoord").outputs["Generated"]}, operation="NORMALIZE").outputs[0]
    dot = lambda v: n("VectorMath", {0: d, 1: tuple(float(q) for q in v)}, operation="DOT_PRODUCT").outputs["Value"]; R = np.cross(STAR, (0, 0, 1)); R /= np.linalg.norm(R); U = np.cross(R, STAR); x, y, c = dot(R), dot(U), dot(STAR)
    r = M("SQRT", M("ADD", M("MULTIPLY", x, x), M("MULTIPLY", y, y))); far = M("ARCCOSINE", M("MULTIPLY", c, .9999)); q = M("DIVIDE", 1.0, M("MAXIMUM", r, .002)); X, Y = M("MULTIPLY", x, q), M("MULTIPLY", y, q); run = value(n, "run")
    def rays(k, seed, lo, hi, detail=2.0): return n.ramp(n("TexNoise", {"Vector": n("CombineXYZ", {0: M("MULTIPLY", X, k), 1: M("MULTIPLY", Y, k), 2: M("ADD", M("MULTIPLY", run, .22), M("ADD", M("MULTIPLY", far, .55), seed))}).outputs[0], "Scale": 1.0, "Detail": detail, "Roughness": .55}).outputs["Fac"], lo, hi)
    wide, mid, thin = rays(1.6, 3.0, .40, .66), rays(3.6, 9.0, .46, .72), rays(10.0, 20.0, .56, .80, 1.0); hue = rays(1.1, 31.0, .36, .62); warm = rays(2.3, 47.0, .55, .70)
    base = n.mix(hue, (.012, .030, .30, 1), (.075, .022, .30, 1)); beam = n.mix(warm, n.mix(hue, (.12, .30, 1.0, 1), (.42, .16, .95, 1)), (1.0, .26, .16, 1)); S = lambda a, k: n("VectorMath", {0: a, "Scale": k}, operation="SCALE").outputs[0]; add = lambda a, b: n("VectorMath", {0: a, 1: b}).outputs[0]
    fall = M("ADD", .30, M("MULTIPLY", .95, n.ramp(far, 1.25, .05))); lit = M("MULTIPLY", M("ADD", M("ADD", M("MULTIPLY", wide, .22), M("MULTIPLY", mid, .55)), M("MULTIPLY", thin, .9)), fall)
    e = n("TexEnvironment", {"Vector": n("Mapping", {"Vector": d, "Rotation": (0, 0, math.radians(150))}, vector_type="POINT").outputs[0]}); e.image = scan.image(SKY, True); e.image.colorspace_settings.name = "Linear Rec.709"
    cloud = n("RGBToBW", {0: e.outputs[0]}).outputs[0]; cloud = n("MapRange", {0: cloud, 1: .10, 2: 1.1, 3: .35, 4: 1.75}).outputs[0]
    c1 = add(S(base, M("MULTIPLY", .55, cloud)), S(beam, M("MULTIPLY", lit, M("POWER", cloud, .7)))); c1 = add(c1, S((1.0, .55, .42), M("MULTIPLY", value(n, "star"), M("ADD", M("MULTIPLY", 9.0, M("POWER", n.ramp(far, .16, 0), 3.0)), M("MULTIPLY", 1.1, n.ramp(far, .55, 0))))))
    up = n("SeparateXYZ", {0: d}).outputs[2]; low = n.ramp(up, .10, -.01); c1 = n.mix(M("MULTIPLY", low, value(n, "murk")), c1, (.20, .105, .045, 1)); c1 = n.mix(n.ramp(dot((0, 1, 0)), .10, -.30), c1, (.040, .026, .017, 1)); n("OutputWorld", {"Surface": n("Background", {"Color": c1, "Strength": M("MULTIPLY", value(n, "sky"), n("MapRange", {0: n("LightPath").outputs["Is Camera Ray"], 3: .45, 4: 1.0}).outputs[0])}).outputs[0]})


def curtains(col):
    """light from the cracks, like curtains that stand over the trench (the orange stripes of the first second)"""
    for i, y in enumerate((1.0, 9.0)):
        m, n = material(f"curtain{i}"); p = n("SeparateXYZ", {0: n("NewGeometry").outputs["Position"]}); q = n("CombineXYZ", {0: n.math("ADD", p.outputs[0], n.math("MULTIPLY", p.outputs[2], .05 * (1 - 2 * i))), 1: value(n, f"drift{i}"), 2: 7.0 * i}).outputs[0]
        a = n.math("ADD", n.math("MULTIPLY", n.ramp(n.noise(q, .055, 2, .5), .44, .74), .8), n.math("MULTIPLY", n.ramp(n.noise(q, .22, 2, .5), .52, .76), .5)); fade = n.math("MULTIPLY", n.math("POWER", n.ramp(p.outputs[2], 95.0, 0.0), 1.3), n.ramp(n.math("ABSOLUTE", p.outputs[0]), 74.0, 50.0))
        e = n("Emission", {"Color": (1.0, .42, .13, 1), "Strength": n.math("MULTIPLY", n.math("MULTIPLY", a, fade), value(n, f"curtain{i}"))}); n("OutputMaterial", {"Surface": n("AddShader", {0: e.outputs[0], 1: n("BsdfTransparent").outputs[0]}).outputs[0]})
        o = mesh_obj(col, f"curtain{i}", [(-76, y, -5), (76, y, -5), (76, y, 100), (-76, y, 100)], [(0, 1, 2, 3)], m); o.visible_shadow = o.visible_diffuse = False


def cloud_of_dust(col):
    """dust of the breaking crust: a bank along the ridge, and the wave that runs out when the letters land. Real volume, it takes the light of the star"""
    m, n = material("dust"); M = n.math; pos = n("NewGeometry").outputs["Position"]; p = n("SeparateXYZ", {0: pos}); x, y, z = p.outputs; run = value(n, "dust_t")
    v = n("VectorMath", {0: pos, 1: n("CombineXYZ", {0: M("MULTIPLY", run, -1.5), 1: 0.0, 2: M("MULTIPLY", run, value(n, "dust_up"))}).outputs[0]}).outputs[0]
    warp = n("VectorMath", {0: n("VectorMath", {0: n("TexNoise", {"Vector": v, "Scale": .085, "Detail": 2.0}).outputs["Color"], 1: (.5, .5, .5)}, operation="SUBTRACT").outputs[0], "Scale": 9.0}, operation="SCALE").outputs[0]
    puff = n("TexNoise", {"Vector": n("VectorMath", {0: v, 1: warp}).outputs[0], "W": M("MULTIPLY", run, .5), "Scale": .115, "Detail": 6.0, "Roughness": .56}, noise_dimensions="4D").outputs["Fac"]
    side = M("MAXIMUM", M("SUBTRACT", M("ABSOLUTE", M("SUBTRACT", y, DEEP / 2)), 15.0), 0.0); end = M("MAXIMUM", M("SUBTRACT", M("ABSOLUTE", x), 56.0), 0.0); q = M("SQRT", M("ADD", M("MULTIPLY", side, side), M("MULTIPLY", end, end)))
    def bank(k):                                                # 1 inside, 0 outside, the noise tears the border
        f = M("ADD", M("DIVIDE", q, value(n, k + "_wide")), M("DIVIDE", M("MAXIMUM", z, 0.0), value(n, k + "_high"))); return M("MULTIPLY", n.ramp(M("SUBTRACT", M("ADD", 1.0, M("MULTIPLY", M("SUBTRACT", puff, .52), 4.2)), f), 0.0, .75), value(n, k))
    haze = M("MULTIPLY", value(n, "haze"), M("EXPONENT", M("DIVIDE", M("MAXIMUM", z, 0.0), -9.0))); total = M("ADD", M("ADD", bank("ridge"), bank("wave")), haze); n("OutputMaterial", {"Volume": n("VolumeScatter", {"Color": (.82, .60, .40, 1), "Density": total, "Anisotropy": .42}).outputs[0]})
    x0, x1, y0, y1, z0, z1 = -130, 130, -75, 75, -7, 58; o = mesh_obj(col, "dust", [(a, b, c) for c in (z0, z1) for a, b in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))], [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], m); return o


def lamp(col, name, kind, color, at, size=1.0, to=None):
    d = bpy.data.lights.new(name, kind); d.color = color; o = bpy.data.objects.new(name, d); col.objects.link(o); o.location = at
    if kind == "AREA": d.shape = "RECTANGLE"; d.size, d.size_y = size
    elif kind == "SUN": d.angle = math.radians(size)
    else: d.shadow_soft_size = size
    if to is not None:
        from mathutils import Vector
        o.rotation_euler = (Vector(at) - Vector(to)).to_track_quat("Z", "Y").to_euler()
    return o


# ---------------------------------------------------------------- module
def build(col, shot):
    _s.clear(); sc = bpy.context.scene; sc.cycles.transparent_max_bounces = 24
    if not os.path.exists(SIM): raise SystemExit("first: blender -b --factory-startup -P logo.py")
    crust_mat = soil("crust", True); _s["stones"] = stones(col, crust_mat); _s["trench"] = ground(col); kinds = chip_shapes(crust_mat); debris(col, kinds); gravel(col, kinds); _s["letters"] = letters(col, metal()); sky(); curtains(col); cloud_of_dust(col)
    k = .125; rings = [(r * (k, -k)) for r in outlines()[1]]; mid = (rings[0].mean(0) + rings[1].mean(0)) / 2; _s["sign_mid"] = mid * (1, -1); _s["sign"] = []
    for r, name, c in zip(rings, ("yellow", "red"), ((1.0, .60, .012), (.92, .035, .008))): o = bpy.data.objects.new("sign_" + name, solid("sign_" + name, [r - mid], 9.0, .7, enamel(name, c))); col.objects.link(o); _s["sign"].append(o)       # 1 unit = 1 pixel of the 320 x 240 frame
    json.dump([star_at(n / 24) for n in range(150)], open(os.path.join(HERE, "cache", "logo_star.json"), "w"))
    L = _s["lamps"] = dict(key=lamp(col, "key", "SUN", (1.0, .68, .40), (0, 0, 42), 1.5, (96, 30, 0)), back=lamp(col, "back", "SUN", (1.0, .80, .60), (0, 0, 60), 4, (-6, -60, 26)), star=lamp(col, "star", "POINT", (1.0, .66, .42), (-1.5, 22, 15), 1.5), pit=lamp(col, "pit", "AREA", (1.0, .44, .10), (0, 7, -6.3), (130, 30), (0, 7, 10)),
                           fill=lamp(col, "fill", "SUN", (.55, .62, 1.0), (0, 0, 60), 30, (30, 60, -40)), gleam=lamp(col, "gleam", "AREA", (1.0, .97, .92), (175, -150, 45), (190, 120), (20, 0, 10)))
    L["pit"].visible_camera = L["gleam"].visible_camera = False; L["gleam"].visible_diffuse = False; L["gleam"].visible_volume_scatter = False; air.setup(1.0, 160, 1)


def blast(t):
    """how strong the star behind the letters burns"""
    return float(curve(t, [(0, 0), (4.0, 0), (4.12, .25), (4.32, 1), (4.5, .85), (4.75, .35), (5.1, .08), (5.4, 0), (9, 0)])[0])


def star_at(t):
    """place of the star in the 16:9 picture (0 - 1 from the left and from the top) and its strength, for the light in the lens (logo_card.py)"""
    _, l, u, _ = camera(t); r = np.cross(l, u); z = max(STAR @ l, .05); return [float(.5 + STAR @ r / z * FOCAL / (240 * 16 / 9)), float(.5 - STAR @ u / z * FOCAL / 240), blast(t)]


def update(t):
    V, L = _s["v"], _s["lamps"]; on = lambda a, b: float(smooth(a, b, t)); w = float(curve(t, [(0, 0), (.45, .45), (1.0, .74), (1.33, .96), (1.73, 1.32), (2.1, 1.85), (2.5, 2.5), (9, 9)])[0])      # the crust holds together longer than the bodies do
    put(_s["letters"], w); _s["trench"].location.z = floor(w); eye, look, up, _ = camera(t)
    f = min(w * RATE, len(_s["path"]) - 1.001); i = int(f); u = f - i; p = _s["path"][i] * (1 - u) + _s["path"][i + 1] * np.where((_s["path"][i][:, 3:] * _s["path"][i + 1][:, 3:]).sum(1, keepdims=True) < 0, -1, 1).repeat(7, 1) ** np.array([0, 0, 0, 1, 1, 1, 1]) * u
    small = float(curve(t, SMALL)[0])
    for k, o in enumerate(_s["stones"]): o.location = p[k, :3]; o.rotation_quaternion = p[k, 3:]; o.scale = (small,) * 3
    obs, t0, a, v, turn, size = _s["chips"]; q = np.maximum(w - t0, 0); fall = (v[:, 2] + np.sqrt(v[:, 2] ** 2 + 2 * 19 * a[:, 2])) / 19; q = np.minimum(q, fall)[:, None]; P = a + v * q; P[:, 2] -= 9.5 * q[:, 0] ** 2
    for k, o in enumerate(obs): o.hide_render = bool(w < t0[k]); o.location = P[k]; o.rotation_euler = turn[k] * q[k, 0]
    # the sign: a turning speck in the star, then it stands in front of the camera exactly like the flat logo
    s = curve(t, [(0, .02, 160, 128, 5), (4.55, .02, 160, 122, 5), (4.75, .10, 160, 118, 4.0), (5.0, .20, 159.5, 111, 2.5), (5.13, .27, 160.5, 108, 1.55), (5.27, .52, 158, 104, .42), (5.42, .86, 160, 99, .06), (5.52, 1, *_s["sign_mid"][:1] + 80, _s["sign_mid"][1] + 30, 0), (9, 1, *_s["sign_mid"][:1] + 80, _s["sign_mid"][1] + 30, 0)])
    from mathutils import Matrix
    R = np.cross(look, up); D = 215.0; k = float(s[0]) * D / FOCAL; c = eye + D * (look + R * (s[1] - 160) / FOCAL + up * (120 - s[2]) / FOCAL); B = np.column_stack([R, look, up]); a = float(s[3]); T = Matrix.Rotation(a * 1.9, 3, "Z") @ Matrix.Rotation(a * .8, 3, "Y"); G = Matrix((B @ np.array(T) * k).tolist()).to_4x4(); G.translation = c.tolist()
    for o in _s["sign"]: o.matrix_world = G; o.hide_render = t < 4.6
    gold = on(.35, .8) * (1 - on(2.6, 3.25)); boom = blast(t)
    for k, x in dict(gold=7 * gold, run=t, sky=.04 + .66 * on(.45, 1.5) + .6 * on(3.3, 4.2), star=.15 + 2.2 * boom + .35 * on(4.6, 5.2), murk=.85 * (1 - on(3.8, 4.8)) + .1, drift0=t * .8, drift1=9 - t * .7, curtain0=.62 * on(0, .35) * (1 - on(1.0, 1.9)), curtain1=.5 * on(0, .3) * (1 - on(1.1, 2.0)), dust_t=t, dust_up=-5.0 * (1 - on(1.6, 3.4)) - .8,
                     ridge=.10 * on(.2, 1.0) * (1 - .55 * on(2.3, 2.9)) * (1 - .7 * on(3.3, 4.2)), ridge_wide=3 + 7 * on(.5, 2.4), ridge_high=3 + 21 * on(.5, 2.2) - 14 * on(3.2, 3.9), wave=.17 * on(3.42, 3.56) * (1 - .93 * on(3.9, 5.1)), wave_wide=2 + 26 * float(np.clip((t - 3.42) / 1.1, 0, 1)) ** .5, wave_high=2 + 9 * float(np.clip((t - 3.42) / .9, 0, 1)) ** .6, haze=.004 * on(.1, 1) * (1 - .7 * on(4.2, 5.0)), yellow=.05 + .5 * on(5.2, 5.5), red=.05 + .5 * on(5.2, 5.5)).items(): V[k].default_value = float(x)
    L["key"].data.energy = 17 * on(.15, .8) * (1 - .35 * on(3.3, 4.0)); L["back"].data.energy = 1.2 * on(.3, 1.2) + 1.8 * on(3.2, 3.7); L["star"].data.energy = 9e5 * boom; L["pit"].data.energy = 1.8e4 * gold; L["pit"].location.z = floor(w) + .15; L["fill"].data.energy = .10 + .35 * on(.6, 1.6) + .5 * on(3.6, 4.6); L["gleam"].data.energy = 2.4e5 * on(3.55, 4.1) * (1 - .55 * on(4.4, 5.0))


if __name__ == "__main__":                                      # blender -b --factory-startup -P logo.py     makes the bodies again and tells what they do
    import time
    bpy.ops.wm.read_factory_settings(use_empty=True); t0 = time.time(); simulate(); d = np.load(SIM); p = d["path"]; print(f"RENDER {time.time() - t0:.0f} s, pieces {p.shape}")
    for t in (.5, .8, 1.1, 1.5, 2.0, 2.5, 3.0, 3.4, 4.0, 5.0): z = p[int(t * RATE), :, 2]; y = p[int(t * RATE), :, 1]; print(f"RENDER t {t}: z {np.percentile(z, [5, 50, 90, 98, 100]).round(1)} mean {z.mean():.1f} below ground {(z < -8).sum()}  y {y.min():.0f} {y.max():.0f}  moving {int((np.linalg.norm(p[int(t * RATE)] - p[int(t * RATE) - 2], axis=1)[:] > .1).sum())}")
