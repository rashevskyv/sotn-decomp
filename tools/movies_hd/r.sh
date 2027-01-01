#!/bin/bash
# bash r.sh SHOT T1,T2 OUT_{t}.png [more scene.py options]   one render through scene.py; at most two Blender programs run at once
cd "$(dirname "$0")"; s=
while [ -z "$s" ]; do for i in 1 2; do if mkdir "tmp/slot$i" 2>/dev/null; then s="tmp/slot$i"; break; fi; done
  [ -z "$s" ] && { find tmp -maxdepth 1 -name 'slot*' -mmin +12 -exec rmdir {} \; ; sleep 2; }; done
trap 'rmdir "$s" 2>/dev/null' EXIT
shot=$1; t=$2; out=$3; shift 3
( while [ -d "$s" ] && kill -0 $$ 2>/dev/null; do touch -c "$s" 2>/dev/null; sleep 60; done ) > /dev/null 2>&1 &      # keeps the slot fresh in a long render
"/c/Program Files/Blender Foundation/Blender 5.3/blender.exe" -b --factory-startup -P scene.py -- --shot "$shot" --t "$t" --out "$out" "$@" < /dev/null 2>&1 | grep -aE "Error|error|Traceback|line [0-9]+|BUILD|RENDER|^NOTE"
