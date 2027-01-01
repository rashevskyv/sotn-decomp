"""Shot "map" (OPN 0-12.9 s): the old sea chart from above. Module of scene.py; mapdraw.py makes its pictures first.
World: 100 units of the chart = 1; the point (160, 120) of the chart = the origin. The camera follows the moves measured in the game (solve/map_track.json).
Light: one lamp at the upper right. Its shader knows where each ray meets the paper, so the beam, the wide light and the cloud stripes are drawn there."""
import json, math, os
import bpy
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__)); CACHE = os.path.join(HERE, "cache")
U0, V0, U1, V1 = -80, -80, 415, 290                    # the sheet, as in mapdraw.py
FOV = 40.0                                             # long lens: the sheet keeps its shape, the curled edges still move a little
LAMP = (390, -100, 1.9)                                # u, v, height
AXIS = (-.7071, .7071)                                 # the beam runs to the lower left
W = lambda u, v: ((u - 160) / 100, (120 - v) / 100)

with open(os.path.join(HERE, "solve", "map_track.json")) as _f: _T = json.load(_f)
_t = np.array(sorted(map(float, _T))); _M = np.array([_T[k] for k in sorted(_T, key=float)])
_V = np.c_[np.log(np.hypot(_M[:, 0, 0], _M[:, 1, 0])), _M @ (160, 120, 1)]            # log scale, centre
_V[1:-1] = (_V[:-2] + 2 * _V[1:-1] + _V[2:]) / 4


def camera(t):
    i = int(np.clip(np.searchsorted(_t, t) - 1, 0, len(_t) - 2)); u = (t - _t[i]) / (_t[i + 1] - _t[i])
    if t < _t[0]: y = _V[0]
    elif t > _t[-1]: y = _V[-1] + (_V[-1] - _V[-2]) * (u - 1)
    else:
        a, b, c, d = _V[max(i - 1, 0)], _V[i], _V[i + 1], _V[min(i + 2, len(_t) - 1)]
        y = b + .5 * u * (c - a + u * (2 * a - 5 * b + 4 * c - d + u * (3 * (b - c) + d - a)))
    return (*W(y[1], y[2]), 1.6 * math.exp(y[0]) / math.tan(math.radians(FOV / 2))), (0, 0, -1), (0, 1, 0), FOV


def smooth(a, b, x):
    x = min(max((x - a) / (b - a), 0), 1); return x * x * (3 - 2 * x)


class Net:
    """short way to write shader sums"""
    def __init__(self, tree): self.t = tree
    def new(self, kind, **k):
        n = self.t.nodes.new("ShaderNode" + kind)
        for a, b in k.items(): setattr(n, a, b)
        return n
    def put(self, sock, v):
        if isinstance(v, bpy.types.NodeSocket): self.t.links.new(v, sock)
        else: sock.default_value = v
    def m(self, op, *a):
        n = self.new("Math", operation=op)
        for s, v in zip(n.inputs, a): self.put(s, v)
        return n.outputs[0]
    def val(self, v=0.0):
        n = self.new("Value"); n.outputs[0].default_value = v; return n.outputs[0]
    def step(self, x, a, b):
        n = self.new("MapRange", interpolation_type="SMOOTHSTEP")
        for s, v in zip(n.inputs, (x, a, b, 0.0, 1.0)): self.put(s, v)
        return n.outputs[0]


def paper():
    m = bpy.data.materials.new("paper"); m.use_nodes = True; t = m.node_tree; t.nodes.clear(); n = Net(t)
    c = n.new("TexImage", interpolation="Cubic"); c.image = bpy.data.images.load(os.path.join(CACHE, "map_color.png"))
    h = n.new("TexImage", interpolation="Cubic"); h.image = bpy.data.images.load(os.path.join(CACHE, "map_height.png")); h.image.colorspace_settings.name = "Non-Color"
    b = n.new("Bump"); b.inputs["Strength"].default_value = .32; b.inputs["Distance"].default_value = .02; n.put(b.inputs["Height"], h.outputs[0])
    p = n.new("BsdfPrincipled"); p.inputs["Roughness"].default_value = .62; p.inputs["Specular IOR Level"].default_value = .22
    n.put(p.inputs["Base Color"], c.outputs[0]); n.put(p.inputs["Alpha"], c.outputs[1]); n.put(p.inputs["Normal"], b.outputs[0])
    t.links.new(p.outputs[0], n.new("OutputMaterial").inputs[0]); return m


