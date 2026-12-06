#!/usr/bin/env bash
set -euo pipefail
if [[ $# != 3 ]]; then
    printf 'Usage: %s <installed-singularity> <luajit-include-dir> <luajit-library-file>\n' "$0" >&2
    exit 2
fi
root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
launcher=$(cd -- "$(dirname -- "$1")" && pwd -P)/$(basename -- "$1")
headers=$(cd -- "$2" && pwd -P)
library=$(cd -- "$(dirname -- "$3")" && pwd -P)/$(basename -- "$3")
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$work"
cp "$root/addons/rnua/trace.lua" .
printf 'not valid syntax!\n' > broken.lua
printf 'error({})\n' > error.lua
printf 'assert(not already_ran); already_ran = true\n' > fresh.lua
flags=(--c-source "$root/addons/rnua/rnua.c" --c-include "$headers" --link-arg "$library" --check-leaks)
if ! "$launcher" run "$root/addons/rnua/demo.rn" "${flags[@]}" > actual \
    || [[ $(cat actual) != $'LuaJIT: compiled trace, sum = 50005000\nRan: LuaJIT finished' ]]; then
    printf 'rnua: unexpected demo output:\n' >&2
    cat actual >&2
    exit 1
fi
if ! "$launcher" run "$root/addons/rnua/check.rn" "${flags[@]}" > actual 2>diagnostics \
    || [[ $(cat actual) != $'true\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue' ]] \
    || ! grep -Fq 'rnua: execution: Lua error (non-string value)' diagnostics \
    || ! grep -Fq 'rnua: load: Rnua text:1:' diagnostics \
    || ! grep -Fq 'rnua: execution: Rnua text:1: inline failure' diagnostics; then
    printf 'rnua: unexpected check output or diagnostics:\n' >&2
    cat actual diagnostics >&2
    exit 1
fi
printf 'rnua: JIT trace, file and text errors, and fresh interpreter state verified\n'
