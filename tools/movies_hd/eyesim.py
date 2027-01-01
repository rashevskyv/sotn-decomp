"""The TYK storm of the vortex shot and the close shot, simulated on NVIDIA Warp: one body of air over the whole vortex.
Set by hand: the great turn of the vortex (eyewp.spin), the shapes of the undisturbed cloud with its black hole (eyewp.cloud), the path of the castle.
Computed: the air (velocity, pressure) with the castle as a moving solid in it; heavy cloud that sinks and warm bubbles that rise; eddies; the blow and
the heat of every lightning; the cloud that this air carries (D: how far each parcel is from where the undisturbed storm would have it, so its shapes
stay sharp while they are bent, torn and wound into each other); the smoke that clings to the walls of the castle and streams off them (particles).
Two views of the same storm: the vortex shot (tmp/vclouds) and the close shot under the castle (tmp/iclouds, the sim slowed by vortex.CLOSE_SLOW).
python eyesim.py tmp/vclouds tmp/iclouds [N,N,...]     all frames, or only these (the sim always runs from TS: it has a memory)
python eyesim.py                                       -> self-check, and tmp/castle2_voxels.png to look at the solid"""
import os, sys, time
import cv2
import numpy as np
import warp as wp
from scipy import ndimage
import eyewp, vortex
from cloudwp import device, textures, tex, soft

HERE = os.path.dirname(os.path.abspath(__file__))
H = 1.2                                                       # metres of a cell
N = (320, 320, 96)                                            # cells along x, y, z (each can be halved three times: the pressure needs it)
LO = np.array((vortex.EYE_AXIS[0] - 192.0, vortex.EYE_AXIS[1] - 192.0, 162.0))
SH = .5                                                       # metres of a voxel of the castle
FPS = 24.0
TS = 4.0                                                      # the air moves from here: every frame of the vortex shot (7 s on) comes from this sim
ORIGIN = wp.constant(wp.vec3(*(float(v) for v in LO)))
CELL = wp.constant(H)
AXIS = wp.constant(wp.vec2(*vortex.EYE_AXIS))
B = wp.constant(vortex.EYE_BASE)

HOLD = .22          # 1/s: the air is drawn back to the turn of the storm, so an eddy lives some 3 s
SETTLE = 9.0        # s: the cloud forms again, a torn shape lasts about this long
LOAD = 2.4          # m/s^2: cloud heavier than its level sinks
WARM = 6.0          # m/s^2: warm bubbles under the ceiling, the billows roll
HOT = 9.0           # m/s^2 per unit of the heat of a bolt
STIR = 5.0          # m/s^2: eddies in the cloud
WALL = 2.5          # m/s^2: eddies at the walls of the castle
EDDY = 3.6          # vorticity confinement: keeps the curls that the grid would lose
BLAST = 7.0         # 1/s: how fast the air of a bolt swells
CLING = .15         # 1/s: smoke near a wall is held at it, weakly: a stronger hold draws an even rim round the castle
WAKE, WAKE_AT = 3_000_000, 14.0                               # smoke particles; about as many in a cubic metre make the thickest smoke
CLOSE_LO, CLOSE_HI, CLOSE_CELL = (-81.0, -90.0, 150.0), (79.0, 74.0, 250.0), .6      # the box of the close shot


@wp.func
def at3(a: wp.array3d[float], p: wp.vec3) -> float:
    """trilinear at p in cells (a value sits at whole numbers), outside: the nearest edge"""
    x = wp.clamp(p[0], 0.0, float(a.shape[2]) - 1.001); y = wp.clamp(p[1], 0.0, float(a.shape[1]) - 1.001); z = wp.clamp(p[2], 0.0, float(a.shape[0]) - 1.001)
    i = int(x); j = int(y); k = int(z); u = x - float(i); v = y - float(j); w = z - float(k)
    low = wp.lerp(wp.lerp(a[k, j, i], a[k, j, i + 1], u), wp.lerp(a[k, j + 1, i], a[k, j + 1, i + 1], u), v)
    high = wp.lerp(wp.lerp(a[k + 1, j, i], a[k + 1, j, i + 1], u), wp.lerp(a[k + 1, j + 1, i], a[k + 1, j + 1, i + 1], u), v)
    return wp.lerp(low, high, w)


@wp.func
def at3v(a: wp.array3d[wp.vec3], p: wp.vec3) -> wp.vec3:
    x = wp.clamp(p[0], 0.0, float(a.shape[2]) - 1.001); y = wp.clamp(p[1], 0.0, float(a.shape[1]) - 1.001); z = wp.clamp(p[2], 0.0, float(a.shape[0]) - 1.001)
    i = int(x); j = int(y); k = int(z); u = x - float(i); v = y - float(j); w = z - float(k)
    low = wp.lerp(wp.lerp(a[k, j, i], a[k, j, i + 1], u), wp.lerp(a[k, j + 1, i], a[k, j + 1, i + 1], u), v)
    high = wp.lerp(wp.lerp(a[k + 1, j, i], a[k + 1, j, i + 1], u), wp.lerp(a[k + 1, j + 1, i], a[k + 1, j + 1, i + 1], u), v)
    return wp.lerp(low, high, w)


