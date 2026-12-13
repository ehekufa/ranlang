#!/usr/bin/env bash
# Install a reproducible successor from an existing, trusted Ran bootstrap
# compiler. This script deliberately never runs Cargo, rustc, or a C++ compiler.
set -euo pipefail

if [[ $# != 2 ]]; then
    printf 'Usage: %s <bootstrap-compiler> <new-sdk-directory>\n' "$0" >&2
    exit 2
fi
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
seed=$1
destination=$2
if [[ ! -f $seed || ! -x $seed ]]; then
    printf 'Singularity: seed is not an executable file: %s\n' "$seed" >&2
    exit 2
fi
case $(uname -s) in
    Linux|Darwin) suffix= ;;
    MSYS*|MINGW*|CYGWIN*) suffix=.exe ;;
    *) printf 'Singularity: unsupported desktop host\n' >&2; exit 2 ;;
esac
parent=$(cd -- "$(dirname -- "$destination")" && pwd -P)
destination=$parent/$(basename -- "$destination")
if [[ -e $destination || -L $destination ]]; then
    printf 'Singularity: SDK destination already exists: %s\n' "$destination" >&2
    exit 2
fi
stage=$(mktemp -d "$parent/.singularity-sdk.XXXXXX")
trap 'rm -rf -- "$stage"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

lib=$stage/lib/singularity
share=$stage/share/singularity
mkdir -p -- "$stage/bin" "$lib/runtime" "$share/include/graphics" "$share/std"
cp -- "$root/tools/singularity.sh" "$stage/bin/singularity"
cp -- "$seed" "$lib/ran-bootstrap$suffix"
chmod +x "$stage/bin/singularity" "$lib/ran-bootstrap$suffix"
cp -- "$root/runtime/ran_runtime.c" "$root/runtime/ran_runtime.h" \
    "$root/runtime/unicode_class.inc" "$root/runtime/unicode-LICENSE.txt" "$lib/runtime/"
cp -- "$root/examples/arena_project/include/arena.rh" \
    "$root/examples/rnc_project/include/vec2.rnc" "$share/include/"
cp -- "$root/include/graphics/"{canvas,color}.rnc "$share/include/graphics/"
cp -- "$root/include/graphics/"{canvas,color}.rnc "$share/std/"
cp -- "$root/examples/rnc_project/include/vec2.rnc" "$share/std/"
cp -- "$root/examples/arena_project/include/arena.rh" "$share/std/arena.rnc"
cp -- "$root/include/"{base64,cli,clock,csv,date,duration,file,ini,map,mat4,path,pcall,quat,text,text_map,vec3}.rnc "$share/std/"
mkdir -- "$share/addons"
cp -- "$root/addons/rnython/rnython.rnc" "$root/addons/rnua/rnua.rnc" \
    "$root/addons/raylib/raylib.rnc" "$share/std/"
cp -- "$root/addons/rnython/rnython.c" "$root/addons/rnua/rnua.c" \
    "$root/addons/raylib/raylib.c" "$share/addons/"
cp -- "$root/compiler/bootstrap.rn" "$root/LICENSE" "$root/RAN_VERSION" \
    "$root/tools/singularity-manifest.py" "$root/tools/singularity_fetch.py" "$share/"

command_path=$stage/bin/singularity
"$command_path" emit-c "$share/bootstrap.rn" -o "$stage/seed.c" >/dev/null
"$command_path" build "$share/bootstrap.rn" -o "$lib/successor$suffix" >/dev/null
mv -f -- "$lib/successor$suffix" "$lib/ran-bootstrap$suffix"
"$command_path" emit-c "$share/bootstrap.rn" -o "$stage/successor.c" >/dev/null
if ! cmp -- "$stage/seed.c" "$stage/successor.c"; then
    printf 'Singularity: seed and successor did not produce identical C11\n' >&2
    exit 1
fi
rm -- "$stage/seed.c" "$stage/successor.c"
# Do not publish a partial or unverified SDK.
if [[ -e $destination || -L $destination ]]; then
    printf 'Singularity: SDK destination appeared during installation: %s\n' "$destination" >&2
    exit 2
fi
mv -- "$stage" "$destination"
printf '%s\n' "$destination/bin/singularity"
