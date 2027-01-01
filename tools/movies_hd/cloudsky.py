"""Module for scene.py (--mods shore,cloudsky, shot lakeT; --mods storm,cloudsky, shot pair: the same cloud seen from near the towers): the storm that winds up into a vortex over the castle, its lightning and the sky behind.
The cloud grids come from skysim.py (tmp/skyclouds/d00048.npz, the fluid on top of the shape of cloudwp.py), the place, the colours and the times of the lightning from vortex.py. shore.py stays as it
is: it also makes lakeA and end.
The cloud glows and hides what is behind it. Its light (the dim sky, the two strongest flashes, with their shadows) is worked out in cloudwp.py and put
together in the material, not by lamps: thick cloud lit by a lamp in Cycles comes out as one flat colour. The glow is real light in the scene: it is in
the lake. Each bolt has a lamp too, for the castle and the water."""
import glob, math, os
import bpy
import numpy as np
from mathutils import Matrix, Vector
import shots, storm, vortex
from env import Nodes, material

SRC = os.path.join(os.path.dirname(os.path.abspath(__file__)), "tmp", "skyclouds")
LAND = .6                                        # how much of the old sky of shore.py lights the castle, the cliffs and the mist under the storm
LAMP = 4e6                                       # watts of the lamp at a full flash: some hundreds of metres from the castle
MID = 2.0                                        # the grids are in the frame of the camera at this time
INTRA = (.66, .62, 1.0)      # the light of the channel inside the cloud: violet white
WHITE = (.62, .50, .66)      # pale violet-pink
_s = {}


def build(col, shot):
    assert shot in ("lakeT", "pair"), shot; _s["shot"] = shot
    eye, look = shots.camera("lakeT")(MID)[:2]; f = np.array(look[:2], float); f /= np.linalg.norm(f); f = (float(f[0]), float(f[1])); r = (f[1], -f[0])      # from the lake camera for both shots: the cloud stays in one place of the world
    place = Matrix(((r[0], f[0], 0, float(eye[0])), (r[1], f[1], 0, float(eye[1])), (0, 0, 1, 0), (0, 0, 0, 1)))      # view frame -> world
    m, n = material("storm"); grid = lambda name: n("Attribute", attribute_name=name).outputs["Fac"]
    d, sun, tone = (grid(k) for k in ("density", "sun_t", "tone"))
    vec = lambda v, k, op="SCALE": n("VectorMath", {0: v, "Scale": k} if op == "SCALE" else {0: v, 1: k}, operation=op).outputs[0]
    pos = n("NewGeometry").outputs["Position"]
    away = lambda p: n("VectorMath", {0: pos, 1: p}, operation="DISTANCE").outputs["Value"]
    mul = lambda a, b: n.math("MULTIPLY", a, b); add = lambda a, b: n.math("ADD", a, b)
    squared = mul(tone, tone)
    y = n("VectorMath", {0: vec(pos, (float(eye[0]), float(eye[1]), 0), "SUBTRACT"), 1: (f[0], f[1], 0)}, operation="DOT_PRODUCT").outputs["Value"]      # metres forward
    c = vec(vortex.AMB, mul(add(.35, mul(.65, sun)), add(.2, mul(1.6, squared))))       # between flashes: light ridges, dark grooves
    _s["flash"] = []
    for slot in range(2):                                  # the two strongest flashes: each lights the cloud that it can reach
        at, power, size = n("CombineXYZ"), n("Value"), n("Value"); power.outputs[0].default_value = 0.0; size.outputs[0].default_value = 1.0
        _s["flash"].append((at, power, size))
        q = n.math("DIVIDE", away(at.outputs[0]), size.outputs[0])
        lit = n.math("DIVIDE", mul(power.outputs[0], grid(f"flash{slot}_t")), add(1.0, mul(q, q)))
        c = vec(c, vec(vortex.FLASH, mul(lit, add(.1, mul(1.2, squared)))), "ADD")
    intra = n("Value"); intra.outputs[0].default_value = 0.0; _s["intra"] = intra      # lightning inside the cloud: its light with its shadows is a grid
    c = vec(c, vec(INTRA, mul(mul(intra.outputs[0], grid("flash2_t")), add(.15, mul(1.4, squared)))), "ADD")
    c = n.mix(mul(n.ramp(y, 1300.0, 2300.0), .75), c, (*vortex.FAR, 1))
    white = n("Value"); white.outputs[0].default_value = 0.0; _s["white"] = [white]      # sheet flash of pair: in the original the whole sky goes white-pink
    if shot == "pair":
        c = vec(c, (.74, .90, 1.04), "MULTIPLY")      # near the towers the same cloud comes out orange beside the lake shot
    c = vec(c, vec(WHITE, mul(white.outputs[0], add(.25, mul(2.0, squared)))), "ADD")
    sig = mul(d, vortex.THICK)
    glow = n("Emission", {"Color": c, "Strength": mul(sig, vortex.GAIN)}).outputs[0]
    hide = n("VolumeAbsorption", {"Color": (0, 0, 0, 1), "Density": sig}).outputs[0]
    n("OutputMaterial", {"Volume": n("AddShader", {0: glow, 1: hide}).outputs[0]})
    v = bpy.data.volumes.new("storm"); v.materials.append(m); o = bpy.data.objects.new("storm", v); col.objects.link(o); o.matrix_world = place
    o.visible_diffuse = o.visible_shadow = o.visible_volume_scatter = False   # seen and mirrored in the lake, but no shade on the land: a closed ceiling leaves the castle black
    _s.update(v=v, place=place)
    _s["z"] = float(eye[2]); sky(r, f); lightning(col, place); _s["crawl"] = crawl(col, place, "crawl")
    cy = bpy.context.scene.cycles; cy.volume_biased, cy.volume_step_rate, cy.volume_max_steps = True, 2.0, 512
    cy.denoising_input_passes = "RGB"                      # with albedo and normal the denoiser wipes the cloud flat


