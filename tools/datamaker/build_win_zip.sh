#!/usr/bin/env bash
# Cross-compile sotn-datamaker and its Windows helpers in WSL
# and package them into one standalone Windows 10/11 zip (no game data).
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$REPO_ROOT"

VERSION="$(sed -n 's/^set(SOTN_VERSION "\([^"]*\)")/\1/p' CMakeLists.txt | head -n1)"
if [ -z "$VERSION" ]; then
    echo "ERROR: could not read SOTN_VERSION from CMakeLists.txt" >&2
    exit 1
fi

OUT_ZIP="${1:-$REPO_ROOT/out/sotn-reborn-datamaker-${VERSION}-win64.zip}"
case "$OUT_ZIP" in
    /*) ;;
    *) OUT_ZIP="$REPO_ROOT/$OUT_ZIP" ;;
esac

export PATH="/usr/lib/go-1.24/bin:$HOME/.cargo/bin:$PATH"

for tool in go cargo x86_64-w64-mingw32-g++ x86_64-w64-mingw32-gcc x86_64-w64-mingw32-windres x86_64-w64-mingw32-strip cmake ninja make python3 strings sha256sum tar; do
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

PKG_NAME="sotn-reborn-datamaker-${VERSION}-win64"
STAGE_DIR="$TMP_ROOT/$PKG_NAME"
mkdir -p "$STAGE_DIR" "$(dirname "$OUT_ZIP")"

echo "==> Building Windows manifest resource + sotn-datamaker.exe (PortVersion=$VERSION)"
x86_64-w64-mingw32-windres \
    -i "$REPO_ROOT/tools/datamaker/datamaker.rc" \
    -o "$REPO_ROOT/tools/datamaker/rsrc_windows_amd64.syso" \
    -O coff
(
    cd "$REPO_ROOT/tools/datamaker"
    GOOS=windows GOARCH=amd64 CGO_ENABLED=0 \
        go build -trimpath -ldflags="-H windowsgui -s -w -X main.PortVersion=${VERSION}" \
        -o "$STAGE_DIR/sotn-datamaker.exe" .
)
rm -f "$REPO_ROOT/tools/datamaker/rsrc_windows_amd64.syso"

# licences of the Go modules linked into sotn-datamaker (the disc format readers)
(
    cd "$REPO_ROOT/tools/datamaker"
    GOOS=windows GOARCH=amd64 go list -deps -f '{{with .Module}}{{.Dir}}{{end}}' . | sort -u |
        while read -r dir; do
            for f in "$dir"/LICENSE* "$dir"/UNLICENSE* "$dir"/COPYING*; do
                if [ -f "$f" ]; then echo "=== ${dir##*/mod/}"; cat "$f"; fi
            done
        done > "$STAGE_DIR/licenses_sotn-datamaker.txt"
)

echo "==> Building saturn-assets.exe (Rust -> x86_64-pc-windows-gnu)"
# no home folder paths of this PC in the binary
RUSTFLAGS="--remap-path-prefix=$HOME=/build" cargo build --release --target x86_64-pc-windows-gnu \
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

echo "==> Spanish: sotn-assets.exe, spanish.zip and es-python.exe"
(
    cd "$REPO_ROOT/tools/sotn-assets"
    GOOS=windows GOARCH=amd64 CGO_ENABLED=0 go build -p 4 -trimpath -ldflags="-s -w" -o "$STAGE_DIR/sotn-assets.exe" .
    GOOS=windows GOARCH=amd64 go list -deps -f '{{with .Module}}{{.Dir}}{{end}}' . | sort -u |
        while read -r dir; do
            for f in "$dir"/LICENSE*; do
                if [ -f "$f" ]; then echo "=== ${dir##*/mod/}"; cat "$f"; fi
            done
        done > "$STAGE_DIR/licenses_sotn-assets.txt"
)
bash "$REPO_ROOT/tools/datamaker/spanish_bundle.sh" "$STAGE_DIR/spanish.zip"
# PyInstaller cannot cross-compile: it runs in the Windows Python of this PC (WSL interop)
WINPYTHON="${WINPYTHON:-python.exe}"
if ! "$WINPYTHON" -c 'import PyInstaller, PIL, yaml, numpy' >/dev/null 2>&1; then
    echo "ERROR: es-python.exe needs a Windows Python with PyInstaller, Pillow, PyYAML and NumPy (set WINPYTHON)" >&2
    exit 1
