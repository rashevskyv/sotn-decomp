#!/usr/bin/env bash
# Local release build. See tools/release/README.md for required inputs.
set -Eeuo pipefail
trap 'echo "Release stopped at line $LINENO. Fix the error and rerun the command to resume." >&2' ERR

fail() { echo "Release: $*" >&2; exit 1; }
require_file() { [[ -s $1 ]] || fail "missing or empty $1"; }

[[ $# == 1 ]] || fail "usage: $0 OUTPUT_DIRECTORY (outside Git)"
out=$(realpath -m -- "$1")
cd -- "$(dirname -- "$0")/../.."
root=$PWD
inside=$out
while [[ ! -d $inside ]]; do inside=$(dirname -- "$inside"); done
if [[ $out == "$root" || $out == "$root/"* ]] ||
    git -C "$inside" rev-parse --git-dir >/dev/null 2>&1; then
    fail "output must be outside Git: $out"
fi

export PATH="/usr/lib/go-1.24/bin:$HOME/.cargo/bin:$PATH"
export CARGO_BUILD_JOBS=4 CMAKE_BUILD_PARALLEL_LEVEL=4
export GOFLAGS="${GOFLAGS:-} -p=4"
for tool in cmake ninja python3 go cargo dkp flock zip tar sha256sum \
    x86_64-w64-mingw32-strip strip dkp-pacman pkg-config; do
    command -v "$tool" >/dev/null || fail "missing build tool: $tool"
done
: "${SOTN_ICON:?Set SOTN_ICON to the Windows .ico file}"
: "${SOTN_NRO_ICON:?Set SOTN_NRO_ICON to the Switch 256x256 JPEG}"
: "${SOTN_LANG_MEDIA:?Set SOTN_LANG_MEDIA to the folder containing ps1vram_uk.bin}"
: "${PSYZ_SDL_DIR:?Set PSYZ_SDL_DIR to the Switch SDL source folder}"
: "${DEVKITPRO:?Set DEVKITPRO to the devkitPro root}"
: "${SOTN_CHARSEL_ART:?Set SOTN_CHARSEL_ART to the folder of the select screen portraits}"
export SOTN_CHARSEL_ART
portlibs=$DEVKITPRO/portlibs/switch
psp=disks/pspeu/PSP_GAME/USRDIR/res/ps/PSPBIN
art=${SOTN_TITLEMENU_ART:-$root/disks/titlemenu}
for file in "$SOTN_ICON" "$SOTN_NRO_ICON" "$SOTN_LANG_MEDIA/ps1vram_uk.bin" \
    "$art"/gothic_font/{atlas.png,metrics.json} \
    "$art"/hd/{frame_big.png,arrow_up.png,arrow_down.png} \
    "$art"/{musichall_bg_hd.jpg,hd/musichall_panel.png} \
    "$art"/hd/{button_frame_small.png,button_frame_exit.png} \
    "$art"/hd/icon_{prev,stop,play,next,repeat,pause}.png \
    disks/text/{disc_text.json,textos_es_psp.json} \
    "$DEVKITPRO"/{cmake/Switch.cmake,libounce/cmake/Switch2.cmake} \
    "$PSYZ_SDL_DIR/CMakeLists.txt" tools/psyz/psyz/CMakeLists.txt \
    "$psp"/{maria.bin,cen.bin,dra.bin} \
    disks/us/ST/NP3/F_NP3.BIN disks/saturn/{STAGE_01.PRG,MARIA.PRG,MARIA.CHR,GAME.PRG,TITLE.PRG,TITLE.CHR,TITLE.MAP} \
    disks/saturn/{RICHTER2.PRG,RICHTER2.CHR,RIC_W2.CHR} \
    "$SOTN_CHARSEL_ART"/{alucard.webp,richter.webp,maria_psp.png,maria_psx.png} \
    "$portlibs"/lib/{libavcodec.a,libdav1d.a} \
    "$portlibs"/licenses/{switch-zlib,switch-bzip2}/LICENSE \
    "$DEVKITPRO"/libounce/licenses/{libnx-ISC,libounce-ISC,mimalloc-MIT}.txt \
    tools/psyz/psyz/src/platform/{screen_shaders.h,screen_shaders.GPL-3.txt} \
    tools/release/licenses/dav1d.txt \
    tools/castlemap/art/map_1.bin \
    src/weapon/gen/w_000_1.h src/dra/gen/g_saveIconPal.h \
    tools/saturn/sound-player/ymir/CMakeLists.txt LICENSE; do
    require_file "$file"
done
python3 - "$SOTN_ICON" "$SOTN_NRO_ICON" <<'PY'
import sys
from PIL import Image

with Image.open(sys.argv[1]) as icon:
    if icon.format != "ICO":
        sys.exit("Release: SOTN_ICON must be a Windows ICO")
with Image.open(sys.argv[2]) as icon:
    if icon.format != "JPEG" or icon.size != (256, 256):
        sys.exit("Release: SOTN_NRO_ICON must be a 256x256 JPEG")
    icon.verify()
PY
version=$(sed -n 's/^set(SOTN_VERSION "\([^"]*\)")/\1/p' CMakeLists.txt)
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || fail "invalid SOTN_VERSION"
df -h -- "$root" "$inside" "${TMPDIR:-/tmp}"

lock=${SOTN_HEAVY_LOCK:-$HOME/sotn/.heavy.lock}
mkdir -p -- "$(dirname -- "$lock")"
exec 9>"$lock"
echo "Waiting for the build lock..."
flock 9

state=$root/build/release
stage=$state/packages
mkdir -p -- "$stage"
{
    for name in tools/psyz/LICENSE "$PSYZ_SDL_DIR/LICENSE.txt" \
        tools/psyz/external/SDL/LICENSE.txt tools/psyz/external/cimgui/LICENSE \
        tools/psyz/external/cimgui/imgui/LICENSE.txt; do
        require_file "$name"
        printf '\n=== %s ===\n' "$(basename -- "$(dirname -- "$name")")"
        cat -- "$name"
    done
    # The screen shaders of psyz are inside every program.
    printf '\n=== Screen shaders (libretro glsl-shaders), in every program ===\n'
    sed -n '/^\/\//p' tools/psyz/psyz/src/platform/screen_shaders.h
    printf '\n'
    cat tools/psyz/psyz/src/platform/screen_shaders.GPL-3.txt
    ffmpeg_config=$(strings "$portlibs/lib/libavcodec.a" | awk '/^--prefix=/ && !n++')
    [[ $ffmpeg_config == *--enable-gpl* && $ffmpeg_config != *--enable-nonfree* ]] ||
        fail "switch-ffmpeg licence changed, check it: $ffmpeg_config"
    ffmpeg_version=$(dkp-pacman -Q switch-ffmpeg | cut -d ' ' -f 2)
    cat <<EOF

=== FFmpeg (libavformat, libavcodec, libswscale, libswresample, libavutil) ===
In the Switch and Switch 2 programs. devkitPro package switch-ffmpeg $ffmpeg_version.
Copyright (c) the FFmpeg developers. Built with --enable-gpl: GNU General Public
License version 2 or later, used here under version 3 (text above). The GNU
AGPL version 3 of this program permits the combination (section 13).
Source: https://ffmpeg.org/releases/ffmpeg-${ffmpeg_version%-*}.tar.xz
devkitPro changes and build script:
https://github.com/devkitPro/pacman-packages/tree/master/switch/ffmpeg
Written offer: for at least 3 years you can ask for the complete source of
these libraries at https://github.com/rashevskyv/sotn-reborn/issues
Configure line:
$ffmpeg_config

=== dav1d $(dkp-pacman -Q switch-dav1d | cut -d ' ' -f 2), in the Switch and Switch 2 programs ===
EOF
    cat tools/release/licenses/dav1d.txt
    printf '\n=== bzip2 %s, in the Switch and Switch 2 programs ===\n' \
        "$(dkp-pacman -Q switch-bzip2 | cut -d ' ' -f 2)"
    cat "$portlibs/licenses/switch-bzip2/LICENSE"
    printf '\n=== zlib %s (Switch, Switch 2) and %s (Linux) ===\n' \
        "$(dkp-pacman -Q switch-zlib | cut -d ' ' -f 2)" "$(pkg-config --modversion zlib)"
    cat "$portlibs/licenses/switch-zlib/LICENSE"
    for name in libnx-ISC libounce-ISC mimalloc-MIT; do
        printf '\n=== %s, in the Switch or Switch 2 program ===\n' "$name"
        cat "$DEVKITPRO/libounce/licenses/$name.txt"
    done
} > "$state/THIRD_PARTY.txt"
# Remove the checkout path in assert strings and debug information, including dependencies.
cat > "$state/remap.cmake" <<'CMAKE'
add_compile_options(
    "$<$<COMPILE_LANG_AND_ID:C,GNU,Clang>:-ffile-prefix-map=${CMAKE_SOURCE_DIR}/=>"
    "$<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang>:-ffile-prefix-map=${CMAKE_SOURCE_DIR}/=>")
CMAKE

build_game() {
    local preset=$1
    local dir=$state/$preset
    local dkp_command=()
    case "$preset" in switch*) dkp_command=(dkp build) ;; esac
    echo "==> Game: $preset"
    "${dkp_command[@]}" cmake --preset "$preset" -B "$dir" \
        -DENABLE_SATURN_STAGES:BOOL=ON -DSATURN_STAGE_AUDIO:BOOL=ON \
        -DSOTN_PUBLIC_BUILD:BOOL=ON \
        -DSOTN_PC_DATA_DIR:STRING=data \
        -DSOTN_TITLEMENU_ART:PATH="$art" \
        -DCMAKE_PROJECT_INCLUDE:FILEPATH="$state/remap.cmake"
    for option in ENABLE_SATURN_STAGES SATURN_STAGE_AUDIO SOTN_PUBLIC_BUILD; do
        if ! grep -Fxq "$option:BOOL=ON" "$dir/CMakeCache.txt"; then
            fail "$preset needs $option=ON"
        fi
    done
    # CMake leaves a library out silently: THIRD_PARTY.txt names these.
    local lib libs=()
    case "$preset" in
        switch*) libs=(avcodec dav1d) ;;
        linux) libs=(libz.a) ;;
    esac
    for lib in "${libs[@]}"; do
        grep -q -- "$lib" "$dir/build.ninja" || fail "$preset does not link $lib"
    done
    grep -Fq "SOTN_CHARSEL_ART:PATH=$SOTN_CHARSEL_ART" "$dir/CMakeCache.txt" ||
        fail "$preset does not use SOTN_CHARSEL_ART"
    "${dkp_command[@]}" cmake --build "$dir" --parallel 4
}

