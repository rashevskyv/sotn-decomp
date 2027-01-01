# bash clip.sh NAME FROM TO : short test clip in three looks. clip/NAME_{real,ink,gold}.mp4
# realism 30 frames a second; drawings 7.5 a second (one drawing for two movie frames, like hand animation "on twos")
cd "$(dirname "$0")"; N=$1; B="/c/Program Files/Blender Foundation/Blender 5.3/blender.exe"; mkdir -p clip/$N
list() { python -c "import sys;a,b,f=map(float,sys.argv[1:]);print(','.join(f'{a+i/f:.4f}' for i in range(round((b-a)*f))))" $2 $3 $1; }
run() { "$B" -b --factory-startup -P scene.py -- --t $1 --res 1280x720 --spp $2 --out $3 $4 2>&1 | grep -aE "Error|line [0-9]|BUILD"; }
[ -f clip/$N/p_done ] || { run "$(list 7.5 $2 $3)" 40 "clip/$N/p_{t}.png" --exr; touch clip/$N/p_done; }
# 3 programs with 4 threads each: more programs fill the memory. Each one paints the first drawing too, it sets the light levels
draw() { for k in 0 1 2; do set --; i=0
  for f in clip/$N/p_*.npz; do t=${f##*p_}; t=${t%.npz}
    if [ $i = 0 ]; then set -- $f clip/$N/x_$S$k.png; fi
    if [ $((i % 3)) = $k ]; then set -- "$@" $f clip/$N/${S}_$t.png; fi; i=$((i+1)); done
  OMP_NUM_THREADS=4 python -W ignore look_b.py $S "$@" > clip/$N/$S$k.log 2>&1 & done; wait; }
[ -f clip/$N/a_done ] || { run "$(list 30 $2 $3)" 40 "clip/$N/a_{t}.png"; touch clip/$N/a_done; }
until mkdir clip/draw_lock 2>/dev/null; do sleep 3; done; trap "rmdir clip/draw_lock" EXIT      # one clip draws at a time, memory is small
S=ink draw; S=gold draw
pack() { cat clip/$N/$1_*.png | ffmpeg -v error -y -f image2pipe -framerate $2 -i - -r 30 $4 -c:v libx264 -crf 16 -preset slow -pix_fmt yuv420p -movflags +faststart clip/${N}_$3.mp4; }
pack a 30 real "-vf noise=c0s=5:c0f=t"; pack ink 7.5 ink; pack gold 7.5 gold; ls -la clip/*.mp4
