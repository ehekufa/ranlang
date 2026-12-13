#!/usr/bin/env bash
# Package a Ran AOT console program as a debug APK. No interpreter or Rust JNI.
set -euo pipefail
if [[ $# != 3 ]]; then
    printf 'Usage: %s <installed-singularity> <entry.rn|project-directory> <output.apk>\n' "$0" >&2
    exit 2
fi
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
launcher=$(cd -- "$(dirname -- "$1")" && pwd -P)/$(basename -- "$1")
[[ -x $launcher ]] || { printf 'Singularity launcher not executable: %s\n' "$launcher" >&2; exit 2; }
output_dir=$(cd -- "$(dirname -- "$3")" && pwd -P)
output=$output_dir/$(basename -- "$3")
[[ $output == *.apk && ! -d $output && ! -L $output ]] || { printf 'Expected an .apk output file: %s\n' "$output" >&2; exit 2; }
work=$(mktemp -d "$output_dir/.singularity-android.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
mkdir -p -- "$work/libs/arm64-v8a" "$work/libs/x86_64"
"$launcher" build "$2" --target android-arm64 -o "$work/libs/arm64-v8a/libran_program.so"
"$launcher" build "$2" --target android-x86_64 -o "$work/libs/x86_64/libran_program.so"
gradle=${GRADLE:-gradle}
if [[ $gradle == */* && $gradle != /* ]]; then gradle=$PWD/$gradle; fi
# Set an isolated build directory and pass native paths in the JVM's host format.
gradle_work=$work
case $(uname -s) in MSYS*|MINGW*|CYGWIN*) gradle_work=$(cygpath -am "$work") ;; esac
"$gradle" -p "$root" --no-daemon --console=plain \
    "-PranAotLibs=$gradle_work/libs" "-PranAotBuildDir=$gradle_work/build" :android-aot:assembleDebug >&2
mv -f -- "$work/build/outputs/apk/debug/android-aot-debug.apk" "$output"
printf '%s\n' "$output"
