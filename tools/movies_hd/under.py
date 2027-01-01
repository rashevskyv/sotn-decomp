"""END, 20.0-33.1 s: straight down from a place over the castle while it falls to pieces in the column of light. The camera stands still (solve/under_cam.py), so the glow of
the light round the castle is painted in the picture: gold. White sparks climb, their lines run to the point under the camera; from 27 s a white light bursts
from below. The pieces fly as in the wide shot (beam.ruin). build(col, shot), update(t). Test: bash r.sh under 22.8 tmp/under/a_{t}.png --res 640x360 --spp 24"""
import json, math, os
import numpy as np
import bpy
import air, beam, burst, dust, env, land, scan, shots
from env import Nodes, material, mesh_obj, smooth

_s = {}
N, LOW, HIGH = 620, -150.0, 112.0; M = 230                                    # sparks; they climb from LOW to HIGH; the first M climb over the castle


def value(n, k):
    v = n("Value"); _s[k] = v.outputs[0]; return v.outputs[0]


def picture(n):
    """place in the picture in pixels of the 320 x 240 frame of the game (x runs from -53 to 373 in 16:9)"""
    p = n("SeparateXYZ", {0: n("TexCoord").outputs["Window"]}); return n.math("ADD", n.math("MULTIPLY", p.outputs[0], 426.7), -53.3), n.math("MULTIPLY", n.math("SUBTRACT", 1.0, p.outputs[1]), 240.0)


def far(n, x, y, cx, cy):
    a, b = n.math("SUBTRACT", x, cx), n.math("SUBTRACT", y, cy); return n.math("SQRT", n.math("ADD", n.math("MULTIPLY", a, a), n.math("MULTIPLY", b, b)))


def glow():
    """the shaft of golden cloud round the castle, seen by the camera: a photographed cloud ceiling wound round the point under the camera. The castle gets strong warm light from below and a weak cold one from the night above"""
    w = bpy.data.worlds.new("under"); bpy.context.scene.world = w; w.use_nodes = True; n = Nodes(w.node_tree); x, y = picture(n); zoom = value(n, "zoom")
    a, b = (n.math("MULTIPLY", n.math("SUBTRACT", p, q), zoom) for p, q in ((x, 162.0), (y, 221.0))); lum = n("RGBToBW", {0: land.swirl(n, a, b, "overcast", .55, 120.0, value(n, "drift"), 2.0)}).outputs[0]
    c = n.mix(n.ramp(lum, .035, .16), (.085, .024, .004, 1), (.70, .285, .050, 1)); c = n.mix(n.ramp(lum, .15, .50), c, (1.6, .98, .33, 1))
    c = n("VectorMath", {0: c, "Scale": n.math("ADD", .42, n.math("MULTIPLY", n.ramp(far(n, x, y, 165.0, 150.0), 235.0, 60.0), 1.0))}, operation="SCALE").outputs[0]
    day = n("Background", {"Color": c, "Strength": value(n, "glow")}); up = n("SeparateXYZ", {0: n("TexCoord").outputs["Generated"]}).outputs[2]
    fill = n("Background", {"Color": n.mix(n.ramp(up, -.45, .45), (1.0, .46, .12, 1), (.040, .052, .082, 1)), "Strength": value(n, "fill")})
    n("OutputWorld", {"Surface": n("MixShader", {0: n("LightPath").outputs["Is Camera Ray"], 1: fill.outputs[0], 2: day.outputs[0]}).outputs[0]})


