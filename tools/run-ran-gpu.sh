#!/usr/bin/env bash
set -euo pipefail
if [[ $# != 2 ]]; then printf 'Usage: %s <installed-singularity> <vulkan|metal>\n' "$0" >&2; exit 2; fi
root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
sdk=$(cd -- "$(dirname -- "$1")/.." && pwd -P)
launcher=$sdk/bin/singularity
sources=$root/examples/gpu_clear
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
case $2 in
    vulkan)
        [[ $(uname -s) == Linux ]] || { printf 'Vulkan demo currently supports Linux\n' >&2; exit 2; }
        includes=${VULKAN_INCLUDE_DIR:-/usr/include}
        libs=()
        if [[ -n ${VULKAN_LIBRARY_DIR:-} ]]; then libs=(--link-search "$VULKAN_LIBRARY_DIR"); fi
        result=$("$launcher" run "$sources" --c-source "$sources/vulkan.c" \
            --c-include "$includes" ${libs[@]+"${libs[@]}"} --link-lib vulkan)
        ;;
    metal)
        [[ $(uname -s) == Darwin ]] || { printf 'Metal demo requires macOS\n' >&2; exit 2; }
        "${CC:-cc}" -Werror -fobjc-arc -c "$sources/metal.m" -o "$work/metal.o"
        result=$("$launcher" run "$sources" --link-arg "$work/metal.o" \
            --link-arg -framework --link-arg Metal --link-arg -framework --link-arg Foundation --link-arg -lobjc)
        ;;
    *) printf 'Expected vulkan or metal\n' >&2; exit 2 ;;
esac
case $result in
    'GPU clear/readback OK') printf '%s: %s\n' "$2" "$result" ;;
    -2) printf '%s: no compatible GPU device or driver\n' "$2" >&2; exit 77 ;;
    *) printf '%s: clear/readback failed (%s)\n' "$2" "$result" >&2; exit 1 ;;
esac
