"""The storm ceiling of the TYK vortex shot (7..26 s), on NVIDIA Warp: cloudwp.py for a camera that looks up into the eye. A level ceiling of storm cloud,
wound round an upright axis over the castle, with a black hole that opens as vortex.EYE_OPEN says and out of which the second castle comes. The wind turns
it clockwise on the screen, like the original. The grid covers what the camera sees; its cells stand still in the world, so nothing shimmers.
python eyewp.py OUTDIR FIRST LAST   -> OUTDIR/d00168.npz ... (frame at 24 a second), the same arrays as cloudwp.py
python eyewp.py                     -> self-check"""
import os, sys, time
import numpy as np
import warp as wp
import shots, vortex
from cloudwp import device, textures, tex, soft

CELL, NEAR, DEEP = 0.8, 164.8, 275.2                # metres of a fine cell; the heights between which there can be cloud
AXIS = wp.constant(wp.vec2(*vortex.EYE_AXIS))
B = wp.constant(vortex.EYE_BASE)
SUN = wp.constant(wp.vec3(*(float(v) for v in np.array((-.7, -.45, -.45)) / np.linalg.norm((-.7, -.45, -.45)))))      # to the dim light between the flashes


@wp.func
def spin(r: float) -> float:
    """turns of the wind, rad a second: a solid core, slower and slower outside it. On the screen about twice the original (4..9 degrees a second): owner's wish"""
    return 0.66 / (1.0 + (r / 65.0) * (r / 65.0))


@wp.func
def cloud(p: wp.vec3, t: float, hole: float, heaps: wp.array3d[float], flow: wp.array3d[float]) -> wp.vec2:
    """-> (density, tone)"""
    x = p[0] - AXIS[0]
    y = p[1] - AXIS[1]
    r = wp.sqrt(x * x + y * y) + 0.5
    th = wp.atan2(y, x)
    z = p[2]
    s = p / 140.0
    stir = wp.vec3(tex(flow, s), tex(flow, s + wp.vec3(0.31, 0.57, 0.11)), tex(flow, s + wp.vec3(0.73, 0.19, 0.43)))
    age = 8.0 + (t - 7.0)                                                    # back along the wind: where was this air
    rr = float(r)
    a = float(th)
    for _ in range(16):
        a -= spin(rr) * age / 16.0
        rr += 1.6 * rr / (rr + 40.0) * age / 16.0
    a -= 1.9 * wp.log((rr + 18.0) / 60.0)
    o = wp.vec3(rr * wp.cos(a), rr * wp.sin(a), z * 1.3) + stir * 20.0
    near = th - spin(r) * (t - 7.0)                                          # the small heaps only turn with the wind, so they are not drawn out
    od = wp.vec3(r * wp.cos(near), r * wp.sin(near), z * 1.3) + stir * 6.0

    zone = wp.exp(-(r / 170.0) * (r / 170.0))                                  # 1 = the vortex, 0 = the plain ceiling
    big = tex(heaps, o / 250.0)
    mid = tex(heaps, od / 84.0 + stir * 0.04)
    small = tex(heaps, od / 30.0 + stir * 0.08)
    arms = wp.cos(3.0 * a + 2.3 * tex(flow, o / 120.0))
    stria = tex(heaps, wp.vec3(a * 0.15915494, rr / 46.0, z / 84.0) + stir * 0.12) - 0.5     # thin bands along the wind: what shows that it turns
    out = (r - wp.max(hole, 9.0) - 11.0) / 9.0
    ring = wp.exp(-out * out)                                                # the lowered ring round the hole, there before it opens
    bands = wp.clamp(0.8 * arms + 1.7 * stria, -1.0, 1.0)                    # 1 = a ridge of the spiral, -1 = the groove beside it
    ridge = soft(-0.45, 0.45, bands)
    cover = 0.48 + 0.24 * tex(flow, o / 300.0 + wp.vec3(0.2, 0.4, 0.6)) + 0.72 * zone * bands + 0.75 * ring
    calm = 1.0 - 0.4 * zone
    base = B - 8.0 * ring - 10.0 * zone * bands - 10.0 * big * calm - 6.0 * mid * calm - 3.0 * small
    thick = 26.0 + 10.0 * ring
    body = cover + (0.55 * (big - 0.5) + 0.45 * (mid - 0.5)) * calm + 0.3 * (small - 0.5) - 0.47
    low = wp.clamp(body * 3.2, 0.0, 1.0) * soft(base - 1.5, base + 3.5, z) * soft(base + thick, base + thick * 0.55, z)
    rag = (11.0 * (small - 0.5) + 7.0 * (mid - 0.5)) * wp.clamp(hole / 12.0, 0.0, 1.0)      # the torn edge of the hole
    mouth = hole * (1.42 - 0.18 * soft(B, B + 30.0, z))
    low *= soft(mouth * 0.88, mouth * 1.08, r + rag)

    top = B + 32.0 - 12.0 * big - 6.0 * mid                                  # the darker ceiling above, seen through the gaps and up the hole
    high = wp.clamp((0.5 + 0.5 * tex(flow, o / 160.0) + 0.6 * mid + 0.3 * small - 0.55) * 1.8, 0.0, 1.0) * soft(top - 1.6, top + 5.0, z)
    high *= soft(mouth * 0.8, mouth, r + rag)

    dens = wp.max(low, high * 0.85)
    tone = 0.22 + 0.78 * soft(base + 19.0, base - 2.0, z)
    if high > low:
        tone = 0.16 * soft(top + 12.0, top - 2.0, z) + 0.06
    tone *= 1.0 - 0.82 * zone * (1.0 - ridge)                                # dark grooves, so the turning reads under a flash too
    tone *= 1.0 + 0.45 * ring
    tone *= 1.0 - 0.4 * soft(70.0, 190.0, r)                                  # the far ceiling is darker: the eye of the picture stays on the vortex
    core = (r + 0.5 * rag) / wp.max(hole * 1.3, 13.0)         # before the hole opens: a dim middle where it will be                                   # no light comes into the hole: the black eye
    tone *= 1.0 - 0.9 * wp.exp(-core * core * core * core)
    up = soft(B + 22.0, B + 50.0, z) * soft(mouth * 1.25, mouth * 0.85, r + rag)      # the haze up the hole, thicker the higher:
    if up > 0.0:                                                                   # the second castle waits in it and comes down out of it
        plug = up * (0.3 + 0.7 * soft(0.36, 0.66, 0.6 * tex(heaps, od / 44.0 + stir * 0.2) + 0.4 * tex(heaps, od / 17.0 + stir * 0.3)))
        if plug > dens:
            dens = plug
            tone = 0.1
    return wp.vec2(dens * soft(DEEP, DEEP - 6.0, z), tone)


