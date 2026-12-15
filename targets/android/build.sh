#!/usr/bin/env bash
# Build a standalone tablet APK with the SDK tools, without Gradle or ESP-IDF.
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.."
src="$PWD/targets/android"
out="$PWD/build/android"
sdk="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$HOME/Android/Sdk}}"
if [[ ! -d "$sdk" && -z "${ANDROID_HOME:-}${ANDROID_SDK_ROOT:-}" ]]; then
    sdk="$HOME/Library/Android/sdk"
fi
ndk="${ANDROID_NDK_HOME:-$sdk/ndk/28.2.13676358}"
tools="$sdk/build-tools/36.0.0"
platform="$sdk/platforms/android-36/android.jar"
if [[ ! -f "$ndk/build/cmake/android.toolchain.cmake" || ! -x "$tools/aapt2" || ! -f "$platform" ]]; then
    echo "Set ANDROID_HOME and install platforms;android-36, build-tools;36.0.0 and ndk;28.2.13676358." >&2
    exit 1
fi
abi="${ANDROID_ABI:-arm64-v8a}"
case "$abi" in
    arm64-v8a|armeabi-v7a|x86_64) ;;
    *) echo "Unsupported Android ABI: $abi" >&2; exit 2 ;;
esac
native="$out/native-$abi"
stage="$out/package-$abi"
apk="$out/heisha-panel-$abi.apk"
cmake -S "$src" -B "$native" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$ndk/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI="$abi" -DANDROID_PLATFORM=android-26 -DCMAKE_BUILD_TYPE=Release
cmake --build "$native" --target panel --parallel
# Rebuild the package from scratch so renamed assets cannot survive incremental builds.
rm -rf -- "$stage"
mkdir -p "$stage/lib/$abi" "$stage/assets/licenses" "$stage/classes"
cd "$stage"
javac --release 11 -classpath "$platform" -d classes "$src"/java/*.java
"$tools/d8" --min-api 26 --lib "$platform" --output . classes/org/heisha/panel/*.class
"$tools/aapt2" compile --dir "$src/res" -o resources.zip
"$tools/aapt2" link -I "$platform" --manifest "$src/AndroidManifest.xml" \
    --min-sdk-version 26 --target-sdk-version 36 -o unsigned.apk resources.zip
strip_tool=("$ndk"/toolchains/llvm/prebuilt/*/bin/llvm-strip)
for library in "$native/libpanel.so" "$native/client/libheisha_mqtt_client.so"; do
    "${strip_tool[0]}" --strip-unneeded -o "lib/$abi/${library##*/}" "$library"
done
deps="$native/_deps"
cp "$src/../../LICENSE" assets/licenses/Heisha-Panel.txt
cp "$deps/lvgl-src/LICENCE.txt" assets/licenses/LVGL.txt
cp "$deps/panel_cjson-src/LICENSE" assets/licenses/cJSON.txt
cp "$deps/curl-src/COPYING" assets/licenses/curl.txt
cp "$deps/desktop_mosquitto-src"/{LICENSE.txt,edl-v10,epl-v20} assets/licenses/
cp "$deps/desktop_mosquitto-src/mosquitto/NOTICE.md" assets/licenses/Mosquitto.md
zip -q unsigned.apk classes.dex "lib/$abi/libpanel.so" "lib/$abi/libheisha_mqtt_client.so" assets/licenses/*
"$tools/zipalign" -f -P 16 4 unsigned.apk aligned.apk
key="$HOME/Projects/etc/heisha-panel/debug.keystore"
if [[ ! -f "$key" ]]; then
    (umask 077; mkdir -p "$(dirname "$key")"; keytool -genkeypair -keystore "$key" -alias androiddebugkey \
        -storepass android -keypass android -dname "CN=Heisha Panel Debug" \
        -keyalg RSA -keysize 2048 -validity 10000)
fi
"$tools/apksigner" sign --ks "$key" --ks-pass pass:android --out "$apk" aligned.apk
"$tools/apksigner" verify "$apk"
echo "Verified debug APK: $apk"
