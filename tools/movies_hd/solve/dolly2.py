import sys; sys.path[:0]=['.','tmp/x']
from dolly import *; from scipy.optimize import least_squares
pts['cham']=(pts['chamber']+pts['pend'])/2
M={12:dict(tip=(131.8,159),cham=(120,167.5),twinA=(141,173.5),twinB=(145.3,176.5),east=(156.5,198),wall_D=(164,208),spur_tower=(204.5,214)),
15:dict(tip=(131.7,150),cham=(121,160),twinA=(143.3,168),twinB=(148,169),east=(160,193.3),wall_D=(169,203.5)),
16:dict(tip=(131.3,145),cham=(117.3,156),twinA=(144,162.7),twinB=(148.7,165),east=(162,188.3),wall_D=(171.7,201)),
17:dict(tip=(130.3,138.3),cham=(115,149.3),twinA=(143.3,157.3),twinB=(149,159.3),east=(164,185),wall_D=(174,198.3)),
18:dict(tip=(129.3,131.7),cham=(113.3,143.3),twinA=(143.3,152.3),twinB=(149.3,154.7),east=(165.3,181.7),wall_D=(175.7,196)),
19:dict(tip=(128,124),cham=(110.7,139.3),twinB=(149,151.7),east=(167,180),wall_D=(178.7,194)),
20:dict(crown=(125.5,147),twinB=(149,150.7),east=(166.7,179.3),wall_D=(180,195.3),spur_tower=(229.5,211)),
24.6:dict(crown=(128,143),east=(168.3,195),wall_D=(183.3,213)),
26.2:dict(crown=(130,140),east=(167.7,200),wall_D=(182.3,218),spur_tower=(241,229))}
pts['spur_tower']=top('spur_tower')
e0,l0,u0,f0=[np.array(x,float) if i<3 else x for i,x in enumerate(shots.camera('end')(12.0))]; R0=np.cross(l0,u0)
def cam(p):
    e=e0+p[:3]*100; l=l0+R0*p[3]+u0*p[4]; l/=np.linalg.norm(l); R=np.cross(l,u0); R/=np.linalg.norm(R); U=np.cross(R,l); U=U*np.cos(p[5])+R*np.sin(p[5]); return e,l,U
if __name__=='__main__':
  p=np.zeros(6)
  for t,m in M.items():
    def res(p,full=False):
        e,l,U=cam(p); r=np.array([proj(pts[k],e,l,U,f0)-np.array(v) for k,v in m.items()]); return r if full else np.concatenate([r.ravel(), .25*(p-q)*np.array([1,1,1,10,10,30])])
    q=p.copy(); s=least_squares(res,p); p=s.x; r=res(p,True); e,l,U=cam(p)
    print(t,'eye',np.round(e,0),'move',np.round(p[:3]*100,0),'dist',round(float(np.hypot(e[0],e[1]))),'el',round(float(np.degrees(np.arcsin(l[2]))),1),'az',round(float(np.degrees(np.arctan2(l[1],l[0]))),1),'roll',round(float(np.degrees(p[5])),1),'err',np.round(np.linalg.norm(r,axis=1),1))