fi
WIN_TEMP="$(wslpath "$("$WINPYTHON" -c 'import tempfile; print(tempfile.gettempdir())' | tr -d '\r')")"
PYI_DIR="$(mktemp -d -p "$WIN_TEMP" sotn-pyi-XXXXXX)"
trap 'cleanup; rm -rf "$PYI_DIR"' EXIT
cp "$REPO_ROOT/tools/datamaker/es_python.py" "$PYI_DIR/"
(
    cd "$PYI_DIR"
    "$WINPYTHON" -m PyInstaller --onefile --console --name es-python --python-option "X utf8" \
        --exclude-module tkinter --exclude-module _ssl \
        --distpath dist --workpath work --specpath . --log-level WARN es_python.py
)
cp "$PYI_DIR/dist/es-python.exe" "$STAGE_DIR/es-python.exe"
# Pillow shapes text (old-style digits) with raqm, which loads FriBidi at run time;
# the wheel has none. It goes next to es-python.exe (LGPL, a file of its own).
FRIBIDI_DLL="${FRIBIDI_DLL:-$("$WINPYTHON" -c 'import ctypes.util as u
print(next(filter(None, map(u.find_library, ("fribidi.dll", "fribidi-0.dll", "libfribidi-0.dll"))), ""))' | tr -d '\r')}"
if [ -z "$FRIBIDI_DLL" ]; then
    echo "ERROR: no FriBidi DLL on the Windows PATH (set FRIBIDI_DLL, for example from Tesseract-OCR)" >&2
    exit 1
fi
cp "$(wslpath "$FRIBIDI_DLL")" "$STAGE_DIR/libfribidi-0.dll"
# THIRD_PARTY.txt names this version and its source
if ! strings "$STAGE_DIR/libfribidi-0.dll" | grep -Fx '(GNU FriBidi) 1.0.16' >/dev/null; then
    echo "ERROR: $FRIBIDI_DLL is not GNU FriBidi 1.0.16; update THIRD_PARTY.txt for its version" >&2
    exit 1
fi
# the licences of what es-python.exe carries, from that same Python
mkdir -p "$STAGE_DIR/licenses"
"$WINPYTHON" - "$(wslpath -w "$STAGE_DIR/licenses")" << 'PY'
import importlib.metadata as md, os, shutil, sys

out = sys.argv[1]
shutil.copy(os.path.join(sys.base_prefix, "LICENSE.txt"), os.path.join(out, "Python.txt"))
for name in ("pillow", "PyYAML", "numpy", "pyinstaller"):
    found = [f for f in md.files(name) if os.path.basename(str(f)).upper().startswith(("LICENSE", "COPYING"))]
    assert found, "no licence file for " + name
    with open(os.path.join(out, name + ".txt"), "wb") as o:
        o.write(b"\n\n".join(f.locate().read_bytes() for f in found))
PY

echo "==> Preparing minimal static LGPLv2.1 ffmpeg.exe (ATRAC3+ voices, XMA2 music)"
FFMPEG_CACHE_DIR="${XDG_CACHE_HOME:-$HOME/.cache}/sotn-datamaker"
FFMPEG_TAR="$FFMPEG_CACHE_DIR/ffmpeg-7.1.1.tar.xz"
FFMPEG_SHA256="733984395e0dbbe5c046abda2dc49a5544e7e0e1e2366bba849222ae9e3a03b1"
FFMPEG_CFG=(
    --arch=x86_64
    --target-os=mingw32
    --cross-prefix=x86_64-w64-mingw32-
    --enable-static --disable-shared
    --extra-ldflags="-static -static-libgcc"
    --disable-everything
    --disable-programs --enable-ffmpeg
    --disable-doc --disable-autodetect --disable-x86asm
    --disable-network --disable-bsfs --disable-hwaccels
    --enable-small
    --enable-protocol=file
    --enable-demuxer=wav
    --enable-decoder=atrac3p,atrac3,pcm_s16le,xma2
    --enable-filter=aresample,volume,aformat
    --enable-encoder=pcm_s16le,flac
    --enable-muxer=pcm_s16le,flac
)
CFG_TAG="$(printf '%s\n' "${FFMPEG_CFG[@]}" | sha256sum | awk '{print substr($1,1,12)}')"
FFMPEG_EXE_CACHE="$FFMPEG_CACHE_DIR/ffmpeg-7.1.1-win64-${CFG_TAG}.exe"
FFMPEG_LGPL_CACHE="$FFMPEG_CACHE_DIR/ffmpeg-7.1.1-COPYING.LGPLv2.1"

if [ ! -f "$FFMPEG_TAR" ] && { [ ! -f "$FFMPEG_EXE_CACHE" ] || [ ! -f "$FFMPEG_LGPL_CACHE" ]; }; then
    mkdir -p "$FFMPEG_CACHE_DIR"
    curl -fsSL "https://ffmpeg.org/releases/ffmpeg-7.1.1.tar.xz" -o "$FFMPEG_TAR"
