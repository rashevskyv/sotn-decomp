"""The storm ceiling of the lake shot (and pair) as a moving fluid on NVIDIA Warp. cloudwp.py gives the accepted shape; from TS on the air under it moves:
the turning wind of the vortex, a side wind, gusts, rolls of rising and sinking air at the cloud base, their curls. The cloud is read where the fluid has
pushed it away from the plain turning wind, so the shape stays and real motion comes on top. Low ragged scud runs under the ceiling. Lightning crawls inside.
python skysim.py OUTDIR FIRST LAST   -> the files of cloudwp.py (tmp/skyclouds/d00048.npz), plus "f2": the light of the channel inside the cloud
python skysim.py                     -> self-check"""
import os, sys, time
import numpy as np
from scipy.ndimage import gaussian_filter
import warp as wp
import vortex, cloudwp, eyesim
from cloudwp import tex, soft, LOW, AXIS, COARSE

HS = 12.0                                                             # metres of a cell of the fluid
N = tuple(int(v) for v in np.ceil(np.subtract(cloudwp.HI, cloudwp.LO) / HS))      # cells along x, y, z
TS = -3.0                                                             # the fluid starts here: at 0 s it has curls already
DRIFT = wp.constant(wp.vec3(9.0, -3.0, 0.0))                          # side wind, m/s
GUST = 7.0          # m/s^2, gusts
ROLL = 6.0          # m/s^2, rising and sinking banks at the cloud base: the billows
EDDY = 2.0          # vorticity confinement
BASE = wp.constant(vortex.BASE)


@wp.func
def turned(x: wp.vec3, ago: float) -> wp.vec3:
    """x turned about the axis of the vortex by the wind of ago seconds (negative: back)"""
    a = x[0] - AXIS[0]; b = x[1] - AXIS[1]; turn = cloudwp.spin(wp.sqrt(a * a + b * b)) * ago
    c = wp.cos(turn); s = wp.sin(turn)
    return wp.vec3(AXIS[0] + a * c - b * s, AXIS[1] + a * s + b * c, x[2])


@wp.func
def wind(x: wp.vec3) -> wp.vec3:
    a = x[0] - AXIS[0]; b = x[1] - AXIS[1]; turn = cloudwp.spin(wp.sqrt(a * a + b * b))
    return wp.vec3(-turn * b, turn * a, 0.0) + DRIFT * soft(30.0, 260.0, wp.sqrt(a * a + b * b))


@wp.func
def place(i: int, j: int, k: int) -> wp.vec3:
    return LOW + wp.vec3(float(i) + 0.5, float(j) + 0.5, float(k) + 0.5) * HS


@wp.func
def cells(x: wp.vec3) -> wp.vec3:
    return (x - LOW) / HS - wp.vec3(0.5, 0.5, 0.5)


@wp.kernel
def begin(u: wp.array3d[wp.vec3], X: wp.array3d[wp.vec3]):
    k, j, i = wp.tid()
    x = place(i, j, k); u[k, j, i] = wind(x); X[k, j, i] = x


@wp.kernel
def move(u: wp.array3d[wp.vec3], X: wp.array3d[wp.vec3], dt: float, ago: float, out: wp.array3d[wp.vec3], outX: wp.array3d[wp.vec3]):
    """velocity and reference places come from upwind"""
    k, j, i = wp.tid()
    p = wp.vec3(float(i), float(j), float(k)) - u[k, j, i] * (dt / HS)
    if p[0] < 0.0 or p[1] < 0.0 or p[2] < 0.0 or p[0] > float(u.shape[2] - 1) or p[1] > float(u.shape[1] - 1) or p[2] > float(u.shape[0] - 1):
        x = place(i, j, k) - u[k, j, i] * dt
        out[k, j, i] = wind(x); outX[k, j, i] = turned(x, -(ago - dt))
    else:
        out[k, j, i] = eyesim.at3v(u, p); outX[k, j, i] = eyesim.at3v(X, p)


