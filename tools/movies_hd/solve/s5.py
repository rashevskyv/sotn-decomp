import json,sys,numpy as np
sys.path.insert(0,'.'); sys.path.insert(0,'tmp/x'); import solve_cams as S
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation as Rot
src=open('tmp/x/s4.py').read(); g={}; exec(src[:src.index("w=sys.argv[1]")],g); E,T,O=g['E'],g['T'],g['O']; P=S.P; W=S.WEIGHT
W.update(A=.5,D=.5,b=.6,n2=.5,N=.7,t1=1,t2=1,a=.7)
O.update({'16':{},'17':dict(h=[231,16],k=[235,12],A=[227,40],e=[251,34],N=[255,30],s=[272,41],t1=[109,70],t2=[205,67]),'18':{},
'22':dict(h=[229,126],k=[236,125],s=[281,155],t1=[85,185],t2=[203,183]),'26':dict(h=[224,101],k=[230,99],A=[218,131],e=[253,121],D=[260,127],s=[283,133],t1=[49,176],t2=[186,177])})
O['20'].update(t1=[101,165],t2=[204,165]); O['24'].update(t1=[69,185],t2=[196,187]); O['28'].update(h=[222,81],k=[229,79],t1=[20,162],t2=[175,163])
SH={'lakeT':(T,1,1,{'0.4':191,'4':192},(9,650,-110)),'end':(E,1,3,{'2':189,'5':231},(25,700,-120)),'lakeA':(O,2,4,{'16':24,'17':78,'18':126,'18.5':146,'20':181,'22':203,'24':205,'26':200,'28':191},(9,1300,-90))}
FR=['N','s','t1','t2','n2']; X0=dict(N=(60,40,42),s=(118,65,8),t1=(-300,200,-100),t2=(-60,200,-100),n2=(250,120,0))
def start(az,d,z):
    a=np.radians(az); e=np.array([d*np.sin(a),-d*np.cos(a),z]); l=np.array([0,0,30.])-e; l[2]=0; l/=np.linalg.norm(l); r=np.cross(l,[0,0,1]); return e,np.stack([r,-np.cross(r,l),l])
fv=float(sys.argv[1]); free=len(sys.argv)>2
C=[];p0=[]
cheb=np.polynomial.chebyshev.chebvander
for n,(m,d,dr,hz,st) in SH.items():
    K=sorted(m,key=float); t=np.array([float(k) for k in K]); mid=(t[0]+t[-1])/2; half=(t[-1]-t[0])/2; e,R0=start(*st); x=(t-mid)/half
    C.append((n,m,K,cheb(x,d),cheb(x,dr),R0,hz,len(p0),d,dr,mid,half)); q=np.zeros((d+dr+2)*3); q[:3]=e; p0+=list(q)
nf=len(p0); p0=np.array(p0+[np.log(160/np.tan(np.radians(fv/2)))]+[c for n in FR for c in X0[n]])
def cams(p):
    f=np.exp(p[nf]); o=[]
    for n,m,K,V,Vr,R0,hz,i,d,dr,_,_ in C:
        a=p[i:i+(d+1)*3].reshape(-1,3); b=p[i+(d+1)*3:i+(d+dr+2)*3].reshape(-1,3); o.append((V@a,Rot.from_rotvec(Vr@b).as_matrix()@R0,f))
    return o
def pts(p): return {n:p[nf+1+3*j:nf+4+3*j] for j,n in enumerate(FR)}
def res(p,full=False):
    X=pts(p); out=[]; er={}
    for (n,m,K,V,Vr,R0,hz,i,d,dr,_,_),(e,R,f) in zip(C,cams(p)):
        for j,k in enumerate(K):
            out.append(R[j][0][2]*300)
            if k in hz: out.append((120+f*R[j][2][2]/np.hypot(*R[j][2][:2])-hz[k])*.4)
            for nm,v in m[k].items():
                pt=X[nm] if nm in X else np.array(P[nm][:3]); uv,z=S.project(pt,e[j],R[j],f); dd=uv-v[:2] if z>.5 else np.array([300,300.]); out+=list(dd*W.get(nm,1)); er.setdefault((n,nm),[]).append(np.hypot(*dd))
        out+=list(p[i+3:i+(d+1)*3]*.002)
    for n in FR: out+=list((X[n]-X0[n])*.002)
    out+=[(p[nf]-p0[nf])*(3 if free else 1e4)]
    return er if full else np.array(out)
r=least_squares(res,p0,loss='soft_l1',f_scale=2,x_scale='jac',max_nfev=400); p=r.x; er=res(p,True)
print('fov',round(2*np.degrees(np.arctan(160/np.exp(p[nf]))),1),'mean',round(np.mean(np.concatenate(list(er.values()))),2),{'%s.%s'%k:round(float(np.mean(v)),1) for k,v in er.items() if np.mean(v)>1.8})
for c,(e,R,f) in zip(C,cams(p)):
    for j in (0,len(c[2])//2,len(c[2])-1): print('  ',c[0],c[2][j],'eye',e[j].round(0),'look',R[j][2].round(2),'horizon',round(120+f*R[j][2][2]/np.hypot(*R[j][2][:2])))
print({k:v.round(0).tolist() for k,v in pts(p).items()})
np.save(f'tmp/x/lake_{fv:.0f}.npy',p)