def court():
    """old paving, moss and dirt; from 26 s cracks run out from the place under the burst. They are deep: the gold light stands on the bottom, the walls hide a part of it, and the slabs between them tilt"""
    m, n = material("court"); geo = n("NewGeometry"); pos = geo.outputs["Position"]; M = n.math; V = lambda op, *a: n("VectorMath", dict(enumerate(a)), operation=op).outputs[0]; S = lambda v, k: n("VectorMath", {0: v, "Scale": k}, operation="SCALE").outputs[0]
    A = scan.surface(n, "defense_wall", 8.0, pos, (.78, .76, .74), .45); G = scan.surface(n, "aerial_grass_rock", 13.0, pos, (.24, .29, .23), .5)
    green = n.ramp(M("ADD", n.noise(pos, .11, 5, .65), M("MULTIPLY", M("SUBTRACT", A[2], .5), -.25)), .50, .62); col = S(n.mix(green, A[0], G[0]), n("MapRange", {0: n.noise(pos, .045, 6, .62), 1: .32, 2: .68, 3: .38, 4: 1.25}).outputs[0])
    front = M("SUBTRACT", value(n, "crack"), n("VectorMath", {0: pos, 1: (9.0, -33.0, -8.0)}, operation="DISTANCE").outputs["Value"]); wide, fine = n.ramp(front, 0.0, 26.0), n.ramp(front, 10.0, 36.0); thick = n("MapRange", {0: n.noise(pos, .55, 3, .6), 1: .3, 2: .7, 3: .25, 4: 1.5}).outputs[0]
    bend = lambda p: V("ADD", p, S(n("TexNoise", {"Vector": p, "Scale": .35, "Detail": 5.0, "Roughness": .7}).outputs["Color"], 3.4)); edge = lambda p, size: M("MULTIPLY", n("TexVoronoi", {"Vector": p, "Scale": 1 / size}, feature="DISTANCE_TO_EDGE").outputs["Distance"], size)

    def crack(p):                                   # (open 0..1, distance to a great crack): the fine ones branch off the great ones and die away
        b = bend(p); d = edge(b, 13.0); w, k = M("MULTIPLY", M("MULTIPLY", wide, thick), .34), M("MULTIPLY", M("MULTIPLY", M("MULTIPLY", fine, thick), n.ramp(d, 4.5, .5)), .16)
        hole = lambda d, w, on: M("MULTIPLY", n.ramp(d, M("ADD", w, .001), M("MULTIPLY", w, .6)), n.ramp(on, .02, .2)); return M("MAXIMUM", hole(d, w, wide), hole(edge(b, 4.5), k, M("MULTIPLY", fine, n.ramp(d, 4.5, .5)))), d
    ray = n("SeparateXYZ", {0: geo.outputs["Incoming"]}).outputs; back = M("DIVIDE", -.50, M("MAXIMUM", ray[2], .35)); shift = n("CombineXYZ", {0: M("MULTIPLY", ray[0], back), 1: M("MULTIPLY", ray[1], back), 2: 0.0}).outputs[0]
    top, d = crack(pos); low, _ = crack(V("ADD", pos, shift)); heat = n("MapRange", {0: n.noise(pos, .16, 3, .6), 1: .36, 2: .64, 3: .06, 4: 1.0}).outputs[0]; slab = n("TexVoronoi", {"Vector": bend(pos), "Scale": 1 / 13}).outputs["Color"]
    lean = V("NORMALIZE", V("ADD", geo.outputs["Normal"], S(V("SUBTRACT", slab, (.5, .5, .5)), M("MULTIPLY", wide, .55)))); col = S(col, M("ADD", 1.0, M("MULTIPLY", M("SUBTRACT", n("SeparateXYZ", {0: slab}).outputs[0], .5), M("MULTIPLY", wide, .9)))); col = n.mix(M("MULTIPLY", top, .92), col, (.010, .008, .007, 1))
    p = n("BsdfPrincipled", {"Base Color": col, "Roughness": n("Mix", {0: green, 2: A[1], 3: .95}).outputs[0], "Specular IOR Level": .3, "Normal": n("Bump", {"Height": n("Mix", {0: green, 2: A[2], 3: G[2]}).outputs[0], "Strength": .8, "Distance": .14, "Normal": lean}).outputs[0]})
    fire = S((1.0, .47, .13), M("MULTIPLY", M("MULTIPLY", top, low), 7.0)); wall = S((1.0, .22, .035), M("MULTIPLY", M("MULTIPLY", top, M("SUBTRACT", 1.0, low)), .9)); spill = S((1.0, .34, .07), M("MULTIPLY", M("MULTIPLY", M("POWER", n.ramp(d, 2.2, 0.0), 2.5), M("SUBTRACT", 1.0, top)), M("MULTIPLY", wide, .22)))
    e = n("Emission", {"Color": V("ADD", fire, V("ADD", wall, spill)), "Strength": heat}); n("OutputMaterial", {"Surface": n("AddShader", {0: p.outputs[0], 1: e.outputs[0]}).outputs[0]}); m.cycles.emission_sampling = "NONE"; return m


def pave(me):
    """the floor of the court (z = -8) gets its own material"""
    k = len(me.polygons); P, N, i = np.empty(k * 3, "f4"), np.empty(k * 3, "f4"), np.empty(k, "i4"); me.polygons.foreach_get("center", P); me.polygons.foreach_get("normal", N); me.polygons.foreach_get("material_index", i)
    yard = (abs(P[2::3] + 8) < .02) & (abs(N[2::3]) > .99); me.materials.append(dust.ride(court(), True)); i[yard] = len(me.materials) - 1; me.polygons.foreach_set("material_index", i); return int(yard.sum())


