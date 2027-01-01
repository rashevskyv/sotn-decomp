"""joint solve: tower outlines (keep crown, cone, twins A and B, chamber, pole turret) and the cameras of the near shots"""
import sys,json,time; sys.path.insert(0,'.')
import numpy as np, shots
from scipy.optimize import least_squares
from scipy.sparse import lil_matrix
from scipy.spatial.transform import Rotation as Rot
F=np.diag([1.,-1,-1])
# A,B tips; Al Ar Bl Br limbs of the eaves (x,y) ; C crown; e cone eave ; k keep tip ; chamber: r1 r2 tip en bn bl br, T, pl/pr turret base limbs, pole
TW={41.6:dict(Bl=(189,99),Br=(283,96),Ar=(300,14)),
 43:dict(Bl=(192,162),Br=(296,163),Al=(258,56),Ar=(312,58)),
 45:dict(B=(241.5,3),Bl=(194,219),Br=(306,220),Al=(264,98),k=(252,27)),
 47:dict(B=(236.5,-2),Bl=(181,230),Br=(307,231),Al=(261,98)),
 49:dict(k=(184.5,28),Cl=(149,157),el=(163,141),Al=(258,86),Ar=(322,85)),
 51:dict(k=(109,0),Cl=(45,142),Cr=(140,146),el=(71,127),er=(122,132)),
 52.5:dict(Cl=(17,107),Cr=(134,114),el=(52,92),er=(110,92)),
 54:dict(Cl=(78,96),Cr=(193,102),el=(107,76),er=(168,84),tip=(28,151),pole=(24,170)),
 55.5:dict(Cl=(151,99),Cr=(258,99),el=(174,84),er=(232,80),r1=(72,39),r2=(92,33),tip=(75,145),en=(43,79),pole=(81,160)),
 57:dict(Cl=(199,111),Cr=(297,107),el=(219,98),er=(273,92),r1=(107,41),r2=(129,38),tip=(116,145),en=(85,81),bn=(89,111),pole=(129,160),pr=(143,113)),
 58.5:dict(Cl=(213,116),Cr=(309,113),el=(232,102),er=(286,99),r1=(122,45),r2=(142,41),tip=(131,145.5),en=(101,83),bn=(105,113),pole=(143.5,160),pr=(158.5,115),pl=(131,115)),
 60:dict(Cl=(220,136),el=(240,114),er=(298,111),r1=(120,61),r2=(140,57),tip=(127,167),en=(96,99),bn=(99,131),pole=(141.5,170))}
IN={26:dict(A=(17.5,220),Al=(30,138),Ar=(70.5,146),B=(2,175),Bl=(24,78),Br=(82,84),Cl=(169,0),Cr=(229,0),el=(182,142),er=(216,152),r2=(299,229)),
 27.5:dict(A=(13,238),Al=(25,0),Ar=(67,0),B=(-1,183),Bl=(13,0),Br=(77,0),Cl=(171,0),Cr=(241,0),el=(188,147),er=(228,150)),
 29:dict(Al=(20,140),Ar=(66.5,142),Cl=(177,0),Cr=(259,0),el=(194,152),er=(243,150)),
 30.5:dict(Al=(23,136),Ar=(70,138),Cl=(182,0),Cr=(277,0),el=(203,149),er=(259,142)),
 32:dict(A=(47,235),Al=(30,111),Ar=(78,112),B=(5,211),Cl=(187,0),Cr=(294,0),el=(209,147),er=(271,143)),
 33.5:dict(A=(69,190),Al=(40,82),Ar=(89,77),B=(29,171),Cl=(189,0),Cr=(300,0),el=(212,145),er=(273,142)),
 34:dict(A=(77,172.5),B=(37,158),Cl=(195,0),Cr=(301,0))}
