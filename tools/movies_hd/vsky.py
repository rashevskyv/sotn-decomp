"""Module for scene.py (--mods storm,vsky, shots vortex and inverted): the storm of eyewp.py / eyesim.py in place of the photographed skies of storm.py.
storm.py still gives the lights on the castle, the second castle and the flashes measured on the original; here: the cloud and its lightning inside it.
vortex: the cloud grids of tmp/vclouds. inverted (close under the castle): the same storm, grids of tmp/iclouds, carried into the world of that shot
by the two places of the second castle. The cameras stay the measured ones, so the dissolves of edit.py fit."""
import os
import bpy
from mathutils import Matrix, Vector
import cloudsky, shots, storm, vortex
from env import Nodes, material

HERE = os.path.dirname(os.path.abspath(__file__))
AMB = (.155, .108, .099)                     # the dark warm cloud between flashes (the original: rgb 45 37 37, its lights 60 54 65)
HIGH = (.125, .115, .160)                    # its lit ridges turn violet
COLD = (.62, .64, .85)                       # lightning, a little violet like the lights of the original
PALE = (.64, .52, .70)                       # close shot: the pale violet bank behind the castle, as in the original
GLOW = (.66, .50, .55)                       # the steady glow near the second castle: warm, or the sky there reads as clear and blue
THICK = .18                                  # extinction per metre of the full cloud
SMOKE = .35                                  # the same for the thickest smoke off the walls (grid "smoke" of eyesim.py; no grid = no smoke)
SMOKE_AMB = (.070, .058, .085)               # between flashes: a grey violet that shows on the black hole and on the lit stone
VEIL = .3        # how much darker the haze under the castle is
FILL = .2       # share of the moon
POWER = 3.0                                  # the brightness of a full flash in the cloud
BEHIND = (-39, -2, 208)                      # close shot: the place in the storm that is behind the castle for this camera
STRIKE = 4e5                                 # watts of a near flash on the castle in the close shot
_s = {}


