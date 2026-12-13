#!/usr/bin/env bash
# Stage-only conformance of a relocatable SDK, starting from an existing seed.
# No interpreter, Cargo, Rust compiler, or C++ compiler is used here.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
if [[ $# -lt 1 || $# -gt 2 ]]; then
    printf 'Usage: %s <bootstrap-compiler> [new-sdk-directory]\n' "$0" >&2
    exit 2
fi
seed=$(cd -- "$(dirname -- "$1")" && pwd -P)/$(basename -- "$1")
publish=
if [[ $# == 2 ]]; then publish=$(cd -- "$(dirname -- "$2")" && pwd -P)/$(basename -- "$2"); fi
work=$(mktemp -d)
work=$(cd -- "$work" && pwd -P)
trap 'rm -rf -- "$work"' EXIT
mkdir -- "$work/forbidden" "$work/project sources" "$work/build area" "$work/link libs"
cp -R -- "$root/examples/bootstrap_project/." "$work/project sources/"
cp -- "$root/examples/"backend_*.rn "$root/examples/ffi_linked.rn" "$root/examples/concurrency.rn" \
    "$root/examples/"{android_aot,array_arguments,bootstrap_eval_order,bootstrap_match,bootstrap_null_coalesce,bootstrap_text,conditions,countdown,control_flow,float_math,hello,manual_memory,owned_buffer,singularity_f64}.rn \
    "$work/"
cp -- "$root/tests/ffi_test_library.c" "$work/link libs/"

for tool in cargo rustc rustup c++ g++ clang++; do
    cat > "$work/forbidden/$tool" <<'SH'
#!/bin/sh
printf '%s\n' "$0" >> "$RAN_FORBIDDEN_LOG"
exit 97
SH
    chmod +x "$work/forbidden/$tool"
done
export RAN_FORBIDDEN_LOG=$work/forbidden.log
export PATH="$work/forbidden:$PATH" CARGO="$work/forbidden/cargo" \
    RUSTC="$work/forbidden/rustc" CXX="$work/forbidden/c++" RAN_CHECK_LEAKS=1

suffix=
windows=0
case $(uname -s) in
    MSYS*|MINGW*|CYGWIN*) suffix=.exe; windows=1 ;;
esac
host_path() {
    if (( windows )); then cygpath -am "$1"; else printf '%s\n' "$1"; fi
}

cd -- "$work/build area"
bash "$root/tools/singularity-install.sh" "$seed" "$work/initial SDK" >/dev/null
sdk="$work/relocated SDK"
mv -- "$work/initial SDK" "$sdk"
standalone=$sdk/bin/singularity
source=$sdk/share/singularity/bootstrap.rn
[[ $("$standalone" --version) == "Singularity standalone (Ran/C11) · Ran $(cat "$root/RAN_VERSION")" ]]

# check/emit-c must work even if CC is unavailable. Build the next generation
# with the actual system CC, install it in the same relocatable layout, and
# compare the compiler's self-translation before running conformance fixtures.
PATH="$sdk/bin:$PATH" CC=false singularity check "$source" >/dev/null
CC=false "$standalone" emit-c "$source" -o self-before.c >/dev/null
cmp -- "$root/compiler/bootstrap.c" self-before.c
"$standalone" build "$source" -o "next stage$suffix" >/dev/null
mv -f -- "next stage$suffix" "$sdk/lib/singularity/ran-bootstrap$suffix"
CC=false "$standalone" emit-c "$source" -o self-after.c >/dev/null
cmp -- self-before.c self-after.c

native_fixture() {
    local name=$1 expected=$2 actual
    actual=$("$standalone" run --check-leaks "../$name.rn" | tr -d '\r')
    if [[ $actual != "$expected" ]]; then
        printf '%s expected:\n%s\nActual:\n%s\n' "$name" "$expected" "$actual" >&2
        return 1
    fi
}
# shellcheck source=native-fixtures.sh
source "$root/tools/native-fixtures.sh"
run_native_fixtures
expected_fixture_file > bootstrap-demo.expected.c
cmp -- bootstrap-demo.expected.c bootstrap-demo.c

cat > lazy.rn <<'RN'
let mut current = 5;
fn effect() -> bool { print("not lazy"); return true; }
fn advance() -> i64 { current = 6; return current; }
fn main() {
    print(false && effect());
    print(true || effect());
    print(current + advance());
}
RN
lazy_output=$("$standalone" run lazy.rn | tr -d '\r')
[[ $lazy_output == $'false\ntrue\n11' ]]

"$standalone" build ../concurrency.rn -o "tasks$suffix" >/dev/null
same_lines() {
    diff -u <(printf '%s\n' "$1" | LC_ALL=C sort) <(printf '%s\n' "$2" | LC_ALL=C sort)
}
same_lines $'Main starts two workers:\nWorker A is running\n100\nWorker B is running\n200\nMain continues while workers run' \
    "$("./tasks$suffix" | tr -d '\r')"

# Native run preserves the caller's cwd, exact argument bytes (including an
# empty argument), and child failures; it does not publish a local executable.
cat > args.rn <<'RN'
import "process";
import "fs";
fn main() {
    let data = alloc_array(32);
    defer free(data);
    let first = argument_into(0, data);
    print(first);
    print(data[0]);
    print(argument_into(1, data));
    print(argument_into(2, data));
    let third = argument_into(3, data);
    print(third);
    print(argument_into(4, data));
    write_bytes("run-marker", data, 1);
}
RN
args_output=$("$standalone" run args.rn -- '/a path' '' --literal 'é' | tr -d '\r')
[[ $args_output == $'7\n47\n0\n9\n2\n-1' ]]
[[ -s run-marker && ! -e args && ! -e args.exe ]]
cat > leak.rn <<'RN'
fn main() { let leaked = alloc_array(1); }
RN
status=0
RAN_CHECK_LEAKS=0 "$standalone" run leak.rn --check-leaks > run.out 2> run.err || status=$?
[[ $status == 1 ]]
grep -F 'Ran leak detector: 1' run.err

mkdir -p -- 'arena example/include'
cp -- "$root/examples/arena_project/main.rn" 'arena example/'
cp -- "$sdk/share/singularity/include/arena.rh" 'arena example/include/'
arena_output=$("$standalone" run --check-leaks 'arena example' | tr -d '\r')
[[ $arena_output == $'cleanup\n42\ncleanup\n-1\nnot initialized\ntrue\ntrue\n79\nfalse\nfull\ntrue\ntrue\nfalse\n0' ]]

# Different enum declarations are nominally distinct across a call boundary.
cat > enum-mismatch.rn <<'RN'
enum A { Ok(i64) }
enum B { Ok(i64) }
fn consume(value: A) {}
fn main() { consume(B::Ok(1)); }
RN
status=0
CC=false "$standalone" run enum-mismatch.rn > run.out 2> run.err || status=$?
[[ $status == 1 && ! -s run.out ]]
grep -F 'error: incompatible type (Ran 107)' run.err

# Directory entry points, paths with spaces, default output naming, and a C
# library linked from the caller's relative search directory.
"$standalone" build '../project sources' >/dev/null
[[ $("../project sources/main$suffix" | tr -d '\r') == $'42\n3' ]]
"$standalone" emit-c '../project sources' >/dev/null
[[ -s '../project sources/main.c' && ! -e input.rn && ! -e output.c ]]

cc=${CC:-cc}
if (( windows )); then cc=${CC:-gcc}; fi
"$cc" -std=c11 -c "$(host_path "$work/link libs/ffi_test_library.c")" \
    -o "$(host_path "$work/link libs/library.o")"
"${AR:-ar}" rcs "$(host_path "$work/link libs/libran_stage_test.a")" \
    "$(host_path "$work/link libs/library.o")"
"$standalone" build ../ffi_linked.rn --link-search '../link libs' --link-lib ran_stage_test -o "linked$suffix" >/dev/null
[[ $("./linked$suffix" | tr -d '\r') == 42 ]]
ffi_output=$("$standalone" run ../ffi_linked.rn --link-search '../link libs' --link-lib ran_stage_test | tr -d '\r')
[[ $ffi_output == 42 ]]

# Compile a C translation unit into the program, with an explicit header path.
mkdir -p -- 'C headers'
printf '#define OFFSET 2\n' > 'C headers/native.h'
cat > 'direct native.c' <<'C'
#include <stdint.h>
#include "native.h"
int64_t ran_test_add(int64_t number) { return number + OFFSET; }
C
native_output=$("$standalone" run ../ffi_linked.rn --c-source 'direct native.c' --c-include 'C headers' | tr -d '\r')
[[ $native_output == 42 ]]
printf 'old binary\n' > previous
printf 'this is not C\n' > 'broken.c'
status=0
"$standalone" build ../ffi_linked.rn --c-source broken.c -o previous > driver.out 2> driver.err || status=$?
[[ $status != 0 && $(<previous) == 'old binary' && ! -s driver.out ]]
grep -F 'C compiler failed' driver.err

# An invalid source cannot invoke CC or overwrite a prior artifact. A failed
# linker also cannot overwrite it. Test both independently of the toolchain.
cat > "$work/failing cc" <<'SH'
#!/bin/sh
printf 'called\n' >> "$RAN_TEST_CC_LOG"
exit 37
SH
chmod +x "$work/failing cc"
export RAN_TEST_CC_LOG=$work/cc.log
printf 'old artifact\n' > preserved
printf 'let extra = missing;\n' > '../project sources/lib/extra.rh'
status=0
CC="$work/failing cc" "$standalone" build '../project sources' -o preserved > driver.out 2> driver.err || status=$?
[[ $status == 1 && ! -s driver.out && ! -e $RAN_TEST_CC_LOG && $(<preserved) == 'old artifact' ]]
grep -E 'project sources[/\\]lib[/\\]extra\.rh:1:13: error: unresolved or duplicate name \(Ran 106\)$' driver.err

status=0
CC="$work/failing cc" "$standalone" build ../backend_f64.rn -o preserved > driver.out 2> driver.err || status=$?
[[ $status == 37 && ! -s driver.out && $(<preserved) == 'old artifact' && $(<"$RAN_TEST_CC_LOG") == called ]]
grep -F 'C compiler failed with status 37' driver.err

cp -- ../backend_f64.rn ./entry.rn
status=0
"$standalone" emit-c entry.rn -o entry.rn > driver.out 2> driver.err || status=$?
[[ $status == 2 && ! -s driver.out ]]
cmp -- entry.rn ../backend_f64.rn

# A plausible but non-reproducible seed must not publish an SDK.
cat > divergent-seed.c <<'C'
#include <stdio.h>
int main(void) {
    const char *different =
        "#include <stdio.h>\n"
        "int main(void) { FILE *f = fopen(\"output.c\", \"wb\");\n"
        "if (!f) return 1; fputs(\"int main(void) { return 0; }\\n\", f);\n"
        "if (fclose(f)) return 1; puts(\"1\"); return 0; }\n";
    FILE *file = fopen("output.c", "wb");
    if (!file) return 1;
    fputs(different, file);
    if (fclose(file)) return 1;
    puts("1");
    return 0;
}
C
"$cc" -std=c11 "$(host_path "$PWD/divergent-seed.c")" -o "$(host_path "$work/divergent seed$suffix")"
status=0
bash "$root/tools/singularity-install.sh" "$work/divergent seed$suffix" "$work/rejected SDK" \
    > driver.out 2> driver.err || status=$?
[[ $status == 1 && ! -e "$work/rejected SDK" ]]
grep -F 'seed and successor did not produce identical C11' driver.err

bash "$root/tools/amber-check.sh" "$standalone"
bash "$root/tools/rnc-check.sh" "$standalone"
bash "$root/tools/stdlib-check.sh" "$standalone"

[[ ! -e $RAN_FORBIDDEN_LOG ]]
if [[ -n $publish ]]; then
    if [[ -e $publish || -L $publish ]]; then
        printf 'Singularity: SDK destination already exists: %s\n' "$publish" >&2
        exit 2
    fi
    mv -- "$sdk" "$publish"
fi
printf 'OK: relocatable Singularity SDK builds its successor and all shared backend fixtures without Rust/C++.\n'
