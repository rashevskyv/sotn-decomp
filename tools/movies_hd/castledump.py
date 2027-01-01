"""The second castle as points, for the cloud that must flow round it (eyesim.py). One run, no picture:
blender ... -P scene.py -- --shot vortex --t 20 --out tmp/unused.png --mods castledump   -> tmp/castle2_points.npy
Points on every surface, about one in 0.3 m, in the world of the shot, with the castle at its final place (cams.json)."""
import os
import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
VOXEL = .3


def build(col, shot):
    rng = np.random.default_rng(1); keys = []; tris = 0
    for inst in bpy.context.evaluated_depsgraph_get().object_instances:
        if not (inst.is_instance and inst.parent and inst.parent.original.name == "castle2") or inst.object.type != "MESH":
            continue
        me = inst.object.data; me.calc_loop_triangles(); n = len(me.loop_triangles)
        if not n:
            continue
        v = np.empty(len(me.vertices) * 3, np.float32); me.vertices.foreach_get("co", v)
        i = np.empty(n * 3, np.int32); me.loop_triangles.foreach_get("vertices", i)
        M = np.array(inst.matrix_world, np.float32); v = v.reshape(-1, 3) @ M[:3, :3].T + M[:3, 3]
        a, b, c = (v[i.reshape(-1, 3)[:, k]] for k in range(3))
        count = np.ceil(np.linalg.norm(np.cross(b - a, c - a), axis=1) / 2 / (VOXEL * VOXEL) * 2).astype(int)      # two points a voxel of surface
        which = np.repeat(np.arange(n), count); s, t = rng.random((2, len(which)), np.float32)
        s, t = np.where(s + t > 1, 1 - s, s), np.where(s + t > 1, 1 - t, t)
        p = a[which] + (b - a)[which] * s[:, None] + (c - a)[which] * t[:, None]
        keys.append(np.unique(np.floor(np.concatenate((p, a, b, c)) / VOXEL).astype(np.int32), axis=0)); tris += n
    pts = (np.unique(np.concatenate(keys), axis=0) + .5).astype(np.float32) * VOXEL
    np.save(os.path.join(HERE, "tmp", "castle2_points.npy"), pts)
    raise SystemExit(f"NOTE castle2 {tris} triangles, {len(pts)} points, lo {np.round(pts.min(0), 1)} hi {np.round(pts.max(0), 1)}")