@wp.kernel
def force(u: wp.array3d[wp.vec3], w: wp.array3d[wp.vec3], t: float, dt: float, heaps: wp.array3d[float], flow: wp.array3d[float], out: wp.array3d[wp.vec3]):
    k, j, i = wp.tid()
    x = place(i, j, k)
    v = wp.lerp(u[k, j, i], wind(x), 1.0 - wp.exp(-dt * 0.22))         # the vortex keeps turning
    l = max(i - 1, 0); r = min(i + 1, u.shape[2] - 1); q = max(j - 1, 0); s = min(j + 1, u.shape[1] - 1); b = max(k - 1, 0); f = min(k + 1, u.shape[0] - 1)
    n = wp.vec3(wp.length(w[k, j, r]) - wp.length(w[k, j, l]), wp.length(w[k, s, i]) - wp.length(w[k, q, i]), wp.length(w[f, j, i]) - wp.length(w[b, j, i]))
    v += wp.cross(wp.normalize(n), w[k, j, i]) * (EDDY * eyesim.CELL * dt)      # eyesim.curl divides by its own cell: this comes out as EDDY * HS * curl
    p = (x - DRIFT * t) / 620.0 + wp.vec3(0.0, 0.0, t * 0.05)
    e = 0.06
    ax = eyesim.potential(flow, p + wp.vec3(e, 0.0, 0.0)) - eyesim.potential(flow, p - wp.vec3(e, 0.0, 0.0))
    ay = eyesim.potential(flow, p + wp.vec3(0.0, e, 0.0)) - eyesim.potential(flow, p - wp.vec3(0.0, e, 0.0))
    az = eyesim.potential(flow, p + wp.vec3(0.0, 0.0, e)) - eyesim.potential(flow, p - wp.vec3(0.0, 0.0, e))
    v += wp.normalize(wp.vec3(ay[2] - az[1], az[0] - ax[2], ax[1] - ay[0])) * (GUST * dt)
    bank = tex(heaps, (x - DRIFT * t) / 900.0 + wp.vec3(0.0, 0.0, t * 0.035)) - 0.5        # banks of rising and sinking air, about 180 m wide
    near = wp.exp(-((x[2] - BASE) / 90.0) * ((x[2] - BASE) / 90.0))
    v += wp.vec3(0.0, 0.0, bank * 2.0 * ROLL * near * dt)
    v[2] *= soft(0.0, 3.0, float(k)) * soft(0.0, 3.0, float(u.shape[0] - 1 - k))
    out[k, j, i] = v


@wp.kernel
def bend(X: wp.array3d[wp.vec3], ago: float, out: wp.array3d[wp.vec3]):
    """how far the fluid has pushed the air away from the plain turning wind, as a shift of the place where the cloud is read"""
    k, j, i = wp.tid()
    x = place(i, j, k)
    off = turned(X[k, j, i], ago) - x
    a = x[0] - AXIS[0]; b = x[1] - AXIS[1]
    off *= soft(40.0, 190.0, wp.sqrt(a * a + b * b))                  # the cavity over the spire stays open
    long = wp.length(off)
    out[k, j, i] = off * (105.0 / (150.0 + long))                      # never so far that the billows are torn to threads