@wp.kernel
def fill(lo: wp.vec3, h: float, t: float, hole: float, heaps: wp.array3d[float], flow: wp.array3d[float], out: wp.array3d[float], tone: wp.array3d[float]):
    k, j, i = wp.tid()
    a = cloud(lo + wp.vec3(float(i) + 0.5, float(j) + 0.5, float(k) + 0.5) * h, t, hole, heaps, flow)
    out[k, j, i] = a[0]
    tone[k, j, i] = a[1]


@wp.func
def through(d: wp.array3d[float], p: wp.vec3, to: wp.vec3, far: float, h: float) -> float:
    """cloud in the way from p (cells of h metres) along the unit vector to, far metres"""
    total = float(0.0)
    for n in range(20):
        at = p + to * (far * (float(n) + 0.6) / 20.0 / h)
        i = int(wp.floor(at[0] + 0.5)); j = int(wp.floor(at[1] + 0.5)); k = int(wp.floor(at[2] + 0.5))
        if i >= 0 and j >= 0 and k >= 0 and i < d.shape[2] and j < d.shape[1] and k < d.shape[0]:
            total += d[k, j, i]
    return total * far / 20.0


@wp.func
def scattered(amount: float) -> float:
    """cloudwp.scattered for a cloud five times as thick to the metre"""
    return 0.68 * wp.exp(-0.14 * amount) + 0.32 * wp.exp(-0.025 * amount)


@wp.func
def reaching(d: wp.array3d[float], p: wp.vec3, here: wp.vec3, light_at: wp.vec3, h: float) -> float:
    to = light_at - here
    far = wp.length(to)
    return scattered(through(d, p, to / (far + 1.0), wp.min(far, 130.0), h))


@wp.kernel
def light(d: wp.array3d[float], lo: wp.vec3, h: float, a: wp.vec3, b: wp.vec3, out_sun: wp.array3d[float], out_a: wp.array3d[float], out_b: wp.array3d[float]):
    k, j, i = wp.tid()
    p = wp.vec3(float(i), float(j), float(k))
    here = lo + (p + wp.vec3(0.5, 0.5, 0.5)) * h
    out_sun[k, j, i] = scattered(through(d, p, SUN, 70.0, h))
    out_a[k, j, i] = reaching(d, p, here, a, h)
    out_b[k, j, i] = reaching(d, p, here, b, h)


@wp.kernel
def channel(d: wp.array3d[float], lo: wp.vec3, h: float, points: wp.array[wp.vec3], reach: float, out: wp.array3d[float]):
    """what reaches every cell of the lightning channel inside the cloud, shadows of the cloud and falloff included"""
    k, j, i = wp.tid()
    p = wp.vec3(float(i), float(j), float(k))
    here = lo + (p + wp.vec3(0.5, 0.5, 0.5)) * h
    total = float(0.0)
    for n in range(points.shape[0]):
        r = wp.length(points[n] - here) / reach
        if r < 3.5:
            total += reaching(d, p, here, points[n], h) / (1.0 + r * r * r * r)
    out[k, j, i] = wp.min(total * 3.0 / float(points.shape[0]), 1.0)


