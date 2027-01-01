"""The END movie seen from the bank: a brown deck of cloud with a hole grows over the castle, a column of light comes down, the castle turns to dust in it,
the light goes out, the hole closes, night. Works on top of shore.py (rock, sky, castle light). build(col, shot), update(t). `python beam.py` = check."""
import math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
RIGHT, AWAY = np.array([.934, .357, 0]), np.array([-.357, .934, 0])         # of the picture, on the ground
FOOT, DECK, HOLE = np.array([64.0, -4.0, -17.0]), 385.0, (50.0, 14.0)            # middle of the beam on the rock; height of the cloud; the hole in it
# second, radius of the beam (m), shift of its middle to the right (m), light: measured on the frames (solve/end_dolly.py)
BEAM = np.array([(13.0, 2, -13, 0), (13.15, 5, -13, 1.0), (13.5, 10.6, -13, 1.1), (14, 21.3, -13, 1.25), (14.5, 34, -14, 1.15), (15, 43, -14.5, 1.1), (15.5, 54, -14.5, 1.05), (16, 65.7, -14.5, 1), (17, 72, -14, 1), (26.5, 72, -14, 1),
                 (31, 72, -14, 1.2), (36, 72, -14, 1.2), (37.9, 71, -14, 1.1), (38.25, 66, -14, .62), (38.6, 60, -14, .32), (39, 53, -14, .12), (39.35, 48, -14, 0)])
TALL = DECK - FOOT[2] + 8                                                    # the column ends in the hole of the cloud
_s = {}


def beam(t):
    return (float(np.interp(t, BEAM[:, 0], BEAM[:, i], left=0 if i == 3 else None, right=0 if i == 3 else None)) for i in (1, 2, 3))


def sparks(t, n=1300, seed=5):
    """place (n,3) and size (n,) of the sparks: they rise in the beam; when it goes out they gather to one line"""
    q = np.random.default_rng(seed).random((n, 6)); R, side, light = beam(min(t, 38.2)); top = DECK + 40 - FOOT[2]; late = float(np.clip((t - 30) / 3, 0, 1))
    speed = 70 + 90 * q[:, 0]; z = (q[:, 1] * top + speed * (t - 13)) % top; a = 2 * np.pi * q[:, 2] + .12 * (t - 13) * (q[:, 3] - .3); r = R * (.12 + .86 * np.sqrt(q[:, 3]))
    size = (.17 + .28 * q[:, 4] + .75 * q[:, 4] ** 18) * (1 - .52 * late) * np.clip(np.minimum(z, top - z) / 25, 0, 1) * (.65 + .35 * np.sin(9 * t * (.5 + q[:, 5]) + 6 * q[:, 0])) * min(1, .35 + R / 60)
    if t < 13:
        size *= 0
    if t > 38:                            # only some are left; they run to the axis, then up and away
        u = float(np.clip((t - 38.2) / 3.8, 0, 1)); u = u * u * (3 - 2 * u); r = r * (1 - u) + 3.5 * q[:, 4] * u; left = q[:, 5] < np.interp(t, (38, 39.2, 41, 43.2, 44.7), (1, .42, .22, .12, 0)); size = size * left * (1 + .35 * u)
    m = FOOT + RIGHT * side; return np.stack([m[0] + r * np.cos(a), m[1] + r * np.sin(a), FOOT[2] + z], 1), size


if __name__ == "__main__":
    for t in (12.9, 13.2, 20, 38, 42, 44.8):
        P, s = sparks(t); assert P.shape == (1300, 3) and (s >= 0).all(); print(t, [round(x, 1) for x in beam(t)], "sparks", int((s > .2).sum()))
    assert not sparks(12.9)[1].any() and not sparks(44.8)[1].any() and list(beam(12))[2] == 0; print("beam ok"); sys.exit()

import bpy
import env, land, shots, dust
from env import Nodes, material, smooth