def lightning(col, place):
    _s["bolts"] = []
    for k in range(2):
        c = bpy.data.curves.new(f"bolt{k}", "CURVE"); c.dimensions = "3D"; c.bevel_depth = 1.0; c.bevel_resolution = 1
        m, n = material(f"bolt{k}"); e = n("Emission", {"Color": (.75, .80, 1.0, 1), "Strength": 0.0}); n("OutputMaterial", {"Surface": e.outputs[0]}); c.materials.append(m)
        o = bpy.data.objects.new(f"bolt{k}", c); col.objects.link(o); o.matrix_world = place; o.visible_shadow = False
        l = bpy.data.lights.new(f"flash{k}", "POINT"); l.color = (.7, .75, 1.0); l.shadow_soft_size = 4.0; l.energy = 0.0
        lo = bpy.data.objects.new(f"flash{k}", l); col.objects.link(lo); _s["bolts"].append((o, e, lo))
        lo.visible_glossy = lo.visible_volume_scatter = False      # a lamp in the mist or in the lake shows as a ball of light


def crawl(col, matrix, name):
    """the channel of a lightning inside the cloud: a thin glowing line that the cloud half hides"""
    c = bpy.data.curves.new(name, "CURVE"); c.dimensions = "3D"; c.bevel_depth = 1.0; c.bevel_resolution = 1
    m, n = material(name); e = n("Emission", {"Color": (*INTRA, 1), "Strength": 0.0}); n("OutputMaterial", {"Surface": e.outputs[0]}); c.materials.append(m)
    o = bpy.data.objects.new(name, c); col.objects.link(o); o.matrix_world = matrix
    o.visible_shadow = o.visible_diffuse = o.visible_volume_scatter = False
    return o, e


