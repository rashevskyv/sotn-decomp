"""The storm over the castle of the TYK lake shot, made on NVIDIA Warp: a low, flat ceiling of storm cloud that a vortex over the highest spire winds up.
It is seen from below: hanging billows, spiral bands, a lowered ring, a cavity that goes up in the middle, a darker layer above that fills the gaps, and a
long thin cloud far on the left. The bands are real flow: every cell is traced back through the wind of the vortex to where its air came from.
python cloudwp.py OUTDIR FIRST LAST   -> OUTDIR/d00048.npz ... (frame at 24 a second): "d" cloud; "sun" the dim horizon light that reaches it; "tone" how
                                         open to the ground it is (1 = underside); "f0" "f1" what reaches it of the two strongest flashes.
                                         All 0..255, axes (right, forward, height)
python cloudwp.py                     -> self-check
The place of the vortex and the times of the lightning are in vortex.py."""
import ctypes, os, sys, time
import numpy as np
import warp as wp
import vortex

LO, HI, H, COARSE = (-1300.0, 200.0, 60.0), (1400.0, 2400.0, 520.0), 6.0, 12.0
LOW, HIGH, AXIS, SUN = (wp.constant(wp.vec3(*v)) for v in (LO, HI, vortex.AXIS, vortex.SUN))
BASE = wp.constant(vortex.BASE)
GAMES = ("eden.exe", "sotn.exe", "ryujinx.exe", "duckstation", "xemu.exe", "pcsx")
RES = 128                                                                    # voxels of one tile of the noise textures


def device():
    """the graphics card, but not beside a game (scene.py: the driver restarts and both die)"""
    k = ctypes.windll.kernel32; k.CreateToolhelp32Snapshot.restype = ctypes.c_void_p; h = ctypes.c_void_p(k.CreateToolhelp32Snapshot(2, 0)); e = ctypes.create_string_buffer(568); names = []
    ctypes.memmove(e, (568).to_bytes(4, "little"), 4); more = k.Process32FirstW(h, e)
    while more: names.append(e.raw[44:564].decode("utf-16-le", "replace").split("\0")[0].lower()); more = k.Process32NextW(h, e)
    k.CloseHandle(h); pause = os.path.join(os.path.dirname(os.path.abspath(__file__)), "tmp", "pause")
    busy = any(g in n for n in names for g in GAMES) or (os.path.exists(pause) and time.time() - os.path.getmtime(pause) < 3600)
    return "cpu" if busy else "cuda:0"


@wp.func
def soft(a: float, b: float, x: float) -> float:
    u = wp.clamp((x - a) / (b - a), 0.0, 1.0)
    return u * u * (3.0 - 2.0 * u)


@wp.kernel
def worley(points: wp.array3d[wp.vec3], cells: int, out: wp.array3d[float]):
    """round heaps: 1 at a feature point, 0 far from all, tiling"""
    k, j, i = wp.tid()
    p = wp.vec3(float(i) + 0.5, float(j) + 0.5, float(k) + 0.5) * (float(cells) / float(RES))
    ci = int(wp.floor(p[0])); cj = int(wp.floor(p[1])); ck = int(wp.floor(p[2]))
    best = float(1.0)
    for a in range(-1, 2):
        for b in range(-1, 2):
            for c in range(-1, 2):
                f = points[(ck + a + cells) % cells, (cj + b + cells) % cells, (ci + c + cells) % cells]
                best = wp.min(best, wp.length(f + wp.vec3(float(ci + c), float(cj + b), float(ck + a)) - p))
    out[k, j, i] = 1.0 - best


@wp.kernel
def perlin(seed: wp.uint32, out: wp.array3d[float]):
    k, j, i = wp.tid()
    p = wp.vec3(float(i) + 0.5, float(j) + 0.5, float(k) + 0.5) / float(RES)
    total = float(0.0); gain = float(1.0); cells = int(4)
    for _ in range(4):
        total += gain * wp.pnoise(seed, p * float(cells), cells, cells, cells)
        gain *= 0.55; cells *= 2
    out[k, j, i] = total


