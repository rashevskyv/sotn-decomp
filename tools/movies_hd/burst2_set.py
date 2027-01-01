"""The second take of the burst (BURSTSET=2): the same set, the views and times of the movie of the disc. burst_set.py takes these names over its own.
Ground, stones, light and materials do not change. New: a buried ridge in front of the word (the sim drives it up), letters at 3.55, one camera without a cut, a sign that flies free."""
import json, math, os
import numpy as np
from burst_set import HERE, TOP, curve, noise2
from burst_set import pit as pit1

END, CUT = 5.75, 99.0                                            # no cut; the flat card takes over at 5.53
Y0, STONES = -48.0, 82000                                        # the breakable ground reaches toward the camera
CACHE = os.path.join(HERE, "cache", "burst2")
RIDGE = (-30.0, -34.0, 18.0, 2.0)                                # x y of the near end (left), x y of the far end


def ridge(x, y, wide=13.0):
    """the ground of the buried ridge in front of the word: after the flash of 4.25 it lies flat again"""
    ax, ay, bx, by = RIDGE; ex, ey = bx - ax, by - ay; s = np.clip(((x - ax) * ex + (y - ay) * ey) / (ex * ex + ey * ey), 0, 1)
    return (np.hypot(x - ax - s * ex, y - ay - s * ey) + 5.0 * (noise2(x / 5, y / 5, 8) - .5) < wide) & (y < -3)


def pit(x, y):
    ax, ay, bx, by = RIDGE; ex, ey = bx - ax, by - ay; s = np.clip(((x - ax) * ex + (y - ay) * ey) / (ex * ex + ey * ey), 0, 1)
    d = np.hypot(x - ax - s * ex, y - ay - s * ey) + 5.0 * (noise2(x / 7, y / 7, 3) - .5); u = np.clip((11.0 - d) / 5.0, 0, 1)
    b = np.clip((y + 6) / 3, 0, 1) * np.clip((19 - y) / 3, 0, 1)
    return np.maximum(pit1(x, y) * (1 - .4 * b), 4.0 * u * u * (3 - 2 * u))      # less earth over the letters: less flies over the word


FIRST = (2.05, 2.25, 2.15, 2.30, 2.20, 2.10)                     # K O N A M I start to push


def rise(p): return [(0, -3.5), (p, -3.2), (p + .3, -.5), (p + .65, 16.0), (3.45, TOP - 2.0), (3.55, TOP), (6, TOP)]


GOLD = RED = [(0, 0), (9, 0)]                                    # the ribbons stay buried for the simulation; the picture flies them

FOCAL = json.load(open(os.path.join(HERE, "konami", "camera.json")))["focal"]
_K = [(0.0, -20.0, -59.0, 2.3, 12.0, 9.5, 0), (1.4, -19.5, -57.0, 2.3, 12.0, 9.5, 0), (2.4, -18.5, -52.0, 2.5, 12.0, 9.5, .3), (2.7, -18.5, -54.0, 8.5, 11.8, 3.0, .6), (3.1, -16.5, -30.0, 2.9, 10.5, 5.5, 1.0)]
_K += [(k[0], *k[1:4], *(math.degrees(a) for a in k[4:])) for k in json.load(open(os.path.join(HERE, "konami", "camera.json")))["keys"]]
_K += [(6.0, 4.0, -263.0, 43.2, -.9, 5.6, -.1)]
SHAKE = ((.92, .06), (1.33, .25), (1.92, .12), (2.42, .15), (3.10, .3), (3.55, .7), (3.9, .2), (4.17, .25), (4.65, .15), (5.55, .5))


def pose(t):
    """eye, direction, up of the camera (yaw, pitch, roll as in camera.json)"""
    w = np.linspace(-.08, .08, 7); g = np.exp(-(w / .05) ** 2); x, y, z, yaw, pitch, roll = sum(g[i] * curve(t + w[i], _K)[0] for i in range(7)) / g.sum()
    a = sum(k * math.exp(-(t - h) / .2) for h, k in SHAKE if t >= h); yaw += .5 * a * math.sin(t * 61); pitch += .7 * a * math.sin(t * 73 + 1); roll += .5 * a * math.sin(t * 53 + 2)
    yaw, pitch, roll = (math.radians(q) for q in (yaw, pitch, roll))
    l = np.array([math.sin(yaw) * math.cos(pitch), math.cos(yaw) * math.cos(pitch), math.sin(pitch)]); r = np.array([math.cos(yaw), -math.sin(yaw), 0]); u = np.cross(r, l)
    return np.array([x, y, z]), l, u * math.cos(roll) - r * math.sin(roll)


def camera(t):
    """as burst_set.camera: x y z, tx ty tz, lens, shift (the roll is only in pose)"""
    eye, l, _ = pose(t); return np.r_[eye, eye + 40 * l, 18 * 9 / 16 * FOCAL / 120, 0.0]


# the sign in the picture of the movie (320 x 240): time, middle x y, height, depth as a part of the way to the word, turn (degrees)
SIGN = [(4.55, 160, 122, 2.0, 1.25, 620), (4.8, 157, 112, 15.0, 1.15, 380), (5.1, 160, 111, 27.0, 1.05, 200), (5.22, 160, 106, 60.0, .98, 90), (5.33, 160, 98, 120.0, .92, 0), (6.0, 160, 97, 124.0, .91, 0)]


def sign(t):
    """place of the middle of the sign, its height in metres and its axes (columns: right, away, up); None before it starts"""
    if t < SIGN[0][0]: return None
    u, v, h, k, turn = curve(t, SIGN)[0]; eye, l, up = pose(t); r = np.cross(l, up); d = k * (6 - eye[1]) / l[1]
    at = eye + d * (l + r * (u - 160) / FOCAL - up * (v - 120) / FOCAL)
    a = math.radians(turn); R = np.column_stack([r * math.cos(a) + l * math.sin(a), l * math.cos(a) - r * math.sin(a), up])
    b = .35 * math.sin(a * .5); R = np.column_stack([R[:, 0] * math.cos(b) + R[:, 2] * math.sin(b), R[:, 1], R[:, 2] * math.cos(b) - R[:, 0] * math.sin(b)])
    return at, h * d / FOCAL, R
