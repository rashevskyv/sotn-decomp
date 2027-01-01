"""python overlay.py render.png movie_frame.png out.png : movie frame | render | edges of the render (red) over the movie frame"""
import sys, cv2, numpy as np
r, m = cv2.imread(sys.argv[1]), cv2.imread(sys.argv[2])
h = 960; w = 1280
r = cv2.resize(r, (int(r.shape[1] * h / r.shape[0]), h)); x = (r.shape[1] - w) // 2; r = r[:, x:x + w]
m = cv2.resize(m, (w, h), interpolation=cv2.INTER_CUBIC); m = (255 * (m / 255.) ** .7).astype("uint8")
e = cv2.dilate(cv2.Canny(cv2.GaussianBlur(cv2.cvtColor(r, cv2.COLOR_BGR2GRAY), (0, 0), 4), 12, 34), np.ones((2, 2)))
o = m.copy(); o[e > 0] = (40, 40, 255)
cv2.imwrite(sys.argv[3], np.hstack([m, r, o]))
