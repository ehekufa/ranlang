#!/usr/bin/env bash
# Test the installed CLI, not just the raw compiler's staging template.
set -euo pipefail
if [[ $# != 1 ]]; then printf 'Usage: %s <installed-singularity>\n' "$0" >&2; exit 2; fi
root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
sdk=$(cd -- "$(dirname -- "$1")" && pwd -P)/$(basename -- "$1")
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd -- "$work"

HOST_CC=false CC=false "$sdk" check "$root/examples/amber.rn" >/dev/null
"$sdk" emit-c "$root/examples/amber.rn" -o table.c >/dev/null
"$sdk" emit-c "$root/examples/amber.rn" -o again.c >/dev/null
cmp table.c again.c
grep -F 'static const int64_t rn_amber_cells_0[]' table.c
grep -F 'INT64_MIN,' table.c
if grep -E 'RN_AMBER_STAGE|rn_amber_step|rn_array_alloc\(4\)|rn_array_literal\(|rn_array_frozen_view|Amber fuse blown' table.c; then
    printf 'Build-time builder or runtime allocation survived Amber lowering\n' >&2; exit 1
fi
output=$("$sdk" run --check-leaks "$root/examples/amber.rn" | tr -d '\r')
[[ $output == $'46\n-4\n-9223372036854775808' ]]

# Plain frozen literals need neither a host compiler nor Amber staging C.
HOST_CC=false CC=false "$sdk" emit-c "$root/examples/amber_quick.rn" -o quick.c >/dev/null
grep -F 'static const int64_t rn_amber_cells_0[]' quick.c
if grep -E 'RN_AMBER_STAGE|rn_array_literal\(' quick.c; then exit 1; fi
[[ $(HOST_CC=false "$sdk" run "$root/examples/amber_quick.rn" | tr -d '\r') == $'21\n42' ]]

# An all-literal stage must still run the fuse, without fabricating an array
# allocation. The same array loop works inside an Amber predicate.
cat > literal-fuse.rn <<'RN'
amber table = [-2, 0, 42,] fuse increasing;
amber fn increasing(values: frozen [i64]) -> bool {
    let mut first = true;
    let mut last = 0;
    for value in values {
        if (!first && value <= last) { return false; }
        first = false;
        last = value;
    }
    return true;
}
fn main() { print(table[2]); }
RN
output=$("$sdk" run literal-fuse.rn | tr -d '\r')
[[ $output == 42 ]]
sed 's/\[-2, 0, 42,/[-2, 0, -1,/' literal-fuse.rn > rejected-literal.rn
printf 'previous\n' > literal.c
if "$sdk" emit-c rejected-literal.rn -o literal.c > diagnostic 2>&1; then exit 1; fi
grep -F 'Amber fuse blown: table (fuse increasing)' diagnostic
[[ $(<literal.c) == previous ]]

cat > each.rn <<'RN'
amber limits = [2, 5] fuse sorted;
amber fn sorted(values: frozen [i64]) -> bool { return values[0] < values[1]; }
fn main() {
    let input = [1, 2, 3, 4];
    for limit in limits {
        for value in input {
            if (value == 1) { continue; }
            if (value >= limit) { break; }
            print(value);
        }
    }
    let empty = [];
    for value in empty { print(0); }
    let value = 9;
    print(value);
}
RN
[[ $("$sdk" run each.rn --check-leaks | tr -d '\r') == $'2\n3\n4\n9' ]]

# Two imported images and a normal target-only C symbol. The host stage
# must neither link the target C file nor execute ordinary Ran code.
mkdir -p include
cat > include/frozen.rh <<'RN'
amber a: frozen [i64] = make(1) fuse is_forty;
amber fn make(out: [i64]) { out[0] = 40; }
amber fn is_forty(out: frozen [i64]) -> bool { return out[0] == 40; }
RN
cat > mixed.rn <<'RN'
import "include/frozen.rh";
amber b = make_two(1);
amber bonus = [-1, 1];
unsafe extern "C" { fn target_only() -> i64; }
amber fn make_two(out: [i64]) { out[0] = 2; }
fn main() {
    let a_view = a;
    let ffi = unsafe { target_only() };
    print(a_view[0] + b[0] + bonus[0] + bonus[1] + ffi);
}
RN
cat > target.c <<'C'
#include <stdint.h>
int64_t target_only(void) { return 1; }
C
output=$("$sdk" run mixed.rn --c-source target.c | tr -d '\r')
[[ $output == 43 ]]

reject() {
    local code=$1; shift
    printf '%s\n' "$@" > reject.rn
    if HOST_CC=false "$sdk" check reject.rn > diagnostic 2>&1; then
        printf 'Expected rejection: %s\n' "$*" >&2; exit 1
    fi
    grep -Eq "reject\.rn:[0-9]+:[0-9]+: error: .*\\(Ran $code\\)" diagnostic || { cat diagnostic >&2; exit 1; }
}
valid_decl='amber t: frozen [i64] = make(1);'
valid_builder='amber fn make(out: [i64]) { out[0] = 42; }'
reject 108 'amber t = [42]; fn main() { t[0] = 0; }'
reject 108 'amber t = [42]; fn main() { for value in t { value = 0; } }'
reject 107 'fn main() { let n = 1; for value in n { print(value); } }'
reject 115 'amber t = []; fn main() {}'
reject 115 'amber t = [false]; fn main() {}'
reject 108 "$valid_decl" "$valid_builder" 'fn main() { t[0] = 0; }'
reject 107 "$valid_decl" "$valid_builder" 'fn main() { let mut alias = t; alias[0] = 0; }'
reject 107 "$valid_decl" "$valid_builder" 'fn mutator(a: [i64]) { a[0] = 1; } fn main() { mutator(t); }'
reject 108 "$valid_decl" "$valid_builder" 'fn main() { free(t); }'
reject 115 "$valid_decl" 'amber fn make(out: [i64]) { print(1); } fn main() {}'
reject 115 'import "time";' "$valid_decl" 'amber fn make(out: [i64]) { out[0] = now_ms(); } fn main() {}'
reject 115 "$valid_decl" 'let mut n = 1;' 'amber fn make(out: [i64]) { n = 2; } fn main() {}'
reject 115 "$valid_decl" 'let n = 1;' 'amber fn make(out: [i64]) { out[0] = n; } fn main() {}'
reject 115 "$valid_decl" 'unsafe extern "C" { fn x() -> i64; }' 'amber fn make(out: [i64]) { out[0] = unsafe { x() }; } fn main() {}'
reject 115 "$valid_decl" 'amber fn make(out: [i64]) { make(out); } fn main() {}'
reject 115 "$valid_decl" 'fn effect() -> i64 { print(3); return 1; }' 'amber fn make(out: [i64]) { out[0] = effect(); } fn main() {}'
reject 115 "$valid_decl" "$valid_builder" 'fn main() { let t_copy = [0]; make(t_copy); }'
reject 115 'amber t: frozen [i64] = make(16385);' "$valid_builder" 'fn main() {}'
reject 115 "$valid_decl" 'amber fn make(n: i64) {} fn main() {}'

fused_decl='amber t: frozen [i64] = make(1) fuse validate;'
reject 116 "$fused_decl" "$valid_builder" 'fn main() {}'
reject 116 "$fused_decl" "$valid_builder" 'fn validate(a: frozen [i64]) -> bool { return true; } fn main() {}'
reject 116 "$fused_decl" "$valid_builder" 'amber fn validate(a: [i64]) -> bool { return true; } fn main() {}'
reject 116 "$fused_decl" "$valid_builder" 'amber fn validate(a: frozen [i64]) { } fn main() {}'
reject 108 "$fused_decl" "$valid_builder" 'amber fn validate(a: frozen [i64]) -> bool { a[0] = 0; return true; } fn main() {}'
reject 115 "$fused_decl" "$valid_builder" 'amber fn validate(a: frozen [i64]) -> bool { print(1); return true; } fn main() {}'

printf 'existing artifact\n' > preserved.c
if HOST_CC=false "$sdk" emit-c "$root/examples/amber.rn" -o preserved.c > diagnostic 2>&1; then exit 1; fi
grep -F 'Amber host compilation failed' diagnostic
[[ $(<preserved.c) == 'existing artifact' ]]

printf '%s\n' "$valid_decl" 'amber fn make(out: [i64]) { while (true) {} } fn main() {}' > budget.rn
HOST_CC=false "$sdk" check budget.rn >/dev/null
if "$sdk" emit-c budget.rn -o preserved.c > diagnostic 2>&1; then exit 1; fi
grep -F 'Amber: builder step budget exhausted' diagnostic
[[ $(<preserved.c) == 'existing artifact' ]]

printf '%s\n' "$valid_decl" 'amber fn make(out: [i64]) { out[0] = 9223372036854775807 + 1; } fn main() {}' > overflow.rn
if "$sdk" emit-c overflow.rn -o preserved.c > diagnostic 2>&1; then exit 1; fi
grep -F 'i64 overflow' diagnostic
[[ $(<preserved.c) == 'existing artifact' ]]

printf '%s\n' "$valid_decl" "$valid_builder" 'fn main() { print(t[1]); }' > bounds.rn
if "$sdk" run bounds.rn > diagnostic 2>&1; then exit 1; fi
grep -F 'frozen' diagnostic
# A rejected second table must not publish the first table's staged output.
cat > blown.rn <<'RN'
amber first: frozen [i64] = make(1);
amber second: frozen [i64] = make(1) fuse requires_positive;
amber fn make(out: [i64]) { out[0] = -1; }
amber fn requires_positive(out: frozen [i64]) -> bool { return out[0] > 0; }
fn main() {}
RN
HOST_CC=false "$sdk" check blown.rn >/dev/null
if "$sdk" emit-c blown.rn -o preserved.c > diagnostic 2>&1; then exit 1; fi
grep -F 'Amber fuse blown: second (fuse requires_positive)' diagnostic
[[ $(<preserved.c) == 'existing artifact' ]]

# An incorrect declared Cloudline length leaves a zero row. The real layout
# predicate must catch it before the target is compiled or an output replaced.
"$sdk" emit-c "$root/main.rn" -o cloudline.c >/dev/null
cp cloudline.c accepted.c
awk -v expected=expected-cell '
    /^amber sky:/ && match($0, /build_sky\([0-9]+\) fuse/) {
        first = RSTART + length("build_sky(")
        count = substr($0, first, RLENGTH - length("build_sky() fuse"))
        print count + 3 > expected
        $0 = substr($0, 1, first - 1) (count + 9) substr($0, first + length(count))
    }
    { print }
' "$root/main.rn" > broken-cloudline.rn
if "$sdk" emit-c broken-cloudline.rn -o cloudline.c > diagnostic 2>&1; then exit 1; fi
grep -F "Amber fuse blown: sky (fuse valid_platforms): cell[$(<expected-cell)] = 0" diagnostic
cmp accepted.c cloudline.c

# Zero is a valid failing index, not success. Bad predicate return values
# must be diagnosed without indexing outside the table or publishing data.
for result in -1 -2 0 1 -3; do
    printf '%s\n' "$fused_decl" "$valid_builder" \
        "amber fn validate(a: frozen [i64]) -> i64 { return $result; } fn main() { print(t[0]); }" > indexed.rn
    if [[ $result == -1 ]]; then
        [[ $("$sdk" run indexed.rn | tr -d '\r') == 42 ]]
        continue
    fi
    if "$sdk" emit-c indexed.rn -o preserved.c > diagnostic 2>&1; then exit 1; fi
    case $result in
        -2) tr -d '\r' < diagnostic | grep -Fx 'Amber fuse blown: t (fuse validate)' ;;
        0) grep -F 'Amber fuse blown: t (fuse validate): cell[0] = 42' diagnostic ;;
        *) grep -F "Amber fuse blown: t (fuse validate): invalid fuse result $result" diagnostic ;;
    esac
    [[ $(<preserved.c) == 'existing artifact' ]]
done

printf 'OK: Amber is reproducible, bounded, read-only, and separate from target code; a blown fuse preserves the artifact.\n'
