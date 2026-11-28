#!/usr/bin/env bash
# Run the PS1 US checksum check from a worktree root.
# It links the US disc data, copies the PSX compiler when needed,
# builds PS1 US, verifies config/check.us.sha, and prints a summary.
# Usage: tools/pc/check_us.sh [--clean]
#   --clean  remove build/us after the check.

set -euo pipefail

clean=0
case "${1:-}" in
    "") clean=0 ;;
    --clean) clean=1 ;;
    *)
        echo "usage: tools/pc/check_us.sh [--clean]" >&2
        exit 2
        ;;
esac

if [ ! -f config/check.us.sha ]; then
    echo "ERROR: run this script from the worktree root." >&2
    exit 2
fi

export PATH="/usr/lib/go-1.24/bin:$HOME/.cargo/bin:$PATH"
unset SKIP_CHECK FORCE_SYMBOLS SOTN_PROGRESS_REPORT

if [ ! -e disks/us ] && [ ! -L disks/us ]; then
    ln -s "$HOME/sotn/sotn-decomp/disks/us" disks/us
fi

if [ ! -f bin/cc1-psx-26 ]; then
    source_wt=""
    while IFS= read -r line; do
        case "$line" in
            worktree\ *)
                candidate=${line#worktree }
                if [ -f "$candidate/bin/cc1-psx-26" ] && [ -f "$candidate/bin/cc1-psx-26.tar.gz.sha256" ]; then
                    source_wt=$candidate
                    break
                fi
                ;;
        esac
    done < <(git worktree list --porcelain)
    if [ -z "$source_wt" ]; then
        echo "ERROR: no worktree has bin/cc1-psx-26." >&2
        exit 2
    fi
    echo "Compiler source: $source_wt/bin/cc1-psx-26"
    cmp "$source_wt/bin/cc1-psx-26.tar.gz.sha256" bin/cc1-psx-26.tar.gz.sha256
    cp -p "$source_wt/bin/cc1-psx-26" "$source_wt/bin/cc1-psx-26.tag" bin/
fi

cargo build --locked --release --manifest-path tools/sotn_str/Cargo.toml
make VERSION=us extract
make VERSION=us build

set +e
sha_output=$(sha1sum -c config/check.us.sha 2>&1)
sha_rc=$?
set -e
printf '%s\n' "$sha_output"

ok=$(printf '%s\n' "$sha_output" | awk '/: OK$/ {n++} END {print n+0}')
fail=$(printf '%s\n' "$sha_output" | awk '/FAILED/ {n++} END {print n+0}')
echo "PS1 US: $ok OK, $fail FAIL"

if [ "$clean" -eq 1 ]; then
    rm -rf build/us
fi

if [ "$fail" -eq 0 ] && [ "$sha_rc" -eq 0 ]; then
    exit 0
fi
exit 1
