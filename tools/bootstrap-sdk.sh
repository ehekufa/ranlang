#!/usr/bin/env bash
set -euo pipefail
if [[ $# != 1 ]]; then printf 'Usage: %s <new-sdk-directory>\n' "$0" >&2; exit 2; fi
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
case $(uname -s) in MSYS*|MINGW*|CYGWIN*) suffix=.exe ;; *) suffix= ;; esac
bash "$root/tools/singularity-seed.sh" "$work/seed$suffix"
bash "$root/tools/singularity-install.sh" "$work/seed$suffix" "$1"
