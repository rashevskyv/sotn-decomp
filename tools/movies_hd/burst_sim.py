"""KONAMI breaks out of the ground: the simulation of the earth, on the graphics card (CUDA through gpu.py).
python burst_sim.py [--dx .4] [--end 9.5] [--out cache/burst]     then  python burst_view.py cache/burst out.mp4
Material point method: dry soil that holds together until it breaks (Drucker-Prager in stress space, no singular values needed), and in it thousands of hard stones. A stone is a set of points that moves as one rigid body; the grid does all contacts.
Stones start glued in slabs; a slab breaks into its stones when the grid pulls it apart. The letters and the two ribbons of the sign are solid bodies that drive up from below. The set is in burst_set.py. Gravity 12.5 m/s2, a little stronger than real: the fall reads better in the short movie.
Output, one file a frame (24 a second): cache/burst/f0000.npz = pose of every stone, places of the loose grains (uint16), and rest.npz = the shapes at the start."""
import argparse, math, os, time
import numpy as np
from scipy.spatial import cKDTree
from gpu import Gpu
from burst_set import CACHE, CRUST, DEPTH, END, FPS, STONES, V2, Y0, lift, noise2, pit, shapes, sites, thick, warp

HERE = os.path.dirname(os.path.abspath(__file__))
LO, HI = np.array([-92.0, -76.0, -6.4]), np.array([92.0, 62.0, 166.0])      # the box of the grid
SOIL = dict(K=3600.0, G=1500.0, mu=.62, coh=26.0, ten=9.0, cap=220.0)      # divided by the density: K is the square of the speed of sound


