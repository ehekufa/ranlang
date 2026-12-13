#!/usr/bin/env bash
set -euo pipefail
if [[ $# -lt 1 || $# -gt 2 ]]; then
    printf 'Usage: %s <installed-singularity> [--smoke|--headless-smoke]\n' "$0" >&2
    exit 2
fi
root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
launcher=$(cd -- "$(dirname -- "$1")" && pwd -P)/$(basename -- "$1")
addon=$root/addons/vulkan_window
surface=$addon/glfw_surface.c
case ${2:-} in
    '') entry=$addon/pong.rn ;;
    --smoke) entry=$addon/smoke.rn ;;
    --headless-smoke) entry=$addon/smoke.rn; surface=$addon/headless_surface.c ;;
    *) printf 'Expected --smoke or --headless-smoke\n' >&2; exit 2 ;;
esac
flags=(--c-source "$addon/vulkan_window.c" --c-source "$addon/sprite.c" --c-source "$addon/pam.c" --c-source "$addon/image.c" --c-source "$surface" --check-leaks)
if [[ -n ${VULKAN_INCLUDE_DIR:-} ]]; then flags+=(--c-include "$(cd -- "$VULKAN_INCLUDE_DIR" && pwd -P)"); fi
if [[ -n ${VULKAN_LIBRARY_DIR:-} ]]; then flags+=(--link-search "$(cd -- "$VULKAN_LIBRARY_DIR" && pwd -P)"); fi
if [[ $surface == "$addon/glfw_surface.c" ]]; then
    if [[ -n ${GLFW_INCLUDE_DIR:-} ]]; then flags+=(--c-include "$(cd -- "$GLFW_INCLUDE_DIR" && pwd -P)"); fi
    if [[ -n ${GLFW_LIBRARY_DIR:-} ]]; then flags+=(--link-search "$(cd -- "$GLFW_LIBRARY_DIR" && pwd -P)"); fi
    flags+=(--link-lib glfw)
fi
if [[ -n ${PNG_INCLUDE_DIR:-} ]]; then flags+=(--c-include "$(cd -- "$PNG_INCLUDE_DIR" && pwd -P)"); fi
if [[ -n ${PNG_LIBRARY_DIR:-} ]]; then flags+=(--link-search "$(cd -- "$PNG_LIBRARY_DIR" && pwd -P)"); fi
flags+=(--link-lib vulkan --link-lib png --link-arg -DRN_VK_ENABLE_PNG)
if [[ $entry != "$addon/pong.rn" ]]; then
    flags+=(--c-source "$addon/sprite_probe.c" --link-arg -DRN_VK_TEST_SPRITES)
fi
shader_compiler=${GLSLANG_VALIDATOR:-glslangValidator}
if ! command -v "$shader_compiler" >/dev/null 2>&1; then
    printf 'Install glslangValidator to compile the window sprite shaders\n' >&2
    exit 2
fi
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
"$shader_compiler" -V --target-env vulkan1.0 -o "$work/sprite.vert.spv" "$addon/sprite.vert" >/dev/null
"$shader_compiler" -V --target-env vulkan1.0 -o "$work/sprite.frag.spv" "$addon/sprite.frag" >/dev/null
cp "$addon/ball-atlas.png" "$addon/ui-font.png" "$work/"
cd "$work"
if [[ $entry != "$addon/pong.rn" ]]; then
    printf 'P7\nWIDTH 5\nHEIGHT 3\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n' > probe-header
    cp probe-header broken.pam # Deliberately truncated.
    head -c 48 "$addon/probe-indexed.png" > broken.png
    cp "$addon/probe-indexed.png" probe-indexed.image # Format is detected from the signature.
    {
        cat probe-header
        for i in {1..5}; do printf '\000\000\377\377'; done # blue guard row
        printf '\377\000\377\377\377\000\000\000\377\377\377\200\000\377\000\377\377\377\000\377'
        for i in {1..5}; do printf '\377\000\000\377'; done # red guard row
    } > probe.pam
fi
if [[ $entry == "$addon/pong.rn" ]]; then
    "$launcher" run "$entry" "${flags[@]}"
    exit 0
fi
result=$("$launcher" run "$entry" "${flags[@]}" | tr -d '\r')
if [[ $result != 'Ran Vulkan: atlas and text pixels verified across resize; 1022 sprites in 5 draws' ]]; then
    printf 'Vulkan presentation smoke failed\n%s\n' "$result" >&2
    exit 1
fi
printf '%s\n' "$result"
