#!/usr/bin/env bash
# Rebuild from the portable C11 snapshot and verify self-hosting.
set -euo pipefail
if [[ $# -gt 1 ]]; then
    printf 'Usage: %s [new-sdk-directory]\n' "$0" >&2
    exit 2
fi
invocation=$PWD
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cc=${CC:-cc}

compile_c() {
    local source=$1 binary=$2
    shift 2
    local -a libraries=(-pthread -lm)
    if [[ $(uname -s) == Linux ]]; then libraries+=(-ldl); fi
    "$cc" -std=c11 -O2 -ffp-contract=off -Werror -Werror=return-type -I "$root/runtime" \
        "$source" "$root/runtime/ran_runtime.c" "$@" "${libraries[@]}" -o "$binary"
}

emit() {
    local binary=$1 source=$2 reply code line column origin
    cp -- "$source" input.rn
    rm -f -- output.c error.path
    reply=$(RAN_CHECK_LEAKS=1 "./$binary") || return 1
    if [[ $reply != 1 || ! -s output.c ]]; then
        {
            IFS= read -r code
            IFS= read -r line || line=
            IFS= read -r column || column=
        } <<< "$reply"
        if [[ $code =~ ^(10[1-9]|11[0-7])$ && $line =~ ^[0-9]+$ && $column =~ ^[0-9]+$ ]]; then
            origin=$(cat error.path)
            if [[ $origin == input.rn ]]; then origin=$source; fi
            printf '%s:%s:%s: bootstrap error %s\n' "$origin" "$line" "$column" "$code" >&2
        else
            printf '%s: bootstrap produced no C output (%s)\n' "$source" "$reply" >&2
        fi
        return 1
    fi
}

cd "$root"
# Pinned console and artifact expectations: the bootstrap gate never runs a VM.
expected=$'bootstrap core\n13\ntyped\ntrue\n12\n5\n8\nupdated\ntrue\ntrue\n31\n1\n11\nstep\n42\nparsed\ntrue\nparsed\n7\n19'
expected_cleanup=$'second\nnested\n4\ninner\n99\n7\nbare\n23\n2\n1\n2\n0\n1\n2\n3\narm\nroot'
expected_float=$'2\n1.5\n1\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\ntrue\n2.5'
expected_arrays=$'10\n10\n21\n10\n10\n11\n42\n7'
expected_step=$'9\ntrue\n4\n5\ntrue\n3\n3\nfalse\n1.5\n5\ntrue\n3\n9\ntrue\n4\n15\n5\n15'
expected_literals=$'1\n11\n30\n42\n0\n1\n2'
expected_unicode=$'45\nПривет, 世界 🦀7 ??/'
expected_time=$'true\ntrue\ntrue'
expected_ffi=7
expected_project=$'42\n3'
expected_concurrency=$'Main starts two workers:\nMain continues while workers run\nWorker A is running\n100\nWorker B is running\n200'
bash tools/singularity-seed.sh "$work/stage1"
cd "$work"
seed="$root/compiler/bootstrap.rn"

emit stage1 "$seed"
mv output.c stage2.c
cmp -- "$root/compiler/bootstrap.c" stage2.c
compile_c stage2.c stage2
emit stage2 "$seed"
mv output.c stage3.c
cmp stage2.c stage3.c
compile_c stage3.c stage3
emit stage3 "$seed"
cmp stage3.c output.c

build_fixture() {
    local fixture=$1
    shift
    emit stage2 "$fixture"
    mv output.c fixture-stage2.c
    emit stage3 "$fixture"
    cmp fixture-stage2.c output.c
    compile_c output.c fixture "$@"
}

compare_fixture() {
    local fixture=$1 expected_output=$2 actual
    build_fixture "$fixture"
    actual=$(RAN_CHECK_LEAKS=1 ./fixture)
    [[ $actual == "$expected_output" ]] || {
        printf '%s expected:\n%s\nActual:\n%s\n' "$fixture" "$expected_output" "$actual" >&2
        return 1
    }
}

compare_fixture "$root/examples/bootstrap_core.rn" "$expected"
compare_fixture "$root/examples/bootstrap_defer.rn" "$expected_cleanup"
compare_fixture "$root/examples/bootstrap_f64.rn" "$expected_float"
compare_fixture "$root/examples/bootstrap_arrays.rn" "$expected_arrays"
compare_fixture "$root/examples/step_undo.rn" "$expected_step"
compare_fixture "$root/examples/bootstrap_array_literals.rn" "$expected_literals"
compare_fixture "$root/examples/bootstrap_unicode.rn" "$expected_unicode"
# Neither the host compiler's identifier rules nor its source charset matter.
LC_ALL=C tr -d '\000-\177' < output.c > non-ascii
[[ ! -s non-ascii ]]

compare_fixture "$root/examples/bootstrap_time.rn" "$expected_time"
compare_fixture "$root/examples/ffi_strlen.rn" "$expected_ffi"

emit stage2 "$root/examples/ffi_linked.rn"
mv output.c linked-stage2.c
emit stage3 "$root/examples/ffi_linked.rn"
cmp linked-stage2.c output.c
compile_c output.c ffi-linked "$root/tests/ffi_test_library.c"
[[ $(RAN_CHECK_LEAKS=1 ./ffi-linked) == 42 ]]

native_fixture() { compare_fixture "$root/examples/$1.rn" "$2"; }
# shellcheck source=native-fixtures.sh
source "$root/tools/native-fixtures.sh"
run_native_fixtures
expected_fixture_file > bootstrap-demo.expected.c
cmp -- bootstrap-demo.expected.c bootstrap-demo.c

same_lines() {
    diff -u <(printf '%s\n' "$1" | LC_ALL=C sort) <(printf '%s\n' "$2" | LC_ALL=C sort)
}

build_fixture "$root/examples/concurrency.rn"
concurrency=$(RAN_CHECK_LEAKS=1 ./fixture)
same_lines "$expected_concurrency" "$concurrency"
printf '%s\n' "$concurrency" | awk '
    /^Main starts two workers:$/ { main = NR }
    /^Main continues while workers run$/ { tail = NR }
    /^Worker A is running$/ { a = NR }
    /^Worker B is running$/ { b = NR }
    /^100$/ { a_done = NR }
    /^200$/ { b_done = NR }
    END { exit !(main == 1 && tail > main && a > main && b > main && a_done > a && b_done > b) }
'

build_fixture "$root/examples/bootstrap_spawn.rn"
expected_tasks=$'main starts\nmain returns\nmain cleanup\nworker one\n3\nworker two\n5'
same_lines "$expected_tasks" "$(RAN_CHECK_LEAKS=1 ./fixture)"
cp output.c tasks.c
cat > stop-before-task.rn <<'RAN'
fn main() {
    if (true) { return; }
    spawn { print("not started"); }
}
RAN
build_fixture stop-before-task.rn
[[ -z $(RAN_CHECK_LEAKS=1 ./fixture) ]]
# Redirect only the generated unit; the runtime and test hooks still use
# the real thread functions. This does not depend on linker interposition.
cat > injected-tasks.c <<'C'
#define rn_spawn rn_test_spawn
#define rn_await rn_test_await
#include "tasks.c"
C
compile_c injected-tasks.c task-failures "$root/tests/bootstrap_task_failures.c"
status=0
RAN_CHECK_LEAKS=1 RAN_TEST_FAIL_SPAWN=1 ./task-failures > task.out 2> task.err || status=$?
[[ $status == 1 ]]
same_lines $'main starts\nmain cleanup\nworker one\n3' "$(cat task.out)"
[[ $(cat task.err) == $'Ran test: worker launch failed\nRan test: worker joined' ]]

status=0
RAN_CHECK_LEAKS=1 RAN_TEST_FAIL_JOIN=1 ./task-failures > task.out 2> task.err || status=$?
[[ $status == 1 ]]
same_lines "$expected_tasks" "$(cat task.out)"
[[ $(cat task.err) == $'Ran test: worker joined\nRan test: worker joined' ]]

mkdir ffi-project
(
    cd ffi-project
    ln -s ../stage2 stage2
    ln -s ../stage3 stage3
    mkdir include
    if [[ $(uname -s) == Darwin ]]; then
        lib=libran_bootstrap_ffi.dylib
        "$cc" -std=c11 -dynamiclib "$root/tests/bootstrap_ffi_library.c" -o "$lib"
    else
        lib=libran_bootstrap_ffi.so
        "$cc" -std=c11 -fPIC -shared "$root/tests/bootstrap_ffi_library.c" -o "$lib"
    fi
    cat > include/native.rh <<RAN
unsafe extern "C" from "./$lib" {
    fn ran_ffi_answer() -> i64;
    fn ran_ffi_mixed(a: i64, first: *const u8, b: i64, c: i64, second: *const u8, d: i64) -> i64;
}
RAN
    cat > main.rn <<'RAN'
import "include/native.rh";

fn communicate() -> i64 {
    defer print(unsafe { ran_ffi_answer() });
    return unsafe { ran_ffi_mixed(-5, "Ran", 7, -2, "тест", 3) };
}

fn main() { print(communicate()); }
RAN
    compare_fixture main.rn $'67\n58'

    # Resolution failure is a regular diagnostic and exit, not an abort.
    mv "$lib" hidden-library
    status=0
    RAN_CHECK_LEAKS=1 ./fixture > missing.out 2> missing.err || status=$?
    [[ $status == 1 && ! -s missing.out ]]
    grep -Fx "Ran FFI: unable to resolve \`ran_ffi_mixed\` from \`./$lib\`" missing.err
)

mkdir project
cp -R -- "$root/examples/bootstrap_project/." project/
(
    cd project
    ln -s ../stage2 stage2
    ln -s ../stage3 stage3
    compare_fixture main.rn "$expected_project"
    # The C11 seed must also resolve imports and emit exactly the same C.
    cp output.c native.c
    rm output.c
    test "$(RAN_CHECK_LEAKS=1 ../stage1)" = 1
    cmp native.c output.c

    reject_project() {
        local expected=$1
        if emit stage3 main.rn 2> diagnostic; then
            printf 'Unexpected project C output\n' >&2
            return 1
        fi
        grep -Fx "$expected" diagnostic || { cat diagnostic >&2; return 1; }
        test ! -e output.c
    }

    printf '\nlet extra = absent;\n' > lib/extra.rh
    reject_project 'lib/extra.rh:2:13: bootstrap error 106'
    printf 'let extra = 11;\nfn unfinished() {\n' > lib/extra.rh
    reject_project 'lib/extra.rh:3:1: bootstrap error 102'
    printf 'import "values.rn";\n' > lib/extra.rh
    reject_project 'lib/extra.rh:1:8: bootstrap error 111'
    printf 'import "../outside.rh";\n' > lib/extra.rh
    reject_project 'lib/extra.rh:1:8: bootstrap error 105'
    printf 'import "/absolute.rh";\n' > lib/extra.rh
    reject_project 'lib/extra.rh:1:8: bootstrap error 105'
    printf 'import "missing.rh";\n' > lib/extra.rh
    reject_project 'lib/extra.rh:1:8: bootstrap error 105'
    printf 'let extra = 11;\nfn main() {}\n' > lib/extra.rh
    reject_project 'lib/extra.rh:2:4: bootstrap error 109'
    rm lib/extra.rh
    ln -s ../include/common.rh lib/extra.rh
    reject_project 'lib/values.rn:2:8: bootstrap error 105'
    rm lib/extra.rh
    dd if=/dev/zero of=lib/extra.rh bs=262144 count=1 2>/dev/null
    reject_project 'lib/values.rn:2:8: bootstrap error 103'
)

cli_project='explicit проект'
cli_source="$cli_project/вход с пробелом.rn"
mkdir -- "$cli_project"
cp -R -- "$root/examples/bootstrap_project/." "$cli_project/"
mv -- "$cli_project/main.rn" "$cli_source"
rm -f -- input.rn output.c error.path
[[ $(RAN_CHECK_LEAKS=1 ./stage1 "$work/$cli_source") == 1 ]]
mv -- output.c explicit-stage1.c
[[ $(RAN_CHECK_LEAKS=1 ./stage2 "./$cli_source") == 1 ]]
cmp explicit-stage1.c output.c
rm -- output.c
[[ $(RAN_CHECK_LEAKS=1 ./stage3 "$cli_source") == 1 ]]
cmp explicit-stage1.c output.c
compile_c output.c explicit-project
[[ $(RAN_CHECK_LEAKS=1 ./explicit-project) == "$expected_project" ]]
[[ ! -e input.rn && ! -e "$cli_project/output.c" ]]

rm -- output.c
printf 'let extra = неизвестно;\n' > "$cli_project/lib/extra.rh"
[[ $(RAN_CHECK_LEAKS=1 ./stage3 "$cli_source") == $'106\n1\n13' ]]
[[ $(cat error.path) == "$cli_project/lib/extra.rh" && ! -e output.c ]]
[[ $(RAN_CHECK_LEAKS=1 ./stage3 "$cli_source" unexpected) == $'112\n1\n1' ]]
[[ $(cat error.path) == "$cli_source" && ! -e output.c ]]
[[ $(RAN_CHECK_LEAKS=1 ./stage3 "$cli_project/не существует.rn") == $'105\n1\n1' ]]
[[ $(cat error.path) == "$cli_project/не существует.rn" && ! -e output.c ]]

# A rejected input must fail in the Ran frontend (before invoking the C compiler),
# carry its exact source location, and leave no C output.
reject() {
    local location=$1 code=$2 source=$3
    printf '%s\n' "$source" > bad.rn
    if emit stage3 bad.rn 2> diagnostic; then
        printf 'Unexpected C output for: %s\n' "$source" >&2
        return 1
    fi
    grep -Fx "bad.rn:$location: bootstrap error $code" diagnostic || { cat diagnostic >&2; return 1; }
    test ! -e output.c
}

reject 1:31 106 'fn main() { let а = 1; print(нет); }'
reject 1:17 101 'fn main() { let 🦀 = 1; }'
reject 1:17 101 $'fn main() { let \xc0\xaf = 1; }'
reject 1:20 101 $'fn main() { print("\xed\xa0\x80"); }'
reject 1:4 101 $'// \xf4\x90\x80\x80'
reject 1:4 101 $'// \xe2\x82'
reject 1:13 101 'fn main() { @ }'
reject 2:13 102 $'fn main() {\n    let x = ;\n}'
reject 1:8 105 $'import "module.rh";\nfn main() {}'
reject 1:19 106 'fn main() { print(missing); }'
reject 1:39 106 'fn main() { { let hidden = 7; } print(hidden); }'
reject 1:17 107 'fn main() { let name: str = null; }'
reject 1:17 107 'fn main() { let number: i64 = null; }'
# Owned buffers and their argument borrows cannot escape, be freed manually,
# alias a legacy [i64], or be used as mutable borrows.
reject 1:36 108 'fn main() { let x = buffer(1); let y = x; }'
reject 1:36 108 'fn main() { let mut x = buffer(1); x = buffer(2); }'
reject 1:37 108 'fn main() { let x = buffer(1); free(x); }'
reject 1:13 108 'fn main() { buffer(1); }'
reject 1:5 108 'let x = buffer(1); fn main() {}'
reject 1:32 108 'fn main() { let x = buffer(1); x[0] = 2; }'
reject 1:32 108 'fn main() {} fn f(x: buffer) { x[0] = 2; }'
reject 1:36 108 'fn main() {} fn f(x: buffer) { let alias = x; }'
reject 1:15 107 'fn main() { f(buffer(1)); } fn f(x: buffer) {}'
reject 1:15 107 'fn main() { f([1]); } fn f(x: buffer) {}'
reject 1:24 106 'fn main() {} fn f() -> buffer { let x = buffer(1); return x; }'
reject 1:21 106 'struct Box { value: buffer, } fn main() {}'
reject 1:75 107 'struct Box { value: [i64], } fn main() { let x = buffer(1); let y = Box { value: x }; }'
reject 1:37 107 'fn main() { let x = buffer(1); take(x); } fn take(x: [i64]) {}'
reject 1:42 106 'fn main() { { let x = buffer(1); } print(x[0]); }'
reject 1:28 107 'fn main() { let b = buffer(true); }'
reject 1:44 108 'fn main() { let x = buffer(1); buffer_fill(x, 7); }'
reject 1:34 108 'fn read(x: buffer) { buffer_fill(x, 7); } fn main() {}'
reject 1:42 108 'fn main() { let mut x = [0]; buffer_fill(x, 7); }'
reject 1:25 108 'fn main() { buffer_fill(buffer(1), 7); }'
reject 1:51 107 'fn main() { let mut x = buffer(1); buffer_fill(x, true); }'
reject 1:44 107 'fn main() { let mut x = buffer(1); let y = buffer_fill(x, 7); }'
reject 1:30 107 'fn main() { print(buffer_len([1])); }'
reject 1:30 107 'fn main() { print(buffer_len(buffer(1))); }'
reject 1:17 107 'fn main() { if (4) {} }'
reject 1:16 107 'fn main() { if 4 {} }'
reject 1:19 107 'fn main() { while 4 {} }'
reject 1:33 107 'fn main() { if false {} else if 4 {} }'
reject 1:21 102 'fn main() { if true print(1); }'
reject 1:24 102 'fn main() { while true break; }'
reject 1:22 102 'fn main() { if (true {} }'
reject 1:20 102 'fn main() { if true) {} }'
reject 1:24 108 'fn main() { let x = 1; x = 2; }'
reject 1:18 109 'fn main() { work(); } fn work(x: i64) {}'
reject 1:18 107 'fn main() { work(false); } fn work(x: i64) {}'
reject 1:13 109 'fn main() { continue; }'
reject 1:39 108 'fn main() {} fn drop(a: [i64]) { free(a); }'
reject 1:19 110 'fn main() { print(text_byte_len("x")); }'
reject 1:20 106 'struct T { x: i64, x: bool } fn main() {}'
reject 1:51 106 'struct T { x: i64 } fn main() { let t = T { x: 1, z: 2 }; }'
reject 1:51 106 'struct T { x: i64 } fn main() { let t = T { x: 1, x: 2 }; }'
reject 1:59 109 'struct T { x: i64, y: bool } fn main() { let t = T { x: 1 }; }'
reject 1:45 107 'struct T { x: i64 } fn main() { let t = T { x: false }; }'
reject 1:20 106 'struct T { nested: T } fn main() {}'
reject 1:61 106 'struct T { x: i64 } fn main() { let t = T { x: 1 }; print(t.missing); }'
reject 1:63 107 'struct T { x: i64 } fn main() { let mut t = T { x: 1 }; t.x = false; }'
reject 1:53 108 'struct T { x: i64 } fn main() { let t = T { x: 1 }; t.x = 2; }'
reject 1:13 106 'enum E { A, A } fn main() {}'
reject 1:37 106 'enum E { A } fn main() { let x = E::B; }'
reject 1:50 107 'enum E { A } enum F { A } fn main() { print(E::A == F::A); }'
reject 1:51 107 'enum E { A, B } fn main() { let mut x = E::A; x = 0; }'
reject 1:41 107 'enum E { A } enum F { A } fn main() { f(F::A); } fn f(x: E) {}'
reject 1:13 102 'enum E { A([bool]) } fn main() {}'
reject 1:26 106 'struct E { x: i64 } enum E { A } fn main() {}'
reject 1:72 109 'enum Light { Off, On } fn main() { match Light::Off { Light::Off => {} } }'
reject 1:44 109 'fn main() { let n = match true { true => 1 }; }'
reject 1:38 109 'fn main() { let n = match 2 { 2 => 1 }; }'
reject 1:51 107 'fn main() { let n = match false { true => 1, _ => "bad" }; }'
reject 1:28 106 'fn main() { match 0 { -0 | 0 => {} } }'
reject 1:36 106 'fn main() { match "a" { "a" => {}, "a" => {} } }'
reject 1:58 107 'enum A { Yes } enum B { Yes } fn main() { match A::Yes { B::Yes => {} } }'
reject 1:28 109 'fn main() { match true { _ | true => {} } }'
reject 1:22 109 'fn main() { match 0 {} }'
reject 1:44 107 'enum E { A(i64) } fn main() { let e = E::A(true); }'
reject 1:43 109 'enum E { A(i64) } fn main() { let e = E::A; }'
reject 1:47 109 'enum E { A(i64) } fn main() { let e = E::A(1, 2); }'
reject 1:52 109 'enum E { A(i64) } fn main() { match E::A(1) { E::A() => {} } }'
reject 1:67 106 'enum E { A(i64, bool) } fn main() { match E::A(1, true) { E::A(x, x) => {} } }'
reject 1:47 109 'enum E { A(i64), B } fn main() { match E::B { E::A(x) | E::B => {} } }'
reject 1:65 109 'enum E { A(i64), B(i64) } fn main() { match E::A(1) { E::A(_) | E::B(x) => {} } }'
reject 1:23 108 'fn change(a: [i64]) { a = [1]; } fn main() {}'
reject 1:72 107 'enum E { A([i64]) } fn main() { let a = [1]; let e = match true { _ => E::A(a) }; }'
reject 1:45 107 'enum E { A([i64]) } fn main() {} fn display(e: E) {}'
reject 1:37 107 'enum E { A([i64]) } fn main() {} fn make() -> E { let a = [1]; return E::A(a); }'
reject 1:60 108 'enum E { A(i64) } fn main() { match E::A(1) { E::A(x) => { x = 2; } } }'
reject 1:69 106 'enum E { A(i64) } fn main() { match E::A(1) { E::A(x) => {} } print(x); }'
reject 1:63 106 'enum E { A(i64) } fn main() { let x = 0; match E::A(1) { E::A(x) => {} } }'
reject 1:21 109 'fn main() { defer { return; } }'
reject 1:34 109 'fn main() { while (true) { defer break; } }'
reject 1:36 109 'fn main() { while (true) { defer { continue; } } }'
reject 1:25 106 'fn main() { defer print(later); let later = 0; }'
reject 1:19 101 'fn main() { print(1e+); }'
reject 1:19 101 'fn main() { print(1.7976931348623159e308); }'
reject 1:19 101 'fn main() { print(01e99999999999999); }'
reject 1:23 107 'fn main() { print(1.0 + 2); }'
reject 1:21 107 'fn main() { print(1 < 2.0); }'
reject 1:17 107 'fn main() { if (1.0) {} }'
reject 1:19 110 'fn main() { print(sqrt(4.0)); }'
reject 1:39 107 'import "math"; fn main() { print(sqrt(4)); }'
reject 1:25 107 'fn main() { print(match 1.0 { _ => 0 }); }'
reject 1:54 107 'fn main() { print(match true { true => 1.0, false => 0 }); }'
reject 1:47 107 'struct S { a: [i64] } fn main() { let s = S { a: alloc_array(1) }; }'
reject 1:46 107 'enum E { A([i64]) } fn main() { let e = E::A(alloc_array(1)); }'
reject 1:53 108 'fn main() { let a = alloc_array(1); let b = a; free(b); }'
reject 1:15 113 'unsafe extern "Rust" { fn ping() -> i64; } fn main() {}'
reject 1:24 113 'unsafe extern "C" from "" { fn ping() -> i64; } fn main() {}'
reject 1:24 113 'unsafe extern "C" { fn имя() -> i64; } fn main() {}'
reject 1:33 107 'unsafe extern "C" { fn ping(a: *mut u8) -> i64; } fn main() {}'
reject 1:34 107 'unsafe extern "C" { fn ping() -> f64; } fn main() {}'
reject 1:42 106 'unsafe extern "C" { fn ping() -> i64; fn ping() -> i64; } fn main() {}'
reject 1:44 106 'unsafe extern "C" { fn ping() -> i64; } fn ping() {} fn main() {}'
reject 1:77 109 'unsafe extern "C" { fn ping(a: i64, b: i64, c: i64, d: i64, e: i64, f: i64, g: i64) -> i64; } fn main() {}'
reject 1:59 113 'unsafe extern "C" { fn ping() -> i64; } fn main() { print(ping()); }'
reject 1:79 113 'unsafe extern "C" { fn ping() -> i64; } fn main() { print(unsafe { ping() > 1 && true }); }'
reject 1:85 107 'unsafe extern "C" { fn ping(x: *const u8) -> i64; } fn main() { print(unsafe { ping(0) }); }'
reject 1:79 109 'unsafe extern "C" { fn ping(x: i64) -> i64; } fn main() { print(unsafe { ping() }); }'
reject 1:19 110 'fn main() { print(now_ms()); }'
reject 1:22 107 'fn main() { let a = [true]; }'
reject 1:31 108 'fn main() { let a = [1]; free(a); }'
reject 1:27 108 'fn main() { if (array_len([1]) == 1) {} }'
reject 1:27 114 'fn main() { spawn { print([1]); } }'
reject 1:43 114 'let global = 1; fn main() { spawn { print(global); } }'
reject 1:38 114 'fn main() { let x = 1; spawn { print(x); } }'
reject 1:21 114 'fn main() { spawn { spawn {} } }'
reject 1:21 114 'fn main() { spawn { let n = 1; } }'
reject 1:27 114 'fn main() { spawn { print(match true { _ => 1 }); } }'
reject 1:59 114 'fn value() -> i64 { return 7; } fn main() { spawn { print(value()); } }'
reject 1:27 114 'fn main() { spawn { print(array_len(alloc_array(1))); } }'
reject 1:90 114 'unsafe extern "C" { fn strlen(x: *const u8) -> i64; } fn main() { spawn { print(unsafe { strlen("x") }); } }'
reject 1:19 114 'fn main() { defer spawn {} }'
reject 1:13 114 'fn task() { spawn {} } fn main() {}'
reject 1:53 114 'fn main() { for (let mut i = 0; i < 2; i = i + 1) { spawn {} } }'
worker_limit=$'fn main() {\n'
for ((i = 0; i < 65; i++)); do worker_limit+=$'spawn {}\n'; done
reject 66:1 103 "$worker_limit}"


printf 'fn main() { print(9223372036854775807 + 1); }\n' > overflow.rn
emit stage3 overflow.rn
compile_c output.c overflow
status=0
./overflow > arithmetic.out 2> arithmetic.err || status=$?
test "$status" = 1
grep -F 'i64 overflow' arithmetic.err
printf 'fn main() { let a = alloc_array(1); free(a); free(a); }\n' > double-free.rn
emit stage3 double-free.rn
compile_c output.c double-free
status=0
./double-free > arrays.out 2> arrays.err || status=$?
test "$status" = 1
grep -F 'Ran array:' arrays.err

cat > array-after-free.rn <<'RAN'
enum E { Value([i64]), }
fn main() {
    let owned = alloc_array(1);
    let saved = E::Value(owned);
    match saved {
        E::Value(items) => {
            free(owned);
            print(items[0]);
        }
    }
}
RAN
emit stage3 array-after-free.rn
compile_c output.c array-after-free
status=0
./array-after-free > alias.out 2> alias.err || status=$?
test "$status" = 1
grep -Fx 'Ran array: обращение к освобождённому массиву' alias.err

printf 'fn main() { let x = buffer(2); print(x[2]); }\n' > buffer-bounds.rn
emit stage3 buffer-bounds.rn
compile_c output.c buffer-bounds
status=0
./buffer-bounds > buffer.out 2> buffer.err || status=$?
test "$status" = 1
grep -Fx 'Ran buffer: index out of bounds' buffer.err

printf 'fn main() { let x = buffer(-1); print(array_len(x)); }\n' > buffer-size.rn
emit stage3 buffer-size.rn
compile_c output.c buffer-size
status=0
./buffer-size > buffer.out 2> buffer.err || status=$?
test "$status" = 1
grep -Fx 'Ran buffer: length must be within 0..1000000' buffer.err

printf 'OK: stage2 and stage3 rebuild themselves and emit identical C11.\nOK: core, defer, f64, array, Unicode, time, FFI, spawn and project fixtures pass; shared fixtures match their expected native outputs.\n'

(cd -- "$invocation" && bash "$root/tools/singularity-check.sh" "$work/stage1" "$@")
