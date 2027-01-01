#!/bin/bash
# bash movie.sh DIR STEP "SHOTS" [scene.py options]   renders every STEP-th frame of the shots to DIR/SHOT/00123.png
# It can be stopped and started again. STEP 1 = 24 a second, 2 = 12 a second (draft). One Blender program for about 300 frames.
cd "$(dirname "$0")"; D=$1; S=$2; L=$3; shift 3
for s in $L; do mkdir -p "$D/$s"; for try in 1 2 3; do [ -e tmp/hold ] && exit 3;     # a Blender that died is started again for the frames that are missing
  python -c '
import sys, os, shots, edit
s, k, d = sys.argv[1], int(sys.argv[2]), sys.argv[3]
a, b = (round(x * shots.FPS) for x in shots.SHOTS[s]["t"]); b = min(b, shots.LENGTH[shots.SHOTS[s]["movie"]] - 1)
N = [n for n in range(-(-a // k) * k, b + 1, k) if not os.path.exists(f"{d}/{s}/{n:05d}.png") and any(s == q for i in range(k) for q, _ in edit.layers(shots.SHOTS[s]["movie"], (n + i) / shots.FPS))]      # frames that another shot covers are left out
for i in range(0, len(N), 300): print(",".join(f"{n / shots.FPS:.5f}" for n in N[i:i + 300]))
' "$s" "$S" "$D" | tr -d '\r' | while read -r T; do bash r.sh "$s" "$T" "$D/$s/{n}.png" --skip "$@" | grep -v RENDER; done; done
done