fi
if [ -f "$FFMPEG_TAR" ]; then
    echo "${FFMPEG_SHA256}  ${FFMPEG_TAR}" | sha256sum -c -
fi

if [ ! -f "$FFMPEG_LGPL_CACHE" ]; then
    mkdir -p "$FFMPEG_CACHE_DIR" "$TMP_ROOT/ff_lic"
    tar -xf "$FFMPEG_TAR" -C "$TMP_ROOT/ff_lic" ffmpeg-7.1.1/COPYING.LGPLv2.1
    cp "$TMP_ROOT/ff_lic/ffmpeg-7.1.1/COPYING.LGPLv2.1" "$FFMPEG_LGPL_CACHE"
fi

if [ ! -f "$FFMPEG_EXE_CACHE" ]; then
    mkdir -p "$FFMPEG_CACHE_DIR" "$TMP_ROOT/ffmpeg-src" "$TMP_ROOT/ffmpeg-build"
    tar -xf "$FFMPEG_TAR" -C "$TMP_ROOT/ffmpeg-src" --strip-components=1
    (
        cd "$TMP_ROOT/ffmpeg-build"
        "$TMP_ROOT/ffmpeg-src/configure" "${FFMPEG_CFG[@]}"
        make -j 4 ffmpeg.exe
        x86_64-w64-mingw32-strip ffmpeg.exe
    )
    cp "$TMP_ROOT/ffmpeg-build/ffmpeg.exe" "$FFMPEG_EXE_CACHE"
fi

cp "$FFMPEG_EXE_CACHE" "$STAGE_DIR/ffmpeg.exe"
strings "$STAGE_DIR/ffmpeg.exe" > "$TMP_ROOT/ffmpeg_strings.txt"
if grep -qE -- '--enable-gpl|--enable-nonfree|GPL version 3' "$TMP_ROOT/ffmpeg_strings.txt"; then
    echo "ERROR: ffmpeg.exe was built with GPL/nonfree options; refusing to pack" >&2
    exit 1
fi
if ! grep -q 'LGPL version 2.1' "$TMP_ROOT/ffmpeg_strings.txt"; then
    echo "ERROR: could not verify LGPL version 2.1 in ffmpeg.exe; refusing to pack" >&2
    exit 1
fi

cp "$REPO_ROOT/LICENSE" "$STAGE_DIR/LICENSE"
cp "$FFMPEG_LGPL_CACHE" "$STAGE_DIR/COPYING.LGPLv2.1"
if [ ! -f "$REPO_ROOT/tools/saturn/sound-player/ymir/LICENSE" ]; then
    echo "ERROR: missing Ymir COPYING.GPLv3 license at $REPO_ROOT/tools/saturn/sound-player/ymir/LICENSE" >&2
    exit 1
fi
cp "$REPO_ROOT/tools/saturn/sound-player/ymir/LICENSE" "$STAGE_DIR/COPYING.GPLv3"
cp "$REPO_ROOT/tools/datamaker/THIRD_PARTY.txt" "$STAGE_DIR/THIRD_PARTY.txt"
cp "$REPO_ROOT/docs/DATAMAKER.md" "$STAGE_DIR/DATAMAKER.md"
cp "$REPO_ROOT/docs/DATAMAKER.uk.md" "$STAGE_DIR/DATAMAKER.uk.md"

echo "==> Packaging $OUT_ZIP"
python3 - "$STAGE_DIR" "$OUT_ZIP" << 'PY'
import os, sys, zipfile

stage_dir, out_zip = sys.argv[1], sys.argv[2]
root_parent = os.path.dirname(stage_dir)
banned_ext = (".bin", ".cue", ".iso", ".cso", ".pcm", ".wav", ".ogg", ".xa", ".at3", ".str", ".vb", ".vh", ".seq", ".json")
tmp_zip = out_zip + ".tmp"
with zipfile.ZipFile(tmp_zip, "w", compression=zipfile.ZIP_DEFLATED) as zf:
    for base, _, files in sorted(os.walk(stage_dir)):
        for fn in sorted(files):
            if fn.lower().endswith(banned_ext) or "manifest_voice" in fn.lower():
                raise SystemExit(f"REFUSING to pack game data or voice manifest: {fn}")
            full = os.path.join(base, fn)
            arc = os.path.relpath(full, root_parent).replace("\\", "/")
            zf.write(full, arc)
os.replace(tmp_zip, out_zip)
PY

echo "==> Zip contents:"
python3 -m zipfile -l "$OUT_ZIP"
ls -lh "$OUT_ZIP"
