"""blender -b --factory-startup -P drift_check.py : the stone of an instanced castle moves with it.
One cube in each stone material. Picture A: at rest. Picture B: castle and camera both moved the same way. A must equal B.
Picture C: moved but without "drift" on the instancer; it must differ, or the check sees nothing."""
import os
import sys

import bpy
import numpy as np
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import castle

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
keep = bpy.data.collections.new("castle")
castle.make_mats()
for i, mat in enumerate(castle.MATS[:2]):                      # stone and slate
    bpy.ops.mesh.primitive_cube_add(size=3, location=(i * 3.4, 0, 0))
    o = bpy.context.object; o.data.materials.append(mat)
    sc.collection.objects.unlink(o); keep.objects.link(o)
inst = bpy.data.objects.new("castle2", None); sc.collection.objects.link(inst)
inst.instance_type = "COLLECTION"; inst.instance_collection = keep
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam); sc.camera = cam
cam.rotation_euler = (1.2, 0, 0)
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN")); sc.collection.objects.link(sun); sun.rotation_euler = (.8, .4, 0); sun.data.energy = 4
sc.render.engine = "CYCLES"; sc.cycles.samples = 16; sc.cycles.use_denoising = False; sc.cycles.use_adaptive_sampling = False
sc.render.resolution_x, sc.render.resolution_y = 320, 200


def shot(move, drift):
    inst.location = move; inst["drift"] = tuple(drift); inst.update_tag()
    cam.location = Vector((1.7, -11, 4.2)) + move
    sc.render.filepath = os.path.join(os.path.dirname(os.path.abspath(__file__)), "tmp", "drift", "check.png")
    bpy.ops.render.render(write_still=True)
    im = bpy.data.images.load(sc.render.filepath); px = np.array(im.pixels[:], np.float32); bpy.data.images.remove(im)
    return px * 255


move = Vector((0.6, 0.4, 4.75))
a = shot(Vector(), Vector()); b = shot(move, move); c = shot(move, Vector())
ab, ac = float(np.abs(a - b).mean()), float(np.abs(a - c).mean())
print(f"RESULT moved with drift: {ab:.3f}   moved without drift: {ac:.3f}   (mean difference of 255)")
assert ac > 5 * max(ab, .05), "the check sees no difference without drift"
assert ab < .5, "the stone does not stand on the moved castle"
print("RESULT ok")
