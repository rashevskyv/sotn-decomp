import sys,numpy as np
sys.path.insert(0,'.'); import solve_cams as S
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation as Rot
S.P["c"]=(0,0,71.4,7.18)
F={'26':dict(c=[195,126,29],roof=[199,140,18],ae=[52,137,17],a=[18,220],b=[2,175],be=[51,70,28],h=[298,228]),
 '29':dict(c=[214,126,35],roof=[218,145,24],ae=[45,150,22],be=[33,50,38],b=[-3,185],h=[355,228],a=[7,236]),
 '32':dict(c=[240,119,52],roof=[237,138,31],l=[236,48,47],ae=[54,112,24],a=[46,233],b=[5,212]),
 '34':dict(c=[245,119,57],l=[245,38,52],ae=[69,67,24],a=[78,172],b=[38,157])}
rng=np.random.default_rng(1)
def fit(m,f,mirror):
    N=list(m); X=np.array([S.P[n][:3] for n in N],float); X[:,0]*=mirror; r=np.array([S.P[n][3] for n in N]); uv=np.array([m[n][:2] for n in N],float); w=np.array([m[n][2] if len(m[n])>2 else np.nan for n in N])
    def res(p):
        R=Rot.from_rotvec(p[:3]).as_matrix(); q=X@R.T+p[3:]; z=np.maximum(q[:,2],1); d=np.stack([160+f*q[:,0]/z,120+f*q[:,1]/z],1)-uv; d[q[:,2]<1]=200
        return np.concatenate([d.ravel(),np.nan_to_num(f*r/z-w)])
    B=[]
    for _ in range(60):
        R=Rot.random(random_state=int(rng.integers(1e9))); p0=np.r_[R.as_rotvec(),rng.uniform(-10,10,2),rng.uniform(60,200)]-0; p0[3:]-=0
        c=R.as_matrix()@X.mean(0); p0[3:]=np.array([0,0,rng.uniform(50,150)])-c
        s=least_squares(res,p0,loss='soft_l1',f_scale=3,max_nfev=60); B.append((s.cost,s.x))
    B.sort(key=lambda a:a[0]); c,p=B[0]; R=Rot.from_rotvec(p[:3]).as_matrix(); d=res(p); return c,-R.T@p[3:],R,{n:round(float(np.hypot(*d[2*i:2*i+2])),1) for i,n in enumerate(N)}
for mir in (1,-1):
  for fv in (30,39,50):
    f=160/np.tan(np.radians(fv/2))
    for k in F:
        c,e,R,er=fit(F[k],f,mir); print(mir,fv,k,round(c,1),'eye',e.round(1),'look',R[2].round(2),'up',(-R[1]).round(2),er)