@wp.func
def tile(a: wp.array3d[wp.vec3], p: wp.vec3) -> wp.vec3:
    """trilinear and tiling, one tile = 1"""
    n = a.shape[0]
    x = (p[0] - wp.floor(p[0])) * float(n); y = (p[1] - wp.floor(p[1])) * float(n); z = (p[2] - wp.floor(p[2])) * float(n)
    i = int(x) % n; j = int(y) % n; k = int(z) % n
    u = x - wp.floor(x); v = y - wp.floor(y); w = z - wp.floor(z)
    i1 = (i + 1) % n; j1 = (j + 1) % n; k1 = (k + 1) % n
    low = wp.lerp(wp.lerp(a[k, j, i], a[k, j, i1], u), wp.lerp(a[k, j1, i], a[k, j1, i1], u), v)
    high = wp.lerp(wp.lerp(a[k1, j, i], a[k1, j, i1], u), wp.lerp(a[k1, j1, i], a[k1, j1, i1], u), v)
    return wp.lerp(low, high, w)


@wp.func
def world(p: wp.vec3) -> wp.vec3:
    return ORIGIN + (p + wp.vec3(0.5, 0.5, 0.5)) * CELL


@wp.func
def cells(x: wp.vec3) -> wp.vec3:
    return (x - ORIGIN) / CELL - wp.vec3(0.5, 0.5, 0.5)


@wp.func
def outside(p: wp.vec3, nx: int, ny: int, nz: int) -> bool:
    return p[0] < 0.0 or p[1] < 0.0 or p[2] < 0.0 or p[0] > float(nx - 1) or p[1] > float(ny - 1) or p[2] > float(nz - 1)


@wp.func
def solid(sdf: wp.array3d[float], slo: wp.vec3, x: wp.vec3, off: float) -> float:
    """metres to the castle (minus = inside), the castle off metres above its final place. 10 = far"""
    q = (x - wp.vec3(0.0, 0.0, off) - slo) / SH - wp.vec3(0.5, 0.5, 0.5)
    if outside(q, sdf.shape[2], sdf.shape[1], sdf.shape[0]):
        return 10.0
    return at3(sdf, q)


@wp.func
def outward(sdf: wp.array3d[float], slo: wp.vec3, x: wp.vec3, off: float) -> wp.vec3:
    dx = wp.vec3(0.8, 0.0, 0.0); dy = wp.vec3(0.0, 0.8, 0.0); dz = wp.vec3(0.0, 0.0, 0.8)
    return wp.normalize(wp.vec3(solid(sdf, slo, x + dx, off) - solid(sdf, slo, x - dx, off),
                                solid(sdf, slo, x + dy, off) - solid(sdf, slo, x - dy, off),
                                solid(sdf, slo, x + dz, off) - solid(sdf, slo, x - dz, off)))


@wp.func
def wind(x: wp.vec3) -> wp.vec3:
    """the undisturbed storm, m/s: the great turn"""
    a = x[0] - AXIS[0]; b = x[1] - AXIS[1]; turn = eyewp.spin(wp.sqrt(a * a + b * b) + 0.5)
    return wp.vec3(-turn * b, turn * a, 0.0)


@wp.func
def turned(x: wp.vec3, dt: float) -> wp.vec3:
    """where the undisturbed storm takes the air at x in dt seconds"""
    a = x[0] - AXIS[0]; b = x[1] - AXIS[1]; by = eyewp.spin(wp.sqrt(a * a + b * b) + 0.5) * dt
    c = wp.cos(by); s = wp.sin(by)
    return wp.vec3(AXIS[0] + a * c - b * s, AXIS[1] + a * s + b * c, x[2])


@wp.func
def back(u: wp.array3d[wp.vec3], here: wp.vec3, dt: float) -> wp.vec3:
    """where (cells) the air of the cell here was dt ago (midpoint rule); its speed = the great turn + u"""
    mid = here - (wind(world(here)) + at3v(u, here)) * (0.5 * dt / CELL)
    return here - (wind(world(mid)) + at3v(u, mid)) * (dt / CELL)


@wp.kernel
def move(u: wp.array3d[wp.vec3], dt: float, out: wp.array3d[wp.vec3]):
    k, j, i = wp.tid()
    here = wp.vec3(float(i), float(j), float(k))
    p = back(u, here, dt)
    if outside(p, u.shape[2], u.shape[1], u.shape[0]):
        out[k, j, i] = wp.vec3(0.0, 0.0, 0.0)
    else:
        v = at3v(u, p); x = world(p); a = x[0] - AXIS[0]; b = x[1] - AXIS[1]; by = eyewp.spin(wp.sqrt(a * a + b * b) + 0.5) * dt      # it turns with the storm
        c = wp.cos(by); s = wp.sin(by)
        out[k, j, i] = wp.vec3(v[0] * c - v[1] * s, v[0] * s + v[1] * c, v[2])


@wp.kernel
def curl(u: wp.array3d[wp.vec3], out: wp.array3d[wp.vec3]):
    k, j, i = wp.tid()
    l = max(i - 1, 0); r = min(i + 1, u.shape[2] - 1); d = max(j - 1, 0); t = min(j + 1, u.shape[1] - 1); b = max(k - 1, 0); f = min(k + 1, u.shape[0] - 1)
    dx = (u[k, j, r] - u[k, j, l]) / (2.0 * CELL); dy = (u[k, t, i] - u[k, d, i]) / (2.0 * CELL); dz = (u[f, j, i] - u[b, j, i]) / (2.0 * CELL)
    out[k, j, i] = wp.vec3(dy[2] - dz[1], dz[0] - dx[2], dx[1] - dy[0])


