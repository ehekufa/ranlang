#!/usr/bin/env bash
set -euo pipefail
if [[ $# != 1 ]]; then printf 'Usage: %s <installed-singularity>\n' "$0" >&2; exit 2; fi
sdk=$(cd -- "$(dirname -- "$1")/.." && pwd -P)
root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$work"
[[ $("$sdk/bin/singularity" run "$root/tests/graphics_canvas.rn" --check-leaks | tr -d '\r') == true ]]
bash "$root/tools/run-ran-canvas.sh" "$sdk/bin/singularity"
python3 - <<'PY'
from pathlib import Path
header = b'P6\n96 64\n255\n'
data = Path('ran-canvas.ppm').read_bytes()
assert data.startswith(header)
pixels = data[len(header):]
assert len(pixels) == 3 * 96 * 64
def pixel(x, y):
    offset = 3 * (y * 96 + x)
    return tuple(pixels[offset:offset+3])
assert pixel(0, 0) == (13, 24, 46)
assert pixel(95, 63) == (48, 58, 93)
assert pixel(35, 19) == (255, 128, 104)
assert pixel(34, 19) == (13, 24, 46)
assert pixel(79, 52) == (120, 219, 191)
assert pixel(80, 52) == (48, 58, 93)
print('OK: Ran rasterizer, viewport clipping, buffer guards, and exact image bytes.')
PY
