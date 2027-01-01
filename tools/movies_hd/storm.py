"""The storm of the TYK movie: pair (towers against the storm, two flashes and a bolt), vortex (a ceiling of real photographed cloud wound round an eye that opens and shows
the second castle), inverted (torn clouds round the second castle, a white flash). build(col, shot), update(t). `python storm.py` checks the flashes."""
import math, os, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
EYE = np.array([8.5, -13.5, 191.0])       # centre of the hole, found on the game frames: the same point from 14 s to 24 s


# measured on the frames: second of the first value, then 15 values a second, 1 = the brightest
FLASH = [(6.0, 1, 1, .9, .9, .95, .9, .35, .9, .7, .15), (21.47, 1, .95, .85, .55, .22), (22.13, .6, .7, .3), (22.47, .2, .13, .09, .04), (23.47, .5, .85, .72, .47, .2),
         (30.87, *[1] * 11, .9, .8, .7, .45, .32, .16, .08, .03), (33.27, 1, .75, .55, .42, .28, .17, .13, .09, .06, .03)]


def flash(t):
    return max(float(np.interp(t, a + np.arange(-1, len(v) + 1) / 15, (0, *v, 0))) for a, *v in FLASH)


if __name__ == "__main__":
    assert flash(6.0) == 1 and flash(8) == 0 and flash(31.2) == 1 and all(0 <= flash(t) <= 1 for t in np.arange(4, 37, .03)); print("storm ok"); sys.exit()

import bpy
from mathutils import Matrix, Vector
import env, land, shots
from vortex import EYE_OPEN as OPEN
from env import Nodes, material, smooth
_s = {}


def value(n, k, v=0.0):
    o = n("Value").outputs[0]; o.default_value = v; _s[k] = o; return o


# ---------------------------------------------------------------- vortex: the walls of the eye are thin sheets of cloud one over another, so they slide against each other when the camera climbs
# height over the first sheet (m), size of its hole against the measured one, brightness, turn of the photo
SHEETS = [(0, 1.42, 1.0, 0.0), (5, 1.27, .72, .9), (11, 1.14, .56, 2.1), (18, 1.05, .44, 3.3), (27, 1.03, .34, 4.6)]
RIGHT, UP = np.array([.57, .82]), np.array([.81, -.56])                       # right and up of the picture


def sheet(col, i, high, wide, light, turn):
    m, n = material(f"storm_sheet{i}"); M = n.math; p = n("SeparateXYZ", {0: n("NewGeometry").outputs["Position"]}); x, y = M("SUBTRACT", p.outputs[0], EYE[0]), M("SUBTRACT", p.outputs[1], EYE[1]); r = M("SQRT", M("ADD", M("MULTIPLY", x, x), M("MULTIPLY", y, y)))
    # the noise of the edge turns with the cloud
    a = value(n, f"turn{i}"); v = n("VectorRotate", {"Vector": n("CombineXYZ", {0: x, 1: y, 2: i * 40.0}).outputs[0], "Angle": a}, rotation_type="Z_AXIS").outputs[0]; big, small = (M("SUBTRACT", n.noise(v, f, d, .6), .5) for f, d in ((1 / 21, 5), (1 / 6, 5)))
    c = land.swirl(n, M("ADD", x, M("MULTIPLY", big, 9.0)), M("ADD", y, M("MULTIPLY", small, 7.0)), "overcast" if i % 2 else "kloppenheim", 1.05, 62.0, M("ADD", a, turn), 2.1, (.84, .96, 1.12), .35)
    R = M("MULTIPLY", value(n, f"hole{i}"), wide); q = M("DIVIDE", M("ADD", r, M("ADD", M("MULTIPLY", big, M("MULTIPLY", R, 1.5)), M("MULTIPLY", M("ADD", small, M("MULTIPLY", M("SUBTRACT", n.noise(v, 1 / 11, 4, .6), .5), 1.3)), M("MULTIPLY", R, .62)))), M("ADD", R, .01)); cover = n.ramp(q, .84, 1.16)
    if i in (0, 2): cover = M("MAXIMUM", cover, M("MULTIPLY", M("MULTIPLY", n.ramp(n.noise(v, 1 / 8, 6, .62), .50, .66), n.ramp(q, .15, .75)), value(n, f"strand{i}")))          # torn strands reach across the hole
    side = M("ADD", .5, M("MULTIPLY", M("DIVIDE", M("ADD", M("MULTIPLY", x, RIGHT[0]), M("MULTIPLY", y, RIGHT[1])), M("ADD", r, .5)), .5)); near = M("MULTIPLY", n.ramp(q, 2.3, .95), n.ramp(M("ADD", small, M("MULTIPLY", side, .55)), .02, .62)); right = M("MULTIPLY", n.ramp(side, .40, .92), 1.8)      # torn silver lining, most at the right; the flash is only there
    f = value(n, f"flash{i}"); c = n("VectorMath", {0: c, "Scale": M("MULTIPLY", light, M("ADD", M("ADD", .42, M("MULTIPLY", n.ramp(r, 25.0, 170.0), .75)), M("MULTIPLY", f, right)))}, operation="SCALE").outputs[0]
    rim = n("VectorMath", {0: (.50, .60, .74), "Scale": M("MULTIPLY", M("MULTIPLY", near, light), M("ADD", .30, M("MULTIPLY", M("MULTIPLY", f, right), 2.0)))}, operation="SCALE").outputs[0]; c = n("VectorMath", {0: c, 1: rim}).outputs[0]
    c = n.mix(n.ramp(r, 330.0, 1500.0), c, (.030, .036, .043, 1)); n("OutputMaterial", {"Surface": n("MixShader", {0: cover, 1: n("BsdfTransparent").outputs[0], 2: n("Emission", {"Color": c}).outputs[0]}).outputs[0]})
    o = env.mesh_obj(col, f"storm_sheet{i}", [(EYE[0] + a * 4000, EYE[1] + b * 4000, EYE[2] + high) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))], [(0, 1, 2, 3)], m); o.visible_shadow = o.visible_diffuse = o.visible_glossy = False


