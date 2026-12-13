#!/usr/bin/env bash
# Exercise the installed package CLI with local, tagged Git repositories.
set -euo pipefail
if [[ $# != 1 ]]; then
    printf 'Usage: %s <installed-singularity>\n' "$0" >&2
    exit 2
fi
launcher=$(cd -- "$(dirname -- "$1")" && pwd -P)/$(basename -- "$1")
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
mkdir -p "$work/remote/alpha/src" "$work/remote/beta/src" "$work/project with spaces"
export GIT_CONFIG_GLOBAL=$work/gitconfig GIT_CONFIG_NOSYSTEM=1
# The only accepted public URL form is still HTTPS on github.com. Redirect
# the fixture prefix inside Git, so no network or external accounts are needed.
git config --global "url.file://$work/remote/.insteadOf" https://github.com/ran-test/
for name in alpha beta; do
    repo=$work/remote/$name
    git -C "$repo" init -q --object-format=sha1
    printf 'fn pkg_%s() -> i64 { return 21; }\n' "$name" > "$repo/src/lib.rnc"
    git -C "$repo" add -- src/lib.rnc
    git -C "$repo" -c user.name=Fixture -c user.email=fixture@example.invalid commit -qm initial
    git -C "$repo" tag v1.2.3-beta.1
done
cd "$work/project with spaces"
if "$launcher" add alpha --git https://github.com/ran-test/alpha --version 1.2.3-beta.1 >error 2>&1; then exit 1; fi
grep -Fq 'singularity init first' error
"$launcher" init >/dev/null
printf '\n# Keep this comment and unrelated values intact.\n[custom]\nmessage = "пример"\n' >> ran.toml
cp ran.toml before.toml
"$launcher" add alpha --git https://github.com/ran-test/alpha --version 1.2.3-beta.1
cmp before.toml <(head -c "$(wc -c < before.toml)" ran.toml)
alpha_commit=$(git -C "$work/remote/alpha" rev-parse HEAD)
grep -Fq "$alpha_commit" ran.lock
cp ran.toml alpha.toml
cp ran.lock alpha.lock
reject() {
    local expected=$1
    shift
    if "$launcher" add "$@" >error 2>&1; then cat error >&2; exit 1; fi
    grep -Fq -- "$expected" error || { cat error >&2; exit 1; }
    cmp alpha.toml ran.toml
    cmp alpha.lock ran.lock
    [[ ! -e vendor/beta ]]
}
reject 'dependency already exists' alpha --git https://github.com/ran-test/alpha --version 1.2.3-beta.1
reject 'expected an exact version' beta --git https://github.com/ran-test/beta --version '^1.2.3'
reject 'expected an HTTPS GitHub repository URL' beta --git http://github.com/ran-test/beta --version 1.2.3-beta.1
reject 'invalid dependency alias' '../beta' --git https://github.com/ran-test/beta --version 1.2.3-beta.1
reject 'refs/tags/v9.9.9' beta --git https://github.com/ran-test/beta --version 9.9.9
mkdir .ran-packages-busy
reject 'another dependency operation is active' beta --git https://github.com/ran-test/beta --version 1.2.3-beta.1
rmdir .ran-packages-busy

cp vendor/alpha/lib.rnc "$work/alpha-original.rnc"
printf '\n// local edit\n' >> vendor/alpha/lib.rnc
reject 'vendor directory is not the locked copy' beta --git https://github.com/ran-test/beta --version 1.2.3-beta.1
grep -Fq '// local edit' vendor/alpha/lib.rnc
cp "$work/alpha-original.rnc" vendor/alpha/lib.rnc

# Even if a previously installed package disappears and its tag has moved,
# adding an independent dependency must restore the old locked commit.
repo=$work/remote/alpha
printf 'fn pkg_alpha() -> i64 { return -1; }\n' > "$repo/src/lib.rnc"
git -C "$repo" -c user.name=Fixture -c user.email=fixture@example.invalid commit -qam moved-tag
git -C "$repo" tag -f v1.2.3-beta.1 >/dev/null
mv vendor/alpha "$work/original-alpha"
"$launcher" add beta --version '=1.2.3-beta.1' --git https://github.com/ran-test/beta
cmp "$work/original-alpha/lib.rnc" vendor/alpha/lib.rnc
grep -Fq "$alpha_commit" ran.lock
cat > main.rn <<'RN'
import "vendor/alpha/lib.rnc";
import "vendor/beta/lib.rnc";
fn main() { print(pkg_alpha() + pkg_beta()); }
RN
[[ $("$launcher" run .) == 42 ]]
cp ran.lock combined.lock
mv vendor "$work/original-vendor"
"$launcher" fetch >/dev/null
cmp combined.lock ran.lock
diff -r "$work/original-vendor" vendor

# An inline TOML table cannot be extended by another table. Don't rewrite it
# (or its comments) behind the user's back.
mkdir "$work/inline"
cd "$work/inline"
printf 'dependencies = {} # intentionally inline\n' > ran.toml
cp ran.toml before.toml
if "$launcher" add alpha --git https://github.com/ran-test/alpha --version 1.2.3-beta.1 >error 2>&1; then exit 1; fi
grep -Fq 'not an inline dependencies table' error
cmp before.toml ran.toml
[[ ! -e ran.lock && ! -e vendor ]]
printf 'OK: package add preserves pins and manifest text; lockfile restores from a clean install.\n'
