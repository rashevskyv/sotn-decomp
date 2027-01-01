"""Module for scene.py (--mods shore,cloudsky,bats on lakeT; storm,cloudsky,bats on pair): a flock of big bats that leaves the towers and beats over the
lake under the storm. Small black shapes, seen against the lit cloud. They fly in the frame of the lake camera at 2 s, like the cloud of vortex.py."""
import math
import bpy
import numpy as np
from mathutils import Matrix
import shots, vortex
from env import material

COUNT, SPAN, NEAR = 34, 3.4, 9      # bats; metres from the body to a wing tip
WING = [(0, .16), (.34, .30), (.72, .24), (1.0, .02), (.74, .0), (.64, -.22), (.46, -.04), (.30, -.26), (.18, -.06), (0, -.22)]      # one wing: x out, y forward
_s = {}


def build(col, shot):
    eye, look = shots.camera("lakeT")(2.0)[:2]; f = np.array(look[:2], float); f /= np.linalg.norm(f); r = (f[1], -f[0])
    place = Matrix(((r[0], f[0], 0, float(eye[0])), (r[1], f[1], 0, float(eye[1])), (0, 0, 1, 0), (0, 0, 0, 1)))      # view frame -> world
    m, n = material("bat"); n("OutputMaterial", {"Surface": n("BsdfDiffuse", {"Color": (.004, .003, .004, 1)}).outputs[0]})
    me = bpy.data.meshes.new("wing"); me.from_pydata([(x, 1.7 * y, 0) for x, y in WING], [], [tuple(range(len(WING)))]); me.materials.append(m)
    rng = np.random.default_rng(17); _s["bats"] = []
    near = 0.45 if shot == "pair" else 1.0      # the camera of the pair shot is close: big ones there sit on the towers like blots
    for k in range(COUNT + NEAR):
        body = bpy.data.objects.new("bat", None); col.objects.link(body)
        wings = []
        for side in (1, -1):
            w = bpy.data.objects.new("wing", me); col.objects.link(w); w.parent = body; size = SPAN * near * (1.6 if k >= COUNT else 1.0); w.scale = (side * size, size, size); w.visible_shadow = False; wings.append((w, side))
        start = np.array((vortex.AXIS[0] + rng.uniform(-90, 60), vortex.AXIS[1] + rng.uniform(-330, -20), rng.uniform(30, 115)))      # from the towers out over the lake
        if k >= COUNT:      # a few come close to us: these read as bats, the far ones are only the life of the flock
            start = np.array((rng.uniform(0, 80), rng.uniform(250, 420), rng.uniform(30, 75)))
        fly = np.array((rng.uniform(-22, -6), rng.uniform(-30, -16), rng.uniform(.5, 4.5)))                                        # out over the lake, to the left, toward us
        _s["bats"].append((body, wings, place, start, fly, rng.uniform(-9.0, 1.5), rng.uniform(0, 6.3), rng.uniform(2.3, 3.4)))


def update(t):
    for body, wings, place, start, fly, born, phase, beat in _s["bats"]:
        age = t + 4.0 + born      # the flock comes out over some seconds, the first are on their way at 0 s
        hidden = age < 0.0
        wobble = np.array((math.sin(age * 1.7 + phase), math.cos(age * 1.1 + 2 * phase), math.sin(age * 2.3 + 3 * phase))) * (4.0, 4.0, 2.5)
        p = start + fly * max(age, 0.0) + wobble
        head = fly + np.array((math.cos(age * 1.7 + phase) * 1.7, -math.sin(age * 1.1 + 2 * phase) * 1.1, 0)) * 4.0
        turn = math.atan2(-head[0], head[1])
        body.matrix_world = place @ Matrix.Translation(p) @ Matrix.Rotation(turn, 4, "Z") @ Matrix.Rotation(math.sin(age * 1.3 + phase) * .45, 4, "Y") @ Matrix.Rotation(.45, 4, "X")
        flap = math.sin(age * beat * 2 * math.pi + phase)
        for w, side in wings:
            w.hide_render = hidden; w.rotation_euler = (0, -side * (flap * .75 + .1), 0)