def vortex(col):
    w = bpy.data.worlds.new("night"); bpy.context.scene.world = w; w.use_nodes = True; n = Nodes(w.node_tree)
    n("OutputWorld", {"Surface": n("Background", {"Color": n.mix(n("LightPath").outputs["Is Camera Ray"], (.040, .050, .064, 1), (.0012, .0018, .0032, 1)), "Strength": value(n, "dim", 1.0)}).outputs[0]})
    for i, k in enumerate(SHEETS): sheet(col, i, *k)
    bpy.context.scene.cycles.transparent_max_bounces = 32
    o = env.sun(col, "castle_light", (0, 0, 1), (.66, .76, 1.0), 1.0, 3.0); _s["moon"] = o; c = bpy.data.collections["castle"]
    o.light_linking.receiver_collection = bpy.data.collections.new("sees_moon"); o.light_linking.receiver_collection.children.link(c)
    o.light_linking.blocker_collection = bpy.data.collections.new("stops_moon"); o.light_linking.blocker_collection.children.link(c)
    _s["low"] = land.key(col, "storm_key", 5.0, az=-98, el=7)                  # what is left of the evening light, on the towers of the first castle


# ---------------------------------------------------------------- pair
BOLTS = {6.0: [(66, 178), (62, 200), (66, 218), (66, 244)], 6.0667: [(68, 172), (66, 190), (62, 203), (66, 222), (67, 244)], 6.1333: [(70, 184), (68, 197), (76, 214), (80, 244)],
         6.2: [(56, 172), (46, 185), (54, 199), (66, 204), (68, 224), (54, 231), (70, 244)]}                  # in the pixels of the game frame


def bolts(col, at):
    """thin branched lines far away; each one is seen for two frames"""
    eye, look, up, f = at(6.0); right = np.cross(look, up); k = math.tan(math.radians(f) / 2) / 160; rng = np.random.default_rng(4); far = 2500.0
    m, n = material("bolt"); n("OutputMaterial", {"Surface": n("Emission", {"Color": (.80, .80, 1.0, 1), "Strength": 60.0}).outputs[0]}); _s["bolts"] = {}
    for t, line in BOLTS.items():
        def path(P, wild):
            P = np.array(P, float)
            for _ in range(5):            # broken lines: the middle of every piece jumps to the side
                mid = (P[1:] + P[:-1]) / 2; q = P[1:] - P[:-1]; mid += np.stack([-q[:, 1], q[:, 0]], 1) * rng.normal(0, wild, (len(q), 1)); P = np.insert(P, np.arange(1, len(P)), mid, 0)
            return P
        trunk = path(line, .10); lines = [(trunk, 1.0)]
        for i in rng.choice(np.arange(20, len(trunk) - 20), 5, replace=False):
            d = rng.uniform(-1, 1), rng.uniform(.5, 1.1); g = rng.uniform(9, 26); lines.append((path([trunk[i], trunk[i] + np.array(d) * g * .5, trunk[i] + np.array(d) * g * (1, .9)], .16), .38))
        c = bpy.data.curves.new("bolt", "CURVE"); c.dimensions = "3D"; c.bevel_depth = far * k * .42; c.bevel_resolution = 1; c.materials.append(m)
        for P, thick in lines:
            s = c.splines.new("POLY"); s.points.add(len(P) - 1)
            for q, (x, y), u in zip(s.points, P, np.linspace(1, .25 if thick < 1 else .8, len(P))):
                q.co = (*(np.array(eye) + far * (np.array(look) + right * (x - 160) * k + np.array(up) * (120 - y) * k)), 1); q.radius = thick * u
        o = bpy.data.objects.new("bolt", c); col.objects.link(o); o.visible_shadow = False; _s["bolts"][t] = o