def rock(col):
    """the head of the rock under the wall: a little wider than the wall, wider still lower down on the side of the cliff"""
    W = np.array(json.load(open(os.path.join(env.HERE, "castle.json"), encoding="utf-8"))["wall"]["points"], float); a = np.linspace(0, len(W), 240, endpoint=False); i = a.astype(int); f = (a - i)[:, None]; P = W[i] * (1 - f) + W[(i + 1) % len(W)] * f; mid = np.array([18.0, 8.0]); out = P - mid; out /= np.linalg.norm(out, axis=1, keepdims=True)
    east = np.clip(out @ np.array([.95, -.3]) * 1.3, 0, 1); rows = []
    for z, w, e in ((-3, -6, 0), (-3, 1, 3.5), (-6, 1.6, 5.5), (-14, 2, 7), (-26, 2, 10), (-42, -1, 14), (-64, -8, 12), (-95, -22, 0)):
        k = env.fbm(P[:, 0] / 9, P[:, 1] / 9, np.full(len(P), z / 14), 4, 5); rows.append(np.column_stack([P + out * (w + e * east + 5 * k * (z < -4))[:, None], np.full(len(P), z) + 3 * k * (z < -4)]))
    n = len(P); F = [(r * n + j, r * n + (j + 1) % n, (r + 1) * n + (j + 1) % n, (r + 1) * n + j) for r in range(len(rows) - 1) for j in range(n)]; return mesh_obj(col, "under_rock", np.concatenate(rows), F, land.rock("under_rock", -166.0), True)


def veil(col, eye, look, up):
    """a glass plate right before the camera: the white burst in the court"""
    m, n = material("burst"); x, y = picture(n); d = far(n, x, y, 162.0, 236.0); ang = n.math("ARCTAN2", n.math("SUBTRACT", y, 236.0), n.math("SUBTRACT", x, 162.0)); ray = n.noise(n("CombineXYZ", {0: n.math("MULTIPLY", ang, 4.0), 1: value(n, "ray"), 2: 0.0}).outputs[0], 1.0, 5, .7)
    d = n.math("MULTIPLY", d, n.math("ADD", .50, ray)); s = value(n, "size"); core = n.math("POWER", n.ramp(d, s, 0.0), 1.8); wide = n.math("POWER", n.ramp(d, n.math("MULTIPLY", s, 3.6), 0.0), 1.7)
    e = n("Emission", {"Color": n.mix(n.ramp(core, .0, .45), (1.0, .60, .20, 1), (1.0, .95, .84, 1)), "Strength": n.math("MULTIPLY", n.math("ADD", n.math("MULTIPLY", core, 6.0), n.math("MULTIPLY", wide, .42)), value(n, "burst"))})
    n("OutputMaterial", {"Surface": n("AddShader", {0: e.outputs[0], 1: n("BsdfTransparent").outputs[0]}).outputs[0]}); R = np.cross(look, up); c = eye + look
    o = mesh_obj(col, "burst", [c - R * 2 - up, c + R * 2 - up, c + R * 2 + up, c - R * 2 + up], [(0, 1, 2, 3)], m); o.visible_shadow = o.visible_diffuse = o.visible_glossy = o.visible_volume_scatter = False; _s["burst_ob"] = o


def sparks(t):
    """corners (n,4,3) of the lines of light"""
    q = _s["q"]; z = LOW + (q[:, 2] * (HIGH - LOW) + (26 + 30 * q[:, 3]) * t) % (HIGH - LOW); P = np.stack([_s["eye"][0] - 95 + 200 * q[:, 0], _s["eye"][1] - 62 + 190 * q[:, 1], z], 1)
    P[:M, :2] = np.array([-38, -42]) + q[:M, :2] * [112, 100]; P[np.hypot(P[:, 0], P[:, 1]) < 9.5] += (0, 0, 1e4); v = _s["eye"] - P; far = np.linalg.norm(v, axis=1, keepdims=True); r = np.cross((0, 0, 1.0), v); r /= np.linalg.norm(r, axis=1, keepdims=True)
    fade = np.clip(np.minimum(z - LOW, HIGH - z) / 12, 0, 1)[:, None]; w = r * (.0014 + .0062 * q[:, 4:5] ** 4) * far * fade * np.where(q[:, 6:7] < .2, 3.5, 1); h = np.array([0, 0, 1.0]) * (.006 + .046 * q[:, 5:6] ** 2) * np.where(np.arange(N) < M, 1.9, 1)[:, None] * far * fade; return np.stack([P - w - h, P + w - h, P + w + h, P - w + h], 1)


