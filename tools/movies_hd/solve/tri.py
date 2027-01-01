import os, sys; sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import shots, numpy as np
C={s:shots.camera(s) for s in('lakeA','lakeT','end')}
S=dict(OPN='lakeA',TYK='lakeT',END='end')
def ray(m,t,x,y):
    e,l,u,f=C[S[m]](t); r=np.cross(l,u); k=160/np.tan(np.radians(f)/2)
    d=l*k+r*(x-160)-u*(y-120); return np.array(e,float),d/np.linalg.norm(d)
def tri(*P):
    A=np.zeros((3,3));b=np.zeros(3);R=[ray(*p) for p in P]
    for e,d in R:
        M=np.eye(3)-np.outer(d,d);A+=M;b+=M@e
    X=np.linalg.solve(A,b)
    err=[]
    for (e,d),p in zip(R,P):
        w=X-e; err.append(np.degrees(np.arccos(w@d/np.linalg.norm(w)))*6.0)
    return X,err
def atz(p,z):
    e,d=ray(*p); return e+d*(z-e[2])/d[2]
def aty(p,y):
    e,d=ray(*p); return e+d*(y-e[1])/d[1]
if __name__=='__main__':
    for n,P in dict(
      tier=[('END',2,300,151),('TYK',.5,253,150),('TYK',1.5,263,150)],
      notch=[('END',2,277,199),('TYK',.5,233,194),('TYK',1.5,244,196),('TYK',3.5,263,196)],
      belly=[('END',2,225,175),('TYK',.5,187,172),('TYK',1.5,195,172)],
      headL=[('END',2,203,205),('TYK',.5,142,207),('TYK',1.5,152,207)],
      headR=[('END',2,248,180),('TYK',1.5,205,178)],
      wallend=[('END',2,296,113),('TYK',1.5,260,115),('END',7,211,197)],
      stone2=[('END',2,288,112),('TYK',1.5,248,114),('TYK',.5,244,114)],
      bluff_left=[('END',2,197,145),('TYK',1.5,162,145)],
    ).items():
        X,e=tri(*P); print(n,np.round(X,1),np.round(e,1))
    print('water edges'); 
    for p in [('END',2,203,206),('END',2,245,212),('END',2,300,232),('TYK',.5,142,208),('TYK',.5,200,210),('TYK',.5,215,219),('TYK',.5,300,232),('OPN',24,235,213),('OPN',24,300,222),('OPN',20,230,186),('OPN',20,290,196)]:
        print(p,np.round(atz(p,-166),0))
    print('top edge at y=-50 / -100')
    for p in [('END',7,215,205),('END',7,250,214),('END',7,280,223),('END',7,300,228),('TYK',.5,250,120),('TYK',.5,280,127),('TYK',.5,318,137),('OPN',24,280,145),('OPN',24,318,155),('OPN',20,318,153)]:
        print(p,*(np.round(aty(p,y),0) for y in(-50,-100,50)))
def proj(m,t,X):
    e,l,u,f=C[S[m]](t); r=np.cross(l,u); k=160/np.tan(np.radians(f)/2)
    d=np.atleast_2d(X)-e; z=d@l; return np.stack([160+k*(d@r)/z,120-k*(d@u)/z],1)
