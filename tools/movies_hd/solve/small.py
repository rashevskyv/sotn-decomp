import sys; sys.path.insert(0,'.')
import numpy as np, shots
from scipy.optimize import least_squares
def cam(s,t):
    e,l,u,f=shots.camera(s)(t); return e,np.stack([np.cross(l,u),-u,l]),160/np.tan(np.radians(f/2))
def pr(v,X): e,R,f=v; q=(np.atleast_2d(np.array(X,float))-e)@R.T; return np.stack([160+f*q[:,0]/q[:,2],120+f*q[:,1]/q[:,2]],1)
th=np.linspace(0,2*np.pi,48); ring=lambda x,y,z,r:np.column_stack([x+r*np.cos(th),y+r*np.sin(th),0*th+z])
a,b=cam('towers',41.6),cam('towers',43)
def limb(v,x,y,z,r,l): p=pr(v,ring(x,y,z,r)); return p[p[:,0].argmin() if l else p[:,0].argmax()]
def res(q):
    an,r,zt,ze,zb,zf=q; x=7.92+(7.0+.5*r)*np.cos(an); y=39.18+(7.0+.5*r)*np.sin(an); o=[]
    for v,T,E,B,F in ((a,(203,108),((189,156),(219,157)),((190,200),(219,200)),(203,212)),(b,(208,176),((192,236),(225,236)),None,None)):
        o+=list(pr(v,(x,y,zt))[0]-T)
        for l,m in zip((1,0),E): o+=list(limb(v,x,y,ze,r*1.08,l)-m)
        if B:
            for l,m in zip((1,0),B): o+=list(limb(v,x,y,zb,r,l)-m)
            o+=list(pr(v,(x,y,zf))[0]-F)
    return o
best=min((least_squares(res,(an,2,45,38,32,30),loss='soft_l1',f_scale=2) for an in np.radians(range(0,360,30))),key=lambda s:s.cost); q=best.x
print('bartizan cost',round(best.cost,1),'angle',round(np.degrees(q[0])%360),'xy',(7.92+(7+.5*q[1])*np.cos(q[0])).round(2),(39.18+(7+.5*q[1])*np.sin(q[0])).round(2),'r,tip,eave,base,foot',q[1:].round(2),np.round(res(q),1))
u=np.array([.4556,.8902]); st=np.array([-9.13,-17.84])+2.4*u; en=-7.3*u
for t,(s0,s1,e0,e1) in {57:(88,103,132,150),58.5:(90,107,132,152),55.5:(88,101,128,149),60:(103,120,151,170)}.items():
    v=cam('towers',t); z=lambda p,y:np.interp(-y,-pr(v,[(*p,h) for h in np.linspace(60,80,81)])[:,1],np.linspace(60,80,81))
    print(t,'walk start top/bottom',z(st,s0).round(1),z(st,s1).round(1),'end',z(en,e0).round(1),z(en,e1).round(1))
A=np.array([-.22,37.57]); uA=A/np.linalg.norm(A)
for t,m in {54:((176,212),(176,239)),55.5:((249,212),(249,239)),52.5:((100,221),(100,239))}.items():
    v=cam('towers',t); P=pr(v,[(*(uA*5.2),h) for h in np.linspace(40,65,101)]); print(t,'twin walk at keep',[float(np.interp(-y,-P[:,1],np.linspace(40,65,101)).round(1)) for _,y in m],'x',P[60,0].round(0))
v=cam('inverted',32); z=np.linspace(40,65,101)
for p,ys in ((uA*5.2,(25,37)),(A-uA*4.4,(52,67))): P=pr(v,[(*p,h) for h in z]); print('inverted 32',[float(np.interp(y,P[:,1],z).round(1)) for y in ys],P[60].round(0))
