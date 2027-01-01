"""python assemble.py DIR OUT.mp4 [w h]   TYK as edit.py and grade.py make it, with the shots that DIR/SHOT holds taken from DIR.
Other shots come from frames/final, scaled. grade.py matches the brightness to orig/TYK.mp4 (the movie of your own disc)."""
import os
import subprocess
import sys

import cv2
import numpy as np

import edit
import grade
import shots

HERE = os.path.dirname(os.path.abspath(__file__))
w, h = (int(sys.argv[3]), int(sys.argv[4])) if len(sys.argv) > 3 else (1280, 720)
full = edit.frame
edit.frame = lambda p: (lambda a: a if a is None else cv2.resize(a, (w, h), interpolation=cv2.INTER_AREA))(full(p))
for shot in os.listdir(sys.argv[1]):
    edit.ACCEPTED[shot] = os.path.join(os.path.abspath(sys.argv[1]), shot)
out = os.path.abspath(sys.argv[2])
raw = out + ".raw.mp4"
p = subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-f", "rawvideo", "-pix_fmt", "bgr24", "-s", f"{w}x{h}", "-r", "24", "-i", "-",
                      "-c:v", "libx264", "-crf", "16", "-pix_fmt", "yuv420p", raw], stdin=subprocess.PIPE)
rng = np.random.default_rng(1)
for k in range(shots.LENGTH["TYK"]):
    pic = edit.bloom(np.clip(edit.picture("TYK", k, os.path.join(HERE, "frames", "final"), 1, (h, w)), 0, 1), .45)
    p.stdin.write(np.clip(pic * 255 + rng.normal(0, 1.1, (h, w, 1)) + .5, 0, 255).astype(np.uint8).tobytes())
p.stdin.close()
assert p.wait() == 0
grade.grade("TYK", raw, out)
os.remove(raw)