def textures(dev):
    """-> heaps (Worley, 0..1), flow (Perlin, about -1..1)"""
    rng = np.random.default_rng(7); heaps = np.zeros((RES,) * 3, np.float32)
    for cells, gain in ((5, .6), (10, .28), (20, .12)):
        points = wp.array(rng.random((cells, cells, cells, 3), np.float32), dtype=wp.vec3, device=dev)
        out = wp.zeros((RES,) * 3, dtype=wp.float32, device=dev); wp.launch(worley, out.shape, [points, cells], [out], device=dev); heaps += gain * out.numpy()
    a, b = np.percentile(heaps, (2, 98))
    flow = wp.zeros((RES,) * 3, dtype=wp.float32, device=dev); wp.launch(perlin, flow.shape, [wp.rand_init(11)], [flow], device=dev)
    flow = flow.numpy(); flow /= np.percentile(np.abs(flow), 98)
    return tuple(wp.array(x, dtype=wp.float32, device=dev) for x in (np.clip((heaps - a) / (b - a), 0, 1), flow))


@wp.func
def tex(a: wp.array3d[float], p: wp.vec3) -> float:
    """trilinear and tiling, one tile = 1"""
    x = (p[0] - wp.floor(p[0])) * float(RES); y = (p[1] - wp.floor(p[1])) * float(RES); z = (p[2] - wp.floor(p[2])) * float(RES)
    i = int(x) % RES; j = int(y) % RES; k = int(z) % RES
    u = x - wp.floor(x); v = y - wp.floor(y); w = z - wp.floor(z)
    i1 = (i + 1) % RES; j1 = (j + 1) % RES; k1 = (k + 1) % RES
    lo = wp.lerp(wp.lerp(a[k, j, i], a[k, j, i1], u), wp.lerp(a[k, j1, i], a[k, j1, i1], u), v)
    hi = wp.lerp(wp.lerp(a[k1, j, i], a[k1, j, i1], u), wp.lerp(a[k1, j1, i], a[k1, j1, i1], u), v)
    return wp.lerp(lo, hi, w)


@wp.func
def spin(r: float) -> float:
    """turns of the wind, rad a second: a solid core, slower and slower outside it"""
    return 0.55 / (1.0 + (r / 160.0) * (r / 160.0))


