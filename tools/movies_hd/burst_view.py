"""Cheap moving picture of a simulation, to judge the movement.   python burst_view.py [cache/burst] [out.mp4] [--every 1] [--shot T out.png] [--cam x,y,z,tx,ty,tz,lens,shift]
Points on the graphics card with a depth picture; no dust, no materials."""
import argparse, os, subprocess
import numpy as np
from gpu import Gpu
from burst_set import camera, pit, shapes

W, H = 960, 540
SOURCE = """
FN float3 q_rot(float4 q, float3 v) { float3 u = make_float3(q.y,q.z,q.w); float3 t = make_float3(2*(u.y*v.z-u.z*v.y), 2*(u.z*v.x-u.x*v.z), 2*(u.x*v.y-u.y*v.x)); return make_float3(v.x+q.x*t.x+u.y*t.z-u.z*t.y, v.y+q.x*t.y+u.z*t.x-u.x*t.z, v.z+q.x*t.z+u.x*t.y-u.y*t.x); }
FN void dot_at(float3 p, float r, unsigned col, const float* m, unsigned long long* z) {
    p = make_float3(p.x-m[9], p.y-m[10], p.z-m[11]); float d = m[6]*p.x+m[7]*p.y+m[8]*p.z; if (d < 1) return; float u = W*.5f + m[12]*(m[0]*p.x+m[1]*p.y+m[2]*p.z)/d, v = H*.5f + m[13] - m[12]*(m[3]*p.x+m[4]*p.y+m[5]*p.z)/d, s = fminf(12, r*m[12]/d); int a = (int)floorf(u-s), b = (int)floorf(u+s), c = (int)floorf(v-s), e = (int)floorf(v+s);
    for (int y = c; y <= e; y++) for (int x = a; x <= b; x++) { if (x < 0 || y < 0 || x >= W || y >= H) continue; float q = 1 - ((x+.5f-u)*(x+.5f-u) + (y+.5f-v)*(y+.5f-v))/fmaxf(s*s, 1); if (q < 0) continue; unsigned zz = (unsigned)((d - r*sqrtf(q))*100000); atomicMin(z + y*W + x, ((unsigned long long)zz << 32) | col); } }
KERNEL grains(int n, const float4* x, float r, const float* m, unsigned long long* z) { EACH(n) dot_at(make_float3(x[i].x, x[i].y, x[i].z), r, (unsigned)x[i].w, m, z); }
KERNEL stones(int n, const float4* X, const float4* c, const float4* q, float r, const float* m, unsigned long long* z) { EACH(n) int k = (int)X[i].w; float3 p = q_rot(q[k], make_float3(X[i].x, X[i].y, X[i].z)); dot_at(make_float3(p.x+c[k].x, p.y+c[k].y, p.z+c[k].z), r, 1 + k % 5, m, z); }
FN float vol(const unsigned char* d, const float* b, float3 p) { float x = (p.x-b[0])/b[3]-.5f, y = (p.y-b[1])/b[3]-.5f, z = (p.z-b[2])/b[3]-.5f; int i = (int)floorf(x), j = (int)floorf(y), k = (int)floorf(z), X = (int)b[4], Y = (int)b[5], Z = (int)b[6]; if (i < 0 || j < 0 || i >= X-1 || j >= Y-1 || k >= Z-1) return 0; if (k < 0) { k = 0; z = 0; } float r = 0; for (int q = 0; q < 8; q++) { int a = q&1, e = q>>1&1, c = q>>2; float g = d[((size_t)(i+a)*Y+j+e)*Z+k+c]/160.f; r += (a ? x-i : 1-x+i)*(e ? y-j : 1-y+j)*(c ? z-k : 1-z+k)*g*g; } return r; }
KERNEL shade(int n, const unsigned char* d, const float* b, const float* sun, unsigned char* l) { EACH(n) int Y = (int)b[5], Z = (int)b[6]; float3 p = make_float3(b[0]+(i/Z/Y+.5f)*b[3], b[1]+(i/Z%Y+.5f)*b[3], b[2]+(i%Z+.5f)*b[3]); float t = 0, s = 1.5f; for (int k = 0; k < 28; k++) { p = make_float3(p.x+sun[0]*s, p.y+sun[1]*s, p.z+sun[2]*s); t += vol(d, b, p)*s; s *= 1.08f; } l[i] = (unsigned char)(255*sqrtf(expf(-t*.8f))); }
KERNEL march(int n, const unsigned char* d, const unsigned char* l, const float* b, const float* m, const float* depth, float4* out) { EACH(n) float x = (i%W+.5f-W*.5f)/m[12], y = (H*.5f+m[13]-i/W-.5f)/m[12]; float3 e = make_float3(x*m[0]+y*m[3]+m[6], x*m[1]+y*m[4]+m[7], x*m[2]+y*m[5]+m[8]); float len = sqrtf(e.x*e.x+e.y*e.y+e.z*e.z), t = 1, s = 1.f; float c = 0; unsigned h = i*2654435761u; float at = ((h>>16)&255)/256.f;
    for (; at < fminf(depth[i], 600) && t > .01f; at += s) { float3 p = make_float3(m[9]+e.x*at, m[10]+e.y*at, m[11]+e.z*at); float a = vol(d, b, p); if (a > 0) { float g = vol(l, b, p)/2.54f, o = 1-expf(-a*s*len); c += t*o*(.42f + 1.0f*g); t *= 1-o; } } out[i] = make_float4(c, t, 0, 0); }
"""


