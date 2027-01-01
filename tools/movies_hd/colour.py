"""python colour.py OURS.mp4   mean colour (R, G, B) of each second of TYK, ours beside the original (4:3 centre)."""
import os, sys, cv2, numpy as np
def seconds(path):
    c = cv2.VideoCapture(path); fps = c.get(cv2.CAP_PROP_FPS); out = {}; n = 0
    while True:
        ok, f = c.read()
        if not ok: break
        h, w = f.shape[:2]; x = max((w - h * 4 // 3) // 2, 0); out.setdefault(int(n / fps), []).append(np.median(cv2.resize(f[:, x:w - x], (96, 72)).reshape(-1, 3), 0)[::-1]); n += 1
    return {k: np.median(v, 0) for k, v in out.items()}
a, b = seconds(sys.argv[1]), seconds(os.path.join(os.path.dirname(os.path.abspath(__file__)), "orig", "TYK.mp4"))
print(" s   ours R G B   orig R G B   warm(R-B) ours/orig")
for k in sorted(set(a) & set(b)):
    print("%2d  %3d %3d %3d   %3d %3d %3d   %+4d %+4d" % (k, *a[k], *b[k], a[k][0] - a[k][2], b[k][0] - b[k][2]))