@wp.kernel
def force(u: wp.array3d[wp.vec3], w: wp.array3d[wp.vec3], cloud: wp.array3d[float], mean: wp.array[float], heat: wp.array3d[float], sdf: wp.array3d[float], slo: wp.vec3,
          off: float, vz: float, t: float, dt: float, heaps: wp.array3d[float], eddies: wp.array3d[wp.vec3], out: wp.array3d[wp.vec3], mask: wp.array3d[wp.int32]):
    k, j, i = wp.tid()
    x = world(wp.vec3(float(i), float(j), float(k)))
    d = solid(sdf, slo, x, off)
    castle = wp.vec3(0.0, 0.0, vz) - wind(x)          # the walls, as u sees them
    mask[k, j, i] = 0
    if d <= 0.0:
        mask[k, j, i] = 1; out[k, j, i] = castle
        return
    v = u[k, j, i]
    near = min(min(min(i, u.shape[2] - 1 - i), min(j, u.shape[1] - 1 - j)), min(k, u.shape[0] - 1 - k))
    if near < 2:
        out[k, j, i] = wp.vec3(0.0, 0.0, 0.0)   # the faces of the box are the undisturbed storm: free there, the pressure blows up
        return
    edge = wp.clamp(1.0 - float(near) / 14.0, 0.0, 1.0)
    v *= wp.exp(-dt * (HOLD + 5.0 * edge * edge))       # an eddy dies away, faster near them
    l = max(i - 1, 0); r = min(i + 1, u.shape[2] - 1); q = max(j - 1, 0); s = min(j + 1, u.shape[1] - 1); b = max(k - 1, 0); f = min(k + 1, u.shape[0] - 1)
    n = wp.vec3(wp.length(w[k, j, r]) - wp.length(w[k, j, l]), wp.length(w[k, s, i]) - wp.length(w[k, q, i]), wp.length(w[f, j, i]) - wp.length(w[b, j, i]))
    spun = w[k, j, i]; fast = wp.length(spun)
    if fast > 1.2:
        spun *= 1.2 / fast                      # it may not feed itself
    v += wp.cross(wp.normalize(n), spun) * (EDDY * CELL * dt * (1.0 - edge))
    dens = cloud[k, j, i]
    bubble = tex(heaps, wp.vec3(x[0] / 120.0, x[1] / 120.0, x[2] / 120.0 - t * 0.02)) - 0.45
    lift = WARM * bubble * soft(B - 34.0, B - 12.0, x[2]) * soft(B + 40.0, B + 14.0, x[2])
    v += wp.vec3(0.0, 0.0, (HOT * heat[k, j, i] + lift - LOAD * (dens - mean[k])) * dt)
    stir = wp.clamp(dens * 3.0, 0.0, 1.0)
    if stir > 0.0:
        v += (tile(eddies, x / 75.0 + wp.vec3(0.0, 0.0, t * 0.03)) + tile(eddies, x / 31.0 - wp.vec3(t * 0.05, 0.0, 0.0)) * 0.6) * (STIR * stir * dt)
    if d < 10.0:
        v += tile(eddies, (x - wp.vec3(0.0, 0.0, off)) / 22.0 + wp.vec3(0.0, 0.0, t * 0.14)) * (WALL * (1.0 - d / 10.0) * dt)
    out[k, j, i] = wp.lerp(v, castle, soft(1.8, 0.2, d))      # the air sticks to the walls and goes with them


@wp.kernel
def charge(points: wp.array[wp.vec3], gain: wp.array[float], src: wp.array3d[float]):
    """the channel of a bolt: points a metre apart, each a ball of 3 m"""
    n, a, b, c = wp.tid()
    p = cells(points[n])
    i = int(wp.floor(p[0])) + a - 3; j = int(wp.floor(p[1])) + b - 3; k = int(wp.floor(p[2])) + c - 3
    if i < 0 or j < 0 or k < 0 or i >= src.shape[2] or j >= src.shape[1] or k >= src.shape[0]:
        return
    r = wp.length(world(wp.vec3(float(i), float(j), float(k))) - points[n]) / 3.0
    wp.atomic_add(src, k, j, i, gain[n] * wp.exp(-r * r) / 5.3)              # 5.3 = balls that overlap at a point of the line


@wp.kernel
def diverge(u: wp.array3d[wp.vec3], src: wp.array3d[float], out: wp.array3d[float]):
    k, j, i = wp.tid()
    l = max(i - 1, 0); r = min(i + 1, u.shape[2] - 1); d = max(j - 1, 0); t = min(j + 1, u.shape[1] - 1); b = max(k - 1, 0); f = min(k + 1, u.shape[0] - 1)
    out[k, j, i] = (u[k, j, r][0] - u[k, j, l][0] + u[k, t, i][1] - u[k, d, i][1] + u[f, j, i][2] - u[b, j, i][2]) / (2.0 * CELL) - BLAST * src[k, j, i]


# ---------------------------------------------------------------- pressure: multigrid (a wall pushes back as much as the cell, outside the box it is open)
@wp.func
def press(p: wp.array3d[float], mask: wp.array3d[wp.int32], k: int, j: int, i: int, here: float) -> float:
    if k < 0 or j < 0 or i < 0 or k >= p.shape[0] or j >= p.shape[1] or i >= p.shape[2]:
        return 0.0
    if mask[k, j, i] == 1:
        return here
    return p[k, j, i]


@wp.func
def around(p: wp.array3d[float], mask: wp.array3d[wp.int32], k: int, j: int, i: int, c: float) -> float:
    s = press(p, mask, k, j, i - 1, c) + press(p, mask, k, j, i + 1, c) + press(p, mask, k, j - 1, i, c)
    return s + press(p, mask, k, j + 1, i, c) + press(p, mask, k - 1, j, i, c) + press(p, mask, k + 1, j, i, c)