def look(cam):
    x, y, z, tx, ty, tz, lens, shift = cam; f = np.array([tx - x, ty - y, tz - z], float); f /= np.linalg.norm(f); r = np.cross(f, (0, 0, 1)); r /= np.linalg.norm(r); return np.r_[r, np.cross(r, f), f, x, y, z, W * lens / 36, W * shift]


def steel():
    """points on the letters and on the ribbons, at their last place"""
    out = []
    for k, p in enumerate(shapes()):
        q = 1 if k < 6 else 3; im = p["im"][::q, ::q]; h = p["h"] * q; v, u = np.nonzero(im < 0); s = im[v, u] > -1.3 * h; P = np.column_stack([p["x0"] + (u + .5) * h, np.full(len(u), p["y0"]), p["z0"] + (v + .5) * h]); E = P[s]; d = np.arange(p["y0"], p["y1"], h * 1.2); side = np.repeat(E, len(d), 0); side[:, 1] = np.tile(d, len(E)); out.append(np.concatenate([P, P + (0, p["y1"] - p["y0"], 0), side]))
    return out


COL = np.array([[.36, .30, .24], [.44, .39, .34], [.50, .44, .38], [.40, .36, .33], [.47, .43, .40], [.38, .34, .30], [.70, .71, .74], [.95, .74, .12], [.88, .20, .08]])


