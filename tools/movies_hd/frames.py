import sys,cv2,numpy as np
# grid.py out x0 y0 w h scale movie:t ...   crops of the 320x240 frame with a grid every 10 px, labels every 20
out,x0,y0,w,h,s=sys.argv[1],*map(int,sys.argv[2:7]); A=[]
for a in sys.argv[7:]:
    m,t=a.split(':'); c=cv2.VideoCapture(f'refs/fmv/{m}_WS.mp4'); c.set(1,round(float(t)*15)); _,f=c.read()
    f=(255*(f/255.)**.6).astype('uint8')[y0:y0+h,x0:x0+w]; f=cv2.resize(f,None,fx=s,fy=s,interpolation=cv2.INTER_CUBIC)
    for u in range(-(-x0//10)*10,x0+w,10):
        X=(u-x0)*s; f[:,X]=f[:,X]*.7+np.array((60,60,0))*(1 if u%20 else 1.2); 
        if u%20==0: cv2.putText(f,str(u),(X+2,12),0,.42,(0,255,255),1)
    for v in range(-(-y0//10)*10,y0+h,10):
        Y=(v-y0)*s; f[Y]=f[Y]*.7+np.array((60,60,0))*(1 if v%20 else 1.2)
        if v%20==0: cv2.putText(f,str(v),(1,Y+12),0,.42,(0,255,255),1)
    cv2.putText(f,a,(40,30),0,.6,(80,255,80),2); A.append(f)
n=2 if len(A)>1 else 1
while len(A)%n: A.append(A[0]*0)
cv2.imwrite(out,np.vstack([np.hstack(A[i:i+n]) for i in range(0,len(A),n)]))
