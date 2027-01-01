"""The air of the film version: real fog (volume, one scatter) that takes light and shadow. Used by the scene modules.
fog(col, name, box, layers, ...) once; clock(t, eye) moves all of it. layers = [(density per metre, z of the bottom, height, torn 0..1, size of the puffs)]"""
import bpy
from env import material

_clocks, _eyes = [], []


def fog(col, name, box, layers, wind=(3.2, -1.4, .2), color=(.86, .90, .96), g=.45, haze=0.0, near=None, gate=False, glow=0.0):
    """box = (x0, x1, y0, y1, z0, z1). haze = even density in the whole box. near = (a, b): no fog closer to the camera than a, full from b. glow: brightness that thick fog has of its own (light of the whole sky, without grain). gate: the third result is a Value node 0..1 that opens the fog"""
    m, n = material(name); pos = n("NewGeometry").outputs["Position"]; z = n("SeparateXYZ", {0: pos}).outputs["Z"]; total = None
    if layers:
        clock = n("Value"); _clocks.append(clock)
        go = n("VectorMath", {0: tuple(-w for w in wind), "Scale": clock.outputs[0]}, operation="SCALE").outputs[0]; v = n("VectorMath", {0: pos, 1: go}).outputs[0]
    for dens, z0, high, torn, size in layers:
        body = n("TexNoise", {"Vector": n("VectorMath", {0: v, 1: (1 / size, 1 / size, 2.2 / size)}, operation="MULTIPLY").outputs[0], "W": n.math("MULTIPLY", clock.outputs[0], .035),
                              "Scale": 1.0, "Detail": 5.0, "Roughness": .58, "Distortion": .25}, noise_dimensions="4D").outputs["Fac"]
        # the top of the layer goes up and down with the noise: banks and holes, not a flat lid
        h = n.math("DIVIDE", n.math("SUBTRACT", z, z0), high)
        d = n.math("SUBTRACT", n.math("ADD", n.math("MULTIPLY", n.math("SUBTRACT", body, .5), 5.0 * torn), 1.0 - .75 * torn), h)
        d = n.math("MULTIPLY", n.ramp(d, 0.0, .6), n.math("MULTIPLY", n.ramp(h, -.02, .5 if z0 > box[4] + 5 else .02), dens)); total = d if total is None else n.math("ADD", total, d)
    if near:
        eye = n("CombineXYZ"); _eyes.append(eye); total = n.math("MULTIPLY", total, n.ramp(n("VectorMath", {0: pos, 1: eye.outputs[0]}, operation="DISTANCE").outputs["Value"], *near))
    if haze: total = haze if total is None else n.math("ADD", total, haze)
    door = n("Value") if gate else None
    if gate: total = n.math("MULTIPLY", total, door.outputs[0])
    v = n("VolumeScatter", {"Color": (*color, 1), "Density": total, "Anisotropy": g})
    if glow: v = n("AddShader", {0: v.outputs[0], 1: n("Emission", {"Color": (.90, .95, 1.0, 1), "Strength": n.math("MULTIPLY", total, glow)}).outputs[0]})
    n("OutputMaterial", {"Volume": v.outputs[0]})
    x0, x1, y0, y1, z0, z1 = box; me = bpy.data.meshes.new(name)
    me.from_pydata([(x, y, z) for z in (z0, z1) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))], [], [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)])
    me.materials.append(m); ob = bpy.data.objects.new(name, me); col.objects.link(ob); return ob, m, door


def setup(rate=1.0, steps=128, bounces=1):
    cy = bpy.context.scene.cycles; cy.volume_bounces = bounces
    if rate: cy.volume_biased, cy.volume_step_rate, cy.volume_max_steps = True, rate, steps


def clock(t, eye=(0, 0, 0)):
    for c in _clocks: c.outputs[0].default_value = t + 50.0
    for e in _eyes:
        for i in range(3): e.inputs[i].default_value = float(eye[i])
