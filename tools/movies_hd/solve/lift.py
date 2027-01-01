# lakeA after 25 s: the solved height goes under the water (weak in the marks). Keep it 8 m over it; the castle stays on its place in the picture.
import json,numpy as np
C=json.load(open('cams.json')); P=np.array([0,0,30.])
for c in C['lakeA']:
    e=np.array(c['eye']); z=e[2]; n=-158+4*np.log1p(np.exp((z+158)/4))
    if abs(n-z)<1e-4: continue
    l=np.array(c['look_at'])-e; el=lambda v:np.arctan2(v[2],np.hypot(v[0],v[1])); f=e.copy(); f[2]=n; a=el(P-f)-el(P-e)
    h=l[:2]/np.hypot(*l[:2]); q=el(l)+a; c['eye'][2]=float(n); c['look_at']=(f+50*np.array([*h*np.cos(q),np.sin(q)])).tolist(); u=np.array([*-h*np.sin(q),np.cos(q)]); c['up']=u.tolist()
json.dump(C,open('cams.json','w'),indent=1); print('lakeA height',[round(c['eye'][2]) for c in C['lakeA'][::20]])
