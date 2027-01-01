#!/bin/bash
# bash storm_final.sh [SHOT...]   the storm frames of TYK at 1280x720 (the size of the final movie), to frames/tyk720/SHOT. It can be stopped and started again.
# Clouds first: python skysim.py tmp/skyclouds 0 212 (lakeT, pair); python eyewp.py tmp/vclouds 168 288, then python eyesim.py tmp/vclouds tmp/iclouds (vortex, inverted)
# Then the movie: python assemble.py frames/tyk720 tyk_720.mp4
cd "$(dirname "$0")"; export FINAL=1; o="--res 1280x720 --spp 64 --noise .1"
for s in ${@:-lakeT pair vortex inverted}; do
  case $s in lakeT) m=shore,cloudsky,bats;; pair) m=storm,cloudsky,bats;; vortex|inverted) m="storm,vsky --blur";; *) echo "no storm shot $s"; exit 2;; esac
  bash movie.sh frames/tyk720 1 $s $o --mods $m        # $m unquoted: --blur is an option of its own
  echo "$s: $(ls frames/tyk720/$s | wc -l) frames"
done