@wp.kernel
def fill(lo: wp.vec3, h: float, t: float, D: wp.array3d[wp.vec3], heaps: wp.array3d[float], flow: wp.array3d[float], out: wp.array3d[float], tone: wp.array3d[float]):
    """cloudwp.fill, read at the pushed places, plus the scud"""
    k, j, i = wp.tid()
    x = lo + wp.vec3(float(i) + 0.5, float(j) + 0.5, float(k) + 0.5) * h
    off = eyesim.at3v(D, cells(x))
    a = cloudwp.cloud(x + off, t, heaps, flow)
    d = a[0]; tn = a[1]
    if x[2] > 140.0 and x[2] < 270.0:                                  # scud: torn low cloud that runs fast under the ceiling
        a_ = x[0] - AXIS[0]; b_ = x[1] - AXIS[1]; r = wp.sqrt(a_ * a_ + b_ * b_)
        q = turned(x + off - DRIFT * (2.2 * t), -t * 0.6)
        lump = tex(heaps, wp.vec3(q[0] / 520.0, q[1] / 520.0, q[2] / 300.0))
        rag = tex(heaps, q / 130.0 + wp.vec3(0.3, 0.1, t * 0.02))
        s = soft(0.66, 0.86, 0.62 * lump + 0.38 * rag) * soft(140.0, 175.0, x[2]) * soft(270.0, 225.0, x[2]) * soft(230.0, 380.0, r) * 0.35
        if s > d:
            d = s; tn = 0.55
    edge = soft(LOW[0], LOW[0] + 200.0, x[0]) * soft(cloudwp.HIGH[0], cloudwp.HIGH[0] - 200.0, x[0])
    out[k, j, i] = d * edge
    tone[k, j, i] = tn


@wp.kernel
def channel(d: wp.array3d[float], lo: wp.vec3, points: wp.array[wp.vec3], reach: float, out: wp.array3d[float]):
    """what reaches every cell of the lightning channel inside the cloud, shadows of the cloud and falloff included"""
    k, j, i = wp.tid()
    p = wp.vec3(float(i), float(j), float(k))
    here = lo + (p + wp.vec3(0.5, 0.5, 0.5)) * COARSE
    total = float(0.0)
    for n in range(points.shape[0]):
        r = wp.length(points[n] - here) / reach
        if r < 3.5:
            total += cloudwp.reaching(d, p, here, points[n]) / (1.0 + r * r * r * r)
    out[k, j, i] = wp.min(total * 3.0 / float(points.shape[0]), 1.0)


class Sky:
    def __init__(self, dev):
        self.dev = dev; self.noise = cloudwp.textures(dev)
        zeros = lambda kind: wp.zeros(N[::-1], dtype=kind, device=dev)
        self.u, self.u2, self.w, self.X, self.X2, self.D = (zeros(wp.vec3) for _ in range(6))
        self.p, self.p2, self.div = (zeros(wp.float32) for _ in range(3))
        self.mask = zeros(wp.int32); self.t = TS
        self.run(begin, [], [self.u, self.X])

    def run(self, kernel, inputs, outputs):
        wp.launch(kernel, self.u.shape, inputs=inputs, outputs=outputs, device=self.dev)

    def step(self, t):
        dt = t - self.t; self.t = t
        self.run(move, [self.u, self.X, dt, t - TS], [self.u2, self.X2]); self.u, self.u2 = self.u2, self.u; self.X, self.X2 = self.X2, self.X
        self.run(eyesim.curl, [self.u], [self.w])
        self.run(force, [self.u, self.w, t, dt, *self.noise], [self.u2]); self.u, self.u2 = self.u2, self.u
        self.run(eyesim.diverge, [self.u], [self.div])
        for _ in range(30):                                     # from the pressure of the last step
            self.run(eyesim.relax, [self.p, self.div, self.mask], [self.p2])
            self.run(eyesim.relax, [self.p2, self.div, self.mask], [self.p])
        self.run(eyesim.project, [self.u, self.p, self.mask], [self.u2]); self.u, self.u2 = self.u2, self.u

    def step_to(self, t):
        while self.t < t - 1e-6:
            self.step(min(t, self.t + 1.0 / 24.0))

    def frame(self):
        """-> fine density; sun, tone, f0, f1, f2 (coarse)"""
        dev = self.dev; t = self.t; lo = wp.vec3(*cloudwp.LO)
        self.run(bend, [self.X, t - TS], [self.D])
        d3 = self.D.numpy(); self.D = wp.array(np.stack([gaussian_filter(d3[..., c], SOFT) for c in range(3)], -1), dtype=wp.vec3, device=dev)      # billows are pushed as wholes, not torn
        fine, spare = (wp.zeros(cloudwp.shape(cloudwp.H), dtype=wp.float32, device=dev) for _ in range(2))
        rough, tone, sun, f0, f1, f2 = (wp.zeros(cloudwp.shape(COARSE), dtype=wp.float32, device=dev) for _ in range(6))
        wp.launch(fill, fine.shape, [lo, cloudwp.H, t, self.D, *self.noise], [fine, spare], device=dev)
        wp.launch(fill, rough.shape, [lo, COARSE, t, self.D, *self.noise], [rough, tone], device=dev)
        a, b = (wp.vec3(*vortex.STRIKES[k][1]) for _, k in vortex.flashes(t))
        wp.launch(cloudwp.light, rough.shape, [rough, lo, a, b], [sun, f0, f1], device=dev)
        i, points, reach = vortex.intra(t, vortex.SKY_INTRA)
        if i > .02:
            wp.launch(channel, rough.shape, [rough, lo, wp.array(points, dtype=wp.vec3, device=dev), float(reach)], [f2], device=dev)
        return tuple(x.numpy() for x in (fine, sun, tone, f0, f1, f2))


