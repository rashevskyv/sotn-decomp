#!/bin/bash
# look development with a scene that stays in memory (builds once, about a minute).
# start:  bash live.sh start BOX SHOT T        send:  bash live.sh send BOX < code.py   (shot_at(t, "out.png", (960,540), 48) renders)        end:  bash live.sh quit BOX
cd "$(dirname "$0")"; b="tmp/live_$2"
case $1 in
start) rm -rf "$b"; mkdir -p "$b"; LIVE="$(pwd -W)/$b" "/c/Program Files/Blender Foundation/Blender 5.3/blender.exe" -b --factory-startup -P scene.py -- --shot "$3" --t "$4" --out "$b/first.png" --res 960x540 --spp 32 "${@:5}" < /dev/null > "$b/log.txt" 2>&1 ;;
send) n=$(wc -l < "$b/log.txt"); rm -f "$b/done"; cat > "$b/new.py"; mv "$b/new.py" "$b/cmd.py"; while [ ! -e "$b/done" ]; do sleep .3; done; tail -n +$((n+1)) "$b/log.txt" | grep -avE "^(Fra|Time|Saved|$)|^[0-9:.]+ +render|Sample" | tail -30 ;;
quit) touch "$b/quit" ;;
esac