def table():
    m = bpy.data.materials.new("table"); m.use_nodes = True; p = next(x for x in m.node_tree.nodes if x.type == "BSDF_PRINCIPLED"); n = Net(m.node_tree)
    q = n.new("TexNoise"); q.inputs["Scale"].default_value = 3; q.inputs["Detail"].default_value = 8; r = n.new("Mix", data_type="RGBA")
    r.inputs[6].default_value = (.12, .080, .056, 1); r.inputs[7].default_value = (.18, .125, .088, 1); n.put(r.inputs[0], q.outputs[0]); p.inputs["Roughness"].default_value = .8; p.inputs["Specular IOR Level"].default_value = 0
    g = n.new("NewGeometry"); s = n.new("SeparateXYZ"); n.put(s.inputs[0], g.outputs["Position"]); k = n.step(n.m("ADD", s.outputs[0], s.outputs[1]), .9, 3.9); c = n.new("VectorMath", operation="SCALE")   # the glow is only near the lamp
    n.put(c.inputs[0], r.outputs[2]); n.put(c.inputs["Scale"], n.m("ADD", .16, n.m("MULTIPLY", k, .55))); n.put(p.inputs["Base Color"], c.outputs[0])
    V["amber"] = n.val(); p.inputs["Emission Color"].default_value = (1, .55, .30, 1); n.put(p.inputs["Emission Strength"], V["amber"])      # light from the walls of the room: the holes of the paper are dark amber, not black
    return m


def lamp(col):
    d = bpy.data.lights.new("lamp", "POINT"); d.shadow_soft_size = .07; d.energy = 1; o = bpy.data.objects.new("lamp", d); col.objects.link(o)
    L = Vector((*W(LAMP[0], LAMP[1]), LAMP[2])); o.location = L
    d.use_nodes = True; t = d.node_tree; t.nodes.clear(); n = Net(t); g = n.new("NewGeometry"); P, I = n.new("SeparateXYZ"), n.new("SeparateXYZ"); n.put(P.inputs[0], g.outputs["Position"]); n.put(I.inputs[0], g.outputs["Incoming"])
    k = n.m("DIVIDE", n.m("MULTIPLY", P.outputs[2], -1.0), n.m("MINIMUM", I.outputs[2], -1e-4))          # where the ray meets the paper
    x = n.m("SUBTRACT", n.m("ADD", P.outputs[0], n.m("MULTIPLY", I.outputs[0], k)), L.x); y = n.m("SUBTRACT", L.y, n.m("ADD", P.outputs[1], n.m("MULTIPLY", I.outputs[1], k)))
    along = n.m("ADD", n.m("MULTIPLY", x, AXIS[0]), n.m("MULTIPLY", y, AXIS[1])); side = n.m("ADD", n.m("MULTIPLY", x, AXIS[1]), n.m("MULTIPLY", y, -AXIS[0]))
    V["wide"] = n.val(); V["even"] = n.val(); V["power"] = n.val(); V["stripe"] = n.val(); V["phase"] = n.val(); V["shift"] = n.val()
    a = n.m("ADD", 1.12, V["wide"]); beam = n.m("MULTIPLY", n.step(n.m("SUBTRACT", a, side), -.30, .62), n.step(n.m("ADD", a, side), -.45, .65))
    # the light falls off with the distance; "even" takes that away: a high sun instead of a torch
    d2 = n.m("ADD", n.m("ADD", n.m("MULTIPLY", x, x), n.m("MULTIPLY", y, y)), LAMP[2] ** 2); flat = n.m("DIVIDE", n.m("POWER", d2, 1.5), 28.0)
    fall = n.m("ADD", n.m("MULTIPLY", n.m("SUBTRACT", 1.0, V["even"]), 1.0), n.m("MULTIPLY", V["even"], flat))
    # stripes: shadows of long clouds, they slope down to the right
    q = n.new("CombineXYZ"); e, f = math.cos(math.radians(27)), math.sin(math.radians(27))
    n.put(q.inputs[0], n.m("MULTIPLY", n.m("ADD", n.m("MULTIPLY", x, e), n.m("MULTIPLY", y, f)), .62)); n.put(q.inputs[1], n.m("ADD", n.m("MULTIPLY", n.m("SUBTRACT", n.m("MULTIPLY", y, e), n.m("MULTIPLY", x, f)), 3.3), V["shift"]))
    z = n.new("TexNoise", noise_dimensions="4D"); n.put(z.inputs["Vector"], q.outputs[0]); n.put(z.inputs["W"], V["phase"]); z.inputs["Scale"].default_value = 1; z.inputs["Detail"].default_value = 1.5
    st = n.m("SUBTRACT", 1.0, n.m("MULTIPLY", V["stripe"], n.m("SUBTRACT", 1.0, n.step(z.outputs[0], .43, .60))))
    em = n.new("Emission"); V["color"] = em.inputs[0]; n.put(em.inputs[1], n.m("MULTIPLY", n.m("MULTIPLY", n.m("MULTIPLY", beam, fall), st), V["power"])); t.links.new(em.outputs[0], n.new("OutputLight").inputs[0])