@wp.func
def cloud(p: wp.vec3, t: float, heaps: wp.array3d[float], flow: wp.array3d[float]) -> wp.vec2:
    """-> (density, tone)"""
    q = p - AXIS
    r = wp.sqrt(q[0] * q[0] + q[1] * q[1]) + 1.0
    th = wp.atan2(q[1], q[0])
    z = p[2]
    stir = wp.vec3(tex(flow, p / 700.0), tex(flow, p / 700.0 + wp.vec3(0.31, 0.57, 0.11)), tex(flow, p / 700.0 + wp.vec3(0.73, 0.19, 0.43)))
    # back along the wind: where was this air when the vortex started
    age = 6.0 + 1.7 * t
    rr = float(r); a = float(th)
    for _ in range(16):
        a -= spin(rr) * age / 16.0
        rr += 16.0 * rr / (rr + 200.0) * age / 16.0
    a -= 1.9 * wp.log((rr + 90.0) / 300.0)
    o = wp.vec3(rr * wp.cos(a), rr * wp.sin(a), z * 1.4) + stir * 70.0
    near = th - spin(r) * t                                                   # the small heaps only turn with the wind, so they are not drawn out
    od = wp.vec3(r * wp.cos(near), r * wp.sin(near), z * 1.3) + stir * 30.0

    zone = wp.exp(-(r / 620.0) * (r / 620.0))                                 # 1 = the vortex, 0 = the plain ceiling
    gather = 0.45 + 0.55 * soft(0.0, 2.5, t)
    big = tex(heaps, o / 1000.0)
    mid = tex(heaps, od / 420.0 + stir * 0.04)
    small = tex(heaps, od / 150.0 + stir * 0.08)
    arms = wp.cos(3.0 * a + 1.2 * tex(flow, o / 900.0))
    stria = tex(heaps, wp.vec3(a * 0.15915494, rr / 230.0, z / 420.0) + stir * 0.12) - 0.5     # thin bands along the wind: what shows that it turns
    ring = wp.exp(-((r - 185.0) / 60.0) * ((r - 185.0) / 60.0))               # the lowered ring round the cavity
    slot = wp.exp(-((r - 330.0) / 70.0) * ((r - 330.0) / 70.0))               # a darker gap round the ring, so the ring stands out
    wound = zone * gather                                                     # how much the vortex rules here, not the random heaps
    bands = wp.clamp(0.75 * arms + 1.5 * stria, -1.0, 1.0)                    # 1 = a ridge of the spiral, -1 = the groove beside it
    ridge = soft(-0.45, 0.45, bands)
    cover = 0.48 + 0.24 * tex(flow, o / 1500.0 + wp.vec3(0.2, 0.4, 0.6)) + 0.68 * wound * bands + gather * (0.75 * ring - 0.55 * slot)
    lift = wp.exp(-(r / 120.0) * (r / 120.0))
    calm = 1.0 - 0.75 * wound
    base = BASE - 45.0 * ring * gather - 55.0 * wound * bands + 55.0 * lift * gather - 52.0 * big * calm - 30.0 * mid * calm - 15.0 * small
    thick = 130.0 + 60.0 * ring
    body = cover + (0.55 * (big - 0.5) + 0.45 * (mid - 0.5)) * calm + 0.3 * (small - 0.5) - 0.47
    low = wp.clamp(body * 2.6, 0.0, 1.0) * soft(base - 5.0, base + 14.0, z) * soft(base + thick, base + thick * 0.55, z)
    hole = 30.0 + 62.0 * gather                                               # the cavity: wide at the mouth, narrow above
    narrow = hole * (1.0 - 0.45 * soft(BASE, BASE + 150.0, z))
    low *= soft(narrow * 0.7, narrow * 1.25, r + 55.0 * (small - 0.5) + 35.0 * (mid - 0.5))

    top = 455.0 - 60.0 * big - 30.0 * mid                                     # the darker ceiling above, seen through the gaps and up the cavity
    high = wp.clamp((0.5 + 0.5 * tex(flow, o / 800.0) + 0.6 * mid + 0.3 * small - 0.55) * 1.8, 0.0, 1.0) * soft(top - 8.0, top + 25.0, z)
    high *= soft(narrow * 0.5, narrow, r + 30.0 * (small - 0.5))

    streak_z = 132.0 - 0.035 * (p[0] + 700.0)                                  # the long thin cloud that comes from the left, far behind the castle
    across = wp.sqrt(((p[1] - 1400.0) / 110.0) * ((p[1] - 1400.0) / 110.0) + ((z - streak_z) / 34.0) * ((z - streak_z) / 34.0))
    across += 1.4 * (tex(heaps, p / 260.0 + wp.vec3(t * 0.03, 0.0, 0.0)) - 0.5) + 0.9 * (small - 0.5)
    tail = soft(1.15, 0.45, across) * soft(-40.0, -420.0, p[0])

    dens = wp.max(wp.max(low, high * 0.85), tail)
    tone = 0.22 + 0.78 * soft(base + 95.0, base - 10.0, z)
    if high > low:
        tone = 0.16 * soft(top + 60.0, top - 10.0, z) + 0.06
    if tail > low:
        tone = 0.45
    tone *= 1.0 - 0.6 * lift * soft(BASE - 40.0, BASE + 100.0, z)                     # it gets darker up the cavity
    tone *= 1.0 - 0.72 * wound * (1.0 - ridge)                                 # dark grooves, so the turning reads under a flash too
    tone *= 1.0 + 0.45 * ring * gather
    core = (r + 45.0 * (mid - 0.5) + 25.0 * (small - 0.5)) / (hole * 1.25)      # up in the cavity no light comes in: the dark eye
    tone *= 1.0 - 0.9 * gather * wp.exp(-core * core * core * core)
    edge = soft(LOW[0], LOW[0] + 200.0, p[0]) * soft(HIGH[0], HIGH[0] - 200.0, p[0]) * soft(HIGH[1], HIGH[1] - 500.0, p[1]) * soft(HIGH[2], HIGH[2] - 40.0, z)
    return wp.vec2(dens * edge, tone)


@wp.kernel
def fill(lo: wp.vec3, h: float, t: float, heaps: wp.array3d[float], flow: wp.array3d[float], out: wp.array3d[float], tone: wp.array3d[float]):
    k, j, i = wp.tid()
    a = cloud(lo + wp.vec3(float(i) + 0.5, float(j) + 0.5, float(k) + 0.5) * h, t, heaps, flow)
    out[k, j, i] = a[0]
    tone[k, j, i] = a[1]


@wp.func
def through(d: wp.array3d[float], p: wp.vec3, to: wp.vec3, far: float) -> float:
    """cloud in the way from p (cells) along the unit vector to, far metres"""
    total = float(0.0)
    for n in range(20):
        at = p + to * (far * (float(n) + 0.6) / 20.0 / COARSE)
        i = int(wp.floor(at[0] + 0.5)); j = int(wp.floor(at[1] + 0.5)); k = int(wp.floor(at[2] + 0.5))
        if i >= 0 and j >= 0 and k >= 0 and i < d.shape[2] and j < d.shape[1] and k < d.shape[0]:
            total += d[k, j, i]
    return total * far / 20.0


