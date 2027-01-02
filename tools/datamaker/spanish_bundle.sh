#!/usr/bin/env bash
# spanish_bundle.sh OUT.zip: the repository files that the Spanish tools, the
# castle map pictures (tools/castlemap) and the armour light (tools/armourlight) read; spanish.go unpacks them next to the
# player's disc files. Only files of the repository: no game data.
set -euo pipefail

OUT="$(realpath -m "$1")"
cd "$(dirname "$0")/../.."
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

# the one HD picture is the source of the low-res Game Over (es/gameover_lowres.py)
{
    git ls-files 'src/*.c' 'src/*.h' 'tools/lang/*' ':!tools/lang/textures/*' \
        build.py 'config/*' ':!config/saturn/*' tools/sotn_str/src/main.rs
    echo tools/lang/textures/es/gameover_es__640_0_128x240_8_ba7f2e46.png
    # by name: tar fails when one is missing (map_N.bin: room shapes, no game art)
    printf '%s\n' tools/castlemap/make.py tools/castlemap/fog_recipe.xz tools/castlemap/art/map_{1,2}.bin \
        tools/armourlight/make.py
} | tar -T - -cf - | tar -C "$TMP" -xf -
# in a submodule: not listed by git ls-files
mkdir -p "$TMP/tools/psyz/psyz/src/psyz"
cp tools/psyz/psyz/src/psyz/krom_font.h "$TMP/tools/psyz/psyz/src/psyz/"
# sotn-assets reads enums from these headers (include/, and <overlay>/<overlay>.h);
# the player has no cpp, so they go through it here (SOTN_CPP_DIR)
for h in include/game.h include/items.h $(git ls-files 'src/*.h' | awk -F/ '$NF == $(NF-1) ".h"'); do
    mkdir -p "$TMP/cpp/$(dirname "$h")"
    cpp -D_internal_version_us -lang-c -Iinclude -Iinclude/psxsdk -fno-builtin -undef -P \
        "$h" > "$TMP/cpp/$h" 2>/dev/null || rm "$TMP/cpp/$h"
done
if ! test -s "$TMP/cpp/include/game.h" || ! test -s "$TMP/cpp/include/items.h"; then
    echo "ERROR: cpp could not preprocess include/game.h and include/items.h (install cpp, the GCC preprocessor)" >&2
    exit 1
fi

python3 - "$TMP" "$OUT" << 'PY'
import os, sys, zipfile

root, out = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(out, "w", compression=zipfile.ZIP_DEFLATED) as zf:
    for base, dirs, files in os.walk(root):
        dirs.sort()
        for fn in sorted(files):
            full = os.path.join(base, fn)
            zf.write(full, os.path.relpath(full, root).replace("\\", "/"))
PY