# Prebuilt newlib embeds a build user's path in its assert messages.
# Keep the NRO layout intact and substitute only that toolchain prefix.
clean_nro() {
    python3 - "$1" "$2" <<'PYTHON'
from pathlib import Path
import re
import sys

original = Path(sys.argv[1]).read_bytes()
prefix = rb"/home/[a-zA-Z0-9._-]+(?=/projects/devkitpro/pacman-packages/devkita64/newlib/)"
def remap(match):
    return b"/build".ljust(len(match[0]), b"_")

clean = re.sub(prefix, remap, original)
assert len(clean) == len(original)
Path(sys.argv[2]).write_bytes(clean)
PYTHON
}

pack_game() {
    local preset=$1 platform=$2 name=$3
    local package=sotn-reborn-$version-$platform
    local files=$state/package-files
    local binary=$state/$preset/$name
    case "$preset" in switch*) binary=$state/$preset/sotn.nro ;; esac
    require_file "$binary"
    mkdir -p -- "$files"
    cp -- LICENSE "$files/LICENSE"
    cp -- "$state/THIRD_PARTY.txt" "$files/THIRD_PARTY.txt"
    case "$preset" in
        win) x86_64-w64-mingw32-strip --strip-debug -o "$files/$name" "$binary" ;;
        linux)
            strip --strip-debug -o "$files/$name" "$binary"
            cp -- "$SOTN_NRO_ICON" "$files/icon.jpg"
            tar -C "$files" --owner=0 --group=0 --numeric-owner \
                -czf "$stage/$package.tar.gz.tmp" "$name" icon.jpg LICENSE THIRD_PARTY.txt
            mv -f -- "$stage/$package.tar.gz.tmp" "$stage/$package.tar.gz"
            return
            ;;
        switch*)
            clean_nro "$binary" "$files/$name"
            ;;
    esac
    rm -f -- "$stage/$package.tmp.zip"
    (cd -- "$files" && zip -q "$stage/$package.tmp.zip" "$name" LICENSE THIRD_PARTY.txt)
    mv -f -- "$stage/$package.tmp.zip" "$stage/$package.zip"
}

