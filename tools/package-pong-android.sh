#!/usr/bin/env bash
# Build a separate, debug-signed Ran Pong APK for phones and x86-64 emulators.
set -euo pipefail
if [[ $# != 2 ]]; then printf 'Usage: %s <installed-sdk-directory> <output.apk>\n' "$0" >&2; exit 2; fi
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
sdk=$(cd -- "$1" && pwd -P)
parent=$(cd -- "$(dirname -- "$2")" && pwd -P)
output=$parent/$(basename -- "$2")
[[ $output == *.apk && ! -d $output && ! -L $output && -x $sdk/bin/singularity ]]
export ANDROID_HOME=${ANDROID_SDK_ROOT:-${ANDROID_HOME:?Set ANDROID_HOME or ANDROID_SDK_ROOT}}
ndk=${ANDROID_NDK_HOME:-${ANDROID_NDK_ROOT:-$ANDROID_HOME/ndk/27.2.12479018}}
case $(uname -s) in
    Linux) host=linux-x86_64 ;;
    Darwin) host=darwin-x86_64 ;;
    *) printf 'Use Linux or macOS to package Pong\n' >&2; exit 2 ;;
esac
cc=$ndk/toolchains/llvm/prebuilt/$host/bin/clang
[[ -x $cc ]] || { printf 'NDK clang missing: %s\n' "$cc" >&2; exit 2; }
work=$(mktemp -d "$parent/.pong-android.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
mkdir -p "$work/assets"
addon=$root/addons/vulkan_window
android=$root/games/pong/android
cp "$addon/ball-atlas.png" "$addon/ui-font.png" "$root/LICENSE" "$work/assets/"
cp "$root/games/cloudline/assets/cover.jpg" "$work/assets/cloudline-cover.jpg"
for shader in vert frag; do
    "${GLSLANG_VALIDATOR:-glslangValidator}" -V --target-env vulkan1.0 -o "$work/assets/sprite.$shader.spv" "$addon/sprite.$shader"
done
"$sdk/bin/singularity" emit-c "$addon/pong_android.rn" -o "$work/pong.c"
runtime=$sdk/lib/singularity/runtime
for abi in arm64-v8a x86_64; do
    case $abi in
        arm64-v8a) target=aarch64-linux-android ;;
        x86_64) target=x86_64-linux-android ;;
    esac
    mkdir -p "$work/libs/$abi"
    "$cc" --target="${target}23" -std=c11 -O2 -fPIC -I "$runtime" -Dmain=ran_pong_frame -c "$work/pong.c" -o "$work/pong.o"
    "$cc" --target="${target}23" -std=c11 -O2 -fPIC -shared -Wl,--no-undefined -Wl,-z,max-page-size=16384 \
        -I "$runtime" -I "$addon" "$work/pong.o" "$runtime/ran_runtime.c" "$android/pong_jni.c" \
        "$android/pong_gl.c" "$addon/image.c" "$addon/pam.c" -lm -landroid -lEGL -lGLESv2 \
        -o "$work/libs/$abi/libran_pong.so"
    # Android 6 can load the OpenGL library; Vulkan is loaded separately on 7+.
    "$cc" --target="${target}24" -std=c11 -O2 -fPIC -shared -DRN_VK_OFFSCREEN -Wl,--no-undefined -Wl,-z,max-page-size=16384 \
        -I "$addon" "$android/pong_vulkan.c" "$addon/vulkan_window.c" "$addon/sprite.c" \
        "$addon/image.c" "$addon/pam.c" -lvulkan -ljnigraphics -llog -o "$work/libs/$abi/libpong_vulkan.so"
done
"${GRADLE:-gradle}" -p "$root" --no-daemon --console=plain \
    "-PpongBuildDir=$work/build" "-PpongLibs=$work/libs" "-PpongAssets=$work/assets" :pong-android:assembleDebug
apk=$work/build/outputs/apk/debug/pong-android-debug.apk
"$ANDROID_HOME/build-tools/35.0.0/apksigner" verify "$apk"
"$ANDROID_HOME/build-tools/35.0.0/zipalign" -c -P 16 4 "$apk"
mv -f -- "$apk" "$output"
printf 'Ran Pong Android: %s\n' "$output"