def build(col, shot):
    assert shot in ("vortex", "inverted"), shot
    _s.clear(); _s["shot"] = shot; _s["src"] = os.path.join(HERE, "tmp", "vclouds" if shot == "vortex" else "iclouds")
    T, k = Matrix.Identity(4), 1.0
    if shot == "vortex":
        for i in range(len(storm.SHEETS)):
            bpy.data.objects[f"storm_sheet{i}"].hide_render = True
        fill = bpy.data.lights.new("fill", "SUN"); fill.color = (.55, .52, .9); fill.use_shadow = False; _s["fill"] = bpy.data.objects.new("fill", fill); col.objects.link(_s["fill"])      # from the camera: the yard in shadow must read as stone, not as a hole in the castle
    else:                                                    # the storm of the vortex shot, seen from where the measured camera is beside the castle
        T = Matrix(shots.castle2("inverted")) @ (Matrix.Translation(Vector(vortex.SHIFT)) @ Matrix(shots.castle2("vortex"))).inverted(); k = T.to_scale()[0]      # k = units of this world in a metre
        _s["base"] = bpy.data.objects["castle2"].matrix_world.copy()
        light = bpy.data.lights.new("strike", "POINT"); light.color = COLD; light.shadow_soft_size = 4.0; o = bpy.data.objects.new("strike", light); col.objects.link(o); _s["strike"] = o
        w = bpy.data.worlds.new("vnight"); bpy.context.scene.world = w; w.use_nodes = True
        n = Nodes(w.node_tree); ray = n("TexCoord").outputs["Generated"]; f = n("Value"); f.outputs[0].default_value = 0.0; _s["sky_flash"] = f.outputs[0]
        c = n.mix(n.ramp(n.noise(ray, 3.2, 7, .62), .46, .62), (.0006, .0004, .0006, 1), (.052, .034, .032, 1))      # far banks of the storm where the cloud grids end
        c = n("VectorMath", {0: c, "Scale": n.math("ADD", 1.0, n.math("MULTIPLY", f.outputs[0], 6.0))}, operation="SCALE").outputs[0]
        n("OutputWorld", {"Surface": n("Background", {"Color": c}).outputs[0]})
    _s["T"], _s["k"] = T, k
    m, n = material("vstorm"); grid = lambda name: n("Attribute", attribute_name=name).outputs["Fac"]
    d, sun, tone = (grid(x) for x in ("density", "sun_t", "tone"))
    _s["crawl"] = cloudsky.crawl(col, T, "vcrawl")
    vec = lambda v, s, op="SCALE": n("VectorMath", {0: v, "Scale": s} if op == "SCALE" else {0: v, 1: s}, operation=op).outputs[0]
    mul = lambda a, b: n.math("MULTIPLY", a, b); add = lambda a, b: n.math("ADD", a, b)
    pos = n("NewGeometry").outputs["Position"]; squared = mul(tone, tone)
    c = vec(n.mix(n.ramp(mul(sun, tone), .35, .95), (*AMB, 1), (*HIGH, 1)), mul(add(.45, mul(.55, sun)), add(.34, mul(1.1, squared))))
    dim = n("Value"); dim.outputs[0].default_value = 1.0; c = vec(c, dim.outputs[0]); _s["dim"] = dim.outputs[0]
    smoke = vec(vec(SMOKE_AMB, add(.5, mul(.5, sun))), dim.outputs[0])      # its own colour: the lightning lights it like the cloud, the veil below does not darken it
    _s["flash"] = []
    for slot in range(3):                        # two flashes, and the steady glow of the end (no shadow grid: a soft haze)
        at, power, size = n("CombineXYZ"), n("Value"), n("Value"); power.outputs[0].default_value = 0.0; size.outputs[0].default_value = 1.0
        _s["flash"].append((at, power, size))
        q = n.math("DIVIDE", n("VectorMath", {0: pos, 1: at.outputs[0]}, operation="DISTANCE").outputs["Value"], size.outputs[0])
        near = n.math("DIVIDE", 1.0, add(1.0, mul(q, q)))
        lit = mul(mul(power.outputs[0], grid(f"flash{slot}_t") if slot < 2 else 1.0), mul(near, near))      # steep: a flash lights its corner of the sky, not all of it
        hue = COLD if slot < 2 else (GLOW if shot == "vortex" else PALE)
        c = vec(c, vec(hue, mul(lit, add(.1, mul(1.2, squared)))), "ADD")
        smoke = vec(smoke, vec(hue, mul(lit, .45)), "ADD")
    intra = n("Value"); intra.outputs[0].default_value = 0.0; _s["intra"] = intra      # lightning inside the cloud: its light with its shadows is a grid
    c = vec(c, vec(cloudsky.INTRA, mul(mul(intra.outputs[0], grid("flash2_t")), add(.5 if shot == "vortex" else .15, mul(1.4, squared)))), "ADD")
    smoke = vec(smoke, vec(cloudsky.INTRA, mul(mul(intra.outputs[0], grid("flash2_t")), .6)), "ADD")
    if shot == "vortex":                         # the haze between us and the yard is dark: pale haze there reads as holes in the castle
        veil, top = n("Value"), n("Value"); veil.outputs[0].default_value = 0.0; top.outputs[0].default_value = 0.0; _s["veil"] = veil, top
        r = vec(n("VectorMath", {0: pos, 1: (23.0 + vortex.SHIFT[0], -19.0 + vortex.SHIFT[1], 0.0)}, operation="SUBTRACT").outputs[0], (1.0, 1.0, 0.0), "MULTIPLY")
        r = n("VectorMath", {0: r}, operation="LENGTH").outputs["Value"]; z = n("SeparateXYZ", {0: pos}).outputs["Z"]
        under = mul(n.math("SUBTRACT", 1.0, n.ramp(r, 22.0, 34.0)), n.ramp(n.math("SUBTRACT", top.outputs[0], z), -4.0, 8.0))
        c = vec(c, n.math("SUBTRACT", 1.0, mul(veil.outputs[0], under)))
    sig, sig2 = mul(d, THICK / k), mul(grid("smoke"), SMOKE / k)
    glow = n("AddShader", {0: n("Emission", {"Color": c, "Strength": sig}).outputs[0], 1: n("Emission", {"Color": smoke, "Strength": sig2}).outputs[0]}).outputs[0]
    hide = n("VolumeAbsorption", {"Color": (0, 0, 0, 1), "Density": add(sig, sig2)}).outputs[0]
    n("OutputMaterial", {"Volume": n("AddShader", {0: glow, 1: hide}).outputs[0]})
    v = bpy.data.volumes.new("vstorm"); v.materials.append(m); o = bpy.data.objects.new("vstorm", v); col.objects.link(o); o.matrix_world = T
    o.visible_diffuse = o.visible_shadow = o.visible_volume_scatter = o.visible_glossy = False
    _s["v"] = v
    cy = bpy.context.scene.cycles; cy.volume_biased, cy.volume_step_rate, cy.volume_max_steps = True, 2.0, 512
    cy.denoising_input_passes = "RGB"                      # with albedo and normal the denoiser wipes the cloud flat


