#!/usr/bin/env bash
# Package a desktop game + SDK without Cargo, Rust or C++.
set -euo pipefail
if [[ $# != 2 ]]; then printf 'Usage: %s <installed-sdk-directory> <new-release-directory>\n' "$0" >&2; exit 2; fi
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
sdk=$(cd -- "$1" && pwd -P)
parent=$(cd -- "$(dirname -- "$2")" && pwd -P)
destination=$parent/$(basename -- "$2")
[[ ! -e $destination && ! -L $destination ]] || { printf 'Destination already exists: %s\n' "$destination" >&2; exit 2; }
exe=cloudline
cmake_args=()
platform_link=()
case $(uname -s) in
    Linux) ;;
    MSYS*|MINGW*|CYGWIN*)
        exe+=.exe
        cmake_args=(-G 'MinGW Makefiles' -DCMAKE_C_COMPILER=gcc -DCMAKE_MAKE_PROGRAM=mingw32-make)
        platform_link=(--link-lib opengl32 --link-lib gdi32 --link-lib winmm --link-arg -static)
        ;;
    *) printf 'Supported game packaging hosts: Linux and Windows (MinGW)\n' >&2; exit 2 ;;
esac
[[ -x $sdk/bin/singularity ]] || { printf 'Install Singularity first\n' >&2; exit 2; }
work=$(mktemp -d "$parent/.cloudline.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
release=$work/release
mkdir -p "$release/game"
cp -R -- "$sdk" "$release/sdk"
raylib=$root/third_party/raylib
# An optional externally built raylib library is useful for distribution builds.
link_args=()
if [[ -n ${CLOUDLINE_RAYLIB_LIBDIR:-} ]]; then
    libdir=$(cd -- "$CLOUDLINE_RAYLIB_LIBDIR" && pwd -P)
else
    cmake -S "$raylib" -B "$work/raylib" -DCMAKE_BUILD_TYPE=Release -DBUILD_EXAMPLES=OFF -DBUILD_SHARED_LIBS=OFF ${cmake_args[@]+"${cmake_args[@]}"}
    cmake --build "$work/raylib" --parallel
    libdir=$work/raylib/raylib
fi
if [[ -n ${CLOUDLINE_GLFW_LIB:-} ]]; then
    [[ $exe == cloudline ]] || { printf 'CLOUDLINE_GLFW_LIB is Linux-only\n' >&2; exit 2; }
    # When the supplied raylib was built against shared GLFW, package that
    # exact ELF library and use an executable-relative RUNPATH for relocation.
    cp -- "$CLOUDLINE_GLFW_LIB" "$release/game/libglfw.so.3"
    ln -s libglfw.so.3 "$release/game/libglfw.so"
    link_args=(--link-search "$release/game" --link-lib glfw --link-arg '-Wl,-rpath,$ORIGIN')
fi
"$sdk/bin/singularity" build "$root/main.rn" --c-source "$root/games/cloudline/presentation.c" \
    --c-include "$raylib/src" --link-search "$libdir" --link-lib raylib \
    ${link_args[@]+"${link_args[@]}"} ${platform_link[@]+"${platform_link[@]}"} -o "$release/game/$exe"
rm -f -- "$release/game/libglfw.so"
strip "$release/game/$exe"
output=$(cd "$release/game" && "$sdk/bin/singularity" run --check-leaks "$root/games/cloudline/soundtrack.rn" | tr -d '\r')
[[ $output == $'true\ntrue' ]]
cp -- "$root/games/cloudline/assets/"* "$release/game/"
cp -- "$root/games/cloudline/README.md" "$release/game/README.md"
cp -- "$raylib/LICENSE" "$release/game/RAYLIB-LICENSE.txt"
cp -- "$raylib/src/external/glfw/LICENSE.md" "$release/game/GLFW-LICENSE.txt"
cp -- "$root/LICENSE" "$release/game/RAN-LICENSE.txt"
CLOUDLINE_TEST=headless "$release/game/$exe"
bytes=$(find "$release" -type f -exec bash -c 'for f do wc -c < "$f"; done' _ {} + | awk '{ bytes += $1 } END { print bytes+0 }')
if (( bytes < 2000000 || bytes > 8000000 )); then
    printf 'Release size %s bytes is outside the 2–8 MB budget\n' "$bytes" >&2
    exit 1
fi
mv -- "$release" "$destination"
printf 'Cloudline + Singularity: %s bytes unpacked\n%s\n' "$bytes" "$destination"
