"""KONAMI breaks out of the ground: the dust. Air that is dragged by the falling earth and pushed by the letters, on the graphics card.
bash py.sh burst_dust.py [--src cache/burst] [--out cache/burst] [--end 9.5] [--fine 2]      (Python of Blender: it has openvdb)
Air on cells of 1 m (staggered, closed ground and letters, pressure by over-relaxation), dust on cells of 1/fine m that rides on it, with small whirls added. Output: d0000.vdb (density = extinction for one metre at 1.0) and p0000.npz (coarse picture for burst_view.py)."""
import argparse, os, time
import numpy as np
from burst_set import CACHE, END, FPS, HERE, V2, camera, lift, shapes
from gpu import Gpu

LO, HI = np.array([-150.0, -170.0, 0.0]), np.array([150.0, 110.0, 152.0]); SUB = 2
SOURCE = r"""
#include <cuda_fp16.h>
#define AT(i,j,k) (((size_t)(i)*NY + (j))*NZ + (k))
#define FAT(i,j,k) (((size_t)(i)*(NY*F) + (j))*(NZ*F) + (k))
FN float lerpf(float a, float b, float t) { return a + (b-a)*t; }
FN int cl(int x, int n) { return x < 0 ? 0 : x >= n ? n-1 : x; }
FN float clampf(float x, float a, float b) { return fminf(fmaxf(x, a), b); }
struct Tri { int i, j, k; float a, b, c; };
FN Tri tri(float x, float y, float z, int nx, int ny, int nz) { x = clampf(x, 0, nx-1.001f); y = clampf(y, 0, ny-1.001f); z = clampf(z, 0, nz-1.001f); Tri t; t.i = (int)x; t.j = (int)y; t.k = (int)z; t.a = x-t.i; t.b = y-t.j; t.c = z-t.k; return t; }
template<int C> FN float comp(const float4* u, float x, float y, float z) { Tri t = tri(x, y, z, NX, NY, NZ); float r = 0; for (int q = 0; q < 8; q++) { int a = q&1, b = q>>1&1, c = q>>2; const float4& g = u[AT(t.i+a, t.j+b, t.k+c)]; r += (a ? t.a : 1-t.a)*(b ? t.b : 1-t.b)*(c ? t.c : 1-t.c)*(C == 0 ? g.x : C == 1 ? g.y : g.z); } return r; }
// velocities live on the low faces of the cells; (x y z) in cells, middle of cell i = i + .5
FN float3 air(const float4* u, float x, float y, float z) { return make_float3(comp<0>(u, x, y-.5f, z-.5f), comp<1>(u, x-.5f, y, z-.5f), comp<2>(u, x-.5f, y-.5f, z)); }
FN float fine(const float* d, float x, float y, float z) { Tri t = tri(x, y, z, NX*F, NY*F, NZ*F); float r = 0; for (int q = 0; q < 8; q++) { int a = q&1, b = q>>1&1, c = q>>2; r += (a ? t.a : 1-t.a)*(b ? t.b : 1-t.b)*(c ? t.c : 1-t.c)*d[FAT(t.i+a, t.j+b, t.k+c)]; } return r; }
FN float3 whirl(const float4* w, float x, float y, float z) { int a = (int)floorf(x), b = (int)floorf(y), c = (int)floorf(z); x -= a; y -= b; z -= c; float3 r = make_float3(0,0,0); for (int q = 0; q < 8; q++) { float4 g = w[(((a+(q&1))&63)*64 + ((b+(q>>1&1))&63))*64 + ((c+(q>>2))&63)]; float e = (q&1 ? x : 1-x)*(q>>1&1 ? y : 1-y)*(q>>2 ? z : 1-z); r.x += e*g.x; r.y += e*g.y; r.z += e*g.z; } return r; }      // smooth between the cells: steps at the cells cut the dust into a net

KERNEL solids(int n, unsigned char* s, const float* pic, const float* info, const float* lift) { EACH(n) int k = i%NZ, j = i/NZ%NY, a = i/NZ/NY; float x = LOX+(a+.5f)*H, y = LOY+(j+.5f)*H, z = LOZ+(k+.5f)*H; s[i] = 0;
    for (int q = 0; q < NS; q++) { const float* f = info + q*6; if (y < f[2] || y > f[3]) continue; float uu = (x-f[0])/HP, vv = (z-lift[q]-f[1])/HP; if (uu < 1 || uu >= f[4]-2 || vv >= f[5]-2) continue; if (pic[q*PX*PZ + (int)fmaxf(vv, 1)*PX + (int)uu] < 0) s[i] = q+1; } }

KERNEL drop(int n, const unsigned short* X, const half* V, const unsigned char* rho, const float* box, float ahead, const float4* u, float4* M, float* D, float* E, float more, int step) { EACH(n)      // earth pulls the air along and gives dust
    float v[3], p[3]; for (int d = 0; d < 3; d++) { v[d] = __half2float(V[3*i+d]); p[d] = (box[d] + X[3*i+d]*box[3+d] + v[d]*ahead - (d == 0 ? LOX : d == 1 ? LOY : LOZ))/H; } if (p[0] < 1 || p[1] < 1 || p[2] < 0 || p[0] >= NX-1 || p[1] >= NY-1 || p[2] >= NZ-1) return;
#if V2
    if (p[2]*H > 24) return;      // no plumes over the word
#endif
    float sp = sqrtf(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]); int a = (int)p[0], b = (int)p[1], c = (int)p[2]; float4* m = M + AT(a, b, c); atomicAdd(&m->x, v[0]); atomicAdd(&m->y, v[1]); atomicAdd(&m->z, v[2]); atomicAdd(&m->w, 1);
    if (sp < .6f) return; float3 w = air(u, p[0], p[1], p[2]); float rel = sqrtf((v[0]-w.x)*(v[0]-w.x)+(v[1]-w.y)*(v[1]-w.y)+(v[2]-w.z)*(v[2]-w.z)), loose = clampf(1.15f - rho[i]*.01f, .06f, 1), e = EMIT*loose*fminf(rel + more*sp, 25); unsigned q = (i*2654435761u) ^ (step*2246822519u);
    for (int k = 0; k < TRAIL; k++) { q = (q ^ (q >> 15))*2246822519u; q ^= q >> 13; float g = -(k + (q>>24)/256.f)/TRAIL*DT/H;      // along the whole way of one step: one puff at a time would leave rows of puffs, a net, in a sheet of earth that flies 2 m a step
        int fa = cl((int)((p[0]+v[0]*g)*F + (q&255)/128.f-1), NX*F), fb = cl((int)((p[1]+v[1]*g)*F + (q>>8&255)/128.f-1), NY*F), fc = cl((int)((p[2]+v[2]*g)*F + (q>>16&255)/128.f-1), NZ*F); atomicAdd(E + FAT(fa, fb, fc), e/TRAIL); } }

KERNEL push(int n, const float4* u, const float4* M, const float* d1, const unsigned char* s, const float* vs, float4* out, float dt, float front, float speed, float seed) { EACH(n) int k = i%NZ, j = i/NZ%NY, a = i/NZ/NY; 
    float3 q[3] = {make_float3(a, j+.5f, k+.5f), make_float3(a+.5f, j, k+.5f), make_float3(a+.5f, j+.5f, k)}; float r[3];
    for (int c = 0; c < 3; c++) { float3 p = q[c], v = air(u, p.x, p.y, p.z), h = make_float3(p.x-.5f*dt/H*v.x, p.y-.5f*dt/H*v.y, p.z-.5f*dt/H*v.z); v = air(u, h.x, h.y, h.z); float3 b = make_float3(p.x-dt/H*v.x, p.y-dt/H*v.y, p.z-dt/H*v.z); float f0 = c == 0 ? comp<0>(u, b.x, b.y-.5f, b.z-.5f) : c == 1 ? comp<1>(u, b.x-.5f, b.y, b.z-.5f) : comp<2>(u, b.x-.5f, b.y-.5f, b.z);
        r[c] = f0*(1-.02f*dt); }      // half-way step backwards; the small loss of whirls comes back by `spin`
    int A = cl(a-1, NX), B = cl(j-1, NY), Cc = cl(k-1, NZ); const float4 &m = M[i], &mx = M[AT(A, j, k)], &my = M[AT(a, B, k)], &mz = M[AT(a, j, Cc)]; float K = DRAG*dt; float o;
    o = K*.5f*(m.w+mx.w); r[0] = (r[0] + K*.5f*(m.x+mx.x))/(1+o); o = K*.5f*(m.w+my.w); r[1] = (r[1] + K*.5f*(m.y+my.y))/(1+o); o = K*.5f*(m.w+mz.w); r[2] = (r[2] + K*.5f*(m.z+mz.z))/(1+o);
    r[2] -= dt*HEAVY*fminf(.5f*(d1[i]+d1[AT(a, j, Cc)]), 1.0f);      // air full of dust is heavy: it rolls down and along the ground
    if (speed > 0) { float x = LOX+(a+.5f)*H, y = LOY+(j+.5f)*H, z = (k+.5f)*H, dx = x > 62 ? x-62 : x < -62 ? x+62 : 0, dy = y > 24 ? y-24 : y < 0 ? y : 0, l = sqrtf(dx*dx+dy*dy), b = expf(-(l-front)*(l-front)/18)*expf(-z*z/20); if (l > .5f && b > .01f) { r[0] += (dx/l*speed*.42f - r[0])*b*.5f; r[1] += (dy/l*speed*.42f - r[1])*b*.5f; r[2] += speed*.05f*b; } }
    int me = s[i]; if (me || s[AT(A, j, k)]) r[0] = 0; if (me || s[AT(a, B, k)]) r[1] = 0; int lo = s[AT(a, j, Cc)]; if (me || lo) r[2] = vs[(me ? me : lo)-1]; if (k == 0) r[2] = 0; out[i] = make_float4(r[0], r[1], r[2], 0); }

FN float3 mid(const float4* u, int a, int j, int k) { a = cl(a, NX-1); j = cl(j, NY-1); k = cl(k, NZ-1); const float4 &g = u[AT(a,j,k)]; return make_float3(.5f*(g.x+u[AT(a+1,j,k)].x), .5f*(g.y+u[AT(a,j+1,k)].y), .5f*(g.z+u[AT(a,j,k+1)].z)); }
KERNEL swirl(int n, const float4* u, float4* w) { EACH(n) int k = i%NZ, j = i/NZ%NY, a = i/NZ/NY; float3 xp = mid(u,a+1,j,k), xm = mid(u,a-1,j,k), yp = mid(u,a,j+1,k), ym = mid(u,a,j-1,k), zp = mid(u,a,j,k+1), zm = mid(u,a,j,k-1); float h = .5f/H; float3 c = make_float3((yp.z-ym.z-zp.y+zm.y)*h, (zp.x-zm.x-xp.z+xm.z)*h, (xp.y-xm.y-yp.x+ym.x)*h); w[i] = make_float4(c.x, c.y, c.z, sqrtf(c.x*c.x+c.y*c.y+c.z*c.z)); }
KERNEL spin(int n, const float4* w, const unsigned char* s, float4* u, float dt) { EACH(n) int k = i%NZ, j = i/NZ%NY, a = i/NZ/NY; if (a < 1 || j < 1 || k < 1 || a >= NX-1 || j >= NY-1 || k >= NZ-1 || s[i]) return; float4 c = w[i]; float gx = w[AT(a+1,j,k)].w-w[AT(a-1,j,k)].w, gy = w[AT(a,j+1,k)].w-w[AT(a,j-1,k)].w, gz = w[AT(a,j,k+1)].w-w[AT(a,j,k-1)].w, l = CONF*H*dt/(sqrtf(gx*gx+gy*gy+gz*gz)+1e-4f);
    if (!s[AT(a-1,j,k)]) u[i].x += l*(gy*c.z-gz*c.y); if (!s[AT(a,j-1,k)]) u[i].y += l*(gz*c.x-gx*c.z); if (!s[AT(a,j,k-1)]) u[i].z += l*(gx*c.y-gy*c.x); }

KERNEL diverge(int n, const float4* u, const unsigned char* s, float* b) { EACH(n) int k = i%NZ, j = i/NZ%NY, a = i/NZ/NY; if (s[i]) { b[i] = 0; return; } const float4& g = u[i]; float x = a+1 < NX ? u[AT(a+1,j,k)].x : g.x, y = j+1 < NY ? u[AT(a,j+1,k)].y : g.y, z = k+1 < NZ ? u[AT(a,j,k+1)].z : g.z; b[i] = x-g.x+y-g.y+z-g.z; }
KERNEL relax(int n, const float* b, const unsigned char* s, float* p, int color) { EACH(n) int k = i%NZ, j = i/NZ%NY, a = i/NZ/NY; if (((a+j+k)&1) != color || s[i]) return; float t = 0; int c = 0;
    if (a == 0) c++; else if (!s[AT(a-1,j,k)]) { c++; t += p[AT(a-1,j,k)]; } if (a == NX-1) c++; else if (!s[AT(a+1,j,k)]) { c++; t += p[AT(a+1,j,k)]; } if (j == 0) c++; else if (!s[AT(a,j-1,k)]) { c++; t += p[AT(a,j-1,k)]; } if (j == NY-1) c++; else if (!s[AT(a,j+1,k)]) { c++; t += p[AT(a,j+1,k)]; }
    if (k > 0 && !s[AT(a,j,k-1)]) { c++; t += p[AT(a,j,k-1)]; } if (k == NZ-1) c++; else if (!s[AT(a,j,k+1)]) { c++; t += p[AT(a,j,k+1)]; } if (c) p[i] += 1.75f*((t - b[i])/c - p[i]); }
KERNEL project(int n, const float* p, const unsigned char* s, float4* u) { EACH(n) int k = i%NZ, j = i/NZ%NY, a = i/NZ/NY; if (s[i]) return; float q = p[i]; if (a == 0 || !s[AT(a-1,j,k)]) u[i].x -= q-(a ? p[AT(a-1,j,k)] : 0); if (j == 0 || !s[AT(a,j-1,k)]) u[i].y -= q-(j ? p[AT(a,j-1,k)] : 0); if (k > 0 && !s[AT(a,j,k-1)]) u[i].z -= q-p[AT(a,j,k-1)]; }

KERNEL carry(int n, const float* d, const float4* u, const float4* w, const float4* noise, float* out, float dt, float t, float back) { EACH(n) int k = i%(NZ*F), j = i/(NZ*F)%(NY*F), a = i/(NZ*F)/(NY*F); float x = (a+.5f)/F, y = (j+.5f)/F, z = (k+.5f)/F; float3 v = air(u, x, y, z); float s = dt/H;
    float om = w[AT(cl((int)x,NX), cl((int)y,NY), cl((int)z,NZ))].w, A = SMALL*fminf(om*H, 9); float3 q = whirl(noise, a - v.x*F*t*.0f, j, k + t*9); v.x += A*q.x; v.y += A*q.y; v.z += A*q.z; if (z < 1.5f && v.z < 0) v.z *= z/1.5f;
    float3 h = air(u, x-.5f*s*v.x*back, y-.5f*s*v.y*back, z-.5f*s*v.z*back); h.x += A*q.x; h.y += A*q.y; h.z += A*q.z; out[i] = fine(d, (x-s*h.x*back)*F-.5f, (y-s*h.y*back)*F-.5f, (z-s*h.z*back)*F-.5f); }
KERNEL sharpen(int n, const float* d, const float* fw, const float* bk, const float4* u, float* out, const float* E, const unsigned char* s, float dt, float front, float speed, float fade, float cx, float cy, float cz) { EACH(n) int k = i%(NZ*F), j = i/(NZ*F)%(NY*F), a = i/(NZ*F)/(NY*F); float x = (a+.5f)/F, y = (j+.5f)/F, z = (k+.5f)/F; float3 v = air(u, x, y, z); Tri t = tri((x-dt/H*v.x)*F-.5f, (y-dt/H*v.y)*F-.5f, (z-dt/H*v.z)*F-.5f, NX*F, NY*F, NZ*F); float lo = 1e9f, hi = 0;
    for (int q = 0; q < 8; q++) { float g = d[FAT(t.i+(q&1), t.j+(q>>1&1), t.k+(q>>2))]; lo = fminf(lo, g); hi = fmaxf(hi, g); } lo = fminf(lo, fw[i]); hi = fmaxf(hi, fw[i]); float r = clampf(fw[i] + .5f*(d[i]-bk[i]), lo, hi) + E[i]*dt*(F*F*F)/(H*H*H);
    if (speed > 0) { float X = LOX+x*H, Y = LOY+y*H, Z = z*H, dx = X > 62 ? X-62 : X < -62 ? X+62 : 0, dy = Y > 24 ? Y-24 : Y < 0 ? Y : 0, l = sqrtf(dx*dx+dy*dy); unsigned q = ((a/3)*73856093u ^ (j/3)*19349663u ^ (k/3)*83492791u); q = (q ^ q>>13)*1274126177u; r += dt*speed*SKIRT*expf(-(l-front)*(l-front)/18)*expf(-Z/1.4f)*((q>>8&255)/128.f); }
#if V2
    { float ex = LOX+x*H-cx, ey = LOY+y*H-cy, ez = z*H-cz; r *= 1 - .5f*clampf((22 - sqrtf(ex*ex+ey*ey+ez*ez))/14, 0, 1); }      // the air round the lens stays clear
#endif
    r *= fade; if (s[AT(cl((int)x,NX), cl((int)y,NY), cl((int)z,NZ))]) r *= .5f; out[i] = r < 2e-4f ? 0 : r; }
KERNEL coarse(int n, const float* d, float* c) { EACH(n) int k = i%NZ, j = i/NZ%NY, a = i/NZ/NY; float t = 0; for (int x = 0; x < F; x++) for (int y = 0; y < F; y++) for (int z = 0; z < F; z++) t += d[FAT(a*F+x, j*F+y, k*F+z)]; c[i] = t/(F*F*F); }
KERNEL pack(int n, const float* d, unsigned char* o) { EACH(n) o[i] = (unsigned char)clampf(sqrtf(d[i])*160 + .5f, 0, 255); }
"""