def cloud(t):
    """load the grids of the frame at second t of the movie"""
    n = round(t * shots.FPS)
    if not os.path.exists(os.path.join(_s["src"], f"d{n:05d}.npz")):
        raise SystemExit(f"no cloud for frame {n}: run python eyesim.py tmp/vclouds tmp/iclouds {n}")
    v = _s["v"]; v.filepath = cloudsky.grids(n, _s["src"]); v.grids.load()
    events = vortex.EYE_INTRA if _s["shot"] == "vortex" else vortex.CLOSE_INTRA
    _s["intra"].outputs[0].default_value = POWER * .8 * vortex.intra(t, events)[0]; cloudsky.creep(*_s["crawl"], events, t, *((.14, 30.0) if _s["shot"] == "vortex" else (.05, 9.0)))      # radius in metres of the storm (T scales it); thinner in the close shot, where .14 reads as a white rope


def flashes(*three):
    """(place in the storm, strength, reach in metres) for the two flashes and the glow"""
    for (at, power, size), (point, strength, reach) in zip(_s["flash"], three):
        p = _s["T"] @ Vector(point)
        for axis in range(3):
            at.inputs[axis].default_value = p[axis]
        power.outputs[0].default_value = POWER * strength; size.outputs[0].default_value = reach * _s["k"]


def update(t):
    c2 = bpy.data.objects["castle2"]
    if _s["shot"] == "inverted":
        cloud(t)
        drift = _s["T"].to_3x3() @ Vector((0, 0, vortex.rise(vortex.close_time(t))))
        c2.matrix_world = Matrix.Translation(drift) @ _s["base"]; c2["drift"] = tuple(drift); c2.update_tag()      # it still comes down; its textures with it
        (own, a, reach_a), b, reach_b = vortex.close_flashes(t)
        flashes((a, own, reach_a), (b, storm.flash(t), reach_b), (BEHIND, .7, 30))      # lit cloud behind the castle: it stands black against it, as in the original
        _s["dim"].default_value = .9
        _s["sky_flash"].default_value = storm.flash(t)
        o = _s["strike"]; o.location = _s["T"] @ Vector(a); o.data.energy = STRIKE * own
        return
    late = min(max((t - 16.4) / 2.6, 0.0), 1.0)                                      # the second castle is out
    ramp = lambda a, b: min(max((t - a) / (b - a), 0.0), 1.0)
    lamp = bpy.data.objects["castle_light"]; moon = lamp.data; moon.color = (.60, .58, 1.0)      # violet on both castles, as in the original
    w = ramp(14.0, 17.0); f = storm.flash(t)      # storm.py swaps the lights of the two castles at once; the second one is seen then, so blend them
    lamp.rotation_euler = Vector((.42, .82, .12)).lerp(Vector((-.42, -.56, .72)), w).to_track_quat("-Z", "Y").to_euler()
    moon.energy = (1.6 + 16 * f) * (1 - w) + 3.0 * (1 + 8 * f) * w; storm._s["low"].data.energy = 6.0 * (1 - w)
    moon.energy *= (2.2 + late * (2.6 - 2.2)) * (1.0 - .2 * ramp(15.5, 17.0) * (1.0 - ramp(18.0, 22.5)))      # the second castle comes out of the dark as slowly as it comes down; the keep keeps its light while it is in view
    o = _s["fill"]; o.data.energy = FILL * moon.energy * ramp(14.5, 16.5); o.rotation_euler = Vector(shots.camera("vortex")(t)[1]).to_track_quat("-Z", "Y").to_euler()
    veil, top = _s["veil"]; veil.outputs[0].default_value = VEIL * ramp(17.0, 18.5); top.outputs[0].default_value = 214.0 + vortex.rise(t)
    back = ramp(21.6, 22.6)      # at the end the original has a soft violet glow on the cloud right of the castle
    _s["dim"].default_value = 1.0 - .2 * late - .2 * back      # the simulated cloud holds more lit ridges: it must stay as dark as in the original
    storm._s["dim"].default_value = 1.0       # the hole stays black in a flash, it does not turn blue
    c2.hide_render = t < vortex.RISE_FROM
    c2.matrix_world = Matrix.Translation(Vector(vortex.SHIFT) + Vector((0, 0, vortex.rise(t)))) @ storm._s["castle2"]; c2["drift"] = (0.0, 0.0, vortex.rise(t)); c2.update_tag()
    cloud(t)
    (own, a, reach_a), b, reach_b = vortex.eye_flashes(t)
    breach = min(max((t - 17.5) / 2.0, 0.0), 1.0) * (1 - back)      # a low violet glow in the cloud round the castle while it breaks through
    at = Vector(vortex.over(22, -10, 199)).lerp(Vector((24 + vortex.SHIFT[0], -19 + vortex.SHIFT[1], 194 + .5 * vortex.rise(t))), 1 - back)
    flashes((a, own, reach_a), (b, storm.flash(t), reach_b), (at, back * .25 + breach * .13, 20))
