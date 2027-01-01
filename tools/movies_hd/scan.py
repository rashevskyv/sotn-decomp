"""Free (CC0) scans of Poly Haven for the film look: photographed surfaces laid on any mesh from three sides, and scanned rocks and trees as meshes to place many times.
surface(n, "rock_face", 9.0) -> colour, roughness, height (sockets of a Nodes tree); grab("fir_tree_01", "fir_tree_01_a_LOD1") -> mesh. Files: assets/get.py"""
import os
import bpy
from mathutils import Matrix

HERE = os.path.dirname(os.path.abspath(__file__)); A = os.path.join(HERE, "assets")


HALF = os.environ.get("FINAL") != "1"       # photographs of half the size: drafts and shots from 400 m


def image(path, color):
    half = os.path.join(os.path.dirname(path), "half", os.path.basename(path)); path = half if HALF and os.path.exists(half) else path      # a quarter of the memory
    im = bpy.data.images.load(path, check_existing=True); im.colorspace_settings.name = "sRGB" if color else "Non-Color"; return im


def box(n, name, kind, size, vec, turn=0.0, shift=(0, 0, 0)):
    """one photograph laid from three sides, `size` metres wide. vec = position socket"""
    v = n("Mapping", {"Vector": vec, "Scale": (1 / size,) * 3, "Rotation": (0, 0, turn), "Location": shift}, vector_type="POINT").outputs[0]
    t = n("TexImage", {"Vector": v}, projection="BOX", projection_blend=.25); t.image = image(f"{A}/t_{name}/{kind}.jpg", kind == "Diffuse"); return t.outputs[0]


def surface(n, name, size, vec=None, tint=(1, 1, 1), sat=1.0, mask=None):
    """colour, roughness, height 0..1 of a scanned surface. Two sizes are mixed in patches, so that no tile repeats"""
    vec = vec or n("NewGeometry").outputs["Position"]; mask = mask or n.ramp(n.noise(vec, 1.0, 3, .6, stretch=(.55 / size,) * 3), .44, .56)
    a = {k: box(n, name, k, size, vec) for k in ("Diffuse", "Rough", "Displacement")}; b = {k: box(n, name, k, size * 1.73, vec, .6, (.37, .11, .53)) for k in a}
    col = n.mix(mask, a["Diffuse"], b["Diffuse"])
    if sat != 1.0: col = n("HueSaturation", {"Saturation": sat, "Color": col}).outputs[0]
    if tuple(tint) != (1, 1, 1): col = n("VectorMath", {0: col, 1: tuple(tint)}, operation="MULTIPLY").outputs[0]
    flat = lambda k: n("Mix", {0: mask, 2: a[k], 3: b[k]}).outputs[0]
    return col, flat("Rough"), flat("Displacement")


_got = {}


def grab(name, *objects):
    """meshes of a scan by object name (their own place and turn removed, scale kept)"""
    if (name, objects) not in _got:
        with bpy.data.libraries.load(f"{A}/{name}/{name}.blend") as (src, dst):
            missing = set(objects) - set(src.objects); assert not missing, (missing, src.objects); dst.objects = list(objects)
        for o in dst.objects:
            o.data.transform(Matrix.Diagonal((*o.scale, 1)))
        _got[name, objects] = [o.data for o in dst.objects]
    r = _got[name, objects]; return r[0] if len(r) == 1 else r


def _Tree(tree):
    from env import Nodes
    n = Nodes.__new__(Nodes); n.t = tree; return n          # Nodes() clears the tree, here it must stay

