import json,sys,subprocess,numpy as np
sys.path.insert(0,'.'); sys.path.insert(0,'tmp/x')
sys.argv=['s5.py','51.6']; g={}; exec(open('tmp/x/s5.py',encoding='utf8').read(),g)
import solve_cams as S, shots
from scipy.spatial.transform import Rotation as Rot
C={}
def key(t,e,R,fov): return dict(t=round(float(t),3),eye=[round(float(q),4) for q in e],look_at=[round(float(q),4) for q in e+50*R[2]],up=[round(float(-q),5) for q in R[1]],fov_deg=round(float(fov),4))
p=g['p']; cheb=np.polynomial.chebyshev.chebvander
for n,m,K,V,Vr,R0,hz,i,d,dr,mid,half in g['C']:
    lo,hi=mid-half,mid+half; T=np.arange(lo,hi+.01,.5); x=(T-mid)/half
    a=p[i:i+(d+1)*3].reshape(-1,3); b=p[i+(d+1)*3:i+(d+dr+2)*3].reshape(-1,3); E=cheb(x,d)@a; R=Rot.from_rotvec(cheb(x,dr)@b).as_matrix()@R0
    C[n]=[key(t,e,r,51.6) for t,e,r in zip(T,E,R)]
def dense(rows,lo,hi,sig=.35,dt=.1):
    """rows t,eye,R,fov (R as rotation) -> smooth keys at even steps; outside the rows the value goes on with the last speed and slows down"""
    from scipy.spatial.transform import Slerp
    t=np.array([r[0] for r in rows]); e=np.array([r[1] for r in rows]); R=Rot.from_matrix(np.array([r[2] for r in rows])); sl=Slerp(t,R)
    g=np.arange(lo-2,hi+2.001,dt); c=np.clip(g,t[0],t[-1]); E=np.stack([np.interp(c,t,e[:,i]) for i in range(3)],1); V=sl(c).as_matrix()
    for side,m in ((0,g<t[0]),(-1,g>t[-1])):
        k=(0,min(4,len(t)-1)) if side==0 else (max(-5,-len(t)),-1); h=t[k[1]]-t[k[0]]; w=(R[k[0]].inv()*R[k[1]]).as_rotvec()/h; v=(e[k[1]]-e[k[0]])/h
        x=2.5*np.tanh((g[m]-t[side])/2.5); E[m]=e[side]+x[:,None]*v; V[m]=(R[side]*Rot.from_rotvec(x[:,None]*w)).as_matrix()
    n=int(4*sig/dt); w=np.exp(-.5*(np.arange(-n,n+1)*dt/sig)**2); w/=w.sum(); sm=lambda A:np.apply_along_axis(lambda q:np.convolve(np.pad(q,n,mode='reflect',reflect_type='odd'),w,'valid'),0,A)
    E=sm(E); V=sm(V.reshape(len(g),9)).reshape(-1,3,3); u,_,vt=np.linalg.svd(V); V=u@vt
    ok=(g>=lo-.31)&(g<=hi+.31); return [key(a,b,c,rows[0][3]) for a,b,c in zip(g[ok],E[ok],V[ok])]
raw={n:[(k['t'],np.array(k['eye']),None) for k in C[n]] for n in C}
RR={}
for n,m,K,V,Vr,R0,hz,i,d,dr,mid,half in g['C']:
    lo,hi=mid-half,mid+half; T=np.arange(lo,hi+.01,.25); x=(T-mid)/half; a=p[i:i+(d+1)*3].reshape(-1,3); b=p[i+(d+1)*3:i+(d+dr+2)*3].reshape(-1,3)
    RR[n]=[(t,e,r,51.6) for t,e,r in zip(T,cheb(x,d)@a,Rot.from_rotvec(cheb(x,dr)@b).as_matrix()@R0)]
# lakeA before 16 s: only water. The camera goes on straight back, the view goes down.
A=RR['lakeA']; v=(A[8][1]-A[0][1])/2; f=160/np.tan(np.radians(25.8)); l0=A[0][2][2]; az=l0[:2]/np.hypot(*l0[:2]); early=[]
for t in np.arange(9.5,15.9,.25):
    yh=np.interp(t,[9.5,12,14,16],[-150,-120,-55,120+f*l0[2]/np.hypot(*l0[:2])]); q=(yh-120)/f; l=np.array([*az,q]); l/=np.linalg.norm(l); r=np.cross(l,[0,0,1]); r/=np.linalg.norm(r)
    early.append((t,A[0][1]+v*(t-16)*np.array([1,1,0]),np.stack([r,-np.cross(r,l),l]),51.6))