def creep(o, e, events, t, radius, strength):
    """draw the brightest channel of this moment: forks between its points, the same ones as long as it flickers"""
    i, points, _ = vortex.intra(t, events)
    o.hide_render = i < .05; e.inputs["Strength"].default_value = strength * i
    if not o.hide_render:
        o.data.splines.clear(); rng = np.random.default_rng(int(abs(float(points[0][0])) * 10))
        def line(a, b, r0, r1, levels, rough):
            pts = vortex.fork(np.array(a, float), np.array(b, float), rng, levels, rough); s = o.data.splines.new("POLY"); s.points.add(len(pts) - 1)
            for k, p in enumerate(pts):
                s.points[k].co = (*p, 1); s.points[k].radius = radius * (r0 + (r1 - r0) * k / (len(pts) - 1))
        for a, b in zip(points, points[1:]):
            line(a, b, 1.0, .8, 3, .14)
        for k in rng.integers(1, len(points) - 1, 3):
            line(points[k], points[k] + rng.normal(size=3) * np.linalg.norm(points[-1] - points[0]) * (.16, .16, .08), .5, .1, 3, .2)


def strike(curve, a, b, seed):
    curve.splines.clear()
    for pts, r0, r1 in vortex.bolt(a, b, seed):
        s = curve.splines.new("POLY"); s.points.add(len(pts) - 1)
        for k, p in enumerate(pts):
            s.points[k].co = (*p, 1); s.points[k].radius = r0 + (r1 - r0) * k / (len(pts) - 1)


def update(t):
    if _s["shot"] == "lakeT":
        cam = bpy.context.scene.camera.data              # after aim() of scene.py: a wider view, moved up
        cam.angle = 2 * math.atan(math.tan(math.radians(shots.camera("lakeT")(t)[3]) / 2) * .75 * vortex.LENS); cam.shift_y = vortex.SHIFT / 540
    for v in _s["white"]:
        v.outputs[0].default_value = storm.flash(t) if _s["shot"] == "pair" else 0.0
    n = round(t * shots.FPS)
    if not os.path.exists(os.path.join(SRC, f"d{n:05d}.npz")):
        raise SystemExit(f"no cloud for frame {n}: run python skysim.py tmp/skyclouds {n} {n + 1}")
    v = _s["v"]; v.filepath = grids(n); v.grids.load()
    place = _s["place"]; x, y, z = vortex.seen(t)
    _s["intra"].outputs[0].default_value = .7 * vortex.POWER * vortex.intra(t, vortex.SKY_INTRA)[0]; creep(*_s["crawl"], vortex.SKY_INTRA, t, .9, 30.0)
    for axis, x in enumerate((place.to_3x3() @ Vector((x, y, z - _s["z"]))).normalized()):
        _s["hole"].inputs[axis].default_value = x
    for (o, e, lamp), (at, power, size), (i, k) in zip(_s["bolts"], _s["flash"], vortex.flashes(t) if _s["shot"] == "lakeT" else ()):      # pair has the bolt of storm.py
        _, point, reach, _, ground = vortex.STRIKES[k]
        o.hide_render = ground is None or i < .04
        if ground:
            strike(o.data, point, ground, 100 + k)
        e.inputs["Strength"].default_value = 30.0 * i
        lamp.location = place @ (Vector(point) if ground is None else Vector(ground) * .6 + Vector(point) * .4); lamp.data.energy = LAMP * i
        for axis, x in enumerate(place @ Vector(point)):
            at.inputs[axis].default_value = x
        power.outputs[0].default_value = vortex.POWER * i; size.outputs[0].default_value = reach