def whirls(seed=2, n=64):
    """swirling small movement without sources, repeats every n cells, mean square 1"""
    rng = np.random.default_rng(seed); k = np.fft.fftfreq(n) * n; K = np.stack(np.meshgrid(k, k, k, indexing="ij"), -1); q = np.linalg.norm(K, axis=-1); amp = np.where((q >= 5) & (q < 26), np.maximum(q, 1) ** (-11 / 6 - 1), 0); F = np.stack([np.fft.fftn(rng.normal(size=(n,) * 3)) for _ in range(3)], -1) * amp[..., None]; v = np.fft.ifftn(1j * np.cross(K, F), axes=(0, 1, 2)).real; return np.concatenate([v / v.std(), np.zeros((n, n, n, 1))], -1).reshape(-1, 4).astype(np.float32)


HITS = ((3.55, 110.0, .5),) if V2 else ((3.85, 190.0, .9),)                                     # the strongest hit: a wave in the air runs over the plain and lifts a skirt of dust (time, speed, how long)


def wave(t):
    for h, v, k in HITS:
        if h <= t < h + 2.6 * k: a = np.exp(-(t - h) / k); return v * k * (1 - a), v * a
    return 0.0, 0.0


def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--src", default=CACHE); ap.add_argument("--out", default=""); ap.add_argument("--end", type=float, default=END); ap.add_argument("--fine", type=int, default=2); ap.add_argument("--cell", type=float, default=1.0); ap.add_argument("--vdb", type=int, default=1); a = ap.parse_args(); a.out = a.out or a.src; H = a.cell; F = a.fine; n = np.round((HI - LO) / H).astype(int); N = int(np.prod(n)); L = shapes(); pw, ph = max(p["im"].shape[1] for p in L), max(p["im"].shape[0] for p in L); pic = np.full((len(L), ph, pw), 9.0, np.float32); info = np.array([[p["x0"], p["z0"], p["y0"], p["y1"], *p["im"].shape[::-1]] for p in L], np.float32)
    for k, p in enumerate(L): pic[k, :p["im"].shape[0], :p["im"].shape[1]] = p["im"]
    r = np.load(os.path.join(a.src, "rest.npz")); each = (float(r["dx"]) / .4) ** 3; f = lambda v: f"{float(v)!r}f"      # how many grains of the fine run one grain stands for
    g = Gpu(SOURCE, dict(NX=n[0], NY=n[1], NZ=n[2], F=F, H=f(H), LOX=f(LO[0]), LOY=f(LO[1]), LOZ=f(LO[2]), HP=f(L[0]["h"]), PX=pw, PZ=ph, NS=len(L), EMIT=f(.0055 * each), DRAG=f(1.6 * each / H**3), HEAVY=f(5.0), CONF=f(.35), SMALL=f(.45), SKIRT=f(.007), DT=f(1 / FPS / SUB), TRAIL=6, V2=int(V2)))
    Z = g.zeros; u, u2, w, M = (Z((N, 4)) for _ in range(4)); p, b, d1 = (Z(N) for _ in range(3)); s = Z(N, np.uint8); NF = N * F**3; d, fw, bk, E = (Z(NF) for _ in range(4)); out8 = Z(NF, np.uint8); m = len(r["loose"]); X, V, R = Z((m, 3), np.uint16), Z((m, 3), np.float16), Z(m, np.uint8); box = g.array(np.r_[r["lo"], (r["hi"] - r["lo"]) / 65535], np.float32); noise = g.array(whirls()); PIC, INFO = g.array(pic), g.array(info); LI, VS = Z(len(L)), Z(len(L)); t0 = time.time(); dt = 1 / FPS / SUB; print(f"NOTE air {n}, dust {n * F}, card {g.used / 1e9:.1f} GB", flush=True)
    if a.vdb: import openvdb as vdb
    for i in range(int(a.end * FPS) + 1):
        q = np.load(os.path.join(a.src, f"f{i:04d}.npz")); X.set(q["x"]); V.set(q["v"]); R.set(q["rho"])
        for k in range(SUB):
            t = (i + k / SUB) / FPS; l0, l1 = lift([t, t + dt]); LI.set(l1.astype(np.float32)); VS.set(((l1 - l0) / dt).astype(np.float32)); front, speed = wave(t); M.zero(); E.zero(); g.run("solids", N, s, PIC, INFO, LI); g.run("drop", m, X, V, R, box, k * dt, u, M, d, E, .7 * min(max(((3.55 if V2 else 3.95) - t) / .15, 0), 1), i * SUB + k); g.run("push", N, u, M, d1, s, VS, u2, dt, front, speed, t); u, u2 = u2, u; g.run("swirl", N, u, w); g.run("spin", N, w, s, u, dt); g.run("diverge", N, u, s, b)
            for c in range(60): g.run("relax", N, b, s, p, c & 1)
            g.run("project", N, p, s, u); g.run("swirl", N, u, w); g.run("carry", NF, d, u, w, noise, fw, dt, t, 1.0); g.run("carry", NF, fw, u, w, noise, bk, dt, t, -1.0); fade = 1 - dt * ((.05 + .9 * min(max((t - 3.7) / .5, 0), 1)) if V2 else .05 if t < 5.8 else .05 + 1.0 * min((t - 5.8) / 1.7, 1)); g.run("sharpen", NF, d, fw, bk, u, E, E, s, dt, front, speed, fade, *(float(v) for v in (camera(t)[:3] if V2 else (0, 0, -1e9)))); d, E = E, d; g.run("coarse", N, d, d1); g.wait()
        g.run("pack", NF, d, out8); q = out8.get().reshape(*(n * F)); c = d1.get(); np.savez(os.path.join(a.out, f"p{i:04d}.npz"), d=np.clip(np.sqrt(c) * 160, 0, 255).astype(np.uint8).reshape(*n), lo=LO, h=H)
        if a.vdb: v = vdb.FloatGrid(); v.copyFromArray((q.astype(np.float32) / 160) ** 2, tolerance=0.0008); v.name = "density"; v.gridClass = vdb.GridClass.FOG_VOLUME; v.transform = vdb.createLinearTransform(H / F); v.transform.postTranslate(tuple(LO + H / F / 2)); v.saveFloatAsHalf = True; vdb.write(os.path.join(a.out, f"d{i:04d}.vdb"), grids=[v])
        if i % 12 == 0: U = u.get(); sp = np.linalg.norm(U[:, :3], axis=1); assert np.isfinite(sp).all(), "the air blew up"; print(f"DUST frame {i} t {i / FPS:.2f} air up to {sp.max():.0f} m/s, left divergence {abs(b.get()).mean():.3f}, dust mean {c.mean():.4f} most {c.max():.1f}, {time.time() - t0:.0f} s", flush=True)


if __name__ == "__main__": main()