C['lakeA']=dense(early+A,9.9,29.8,.5)
C['lakeT']=dense(RR['lakeT'],0,5.2)
B=[r for r in RR['end'] if r[0]<=9.6]; B+=[(t,*B[-1][1:]) for t in (10.6,20,30,40,52)]
C['end']=dense(B,0,49.6,.5)
M=json.load(open('marks.json')); fv=39.0
S.P["c"]=(0,0,71.4,7.18)
pr=S.solve('pair',{'5.4':{n:v for n,v in M['pair']['5.4'].items() if n!='pole'}},0,fov=fv,fov_free=False); C['pair']=[key(t,pr['eye'][0],pr['R'][0],fv) for t in (4.5,8)]
S.P['b']=(7.4,40.1,74,0)
import up
UF=68.0; _,(_,_,UE,UR,_),_=up.fit(UF); UR=np.stack([UR,UR,UR])[0]; tl=up.T
ab=S.solve('above',{k:v for k,v in M['above'].items() if k!='_'},5,deg_rot=2,fov=UF,fov_free=False,free={"b":(7.9,40.4,79)})
im=json.load(open('tmp/x/inv_marks.json'))
for k in im:
    if 'be' in im[k]: im[k]['be']=im[k]['be'][:2]
S.WEIGHT.update(b=.5,be=.3,h=.3)
look=np.array([-.7,.31,-.64]); up=np.array([.6,-.22,-.77]); look/=np.linalg.norm(look); r=np.cross(look,up); r/=np.linalg.norm(r); up=np.cross(r,look)
iv=S.solve('inverted',im,3,deg_rot=2,fov=fv,fov_free=False,init=([60,-20,120],np.stack([r,-up,look])),free={"b":(7.9,40.4,79),"be":(7.9,40.4,48.5),"h":(-13.7,-19.8,87)})
# the second castle stands in the world of the first: at 16.25 s both paths meet
# the second castle stands in the world of the first. It is drawn smaller (SC), so that the speed of the rise stays the same through the cut of the marks at 16-17 s
ta=[float(k) for k in M['above'] if k!='_']; R2=ab['R'][0]; e2=ab['eye'][0]; pass
Q=UR.T@R2; v1=np.array([0,0,(UE[-1]-UE[-3])[2]/1.0]); v2=(ab['eye'][1]-ab['eye'][0])/(ta[1]-ta[0]); SC=.35
off=UE[-1]+(v1+SC*Q@v2)/2*(ta[0]-tl[-1])-SC*Q@e2
print('speed before',v1.round(1),'after',(SC*Q@v2).round(1),'axis',(Q@np.array([0,0,1])).round(2),'tip',(SC*Q@np.array([0,0,100])+off).round(0),'foot',off.round(0),'eye17',(SC*Q@e2+off).round(0))
rows=[(t,e,UR,UF) for t,e in zip(tl,UE)]+[(t,SC*Q@e+off,R@Q.T,UF) for t,e,R in zip(ta,ab['eye'],ab['R'])]
C['vortex']=dense(rows,7,26,.45)
F=np.diag([1.,-1,-1])
C['inverted']=dense([(t,F@e,R@F,fv) for t,e,R in zip(sorted(map(float,im)),iv['eye'],iv['R'])],24.3,36.5,.5)
import os
for s in ('orbit','towers'):
    if os.path.exists('cams.json'): os.remove('cams.json')
    t,e,l,u,f=shots.keys(s); C[s]=[dict(t=float(a),eye=b.tolist(),look_at=(b+50*c).tolist(),up=d.tolist(),fov_deg=float(q)) for a,b,c,d,q in zip(t,e,l,u,f)]
C['castle2']={'vortex':np.vstack([np.column_stack([SC*Q,off]),[0,0,0,1]]).round(6).tolist(),'inverted':[[1,0,0,0],[0,-1,0,0],[0,0,-1,0],[0,0,0,1]]}
C['places']={k:v.round(1).tolist() for k,v in g['pts'](p).items()}
json.dump(C,open('cams.json','w'),indent=1)
import subprocess,sys
subprocess.run([sys.executable,'tmp/x/lift.py'],check=True)
