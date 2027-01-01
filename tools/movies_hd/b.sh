# bash b.sh TIME RES SPP [BASE] : picture out/a_T.png, passes out/a_T.npz, drawn looks out/b_T.png (ink) and out/g_T.png (gold)
# BASE = a moment without lightning: the drawings take their light levels from it, so a flash is really brighter
cd "$(dirname "$0")"; T=$(printf %05.2f $1); B="/c/Program Files/Blender Foundation/Blender 5.3/blender.exe"; F=
"$B" -b --factory-startup -P scene.py -- --t $1 --res $2 --spp $3 --exr --out out/a_{t}.png 2>&1 | grep -aE "Error|line [0-9]|RENDER|BUILD"
if [ -n "$4" ]; then "$B" -b --factory-startup -P scene.py -- --t $4 --res 640x360 --spp 16 --exr --out out/base_{t}.png 2>&1 | grep -aE "Error|line [0-9]"; F="$(ls out/base_*.npz) out/x"; fi
for S in ink:b gold:g; do OMP_NUM_THREADS=7 python -W ignore look_b.py ${S%:*} ${F:+$F${S#*:}.png} out/a_$T.npz out/${S#*:}_$T.png & done; wait
