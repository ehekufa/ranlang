#!/usr/bin/env bash
set -euo pipefail
if [[ $# != 1 && ( $# != 3 || ${2:-} != --measure || ! ${3:-} =~ ^[1-9][0-9]{0,3}$ || ${3:-0} -gt 1000 ) ]]; then
    printf 'Usage: %s <installed-singularity> [--measure 1-1000]\n' "$0" >&2
    exit 2
fi
root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
launcher=$(cd -- "$(dirname -- "$1")" && pwd -P)/$(basename -- "$1")
shift
sources=$root/examples/amber_stage_gpu
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
flags=()
if [[ -n ${VULKAN_INCLUDE_DIR:-} ]]; then flags+=(-I "$VULKAN_INCLUDE_DIR"); fi
if [[ -n ${VULKAN_LIBRARY_DIR:-} ]]; then flags+=(-L "$VULKAN_LIBRARY_DIR"); fi
shader_compiler=${GLSLANG_VALIDATOR:-glslangValidator}
if ! command -v "$shader_compiler" >/dev/null 2>&1; then
    printf 'Install glslangValidator to compile the Amber Stage shaders\n' >&2
    exit 2
fi
# Run the host-only Ran baker before launching native Vulkan code.
(cd "$work" && "$launcher" run "$sources/bake.rn" --check-leaks)
"$shader_compiler" -V --target-env vulkan1.0 -o "$work/mesh.vert.spv" "$sources/mesh.vert" >/dev/null
"$shader_compiler" -V --target-env vulkan1.0 -o "$work/mesh.frag.spv" "$sources/mesh.frag" >/dev/null
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -I "$root/runtime" \
    ${flags[@]+"${flags[@]}"} "$sources/vulkan.c" "$sources/render.c" "$sources/texture.c" "$sources/measure.c" \
    "$root/runtime/amber_stage.c" "$root/runtime/amber_stage_cache.c" "$root/runtime/amber_stage_image.c" -lvulkan -o "$work/amber-stage-vulkan"
"$work/amber-stage-vulkan" "$work/amber-scene.bin" "$work/mesh.vert.spv" "$work/mesh.frag.spv" "$@"
