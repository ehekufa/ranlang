#!/usr/bin/env bash
# Compile the same Ran game for arm64 phones and x86-64 devices/emulators.
set -euo pipefail
if [[ $# != 2 ]]; then printf 'Usage: %s <installed-sdk-directory> <output.apk>\n' "$0" >&2; exit 2; fi
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
sdk=$(cd -- "$1" && pwd -P)
parent=$(cd -- "$(dirname -- "$2")" && pwd -P)
output=$parent/$(basename -- "$2")
[[ $output == *.apk && ! -d $output && ! -L $output ]] || { printf 'Expected an .apk output path\n' >&2; exit 2; }
[[ -x $sdk/bin/singularity ]] || { printf 'Install Singularity first\n' >&2; exit 2; }
android_sdk=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-}}
if [[ -z $android_sdk ]]; then printf 'Set ANDROID_HOME or ANDROID_SDK_ROOT\n' >&2; exit 2; fi
ndk=${ANDROID_NDK_HOME:-${ANDROID_NDK_ROOT:-$android_sdk/ndk/27.2.12479018}}
toolchain=$ndk/build/cmake/android.toolchain.cmake
[[ -f $toolchain ]] || { printf 'Android NDK toolchain not found: %s\n' "$toolchain" >&2; exit 2; }
export ANDROID_HOME=$android_sdk
build_tools=$android_sdk/build-tools/35.0.0
work=$(mktemp -d "$parent/.cloudline-android.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
mkdir -p "$work/assets"
"$sdk/bin/singularity" emit-c "$root/main.rn" -o "$work/generated.c"
assets=$(cd "$work/assets" && "$sdk/bin/singularity" run --check-leaks "$root/games/cloudline/soundtrack.rn")
[[ $assets == $'true\ntrue' ]]
cp -- "$root/games/cloudline/assets/"* "$work/assets/"
cp -- "$root/LICENSE" "$work/assets/RAN-LICENSE.txt"
cp -- "$root/third_party/raylib/LICENSE" "$work/assets/RAYLIB-LICENSE.txt"
for abi in arm64-v8a x86_64; do
    cmake -S "$root/games/cloudline/android" -B "$work/$abi" \
        -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DANDROID_ABI="$abi" -DANDROID_PLATFORM=23 \
        -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
        -DCLOUDLINE_GENERATED_C="$work/generated.c" -DCLOUDLINE_RUNTIME="$sdk/lib/singularity/runtime"
    cmake --build "$work/$abi" --parallel
    mkdir -p "$work/libs/$abi"
    cp -- "$work/$abi/libcloudline.so" "$work/libs/$abi/"
done
"${GRADLE:-gradle}" -p "$root" --no-daemon --console=plain \
    "-PcloudlineBuildDir=$work/build" "-PcloudlineLibs=$work/libs" "-PcloudlineAssets=$work/assets" \
    :cloudline-android:assembleDebug
apk=$work/build/outputs/apk/debug/cloudline-android-debug.apk
[[ -s $apk ]] || { printf 'Gradle did not produce %s\n' "$apk" >&2; find "$work/build/outputs" -name '*.apk' >&2; exit 1; }
"$build_tools/apksigner" verify "$apk" || { printf 'APK signature verification failed\n' >&2; exit 1; }
if ! "$build_tools/zipalign" -c -P 16 4 "$apk"; then
    "$build_tools/zipalign" -c -v -P 16 4 "$apk" >&2 || true
    printf 'APK ZIP alignment verification failed\n' >&2
    exit 1
fi
bytes=$(wc -c < "$apk")
if (( bytes < 2000000 || bytes > 8000000 )); then
    printf 'Game APK size %s bytes is outside the 2–8 MB budget\n' "$bytes" >&2
    exit 1
fi
mv -f -- "$apk" "$output"
printf 'Cloudline Android: %s bytes\n%s\n' "$bytes" "$output"