def box(t):
    """-> lo, hi: the part of the layer that the camera sees"""
    eye, look, up, fov = shots.camera("vortex")(t); right = np.cross(look, up); v = np.tan(np.radians(fov) / 2) * .75
    rays = [look + right * x * v * 16 / 9 + up * y * v for x in (-1, 0, 1) for y in (-1, 0, 1)]
    assert eye[2] < NEAR - 8 and min(d[2] for d in rays) > .3, (t, eye[2])          # under the cloud, looking up
    P = np.array([eye[:2] + d[:2] * (z - eye[2]) / d[2] for d in rays for z in (NEAR, DEEP)])
    lo = np.maximum(P.min(0) - 8, np.array(vortex.EYE_AXIS) - 260); hi = np.minimum(P.max(0) + 8, np.array(vortex.EYE_AXIS) + 260)
    step = 2 * CELL                                  # whole cells of the light grid: the same cells in every frame
    return np.floor(np.array((*lo, NEAR)) / step + 1e-6) * step, np.ceil(np.array((*hi, DEEP)) / step - 1e-6) * step


def frame(t, dev, noise):
    """noise = textures(dev) -> corner, cell, fine density; sun, tone, f0, f1 (on a grid of twice the cell)"""
    lo, hi = box(t); size = hi - lo; h = CELL
    shape = lambda cell: tuple(int(v) for v in np.round(size / cell).astype(int)[::-1])
    hole = float(np.interp(t, vortex.EYE_OPEN[:, 0], vortex.EYE_OPEN[:, 1])); corner = wp.vec3(*(float(v) for v in lo))
    fine, spare = (wp.zeros(shape(h), dtype=wp.float32, device=dev) for _ in range(2))
    rough, tone, sun, f0, f1 = (wp.zeros(shape(2 * h), dtype=wp.float32, device=dev) for _ in range(5))
    wp.launch(fill, fine.shape, [corner, h, t, hole, *noise], [fine, spare], device=dev)
    wp.launch(fill, rough.shape, [corner, 2 * h, t, hole, *noise], [rough, tone], device=dev)
    (_, a, _), b, _ = vortex.eye_flashes(t)
    wp.launch(light, rough.shape, [rough, corner, 2 * h, wp.vec3(*a), wp.vec3(*b)], [sun, f0, f1], device=dev)
    return (lo, h, *(x.numpy() for x in (fine, sun, tone, f0, f1)))


def main(out, first, last):
    os.makedirs(out, exist_ok=True); dev = device(); noise = textures(dev)
    def q(x):                                        # a byte a cell; a value over 1 would wrap round to dark
        assert x.max() <= 1.001, x.max(); return (x.transpose(2, 1, 0).clip(0, 1) * 255 + .5).astype(np.uint8)
    for n in range(first, last):
        s = time.time(); lo, h, d, sun, tone, f0, f1 = frame(n / 24.0, dev, noise); assert all(np.isfinite(v).all() for v in (d, sun, tone, f0, f1))
        np.savez_compressed(os.path.join(out, f"d{n:05d}.npz"), d=q(d), sun=q(sun), tone=q(tone / 2), f0=q(f0), f1=q(f1), lo=lo, h=h, hc=2 * h)
        print(f"frame {n} on {dev}: {time.time() - s:.1f} s, cell {h:.2f} m, filled {(d > .05).mean():.2f}", flush=True)


def check():
    dev = device()
    lo, h, d, sun, tone, f0, f1 = frame(12.0, dev, textures(dev))
    cell = lambda p: tuple(int((p[a] - lo[a]) / h) for a in (2, 1, 0))
    assert d[cell((*vortex.EYE_AXIS, vortex.EYE_BASE + 5))] < .05                        # the hole is open
    assert d[:max(int((NEAR + 2 - lo[2]) / h), 1)].max() < .05, "cloud cut flat at the bottom"
    fill_ = (d > .05).mean()
    assert .05 < fill_ < .7 and sun.min() < .2 and sun.max() > .99 and f0.max() > .8 and f0.min() < .2, (fill_, sun.min(), f0.max(), f0.min())
    for t in np.arange(7.0, 26.0, .5): box(t)
    print(f"eyewp ok on {dev}: cell {h:.2f} m, filled {fill_:.2f}")


if __name__ == "__main__":
    wp.init()
    if len(sys.argv) == 1:
        check()
    else:
        main(sys.argv[1], int(sys.argv[2]), int(sys.argv[3]))
