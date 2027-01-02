#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""The Axe Knight's armour lit from 16 sides, for src/pc/armour_draw.c.

make.py [OUT] [--assets DIR]

Reads his sheets, poses and palettes as sotn-assets takes them from a PS1 disc (assets/st/nz0) and draws every piece
for every turn of the light. The rules below are hand-fitted to the art (task C231): places and palette numbers, no
pictures. What comes out is the game's art, relit: a local file, never committed or published.
OUT ending in .inc is C, for a build with the pictures inside (default: disks/armour_light.inc). Any other OUT is the
file the game reads from its data folder: Data Maker writes data/ARMOUR_LIGHT.BIN so. Both hold the same bytes:
per piece w, h, palette row, then 16 pictures of w * h palette numbers, turn 0 as painted; then a 0.
"""
import argparse
import json
import math
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
PART = PAL = RGB = None  # the source pieces, their palette rows, the colours of rows 0 and 1: load() fills them

START = math.atan2(-.77, -.64)
LIGHT = [(math.cos(START + t*math.pi/8), math.sin(START + t*math.pi/8)) for t in range(16)]
# Dark to light. 6/F on steel and 7 on brass are contact shadows.
BLUE = (5,4,3,2,1,14)
GOLD = (8,11,12,9,10,13,14)
IRON = (12,13,14,3,2,1)
COPPER = (8,11,9,10)

def load(assets):
    """The source pieces in the order the poses first use them (the rules know them by these numbers), and the poses."""
    global PART, PAL, RGB
    bank = json.loads((assets / "sprite_banks.json").read_text(encoding="utf8"))["banks"][3]
    sheets = [np.array(Image.open(assets / f"e_axe_knight_g{i}.png")) for i in (0, 1)]
    RGB = np.concatenate([np.array(Image.open(assets / f"e_axe_knight_p/e_axe_knight_p_{i}.png").convert("RGBA"))
                          .reshape(16, 4)[:, :3] for i in (0, 1)])
    ids, poses = {}, []
    for data in bank[1:]:
        pose = []
        for p in data["parts"] if isinstance(data, dict) else data:
            # the part as the game cuts it (src/dra/4B758.c)
            f, left, top, right, bottom = p["flags"], p["left"], p["top"], p["right"], p["bottom"]
            right -= bool(f & 4)
            bottom -= bool(f & 8)
            left += bool(f & 0x10)
            top += bool(f & 0x20)
            rect = (p["tileset"] & 1, left, top, right, bottom, p["clut"] % 4)
            pose.append({"piece": ids.setdefault(rect, len(ids)), "mirror_x": bool(f & 2), "mirror_y": bool(f & 1)})
        poses.append(pose)
    PART = [sheets[ts][top:bottom, left:right].astype(np.uint8) for ts, left, top, right, bottom, _ in ids]
    PAL = [rect[5] for rect in ids]
    return poses

def key(p):
    return p["piece"], int(p["mirror_x"]), int(p["mirror_y"])

def source(k):
    i, mx, my = k
    return PART[i][::1-2*my, ::1-2*mx]

AXES = (5,10,14,21,30)

def axe(k, turn):
    i,mx,my=k
    a=source(k)
    out=a.copy()
    if turn==0:
        return out
    y,x=np.indices(a.shape)
    u = a.shape[1]-1-x if mx else x
    v = a.shape[0]-1-y if my else y
    sx,sy=1-2*mx,1-2*my
    lx,ly=LIGHT[turn]
    blend=min(1,2.35*math.sin(turn*math.pi/16))
    # Project the screen-space lamp along and across the spinning handle.
    nx,ny,cx,cy={10:(1,0,11,10.5),30:(0,1,9.5,13),5:(.707,-.707,8.5,13),
                 21:(.894,.447,9,14),14:(0,-1,8,7)}[i]
    side=nx*lx*sx+ny*ly*sy
    along=-ny*lx*sx+nx*ly*sy
    r=(u-cx)*nx+(v-cy)*ny
    s=(v-cy)*nx-(u-cx)*ny
    ramp=IRON if i!=14 else (12,14,2,1)
    def offset(mask, amount):
        for j,p in enumerate(ramp[:-1]):
            m=mask&(a==p)
            step=np.rint(np.broadcast_to(amount,a.shape)[m]*np.minimum(1,blend+.19)).astype(int)
            out[m]=np.array(ramp)[np.clip(j+step,0,len(ramp)-2)]
    if i==14:
        shade=(v==6)&np.isin(a,(1,2,14))
        old=a[shade]
        pos=int(np.clip(round(3+lx*2),0,len(old)-2))
        out[shade]=np.insert(old[old!=1],pos,[1,1])
        offset(~shade, -ly)
        return out
    # Follow the outermost arc of each blade; keep the recessed engraving separate.
    metal=np.isin(a,IRON)
    if i in (10,30):
        edge=(abs(r)>=6)&np.isin(a,[1,2,3,14])
        outer=np.zeros_like(edge)
        for sign in (-1,1):
            for along_pos in np.unique(s[edge]):
                mask=edge&(s==along_pos)&(sign*r>0)
                if mask.any():
                    outer|=mask&(abs(r)==abs(r[mask]).max())
        edge=outer
    elif i==5:
        edge=(abs(r)>5.8)&np.isin(a,[1,2,3,14])
        # One outer pixel per diagonal step.
        keep=np.zeros_like(edge)
        for sign in (-1,1):
            for z in np.unique((u+v)[edge]):
                mask=edge&((u+v)==z)&(sign*r>0)
                if mask.any():
                    keep|=mask&(abs(r)==abs(r[mask]).max())
        edge=keep
    else:
        edge=(abs(r)>4.2)&np.isin(a,(1,2,3,14))
    assert (edge&(a==1)).sum() in (8,12), (i,(edge&(a==1)).sum())
    for sign in (-1,1):
        lip=edge&(sign*r>0)
        face=metal&(sign*r>(2.5 if i!=21 else 1.8))&~lip
        dot=side*sign
        tangent=s/max(1,abs(s[lip]).max())
        # Leave a dark groove between the bright cutting bevel and the flat.
        incidence=dot*.9+along*tangent*1.32
        offset(face,np.where(a==12,np.maximum(0,incidence-.6),np.clip(incidence*1.16,-1,1.5)))
        yy,xx=np.nonzero(lip)
        order=np.argsort(s[yy,xx],kind="stable")
        yy,xx=yy[order],xx[order]
        z=np.arange(len(xx))
        # Redistribute the original number of white pixels across both arcs.
        n=int((a[yy,xx]==1).sum())+round(blend*side*(2 if i in (10,30) else 1.7))*sign
        mid=(len(z)-1)*(.5+.38*along*blend)
        tips=2 if n>=5 else 0
        start=int(np.clip(round(mid-(n-tips-1)*.5),int(tips>0),len(z)-n+tips-int(tips>0)))
        white=(z>=start)&(z<start+n-tips)
        if tips:
            white[[0,-1]]=True
        d=np.abs(z-mid)-.5*(n-tips-1)
        tone=4+blend*(dot*.83-.26)-np.maximum(0,d-1)*.19
        out[yy,xx]=np.where(white,1,np.array(IRON)[np.clip(np.rint(tone).astype(int),1,4)])
    grip=np.isin(a,COPPER)
    if i!=21 and grip.any():
        # Cylinder, with a narrow bevel on the side that faces the flame.
        mid=np.median(r[grip])
        band=abs(r-mid-side*.87)
        # Leave the ferrule and the dark outlines intact.
        lit=np.where(band<.62,9,np.where((band<1.2)&(i==5),11,8))
        if blend>.5:
            out[grip]=lit[grip]
    if blend<.7:
        # Ease back to the exact painted pose on either side of sector zero.
        original=np.zeros_like(a,dtype=int)
        desired=np.zeros_like(a,dtype=int)
        for j,c in enumerate(IRON):
            original[a==c]=j
            desired[out==c]=j
        keep=metal&(out!=1)&edge
        out[keep]=np.array(IRON)[np.minimum(4,np.rint(original*.4+desired*.6).astype(int))[keep]]
    assert (out==1).sum()==(a==1).sum(),k
    assert np.isin(out,a).all(),(k,np.setdiff1d(out,a))
    return out


def relight(k, turn):
    i, mx, my = k
    a = source(k)
    if not turn:
        return a.copy()
    if i in AXES:
        return axe(k,turn)
    out = a.copy()
    y,x = np.indices(a.shape)
    lx,ly = LIGHT[turn]
    dx,dy = lx-LIGHT[0][0], ly-LIGHT[0][1]
    moved = np.zeros_like(a, bool)

    def box(l,t,r,b):
        return (x>=l)&(x<=r)&(y>=t)&(y<=b)

    def shade(mask, ramp=BLUE, power=(1.8,1.1), glint=(), travel=(0,0), slope=0, flip=False, path=None):
        # Work in the local axes of each plate. Preserve its paint histogram.
        mask = mask & np.isin(a,ramp) & ~moved
        if mask.sum()<2:
            return
        moved[mask] = True
        v,u = np.nonzero(mask)
        values = a[mask]
        ranks = np.array([ramp.index(n) for n in values])
        def centre(z):
            return (z - .5*(z.min()+z.max())) / max(.5*(z.max()-z.min()),1)
        U = centre(u-slope*v)
        V = centre(v)
        # Leave seams and the engraved detail in the residual.
        nx = U * power[0]
        ny = V * power[1] - slope*nx
        retain = 1-.52*min(1, math.hypot(dx,dy)/1.6)
        score = ranks*retain + dx*nx + dy*ny
        bright = np.isin(values,glint)
        if bright.any() and (~bright).any():
            # A glint is a stamp cut from this very piece. Fit it as a whole.
            gy,gx = v[bright],u[bright]
            tx,ty = travel
            sx,sy = dx*tx,dy*ty
            target = (gx.mean()+sx+slope*sy,gy.mean()+sy)
            cost = np.inf
            for fx,fy in ([(1,1),(-1,1),(1,-1),(-1,-1)] if flip else [(1,1)]):
                px,py = (gx-gx[0])*fx,(gy-gy[0])*fy
                xx,yy = u[:,None]+px,v[:,None]+py
                ok = ((xx>=0)&(xx<a.shape[1])&(yy>=0)&(yy<a.shape[0])&
                      mask[yy.clip(0,a.shape[0]-1),xx.clip(0,a.shape[1]-1)]).all(1)
                if not ok.any():
                    continue
                dist = (u+px.mean()-target[0])**2 + (v+py.mean()-target[1])**2
                dist += .6*((fx<0)+(fy<0))
                j = np.argmin(np.where(ok,dist,np.inf))
                if dist[j] < cost:
                    cost = dist[j]
                    X,Y = xx[j],yy[j]
            if path is not None:
                X,Y=np.asarray(path).T
                assert len(X)==len(gx) and mask[Y,X].all(),(i,turn,path)
            occupied = np.zeros_like(mask)
            occupied[Y,X] = True
            out[Y,X] = a[gy,gx]
            # Remove the old spark from the diffuse map. Carry its halo with it.
            halo = np.min((u[:,None]-X)**2+(v[:,None]-Y)**2,axis=1)
            score = np.minimum(ranks, ranks[~bright].max())*retain + dx*nx + dy*ny
            score += min(1,math.hypot(dx,dy)) * 1.6/(1+halo*.45)
            free = ~occupied[mask]
            u,v,score = u[free],v[free],score[free]
            ranks = ranks[~bright]
        order = np.argsort(score,kind="stable")
        out[v[order],u[order]] = np.array(ramp)[np.sort(ranks)]

    def edge(mask, ramp=BLUE, gain=1):
        # Only the visible bevel catches grazing light.
        use = mask & np.isin(a,ramp) & ~moved
        v,u = np.nonzero(use)
        if not len(v):
            return
        right = ~np.pad(use,1)[v+1,u+2]
        bottom = ~np.pad(use,1)[v+2,u+1]
        rise = np.maximum(np.maximum(lx,0)*right,np.maximum(ly,0)*bottom)
        rank = np.array([ramp.index(n) for n in a[use]])
        out[use] = np.array(ramp)[np.minimum(len(ramp)-1,rank+np.rint(gain*rise).astype(int))]
        moved[use] = True

    steel = (6,)+BLUE
    def lift(mask, ramp, amount):
        m = mask & np.isin(out,ramp)
        if not m.any():
            return
        level = np.array([ramp.index(z) for z in out[m]])
        out[m] = np.array(ramp)[np.clip(level+np.rint(np.broadcast_to(amount,x.shape)[m]).astype(int),0,len(ramp)-1)]
    def carry(mask, ramp, targets, ceiling):
        # Transfer the existing hot pixels onto a different facet of the
        # same material. Lower the old reflection to a diffuse tone.
        peaks = mask & np.isin(out,ramp)
        values = out[peaks]
        X,Y = np.asarray(targets).T
        assert len(values)==len(X) and np.all(a[Y,X]), (i,turn,values,targets)
        out[peaks]=ceiling
        out[Y,X]=values

    if i in (1,8):
        shade(y<8, power=(1.5,.7),slope=-.35)
        # Keep the slant of the vambrace continuous across its six scanlines.
        forearm=box(4,8,12,13)&np.isin(a,BLUE)
        yy,xx=np.nonzero(forearm)
        mid=15.85+1.48*dx+.68*dy
        band=np.abs(xx+.84*yy-mid)+.21*np.abs(yy-9.8-.85*dy)
        old=np.array([BLUE.index(z) for z in a[forearm]])
        blend=min(1,math.hypot(dx,dy)*.95)
        order=np.argsort((1-blend)*old-blend*band+.12*old,kind="stable")
        out[yy[order],xx[order]]=np.array(BLUE)[np.sort(old)]
        moved[forearm]=True
        # Keep the black gaps between the glints on the articulated fingers.
        shade((y>=14)&(a!=1),power=(.7,.45))
        lift((x+y>=17)&(y<13)&(a==6),steel,max(lx,0)*2.3)
        lift((x>=11)&(y>=3)&(y<=7)&(out==4),BLUE,max(lx,0)*.85)
    if i==2:
        shade(y<=4,GOLD,(1.5,2),[10],(1.4,1),flip=True)
        shade(box(12,5,20,7),GOLD,(1,.9))
        shade(box(4,5,12,7),steel,(1.9,1.25),[1,14],(2.8,.92),flip=True)
        # Underside of the visor and the lower edge of the gorget.
        lift(box(3,10,6,10),steel,max(0,ly)*(2.65-.43*abs(x-4-lx*2)))
        lift(box(4,11,5,11),steel,max(0,ly)*1.5)
        shade(box(2,8,12,9),GOLD,(1.45,.7),[14],(2,0))
        plate = box(6,11,13,15)&((x+y<=26)|(y<=13))&((x>=7)|(y>=13))
        shade(plate&(y<13),steel,(1.8,1),[1],(2.5,0),flip=True)
        shade(plate&(y>=13),steel,(2,1.1),[14],(2.1,.5))
        if 1<=turn<=3:
            # Two vertical white dots cross just above the brass trim.
            col=8+turn
            white=plate&(out==14)
            out[white]=out[12:14,col]
            out[12:14,col]=14
        lift(plate&(out==4),BLUE,.85*max(lx,0))
        shade(box(7,14,14,16),GOLD,(1.4,.6))
        shade(box(0,13,5,21),GOLD,(1.5,1.15),[14],(1.6,1.5),slope=-.4)
        edge((x>=12)&(y>=15),GOLD,3)
        lift((x<3)&(y>=13)&(out!=14)&(out!=13),GOLD,-1.3*max(lx,0))
        lift((x>=11)&(y>=16)&(y<=21)&(a==7)&(x+y>=32), (7,8,11,9),2*max(lx,0))
        shade((x<=7)&(y>=17),BLUE,(1,.6),[1],(.6,0))
        lift(box(1,20,4,22)&(x<=y-18),GOLD[:5],max(ly,0)*(1.65-.45*abs(x-2)))
        lift(box(10,17,15,19)&(a==7)&(x+y>=31), (7,8,11,9),max(lx,0)*1.35)
        if turn in (2,3):
            # Let the bright edge cross the join one fleck at a time.
            front=box(0,13,5,22)
            path=([(3,13),(4,14),(3,15),(4,15)] if turn==2 else
                  [(5,13),(9,14),(7,15),(6,16)])
            carry(front,[13,14],path,9)
            lift(front&np.isin(out,[9,10]),GOLD[:5],-max(0,turn-2))
            if turn==3:
                lift(box(4,13,5,15)&(out==11),GOLD[:5],1)
        if 4<=turn<=8:
            # The far lip is the only part of the breastplate visible to a
            # lamp behind the knight. The facing side falls into red shadow.
            front=box(0,13,5,22)
            track={
                4:[(9,14),(10,14),(11,14),(12,15)],
                5:[(12,15),(13,16),(14,16),(14,17)],
                6:[(14,16),(14,17),(15,17),(15,18)],
                7:[(14,17),(15,18),(15,19),(14,19)],
                8:[(15,19),(14,19),(14,20),(13,21)]
            }[turn]
            lift(front & ~np.isin(out,[13,14]),GOLD[:5],-1.25-1.65*lx)
            carry(front,[13,14],track,11)
            lift(box(6,15,8,16),GOLD[:5],-1.8*lx)
    if i in (3,6,16,18):
        for lo,hi in [(4,13),(14,17),(18,21)]:
            m = (y>=lo)&(y<=hi)
            shade(m&(x<9),BLUE,(1.5,.7),[1],(1.75,0),slope=-.16)
            shade(m&(x<9),GOLD,(1,.8),[13],(1.25,0))
            shade(m&(x>=9),power=(.9,.7),slope=.5)
        edge(x>=9,GOLD,1)
        lift((x>=10)&(a!=6)&(y<19),BLUE[:4],max(lx,0)*(.8+.45*(x>14)))
        lift((x>=11)&(y>8)&(a==6)&((y%4)==0)&(x>=y*.45+8),steel,max(ly,0)*1.7)
    if i in (4,7,9,11):
        # Each gait has its own weight bearing leg.
        split = {4:15,7:10,9:8,11:16}[i]
        near = x<split if i in (4,7) else x>=split
        lean = {4:-.38,7:.04,9:.45,11:.42}[i]
        for lo,hi in [(2,10),(11,16),(17,22),(23,25)]:
            m = (y>=lo)&(y<=hi)
            shade(m&near,BLUE,(1.65,1.1),[1],(1.5,1.15),slope=lean)
            shade(m&~near,BLUE,(1.25,.9),slope=-lean)
        shade(near&(y>=26),GOLD,(2.35,1.6),[14],(2.9,.8))
        shade(near&(y>=26),BLUE,(1,.7))
        shade(~near&(y>=26),GOLD,(1.1,.8))
        edge(~near&(y>=26),BLUE[:4],1)
        right = np.pad(a,1)[1:-1,2:]==0
        lift(~near&(y>=12)&(y<26)&(x>=split)&(a!=6),BLUE[:4],max(lx,0)*(1.0*right+.68))
        lift((y>=8)&(y<26)&(a==6)&right,steel,max(lx,0)*2.1)
        lift((y>=16)&(y<=25)&(x>=split)&~near&(out==2)&~right,BLUE,-.8*max(0,lx))
        lift((y>=18)&(y<=25)&(x>split)&~near&(a==6)&(np.pad(a,1)[2:,1:-1]==0),steel,max(0,ly)*2.1)
        lift(~near&(x>=split)&(y>=26),GOLD,max(lx,0)*2.4)
        lift((y>=26)&near&(out!=14)&(out!=13),GOLD,-max(lx,0)*1.45)
    if i==0:
        shade(y<8,IRON,(1.4,1.25),[1],(.55,1.4),flip=True)
        # A single polished strip follows the long axis of the shield.
        # Keep the five white pixels contiguous, even below the boss.
        row=max(9,round(9+4.45*dy))
        col=round(7.45+1.22*lx)
        stripe=[(col,row+j) for j in range(5)]
        shade(box(5,9,10,23),IRON,(1.3,1.6),[1],path=stripe)
        shade((x>=10)&(y<13),COPPER,(.5,1.5))
        shade(x>=9,COPPER,(.7,2.2))
        shade(x<9,COPPER,(1,1.75))
        shade(y>=23,IRON,(1.3,1))
    if i in (12,15):
        # Helmet lifted, arm extended towards the viewer.
        h = 2 if i==15 else 0
        shade((y<=4)|((x>=12+h)&(y<=7)),GOLD,(1.4,1.35),[10],(1.4,1))
        shade(box(4+h,5,12+h,7),steel,(1.8,1.2),[1,14],(2.65,.9),flip=True)
        shade((y==8)|(y==9),GOLD,(1.5,.7),[13],(2.2,0))
        shade(box(1,11,10,15),steel,(1.9,1.8),[1,14],(2.6,1.3),flip=True)
        shade(box(1,14,9,16),GOLD,(1.3,1.1))
        shade(box(0,17,7,23),GOLD,(1.4,1.55),[14],(1.7,1.8))
        shade((x>10)&(y>10),GOLD,(1.7,1.15),slope=.55)
        edge((x>=12)&(y>=12),BLUE,1.6)
        shade((y>=20)&(x<9),power=(.8,1))
    if i in (25,28):
        crouch = i==28
        brow = 16 if crouch else 12
        cheek = 10 if crouch else 8
        shade(y<brow-7,GOLD,(1.35,1.4),[10],(1.65,1.35),slope=-.42,flip=True)
        shade((x<=cheek)&(y<brow),BLUE,(2.35,1.7),[1,14],(1.75,1.3),slope=-.32,flip=True)
        shade((y<=brow)&(x<=cheek),GOLD,(1.6,.55),[14],(2.05,0))
        if 8<=turn<=12:
            lift((x<=cheek)&(y<brow-3)&np.isin(a,steel),BLUE[:4],-1.5*ly)
        if crouch:
            shade(box(13,9,18,16),BLUE,(2.4,1.7),[14,1],(1.4,1.8),flip=True)
            shade(box(19,10,24,18),BLUE,(1.35,1.4))
            shade(y>=19,BLUE,(1.65,1.2),slope=-.16)
            shade(y>=18,GOLD,(2.15,1.5),[13],(2.4,.6))
        else:
            shade(box(10,13,18,18),BLUE,(1.85,1.6),[1,14],(1.35,1.4),flip=True)
            shade(box(10,15,18,20),GOLD,(1.4,.7))
            shade(box(1,15,9,23),GOLD,(2,1.7),[14],(2.5,1.15))
            edge(x>=11,BLUE,1.6)
    if i in (2,12,15) and 8<=turn<=12:
        # The crown and the chin guard are separate steel surfaces, with a
        # brass visor between. Transfer the artist's stamp across that gap.
        h=2 if i==15 else 0
        dome=box(4+h,5,12+h,7)&np.isin(a,steel)
        lift(dome & ~np.isin(out,[1,14]),steel[:5],-2.7*ly)
        if i==12:
            xx=(10,9,8,7,6)[turn-8]
            path=[(xx,10)]
        else:
            xx,yy=([(8,9),(4,10),(4,10),(3,10),(3,10)] if i==2 else
                   [(11,9),(10,9),(9,9),(8,10),(7,10)])[turn-8]
            # Reflect vertically to let the two-pixel tip meet the lower edge.
            path=[(xx+1,yy+2),(xx+2,yy+2),(xx,yy+1),(xx+1,yy+1),(xx,yy)]
            if i==2 and turn==9:
                path=[(6,12),(5,12),(7,11),(6,11),(7,10)]
        # Carry the midtones down too, keeping the rim of the visor distinct.
        X,Y=np.asarray(path).T
        dst=box(3 if i!=15 else 6,9,11+h,12 if i!=12 else 10)&np.isin(a,steel)
        if i==2:
            dst &= (y<=10)|(x<=6)
        elif i==15:
            dst &= (y<=11)|(x>=7)
        gap=np.min(abs(x[:,:,None]-X)+abs(y[:,:,None]-Y),axis=2)
        flank=dst&(gap==1)&np.isin(out,[3,4,5,6])
        out[flank]=np.where((y[flank]<=10)&(x[flank]>=X.mean()),2,3)
        carry(dome,[1,14],path,5)
        lift(dome&(y==7)&(out==5),steel[:4],1)

    if i in (12,15,25,28) and 4<=turn<=8:
        # On a wind-up the arm covers the middle of the cuirass. The same
        # gold flecks reappear on the exposed rear trim, never on both sides.
        if i in (12,15):
            front=box(0,17,7,23)
            rim=([(12,13),(13,14),(14,15),(15,16),(16,18)] if i==12 else
                 [(15,14),(16,15),(17,16),(18,17),(18,18)])
            track=[rim[turn-4]]
        elif i==25:
            front=box(1,15,9,23)
            track=[(16,17),(17,17),(15,18),(12,19),(13,19),(11,19),(11,20)]
        else:
            front=box(4,19,15,25)
            track=[(15 if turn<7 else 14,17+turn-4)]
        lift(front & ~np.isin(out,[13,14]),GOLD[:5],-1.05-1.25*lx)
        if i==25:
            # Keep the breastplate rounded in the shadow under the arm.
            lift(front&(x>=6)&(x<=8)&(y>=18)&(y<=22)&(out==8),GOLD[:4],1)
        carry(front,[13,14],track,11)
    if i==17:
        shade(box(4,8,16,16),BLUE,(2.3,1.85),[1,14],(2.6,1.25),slope=-.47,flip=True)
        shade(box(4,17,12,25),BLUE,(1.85,1),[2],(1.5,.45))
        shade(box(18,17,30,25),BLUE,(1.6,1.15),[1],(1,1),slope=.85)
        shade((x<12)&(y>=26),GOLD,(1.7,1.4),[14],(1.85,1),flip=True)
        edge((x>=18)&(y>=26),GOLD,2.5)
    if i==23:
        shade((y<=11)&(x>=9),IRON,(1.6,1.25),[1],(.8,1.4),slope=-.8,flip=True)
        row=round(14+4.65*dy)
        col=round(15.3+.74*lx)
        shade((y>=12)&(x>=12),IRON,(1.65,2.3),[1],path=[(col,row),(col,row+1)])
        shade(y<=10,COPPER,(2.1,.7),slope=-1.25)
        shade(x>=16,COPPER,(.6,2.1))
        shade(x<16,COPPER,(1.2,1.5))
        shade(x<12,IRON,(1.15,1.15))
        # A white inlay spans both brass and iron on the sloping upper rim.
        # Slide its five pixels together. The bevel rises 1px per 2px across.
        steps = min(3,round(max(0,ly-.48*lx)*3.3))
        if steps:
            hot = (a==1)&(y<=9)
            yy,xx = np.nonzero(hot)
            sy,sx = yy+min(steps,2),xx-2*steps
            assert np.isin(a[sy,sx],COPPER+IRON).all(),(turn,steps,a[sy,sx])
            target=np.zeros_like(hot)
            target[sy,sx] = True
            out[hot&~target] = out[target&~hot]
            out[target] = 1
            border=(np.roll(target,1,1)|np.roll(target,-1,1)|np.roll(target,-1,0))
            lift(border,COPPER,1.8)
            lift(border,IRON[:-1],1.15)
    if i==32:
        shade(y<=7,BLUE,(1.85,1.6),[1,14],(1.35,1.4),flip=True)
        shade(y<=7,GOLD,(1.4,.7))
        shade(box(3,8,13,11),power=(1.5,.8))
        shade(box(4,12,12,16),power=(1.65,.43),slope=-.86)
        shade(y>=17,power=(1,.8))
    if i==24:
        shade(y<=5,power=(1.4,.95),slope=.6)
        shade(box(4,6,14,9),power=(1.6,.8),slope=-.72)
        shade(y>=10,BLUE,(1.4,1),[1],(1.45,.9),flip=True)
    if i in (13,19,20,22,26,27,29,31):
        # Bent limbs need two local axes at the elbow.
        cut,upper,lower = {13:(7,.8,-.5),19:(8,1,.5),20:(5,-.48,-.75),
            22:(10,-1.5,.7),26:(7,.25,.62),27:(8,-1.8,-1.25),
            29:(11,-.6,-.63),31:(11,-.23,-.72)}[i]
        for m,lean in ((y<=cut,upper),(y>cut,lower)):
            shade(m,power=(1.6,.85),slope=lean)
        edge((a==6)&(x>6),steel,1.3)
    if i==33:
        # The standing image contains parts of the walk under a different crop.
        for j,l,t in [(2,4,3),(1,2,19)]:
            h,w=PART[j].shape
            region=out[t:t+h,l:l+w]
            take=(region==PART[j][:region.shape[0],:region.shape[1]])&~moved[t:t+h,l:l+w]&(region>0)
            region[take]=relight((j,0,0),turn)[:region.shape[0],:region.shape[1]][take]
            moved[t:t+h,l:l+w] |= take
        for lo,hi in [(27,36),(37,40),(41,44)]:
            shade(box(3,lo,10,hi),BLUE,(1.5,.7),[1],(1.7,0))
            shade(box(3,lo,10,hi),GOLD,(1.2,.55),[13],(1.6,0))
            shade(box(15,lo,22,hi),power=(.85,.8),slope=.45)
        for lo,hi in [(42,48),(49,54),(55,57)]:
            shade(box(10,lo,17,hi),BLUE,(1.7,1),[1],(1.4,1))
        shade(y>=58,GOLD,(2,1.45),[14],(2.6,.65))
        edge(y>=30,BLUE[:4],1)
    # Keep all indices addressable by the original piece's draw path.
    for missing,replacement in {2:{12:11},3:{12:11},6:{12:11},9:{8:11},
        11:{8:11},12:{12:11},15:{12:11},28:{12:11},16:{10:9,12:11},17:{12:11},29:{5:6},31:{5:6},33:{12:11}}.get(i,{}).items():
        out[out==missing]=replacement
    return out


def guard_halftones(tile,bank,peaks):
    # Hold quiet half-tones. Never filter a glint or the reference direction.
    ref=tile[0]
    rgb=RGB[tile+bank*16].astype(int)
    delta=np.abs(rgb-rgb[0]).max(3)
    prior,after=np.roll(tile,1,0),np.roll(tile,-1,0)
    transient=(prior==after)&(tile!=prior)&(delta<=65)
    protect = np.isin(tile,peaks)
    transient &= ~protect & ~np.isin(prior,peaks)
    transient[0]=False
    tile[transient]=prior[transient]
    quiet=(delta<=33)&(delta>0)
    if bank:
        quiet &= (np.maximum(np.roll(delta,1,0),np.roll(delta,-1,0))<=49)
    else:
        quiet &= (delta<=25)|((np.roll(delta,1,0)==0)|(np.roll(delta,-1,0)==0))
    quiet &= ~protect & ~protect[0]
    tile[quiet]=np.broadcast_to(ref,tile.shape)[quiet]

def soften_turn(tile,bank):
    # Ease the overhead-to-right sweep using the existing material ladders.
    # The original and right-facing endpoints stay fixed, as do every spark
    # and every contour. Only move diffuse tones along their own ramp.
    bands = (IRON[:-1],COPPER) if bank else ((6,5,4,3,2),(7,8,11,12,9,10))
    for band in bands:
        ramp=np.array([n for n in band if n in tile[0]],dtype=np.uint8)
        if len(ramp)<2:
            continue
        valid=np.isin(tile[:7],ramp)
        rank=np.zeros(16,dtype=float)
        rank[ramp]=np.arange(len(ramp))
        levels=rank[tile[:7]]
        for t in range(1,6):
            # Exclude the glint from the neighbourhood. It has its own path.
            weights=np.maximum(0,3-abs(np.arange(7)-t))[:,None,None]*valid
            mean=(levels*weights).sum(0)/np.maximum(1,weights.sum(0))
            keep=valid[t] & (valid[0]|valid[6])
            tile[t][keep]=ramp[np.rint(mean[keep]).astype(int)]

def generate(poses):
    """Every piece, mirrored as the poses use it, at all 16 turns."""
    atlas = {}
    for k in sorted({key(p) for pose in poses for p in pose}):
        tile = np.stack([relight(k,t) for t in range(16)])
        ref=tile[0]
        peaks = [1] if PAL[k[0]] else [1,13,14]
        if k[0] not in AXES:
            guard_halftones(tile,PAL[k[0]],peaks)
            soften_turn(tile,PAL[k[0]])
        for peak in peaks:
            assert np.all((tile==peak).sum((1,2))==(ref==peak).sum()), (k,peak)
        assert np.isin(tile,ref).all(),k
        assert tile.dtype==np.uint8 and tile.max()<16
        assert np.array_equal(tile[0],source(k))
        assert np.all((tile>0)==(tile[0]>0))
        atlas[k]=tile
        atlas[k]=tile
    return atlas


def quads(picture, painted):
    """as many as ArmourDraw_Part draws: row by row, from a changed dot on over the dots of the same number; the same
    run in the next row makes the quad taller"""
    runs = []
    for row, (new, old) in enumerate(zip(picture.tolist(), painted.tolist())):
        i = 0
        while i < len(new):
            if new[i] != old[i]:
                start = i
                while i + 1 < len(new) and new[i + 1] == new[start]:
                    i += 1
                runs.append((row, start, i, new[start]))
            i += 1
    above = set(runs)
    return sum((row - 1, start, end, number) not in above for row, start, end, number in runs)


def main():
    parser = argparse.ArgumentParser(description="The Axe Knight's armour lit from 16 sides.")
    parser.add_argument("out", nargs="?", type=Path, default=ROOT / "disks/armour_light.inc")
    parser.add_argument("--assets", type=Path, default=ROOT / "assets/st/nz0")
    args = parser.parse_args()

    poses = load(args.assets)
    assert len(PART) == 34, len(PART)  # the rules are fitted to these pieces of the US disc
    atlas = generate(poses)
    assert len(atlas) == 39, len(atlas)

    blob, seen, cost = bytearray(), set(), {}
    for k, tile in atlas.items():
        _, h, w = tile.shape
        head = bytes((w, h, PAL[k[0]]))
        assert head + tile[0].tobytes() not in seen, k  # the game knows a piece by its painted picture
        seen.add(head + tile[0].tobytes())
        blob += head + tile.tobytes()
        cost[k] = [quads(picture, tile[0]) for picture in tile]
    blob.append(0)  # no more pieces

    if args.out.suffix == ".inc":
        rows = "".join(",".join(map(str, blob[i:i + 40])) + ",\n" for i in range(0, len(blob), 40))
        args.out.write_text("// tools/armourlight/make.py: the game's art, relit. A local file, never published.\n"
                            "static const unsigned char s_Light[] = {\n" + rows + "};\n",
                            encoding="ascii", newline="\n")
    else:
        args.out.write_bytes(blob)
    worst = max(sum(cost[key(p)][t] for p in pose) for pose in poses for t in range(16))
    print(f"{args.out}: {len(atlas)} pieces, {len(blob)} bytes, {sum(map(sum, cost.values()))} quads in all, "
          f"{worst} in the worst frame")


if __name__ == "__main__":
    main()
