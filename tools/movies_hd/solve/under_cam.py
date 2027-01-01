"""END, the look straight down into the crumbling castle: the camera stands still. python solve/under_cam.py [--write]"""
import json, sys, numpy as np
from scipy.optimize import least_squares
def cam(p):
    e=np.array(p[:3]); a,b,r=p[3:6]; l=np.array([np.cos(a)*np.cos(b),np.sin(a)*np.cos(b),np.sin(b)]); R=np.cross(l,(0,0,1.)); R/=np.linalg.norm(R); U=np.cross(R,l); return e,l,R*np.cos(r)+U*np.sin(r),U*np.cos(r)-R*np.sin(r),p[6]
def way(v,c): z=v@c[1]; return np.array([400+v@c[2]/z*c[4],300-v@c[3]/z*c[4]])
proj=lambda x,c: way(np.array(x,float)-c[0],c)
# pixels of the 800 x 600 picture: right edge, right lower edge, upper right edge, tower A, cage at 20.9 s, foot of the twin
P=[((75,22,-2),(800,275),1),((70,-5,-2),(735,430),1),((45,59,-2),(640,35),.6),((-34.7,-7.5,0),(180,470),.6),((-13.7,-19.8,77),(80,460),.6),((-15.7,-34.1,0),(250,570),.4)]
ring=[(8.6*np.cos(a),8.6*np.sin(a),73.) for a in np.linspace(0,6.283,41)]
def res(p):
    c=cam(p); r=[w*(proj(x,c)-q) for x,q,w in P]; r.append(.5*(way(np.array([0,0,-1.]),c)-(375,565))); q=np.array([proj(x,c) for x in ring])
    r.append(np.array([q[:,0].min()-212,q[:,0].max()-398,q[:,1].min()-85,q[:,1].max()-195])*.7); return np.concatenate(r)
s=least_squares(res,[4.6,-26.5,119,np.pi/2,-1.22,0,721],x_scale=[10,10,10,.2,.2,.2,70]); p=s.x; c=cam(p); fov=2*np.degrees(np.arctan(400/p[6]))
print('eye',p[:3].round(1),'fov %.1f'%fov,'el %.1f roll %.1f'%tuple(np.degrees(p[4:6])),'nadir',way(np.array([0,0,-1.]),c).round())
for x,q,w in P: print(x,q,proj(x,c).round())
q=np.array([proj(x,c) for x in ring]); print('crown',q.min(0).round(),q.max(0).round())
d=json.load(open('cams.json',encoding='utf-8')); d['under']=[{'t':t,'eye':p[:3].round(4).tolist(),'look_at':(p[:3]+50*c[1]).round(4).tolist(),'up':c[3].round(5).tolist(),'fov_deg':round(fov,3)} for t in (20.0,33.0)]      # then it goes down 12.5 m: 24.6 s -3.5, 28.6 s -8.5, 33 s -12.5 (put in cams.json by hand)
if '--write' in sys.argv: json.dump(d,open('cams.json','w',encoding='utf-8'),indent=1)