def degrees(n, ray, mid):
    """azimuth from the middle (plus = left) and elevation of a direction"""
    e = n("SeparateXYZ", {0: n("VectorRotate", {"Vector": n("VectorMath", {0: ray}, operation="NORMALIZE").outputs[0], "Angle": math.radians(-mid)}, rotation_type="Z_AXIS").outputs[0]})
    return n.math("DEGREES", n.math("ARCTAN2", e.outputs[1], e.outputs[0])), n.math("DEGREES", n.math("ARCSINE", e.outputs[2]))


def pair(col):
    """the sky of the lake shot; the flash lights the clouds from inside, most round the bolt"""
    _s["sky"] = land.sky("overcast", -62, 168, .55, contrast=2.1, tint=(.90, .98, 1.10), low=(.040, .049, .058)); w = bpy.context.scene.world; n = Nodes.__new__(Nodes); n.t = w.node_tree; bg = next(x for x in n.t.nodes if x.type == "BACKGROUND"); c = bg.inputs["Color"].links[0].from_socket
    M = n.math; az, el = degrees(n, n("TexCoord").outputs["Generated"], 126.6); far = M("ADD", M("POWER", M("DIVIDE", M("SUBTRACT", az, 11.6), 17.0), 2.0), M("POWER", M("DIVIDE", M("SUBTRACT", el, 6.0), 15.0), 2.0)); f = value(n, "flash")
    lit = n("VectorMath", {0: c, "Scale": M("ADD", 1.0, M("MULTIPLY", f, M("ADD", 2.2, M("DIVIDE", 22.0, M("ADD", 1.0, far)))))}, operation="SCALE").outputs[0]; near = M("EXPONENT", M("MULTIPLY", M("POWER", M("DIVIDE", M("SUBTRACT", az, 11.6), 3.4), 2.0), -1.0))
    c = n("VectorMath", {0: lit, 1: n("VectorMath", {0: (.20, .27, .60), "Scale": M("MULTIPLY", M("MULTIPLY", near, n.ramp(el, 22.0, 6.0)), value(n, "bolt"))}, operation="SCALE").outputs[0]}).outputs[0]; n.t.links.new(c, bg.inputs["Color"])
    _s["sun"] = env.sun(col, "storm_sun", (-.47, -.83, .25), (.74, .82, 1.0), 0.0, .6); _s["low"] = land.key(col, "storm_key", 7.0, az=-98); env.sun(col, "storm_fill", (.5, -.8, .3), (.62, .76, 1.0), .22, 40); bolts(col, shots.camera("pair"))