OR={36:dict(A=(116,81),B=(124,92),Cl=(140,77),Cr=(165.5,77)),39:dict(k=(164.5,36),Cl=(152.5,77),Cr=(178,77),A=(119,78),B=(125,87),pole=(181,130))}
PA={5.4:dict(r1=(101.5,7),r2=(123.3,11),el2=(82.5,58),en=(88,35),bl=(84.8,83),bn=(91,70),tip=(107,109),T=(136.5,19),pl=(120.5,78),pr=(149.5,80),pole=(133.8,100),Cl=(193.5,101),Cr=(270,103),A=(291.5,88),el=(207,96),er=(250.5,96))}
VX={14.5:dict(tip=(10,229),bn=(9,168),br=(71,222),pl=(55,182),pr=(99,182),k=(200.7,143)),13.5:dict(tip=(62,178),bn=(56,141),bl=(54,176),br=(99,181),pl=(85.5,150),pr=(119,150),k=(196,130))}
# in towers 'n' is the left visible corner, the same physical corner as the near-left one in pair
G=dict(Ax=1.63,Ay=40.08,At=85.5,Ae=64.12,Ar=4.48,Bx=7.93,By=40.37,Bt=79.45,Be=48.54,Br=6.6,ce=73.36,cr=4.1,Cz=70.6,cx=-13.9,cy=-19.67,ang=np.radians(53.3),L=7.1,W=6.45,zt=65.9,zb=71.6,ze=77.3,zr=85.4,h=2.26,ov=.73,px=-9.43,py=-17.58,pr=2.39,pz=70.6,pt=82.9)
SG=dict(Ax=2,Ay=3,At=2,Ae=2,Ar=1,Bx=2,By=3,Bt=2,Be=2,Br=1.5,ce=1,cr=.6,Cz=.4,cx=2,cy=2,ang=.3,L=1,W=1,zt=2,zb=2,ze=2,zr=2,h=1,ov=.4,px=2,py=2,pr=.5,pz=2,pt=2)
KEYS=list(G); g0=np.array([G[k] for k in KEYS]); sg=np.array([SG[k] for k in KEYS]); ng=len(KEYS)
VIEWS=[]
for s,D,fv in (('towers',TW,43.),('inverted',IN,40.2),('orbit',OR,51.6),('pair',PA,39.),('vortex',VX,68.)):
    at=shots.camera(s); iv=json.load(open('tmp/x/inv2.json')) if s=='inverted' else None
    for t in sorted(D):
        e,l,u,f=at(t); R=np.stack([np.cross(l,u),-np.array(u),l])
        if iv: i=iv['T'].index(t); e,R=np.array(iv['eye'][i]),np.array(iv['R'][i])
        VIEWS.append((s,t,np.array(e),R,fv,D[t]))
th=np.linspace(0,2*np.pi,48,endpoint=False); cs=np.stack([np.cos(th),np.sin(th)],1)
FS=['towers','inverted','pair']; nf=len(FS)
def geo(g):
    v=dict(zip(KEYS,g)); ring=lambda x,y,z,r:np.column_stack([cs*r+(x,y),0*th+z]); c,s=np.cos(v['ang']),np.sin(v['ang']); P={}
    q=lambda x,y,z:np.array([v['cx']+x*c-y*s,v['cy']+x*s+y*c,z])
    for n,(i,j) in dict(l=(-1,1),n=(-1,-1),m=(1,-1),r=(1,1)).items(): P['b'+n]=q(i*v['L']/2,j*v['W']/2,v['zb']); P['E'+n]=q(i*(v['L']/2+v['ov']),j*(v['W']/2+v['ov']),v['ze'])
    P.update(r1=q(-v['h'],0,v['zr']),r2=q(v['h'],0,v['zr']),tip=q(0,0,v['zt']),T=np.array([v['px'],v['py'],v['pt']]),A=np.array([v['Ax'],v['Ay'],v['At']]),B=np.array([v['Bx'],v['By'],v['Bt']]),k=np.array([0,0,100.]))
    return P,dict(A=ring(v['Ax'],v['Ay'],v['Ae'],v['Ar']),B=ring(v['Bx'],v['By'],v['Be'],v['Br']),C=ring(0,0,v['Cz'],7.45),e=ring(0,0,v['ce'],v['cr']),p=ring(v['px'],v['py'],v['pz'],v['pr'])),np.column_stack([0*th+v['px'],0*th+v['py'],np.linspace(15,70,48)])
