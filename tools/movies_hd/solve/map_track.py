"""python solve/map_track.py: moves of the paper map in OPN 0.5-12.8 s against the frame at 4.5 s (SIFT + similarity), a mosaic of the game's map
and its paper mask for tracing (tmp/x/map_mosaic.png, map_mask.png; 6 px for each pixel of the 4.5 s frame, origin -60,-110)."""
import json, os, sys
import cv2, numpy as np
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + "/"
cap = cv2.VideoCapture(R + "refs/fmv/OPN_WS.mp4"); K = 4
def frame(i):
    cap.set(1, i); f = cap.read()[1]; return cv2.resize(f, None, fx=K, fy=K, interpolation=cv2.INTER_CUBIC)
def eq(f): return cv2.createCLAHE(4, (8, 8)).apply(cv2.cvtColor(f, cv2.COLOR_BGR2GRAY))
sift = cv2.SIFT_create(4000, contrastThreshold=.02); bf = cv2.BFMatcher()
I = [round(t * 15) for t in np.arange(1.0, 12.21, .4)]; ref = min(I, key=lambda i: abs(i - 67))
F = {i: frame(i) for i in I}; D = {i: sift.detectAndCompute(eq(F[i]), None) for i in I}
def pair(a, b):          # similarity a -> b
    m = [p for p, q in bf.knnMatch(D[a][1], D[b][1], k=2) if p.distance < .75 * q.distance]
    A = np.float32([D[a][0][x.queryIdx].pt for x in m]); B = np.float32([D[b][0][x.trainIdx].pt for x in m])
    M, ok = cv2.estimateAffinePartial2D(A, B, ransacReprojThreshold=2.5, maxIters=5000); return np.vstack([M, [0, 0, 1]]), int(ok.sum())
T = {ref: np.eye(3)}; k = I.index(ref); n = {ref: 0}
for order in (range(k + 1, len(I)), range(k - 1, -1, -1)):
    for j in order:
        prev = I[j - 1] if j > k else I[j + 1]; M, c = pair(I[j], prev); T[I[j]] = T[prev] @ M; n[I[j]] = c
S = np.diag([1 / K, 1 / K, 1]); out = {}
for i in I:
    M = S @ T[i] @ np.linalg.inv(S); out[f"{i / 15:.3f}"] = M[:2].tolist()
    print(f"{i / 15:6.3f} inliers {n[i]:5}  scale {np.hypot(M[0, 0], M[1, 0]):.4f}  turn {np.degrees(np.arctan2(M[1, 0], M[0, 0])):+.2f}  centre {(M @ [160, 120, 1])[:2].round(1)}")
json.dump(out, open(R + "solve/map_track.json", "w"), indent=0)
Z = 6; W, H = 440 * Z, 370 * Z; mos = np.zeros((H, W, 3), np.float32); msk = np.zeros((H, W), np.float32)
for i in I:                 # later frames are nearer: they win. The paper is known only where the ground behind it is black
    M = np.diag([Z, Z, 1]) @ np.array([[1, 0, 60], [0, 1, 110], [0, 0, 1.]]) @ S @ T[i]
    w = cv2.warpAffine(F[i], M[:2], (W, H), flags=cv2.INTER_CUBIC); s = cv2.warpAffine(np.ones(F[i].shape[:2], np.float32), M[:2], (W, H)) > .999
    if i / 15 < 10.6: mos[s] = w[s]
    if 6.6 < i / 15 < 10.4: msk[s] = (cv2.GaussianBlur(w, (0, 0), 3).max(2) > 22)[s] * 1.0
cv2.imwrite(R + "tmp/x/map_mosaic.png", mos); cv2.imwrite(R + "tmp/x/map_mask.png", msk * 255)
g = np.clip(mos, 0, 255).astype("uint8")
for u in range(-60, 380, 20):
    x = (u + 60) * Z; g[:, x] = (0, 255, 255); cv2.putText(g, str(u), (x + 3, 20), 0, .7, (0, 255, 0), 2)
for v in range(-100, 260, 20):
    y = (v + 110) * Z; g[y] = (0, 255, 255); cv2.putText(g, str(v), (3, y - 3), 0, .7, (0, 255, 0), 2)
cv2.imwrite(R + "tmp/x/map_grid.jpg", g)
