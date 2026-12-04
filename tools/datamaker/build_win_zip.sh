#!/usr/bin/env bash
# Cross-compile sotn-datamaker and its Saturn Windows helpers in WSL
# and package them into one standalone Windows 10/11 zip (no game data).
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$REPO_ROOT"

VERSION="$(sed -n 's/^set(SOTN_VERSION "\([^"]*\)")/\1/p' CMakeLists.txt | head -n1)"
if [ -z "$VERSION" ]; then
    VERSION="0.8.222"
fi

OUT_ZIP="${1:-$REPO_ROOT/out/sotn-datamaker-${VERSION}-win64.zip}"
case "$OUT_ZIP" in
    /*) ;;
    *) OUT_ZIP="$REPO_ROOT/$OUT_ZIP" ;;
esac

export PATH="/usr/lib/go-1.24/bin:$HOME/.cargo/bin:$PATH"

for tool in go cargo x86_64-w64-mingw32-g++ x86_64-w64-mingw32-windres cmake ninja python3; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "ERROR: missing required build tool: $tool" >&2
        exit 1
    fi
done

TMP_ROOT="$(mktemp -d)"
cleanup() {
    rm -rf "$TMP_ROOT" "$REPO_ROOT/tools/datamaker/rsrc_windows_amd64.syso"
}
trap cleanup EXIT

PKG_NAME="sotn-datamaker-${VERSION}-win64"
STAGE_DIR="$TMP_ROOT/$PKG_NAME"
mkdir -p "$STAGE_DIR" "$(dirname "$OUT_ZIP")"

echo "==> Building Windows manifest resource + sotn-datamaker.exe"
x86_64-w64-mingw32-windres \
    -i "$REPO_ROOT/tools/datamaker/datamaker.rc" \
    -o "$REPO_ROOT/tools/datamaker/rsrc_windows_amd64.syso" \
    -O coff
(
    cd "$REPO_ROOT/tools/datamaker"
    GOOS=windows GOARCH=amd64 CGO_ENABLED=0 \
        go build -ldflags="-H windowsgui -s -w" -o "$STAGE_DIR/sotn-datamaker.exe" .
)
rm -f "$REPO_ROOT/tools/datamaker/rsrc_windows_amd64.syso"

echo "==> Building saturn-assets.exe (Rust -> x86_64-pc-windows-gnu)"
cargo build --release --target x86_64-pc-windows-gnu \
    --target-dir "$TMP_ROOT/cargo-target" \
    --manifest-path "$REPO_ROOT/tools/saturn/assets/Cargo.toml" -j 4
cp "$TMP_ROOT/cargo-target/x86_64-pc-windows-gnu/release/saturn-assets.exe" "$STAGE_DIR/saturn-assets.exe"

echo "==> Building saturn-sfx.exe (C++20 -> MinGW-w64 static)"
mkdir -p "$TMP_ROOT/mingw-compat"
echo '#include <windows.h>' > "$TMP_ROOT/mingw-compat/Windows.h"
cmake -S "$REPO_ROOT/tools/saturn/sound-player" -B "$TMP_ROOT/sfx-build" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$REPO_ROOT/tools/psyz/psyz/cmake/windows-x86_64.cmake" \
    -DCMAKE_CXX_FLAGS="-isystem $TMP_ROOT/mingw-compat -static -static-libgcc -static-libstdc++" \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_TESTING=OFF
cmake --build "$TMP_ROOT/sfx-build" --target saturn-sfx -j 4
cp "$TMP_ROOT/sfx-build/saturn-sfx.exe" "$STAGE_DIR/saturn-sfx.exe"

cp "$REPO_ROOT/docs/DATAMAKER.md" "$STAGE_DIR/DATAMAKER.md"
cp "$REPO_ROOT/docs/DATAMAKER.uk.md" "$STAGE_DIR/DATAMAKER.uk.md"

echo "==> Packaging $OUT_ZIP"
python3 - "$STAGE_DIR" "$OUT_ZIP" << 'PY'
import os, sys, zipfile

stage_dir, out_zip = sys.argv[1], sys.argv[2]
root_parent = os.path.dirname(stage_dir)
banned_ext = (".bin", ".cue", ".iso", ".cso", ".pcm", ".wav", ".xa", ".at3", ".str", ".vb", ".vh", ".seq")
tmp_zip = out_zip + ".tmp"
with zipfile.ZipFile(tmp_zip, "w", compression=zipfile.ZIP_DEFLATED) as zf:
    for base, _, files in sorted(os.walk(stage_dir)):
        for fn in sorted(files):
            if fn.lower().endswith(banned_ext):
                raise SystemExit(f"REFUSING to pack game data file: {fn}")
            full = os.path.join(base, fn)
            arc = os.path.relpath(full, root_parent).replace("\\", "/")
            zf.write(full, arc)
os.replace(tmp_zip, out_zip)
PY

echo "==> Zip contents:"
python3 -m zipfile -l "$OUT_ZIP"
ls -lh "$OUT_ZIP"
