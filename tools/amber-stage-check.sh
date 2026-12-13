#!/usr/bin/env bash
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -I "$root/runtime" \
    "$root/tests/amber_stage.c" "$root/runtime/amber_stage.c" \
    "$root/runtime/amber_stage_cache.c" "$root/runtime/amber_stage_image.c" -o "$work/check"
"$work/check"
