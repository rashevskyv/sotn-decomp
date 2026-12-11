#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-or-later
# The PSP Maria boss's gen/*.h headers for the PC build (her sprite sheet,
# animal art, palettes, blueprints, the four scene scripts): the cen.bin entry
# of config/assets.pspeu.yaml, written to <out>/st/cen/gen instead of assets/
# and src/. The boss sources include "../cen/gen/<name>.h": the build adds
# <out>/st/cen to their include path. Nothing goes into git.
# Run from the repo root. Usage: cen_psp_gen.sh <sotn-assets> <out dir>
set -e
sa=$1
out=$2
mkdir -p "$out/st/cen" "$out/assets"
# sotn-assets reads the enums from <src_path>/<asset dir name>.h; the PSP
# enums of cen.h are under TARGET_PSP
{
    echo "#define TARGET_PSP 1"
    echo "#define TARGET TARGET_PSP"
    echo "#include \"$PWD/src/st/cen/cen.h\""
} > "$out/st/cen/cen.h"
{
    echo "version: pspeu"
    echo "files:"
    awk -v out="$out" '
        { sub(/\r$/, "") } # a CRLF checkout
        /^  - target:/ { on = ($0 ~ /PSPBIN\/cen\.bin$/) }
        on {
            sub("asset_path: assets/st/cen", "asset_path: " out "/assets/cen")
            sub("src_path: src/st/cen", "src_path: " out "/st/cen")
            print
        }' config/assets.pspeu.yaml
} > "$out/cen.yaml"
"$sa" extract-assets "$out/cen.yaml"
"$sa" build-assets "$out/cen.yaml"
