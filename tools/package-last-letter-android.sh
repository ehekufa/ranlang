#!/usr/bin/env bash
# Build The Last Letter for arm64 phones and x86-64 Android emulators.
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
work=$(mktemp -d "$parent/.last-letter-android.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
"$sdk/bin/singularity" emit-c "$root/games/last_letter/main.rn" -o "$work/generated.c"
for abi in arm64-v8a x86_64; do
    cmake -S "$root/games/last_letter/android" -B "$work/$abi" \
        -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DANDROID_ABI="$abi" -DANDROID_PLATFORM=23 \
        -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
        -DLAST_LETTER_GENERATED_C="$work/generated.c" -DLAST_LETTER_RUNTIME="$sdk/lib/singularity/runtime"
    cmake --build "$work/$abi" --parallel
    mkdir -p "$work/libs/$abi"
    cp -- "$work/$abi/liblastletter.so" "$work/libs/$abi/"
done
"${GRADLE:-gradle}" -p "$root/games/last_letter/android" --no-daemon --console=plain \
    "-PlastLetterBuildDir=$work/build" "-PlastLetterLibs=$work/libs" :app:assembleDebug
apk=$work/build/outputs/apk/debug/app-debug.apk
[[ -s $apk ]] || { printf 'Gradle did not produce %s\n' "$apk" >&2; find "$work/build/outputs" -name '*.apk' >&2; exit 1; }
"$build_tools/apksigner" verify "$apk"
"$build_tools/zipalign" -c -P 16 4 "$apk"
mv -f -- "$apk" "$output"
printf 'The Last Letter Android APK: %s bytes\n%s\n' "$(wc -c < "$output")" "$output"
