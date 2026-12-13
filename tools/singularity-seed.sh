#!/usr/bin/env bash
# Build the checked-in, generated C11 bootstrap without Rust or C++.
set -euo pipefail
if [[ $# != 1 ]]; then printf 'Usage: %s <seed-binary>\n' "$0" >&2; exit 2; fi
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
parent=$(cd -- "$(dirname -- "$1")" && pwd -P)
output=$parent/$(basename -- "$1")
[[ ! -d $output ]] || { printf 'Expected a binary path: %s\n' "$output" >&2; exit 2; }
work=$(mktemp -d "$parent/.ran-seed.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
case $(uname -s) in
    Linux) cc=${CC:-cc}; libs=(-pthread -lm -ldl); binary=$work/seed ;;
    Darwin) cc=${CC:-cc}; libs=(-pthread -lm); binary=$work/seed ;;
    MSYS*|MINGW*|CYGWIN*) cc=${CC:-gcc}; libs=(); binary=$work/seed.exe ;;
    *) printf 'Unsupported bootstrap host\n' >&2; exit 2 ;;
esac
"$cc" -std=c11 -O2 -ffp-contract=off -Werror=return-type -I "$root/runtime" \
    "$root/compiler/bootstrap.c" "$root/runtime/ran_runtime.c" ${libs[@]+"${libs[@]}"} -o "$binary"
mv -f -- "$binary" "$output"
