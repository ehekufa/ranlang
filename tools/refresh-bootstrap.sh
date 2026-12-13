#!/usr/bin/env bash
# Regenerate the portable C11 seed from a trusted installed compiler.
set -euo pipefail
if [[ $# != 1 ]]; then printf 'Usage: %s <installed-singularity>\n' "$0" >&2; exit 2; fi
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
launcher=$(cd -- "$(dirname -- "$1")" && pwd -P)/$(basename -- "$1")
work=$(mktemp -d "$root/compiler/.refresh.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
case $(uname -s) in MSYS*|MINGW*|CYGWIN*) suffix=.exe ;; *) suffix= ;; esac
"$launcher" emit-c "$root/compiler/bootstrap.rn" -o "$work/next.c"
"$launcher" build "$root/compiler/bootstrap.rn" -o "$work/next$suffix"
source=$root/compiler/bootstrap.rn
if [[ -n $suffix ]]; then source=$(cygpath -am "$source"); fi
reply=$(cd "$work" && RAN_CHECK_LEAKS=1 "./next$suffix" "$source")
[[ ${reply//$'\r'/} == 1 ]]
cmp -- "$work/next.c" "$work/output.c"
mv -f -- "$work/next.c" "$root/compiler/bootstrap.c"
