import sys; sys.path.insert(0,'.')
import numpy as np, shots
from scipy.optimize import least_squares
cam={}
from scipy.spatial.transform import Rotation as Rot
def view(s,t):
    if (s,t) not in cam:
        e,l,u,f=shots.camera(s)(t); r=np.cross(l,u); cam[s,t]=(e,np.stack([r,-np.array(u),l]),160/np.tan(np.radians(f/2)))
    return cam[s,t]
def proj(P,v,o): e,R,f=v; q=(np.atleast_2d(P)-e)@R.T; return 160+f*q[:,0]/q[:,2],120+f*q[:,1]/q[:,2]
th=np.linspace(0,2*np.pi,72,endpoint=False)
ring=lambda x,y,z,r:np.stack([x+r*np.cos(th),y+r*np.sin(th),0*th+z],1)
# marks: names r1 r2 ridge ends, el/en eave far-left / near-left, bl/bn base corners, br far right, tip, T turret tip, tl/tr turret limbs at the base plate, wl/wr at the eaves, bt/bb lowest/highest y of the plate, pl/pr pole limbs at a height
V={('pair',5.4):dict(r1=(101.5,7),r2=(123.3,11),el=(82.5,58),en=(88,35),bl=(84.8,83),bn=(91,70),tip=(107,109),T=(136.5,19),tl=120.5,tr=149.5,pole=(133.8,100),pw=6.3,by=78,k=193.5,kr=270,ky=101),
 ('towers',56.6):dict(r1=(101,41),r2=(120,36),el=(77.5,79),bl=(80,111),tip=(107,144),tl=106,tr=133,pole=(117,160),pw=7.3,by=113,k=188.5,ky=108),
 ('towers',59.0):dict(r1=(121,47),r2=(143,43),el=(100,85),bl=(104,115),tip=(131,149),tl=131,tr=158.5,pole=(143.8,158),pw=6.6,by=118,k=213.5,ky=116),
 ('vortex',14.5):dict(tip=(10,229),bn=(9,168),br=(71,222),tl=55,tr=99,keep=(200.7,143),plate=(77,182)),
 ('vortex',13.5):dict(tip=(62,178),bn=(56,141),bl=(54,176),br=(99,181),tl=85.5,tr=119,keep=(196,130),plate=(102,150))}
N=17
def parts(p):
    cx,cy,a,L,W,zt,zb,ze,zr,h,ov=p[:11]; c,s=np.cos(a),np.sin(a); at=lambda x,y,z:np.array([cx+x*c-y*s,cy+x*s+y*c,z])
    Q={}
    for n,(i,j) in dict(l=(-1,1),n=(-1,-1),m=(1,-1),r=(1,1)).items():
        Q['b'+n]=at(i*L/2,j*W/2,zb); Q['e'+n]=at(i*(L/2+ov),j*(W/2+ov),ze)
    Q['r1']=at(-h,0,zr); Q['r2']=at(h,0,zr); Q['tip']=at(0,0,zt); Q['T']=np.array([p[11],p[12],p[16]]); return Q