build_game win
pack_game win win64 sotn.exe
build_game linux
pack_game linux linux-x86_64 sotn
build_game switch
pack_game switch switch1 "sotn-reborn-$version-switch1.nro"
# The console self-test, a release file of its own.
require_file "$state/switch/sotn-check.nro"
clean_nro "$state/switch/sotn-check.nro" "$stage/sotn-check.nro"
build_game switch2
pack_game switch2 switch2 "sotn-reborn-$version-switch2.nro"
require_file "$state/switch2/sotn-check.nro"
clean_nro "$state/switch2/sotn-check.nro" "$stage/sotn-check-switch2.nro"

# Only reuse Data Maker packages produced from the same clean source snapshot.
data_key=$(git ls-files -s -- . ':!codex/c209_out' ':!tools/release' | sha256sum | cut -d ' ' -f 1)
data_clean=0
if git diff --quiet HEAD -- . ':!codex/c209_out' ':!tools/release'; then
    data_clean=1
fi
for platform in win64 linux-x86_64; do
    case "$platform" in
        win64) builder=build_win_zip.sh; ext=zip ;;
        linux-x86_64) builder=build_linux_tar.sh; ext=tar.gz ;;
    esac
    archive=$stage/sotn-reborn-datamaker-$version-$platform.$ext
    stamp=$archive.source
    if [[ $data_clean == 0 || ! -s $archive || ! -f $stamp || $(< "$stamp") != "$data_key" ]]; then
        bash "tools/datamaker/$builder" "$archive"
        if [[ $data_clean == 1 ]]; then
            printf '%s\n' "$data_key" > "$stamp"
        else
            rm -f -- "$stamp"
        fi
    fi
done

packages=(
    "sotn-reborn-$version-win64.zip"
    "sotn-reborn-$version-linux-x86_64.tar.gz"
    "sotn-reborn-$version-switch1.zip"
    "sotn-reborn-$version-switch2.zip"
    "sotn-reborn-datamaker-$version-win64.zip"
    "sotn-reborn-datamaker-$version-linux-x86_64.tar.gz"
    "sotn-check.nro"
    "sotn-check-switch2.nro"
)
python3 tools/release/check_release.py "$stage" "$state" "$version"
(cd -- "$stage" && sha256sum -- "${packages[@]}" > SHA256SUMS)
mkdir -p -- "$out"
incoming=$(mktemp -d -- "$out/.sotn-release.XXXXXXXX")
trap 'rm -rf -- "$incoming"' EXIT
for package in "${packages[@]}" SHA256SUMS; do
    cp -- "$stage/$package" "$incoming/$package"
done
(cd -- "$incoming" && sha256sum -c SHA256SUMS)
for package in "${packages[@]}" SHA256SUMS; do
    mv -fT -- "$incoming/$package" "$out/$package"
done
echo "Release files: $out"