# ---------------------------------------------------------------- inverted
def inverted(col):
    """the night over the storm: a torn belt of photographed cloud round the second castle, moonlight from behind"""
    w = bpy.data.worlds.new("storm"); bpy.context.scene.world = w; w.use_nodes = True; n = Nodes(w.node_tree); M = n.math; ray = n("TexCoord").outputs["Generated"]; az, el = degrees(n, ray, -155.0)
    big, small = (M("SUBTRACT", n.noise(ray, f, d, .6), .5) for f, d in ((2.3, 5), (8.0, 6))); rag = M("ADD", M("MULTIPLY", big, 78.0), M("MULTIPLY", small, 34.0)); cover = M("MINIMUM", n.ramp(M("ADD", M("ADD", el, 6.0), rag), -4.0, 14.0), n.ramp(M("ADD", M("SUBTRACT", 40.0, el), rag), -4.0, 14.0))
    v = n("VectorRotate", {"Vector": n("VectorMath", {0: ray, 1: n("CombineXYZ", {2: .62}).outputs[0]}).outputs[0], "Angle": value(n, "turn")}, rotation_type="Z_AXIS").outputs[0]; t = n("TexEnvironment", {"Vector": v}); t.image = bpy.data.images.load(os.path.join(env.CACHE, f"film_kloppenheim{'' if os.environ.get('FINAL') == '1' else '_m'}.exr"), check_existing=True)
    g = n("RGBToBW", {0: t.outputs[0]}).outputs[0]; e = n("SeparateXYZ", {0: n.mix(.4, n("CombineXYZ", {0: g, 1: g, 2: g}).outputs[0], t.outputs[0])}); f = value(n, "flash"); edge = M("MULTIPLY", M("MULTIPLY", cover, M("SUBTRACT", 1.0, cover)), 4.0)
    # brown and violet like the storm before it: a blue night here reads as a clear sky
    c = n("CombineXYZ", {i: M("MULTIPLY", M("POWER", M("MULTIPLY", e.outputs[i], 10.0), 1.9), .13 * k) for i, k in enumerate((1.22, .90, .92))}).outputs[0]; c = n("VectorMath", {0: c, "Scale": M("MULTIPLY", M("ADD", 1.0, M("MULTIPLY", edge, 1.1)), M("ADD", 1.0, M("MULTIPLY", f, 11.0)))}, operation="SCALE").outputs[0]
    c = n.mix(cover, (.0026, .0017, .0019, 1), c); n("OutputWorld", {"Surface": n("Background", {"Color": c, "Strength": n("Mix", {0: n("LightPath").outputs["Is Camera Ray"], 2: value(n, "dim"), 3: 1.0}).outputs[0]}).outputs[0]})
    _s["sun"] = env.sun(col, "storm_sun", (.66, -.70, -.10), (.86, .78, 1.0), 1.0, .6); look = np.array(shots.camera("inverted")(31.0)[1]); env.sun(col, "storm_front", tuple(np.cross((0, 0, 1), look) * .6 - look), (.78, .66, .86), 1.7, 70.0)
    for k, z in ((-.55, 0), (.55, 0), (0, -.7), (0, .8)): env.sun(col, "storm_rim", tuple(look + np.cross((0, 0, 1), look) * k + np.array((0, 0, z))), (.82, .70, 1.0), 3.2, 12.0)          # a cold line on both edges against the black hole


# ---------------------------------------------------------------- module
def build(col, shot):
    _s.clear(); _s["shot"] = shot; {"pair": pair, "vortex": vortex, "inverted": inverted}[shot](col)


def update(t):
    f = flash(t)
    if _s["shot"] == "vortex":
        r = float(np.interp(t, OPEN[:, 0], OPEN[:, 1])); second = t > 16.4
        for i in range(len(SHEETS)): _s[f"hole{i}"].default_value = r; _s[f"flash{i}"].default_value = f; _s[f"turn{i}"].default_value = -math.radians((1.9 + .55 * i) * (t - 7))      # the higher, the faster
        c2 = bpy.data.objects["castle2"]; c2.hide_render = not second; base = _s.setdefault("castle2", c2.matrix_world.copy()); far = 1.3 * (1 - float(smooth(16.4, 17.7, t)))       # the second castle comes out of the dark behind the hole, it does not pop up in it
        c2.matrix_world = Matrix.Translation((base @ Vector((0, 0, 40)) - Vector(shots.camera("vortex")(t)[0])) * far) @ base
        for i in (0, 2): _s[f"strand{i}"].default_value = .85 * (1 - float(smooth(14.5, 17, t)))
        _s["moon"].rotation_euler = Vector((-.42, -.56, .72) if second else (.42, .82, .12)).to_track_quat("-Z", "Y").to_euler()
        _s["moon"].data.energy = 3.0 * float(smooth(16.8, 20, t)) * (1 + 8 * f) if second else 1.6 + 16 * f; _s["dim"].default_value = 1 + 6 * f; _s["low"].data.energy = 0 if second else 6.0
        return
    if _s["shot"] == "pair":
        _s["sky"](t); near = {k: abs(t - k) < .034 for k in _s["bolts"]}; _s["bolt"].default_value = 1.6 * any(near.values())
        for k, o in _s["bolts"].items(): o.hide_render = not near[k]
        _s["sun"].data.energy = 22 * f
    else:
        _s["turn"].default_value = 1.2 + math.radians(.35 * (t - 25)); _s["sun"].data.energy = 1.7 + 20 * f; _s["dim"].default_value = 2.6 / (1 + 3 * f)
    _s["flash"].default_value = f