@wp.kernel
def relax(p: wp.array3d[float], rhs: wp.array3d[float], mask: wp.array3d[wp.int32], h: float, out: wp.array3d[float]):
    k, j, i = wp.tid()
    c = p[k, j, i]
    out[k, j, i] = c + 0.85 * ((around(p, mask, k, j, i, c) - rhs[k, j, i] * h * h) / 6.0 - c)


@wp.kernel
def residual(p: wp.array3d[float], rhs: wp.array3d[float], mask: wp.array3d[wp.int32], h: float, out: wp.array3d[float]):
    k, j, i = wp.tid()
    if mask[k, j, i] == 1:
        out[k, j, i] = 0.0
        return
    c = p[k, j, i]
    out[k, j, i] = rhs[k, j, i] - (around(p, mask, k, j, i, c) - 6.0 * c) / (h * h)


@wp.kernel
def shrink(a: wp.array3d[float], out: wp.array3d[float]):
    k, j, i = wp.tid()
    s = float(0.0)
    for n in range(8):
        s += a[2 * k + (n >> 2), 2 * j + ((n >> 1) & 1), 2 * i + (n & 1)]
    out[k, j, i] = s / 8.0


@wp.kernel
def shrink_mask(a: wp.array3d[wp.int32], out: wp.array3d[wp.int32]):
    k, j, i = wp.tid()
    s = 0
    for n in range(8):
        s += a[2 * k + (n >> 2), 2 * j + ((n >> 1) & 1), 2 * i + (n & 1)]
    out[k, j, i] = 1 if s >= 5 else 0


@wp.kernel
def grow(coarse: wp.array3d[float], p: wp.array3d[float]):
    k, j, i = wp.tid()
    p[k, j, i] += at3(coarse, wp.vec3(float(i) * 0.5 - 0.25, float(j) * 0.5 - 0.25, float(k) * 0.5 - 0.25))


@wp.kernel
def project(u: wp.array3d[wp.vec3], p: wp.array3d[float], mask: wp.array3d[wp.int32], out: wp.array3d[wp.vec3]):
    k, j, i = wp.tid()
    if mask[k, j, i] == 1:
        out[k, j, i] = u[k, j, i]
        return
    c = p[k, j, i]
    g = wp.vec3(press(p, mask, k, j, i + 1, c) - press(p, mask, k, j, i - 1, c), press(p, mask, k, j + 1, i, c) - press(p, mask, k, j - 1, i, c),
                press(p, mask, k + 1, j, i, c) - press(p, mask, k - 1, j, i, c))
    out[k, j, i] = u[k, j, i] - g / (2.0 * CELL)


# ---------------------------------------------------------------- what the air carries
@wp.kernel
def carry(u: wp.array3d[wp.vec3], D: wp.array3d[wp.vec3], heat: wp.array3d[float], src: wp.array3d[float], sdf: wp.array3d[float], slo: wp.vec3,
          off: float, dt: float, outD: wp.array3d[wp.vec3], outh: wp.array3d[float]):
    k, j, i = wp.tid()
    here = wp.vec3(float(i), float(j), float(k))
    x = world(here)
    d = solid(sdf, slo, x, off)
    if d <= 0.0:
        p = here + outward(sdf, slo, x, off) * (-d / CELL + 1.5)          # a cell in the wall holds what is just outside it
    else:
        p = back(u, here, dt)
    if outside(p, D.shape[2], D.shape[1], D.shape[0]):
        outD[k, j, i] = wp.vec3(0.0, 0.0, 0.0); outh[k, j, i] = 0.0
    else:
        outD[k, j, i] = (turned(world(p) + at3v(D, p), dt) - x) * wp.exp(-dt / SETTLE)
        outh[k, j, i] = wp.min(at3(heat, p) * wp.exp(-dt / 1.1) + src[k, j, i] * dt * 8.0, 1.0)


@wp.kernel
def weigh(D: wp.array3d[wp.vec3], t: float, hole: float, heaps: wp.array3d[float], flow: wp.array3d[float], out: wp.array3d[float]):
    """the cloud on the grid of the air: what is heavy"""
    k, j, i = wp.tid()
    out[k, j, i] = eyewp.cloud(world(wp.vec3(float(i), float(j), float(k))) + D[k, j, i], t, hole, heaps, flow)[0]


@wp.kernel
def layers(cloud: wp.array3d[float], out: wp.array[float]):
    """the mean cloud of every level: what the air of that level weighs as a whole"""
    k, j, i = wp.tid()
    wp.atomic_add(out, k, cloud[k, j, i] / float(cloud.shape[1] * cloud.shape[2]))


@wp.kernel
def drift(u: wp.array3d[wp.vec3], sdf: wp.array3d[float], slo: wp.vec3, off: float, vz: float, shed: float, t: float, dt: float, step: int,
          points: wp.array[wp.vec3], heaps: wp.array3d[float], pos: wp.array[wp.vec3], age: wp.array[float], life: wp.array[float]):
    """smoke at the castle: the air rushing over a cold wall makes it, the wall holds it for a while, then it streams off"""
    i = wp.tid()
    state = wp.rand_init(step, i)
    x = pos[i]; a = age[i] + dt
    if a < life[i]:
        mid = x + (wind(x) + at3v(u, cells(x))) * (0.5 * dt)
        x += (wind(mid) + at3v(u, cells(mid))) * dt
        d = solid(sdf, slo, x, off)
        if d < 0.4:
            x += outward(sdf, slo, x, off) * (0.4 - d)
        elif d < 3.0:
            x -= outward(sdf, slo, x, off) * ((d - 1.4) * CLING * dt)
    elif wp.randf(state) < dt / 0.7:
        p = points[wp.randi(state, 0, points.shape[0])] + wp.vec3(0.0, 0.0, off)
        out = outward(sdf, slo, p, off)
        p += out * (0.4 + 5.0 * wp.randf(state) * wp.randf(state))
        if solid(sdf, slo, p, off) > 0.25:
            rush = wp.length(wind(p) + at3v(u, cells(p + out * 2.0)) - wp.vec3(0.0, 0.0, vz))
            patch = soft(0.72, 0.86, tex(heaps, (p - wp.vec3(0.0, 0.0, off)) / 24.0 + wp.vec3(0.0, 0.0, t * 0.09)))      # in streaks, not all over
            if wp.randf(state) < shed * patch * (0.15 + 0.85 * soft(1.0, 9.0, rush)):
                x = p; a = 0.0; life[i] = 3.0 + 5.0 * wp.randf(state)
    pos[i] = x; age[i] = a


