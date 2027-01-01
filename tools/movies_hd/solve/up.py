import json,numpy as np
from scipy.optimize import least_squares
M=json.load(open('marks.json'))['lookup']; T=[8.4,9,10,11,12,12.5,13,13.5,14,14.5,15,15.5,16]
k={12.5:(195,124),13:(196,127),13.5:(196,130),14:(198,136),14.5:(200.7,143),15:(206,154),15.5:(215,172.5),16:(243,232)}
pole={float(t):v['pole'] for t,v in M.items() if t!='_' and 'pole' in v}
top={10:(187,109),12.5:(181,121),13.5:(None,133),14:(None,146),14.5:(None,169),15:(None,204)}   # xmin, ymin of the crown ring
lip={10:(179.5,None),12.5:(176,None),13.5:(177,None),14:(178,None)}
A=np.array([0,0]); P0=np.array([-10.0,-17.6]); VP=(161,74)
def fit(fov):
    f=160/np.tan(np.radians(fov/2)); u=np.array([(VP[0]-160)/f,(VP[1]-120)/f,1]); u/=np.linalg.norm(u)      # world up in the camera
    def rot(a):
        x=np.array([np.cos(a),np.sin(a),0.]); x-=u*(x@u); x/=np.linalg.norm(x); y=np.cross(u,x); return np.stack([x,y,u],1)      # columns = world x,y,z in the camera
    def proj(p,e,R): q=R@(np.asarray(p,float)-e); return 160+f*q[0]/max(q[2],.5),120+f*q[1]/max(q[2],.5),q[2]
    th=np.linspace(0,2*np.pi,90); 
    def ring(z,r,e,R): q=(np.stack([r*np.cos(th),r*np.sin(th),0*th+z],1)-e)@R.T; Z=np.maximum(q[:,2],1); return 160+f*q[:,0]/Z,120+f*q[:,1]/Z
    def res(p,full=0):
        R=rot(p[0]); pz=p[1]; E=p[2:].reshape(-1,3); o=[]; lab=[]
        for t,e in zip(T,E):
            if t in k: a=proj((0,0,100),e,R); o+=[a[0]-k[t][0],a[1]-k[t][1]]; lab+=['k']*2
            if t in pole and t<15.2: a=proj((*P0,pz),e,R); o+=[.7*(a[0]-pole[t][0]),.7*(a[1]-pole[t][1])]; lab+=['pole']*2
            for D,z,r in ((top,70.5,7.18),(lip,60.4,7.04)):
                if t in D:
                    x,y=ring(z,r,e,R)
                    if D[t][0]: o.append(x.min()-D[t][0]); lab.append('ring')
                    if D[t][1]: o.append(y.min()-D[t][1]); lab.append('ring')
        h=np.diff(np.array(T)); v=np.diff(E,axis=0)/h[:,None]; ac=np.diff(v,axis=0)
        o+=list((ac*np.array([.6,.6,.08])).ravel())
        return (np.array(o),lab,E,R,pz) if full else np.array(o)
    best=None
    for a in np.radians(np.arange(0,360,45)):
        E0=np.array([[5,-20,-10+ (0 if t<12 else (t-12)*18)] for t in T],float); s=least_squares(res,np.r_[a,66,E0.ravel()],loss='soft_l1',f_scale=2,max_nfev=80)
        if best is None or s.cost<best.cost: best=s
    s=least_squares(res,best.x,loss='soft_l1',f_scale=2,max_nfev=400); return s,res(s.x,1),f
if __name__=='__main__':
    import sys
    for fov in map(float,sys.argv[1:]):
        s,(o,lab,E,R,pz),f=fit(fov); er={n:round(float(np.mean([abs(x) for x,l in zip(o,lab) if l==n])),2) for n in('k','pole','ring')}
        print(fov,'cost',round(s.cost,1),er,'pole top',round(pz,1),'z',E[:,2].round(0).tolist(),'xy',E[0,:2].round(1),E[-1,:2].round(1),'up',(-R.T[:,1]*0+R.T@np.array([0,-1,0])).round(2))
