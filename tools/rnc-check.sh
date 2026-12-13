#!/usr/bin/env bash
# Test source-only class extensions through an installed Singularity SDK.
set -euo pipefail
if [[ $# != 1 ]]; then printf 'Usage: %s <installed-singularity>\n' "$0" >&2; exit 2; fi
sdk=$(cd -- "$(dirname -- "$1")/.." && pwd -P)
launcher=$sdk/bin/singularity
root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd -- "$work"
mkdir -p 'example with spaces/include'
cp -- "$root/examples/rnc_project/main.rn" 'example with spaces/'
cp -- "$sdk/share/singularity/include/vec2.rnc" 'example with spaces/include/'
CC=false "$launcher" check 'example with spaces' >/dev/null
CC=false "$launcher" emit-c 'example with spaces' -o first.c >/dev/null
CC=false "$launcher" emit-c 'example with spaces' -o second.c >/dev/null
cmp first.c second.c
[[ $("$launcher" run 'example with spaces' --check-leaks | tr -d '\r') == 25 ]]
# Only inspect the generated user code: the shared preamble still contains
# its normal array helpers even when no generated code uses arrays.
sed -n '/^struct rn_t_/,$p' first.c > class-code.c
test -s class-code.c
if grep -E 'rn_array_(alloc|literal|retain|release)\(|rn_refs_' class-code.c; then exit 1; fi

# Normal fn names and qualified names are independent; two classes can
# both declare new/inspect without overload or dynamic dispatch.
mv 'example with spaces/include' ./include
cat > types.rnc <<'RN'
import "include/vec2.rnc";
class Box { center: Vec2, size: i64 }
fn Box::new(center: Vec2) -> Box { return Box { center: center, size: 1 }; }
fn Box::inspect(self: Box) { print(self.center.x + self.size); }
fn Vec2::inspect(self: Vec2) { print(self.y); }
RN
cat > main.rn <<'RN'
import "types.rnc";
import "include/vec2.rnc";
fn new() -> i64 { return 3; }
fn main() {
    let pos = Vec2::new(new(), 5);
    let mut box = Box::new(pos);
    box.center.x = 7;
    Box::inspect(box);
    Vec2::inspect(pos);
    if Vec2::length_squared(Vec2 { x: 1, y: 2 }) == 5 {
        print(pos.x);
    }
}
RN
[[ $("$launcher" run main.rn | tr -d '\r') == $'8\n5\n3' ]]

reject() {
    local file=$1 code=$2
    if CC=false "$launcher" check "$file" > error 2>&1; then
        printf 'Expected rejection in %s\n' "$file" >&2
        exit 1
    fi
    grep -Eq "(Ran $code)\\)$" error || { cat error >&2; exit 1; }
}
reject types.rnc 117
printf '%s\n' 'class Invalid { value: i64 } fn main() {}' > plain.rn
reject plain.rn 117
printf '%s\n' 'import "include/vec2.rnc"; fn Vec2::new() {} fn main() {}' > plain.rn
reject plain.rn 117
printf '%s\n' 'import "include/vec2.rnc"; fn main() { Vec2::missing(); }' > plain.rn
reject plain.rn 106
printf '%s\n' 'import "include/vec2.rnc"; fn main() { new(1, 2); }' > plain.rn
reject plain.rn 106
printf '%s\n' 'import "include/vec2.rnc"; fn main() { Vec2::length_squared(1); }' > plain.rn
reject plain.rn 107
printf '%s\n' 'import "types.rnc"; fn main() {}' > plain.rn
printf '%s\n' 'class NoOwner { payload: [i64] }' > types.rnc
reject plain.rn 117
grep -E 'types\.rnc:1:' error
printf '%s\n' 'class A { value: i64 } fn A::f() {} fn A::f() {}' > types.rnc
reject plain.rn 106
printf 'OK: .rnc classes lower to C value types with statically resolved methods.\n'
