#!/bin/bash
# [STEP=4] bash final.sh "SHOTS" [T1,T2]   the final frames 1920x1080, 24 a second, to frames/final. It can be stopped and started again. With times: only these moments. STEP=4: every fourth frame.
cd "$(dirname "$0")"; export FINAL=1
for s in $1; do case $s in
  under) o="--spp 64 --noise .1 --blur";;                    # shards and stones carry their speed
  lakeA|lakeT|end|orbit|towers) o="--spp 64 --noise .1";;      # .05 and 128 take twice the time and look the same; edit.py blurs the movement of orbit and towers
  inverted) o="--spp 128 --noise .05 --blur";;                # the camera turns
  vortex) o="--spp 16 --blur";;                               # a cloud made of volume
  *) o="--spp 128 --noise .05";; esac
  mkdir -p frames/final/$s
  if [ -n "$2" ]; then bash r.sh $s "$2" "frames/final/$s/{n}.png" --skip --res 1920x1080 $o; else bash movie.sh frames/final ${STEP:-1} $s --res 1920x1080 $o; fi
done