def value(n, k):
    v = n("Value"); _s[k] = v.outputs[0]; return v.outputs[0]


# ---------------------------------------------------------------- the ceiling of cloud: a photograph wound round the hole, over the sky of shore.py
def sky():
    w = bpy.context.scene.world; n = Nodes.__new__(Nodes); n.t = w.node_tree; bg = next(x for x in n.t.nodes if x.type == "BACKGROUND"); old = bg.inputs["Color"].links[0].from_socket; bright = bg.inputs["Strength"].links[0].from_socket
    M = n.math; ray = n("VectorMath", {0: n("TexCoord").outputs["Generated"]}, operation="NORMALIZE").outputs[0]; e = n("SeparateXYZ", {0: ray}); up = e.outputs[2]; times = lambda c, f: n("VectorMath", {0: c, "Scale": f}, operation="SCALE").outputs[0]; plus = lambda a, b: n("VectorMath", {0: a, 1: b}).outputs[0]
    far = M("DIVIDE", M("SUBTRACT", DECK, value(n, "eyez")), M("MAXIMUM", up, .012)); x, y = (M("SUBTRACT", M("ADD", M("MULTIPLY", e.outputs[i], far), value(n, "eye" + "xy"[i])), HOLE[i]) for i in (0, 1)); P = n("CombineXYZ", {0: x, 1: y}).outputs[0]
    big, small = (M("SUBTRACT", n.noise(P, f, d, .58), .5) for f, d in ((1 / 60, 5), (1 / 20, 5))); rag = M("SUBTRACT", n.noise(P, 1 / 210, 4, .55), .5)      # rag breaks the even rings
    x2, y2 = M("ADD", M("ADD", x, M("MULTIPLY", big, 34.0)), M("MULTIPLY", rag, 150.0)), M("ADD", M("ADD", y, M("MULTIPLY", small, 30.0)), M("MULTIPLY", rag, -95.0)); r = M("SQRT", M("ADD", M("MULTIPLY", x, x), M("MULTIPLY", y, y)))
    c = land.swirl(n, x2, y2, "overcast", 1.2, 300.0, value(n, "drift"), 2.0, (.86, .96, 1.10)); body = c; ragged = M("ADD", r, M("ADD", M("MULTIPLY", big, 44.0), M("MULTIPLY", small, 30.0))); q = M("DIVIDE", ragged, value(n, "wide"))
    c = times(c, M("ADD", .34, M("MULTIPLY", n.ramp(q, 5.0, 1.0), .5)))                                             # heavy and dark away from the hole
    c = times(c, M("ADD", .55, M("MULTIPLY", n.ramp(rag, -.16, .18), .85)))                                       # torn: thick and thin places
    side = M("ADD", .45, M("MULTIPLY", M("DIVIDE", M("ADD", x, M("MULTIPLY", y, -.35)), M("ADD", r, 1.0)), .55)); rim = M("MULTIPLY", M("MULTIPLY", M("POWER", n.ramp(q, 2.1, .95), 2.0), side), M("ADD", .5, M("MULTIPLY", small, 2.2)))
    c = plus(c, times(value3(n, (.46, .52, .60)), M("MULTIPLY", rim, value(n, "rim"))))
    lit = M("DIVIDE", value(n, "lit"), M("ADD", 1.0, M("POWER", M("DIVIDE", r, 96.0), 4.8))); c = plus(c, n("VectorMath", {0: times(body, lit), 1: (13.0, 8.6, 4.3)}, operation="MULTIPLY").outputs[0])         # the column lights the cloud from below
    inside = times(n.mix(value(n, "gold"), (.42, .50, .56, 1), (1.7, 1.36, .92, 1)), M("MULTIPLY", M("ADD", .35, M("MULTIPLY", n.ramp(q, .2, 1.0), .4)), value(n, "inside"))); c = n.mix(n.ramp(q, 1.06, .82), c, inside)
    c = n.mix(n.ramp(up, .30, .02), c, (.034, .041, .049, 1)); c = n.mix(n.ramp(up, .015, -.02), c, (.020, .026, .032, 1))                                   # thick air at the horizon
    lump = M("SUBTRACT", n.noise(P, 1 / 260, 7, .6), .5); a = n.ramp(M("SUBTRACT", M("ADD", M("MULTIPLY", lump, 2.6), value(n, "grow")), M("DIVIDE", r, 2600.0)), 0.0, .5); c = n.mix(M("MULTIPLY", a, value(n, "there")), old, c)             # it gathers in lumps, first round the hole
    murk = plus(n.mix(n.ramp(up, 0.0, .7), (.024, .029, .034, 1), (.012, .015, .018, 1)), times(old, .10)); c = n.mix(n.ramp(M("ADD", value(n, "fog"), M("MULTIPLY", lump, 1.6)), 0.0, .9), c, murk)
    night = n.mix(n.ramp(up, 0.0, .7), (.027, .041, .062, 1), (.009, .014, .027, 1)); c = n.mix(value(n, "night"), c, plus(night, times(old, .16)))
    n.t.links.new(c, bg.inputs["Color"]); n.t.links.new(M("MULTIPLY", value(n, "all"), bright), bg.inputs["Strength"])


