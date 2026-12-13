#!/usr/bin/env bash
# Use the SDK as installed, from a project with no copied library sources.
set -euo pipefail
if [[ $# != 1 ]]; then printf 'Usage: %s <installed-singularity>\n' "$0" >&2; exit 2; fi
sdk=$(cd -- "$(dirname -- "$1")/.." && pwd -P)
root=$(cd -- "$(dirname -- "$0")/.." && pwd -P)
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$work"
cp -R "$sdk" 'relocated Ran SDK'
launcher="$PWD/relocated Ran SDK/bin/singularity"
mkdir 'clean project'
cd 'clean project'
cp "$root/examples/sdk_std.rn" main.rn
CC=false "$launcher" check . >/dev/null
[[ $("$launcher" run . --check-leaks | tr -d '\r') == 25 ]]

# Identical relative paths can still refer to two different source roots.
mkdir std
printf 'fn local_color() -> i64 { return 4; }\n' > std/color.rnc
cat > main.rn <<'RN'
import "std:canvas";
import "std:color";
import "std/color.rnc";
import "std:arena";
fn main() {
    let storage = alloc_array(3);
    defer free(storage);
    let ok = arena_init(storage);
    let shape = Canvas { width: 1, height: 1, offset: 0 };
    let color = RGB { r: 0, g: 0, b: 38 };
    print(ok && Canvas::valid(shape, storage));
    print(RGB::pack(color) + local_color());
}
RN
[[ $("$launcher" run . --check-leaks | tr -d '\r') == $'true\n42' ]]
for module in missing ../vec2 ''; do
    printf 'import "std:%s"; fn main() {}\n' "$module" > rejected.rn
    if CC=false "$launcher" check rejected.rn > diagnostic 2>&1; then exit 1; fi
    grep -E 'rejected\.rn:1:8: error: .*\(Ran 105\)' diagnostic
done

# Errors originating inside an SDK module open the SDK file, not the project.
printf 'fn corrupt() -> i64 { return missing; }\n' > '../relocated Ran SDK/share/singularity/std/corrupt.rnc'
printf 'import "std:corrupt"; fn main() {}\n' > rejected.rn
if CC=false "$launcher" check rejected.rn > diagnostic 2>&1; then exit 1; fi
grep -E 'relocated Ran SDK[/\\]share[/\\]singularity[/\\]std[/\\]corrupt\.rnc:1:.*\(Ran 106\)' diagnostic
# Binary bytes, empty success, recoverable failures and unchanged buffers.
printf 'A\0B' > проверка.bin
printf 'abcd' > large.bin
printf 'Z' > short.bin
: > empty.bin
mkdir folder
[[ $("$launcher" run "$root/tests/file_read.rn" --check-leaks | tr -d '\r') == $'true\ntrue\ntrue\ntrue' ]]
[[ $("$launcher" run "$root/examples/file_read.rn" | tr -d '\r') == 'No notes.txt yet' ]]
printf 'fn main() { print(try_read_bytes_into("empty.bin", [])); }\n' > no-fs.rn
if CC=false "$launcher" check no-fs.rn > diagnostic 2>&1; then exit 1; fi
grep -F '(Ran 110)' diagnostic
cat > legacy.rn <<'RN'
import "fs";
fn main() { let buffer = [0]; print(read_bytes_into("missing.bin", buffer)); }
RN
if "$launcher" run legacy.rn > diagnostic 2>&1; then exit 1; fi
grep -F 'read_bytes_into' diagnostic

# Release smoke: exercise the same examples with an installed, relocated SDK.
# The line/directory and replace examples reach the platform-specific runtime.
printf 'start\nerror\n\n%0257d\nerror last' 0 > notes.txt
[[ $("$launcher" run "$root/examples/file_lines.rn" --check-leaks | tr -d '\r') == $'5\n5\n0\nSkipped line longer than 256 bytes\n10' ]]
mkdir 'sample logs'
: > 'sample logs/журнал.log'
: > 'sample logs/ignore.txt'
(cd 'sample logs' && [[ $("$launcher" run "$root/examples/directory_logs.rn" --check-leaks | tr -d '\r') == 1 ]])
[[ $("$launcher" run "$root/examples/find_text.rn" --check-leaks -- error notes.txt | tr -d '\r') == $'2\n5' ]]
printf 'old settings\n' > settings.generated.txt
[[ $("$launcher" run "$root/examples/file_write.rn" --check-leaks | tr -d '\r') == 'Saved settings.generated.txt' ]]
printf '# generated settings\nport = 8080\n' | cmp - settings.generated.txt
[[ $("$launcher" run "$root/examples/cli_port.rn" --check-leaks -- --port=8080 --port 9090 -- --literal | tr -d '\r') == $'8080\n9090\nPositional argument, bytes:\n9' ]]
[[ $("$launcher" run "$root/examples/map_count.rn" --check-leaks | tr -d '\r') == 3 ]]
printf 'ran lua\r\nzig\t ran\nran' > words.txt
[[ $("$launcher" run "$root/examples/word_count.rn" --check-leaks | tr -d '\r') == 3 ]]

# Alpha modules must work from the installed SDK, not the checkout's include/.
[[ $("$launcher" run "$root/examples/path.rn" --check-leaks | tr -d '\r') == $'15\n10\n3' ]]
printf '[server]\r\nport = 8080' > settings.ini
[[ $("$launcher" run "$root/examples/ini_settings.rn" --check-leaks | tr -d '\r') == 8080 ]]
printf '"tea, green",120\r\n"cup ""large""",250' > prices.csv
[[ $("$launcher" run "$root/examples/csv_prices.rn" --check-leaks | tr -d '\r') == $'120\n250' ]]
[[ $("$launcher" run "$root/examples/base64.rn" --check-leaks | tr -d '\r') == 'Wrote sample.b64' ]]
printf 'QQBC/w==' | cmp - sample.b64

# Protected calls preserve payloads and clean up each recursive frame in order.
[[ $("$launcher" run "$root/tests/pcall.rn" --check-leaks | tr -d '\r') == $'10\n11\n1\n2\n3\nleaf error\n11\n1\n2\n3\n42\n10\n11\n1\n2\n3\n20\n23' ]]
[[ $("$launcher" run "$root/examples/pcall.rn" | tr -d '\r') == $'leaving calculate\ndivision by zero\nleaving calculate\n42' ]]

# Both directions of propagation (void <-> i64), explicit and implicit success.
[[ $("$launcher" run "$root/tests/pcall_unit.rn" --check-leaks | tr -d '\r') == $'validate\ncompute\nnegative\nvalidate\ncompute\n1\nok\naccepted\nvalidate\ncompute\n4' ]]
cat > rejected.rn <<'RN'
import "std:pcall";
fn validate() throws {}
fn work() -> i64 throws { let value = try validate(); return value; }
fn main() {}
RN
if CC=false "$launcher" check rejected.rn > diagnostic 2>&1; then exit 1; fi
grep -F '(Ran 119)' diagnostic

# Failure cannot escape a non-throwing function or bypass the protected call.
for rejected in 'fn main() { raise "unhandled"; }' \
    'fn main() { work(); }' 'fn main() { let n = work(); }' \
    'fn main() { try work(); }' 'fn main() { let r = pcall(ordinary()); }' \
    'fn broken() -> i64 throws { defer raise "invalid"; return 1; } fn main() {}' \
    'fn broken() -> i64 throws { defer try work(); return 1; } fn main() {}'; do
    printf 'import "std:pcall"; fn work() -> i64 throws { return 1; } fn ordinary() -> i64 { return 1; } %s\n' "$rejected" > rejected.rn
    if CC=false "$launcher" check rejected.rn > diagnostic 2>&1; then exit 1; fi
    grep -F '(Ran 118)' diagnostic
done
printf 'fn work() -> i64 throws { return 1; } fn main() {}\n' > rejected.rn
if CC=false "$launcher" check rejected.rn > diagnostic 2>&1; then exit 1; fi
grep -F '(Ran 118)' diagnostic

cat > fatal.rn <<'RN'
import "std:pcall";
fn fatal(x: i64) -> i64 throws { return x + 1; }
fn main() { let result = pcall(fatal(9223372036854775807)); print("unexpected recovery"); }
RN
if "$launcher" run fatal.rn > diagnostic 2>&1; then exit 1; fi
grep -F 'i64 overflow' diagnostic
if grep -Fq 'unexpected recovery' diagnostic; then exit 1; fi

printf 'OK: bundled Ran modules work from a clean project with a relocated SDK.\n'