def stones(col, n=16000):
    """broken stones and crumbs which leave the shards when they come loose, and climb past the camera"""
    c = beam._s["ruin"]; rng = np.random.default_rng(21); who = rng.choice(np.flatnonzero(beam._s["keep"] > 0), n); size = .045 + .16 * rng.random(n) ** 2 + 1.1 * rng.random(n) ** 14; blocks = beam._s["blocks"]; kinds = {}
    for k in range(12): e = np.random.default_rng(60 + k).normal(size=(13, 3)); e /= np.linalg.norm(e, axis=1)[:, None]; e = np.r_[e, np.eye(3), -np.eye(3)]; d = np.random.default_rng(k).uniform(.42, 1.0, 19); flat = np.random.default_rng(90 + k).uniform((.8, .5, .28), (1.25, .95, .7)); kinds.update({(k, l): (lambda P, F: (P * flat, F))(*burst.boulder(e, d, l, np.full(3, 9.0 * k), .8, k)) for l in (1, 3)})      # flakes and splinters, not balls
    P, F, b = burst.join([(kinds[k, 3 if s > .3 else 1][0] * s, kinds[k, 3 if s > .3 else 1][1]) for k, s in zip(rng.integers(0, 12, n), size)]); at = rng.random((n, 3)) * 40; rest = P + at[b]
    s = _s["stones"] = burst.Swarm(col, "stones", P, F, b, rest, dust.ride(dust.core(), True), 50); dust.sides(s.o.data, rest[F]); _s["way"] = way = dict(a=c.center[who] + rng.normal(0, .8, (n, 3)), i=who, start=np.maximum(beam._s["start"][who] + rng.random(n) * 2.5, 20.2), side=rng.normal(0, 1.1, (n, 2)), up=.7 + 3.4 * rng.random(n) ** 1.5, axis=rng.normal(size=(n, 3)), spin=rng.uniform(.3, 2.6, n) / (.5 + size))
    way["pow"] = np.full(n, 1.55); pick = rng.permutation(n)[:int(.45 * n)]                        # almost half of them fly in the wake of the great pieces
    for k, i in enumerate(np.array_split(pick, len(blocks))):
        part, mid, at, rise, drift, _t = blocks[k]; r = np.ptp(c.center[part], axis=0) / 2; way["a"][i] = mid + rng.normal(0, .62, (len(i), 3)) * r - (0, 0, 1.5); way["i"][i] = np.flatnonzero(part)[0]; way["start"][i] = at + .9 * rng.random(len(i)) ** 2; way["side"][i] = drift + rng.normal(0, .55, (len(i), 2)); way["up"][i] = rise * (1.03 - .5 * rng.random(len(i)) ** 1.6); way["pow"][i] = 1.35
    way["axis"] /= np.linalg.norm(way["axis"], axis=1)[:, None]; way["start"][np.min([np.linalg.norm(fly(t)[0] - _s["camera"](t)[0], axis=1) for t in np.arange(20, 33.2, .1)], 0) < 4.5 + 9 * size] = 1e9; return n      # none may hit the lens


def fly(t):
    """middle and turn of the stones"""
    w = _s["way"]; u = np.maximum(t - w["start"], 0)[:, None]; p = w["a"] + np.c_[w["side"] * u, w["up"][:, None] * u ** w["pow"][:, None]] + beam._s["lift"](t)[w["i"]]; p[u[:, 0] <= 0] = (0, 0, -900); a = w["spin"][:, None] * u / 2
    return p, np.c_[np.cos(a), w["axis"] * np.sin(a)]


