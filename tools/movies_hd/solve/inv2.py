import sys,json; sys.path.insert(0,'.')
import numpy as np, shots
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation as Rot
F=np.diag([1.,-1,-1])
M={26:dict(A=(17.5,220),Al=30,Ar=70.5,B=(2,175),Bl=24,Br=82,Cl=169,Cr=229,el=(182,142),er=(216,152),r=(299,229)),
 27.5:dict(A=(13,238),Al=25,Ar=67,B=(-1,183),Bl=13,Br=77,Cl=171,Cr=241,el=(188,147),er=(228,150)),
 29:dict(Al=20,Ar=66.5,Cl=177,Cr=259,el=(194,152),er=(243,150)),
 30.5:dict(Al=23,Ar=70,Cl=182,Cr=277,el=(203,149),er=(259,142)),
 32:dict(A=(47,235),Al=30,Ar=78,B=(5,211),Cl=187,Cr=294,el=(209,147),er=(271,143)),
 33.5:dict(A=(69,190),Al=40,Ar=89,B=(29,171),Cl=189,Cr=300,el=(212,145),er=(273,142)),
 34:dict(A=(77,172.5),B=(37,158),Cl=195,Cr=301)}
T=sorted(M); th=np.linspace(0,2*np.pi,72,endpoint=False)
ring=lambda x,y,z,r:np.stack([x+r*np.cos(th),y+r*np.sin(th),0*th+z],1)
at=shots.camera('inverted'); E0=[];R0=[]
for t in T: e,l,u,f0=at(t); E0.append(F@e); R0.append(np.stack([np.cross(l,u),-u,l])@F)
R0=np.array(R0); n=len(T)
NT=8 # Ax Ay Atip Aeave | Bx By Btip Beave
G0=np.array([1.63,40.08,85.5,64.12,7.93,40.37,79.45,48.54])
def res(p,full=0):
    g=p[1:1+NT]; f=160/np.tan(np.radians(p[0]/2)); E=p[1+NT:1+NT+3*n].reshape(-1,3); w=p[1+NT+3*n:].reshape(-1,3); o=[];lab=[]; Rs=Rot.from_rotvec(w).as_matrix()@R0
    for t,e,R in zip(T,E,Rs):
        pr=lambda P:(lambda q:(160+f*q[:,0]/np.maximum(q[:,2],1),120+f*q[:,1]/np.maximum(q[:,2],1)))((np.atleast_2d(P)-e)@R.T)
        a=pr(ring(g[0],g[1],g[3],4.48)); b=pr(ring(g[4],g[5],g[7],6.19)); c=pr(ring(0,0,71.2,7.5)); d=pr(ring(0,0,73.36,4.1))
        for k,q in M[t].items():
            if k=='A': x=pr((g[0],g[1],g[2])); v=[x[0][0]-q[0],x[1][0]-q[1]]
            elif k=='B': x=pr((g[4],g[5],g[6])); v=[x[0][0]-q[0],x[1][0]-q[1]]
            elif k=='r': x=pr((-13.9,-19.7,85.4)); v=[.4*(x[0][0]-q[0]),.4*(x[1][0]-q[1])]
            elif k=='el': i=d[0].argmin(); v=[d[0][i]-q[0],d[1][i]-q[1]]
            elif k=='er': i=d[0].argmax(); v=[d[0][i]-q[0],d[1][i]-q[1]]
            else: s={'A':a,'B':b,'C':c}[k[0]][0]; v=[(s.min() if k[1]=='l' else s.max())-q]
            o+=v; lab+=[(t,k)]*len(v)
    h=np.diff(T)[:,None]; o+=list((np.diff(np.diff(E,axis=0)/h,axis=0)*.8).ravel())+list((np.diff(np.diff(w,axis=0)/h,axis=0)*40).ravel())+list((g-G0)*.5)+[(p[0]-39)*.1]
    return (np.array(o),lab,E,Rs) if full else np.array(o)
p0=np.r_[39,G0,np.array(E0).ravel(),np.zeros(3*n)]
s=least_squares(res,p0,loss='soft_l1',f_scale=3,x_scale=np.r_[3,np.ones(NT),3*np.ones(3*n),.1*np.ones(3*n)],max_nfev=400)
o,lab,E,Rs=res(s.x,1); print('cost',round(s.cost,1),'fov',round(s.x[0],1),'twins',s.x[1:1+NT].round(2).tolist()); print('eye',E.round(1).tolist())
D={}
for a,l in zip(o,lab): D.setdefault(l,[]).append(round(float(a),1))
for t in T: print(t,' '.join(f'{k}{D[t,k]}' for k in M[t]))
json.dump(dict(T=T,eye=E.tolist(),R=Rs.tolist(),fov=float(s.x[0])),open('tmp/x/inv2.json','w'))
