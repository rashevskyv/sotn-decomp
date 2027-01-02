#!/usr/bin/env bash
# Build sotn-datamaker and its Linux helpers (x86_64) and package them
# into one tar.gz with the same licence files as the Windows zip (no game data).
# The Linux twin of build_win_zip.sh.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$REPO_ROOT"

VERSION="$(sed -n 's/^set(SOTN_VERSION "\([^"]*\)")/\1/p' CMakeLists.txt | head -n1)"
if [ -z "$VERSION" ]; then
    echo "ERROR: could not read SOTN_VERSION from CMakeLists.txt" >&2
    exit 1
fi

OUT_TAR="${1:-$REPO_ROOT/out/sotn-reborn-datamaker-${VERSION}-linux-x86_64.tar.gz}"
case "$OUT_TAR" in
    /*) ;;
    *) OUT_TAR="$REPO_ROOT/$OUT_TAR" ;;
esac

export PATH="/usr/lib/go-1.24/bin:$HOME/.cargo/bin:$PATH"

for tool in go cargo g++ gcc strip cmake ninja make strings sha256sum tar readelf objdump; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "ERROR: missing required build tool: $tool" >&2
        exit 1
    fi
done

TMP_ROOT="$(mktemp -d)"
trap 'rm -rf "$TMP_ROOT"' EXIT

PKG_NAME="sotn-reborn-datamaker-${VERSION}-linux-x86_64"
STAGE_DIR="$TMP_ROOT/$PKG_NAME"
mkdir -p "$STAGE_DIR" "$(dirname "$OUT_TAR")"

echo "==> Building sotn-datamaker (PortVersion=$VERSION)"
(
    cd "$REPO_ROOT/tools/datamaker"
    GOOS=linux GOARCH=amd64 CGO_ENABLED=0 \
        go build -trimpath -ldflags="-s -w -X main.PortVersion=${VERSION}" \
        -o "$STAGE_DIR/sotn-datamaker" .
)

# licences of the Go modules linked into sotn-datamaker (the disc format readers)
(
    cd "$REPO_ROOT/tools/datamaker"
    GOOS=linux GOARCH=amd64 go list -deps -f '{{with .Module}}{{.Dir}}{{end}}' . | sort -u |
        while read -r dir; do
            for f in "$dir"/LICENSE* "$dir"/UNLICENSE* "$dir"/COPYING*; do
                if [ -f "$f" ]; then echo "=== ${dir##*/mod/}"; cat "$f"; fi
            done
        done > "$STAGE_DIR/licenses_sotn-datamaker.txt"
)

echo "==> Building saturn-assets (Rust, x86_64-unknown-linux-gnu)"
# no home folder paths of this PC in the binary
RUSTFLAGS="--remap-path-prefix=$HOME=/build" cargo build --release --target x86_64-unknown-linux-gnu \
    --target-dir "$TMP_ROOT/cargo-target" \
    --manifest-path "$REPO_ROOT/tools/saturn/assets/Cargo.toml" -j 4
cp "$TMP_ROOT/cargo-target/x86_64-unknown-linux-gnu/release/saturn-assets" "$STAGE_DIR/saturn-assets"
strip "$STAGE_DIR/saturn-assets"

echo "==> Building saturn-sfx (C++20, static libstdc++)"
cmake -S "$REPO_ROOT/tools/saturn/sound-player" -B "$TMP_ROOT/sfx-build" -G Ninja \
    -DCMAKE_CXX_FLAGS="-static-libgcc -static-libstdc++" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_DISABLE_FIND_PACKAGE_SDL3=ON \
    -DBUILD_TESTING=OFF
cmake --build "$TMP_ROOT/sfx-build" --target saturn-sfx -j 4
cp "$TMP_ROOT/sfx-build/saturn-sfx" "$STAGE_DIR/saturn-sfx"
strip "$STAGE_DIR/saturn-sfx"

echo "==> Spanish: sotn-assets, spanish.zip and a private Python"
(
    cd "$REPO_ROOT/tools/sotn-assets"
    GOOS=linux GOARCH=amd64 CGO_ENABLED=0 go build -p 4 -trimpath -ldflags="-s -w" -o "$STAGE_DIR/sotn-assets" .
    GOOS=linux GOARCH=amd64 go list -deps -f '{{with .Module}}{{.Dir}}{{end}}' . | sort -u |
        while read -r dir; do
            for f in "$dir"/LICENSE*; do
                if [ -f "$f" ]; then echo "=== ${dir##*/mod/}"; cat "$f"; fi
            done
        done > "$STAGE_DIR/licenses_sotn-assets.txt"
)
bash "$REPO_ROOT/tools/datamaker/spanish_bundle.sh" "$STAGE_DIR/spanish.zip"
bash "$REPO_ROOT/tools/datamaker/linux_python.sh" "$STAGE_DIR"

