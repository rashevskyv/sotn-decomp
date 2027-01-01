"""python lay.py out.jpg tmp/x/c_lakeT_{t}.png TYK:0.4 ...: edges of a clay render (16:9) over the movie frame (4:3), for the check of the cameras"""
import sys
import cv2, numpy as np
A = []
for a in sys.argv[3:]:
    m, t = a.split(":"); c = cv2.VideoCapture(f"refs/fmv/{m}_WS.mp4"); c.set(1, round(float(t) * 15)); f = c.read()[1]
    f = cv2.resize((255 * (f / 255.) ** .6).astype("uint8"), (960, 720), interpolation=cv2.INTER_CUBIC)
    r = cv2.resize(cv2.imread(sys.argv[2].replace("{t}", f"{float(t):05.2f}")), (1280, 720), interpolation=cv2.INTER_AREA)[:, 160:1120]
    e = cv2.dilate(cv2.Canny(r, 60, 160), np.ones((2, 2)))
    o = f.copy(); o[e > 0] = (60, 60, 255); cv2.putText(o, a, (20, 40), 0, 1, (80, 255, 80), 2); A.append(np.hstack([f, o]))
n = 2 if len(A) > 1 else 1
while len(A) % n: A.append(A[0] * 0)
im = np.vstack([np.hstack(A[i:i + n]) for i in range(0, len(A), n)])
cv2.imwrite(sys.argv[1], cv2.resize(im, None, fx=min(1, 2000 / im.shape[1]), fy=min(1, 2000 / im.shape[1]), interpolation=cv2.INTER_AREA))