SOFT = 4.0      # cells of 12 m: how smooth the push of the cloud is


def main(out, first, last):
    os.makedirs(out, exist_ok=True); sky = Sky(eyesim.ready())
    def q(x):
        assert x.max() <= 1.001, x.max(); return (x.transpose(2, 1, 0).clip(0, 1) * 255 + .5).astype(np.uint8)
    for n in range(first, last):
        eyesim.ready(); s = time.time(); sky.step_to(n / 24.0)
        d, sun, tone, f0, f1, f2 = sky.frame(); assert all(np.isfinite(v).all() for v in (d, sun, tone, f0, f1, f2))
        np.savez_compressed(os.path.join(out, f"d{n:05d}.npz"), d=q(d), sun=q(sun), tone=q(tone / 2), f0=q(f0), f1=q(f1), f2=q(f2), lo=cloudwp.LO, h=cloudwp.H, hc=COARSE)
        print(f"frame {n}: {time.time() - s:.1f} s, filled {(d > .05).mean():.2f}", flush=True)


def check():
    sky = Sky(eyesim.ready()); sky.step_to(2.0)
    d, sun, tone, f0, f1, f2 = sky.frame()
    u = sky.u.numpy(); off = np.linalg.norm(sky.D.numpy(), axis=-1); assert np.isfinite(u).all() and np.isfinite(off).all()
    still = cloudwp.frame(2.0, sky.dev, sky.noise)[0]
    cell = lambda p: tuple(int((p[a] - cloudwp.LO[a]) / cloudwp.H) for a in (2, 1, 0))
    changed = np.abs(d - still)[(d > .05) | (still > .05)].mean()
    print(f"fastest {np.linalg.norm(u, axis=-1).max():.0f} m/s, pushed {off.mean():.0f} m mean {off.max():.0f} max, cloud changed {changed:.2f} beside the noise, filled {(d > .05).mean():.2f}, channel {f2.max():.2f}")
    assert d[cell((vortex.AXIS[0], vortex.AXIS[1], vortex.BASE))] < .05                  # the cavity over the spire is open
    assert d[:int((103.0 - cloudwp.LO[2]) / cloudwp.H), :int((700.0 - cloudwp.LO[1]) / cloudwp.H), int((-200.0 - cloudwp.LO[0]) / cloudwp.H):int((400.0 - cloudwp.LO[0]) / cloudwp.H)].max() < .05      # no cloud inside the castle
    assert off.max() < 150 and .08 < changed and .03 < (d > .05).mean() < .7
    print("skysim ok")


if __name__ == "__main__":
    wp.init()
    if len(sys.argv) == 1:
        check()
    else:
        main(sys.argv[1], int(sys.argv[2]), int(sys.argv[3]))
