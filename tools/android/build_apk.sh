#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Builds build/android/sotn.apk without Gradle (docs/ANDROID.md).
#   tools/android/build_apk.sh               needs ANDROID_NDK_HOME
#   tools/android/build_apk.sh --no-native   the app without libmain.so: a
#                                            check of Java, manifest and signing
#   tools/android/build_apk.sh -DSOTN_PUBLIC_BUILD=ON   more CMake options; set
#                                            SOTN_THIRD_PARTY to the licence file
set -euo pipefail
repo=$(cd "$(dirname "$0")/../.." && pwd)
here=$repo/tools/android
sdk=${ANDROID_HOME:-$HOME/android-sdk}
bt=$sdk/build-tools/35.0.0
android=$sdk/platforms/android-35/android.jar
sdl=${PSYZ_SDL_DIR:-$repo/tools/psyz/external/SDL}
icon=${SOTN_NRO_ICON:-}
key=${SOTN_ANDROID_KEYSTORE:-$HOME/.android/sotn-debug.keystore}
build=$repo/build/android
out=$build/apk
[ -f "$sdl/android-project/app/src/main/java/org/libsdl/app/SDLActivity.java" ] ||
    { echo "no SDL sources in $sdl: set PSYZ_SDL_DIR" >&2; exit 1; }

rm -rf "$out"
mkdir -p "$out/classes" "$out/dex" "$out/res/drawable-nodpi" "$out/stage"

if [ "${1:-}" != --no-native ]; then
    : "${ANDROID_NDK_HOME:?set ANDROID_NDK_HOME to the NDK folder}"
    cd "$repo"
    cmake --preset android -DPSYZ_SDL_DIR="$sdl" "$@"
    cmake --build "$build" --target sotn
    mkdir -p "$out/stage/lib/arm64-v8a"
    so=$(find "$build" -name libmain.so -not -path "$out/*" -print -quit)
    "$ANDROID_NDK_HOME"/toolchains/llvm/prebuilt/*/bin/llvm-strip \
        -o "$out/stage/lib/arm64-v8a/libmain.so" "$so"
fi

# the Java side comes from the SDL the game links: SDLActivity checks that the
# versions match
javac -nowarn -source 8 -target 8 -bootclasspath "$android" -d "$out/classes" \
    "$sdl"/android-project/app/src/main/java/org/libsdl/app/*.java \
    "$here/SotnActivity.java" "$here/SecondScreen.java"
"$bt/d8" --min-api 24 --lib "$android" --output "$out/dex" \
    $(find "$out/classes" -name '*.class')

manifest=$out/AndroidManifest.xml
if [ -n "$icon" ]; then
    cp "$icon" "$out/res/drawable-nodpi/ic_launcher.${icon##*.}"
    cp "$here/AndroidManifest.xml" "$manifest"
else
    echo "SOTN_NRO_ICON is not set: the app gets the default icon" >&2
    grep -v 'android:icon=' "$here/AndroidManifest.xml" >"$manifest"
fi
version=$(sed -n 's/^set(SOTN_VERSION "\(.*\)")$/\1/p' "$repo/CMakeLists.txt")
IFS=. read -r major minor patch <<<"$version"
"$bt/aapt2" compile --dir "$out/res" -o "$out/res.zip"
"$bt/aapt2" link -o "$out/unaligned.apk" -I "$android" --manifest "$manifest" \
    --min-sdk-version 24 --target-sdk-version 35 \
    --version-name "$version" \
    --version-code $((major * 1000000 + minor * 10000 + patch)) "$out/res.zip"
cp "$out/dex/classes.dex" "$out/stage/"
mkdir -p "$out/stage/assets"
cp "$repo/LICENSE" ${SOTN_THIRD_PARTY:+"$SOTN_THIRD_PARTY"} "$out/stage/assets/"
(cd "$out/stage" && zip -qr ../unaligned.apk .)
"$bt/zipalign" -f 4 "$out/unaligned.apk" "$out/aligned.apk"

# a local debug key, outside the repo. An update installs only over an app
# signed with the same key, so keep the file.
if [ ! -f "$key" ]; then
    mkdir -p "$(dirname "$key")"
    keytool -genkeypair -keystore "$key" -storepass android -keypass android \
        -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000 \
        -dname "CN=Android Debug,O=Android,C=US"
fi
"$bt/apksigner" sign --ks "$key" --ks-pass pass:android --out "$build/sotn.apk" \
    "$out/aligned.apk"
"$bt/apksigner" verify "$build/sotn.apk"
echo "$build/sotn.apk"