echo "==> Preparing minimal static LGPLv2.1 ffmpeg (ATRAC3+ voices, XMA2 music)"
FFMPEG_CACHE_DIR="${XDG_CACHE_HOME:-$HOME/.cache}/sotn-datamaker"
FFMPEG_TAR="$FFMPEG_CACHE_DIR/ffmpeg-7.1.1.tar.xz"
FFMPEG_SHA256="733984395e0dbbe5c046abda2dc49a5544e7e0e1e2366bba849222ae9e3a03b1"
FFMPEG_CFG=(
    --arch=x86_64
    --enable-static --disable-shared
    --extra-ldflags="-static-libgcc"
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
FFMPEG_BIN_CACHE="$FFMPEG_CACHE_DIR/ffmpeg-7.1.1-linux-x86_64-${CFG_TAG}"
FFMPEG_LGPL_CACHE="$FFMPEG_CACHE_DIR/ffmpeg-7.1.1-COPYING.LGPLv2.1"

if [ ! -f "$FFMPEG_TAR" ] && { [ ! -f "$FFMPEG_BIN_CACHE" ] || [ ! -f "$FFMPEG_LGPL_CACHE" ]; }; then
    mkdir -p "$FFMPEG_CACHE_DIR"
    if ! command -v curl >/dev/null 2>&1; then
        echo "ERROR: curl is needed to download the FFmpeg source (no cache)" >&2
        exit 1
    fi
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

if [ ! -f "$FFMPEG_BIN_CACHE" ]; then
    mkdir -p "$FFMPEG_CACHE_DIR" "$TMP_ROOT/ffmpeg-src" "$TMP_ROOT/ffmpeg-build"
    tar -xf "$FFMPEG_TAR" -C "$TMP_ROOT/ffmpeg-src" --strip-components=1
    (
        cd "$TMP_ROOT/ffmpeg-build"
        "$TMP_ROOT/ffmpeg-src/configure" "${FFMPEG_CFG[@]}"
        make -j 4 ffmpeg
        strip ffmpeg
    )
    cp "$TMP_ROOT/ffmpeg-build/ffmpeg" "$FFMPEG_BIN_CACHE"
fi

cp "$FFMPEG_BIN_CACHE" "$STAGE_DIR/ffmpeg"
strings "$STAGE_DIR/ffmpeg" > "$TMP_ROOT/ffmpeg_strings.txt"
if grep -qE -- '--enable-gpl|--enable-nonfree|GPL version 3' "$TMP_ROOT/ffmpeg_strings.txt"; then
    echo "ERROR: ffmpeg was built with GPL/nonfree options; refusing to pack" >&2
    exit 1
fi
if ! grep -q 'LGPL version 2.1' "$TMP_ROOT/ffmpeg_strings.txt"; then
    echo "ERROR: could not verify LGPL version 2.1 in ffmpeg; refusing to pack" >&2
    exit 1
fi

# Only system libraries that every x86_64 glibc Linux has may be NEEDED.
ALLOWED_LIBS="libc.so.6 libm.so.6 libpthread.so.0 libdl.so.2 ld-linux-x86-64.so.2 libgcc_s.so.1"
for bin in ffmpeg saturn-sfx saturn-assets; do
    for lib in $(readelf -d "$STAGE_DIR/$bin" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p'); do
        case " $ALLOWED_LIBS " in
            *" $lib "*) ;;
            *) echo "ERROR: $bin needs $lib (not a base system library); refusing to pack" >&2
               exit 1 ;;
        esac
    done
    glibc="$(objdump -T "$STAGE_DIR/$bin" | sed -n 's/.*GLIBC_\([0-9.]*\).*/\1/p' | sort -uV | tail -n1)"
    echo "    $bin needs glibc ${glibc:-none}"
done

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
chmod 755 "$STAGE_DIR/sotn-datamaker" "$STAGE_DIR/saturn-assets" "$STAGE_DIR/saturn-sfx" "$STAGE_DIR/ffmpeg"

for f in "$STAGE_DIR"/*; do
    case "${f,,}" in
        *.bin|*.cue|*.iso|*.cso|*.pcm|*.wav|*.xa|*.at3|*.str|*.vb|*.vh|*.seq|*.json|*manifest_voice*)
            echo "REFUSING to pack game data or voice manifest: $f" >&2
            exit 1 ;;
    esac
done

echo "==> Packaging $OUT_TAR"
tar -C "$TMP_ROOT" --owner=0 --group=0 --sort=name -czf "$OUT_TAR.tmp" "$PKG_NAME"
mv "$OUT_TAR.tmp" "$OUT_TAR"
tar -tzvf "$OUT_TAR"
ls -lh "$OUT_TAR"
