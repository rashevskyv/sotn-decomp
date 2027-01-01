"""take the corrections of ba.npy into cams.json (shots towers, inverted, pair); starts from cams_before_ba.json so it can run again"""
import sys,json; sys.path.insert(0,'.'); sys.path.insert(0,'tmp/x')
import numpy as np
from scipy.interpolate import PchipInterpolator, CubicSpline
from scipy.spatial.transform import Rotation as Rot, Slerp
import shutil; shutil.copy('tmp/x/cams_before_ba.json','cams.json')
import shots, ba
p=np.load('tmp/x/ba.npy'); ng,nf=ba.ng,ba.nf; O=p[ng+nf:].reshape(-1,6); FV=dict(zip(ba.FS,p[ng:ng+nf])); C=json.load(open('cams.json'))
key=lambda t,e,R,f:dict(t=round(float(t),3),eye=np.round(e,4).tolist(),look_at=np.round(e+50*R[2],4).tolist(),up=np.round(-R[1],5).tolist(),fov_deg=round(float(f),4))
def smooth(E,V,sig,dt=.1):
    n=int(4*sig/dt); w=np.exp(-.5*(np.arange(-n,n+1)*dt/sig)**2); w/=w.sum(); sm=lambda A:np.apply_along_axis(lambda q:np.convolve(np.pad(q,n,mode='reflect',reflect_type='odd'),w,'valid'),0,A)
    E=sm(E); V=sm(V.reshape(-1,9)).reshape(-1,3,3); u,_,vt=np.linalg.svd(V); return E,u@vt
def ease(g,lo,hi): return np.where(g>hi,hi+2*np.tanh((g-hi)/2),np.where(g<lo,lo-2*np.tanh((lo-g)/2),g))
for s,(a,b) in dict(towers=(40.2,61.47),inverted=(24.3,36.5)).items():
    I=[i for i,v in enumerate(ba.VIEWS) if v[0]==s]; T=np.array([ba.VIEWS[i][1] for i in I]); g=np.arange(a-2,b+2.001,.1); q=O[I]
    if s=='towers':                      # old path + smooth correction
        at=shots.camera(s); c=np.clip(g,T[0],T[-1]); o=PchipInterpolator(T,q)(c); E=[];V=[]
        for t,x in zip(ease(g,40.6,61.2),o): e,l,u,f=at(t); E.append(e+x[:3]); V.append(Rot.from_rotvec(x[3:]/20).as_matrix()@np.stack([np.cross(l,u),-u,l]))
        E=np.array(E);V=np.array(V)
    else:
        e=np.array([ba.VIEWS[i][2] for i in I])+q[:,:3]; R=[Rot.from_rotvec(x[3:]/20).as_matrix()@ba.VIEWS[i][3] for i,x in zip(I,q)]
        r=Rot.from_matrix(np.array(R)); base=r[3]; w=(base.inv()*r).as_rotvec(); h=np.hstack([e,w]); pc=np.polynomial.chebyshev; m,k=(T[0]+T[-1])/2,(T[-1]-T[0])/2
        cf=pc.chebfit((T-m)/k,h,4); y=pc.chebval((np.clip(g,T[0],T[-1])-m)/k,cf).T; d=(pc.chebval(np.array([-1,-.98,.98,1]),cf).T); v0,v1=(d[1]-d[0])/(.02*k),(d[3]-d[2])/(.02*k)
        y+=np.outer(np.minimum(ease(g,T[0],T[-1])-T[0],0),v0)+np.outer(np.maximum(ease(g,T[0],T[-1])-T[-1],0),v1); E=y[:,:3]; V=(base*Rot.from_rotvec(y[:,3:])).as_matrix()
        print('off the keys',np.abs(pc.chebval((T-m)/k,cf).T-h)[:,:3].max(0).round(2))
    if s=='inverted': F=np.diag([1.,-1,-1]); E=E@F; V=V@F      # solved in the frame of the castle, the castle stands on its head in the world
    E,V=smooth(E,V,.4); ok=(g>=a-.31)&(g<=b+.31); C[s]=[key(t,e,v,FV[s]) for t,e,v in zip(g[ok],E[ok],V[ok])]
i=[i for i,v in enumerate(ba.VIEWS) if v[0]=='pair'][0]; v=ba.VIEWS[i]; R=Rot.from_rotvec(O[i,3:]/20).as_matrix()@v[3]
C['pair']=[key(t,v[2]+O[i,:3],R,FV['pair']) for t in (4.5,8)]
json.dump(C,open('cams.json','w'),indent=1)
