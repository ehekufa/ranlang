#!/usr/bin/env bash
# On Linux, check emitted C, DWARF line tables and series of debugger commands.
set -euo pipefail
if [[ $# != 1 ]]; then
    printf 'Usage: %s <installed-singularity>\n' "$0" >&2
    exit 2
fi
launcher=$(cd -- "$(dirname -- "$1")" && pwd -P)/$(basename -- "$1")
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
project=$work/'with "quotes" ёж'
mkdir -- "$project"
cd "$project"
cat > main.rn <<'RN'
import "helpers.rnc";
fn main() {
    print(increase(40));
}
RN
cat > helpers.rnc <<'RN'
fn increase(value: i64) -> i64 {
    let mut score = value + 1;
    score = score + 1;
    return score;
}
RN
if "$launcher" run . --debug > error 2>&1; then exit 1; fi
grep -Fq -- '--debug is supported once, for build or emit-c' error
CC=false "$launcher" emit-c main.rn --debug -o mapped.c >/dev/null
CC=false "$launcher" emit-c main.rn -o plain.c >/dev/null
grep -Eq '^#line 3 ".*/helpers\.rnc"$' mapped.c
grep -Eq '^#line 3 ".*/main\.rn"$' mapped.c
if grep -q '^#line' plain.c; then exit 1; fi
"$launcher" build main.rn --debug -o 'debug executable' >/dev/null
[[ $(./'debug executable') == 42 ]]
readelf --debug-dump=decodedline 'debug executable' > lines
readelf --debug-dump=info 'debug executable' > symbols
grep -Fq "$project/helpers.rnc:" lines
grep -Fq "$project/main.rn:" lines
grep -Eq '^helpers\.rnc[[:space:]]+3[[:space:]]+0x' lines
grep -Eq 'DW_AT_name.*rn_v_[0-9]+_score' symbols
if command -v gdb >/dev/null; then
    # Break before the assignment at helpers.rnc:3, when score is still 41.
    gdb -nx -batch -ex 'set disable-randomization off' -ex 'break helpers.rnc:3' \
        -ex run -ex 'info locals' --args './debug executable' > gdb.log 2>&1 \
        || { cat gdb.log >&2; exit 1; }
    grep -Eq 'Breakpoint 1, .*helpers\.rnc:3' gdb.log || { cat gdb.log >&2; exit 1; }
    grep -Eq 'rn_v_[0-9]+_score = 41$' gdb.log || { cat gdb.log >&2; exit 1; }
    printf 'GDB: stopped in helpers.rnc:3 and read score=41.\n'
fi
printf 'OK: debug build preserves Ran source paths, statement lines and local names in DWARF.\n'