class View:
    def __init__(self, folder):
        self.f = folder; r = self.r = np.load(os.path.join(folder, "rest.npz")); g = self.g = Gpu(SOURCE, dict(W=W, H=H)); self.lo, self.span = r["lo"], r["hi"] - r["lo"]; k = r["rock"]; self.X = g.array(np.c_[r["stone"] - r["Xc"][k], k], np.float32); self.h = float(r["dx"]) / 2; self.n = len(r["loose"]); self.x = g.zeros((self.n, 4)); self.c = g.zeros((len(r["C"]), 4)); self.q = g.zeros((len(r["C"]), 4)); self.L = steel(); self.s = g.zeros((sum(map(len, self.L)), 4)); self.z = g.zeros(W * H, np.uint64); self.m = g.zeros(14)
        a, b = np.meshgrid(np.arange(-260, 260, .5), np.arange(-120, 400, .5)); a, b = a.ravel(), b.ravel(); k = pit(a, b) < .3; self.plain = g.array(np.c_[a[k], b[k], np.zeros(k.sum()), np.zeros(k.sum())], np.float32)
    def frame(self, n, cam):
        g = self.g; d = np.load(os.path.join(self.f, f"f{n:04d}.npz")); self.x.set(np.c_[d["x"] / 65535 * self.span + self.lo, np.zeros(self.n)]); self.c.set(np.c_[d["c"], np.zeros(len(d["c"]))]); self.q.set(d["q"]); tops = self.r["tops"][n]; cam = camera(n / 24) if cam is None else cam; self.s.set(np.concatenate([np.c_[p + (0, 0, tops[k]), np.full(len(p), max(k, 5) + 1)] for k, p in enumerate(self.L)])); self.m.set(look(cam)); self.z.set(np.full(W * H, 2**64 - 1, np.uint64)); R = .62 * self.h
        g.run("grains", self.n, self.x, R, self.m, self.z); g.run("stones", len(self.r["stone"]), self.X, self.c, self.q, R, self.m, self.z); g.run("grains", self.s.shape[0], self.s, .16, self.m, self.z); g.run("grains", self.plain.shape[0], self.plain, .5, self.m, self.z); g.wait()
        b = self.z.get().reshape(H, W); far = b == 2**64 - 1; d = (b >> np.uint64(32)).astype(float) / 1e5; d[far] = 1e4; col = COL[np.minimum((b & np.uint64(255)).astype(int), 8)]; m = look(cam); y, x = np.mgrid[:H, :W]; e = np.stack([(x + .5 - W / 2) / m[12], (H / 2 + m[13] - y - .5) / m[12], np.ones((H, W))], -1); P = (e * d[..., None]) @ m[:9].reshape(3, 3); N = np.cross(np.gradient(P, axis=1), np.gradient(P, axis=0)); N /= np.linalg.norm(N, axis=-1, keepdims=True) + 1e-9; N *= np.sign((N * -(e @ m[:9].reshape(3, 3))).sum(-1, keepdims=True)); sun = np.array([-.62, -.45, .42]); sun /= np.linalg.norm(sun)
        import cv2; s = cv2.GaussianBlur(np.minimum(d, 600).astype(np.float32), (0, 0), 7); ao = np.clip(1 - (d - s) * .25, .35, 1.25); c = col * (.32 + .95 * np.clip(N @ sun, 0, 1))[..., None] * ao[..., None]; fog = 1 - np.exp(-d / 420); c = c * (1 - fog)[..., None] + np.array([.40, .42, .46]) * fog[..., None]; p = os.path.join(self.f, f"p{n:04d}.npz")
        if os.path.exists(p):
            q = np.load(p); D = q["d"]; k = D.shape; box = g.array(np.r_[q["lo"], float(q["h"]), k], np.float32); A, B, o, dep, s3 = g.array(D.ravel()), g.zeros(D.size, np.uint8), g.zeros((W * H, 4)), g.array(d.ravel(), np.float32), g.array(sun, np.float32); g.run("shade", D.size, A, box, s3, B); g.run("march", W * H, A, B, box, self.m, dep, o); g.wait(); v = o.get().reshape(H, W, 4); [a.free() for a in (A, B, o, dep, s3, box)]; c = c * v[..., 1:2] + v[..., :1] * np.array([.80, .70, .58])
        return (np.clip(c, 0, 1) ** (1 / 1.6) * 255).astype(np.uint8)


if __name__ == "__main__":
    a = argparse.ArgumentParser(); a.add_argument("folder", nargs="?", default="cache/burst"); a.add_argument("out", nargs="?", default="tmp/x/burst.mp4"); a.add_argument("--cam", default=""); a.add_argument("--shot", default=""); a.add_argument("--snd", default="snd/LOGO.wav"); a = a.parse_args(); v = View(a.folder); cam = [float(x) for x in a.cam.split(",")] if a.cam else None; N = len(v.r["tops"])
    if a.shot:
        import cv2; T = [float(t) for t in a.shot.split(",")]; im = [cv2.resize(v.frame(round(t * 24), cam), (640, 360), interpolation=cv2.INTER_AREA) for t in T]; [cv2.putText(i, f"{t:.2f}", (8, 22), 0, .6, (255, 255, 0), 1) for i, t in zip(im, T)]; im += [np.zeros_like(im[0])] * (-len(im) % 3); cv2.imwrite(a.out, np.concatenate([np.concatenate(im[k:k + 3], 1) for k in range(0, len(im), 3)])[..., ::-1])
    else:
        p = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-r", "24", "-i", "-", "-i", a.snd, "-pix_fmt", "yuv420p", "-crf", "20", "-shortest", a.out], stdin=subprocess.PIPE); [p.stdin.write(v.frame(n, cam).tobytes()) for n in range(N)]; p.stdin.close(); p.wait()