# ---------------------------------------------------------------- the pieces of the crust
def pieces(seed=3):
    """middle of every rock under the plates. Many small ones, few big ones"""
    rng = np.random.default_rng(seed); n = STONES; P = np.column_stack([rng.uniform(-84, 84, n), rng.uniform(Y0, 44, n), rng.uniform(-CRUST, -1.0, n)]); size = 1.55 * rng.choice([.5, .72, 1.0, 1.5, 2.1], n, p=(.28, .28, .24, .14, .06)) * (.75 + .6 * noise2(P[:, 0] / 9, P[:, 1] / 9, 7)); k = pit(P[:, 0], P[:, 1]) > 1.5; P, size = P[k], size[k]
    order = np.argsort(-size + rng.uniform(0, .5, len(P))); P, size = P[order], size[order]; keep = np.zeros(len(P), bool); cell = {}
    for i, (p, s) in enumerate(zip(P, size)):                   # throw the big ones first, then fill the gaps
        k = tuple((p // 4).astype(int)); ok = True
        for a in np.ndindex(3, 3, 3):
            for j in cell.get((k[0] + a[0] - 1, k[1] + a[1] - 1, k[2] + a[2] - 1), ()):
                if ((P[j] - p) ** 2).sum() < (.5 * (size[j] + s)) ** 2: ok = False; break
            if not ok: break
        if ok: keep[i] = True; cell.setdefault(k, []).append(i)
    return P[keep]


def slabs(P, seed=4):
    """pieces that hang together at first: number of the slab for each place"""
    rng = np.random.default_rng(seed); n = int(360 * (44 - Y0) / 68); Q = np.column_stack([rng.uniform(-84, 84, n), rng.uniform(Y0, 44, n)]); w = np.column_stack([noise2(P[:, 0] / 3, P[:, 1] / 3, 11), noise2(P[:, 0] / 3, P[:, 1] / 3, 12)]) * 2.5; return cKDTree(Q).query(P[:, :2] + w)[1].astype(np.int64)


# ---------------------------------------------------------------- the solver
SOURCE = r"""
struct M3 { float a[9]; };
FN float3 mul(const M3& m, float3 v) { return make_float3(m.a[0]*v.x+m.a[1]*v.y+m.a[2]*v.z, m.a[3]*v.x+m.a[4]*v.y+m.a[5]*v.z, m.a[6]*v.x+m.a[7]*v.y+m.a[8]*v.z); }
FN float3 V(float4 a) { return make_float3(a.x, a.y, a.z); }
FN float3 operator+(float3 a, float3 b) { return make_float3(a.x+b.x, a.y+b.y, a.z+b.z); }
FN float3 operator-(float3 a, float3 b) { return make_float3(a.x-b.x, a.y-b.y, a.z-b.z); }
FN float3 operator*(float3 a, float k) { return make_float3(a.x*k, a.y*k, a.z*k); }
FN float dot(float3 a, float3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
FN float3 cross(float3 a, float3 b) { return make_float3(a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x); }
FN float clampf(float x, float a, float b) { return fminf(fmaxf(x, a), b); }
FN M3 rot(float4 q) { float w=q.x, x=q.y, y=q.z, z=q.w; return {{1-2*(y*y+z*z), 2*(x*y-w*z), 2*(x*z+w*y), 2*(x*y+w*z), 1-2*(x*x+z*z), 2*(y*z-w*x), 2*(x*z-w*y), 2*(y*z+w*x), 1-2*(x*x+y*y)}}; }
FN float3 org() { return make_float3(LOX, LOY, LOZ); }
struct Soil { float s[6], J, dam, hard; };                       // stress without pressure, volume, how broken, own strength
struct Body { float4 c, q, X; float I[6]; float m, tear, e; float4 vc, w; };      // place, turn (w first), place at the start, inertia at the start, points; speed, spin
struct Sum { float v[3], L[3], e; };

FN int body_of(int r, const int* slab, const int* glued) { int k = slab[r]; return glued[k] ? NR + k : r; }

KERNEL p2g(int n, int nr, float4* x, float4* v, M3* C, Soil* S, float4* grid, float dt) { EACH(n)
    M3 c = C[i]; float P, s[6] = {0,0,0,0,0,0}, vol = 1;
    if (i < nr) P = fminf(CAP, KK * fmaxf(x[i].w / 1.06f - 1, 0));      // stones only push back when they are pressed together
    else {
        Soil& q = S[i - nr]; float* a = c.a; float tr = a[0]+a[4]+a[8]; q.J = clampf(q.J * (1 + dt*tr), 1 / (1 + CAP/KK), 1.6f); float room = 1 / clampf(x[i].w, .6f, 1.6f) - q.J; q.J += room * q.dam * dt * (room < 0 ? 5 : 40);
        float A = (a[1]-a[3])*.5f*dt, B = (a[2]-a[6])*.5f*dt, D = (a[5]-a[7])*.5f*dt, k = 2*GG*dt, *o = q.s, xx=o[0], yy=o[1], zz=o[2], xy=o[3], xz=o[4], yz=o[5];
        s[0] = xx + 2*(A*xy+B*xz) + k*(a[0]-tr/3); s[1] = yy + 2*(-A*xy+D*yz) + k*(a[4]-tr/3); s[2] = zz - 2*(B*xz+D*yz) + k*(a[8]-tr/3);
        s[3] = xy + A*(yy-xx) + B*yz + D*xz + k*(a[1]+a[3])*.5f; s[4] = xz + A*yz + B*(zz-xx) - D*xy + k*(a[2]+a[6])*.5f; s[5] = yz - A*xz - B*xy + D*(zz-yy) + k*(a[5]+a[7])*.5f;
        P = KK * (1/q.J - 1); float whole = 1 - q.dam, t = sqrtf(.5f*(s[0]*s[0]+s[1]*s[1]+s[2]*s[2]) + s[3]*s[3]+s[4]*s[4]+s[5]*s[5] + 1e-9f), most = MU*fmaxf(P, 0) + COH*q.hard*whole;
        if (P < -TEN*q.hard*whole) q.dam = 1; else if (t > most) q.dam = fminf(1, q.dam + dt*25*clampf(t/fmaxf(most, 1)-1, 0, 1));
        float f = fminf(1, most/t); for (int j = 0; j < 6; j++) o[j] = s[j] *= f; if (q.dam > .99f) P = fmaxf(P, 0); vol = q.J;
    }
    float k = -dt*4/(DX*DX)*vol; c.a[0] += k*(s[0]-P); c.a[4] += k*(s[1]-P); c.a[8] += k*(s[2]-P); c.a[1] += k*s[3]; c.a[3] += k*s[3]; c.a[2] += k*s[4]; c.a[6] += k*s[4]; c.a[5] += k*s[5]; c.a[7] += k*s[5];
    float3 u = (V(x[i]) - org()) * (1/DX); int bx = (int)(u.x-.5f), by = (int)(u.y-.5f), bz = (int)(u.z-.5f); float3 f = u - make_float3(bx, by, bz); float w[3][3];
    float ff[3] = {f.x, f.y, f.z}; for (int d = 0; d < 3; d++) { float g = ff[d]; w[0][d] = .5f*(1.5f-g)*(1.5f-g); w[1][d] = .75f-(g-1)*(g-1); w[2][d] = .5f*(g-.5f)*(g-.5f); }
    for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) for (int d = 0; d < 3; d++) {
        float ww = w[a][0]*w[b][1]*w[d][2]; float3 p = V(v[i]) + mul(c, make_float3(a-f.x, b-f.y, d-f.z)*DX); float4* g = grid + ((size_t)(bx+a)*NY + by+b)*NZ + bz+d; atomicAdd(&g->x, ww*p.x); atomicAdd(&g->y, ww*p.y); atomicAdd(&g->z, ww*p.z); atomicAdd(&g->w, ww); }
}

FN float3 slide(float3 v, float3 body, float3 N, float mu) { float3 u = v - body; float un = dot(u, N); if (un >= 0) return v; float3 t = u - N*un; float l = sqrtf(dot(t, t)); return body + t*(l > 1e-6f ? fmaxf(0, 1 + mu*un/l) : 0); }

KERNEL borders(int n, float4* grid, const float4* ground, const float* pic, const float* info, const float* lift, int step, float dt) { EACH(n)
    float4 g = grid[i]; if (g.w < 1e-6f) return; float3 v = V(g)*(1/g.w); v.z -= dt*12.5f; v = v*(1 - dt*.06f); int iz = i%NZ, iy = i/NZ%NY, ix = i/NZ/NY; float x = LOX+ix*DX, y = LOY+iy*DX, z = LOZ+iz*DX; float4 h = ground[ix*NY+iy];
    if (z < -h.w + .3f*DX) v = slide(v, make_float3(0,0,0), V(h), .7f);
    float now = step*dt;
#if V2
    if (now > .15f && now < 2.3f) {      // the second take: a ridge in front of the word, from near left to far right
        float ax = -30, ay = -34, ex = 48, ey = 36, s = clampf(((x-ax)*ex + (y-ay)*ey)/(ex*ex+ey*ey), 0, 1), dx = x-ax-s*ex, dy = y-ay-s*ey, d = sqrtf(dx*dx+dy*dy) + 1.3f*sinf(x*.43f+y*.19f) + .8f*sinf(y*.9f-x*.31f);
        float go = clampf((now - .2f - .3f*s)/.9f, 0, 1), lump = 1 + .28f*sinf(s*31+1) + .18f*sinf(s*73), high = 5.0f*lump*expf(-d*d/22), top = -4 + high*go*go*(3-2*go), up = high*6*go*(1-go)/.9f;
        if (z < top && up > .1f && z > -3.9f) { v.z = fmaxf(v.z, up); v.y -= dt*up*1.2f; }      // the crust heaves
        float jet = 1 + .5f*sinf(x*.7f+1.1f)*sinf(y*.55f+x*.2f) + .35f*sinf(x*1.6f+z*1.3f+y);
        float k = (now > 1.33f && now < 1.40f && d < 6 ? 1.0f : 0) + (now > 1.90f && now < 1.96f && d < 5 && s < .7f ? .6f : 0);      // it breaks: stones up and toward the camera
        if (k > 0 && z > -2.5f && z < 8) v = v + make_float3(-.22f + .2f*sinf(y*.8f+z), -.80f, .95f)*(dt*160*k*jet);
    }
#endif
    if (!V2 && now > 3.86f && now < 3.92f && z > .5f && fabsf(x) < 70) {      // the letters stop with the strongest hit of the sound: the blow throws the earth off them, in jets
        float s = clampf((y-6.5f)/4, -1, 1), far = fmaxf(fabsf(y-6.5f)-6.5f, 0), jet = 1 + .45f*sinf(x*.55f+1.3f)*sinf(z*.6f+x*.21f) + .4f*sinf(x*1.7f+z*1.1f); float3 d = make_float3(x*.006f, s, .28f+.4f*(1-fabsf(s))); v = v + d*(640*dt*jet*expf(-far/6)*clampf((40-z)/12, 0, 1)); }
    for (int k = 6; !V2 && k < NS; k++) { const float* f = info + k*6; float T = k == 6 ? 5.2f : 5.6f, mid = (f[2]+f[3])/2; if (now < T || now > T+.05f || fabsf(y-mid) > 9) continue; float uu = (x-f[0])/HP, vv = (z-f[1])/HP; if (uu < 0 || vv < 0 || uu >= f[4]-1 || vv >= f[5]-1 || pic[k*PX*PZ + (int)vv*PX + (int)uu] > 2.5f) continue; v.y += (y > mid ? 1 : -1)*520*dt; }      // the same for the two ribbons
    for (int k = 0; k < NS; k++) { const float* f = info + k*6; if (y < f[2] - .5f*DX || y > f[3] + .5f*DX) continue;      // x0 z0 y0 y1 width height
        float up = lift[step*NS+k], vz = (lift[(step+1)*NS+k]-up)/dt, uu = (x-f[0])/HP, vv = (z-up-f[1])/HP; if (uu < 1 || uu >= f[4]-2 || vv >= f[5]-2) continue; int a = (int)uu, b = (int)fmaxf(vv, 1); const float* p = pic + k*PX*PZ + b*PX + a; float mid = (f[2]+f[3])/2, d = *p, dy = fabsf(y-mid)-(f[3]-f[2])/2; if (d >= 0) continue;
        float3 N = make_float3(p[1]-p[-1], 0, p[PX]-p[-PX]); if (dy > d) N = make_float3(0, y > mid ? 1 : -1, 0); float l = sqrtf(dot(N, N)); if (l > 1e-6f) v = slide(v, make_float3(0,0,vz), N*(1/l), .18f); }
    grid[i] = make_float4(v.x, v.y, v.z, g.w);
}

KERNEL g2p(int n, int nr, float4* x, float4* v, M3* C, const float4* grid, float dt) { EACH(n)
    float3 u = (V(x[i]) - org()) * (1/DX); int bx = (int)(u.x-.5f), by = (int)(u.y-.5f), bz = (int)(u.z-.5f); float3 f = u - make_float3(bx, by, bz); float w[3][3];
    float ff[3] = {f.x, f.y, f.z}; for (int d = 0; d < 3; d++) { float g = ff[d]; w[0][d] = .5f*(1.5f-g)*(1.5f-g); w[1][d] = .75f-(g-1)*(g-1); w[2][d] = .5f*(g-.5f)*(g-.5f); }
    float3 vn = make_float3(0,0,0); float rho = 0; M3 B; for (int j = 0; j < 9; j++) B.a[j] = 0;
    for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) for (int d = 0; d < 3; d++) {
        float ww = w[a][0]*w[b][1]*w[d][2]; float4 g = grid[((size_t)(bx+a)*NY + by+b)*NZ + bz+d]; float3 p = V(g)*ww; vn = vn + p; rho += ww*g.w; float o[3] = {a-f.x, b-f.y, d-f.z}; for (int j = 0; j < 3; j++) { B.a[j] += p.x*o[j]; B.a[3+j] += p.y*o[j]; B.a[6+j] += p.z*o[j]; } }
    for (int j = 0; j < 9; j++) C[i].a[j] = B.a[j]*4/DX; float3 p = V(x[i]);
    if (i >= nr) { p = p + vn*dt; float3 lo = org() + make_float3(2.1f, 2.1f, 2.1f)*DX, hi = org() + make_float3(NX-4, NY-4, NZ-4)*DX; float3 c = make_float3(clampf(p.x, lo.x, hi.x), clampf(p.y, lo.y, hi.y), clampf(p.z, lo.z, hi.z)); if (c.x != p.x || c.y != p.y || c.z != p.z) { vn = make_float3(0,0,0); c.z = lo.z; } p = c; }
    x[i] = make_float4(p.x, p.y, p.z, rho/PPC); v[i] = make_float4(vn.x, vn.y, vn.z, 0);
}

KERNEL gather(int nr, const float4* x, const float4* v, const M3* C, const int* rock, const int* slab, const int* glued, const Body* B, Sum* S) { EACH(nr)
    int b = body_of(rock[i], slab, glued); const float* c = C[i].a; float3 p = V(v[i]), L = cross(V(x[i])-V(B[b].c), p) + make_float3(c[7]-c[5], c[2]-c[6], c[3]-c[1])*(DX*DX/4); Sum& s = S[b];
    atomicAdd(s.v, p.x); atomicAdd(s.v+1, p.y); atomicAdd(s.v+2, p.z); atomicAdd(s.L, L.x); atomicAdd(s.L+1, L.y); atomicAdd(s.L+2, L.z);
}

FN bool away(float4 c) { return c.x < LOX+7 || c.x > LOX+NX*DX-7 || c.y < LOY+7 || c.y > LOY+NY*DX-7; }      // over the border of the grid a stone flies on alone
KERNEL move(int nb, Body* B, const Sum* S, const int* slab, const int* glued, float dt) { EACH(nb)
    bool live = i < NR ? !glued[slab[i]] : glued[i-NR]; if (!live) return; Body& b = B[i]; const Sum& s = S[i];
    if (away(b.c)) { float r = .3f*cbrtf(b.m)*DX*.5f, f = 1; b.vc.z -= 12.5f*dt; b.c.x += b.vc.x*dt; b.c.y += b.vc.y*dt; b.c.z += b.vc.z*dt; if (b.c.z < r) { b.c.z = r; if (b.vc.z < 0) { b.vc.z *= -.28f; b.vc.x *= .72f; b.vc.y *= .72f; b.w.x *= .7f; b.w.y *= .7f; b.w.z *= .7f; if (b.vc.z < .8f) { b.vc.z = 0; f = 1 - 5*dt; b.vc.x *= f; b.vc.y *= f; b.w.x *= f; b.w.y *= f; b.w.z *= f; } } }
        float4 q = b.q; float3 h = V(b.w)*(dt/2), z = make_float3(q.y, q.z, q.w), o = z + h*q.x + cross(h, z); float qw = q.x - dot(h, z), m = 1/sqrtf(qw*qw+dot(o, o)); b.q = make_float4(qw*m, o.x*m, o.y*m, o.z*m); return; }
    M3 R = rot(b.q); float3 l = make_float3(s.L[0], s.L[1], s.L[2]), k = make_float3(R.a[0]*l.x+R.a[3]*l.y+R.a[6]*l.z, R.a[1]*l.x+R.a[4]*l.y+R.a[7]*l.z, R.a[2]*l.x+R.a[5]*l.y+R.a[8]*l.z);
    float a=b.I[0], d=b.I[1], f=b.I[2], bb=b.I[3], c=b.I[4], e=b.I[5]; float A=d*f-e*e, D=c*e-bb*f, E=bb*e-c*d, det=a*A+bb*D+c*E; float3 o = make_float3(A*k.x+D*k.y+E*k.z, D*k.x+(a*f-c*c)*k.y+(bb*c-a*e)*k.z, E*k.x+(bb*c-a*e)*k.y+(a*d-bb*bb)*k.z)*(1/det); float3 w = mul(R, o); float lw = sqrtf(dot(w, w)); if (lw > 12) w = w*(12/lw);
    float3 vc = make_float3(s.v[0], s.v[1], s.v[2])*(1/b.m); b.vc = make_float4(vc.x, vc.y, vc.z, 0); b.w = make_float4(w.x, w.y, w.z, 0); b.c.x += vc.x*dt; b.c.y += vc.y*dt; b.c.z += vc.z*dt; if (b.c.z > org().z + (NZ-14)*DX) b.c.z = -999;      // over the top of the picture: gone
    float4 q = b.q; float3 h = w*(dt/2), z = make_float3(q.y, q.z, q.w), r = z + h*q.x + cross(h, z); float qw = q.x - dot(h, z), m = 1/sqrtf(qw*qw+dot(r, r)); b.q = make_float4(qw*m, r.x*m, r.y*m, r.z*m);
}

KERNEL carry(int nr, float4* x, float4* v, M3* C, const float4* X, const int* rock, const int* slab, const int* glued, const Body* B, Sum* S, float dt) { EACH(nr)
    int k = body_of(rock[i], slab, glued); const Body& b = B[k]; if (away(b.c)) { x[i] = make_float4(clampf(b.c.x, LOX+3*DX, LOX+(NX-4)*DX), clampf(b.c.y, LOY+3*DX, LOY+(NY-4)*DX), LOZ+2.1f*DX, x[i].w); v[i] = make_float4(0,0,0,0); C[i] = {{0,0,0,0,0,0,0,0,0}}; return; } float3 r = mul(rot(b.q), V(X[i])-V(b.X)), w = V(b.w), n = V(b.vc) + cross(w, r), d = V(v[i]) - n; atomicAdd(&S[k].e, dot(d, d)); float3 p = V(b.c) + r;
    float3 lo = org() + make_float3(2.1f, 2.1f, 2.1f)*DX, hi = org() + make_float3(NX-4, NY-4, NZ-4)*DX; x[i] = make_float4(clampf(p.x, lo.x, hi.x), clampf(p.y, lo.y, hi.y), clampf(p.z, lo.z, hi.z), x[i].w); v[i] = make_float4(n.x, n.y, n.z, 0); C[i] = {{0, -w.z, w.y, w.z, 0, -w.x, -w.y, w.x, 0}};
}

KERNEL strain(int nb, Body* B, const Sum* S, float dt) { EACH(nb) Body& b = B[i]; b.tear += (sqrtf(S[i].e/b.m) - b.tear)*30*dt; }
KERNEL split(int nrock, Body* B, const int* slab, const int* glued) { EACH(nrock)      // the stones of a slab that breaks go on with its place, turn and speed
    int k = slab[i]; if (!glued[k] || B[NR+k].tear < BREAK) return; const Body& s = B[NR+k]; Body& b = B[i]; float3 p = V(s.c) + mul(rot(s.q), V(b.X)-V(s.X)); b.c = make_float4(p.x, p.y, p.z, 0); b.q = s.q; }
KERNEL unglue(int nslab, const Body* B, int* glued) { EACH(nslab) if (glued[i] && B[NR+i].tear >= BREAK) glued[i] = 0; }
KERNEL poses(int nrock, const Body* B, const int* slab, const int* glued, float4* c, float4* q) { EACH(nrock)
    int k = slab[i]; const Body& b = B[i]; if (!glued[k]) { c[i] = b.c; q[i] = b.q; return; } const Body& s = B[NR+k]; float3 p = V(s.c) + mul(rot(s.q), V(b.X)-V(s.X)); c[i] = make_float4(p.x, p.y, p.z, 1); q[i] = s.q; }
"""
BODY, SOILSIZE, BREAK = 4 * 3 + 6 + 3 + 3 + 8, 9, .55          # floats in the structs above (Body is filled up to 16 bytes); BREAK = metres a second between the grid and the rigid slab


class Sim:
    def __init__(self, dx=.4, ppc=8, seed=1, end=END):
        self.dx = dx; self.n = n = np.ceil((HI - LO) / dx).astype(int) + 1; rng = np.random.default_rng(seed); h = dx / ppc ** (1 / 3)
        q = [np.arange(a + h / 2, b, h, dtype=np.float32) for a, b in ((-86, 86), (Y0 - 2, 46), (-DEPTH, 0))]; X = np.stack(np.meshgrid(*q, indexing="ij"), -1).reshape(-1, 3); X = X[X[:, 2] > -pit(X[:, 0], X[:, 1])]; X += (rng.random(X.shape, np.float32) - .5) * .5 * h
        P = sites(); d, near = cKDTree(P).query(warp(X[:, 0], X[:, 1]), k=2, workers=8); plate = (X[:, 2] > -thick(near[:, 0])) & (d[:, 1] - d[:, 0] > .22)      # the dry plates on top, loose soil in the cracks between them
        C = pieces(); dist, rock = cKDTree(C).query(X, k=2, workers=8); gap = .10 + .22 * noise2(X[:, 0] / 1.7, X[:, 1] / 1.7, 5); hard = ~plate & (X[:, 2] < -thick(near[:, 0]) - .12) & (dist[:, 1] - dist[:, 0] > gap) & (X[:, 2] > -CRUST + .5 * noise2(X[:, 0] / 3, X[:, 1] / 3, 9)); body = np.where(plate, near[:, 0], np.where(hard, len(P) + rock[:, 0], -1)); C = np.concatenate([np.c_[P, -.5 * thick(np.arange(len(P)))], C])
        few = np.bincount(body[body >= 0], minlength=len(C)) < 12; body[(body >= 0) & few[body]] = -1; new = np.cumsum(~few) - 1; body = np.where(body < 0, -1, new[body]); self.plate = np.where(np.arange(len(C)) < len(P), np.arange(len(C)), -1)[~few]; C = C[~few]; slab = slabs(C); order = np.argsort(np.where(body < 0, len(C) + 1, body), kind="stable"); X, body = X[order], body[order]; self.nr = nr = int((body >= 0).sum()); self.N = len(X); self.X, self.C, self.slab = X, C, slab; self.R, self.K = len(C), int(slab.max()) + 1; nb = self.R + self.K; r = self.rock = body[:nr]
        def sums(b): m = np.bincount(b, minlength=nb).astype(float); c = np.stack([np.bincount(b, X[:nr, k], nb) for k in range(3)], 1) / np.maximum(m, 1)[:, None]; d = X[:nr] - c[b]; s = lambda a: np.bincount(b, a, nb); x, y, z = d.T; return m, c, np.stack([s(y * y + z * z), s(x * x + z * z), s(x * x + y * y), -s(x * y), -s(x * z), -s(y * z)], 1)
        a, b = sums(r), sums(self.R + slab[r]); self.m, self.Xc, I = (p + q for p, q in zip(a, b)); I[:, :3] += np.maximum(self.m, 1)[:, None] * dx * dx / 2; L = shapes(); pw, ph = max(p["im"].shape[1] for p in L), max(p["im"].shape[0] for p in L); pic = np.full((len(L), ph, pw), 9.0, np.float32); info = np.array([[p["x0"], p["z0"], p["y0"], p["y1"], *p["im"].shape[::-1]] for p in L], np.float32)
        for k, p in enumerate(L): pic[k, :p["im"].shape[0], :p["im"].shape[1]] = p["im"]
        self.sub = math.ceil(1 / FPS / (.36 * dx / 84)); self.dt = 1 / FPS / self.sub; f = lambda v: f"{float(v)!r}f"
        g = self.g = Gpu(SOURCE, dict(DX=f(dx), LOX=f(LO[0]), LOY=f(LO[1]), LOZ=f(LO[2]), NX=n[0], NY=n[1], NZ=n[2], NR=self.R, KK=f(SOIL["K"]), GG=f(SOIL["G"]), MU=f(SOIL["mu"]), COH=f(SOIL["coh"]), TEN=f(SOIL["ten"]), CAP=f(SOIL["cap"]), HP=f(L[0]["h"]), PX=pw, PZ=ph, NS=len(L), PPC=f(ppc), BREAK=f(BREAK), V2=int(V2)))
        F = np.float32; B = np.zeros((nb, BODY), F); B[:, 0:3] = B[:, 8:11] = self.Xc; B[:, 4] = 1; B[:, 12:18] = I; B[:, 18] = np.maximum(self.m, 1); st = np.zeros((self.N - nr, SOILSIZE), F); st[:, 6] = 1; st[:, 8] = .35 + 1.3 * noise2(X[nr:, 0] / 2.1, X[nr:, 1] / 2.1, 4)
        x, y = np.meshgrid(*(LO[k] + np.arange(n[k]) * dx for k in (0, 1)), indexing="ij"); p = pit(x, y); gx, gy = np.gradient(p, dx); u = np.stack([gx, gy, np.ones_like(p)], -1); u /= np.linalg.norm(u, axis=-1, keepdims=True); T = np.arange(int(end * FPS * self.sub) + 2 * self.sub) * self.dt; tops = lift(T)
        self.a = dict(x=g.array(np.c_[X, np.ones(self.N)], F), X=g.array(np.c_[X[:nr], np.zeros(nr)], F), v=g.zeros((self.N, 4)), C=g.zeros((self.N, 9)), S=g.array(st), grid=g.zeros((int(np.prod(n)), 4)), ground=g.array(np.concatenate([u, p[..., None]], -1).reshape(-1, 4), F), pic=g.array(pic), info=g.array(info), tops=g.array(tops, F), rock=g.array(r, np.int32), slab=g.array(slab, np.int32), glued=g.array(np.ones(self.K), np.int32), B=g.array(B), sum=g.zeros((nb, 7)), pc=g.zeros((self.R, 4)), pq=g.zeros((self.R, 4))); self.k = 0
        print(f"NOTE points {self.N / 1e6:.2f} million, in stones {nr / self.N:.2f}, stones {self.R}, slabs {self.K}, grid {n}, {self.sub} steps a frame, memory of the card {g.used / 1e9:.1f} GB", flush=True)

    def step(self):
        g, a, dt, nr = self.g, self.a, self.dt, self.nr; nb = self.R + self.K; a["grid"].zero(); g.run("p2g", self.N, nr, a["x"], a["v"], a["C"], a["S"], a["grid"], dt); g.run("borders", a["grid"].shape[0], a["grid"], a["ground"], a["pic"], a["info"], a["tops"], self.k, dt); g.run("g2p", self.N, nr, a["x"], a["v"], a["C"], a["grid"], dt)
        a["sum"].zero(); w = (a["rock"], a["slab"], a["glued"]); g.run("gather", nr, a["x"], a["v"], a["C"], *w, a["B"], a["sum"]); g.run("move", nb, a["B"], a["sum"], a["slab"], a["glued"], dt); g.run("carry", nr, a["x"], a["v"], a["C"], a["X"], *w, a["B"], a["sum"], dt); g.run("strain", nb, a["B"], a["sum"], dt); g.run("split", self.R, a["B"], a["slab"], a["glued"]); g.run("unglue", self.K, a["B"], a["glued"]); self.k += 1

    def state(self): a = self.a; self.g.run("poses", self.R, a["B"], a["slab"], a["glued"], a["pc"], a["pq"]); self.g.wait(); return a["pc"].get()[:, :3], a["pq"].get(), a["x"].get()[self.nr:], a["v"].get()[self.nr:, :3]


def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--dx", type=float, default=.4); ap.add_argument("--end", type=float, default=END); ap.add_argument("--out", default=CACHE); a = ap.parse_args(); os.makedirs(a.out, exist_ok=True); s = Sim(a.dx, end=a.end); t0 = time.time(); pack = lambda x: ((x[:, :3] - LO) / (HI - LO) * 65535).clip(0, 65535).astype(np.uint16)
    np.savez(os.path.join(a.out, "rest.npz"), C=s.C, plate=s.plate, slab=s.slab, Xc=s.Xc[:s.R], size=s.m[:s.R], stone=s.X[:s.nr].astype(np.float32), rock=s.rock, loose=pack(s.X[s.nr:]), lo=LO, hi=HI, dx=a.dx, tops=lift(np.arange(int(a.end * FPS) + 1) / FPS))
    for n in range(int(a.end * FPS) + 1):
        c, q, x, v = s.state(); np.savez(os.path.join(a.out, f"f{n:04d}.npz"), c=c, q=q, x=pack(x), v=v.astype(np.float16), rho=(x[:, 3] * 100).clip(0, 255).astype(np.uint8))
        if n % 12 == 0: sp = np.linalg.norm(v, axis=1); p = np.percentile(sp, (50, 99, 99.9)); print(f"RUN frame {n} t {n / FPS:.2f} speed 50/99/99.9/100 % {p[0]:.1f} {p[1]:.1f} {p[2]:.1f} {sp.max():.1f} m/s, higher than the letters: {int((x[:, 2] > 24).sum())}, highest {x[:, 2].max():.1f} m, stones up to {c[:, 2].max():.1f} m, slabs that hold {int(s.a['glued'].get().sum())}, broken soil {float((s.a['S'].get()[:, 7] > .9).mean()):.2f}, {time.time() - t0:.0f} s", flush=True); assert np.isfinite(x).all() and np.isfinite(c).all() and sp.max() < 260, "the solver blew up"
        for _ in range(s.sub): s.step()


if __name__ == "__main__": main()