V = {}


def build(col, shot="map"):
    z = np.load(os.path.join(CACHE, "map_mesh.npy")); ny, nx = z.shape; (x0, y0), (x1, y1) = W(U0, V1), W(U1, V0)
    bpy.ops.mesh.primitive_grid_add(x_subdivisions=nx - 1, y_subdivisions=ny - 1, size=1, location=((x0 + x1) / 2, (y0 + y1) / 2, 0), scale=(x1 - x0, y1 - y0, 1))
    o = bpy.context.object; me = o.data; o.scale = (1, 1, 1); c = np.empty(len(me.vertices) * 3, "f4"); me.vertices.foreach_get("co", c); c = c.reshape(-1, 3)
    c /= np.abs(c[:, :2]).max(0).tolist() + [1]; j = np.round((1 - c[:, 1]) / 2 * (ny - 1)).astype(int); i = np.round((c[:, 0] + 1) / 2 * (nx - 1)).astype(int)
    c *= ((x1 - x0) / 2, (y1 - y0) / 2, 1); c[:, 2] = z[j, i] / 100; me.vertices.foreach_set("co", c.ravel()); me.shade_smooth(); me.update(); me.materials.append(paper())
    bpy.ops.mesh.primitive_plane_add(size=14, location=(0, 0, -.35)); V["table"] = bpy.context.object; V["table"].data.materials.append(table())
    lamp(col)
    w = bpy.data.worlds.new("w"); bpy.context.scene.world = w; w.use_nodes = True; V["world"] = next(n for n in w.node_tree.nodes if n.type == "BACKGROUND").inputs
    bpy.context.scene.view_settings.look = "AgX - Medium High Contrast"


def mix(a, b, u): return tuple(p + (q - p) * u for p, q in zip(a, b))


def update(t):
    on, wide, white = smooth(1.1, 1.95, t), smooth(4.0, 6.4, t), smooth(9.8, 11.6, t); v = lambda k, x: setattr(V[k], "default_value", x)
    v("power", on * (2350 * (1 - wide) + 1500 * wide + 1700 * white)); v("wide", 2.2 * wide ** 1.5); v("even", smooth(4.6, 6.6, t))
    v("amber", .085 * on * (1 - smooth(5.0, 6.5, t))); v("stripe", .80 * smooth(8.3, 9.8, t)); v("phase", .10 * t); v("shift", -.09 * t)
    v("color", (*mix(mix((1, .53, .31), (1, .61, .41), wide), (1, .80, .61), white), 1))
    V["world"][0].default_value = (*mix((1, .62, .38), (.75, .86, 1), white), 1); V["world"][1].default_value = .12 + .03 * wide + .09 * white
    V["table"].hide_render = t > 6.5; V["table"].location.z = -.35 - 1.2 * smooth(5.0, 6.5, t)          # the table goes down into the dark