def value3(n, c):
    return n("CombineXYZ", {i: v for i, v in enumerate(c)}).outputs[0]


# ---------------------------------------------------------------- the column of light: glowing air, so the castle stands inside of it
WIDE = 1.5                                                                    # the volume is wider than the beam: thin glow at its side


def column(col):
    k = 96; a = np.linspace(0, 2 * np.pi, k, endpoint=False); v = [(math.cos(x), math.sin(x), z) for z in (0, 1) for x in a]; side = [(i, (i + 1) % k, (i + 1) % k + k, i + k) for i in range(k)]
    m, n = material("beam_air"); M = n.math; o = n("SeparateXYZ", {0: n("TexCoord").outputs["Object"]}); w = n("SeparateXYZ", {0: n("NewGeometry").outputs["Position"]}); r = M("MULTIPLY", M("SQRT", M("ADD", M("MULTIPLY", o.outputs[0], o.outputs[0]), M("MULTIPLY", o.outputs[1], o.outputs[1]))), WIDE); z = M("SUBTRACT", w.outputs[2], FOOT[2])
    up = M("SUBTRACT", z, value(n, "climb")); curtain = lambda s, long, d: n.noise(n("CombineXYZ", {0: M("MULTIPLY", o.outputs[0], s), 1: M("MULTIPLY", o.outputs[1], s), 2: M("MULTIPLY", up, long)}).outputs[0], 1.0, d, .6)
    folds = M("ADD", M("MULTIPLY", n.ramp(curtain(5.0, .003, 3), .34, .70), 1.1), M("MULTIPLY", n.ramp(curtain(17.0, .004, 2), .42, .72), .9)); dust = n.noise(n("CombineXYZ", {0: M("DIVIDE", w.outputs[0], 26.0), 1: M("DIVIDE", w.outputs[1], 26.0), 2: M("DIVIDE", M("SUBTRACT", z, M("MULTIPLY", value(n, "rise"), 1.0)), 34.0)}).outputs[0], 1.0, 5, .6)
    core = n.ramp(r, 1.10, .74); prof = M("MULTIPLY", core, M("ADD", .30, M("MULTIPLY", folds, M("ADD", .35, M("MULTIPLY", n.ramp(dust, .35, .7), .65))))); glow = M("MULTIPLY", M("POWER", n.ramp(r, WIDE, .95), 2.0), .16)
    high = M("ADD", .75, M("ADD", M("MULTIPLY", M("EXPONENT", M("DIVIDE", M("SUBTRACT", z, TALL), 70.0)), 1.6), M("MULTIPLY", M("EXPONENT", M("DIVIDE", z, -28.0)), .9))); ends = n.ramp(z, -3.0, 6.0)
    look = (FOOT - np.array(_s["camera"](20)[0], float))[:2]; look /= np.linalg.norm(look); deep = M("ADD", M("MULTIPLY", o.outputs[0], look[0] * WIDE), M("MULTIPLY", o.outputs[1], look[1] * WIDE)); tall = n.ramp(z, 150.0, 80.0)
    high = M("MULTIPLY", high, M("ADD", M("SUBTRACT", 1.0, tall), M("MULTIPLY", tall, M("ADD", .10, M("MULTIPLY", n.ramp(deep, .15, .60), 2.1))))); skirt = M("MULTIPLY", M("MULTIPLY", n.ramp(z, 30.0, -2.0), n.ramp(z, -17.0, -5.0)), M("MULTIPLY", n.ramp(r, WIDE, .7), n.ramp(dust, .40, .72)))
    shine = value(n, "shine"); s = M("ADD", M("MULTIPLY", M("MULTIPLY", M("ADD", prof, glow), high), M("MULTIPLY", ends, shine)), M("MULTIPLY", M("MULTIPLY", skirt, .55), shine)); c = n.mix(n.ramp(r, .25, 1.05), (1.0, .88, .66, 1), (1.0, .66, .30, 1)); c = n.mix(n.ramp(z, TALL - 190, TALL), c, (.92, .96, 1.0, 1))
    n("OutputMaterial", {"Volume": n("AddShader", {0: n("Emission", {"Color": c, "Strength": s}).outputs[0], 1: n("VolumeAbsorption", {"Color": (0, 0, 0, 1), "Density": M("MULTIPLY", M("MULTIPLY", core, ends), value(n, "thick"))}).outputs[0]}).outputs[0]})
    caps = [tuple(range(k))[::-1], tuple(range(k, 2 * k))]; me = bpy.data.meshes.new("beam_air"); me.from_pydata(v, [], side + caps); me.materials.append(m); b = _s["air"] = bpy.data.objects.new("beam_air", me); col.objects.link(b); b.visible_shadow = b.visible_diffuse = False; _s["lamps"] = []
    skip = bpy.data.collections["shore_key_skip"]; skip.objects.link(b); skip.collection_objects[-1].light_linking.link_state = "EXCLUDE"
    for z in (25, 120, 230):                                                  # what the column gives to the rock and the ruin
        d = bpy.data.lights.new("beam_lamp", "POINT"); d.color = (1.0, .84, .60); d.shadow_soft_size = 30; o = bpy.data.objects.new("beam_lamp", d); o.visible_camera = o.visible_glossy = False; col.objects.link(o); o.location = FOOT + (0, 0, z); _s["lamps"].append((o, d))
    d = _s["kick"] = bpy.data.lights.new("beam_kick", "POINT"); d.color = (1.0, .74, .42); d.shadow_soft_size = 9; o = bpy.data.objects.new("beam_kick", d); o.visible_camera = o.visible_glossy = False; col.objects.link(o); o.location = AWAY * 58 + RIGHT * 22 + (0, 0, 62)      # behind the castle: golden edges