def build(col, shot):
    _s.clear(); beam._s.clear(); sc = bpy.context.scene; sc.cycles.transparent_max_bounces = 64; eye, look, up, _ = (np.array(a, float) for a in shots.camera(shot)(25.0)); _s["eye"] = _s["eye0"] = eye; _s["camera"] = shots.camera(shot)
    glow(); veil(col, eye, look, up); near = lambda P, x, y, r, z: (np.hypot(P[:, 0] - x, P[:, 1] - y) < r) & (P[:, 2] > z); keep, pole, square = ((0, 0, 9.5, 6), (0, 0, 17, 55)), (-10.1, -17.6, 3, 3), (-22.7, 6.1, 8.5, 14)
    beam.ruin_start(1.7, lambda P: near(P, *keep[0]) | near(P, *keep[1]) | near(P, *pole) | near(P, *square), lambda P: near(P, *pole)); c = beam._s["ruin"]; beam._s["start"] -= .8; beam._s["keep"] = (c.center[:, 0] < 71.5).astype(float); P = c.center; k = np.maximum(near(P, *keep[0]) | near(P, *keep[1]), np.maximum(.85 * near(P, *pole), .55 * near(P, *square))) * ~(beam._s["roof"] | beam._s["cage"]); beam._s["start"] += 1.6 * (k > 0)
    beam._s["lift"] = lambda t: np.outer(k * np.interp(t, (25, 28.6, 31.8), (0, 26, 34)), (-.08, 0, 1)); stones(col); print("NOTE court", pave(c.mesh)); rock(col)      # the keep, the pole and the square tower are torn off and climb past the camera
    # stone dust climbs out of the court and out of the shaft round the rock
    air.fog(col, "under_dust", (-120, 170, -140, 140, -120, 62), [(.012, -120, 176, 1.9, 34), (.050, -14, 46, 2.4, 15)], wind=(.6, .9, 11.0), color=(1.0, .82, .56), g=.42, near=(14, 70), glow=.03)
    _s["moon"] = env.sun(col, "under_moon", (-.55, .35, .75), (.66, .76, 1.0), 1.5, 2.0); d = _s["boom"] = bpy.data.lights.new("boom", "POINT"); d.color = (1.0, .74, .38); d.shadow_soft_size = 2.5; o = bpy.data.objects.new("boom", d); col.objects.link(o); o.location = (9, -33, 10); o.visible_camera = False      # it burns down in the court
    m, n = material("line_of_light"); p = n("SeparateXYZ", {0: n("UVMap").outputs[0]}); soft = n.math("MULTIPLY", n.math("POWER", n.ramp(n.math("ABSOLUTE", p.outputs[0]), 1.0, 0.0), 2.2), n.math("POWER", n.ramp(n.math("ABSOLUTE", p.outputs[1]), 1.0, .1), 1.4))
    power = n("Attribute", attribute_name="power").outputs["Fac"]
    n("OutputMaterial", {"Surface": n("AddShader", {0: n("Emission", {"Color": n.mix(n.ramp(power, .1, 1.2), (1.0, .36, .07, 1), (1.0, .74, .38, 1)), "Strength": n.math("MULTIPLY", n.math("MULTIPLY", soft, power), value(n, "spark"))}).outputs[0], 1: n("BsdfTransparent").outputs[0]}).outputs[0]})
    _s["q"] = np.random.default_rng(11).random((N, 8)); me = _s["lines"] = bpy.data.meshes.new("lines"); me.from_pydata([(0, 0, 0)] * 4 * N, [], [tuple(range(4 * i, 4 * i + 4)) for i in range(N)])
    me.uv_layers.new().data.foreach_set("uv", np.tile(np.array([-1, -1, 1, -1, 1, 1, -1, 1], np.float32), N)); me.materials.append(m); q = _s["q"]; me.attributes.new("power", "FLOAT", "FACE").data.foreach_set("value", ((.10 + 1.7 * q[:, 7] ** 3) * np.where(q[:, 6] < .2, .14, 1)).astype("f4")); o = bpy.data.objects.new("lines", me); col.objects.link(o); o.visible_shadow = o.visible_diffuse = o.visible_glossy = False


def update(t):
    air.clock(t, _s["camera"](t)[0])
    f = float(smooth(26.3, 31.5, t)); two = [beam.ruin(t + k, 1.15) for k in (-1 / shots.FPS, 1 / shots.FPS)]; beam.ruin(t, 1.15); beam._s["ruin"].blur(*two); _s["stones"].place(*fly(t), *fly(t - 1 / shots.FPS), *fly(t + 1 / shots.FPS)); _s["eye"] = np.array(_s["camera"](t)[0], float); _s["lines"].vertices.foreach_set("co", sparks(t).astype(np.float32).ravel()); _s["lines"].update()
    for k, v in dict(glow=1.15, zoom=.62 * math.exp(-.022 * (t - 20)), drift=-.012 * t, fill=2.4 + .8 * f, size=56 + 10 * f, ray=t * .25, crack=90 * float(smooth(26.0, 32.5, t)), burst=float(smooth(26.3, 27.5, t)), spark=3.0 + 1.5 * f).items():
        _s[k].default_value = v
    _s["burst_ob"].hide_render = t < 26; _s["burst_ob"].location = _s["eye"] - _s["eye0"]; _s["moon"].data.energy = 3.2; _s["boom"].energy = 2.5e4 + 5e5 * float(smooth(26.2, 27.8, t))
