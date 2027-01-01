import json, numpy as np, sys
sys.path.insert(0,'.'); import shots
d=json.load(open('castle.json',encoding='utf-8')); S=d['survey']['controls']
P={p['id']:p for p in d['parts']}
def top(i):
    p=P[i]; r=p.get('rings'); z=r[-1][0] if r else p.get('top_z',0); return np.array([p['x'],p['y'],z+p.get('roof_h',0)],float)
pts={'tip':np.array([0,0,100.]),'crown':np.array([0,0,73.4]),'chamber':np.array(S['chamber'],float),'pend':np.array(S['pendant'],float)}
for i in ('twinA','twinB','turret','east','wall_A','wall_B','wall_C','wall_D','square','front_drum','court_turret'): pts[i]=top(i)
for i in ('wall_A','wall_B','wall_C','wall_D'): pts[i+'0']=np.array([P[i]['x'],P[i]['y'],-17.])
def proj(X,eye,look,up,fov):
    look=np.array(look,float); look/=np.linalg.norm(look); R=np.cross(look,up); R/=np.linalg.norm(R); U=np.cross(R,look); k=np.tan(np.radians(fov)/2)/160; v=np.array(X)-eye; z=v@look; return np.array([160+v@R/z/k,120-v@U/z/k])
if __name__=='__main__':
    print(json.load(open('cams.json'))['end'][-3:])
    e,l,u,f=[np.array(x,float) if i<3 else x for i,x in enumerate(shots.camera('end')(12.0))]; print(e,l,u,f)
    for k,x in pts.items(): print(k,np.round(x,1),np.round(proj(x,e,l,u,f),1))