def stone_dust(col):
    """clouds of broken masonry round the castle: they hide what is behind and shine where they look up. An object of its own: the column is slow enough"""
    m, n = material("beam_dust"); M = n.math; w = n("SeparateXYZ", {0: n("NewGeometry").outputs["Position"]}); x, y, z = w.outputs; far = lambda cx, cy: M("SQRT", M("ADD", M("POWER", M("SUBTRACT", x, cx), 2.0), M("POWER", M("SUBTRACT", y, cy), 2.0)))
    puff = lambda dz, d: n.ramp(n.noise(n("CombineXYZ", {0: x, 1: y, 2: M("MULTIPLY", M("ADD", M("SUBTRACT", z, value(n, "boil" + str(d))), dz), .84)}).outputs[0], 1 / 21, d, .6), .50, .63); here = puff(0.0, 5); top = value(n, "top")
    s = M("MULTIPLY", M("MULTIPLY", M("MULTIPLY", here, n.ramp(far(0, 0), 66.0, 14.0)), M("MULTIPLY", n.ramp(z, top, M("MULTIPLY", top, .15)), n.ramp(z, -25.0, -5.0))), value(n, "stone"))
    axis = FOOT + RIGHT * -14; inside = n.ramp(far(axis[0], axis[1]), 92.0, 60.0); face = M("MULTIPLY", M("ADD", .03, M("MULTIPLY", n.ramp(M("SUBTRACT", here, puff(8.0, 2)), -.35, .55), .62)), M("ADD", .02, M("MULTIPLY", inside, value(n, "dustlit"))))
    n("OutputMaterial", {"Volume": n("AddShader", {0: n("Emission", {"Color": (1.0, .73, .46, 1), "Strength": M("MULTIPLY", s, face)}).outputs[0], 1: n("VolumeAbsorption", {"Color": (0, 0, 0, 1), "Density": s}).outputs[0]}).outputs[0]})
    k = 48; v = [(66 * math.cos(2 * math.pi * i / k), 66 * math.sin(2 * math.pi * i / k), z) for z in (-25, 158) for i in range(k)]; me = bpy.data.meshes.new("beam_dust"); me.from_pydata(v, [], [(i, (i + 1) % k, (i + 1) % k + k, i + k) for i in range(k)] + [tuple(range(k))[::-1], tuple(range(k, 2 * k))])
    me.materials.append(m); o = _s["dust"] = bpy.data.objects.new("beam_dust", me); col.objects.link(o); o.visible_shadow = o.visible_diffuse = False