def one(i,p,geom):
    s,t,e0,R0,f0,m=VIEWS[i]; o=p[ng+nf+6*i:][:6]; e=e0+o[:3]; R=Rot.from_rotvec(o[3:]/20).as_matrix()@R0; fv=p[ng+FS.index(s)] if s in FS else f0; f=160/np.tan(np.radians(fv/2)); P,Q,pole=geom
    pr=lambda X:(lambda q:np.stack([160+f*q[:,0]/np.maximum(q[:,2],1),120+f*q[:,1]/np.maximum(q[:,2],1)],1))((np.atleast_2d(X)-e)@R.T); r=[]
    for k,q in m.items():
        w=.5 if s=='vortex' else 1
        if k=='pole': a=pr(pole); j=np.argsort(a[:,1]); d=[np.interp(q[1],a[j,1],a[j,0])-q[0]]
        elif len(k)==2 and k[0] in 'ABCep' and k[1] in 'lr' : a=pr(Q[k[0]]); j=a[:,0].argmin() if k[1]=='l' else a[:,0].argmax(); d=[a[j,0]-q[0]]+([.4*(a[j,1]-q[1])] if q[1] else [])
        elif k[0] in 'be' and len(k)>=2 or k=='el2':
            c=k[1]; 
            d=(pr(P[('b' if k[0]=='b' else 'E')+c])[0]-q).tolist()
        else: 
            d=(pr(P[k])[0]-q).tolist()
        r+=[w*x for x in d]
    return r
PRI=np.array([.4,.4,.4,.35,.35,.35])
def res(p):
    gm=geo(p[:ng]); o=[]
    for i in range(len(VIEWS)): o+=one(i,p,gm)
    o+=list((p[:ng]-g0)/sg)+list((p[ng:ng+nf]-[43,40.2,39])*.5)
    q=p[ng+nf:].reshape(-1,6); o+=list((q*PRI*(np.array([.3 if v[0]=='towers' else 1 for v in VIEWS])[:,None])).ravel())
    for s,D in (('towers',TW),('inverted',IN)):       # smooth corrections
        I=[i for i,v in enumerate(VIEWS) if v[0]==s]; T=np.array([VIEWS[i][1] for i in I]); h=np.diff(T)[:,None]; E=np.array([VIEWS[i][2] for i in I])+q[I,:3]; a=np.diff(np.diff(E,axis=0)/h,axis=0); b=np.diff(np.diff(q[I,3:],axis=0)/h,axis=0); o+=list((a*.7).ravel())+list((b*1.2).ravel())
    return np.array(o)
def spars(p):
    gm=geo(p[:ng]); n=len(res(p)); S=lil_matrix((n,len(p)),dtype=int); r=0
    for i in range(len(VIEWS)): k=len(one(i,p,gm)); S[r:r+k,:ng+nf]=1; S[r:r+k,ng+nf+6*i:ng+nf+6*i+6]=1; r+=k
    for j in range(ng+nf): S[r+j,j]=1
    r+=ng+nf
    for j in range(6*len(VIEWS)): S[r+j,ng+nf+j]=1
    r+=6*len(VIEWS)
    for s in('towers','inverted'):
        I=[i for i,v in enumerate(VIEWS) if v[0]==s]
        for b in(0,3):
            for a in range(len(I)-2):
                for c in range(3):
                    for z in I[a:a+3]: S[r,ng+nf+6*z+b+c]=1
                    r+=1
    assert r==n; return S
if __name__=='__main__':
    t0=time.time(); p=np.r_[g0,[43,40.2,39],np.zeros(6*len(VIEWS))]
    s=least_squares(res,p,jac_sparsity=spars(p),loss='soft_l1',f_scale=2,max_nfev=60); p=s.x; print('cost',round(s.cost,1),'nfev',s.nfev,round(time.time()-t0,1),'s fov',p[ng:ng+nf].round(1))
    print({k:round(float(np.degrees(v) if k=='ang' else v),2) for k,v in zip(KEYS,p)}); gm=geo(p[:ng])
    for i,v in enumerate(VIEWS):
        r=one(i,p,gm); it=iter(r); print(v[0],v[1],'rms',round(float(np.sqrt(np.mean(np.square(r)))),2),'move',p[ng+nf+6*i:][:6].round(1).tolist(),' '.join(f'{k}:{next(it):.0f}'+(f',{next(it):.0f}' if not(k=='pole' or (len(k)==2 and k[0] in "ABCep" and k[1] in "lr" and not q[1])) else '') for k,q in v[5].items()))
    np.save('tmp/x/ba.npy',p)