def res(p,full=0):
    Q=parts(p); px,py,r,zf,zw=p[11:16]; o=[]; lab=[]; off=p[N:].reshape(-1,6)
    for (key,m),of in zip(V.items(),off):
        e0,R0,f0=view(*key); v=(e0+of[:3],Rot.from_rotvec(of[3:]).as_matrix()@R0,f0); w=.5 if key[0]=='vortex' else 1
        for n,q in m.items():
            if n in Q: a=proj(Q[n],v,of); d=[a[0][0]-q[0],a[1][0]-q[1]]
            elif n in('tl','tr'): a=proj(ring(px,py,zf,r),v,of)[0]; d=[(a.min() if n=='tl' else a.max())-q]
            elif n=='pole': 
                z=np.linspace(40,75,200); a=proj(np.stack([0*z+px,0*z+py,z],1),v,of); d=[np.interp(q[1],a[1][::-1],a[0][::-1])-q[0]]
            elif n=='plate': a=proj(ring(px,py,zf,r),v,of); d=[(a[0].min()+a[0].max())/2-q[0],(a[1].min()+a[1].max())/2-q[1]]
            elif n=='by': a=proj((px,py,zf),v,of); d=[(a[1][0]-q-3)*.5]
            elif n=='k' and q: a=proj(ring(0,0,70.3,7.45),v,of)[0]; d=[a.min()-q]
            elif n=='kr': a=proj(ring(0,0,70.3,7.45),v,of)[0]; d=[a.max()-q]
            elif n=='ky': a=proj(ring(0,0,70.3,7.45),v,of); d=[a[1][a[0].argmin()]-q]
            elif n=='keep': a=proj((0,0,100),v,of); d=[a[0][0]-q[0],a[1][0]-q[1]]
            else: continue
            o+=[w*e for e in d]; lab+=[(key,n)]*len(d)
    o+=list((off*np.array([.5,.5,.5,8,8,8])).ravel())
    return (np.array(o),lab) if full else np.array(o)
import itertools
from collections import defaultdict
p0=np.r_[-13.7,-19.8,np.radians(57),7.9,6.7,66.6,73.2,78.8,85,2.,.5,-10,-17.5,2.2,74,79,84,np.zeros(6*len(V))]
lo=np.r_[-20,-28,-9,4,4,60,66,70,76,.5,0,-14,-22,1,66,70,76,-30*np.ones(6*len(V))]; hi=np.r_[-8,-12,9,14,14,72,78,84,95,5,1.5,-6,-13,4,80,85,92,30*np.ones(6*len(V))]
V0={k:dict(m) for k,m in V.items()}; cyc='lnmr'; R=[]
for kp,kt,kv in [(0,1,0)]:
    for (s,t),m in V0.items():
        k=dict(pair=kp,towers=kt,vortex=kv)[s]; q={}
        for n,v in m.items():
            if len(n)==2 and n[0] in 'be' and n[1:] in tuple(cyc): n=n[0]+cyc[(cyc.index(n[1])+k)%4]
            if n in('r1','r2') and k>=2: n='r'+'21'[int(n[1])-1]
            q[n]=v
        V[s,t]=q
    s=least_squares(res,p0,bounds=(lo,hi),loss='soft_l1',f_scale=2,max_nfev=25); R.append((s.cost,kp,kt,kv,s.x,{k:dict(v) for k,v in V.items()}))
R.sort(key=lambda r:r[0]); print([(round(r[0],1),)+r[1:4] for r in R[:8]])
names='cx cy ang L W zt zb ze zr h ov px py r zf zw zp'.split()
for c in R[:1]:
    V.update(c[5]); s=least_squares(res,c[4],bounds=(lo,hi),loss='soft_l1',f_scale=2,max_nfev=300); p=s.x; p2=p.copy(); p2[2]=np.degrees(p[2])%180
    print('cost',round(s.cost,1),c[1:4],{n:round(float(a),2) for n,a in zip(names,p2)}); print('shift',p[N:].reshape(-1,6).round(2).tolist())
    o,lab=res(p,1); D=defaultdict(list)
    for a,l in zip(o,lab): D[l].append(round(float(a),1))
    for key in V: print(key,'; '.join(f'{n}{D[key,n]}' for n in V[key] if (key,n) in D))

    e0,R0,f0=view('pair',5.4); of=p[N:N+6]; R1=Rot.from_rotvec(of[3:]).as_matrix()@R0; e1=e0+of[:3]
    import json; json.dump(dict(eye=e1.tolist(),look_at=(e1+50*R1[2]).tolist(),up=(-R1[1]).tolist(),fov_deg=39.0,part=dict(zip(names,p2.round(3).tolist()))),open('tmp/x/pair_cam.json','w'))