def spark_mesh(col):
    N = len(sparks(20)[1]); me = bpy.data.meshes.new("sparks"); me.from_pydata([(0, 0, 0)] * 4 * N, [], [tuple(range(4 * i, 4 * i + 4)) for i in range(N)]); uv = me.uv_layers.new()
    uv.data.foreach_set("uv", np.tile(np.array([-1, -1, 1, -1, 1, 1, -1, 1], np.float32), N)); m, n = material("spark"); p = n("SeparateXYZ", {0: n("UVMap").outputs[0]})
    r = n.math("SQRT", n.math("ADD", n.math("MULTIPLY", p.outputs[0], p.outputs[0]), n.math("MULTIPLY", p.outputs[1], p.outputs[1]))); soft = n.ramp(r, 1.0, 0.0)
    s = n.math("ADD", n.math("MULTIPLY", n.math("POWER", soft, 3.4), 1.3), n.math("MULTIPLY", n.ramp(r, .24, .05), 7.0)); n("OutputMaterial", {"Surface": n("AddShader", {0: n("Emission", {"Color": (1.0, .80, .50, 1), "Strength": n.math("MULTIPLY", s, value(n, "spark"))}).outputs[0], 1: n("BsdfTransparent").outputs[0]}).outputs[0]})
    me.materials.append(m); o = bpy.data.objects.new("sparks", me); col.objects.link(o); o.visible_shadow = o.visible_diffuse = o.visible_glossy = False; _s["sparks"] = me


# ---------------------------------------------------------------- module
def build(col, shot):
    _s.clear(); bpy.context.scene.cycles.transparent_max_bounces = 96; bpy.context.scene.cycles.volume_biased = True
    _s["camera"] = shots.camera("end"); sky(); column(col); stone_dust(col); spark_mesh(col); _s["sun"] = [(bpy.data.objects[k].data, bpy.data.objects[k].data.energy) for k in ("shore_key", "shore_glint")]
    _s["cold"] = env.sun(col, "beam_cold", (.25, -.85, .45), (.62, .78, 1.0), 0.0, 60).data; ruin_start(1.7)