@wp.kernel
def splat(pos: wp.array[wp.vec3], age: wp.array[float], life: wp.array[float], lo: wp.vec3, h: float, wake: wp.array3d[float]):
    i = wp.tid()
    a = age[i]
    if a >= life[i]:
        return
    w = wp.min(wp.min(a / 1.2, (life[i] - a) / 1.5), 1.0)          # fades in and out, never pops
    q = (pos[i] - lo) / h - wp.vec3(0.5, 0.5, 0.5)
    i0 = int(wp.floor(q[0])); j0 = int(wp.floor(q[1])); k0 = int(wp.floor(q[2]))
    if i0 < 0 or j0 < 0 or k0 < 0 or i0 >= wake.shape[2] - 1 or j0 >= wake.shape[1] - 1 or k0 >= wake.shape[0] - 1:
        return
    u = q[0] - float(i0); v = q[1] - float(j0); s = q[2] - float(k0)
    for n in range(8):
        di = n & 1; dj = (n >> 1) & 1; dk = (n >> 2) & 1
        wp.atomic_add(wake, k0 + dk, j0 + dj, i0 + di, w * (u if di else 1.0 - u) * (v if dj else 1.0 - v) * (s if dk else 1.0 - s))


# ---------------------------------------------------------------- the grids of a frame
@wp.kernel
def fill(lo: wp.vec3, h: float, t: float, hole: float, heaps: wp.array3d[float], flow: wp.array3d[float], D: wp.array3d[wp.vec3], heat: wp.array3d[float],
         out: wp.array3d[float], tone: wp.array3d[float]):
    """eyewp.fill, with the cloud where the simulation has taken it"""
    k, j, i = wp.tid()
    x = lo + wp.vec3(float(i) + 0.5, float(j) + 0.5, float(k) + 0.5) * h
    q = cells(x)
    edge = wp.min(wp.min(wp.min(q[0], float(D.shape[2] - 1) - q[0]), wp.min(q[1], float(D.shape[1] - 1) - q[1])), wp.min(q[2], float(D.shape[0] - 1) - q[2]))
    w = soft(0.0, 14.0, edge)                        # past the box of the sim: the undisturbed storm
    a = eyewp.cloud(x + at3v(D, q) * w, t, hole, heaps, flow)
    d = a[0]                                          # the cloud at a bolt stays: the flash needs something to light
    tn = a[1]
    ax = x[0] - AXIS[0]; ay = x[1] - AXIS[1]
    if x[2] < B - 8.0:                                  # scud: thin torn wisps that run fast under the ceiling, the wind that one sees
        gust = wp.vec3(x[0] - 11.0 * t, x[1] + 6.0 * t, x[2] * 2.6)
        s = soft(0.60, 0.80, 0.55 * tex(heaps, gust / 96.0) + 0.45 * tex(heaps, gust / 27.0 + wp.vec3(0.0, 0.0, t * 0.05)))
        s *= soft(B - 34.0, B - 24.0, x[2]) * soft(B - 8.0, B - 16.0, x[2]) * soft(26.0, 48.0, wp.sqrt(ax * ax + ay * ay)) * 0.3
        if s > d:
            d = s; tn = 0.7
    out[k, j, i] = d
    tone[k, j, i] = tn


@wp.kernel
def smoke(lo: wp.vec3, h: float, wake: wp.array3d[float], sdf: wp.array3d[float], slo: wp.vec3, off: float, out: wp.array3d[float], smk: wp.array3d[float]):
    """the particles become a grid of their own (vsky.py gives it its weight and colour); no cloud and no smoke inside the walls"""
    k, j, i = wp.tid()
    clear = soft(-0.6, 0.5, solid(sdf, slo, lo + wp.vec3(float(i) + 0.5, float(j) + 0.5, float(k) + 0.5) * h, off))
    smk[k, j, i] = soft(0.1, 1.2, wake[k, j, i] / (h * h * h * WAKE_AT)) * clear      # low threshold: the thin trails stay
    out[k, j, i] *= clear


@wp.kernel
def occlude(d: wp.array3d[float], lo: wp.vec3, h: float, sdf: wp.array3d[float], slo: wp.vec3, off: float, out: wp.array3d[float]):
    """the cloud as the light sees it: the castle stands in the way and throws its shadow on the smoke"""
    k, j, i = wp.tid()
    out[k, j, i] = d[k, j, i]
    if solid(sdf, slo, lo + wp.vec3(float(i) + 0.5, float(j) + 0.5, float(k) + 0.5) * h, off) < 0.0:
        out[k, j, i] = 6.0


