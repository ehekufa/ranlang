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

# Build a source-only project using the installed modules, with no local C files.
cat > build-python.rn <<'RN'
import "std:rnython";
fn main() {
    let result = rnython_run_with_i64_pair("python3", "- script.py", -9223372036854775807 - 1, 9223372036854775807);
    match result {
        RnythonResult::Exited(code) => { print(code); },
        _ => { print(-1); },
    }
}
RN
"$launcher" build build-python.rn --with-python -o 'python program' >/dev/null
[[ $(./'python program') == 7 ]]
[[ $("$launcher" run build-python.rn --with-python) == 7 ]]
if "$launcher" check build-python.rn --with-python > error 2>&1; then exit 1; fi
grep -Fq -- '--with-python is supported once, for build or run' error
if "$launcher" build build-python.rn --target android-arm64 --with-python > error 2>&1; then exit 1; fi
grep -Fq 'only for desktop Linux/macOS builds' error
if "$launcher" build build-python.rn --with-luajit "$work" "$work/missing.a" > error 2>&1; then exit 1; fi
grep -Fq 'LuaJIT header not found' error
if [[ $# == 3 ]]; then
    cat > build-both.rn <<'RN'
import "std:rnua";
import "std:rnython";
fn main() {
    print(rnua_run_text("assert(jit.status()); print(6 * 7)") == RnuaResult::Done);
    match rnython_run_with_i64_pair("python3", "- script.py", -9223372036854775807 - 1, 9223372036854775807) {
        RnythonResult::Exited(code) => { print(code); },
        _ => { print(-1); },
    }
}
RN
    CC=false "$launcher" check build-both.rn >/dev/null
    if "$launcher" build build-both.rn --with-luajit "$headers" "$work/missing.a" > error 2>&1; then exit 1; fi
    grep -Fq 'LuaJIT library file does not exist' error
    "$launcher" build build-both.rn --with-python --with-luajit "$headers" "$library" -o 'both bridges' >/dev/null
    [[ $(./'both bridges') == $'42\ntrue\n7' ]]
    [[ $("$launcher" run build-both.rn --with-luajit "$headers" "$library" --with-python) == $'42\ntrue\n7' ]]
fi
printf 'SDK add-on flags: native build and run verified\n'