def ruin_start(size, near=None, solid=None):
    c = _s["ruin"] = dust.Crumble(size, 3, near, solid); q = c.rand; P = c.center; h = np.clip(P[:, 2] / 75, -.2, 1); lump = np.argsort(np.argsort(env.fbm(*(P / 19).T, 4, 9))) / len(P)
    near = lambda x, y: np.hypot(P[:, 0] - x, P[:, 1] - y); _s["roof"] = (near(0, 0) < 8.8) & (P[:, 2] > 73.6); _s["cage"] = (near(-13.7, -19.8) < 6.5) & (P[:, 2] > 65)
    _s["start"] = 26.0 - 1.2 * h + 13.0 * (.30 * q[:, 0] + .70 * lump) + 2.5 * (_s["roof"] | _s["cage"]); _s["axis"] = (q[:, :3] - .5) * 2; _s["still"] = None; _s["keep"] = 1.0
    near3 = lambda c: np.linalg.norm(P - c, axis=1); free = ~(_s["roof"] | _s["cage"]); rng = np.random.default_rng(8); _s["blocks"] = []      # great pieces of masonry which fly up whole: (shards, middle, second, rise, drift, turn)
    for k, at in enumerate(rng.choice(np.flatnonzero(free & (P[:, 2] > 2) & (np.hypot(P[:, 0], P[:, 1]) < 60)), 17, False)):
        part = free & (near3(P[at]) < 4.2 + 3.8 * rng.random()); free &= ~part; rise, drift, turn = 5 + 5 * rng.random(), rng.normal(0, 1.6, 2), rng.normal(0, .16, 3); i = np.flatnonzero(part); own = np.stack([near3(P[j])[i] for j in rng.choice(i, min(3, len(i)), False)]).argmin(0)
        for j in range(3):                      # it breaks in three, so that no ring of a tower stays whole
            piece = np.zeros(len(P), bool); piece[i[own == j]] = True
            if piece.sum() > 3: _s["blocks"].append((piece, P[piece].mean(0), 20.4 + .62 * k + .35 * j, rise * (1 - .07 * j), drift + rng.normal(0, .7, 2), turn + rng.normal(0, .14, 3)))
    _s["bird"] = q[:, 3] < 260 / len(q); _s["start"][_s["bird"]] = 19.5 + 5.5 * q[_s["bird"], 1]
    _s["loose"] = np.ones(len(q), np.float32)
    for part, *_r in _s["blocks"]:
        _s["loose"][part] = 0; _s["bird"] &= ~part


def ruin(t, flake=2.4):
    """the roof of the keep and the hanging chamber fly up in one piece, some big flakes too; the rest gets hole after hole, first at the top: a shard comes loose, rises and is gone"""
    c = _s["ruin"]; q = c.rand; bird = _s["bird"]; u = np.maximum(t - _s["start"], 0); up = lambda *k: float(np.interp(t, *zip(*k)))
    a, ra = dust.body(c.center, _s["roof"], (0, 0, 80), (0, 0, up((19.4, 0), (20, 5), (20.8, 6.5), (21.4, 11), (22, 20), (22.7, 33), (24.6, 46), (26.2, 57), (34, 110))), np.array((.6, -.35, .5)) * up((19.4, 0), (22, .10), (34, .9)))
    b, rb = dust.body(c.center, _s["cage"], (-13.7, -19.8, 77), (0, up((20.4, 0), (22.6, 11), (24.6, 24), (34, 50)), up((19.4, 0), (20, 3), (24.6, 17), (26.2, 22), (34, 52))), np.array((-.4, .5, .6)) * up((20, 0), (22.6, .35), (24, .6), (34, 1.4)))
    for part, mid, at, rise, drift, turn in _s["blocks"]:
        w = max(t - at, 0); o, r = dust.body(c.center, part, mid, (*(drift * w), rise * w ** 1.35), turn * w); a += o; ra += r
    life = np.where(bird, 5.5, 1.1 + 1.1 * q[:, 1]); size = np.clip(1.15 - u / life, 0, 1) ** .6 * np.where(bird & (u > 0), flake, 1) * _s["keep"]; move = np.stack([_s["axis"][:, 0] * u, _s["axis"][:, 1] * u, u ** 1.4 * (.6 + 1.5 * q[:, 2])], 1)
    move[bird] = np.stack([_s["axis"][bird, 0] * 14 * u[bird], _s["axis"][bird, 1] * 14 * u[bird], (14 + 16 * q[bird, 2]) * u[bird]], 1); keep = np.broadcast_to(_s["keep"], size.shape)
    for part, _, at, *_r in _s["blocks"]:
        w = max(t - at, 0); move[part] = 0; size[part] = np.clip((11 - w) / 3, 0, 1) * keep[part]
    return c.pose(a + b + move + (_s["lift"](t) if "lift" in _s else 0), ra + rb + _s["axis"] * (np.where(bird, 2.2, .8) * u * _s["loose"])[:, None], size)