def castle(points):
    """points on the surfaces -> signed distance on a voxel grid (z, y, x), its corner"""
    slo = points.min(0) - 10.0; shape = np.ceil((points.max(0) + 10.0 - slo) / SH).astype(int)
    occ = np.zeros(shape[::-1], bool); i = ((points - slo) / SH).astype(int); occ[i[:, 2], i[:, 1], i[:, 0]] = True
    occ = ndimage.binary_fill_holes(ndimage.binary_closing(occ, iterations=1))
    d = (ndimage.distance_transform_edt(~occ) - ndimage.distance_transform_edt(occ)) * SH
    return np.clip(d, -10, 10).astype(np.float32), slo, occ


def swirls(flow, dev):
    """a tile of divergence-free eddies (rms 1): the curl of three copies of the noise"""
    f = flow.numpy(); P = [f, np.roll(f, (37, 71, 13), (0, 1, 2)), np.roll(f, (83, 19, 59), (0, 1, 2))]
    d = lambda a, axis: np.roll(a, -1, axis) - np.roll(a, 1, axis)                # axes of the arrays: z, y, x
    c = np.stack((d(P[2], 1) - d(P[1], 0), d(P[0], 0) - d(P[2], 2), d(P[1], 2) - d(P[0], 1)), -1)
    return wp.array(c / np.sqrt((c ** 2).sum(-1).mean()), dtype=wp.vec3, device=dev)


def bolts():
    """every lightning of the storm as the air feels it: (second of the sim, points a metre apart, strength)"""
    def line(points):
        out = []
        for a, b in zip(points, points[1:]):
            out += [a + (b - a) * s for s in np.linspace(0, 1, max(int(np.linalg.norm(b - a)), 1), endpoint=False)]
        return np.array(out, np.float32)
    short = lambda p: line(np.array(p, float) + np.array(((-5, -4, 4), (1, 0, 0), (4, 5, -4)), float))      # a flash at a point: a short fork
    out = [(s, line(np.array(P, float)), g) for s, P, g, _ in vortex.EYE_INTRA] + [(s[0], short(s[1]), s[3]) for s in vortex.EYE_STRIKES]
    out += [(vortex.close_time(s), line(np.array(P, float)), g) for s, P, g, _ in vortex.CLOSE_INTRA]
    out += [(vortex.close_time(s[0]), short(s[1]), s[3]) for s in vortex.CLOSE_STRIKES]
    return out