def sky(r, f):
    """behind the cloud: grey-green low, dim brown high, black behind the eye of the vortex (angles from the view at MID)"""
    w = bpy.context.scene.world; n = Nodes.__new__(Nodes); n.t = w.node_tree     # not Nodes(): the sky of shore.py stays in it, it lights the land
    out = next(x for x in w.node_tree.nodes if x.type == "OUTPUT_WORLD"); land = out.inputs["Surface"].links[0].from_socket
    ray = n("TexCoord").outputs["Generated"]
    dot = lambda v: n("VectorMath", {0: ray, 1: v}, operation="DOT_PRODUCT").outputs["Value"]
    az = n.math("DEGREES", n.math("ARCTAN2", dot((r[0], r[1], 0)), dot((f[0], f[1], 0)))); el = n.math("DEGREES", n.math("ARCSINE", dot((0, 0, 1))))
    c = n.mix(n.ramp(el, 3.0, 17.0), (.058, .078, .070, 1), (.040, .032, .034, 1))
    grain = n.noise(n("CombineXYZ", {0: n.math("DIVIDE", az, 40.0), 1: n.math("DIVIDE", el, 7.0)}).outputs[0], 1.0, 4, .6)
    k = n.math("MULTIPLY", n.math("ADD", grain, .5), n.math("SUBTRACT", 1.0, n.math("MULTIPLY", n.ramp(el, .5, -1.5), .35)))
    _s["hole"] = n("CombineXYZ")
    k = n.math("MULTIPLY", k, n.math("ADD", .04, n.ramp(dot(_s["hole"].outputs[0]), *(float(np.cos(np.radians(a))) for a in vortex.HOLE))))
    white = n("Value"); white.outputs[0].default_value = 0.0; _s["white"].append(white); k = n.math("MULTIPLY", k, n.math("ADD", 1.0, n.math("MULTIPLY", white.outputs[0], 14.0)))
    seen = n("Background", {"Color": n("VectorMath", {0: c, "Scale": k}, operation="SCALE").outputs[0], "Strength": 1.0}).outputs[0]
    path = n("LightPath").outputs; eye_or_mirror = n.math("MAXIMUM", path["Is Camera Ray"], path["Is Glossy Ray"])
    dim = n("MixShader", {0: LAND, 2: land}).outputs[0]
    w.node_tree.links.new(n("MixShader", {0: eye_or_mirror, 1: dim, 2: seen}).outputs[0], out.inputs["Surface"])


def grids(n, folder=SRC):
    """the .npz of cloudwp.py -> .vdb (openvdb is only in the Python of Blender)"""
    src = os.path.join(folder, f"d{n:05d}.npz"); d = os.environ.get("SOTN_VDB")      # SOTN_VDB: another disk for the .vdb, 110 MB a frame
    stem = os.path.join(d, f"{os.path.basename(folder)}_d{n:05d}") if d else src[:-4]
    out = f"{stem}_{os.path.getmtime(src):.0f}.vdb"      # Blender keeps the grids of a path it has read: a new cloud needs a new name
    if not os.path.exists(out):
        import openvdb as vdb
        os.makedirs(os.path.dirname(out), exist_ok=True)
        for old in glob.glob(stem + "_*.vdb"):
            os.remove(old)
        a = np.load(src); both = []
        for key, name, cell in (("d", "density", "h"), ("sun", "sun_t", "hc"), ("tone", "tone", "hc"), ("f0", "flash0_t", "hc"), ("f1", "flash1_t", "hc"), ("f2", "flash2_t", "hc"), ("s", "smoke", "h")):
            if key not in a:
                continue
            size = float(a[cell])
            g = vdb.FloatGrid(); g.copyFromArray(np.ascontiguousarray(a[key], np.float32) / (127.5 if key == "tone" else 255), tolerance=.004); g.name = name; g.gridClass = vdb.GridClass.FOG_VOLUME      # it reads the memory as C order, whatever the array says
            t = vdb.createLinearTransform(size); t.postTranslate(tuple(float(x) + size / 2 for x in a["lo"]))
            g.transform = t; g.saveFloatAsHalf = True; both.append(g)
        vdb.write(out, grids=both)
    return out