def update(t):
    R, side, light = beam(t); up = np.array([0, 0, 1.0]); on = float(smooth(8.35, 9.7, t)); night = float(smooth(47.5, 48.7, t)); end = float(smooth(49.4, 48.5, t)); eye = np.array(_s["camera"](t)[0], float); T = lambda *k: float(np.interp(t, *zip(*k)))
    for k, v in dict(eyex=eye[0], eyey=eye[1], eyez=eye[2], drift=math.radians(-.45 * (t - 25)), grow=-1.6 + 3.4 * on ** .6, there=float(smooth(8.3, 9.9, t)) ** .7, night=night, all=max(end, .001), lit=light * (R / 72) ** .8, gold=min(light, 1), rim=.75 + .9 * light, inside=.75 + 1.1 * light * (R / 72) ** .5,
                     wide=max(38.0, R * 1.02) * (1 - .95 * float(smooth(45.4, 47.3, t))), fog=T((45.4, -1.0), (46.2, .0), (47, .6), (47.8, 1.6)), climb=60.0 * (t - 13), rise=16.0 * t, boil5=6.0 * t, boil2=6.0 * t, top=T((19.6, 23), (22, 73), (27, 158)), stone=.12 * T((19.6, 0), (22, .55), (25, 1), (36, 1), (40.5, 0)), dustlit=light, shine=.62 * light / R, thick=.22 * min(light, 1) / R).items(): _s[k].default_value = v
    _s["dust"].hide_render = not 19.6 < t < 40.5; o = _s["air"]; o.hide_render = light <= 0; o.location = FOOT + RIGHT * side - (0, 0, 18); o.scale = (R * WIDE, R * WIDE, TALL + 18)
    for o, d in _s["lamps"]:
        d.energy = 1.1e5 * light; d.shadow_soft_size = max(3, .42 * R)
    _s["kick"].energy = 7e5 * light * R / 72
    for d, e in _s["sun"]:
        d.energy = e * (1 - .45 * on + .5 * float(smooth(19, 25, t)) * light) * (1 - .97 * night) * end
    _s["cold"].energy = .55 * on * (1 - .9 * night) * end
    P, s = sparks(t); to = eye - P; to /= np.linalg.norm(to, axis=1, keepdims=True); r = np.cross(up, to); r /= np.linalg.norm(r, axis=1, keepdims=True); v = np.cross(to, r); s = 5.0 * s[:, None]
    _s["sparks"].vertices.foreach_set("co", np.stack([P - r * s - v * s * 2.6, P + r * s - v * s * 2.6, P + r * s + v * s * 2.6, P - r * s + v * s * 2.6], 1).astype(np.float32).ravel()); _s["sparks"].update(); _s["spark"].default_value = float(np.interp(t, (38, 39.2, 41.5, 43), (1, .3, .35, .9)))
    part = (t > 19.3) + (t > 38.5)                   # 0 whole, 1 the shards move, 2 they are hidden
    if part == 1 or part != _s["still"]:
        ruin(t); _s["still"] = part
    _s["ruin"].object.hide_render = t > 38.5