class Sim:
    def __init__(self, dev):
        self.dev = dev; self.heaps, self.flow = textures(dev); self.eddies = swirls(self.flow, dev)
        points = np.load(os.path.join(HERE, "tmp", "castle2_points.npy")) + vortex.SHIFT
        d, slo, self.occ = castle(points)
        self.sdf = wp.array(d, dtype=wp.float32, device=dev); self.slo = wp.vec3(*(float(v) for v in slo))
        self.points = wp.array(points.astype(np.float32), dtype=wp.vec3, device=dev)
        zeros = lambda kind, s=N[::-1]: wp.zeros(s, dtype=kind, device=dev)
        self.u, self.u2, self.w, self.D, self.D2 = (zeros(wp.vec3) for _ in range(5))
        self.heat, self.heat2, self.src, self.cloud = (zeros(wp.float32) for _ in range(4))
        shapes = [tuple(n >> level for n in N[::-1]) for level in range(4)]
        self.p, self.p2, self.rhs, self.res = ([zeros(wp.float32, s) for s in shapes] for _ in range(4))
        self.mask = [zeros(wp.int32, s) for s in shapes]
        self.mean = wp.zeros(N[2], dtype=wp.float32, device=dev)
        self.pos = wp.zeros(WAKE, dtype=wp.vec3, device=dev); self.age, self.life = (wp.zeros(WAKE, dtype=wp.float32, device=dev) for _ in range(2))
        self.bolts = bolts(); self.t = TS; self.steps = 0              # the air starts as the undisturbed storm: u = 0

    def run(self, kernel, inputs, outputs, shape=None):
        wp.launch(kernel, shape or self.u.shape, inputs=inputs, outputs=outputs, device=self.dev)

    def smooth(self, level, sweeps):
        h = H * (1 << level); s = self.p[level].shape
        for _ in range(sweeps // 2):
            self.run(relax, [self.p[level], self.rhs[level], self.mask[level], h], [self.p2[level]], s)
            self.run(relax, [self.p2[level], self.rhs[level], self.mask[level], h], [self.p[level]], s)

    def solve(self):
        """one V-cycle on rhs[0], starting from the pressure of the last step"""
        for level in range(1, 4):
            self.run(shrink_mask, [self.mask[level - 1]], [self.mask[level]], self.mask[level].shape)
        for level in range(3):
            self.smooth(level, 4)
            self.run(residual, [self.p[level], self.rhs[level], self.mask[level], H * (1 << level)], [self.res[level]], self.p[level].shape)
            self.run(shrink, [self.res[level]], [self.rhs[level + 1]], self.p[level + 1].shape); self.p[level + 1].zero_()
        self.smooth(3, 40)
        for level in (2, 1, 0):
            self.run(grow, [self.p[level + 1]], [self.p[level]], self.p[level].shape)
            self.smooth(level, 4)

    def step(self, t):
        dt = t - self.t; off = vortex.rise(t); vz = (off - vortex.rise(self.t)) / dt; self.t = t; self.steps += 1
        self.run(move, [self.u, dt], [self.u2]); self.u, self.u2 = self.u2, self.u
        self.run(curl, [self.u], [self.w])
        self.src.zero_()
        live = [(P, g) for start, P, g in self.bolts if start <= t < start + .12]
        if live:
            P = np.concatenate([p for p, _ in live]); g = np.concatenate([np.full(len(p), g, np.float32) for p, g in live])
            wp.launch(charge, (len(P), 7, 7, 7), [wp.array(P, dtype=wp.vec3, device=self.dev), wp.array(g, dtype=wp.float32, device=self.dev)], [self.src], device=self.dev)
        if self.steps % 3 == 1:
            self.run(weigh, [self.D, t, hole_at(t), self.heaps, self.flow], [self.cloud])
            self.mean.zero_(); self.run(layers, [self.cloud], [self.mean])
        self.run(force, [self.u, self.w, self.cloud, self.mean, self.heat, self.sdf, self.slo, off, vz, t, dt, self.heaps, self.eddies], [self.u2, self.mask[0]]); self.u, self.u2 = self.u2, self.u
        self.run(diverge, [self.u, self.src], [self.rhs[0]])
        self.solve()
        self.run(project, [self.u, self.p[0], self.mask[0]], [self.u2]); self.u, self.u2 = self.u2, self.u
        self.run(carry, [self.u, self.D, self.heat, self.src, self.sdf, self.slo, off, dt], [self.D2, self.heat2])
        self.D, self.D2 = self.D2, self.D; self.heat, self.heat2 = self.heat2, self.heat
        shed = min(max((75.0 - off) / 35.0, 0.0), 1.0) * min(max(-vz / 5.0, .45), 1.0)      # it takes smoke with it once it is down in the cloud, most when fast
        wp.launch(drift, WAKE, [self.u, self.sdf, self.slo, off, vz, shed, t, dt, self.steps, self.points, self.heaps], [self.pos, self.age, self.life], device=self.dev)

    def step_to(self, t):
        while self.t < t - 1e-6:
            self.step(min(t, self.t + 1.0 / FPS))

    def frame(self, lo, hi, h, flashes, inside):
        """the arrays of eyewp.frame for the box lo..hi at the time of the sim, plus f2 and the smoke; flashes = vortex.eye_flashes or close_flashes, inside = vortex.intra"""
        dev = self.dev; t = self.t; size = hi - lo; off = vortex.rise(t)
        shape = lambda cell: tuple(int(v) for v in np.round(size / cell).astype(int)[::-1])
        corner = wp.vec3(*(float(v) for v in lo))
        zeros = lambda cell: wp.zeros(shape(cell), dtype=wp.float32, device=dev)
        both = []
        for cell in (h, 2 * h):
            d, tone, wake, smk = (zeros(cell) for _ in range(4))
            wp.launch(fill, d.shape, [corner, cell, t, hole_at(t), self.heaps, self.flow, self.D, self.heat], [d, tone], device=dev)
            wp.launch(splat, WAKE, [self.pos, self.age, self.life, corner, cell], [wake], device=dev)
            wp.launch(smoke, d.shape, [corner, cell, wake, self.sdf, self.slo, off], [d, smk], device=dev)
            both.append((d, tone, smk))
        (fine, _, trail), (rough, tone, _) = both
        sun, f0, f1, shade = (zeros(2 * h) for _ in range(4))
        wp.launch(occlude, rough.shape, [rough, corner, 2 * h, self.sdf, self.slo, off], [shade], device=dev)
        (_, a, _), b, _ = flashes
        wp.launch(eyewp.light, rough.shape, [shade, corner, 2 * h, wp.vec3(*a), wp.vec3(*b)], [sun, f0, f1], device=dev)
        f2 = zeros(2 * h); i, points, reach = inside
        if i > .02:
            wp.launch(eyewp.channel, rough.shape, [shade, corner, 2 * h, wp.array(points, dtype=wp.vec3, device=dev), float(reach)], [f2], device=dev)
        return (lo, h, *(x.numpy() for x in (fine, sun, tone, f0, f1, f2, trail)))


def hole_at(t):
    return float(np.interp(t, vortex.EYE_OPEN[:, 0], vortex.EYE_OPEN[:, 1]))


def ready():
    """not beside a game: the graphics driver restarts and both die. SIMDEV=cpu: a test frame on the processor meanwhile"""
    if os.environ.get("SIMDEV"):
        return os.environ["SIMDEV"]
    while device() == "cpu":
        print("NOTE waits for a game", time.strftime("%H:%M"), flush=True); time.sleep(30)
    return "cuda:0"


def close_box():
    step = 2 * CLOSE_CELL
    return tuple(np.round(np.array(v) / step) * step for v in (CLOSE_LO, CLOSE_HI))


def main(vout, iout, only=None):
    os.makedirs(vout, exist_ok=True); os.makedirs(iout, exist_ok=True); sim = Sim(ready())
    def q(x):
        assert x.max() <= 1.001, x.max(); return (x.transpose(2, 1, 0).clip(0, 1) * 255 + .5).astype(np.uint8)
    close = lambda n: vortex.close_time(n / FPS)
    jobs = [(n / FPS, n, False) for n in range(168, 624)] + [(close(n), n, True) for n in range(583, 876)]
    for t, n, under in sorted(jobs):
        if only and n not in only:
            continue
        ready(); s = time.time(); sim.step_to(t)
        lo, hi = close_box() if under else eyewp.box(t)
        flashes = vortex.close_flashes(n / FPS) if under else vortex.eye_flashes(t)
        inside = vortex.intra(n / FPS, vortex.CLOSE_INTRA if under else vortex.EYE_INTRA)
        lo, h, d, sun, tone, f0, f1, f2, smk = sim.frame(lo, hi, CLOSE_CELL if under else eyewp.CELL, flashes, inside); assert all(np.isfinite(v).all() for v in (d, sun, tone, f0, f1, f2, smk))
        np.savez_compressed(os.path.join(iout if under else vout, f"d{n:05d}.npz"), d=q(d), sun=q(sun), tone=q(tone / 2), f0=q(f0), f1=q(f1), f2=q(f2), s=q(smk), lo=lo, h=h, hc=2 * h)
        print(f"frame {n}{' close' if under else ''}: {time.time() - s:.1f} s, castle {vortex.rise(t):.0f} m up", flush=True)


def check():
    sim = Sim(ready())
    flat = lambda a: (a * 255).astype(np.uint8)
    top, side = flat(sim.occ.any(0)), flat(sim.occ.any(1))[::-1]
    wide = max(top.shape[1], side.shape[1]); pad = lambda a: np.pad(a, ((0, 4), (0, wide - a.shape[1])))
    cv2.imwrite(os.path.join(HERE, "tmp", "castle2_voxels.png"), np.vstack((pad(top), pad(side))))
    s = time.time(); sim.step_to(14.57); wp.synchronize(); took = (time.time() - s) / sim.steps
    # a lightning strikes at 14.6: the same steps with it and without it
    keep = [a.numpy().copy() for a in (sim.u, sim.D, sim.heat, sim.p[0])]; then = sim.t, sim.steps, sim.bolts
    def redo(bolts_):
        for a, v in zip((sim.u, sim.D, sim.heat, sim.p[0]), keep):
            a.assign(v)
        sim.t, sim.steps, sim.bolts = then[0], then[1], bolts_
        sim.step_to(14.66); return sim.u.numpy().copy()
    calm, struck = redo([]), redo(then[2]); blow = np.linalg.norm(struck - calm, axis=-1).max()
    u, D, mask, dens = (a.numpy() for a in (sim.u, sim.D, sim.mask[0], sim.cloud))
    assert np.isfinite(u).all() and np.isfinite(D).all()
    sim.src.zero_(); sim.run(diverge, [sim.u, sim.src], [sim.rhs[0]]); div = np.abs(sim.rhs[0].numpy())
    inner = (slice(14, -14),) * 3; fluid = mask[inner] == 0
    own = u                                                                     # the speeds that are not the great turn
    mid = (slice(12, 56), slice(60, -60), slice(60, -60))                       # the layer of the cloud round the vortex
    heavy, light = dens[mid] > .5, dens[mid] < .05
    sinks = own[mid][..., 2][light].mean() - own[mid][..., 2][heavy].mean()
    moved = np.linalg.norm(D[mid], axis=-1)[dens[mid] > .1]
    # the castle takes the air along at its walls
    off = vortex.rise(sim.t); vz = (off - vortex.rise(sim.t - 1 / FPS)) * FPS
    corner = np.array([float(v) for v in sim.slo]) + (0, 0, off); sdf = sim.sdf.numpy()
    at_walls = np.argwhere((sdf > .2) & (sdf < 1.0))[::97][:, ::-1] * SH + corner
    c = ((at_walls - LO) / H).astype(int); c = c[((c >= 0) & (c < np.array(N))).all(1)]
    along = np.median(u[c[:, 2], c[:, 1], c[:, 0]][:, 2])
    pos, age, life = (a.numpy() for a in (sim.pos, sim.age, sim.life)); alive = age < life
    q = ((pos[alive] - corner) / SH).astype(int); n_alive = len(q)
    q = q[((q >= 0) & (q < np.array(sdf.shape[::-1]))).all(1)]; hug = (sdf[q[:, 2], q[:, 1], q[:, 0]] < 3.0).sum() / max(n_alive, 1)
    lo, hi = eyewp.box(sim.t); lo, h, d = sim.frame(lo, hi, eyewp.CELL, vortex.eye_flashes(sim.t), vortex.intra(sim.t, vortex.EYE_INTRA))[:3]
    deep = np.argwhere(sdf < -1.5)[::53][:, ::-1] * SH + corner
    c = ((deep - lo) / h).astype(int); c = c[((c >= 0) & (c < np.array(d.shape[::-1]))).all(1)]
    inside = float(d[c[:, 2], c[:, 1], c[:, 0]].mean()) if len(c) else 0.0
    print(f"{took:.2f} s a step; div {div[inner][fluid].mean():.3f}, fastest {np.linalg.norm(u, axis=-1).max():.1f} m/s, own speeds {np.sqrt((own[mid] ** 2).sum(-1).mean()):.1f} m/s, "
          f"cloud moved {np.median(moved):.1f} m (a tenth over {np.percentile(moved, 90):.1f}), heavy sinks by {sinks:.2f} m/s, the blow of a bolt {blow:.1f} m/s, "
          f"air at the walls {along:.1f} of {vz:.1f} m/s, smoke alive {alive.mean():.2f}, at the walls {hug:.2f}, cloud in the walls {inside:.3f}")
    assert div[inner][fluid].mean() < .2 and alive.mean() > .03          # smoke is born in a few streaks only
    assert np.percentile(moved, 90) > 4 and np.median(moved) < 25, "the sim does not shape the cloud, or tears it apart"
    assert sinks > .2 and blow > 1.0 and abs(along - vz) < 2.0 and hug > .2 and inside < .05
    print("eyesim ok")


if __name__ == "__main__":
    wp.init()
    if len(sys.argv) == 1:
        check()
    else:
        main(sys.argv[1], sys.argv[2], {int(v) for v in sys.argv[3].split(",")} if len(sys.argv) > 3 else None)
