#!/usr/bin/env bash
set -euo pipefail
if [[ $# != 1 && $# != 3 ]]; then
    printf 'Usage: %s <installed-singularity> [<luajit-include-dir> <luajit-library-file>]\n' "$0" >&2
    exit 2
fi
root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
launcher=$(cd -- "$(dirname -- "$1")" && pwd -P)/$(basename -- "$1")
if [[ $# == 3 ]]; then
    headers=$(cd -- "$2" && pwd -P)
    library=$(cd -- "$(dirname -- "$3")" && pwd -P)/$(basename -- "$3")
fi
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$work"
cat > './- script.py' <<'PY'
import sys
assert sys.argv[1:] == ['-9223372036854775808', '9223372036854775807']
sys.exit(7)
PY
[[ $("$launcher" run "$root/addons/rnython/check.rn" --c-source "$root/addons/rnython/rnython.c" --check-leaks) == $'true\ntrue\ntrue' ]]
printf 'rnython: argument passing, exit code and errors verified\n'
if [[ $# == 3 ]]; then
    bash "$root/tools/rnua-check.sh" "$launcher" "$headers" "$library"
fi
