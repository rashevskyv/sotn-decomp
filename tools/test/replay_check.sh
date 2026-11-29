#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
set -eu

if [ "$#" -lt 2 ]; then
    echo "usage: $0 <sotn executable> <recordings directory> [game options]" >&2
    exit 2
fi

game=$(realpath -- "$1")
recordings=$(realpath -- "$2")
shift 2
if [ ! -x "$game" ] || [ ! -d "$recordings" ]; then
    echo "replay check needs an executable and a recordings directory" >&2
    exit 2
fi

log=$(mktemp)
trap 'rm -f -- "$log"' EXIT
cd -- "$(dirname -- "$game")"
status=0
count=0
for recording in "$recordings"/*; do
    [ -f "$recording" ] || continue
    name=${recording##*/}
    count=$((count + 1))
    if env -u WAYLAND_DISPLAY SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=x11 \
        timeout 600 xvfb-run -a -s '-screen 0 1280x720x24 -nolisten tcp' \
        "$game" "$@" --replay "$recording" --replay-check --replay-fast \
        >"$log" 2>&1 &&
        grep -q 'replay check passed:' "$log"; then
        printf 'PASS %s\n' "$name"
    else
        printf 'FAIL %s\n' "$name"
        tail -n 20 -- "$log"
        status=1
    fi
done

if [ "$count" -eq 0 ]; then
    echo "no recordings in $recordings" >&2
    exit 2
fi
exit "$status"