@wp.func
def scattered(amount: float) -> float:
    """light that gets through: the direct part dies fast, the part that bounces inside the cloud goes much deeper"""
    return 0.68 * wp.exp(-0.028 * amount) + 0.32 * wp.exp(-0.005 * amount)


@wp.func
def reaching(d: wp.array3d[float], p: wp.vec3, here: wp.vec3, light_at: wp.vec3) -> float:
    """the share of a flash at light_at that gets to the cell p: this is what gives the cloud its shadows"""
    to = light_at - here
    far = wp.length(to)
    return scattered(through(d, p, to / (far + 1.0), wp.min(far, 650.0)))


@wp.kernel
def light(d: wp.array3d[float], lo: wp.vec3, a: wp.vec3, b: wp.vec3, out_sun: wp.array3d[float], out_a: wp.array3d[float], out_b: wp.array3d[float]):
    k, j, i = wp.tid()
    p = wp.vec3(float(i), float(j), float(k))
    here = lo + (p + wp.vec3(0.5, 0.5, 0.5)) * COARSE
    out_sun[k, j, i] = scattered(through(d, p, wp.normalize(SUN), 360.0))
    out_a[k, j, i] = reaching(d, p, here, a)
    out_b[k, j, i] = reaching(d, p, here, b)


def shape(cell):
    return tuple(int(v) for v in np.ceil(np.subtract(HI, LO) / cell).astype(int)[::-1])


def frame(t, dev, noise):
    """noise = textures(dev) -> fine density; sun, tone, f0, f1 (on the coarse grid)"""
    lo = wp.vec3(*LO)
    fine, spare = (wp.zeros(shape(H), dtype=wp.float32, device=dev) for _ in range(2))
    rough, tone, sun, f0, f1 = (wp.zeros(shape(COARSE), dtype=wp.float32, device=dev) for _ in range(5))
    wp.launch(fill, fine.shape, [lo, H, t, *noise], [fine, spare], device=dev)
    wp.launch(fill, rough.shape, [lo, COARSE, t, *noise], [rough, tone], device=dev)
    a, b = (wp.vec3(*vortex.STRIKES[k][1]) for _, k in vortex.flashes(t))
    wp.launch(light, rough.shape, [rough, lo, a, b], [sun, f0, f1], device=dev)
    return tuple(x.numpy() for x in (fine, sun, tone, f0, f1))


def main(out, first, last):
    os.makedirs(out, exist_ok=True); dev = device(); noise = textures(dev)
    def q(x):                                        # a byte a cell; a value over 1 would wrap round to dark
        assert x.max() <= 1.001, x.max(); return (x.transpose(2, 1, 0).clip(0, 1) * 255 + .5).astype(np.uint8)
    for n in range(first, last):
        s = time.time(); d, sun, tone, f0, f1 = frame(n / 24.0, dev, noise); assert all(np.isfinite(v).all() for v in (d, sun, tone, f0, f1))
        np.savez_compressed(os.path.join(out, f"d{n:05d}.npz"), d=q(d), sun=q(sun), tone=q(tone / 2), f0=q(f0), f1=q(f1), lo=LO, h=H, hc=COARSE)
        print(f"frame {n} on {dev}: {time.time() - s:.1f} s, filled {(d > .05).mean():.2f}", flush=True)


def check():
    dev = device()
    d, sun, tone, f0, f1 = frame(2.0, dev, textures(dev))
    cell = lambda p: tuple(int((p[a] - LO[a]) / H) for a in (2, 1, 0))
    assert d[cell((vortex.AXIS[0], vortex.AXIS[1], vortex.BASE))] < .05                  # the cavity over the spire is open
    low = d[:int((103.0 - LO[2]) / H), :int((700.0 - LO[1]) / H), int((-200.0 - LO[0]) / H):int((400.0 - LO[0]) / H)]
    assert low.max() < .05, low.max()                                                    # no cloud inside the castle
    fill_ = (d > .05).mean()
    assert .03 < fill_ < .7 and sun.min() < .2 and sun.max() > .99 and f0.max() > .9 and f0.min() < .2, (fill_, sun.min(), f0.max(), f0.min())
    print(f"cloudwp ok on {dev}: filled {fill_:.2f}")


if __name__ == "__main__":
    wp.init()
    if len(sys.argv) == 1:
        check()
    else:
        main(sys.argv[1], int(sys.argv[2]), int(sys.argv[3]))
