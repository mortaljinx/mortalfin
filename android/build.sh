#!/usr/bin/env bash
# The Android TV app: android/build.sh  ->  android/out/mortalfin-<version>.apk
#
# Needs, by environment variable: ANDROID_NDK_HOME (r28c), SDK_TOOLS (build-tools: aapt2, zipalign, apksigner), ANDROID_JAR
# (a platform's android.jar), JF_ANDROID_DEPS (android/build-deps.sh's output) and KEYSTORE (made here when missing; every
# version of an app must be signed with the same one, or the old app has to be removed first). That is a test key: for a
# release set UNSIGNED=1, and sign the result with android/sign.sh.
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
abi=${ABI:-arm64-v8a}
build=${BUILD:-$root/build/android-$abi}
out=$root/android/out
version=${VERSION_NAME:-$(head -1 "$root/VERSION")}
code=${VERSION_CODE:-$(date +%s | awk '{print int(($1-1750000000)/600)}')}
KEYSTORE=${KEYSTORE:-$root/android/test-key.jks}
[[ -f $root/.release ]] || { echo "no .release marker: a build with config.h would put your login in the app" >&2; exit 2; }
mkdir -p "$(dirname "$build")"
bash "$root/ps5/ui/setup-kit.sh" > /dev/null
cmake -S "$root/ps5" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DJF_ANDROID=ON -DJF_DEPS_INCLUDE="$JF_ANDROID_DEPS/include" \
    -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" -DANDROID_ABI="$abi" -DANDROID_PLATFORM=29 \
    -DANDROID_STL=c++_static > "$build.log" 2>&1 || { cat "$build.log"; exit 1; }
ninja -C "$build" mortalfin
stage=$build/apk
rm -rf "$stage"; mkdir -p "$stage/lib/$abi" "$stage/assets/assets/hui" "$out"
"$ANDROID_NDK_HOME"/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip --strip-unneeded "$build/libmortalfin.so" -o "$stage/lib/$abi/libmortalfin.so"
cp -r "$root/.deps/hui/assets/fonts" "$root/.deps/hui/assets/audio" "$stage/assets/assets/hui/"
cp "$root"/ps5/assets/fonts/*.huifont "$stage/assets/assets/hui/fonts/"
cp -r "$root/shaders" "$stage/assets/shaders"
mkdir -p "$stage/assets/licenses"; (cd "$root/ps5/licenses" && cp Apache-2.0.txt GPL-3.0.txt MIT-VulkanExamples.md MPL-2.0.txt mbedtls-LICENSE.txt "$stage/assets/licenses/")
cp "$root"/android/licenses/* "$root/LICENSE.md" "$stage/assets/licenses/"
cp "$root/.deps/hui/LICENSE" "$stage/assets/licenses/ps5-homebrew-ui.txt"
cp "$root/.deps/hui/THIRD_PARTY_NOTICES.md" "$stage/assets/licenses/ps5-homebrew-ui-NOTICES.md"
cp "$root/external/imgui/LICENSE.txt" "$stage/assets/licenses/imgui.txt"
cp "$root/external/tinygltf/LICENSE" "$stage/assets/licenses/tinygltf.txt"
cp "$root/external/ktx/LICENSE.md" "$stage/assets/licenses/ktx.md"
( cd "$stage/assets"; files=$(find assets shaders -type f | sort)
  { cat $files | sha256sum | cut -c1-32; echo "$files"; } > files.txt )
"$SDK_TOOLS/aapt2" compile --dir "$root/android/res" -o "$stage/res.zip"
"$SDK_TOOLS/aapt2" link -o "$stage/base.apk" -I "$ANDROID_JAR" --manifest "$root/android/AndroidManifest.xml" \
    --version-name "$version" --version-code "$code" -A "$stage/assets" "$stage/res.zip"
mkdir -p "$stage/classes"
javac -nowarn -source 8 -target 8 -bootclasspath "$ANDROID_JAR" -d "$stage/classes" $(find "$root/android/java" -name '*.java') 2>&1 | grep -v "^warning\|^[0-9]* warning" || true
"$SDK_TOOLS/d8" --release --min-api 29 --lib "$ANDROID_JAR" --output "$stage" $(find "$stage/classes" -name '*.class')
( cd "$stage"; zip -q -r base.apk lib classes.dex )
"$SDK_TOOLS/zipalign" -f -p 4 "$stage/base.apk" "$stage/aligned.apk"
if [[ -n ${UNSIGNED:-} ]]; then # a release: signed with the real key by android/sign.sh, on the computer that has it
    cp "$stage/aligned.apk" "$out/mortalfin-$version-unsigned.apk"
    ls -la "$out/mortalfin-$version-unsigned.apk"
    exit 0
fi
[[ -f $KEYSTORE ]] || keytool -genkeypair -keystore "$KEYSTORE" -storepass mortalfin -keypass mortalfin -alias test -keyalg RSA \
    -keysize 2048 -validity 10000 -dname "CN=Mortalfin test builds" 2>/dev/null
"$SDK_TOOLS/apksigner" sign --ks "$KEYSTORE" --ks-pass pass:mortalfin --out "$out/mortalfin-$version.apk" "$stage/aligned.apk"
rm -f "$out"/*.idsig
ls -la "$out/mortalfin-$version.apk"
