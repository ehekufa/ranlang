#!/usr/bin/env bash
set -euo pipefail
if [[ $# != 1 ]]; then printf 'Usage: %s <installed-singularity>\n' "$0" >&2; exit 2; fi
sdk=$(cd -- "$(dirname -- "$1")/.." && pwd -P)
root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
output=$("$sdk/bin/singularity" run "$root/examples/software_canvas" --check-leaks | tr -d '\r')
[[ $output == true ]] || { printf 'Ran canvas did not save an image\n' >&2; exit 1; }
printf 'Wrote ran-canvas.ppm\n'
