#!/usr/bin/env bash
# Installed as bin/singularity by singularity-install.sh.
set -euo pipefail

usage() {
    cat <<'USAGE'
Singularity standalone · Ran to C11
Usage:
  singularity init [project-directory]  # create ran.toml in an existing directory
  singularity fetch [project-directory] # install exact dependencies from ran.toml
  singularity add <alias> --git <github-url> --version <exact-version>
  singularity check <entry.rn|project-directory>
  singularity symbol <entry.rn|project-directory> --at <file> <byte-offset>
  singularity complete <entry.rn|project-directory> --at <file> <byte-offset>
  singularity emit-c <entry.rn|project-directory> [-o file.c] [--debug]
  singularity run <entry.rn|project-directory> [--check-leaks]
                  [--c-source file.c] [--c-include directory]
                  [--link-search directory] [--link-lib name] [--link-arg arg] [-- args...]
  singularity build <entry.rn|project-directory> [-o executable] [--backend c] [--debug]
                    [--c-source file.c] [--c-include directory]
                  [--link-search directory] [--link-lib name] [--link-arg arg]
                    [--target android-arm64|android-x86_64|linux-i686|c-os-x86_64]
Desktop Linux/macOS add-ons for build and run:
  --with-python                            link std:rnython (python3 at runtime)
  --with-luajit <include-dir> <library>      link std:rnua (LuaJIT 2.1)
  --with-raylib                            link std:raylib (desktop Linux/macOS/Windows and Android; Raylib 5.5)
  singularity --version
A project directory uses main.rn. Build and run require a system C compiler
(CC); check never runs a builder. To execute Amber builders or fuses, emit-c
also needs a host C compiler (HOST_CC). Run uses no VM.
Bundled libraries: std:base64, std:cli, std:clock, std:csv, std:date, std:duration, std:file, std:ini, std:map, std:path, std:text, std:text_map, std:pcall, std:vec2, std:arena, std:color, and std:canvas.
USAGE
}

cli_error() { printf 'Singularity: %s\n' "$1" >&2; exit 2; }
fail() { printf 'Singularity: %s\n' "$1" >&2; exit 1; }

launcher_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)
sdk_share=$launcher_dir/../share/singularity

load_sdk_version() {
    [[ -f $sdk_share/RAN_VERSION ]] || fail 'installation is missing RAN_VERSION'
    ran_version=$(<"$sdk_share/RAN_VERSION")
    # Keep consistent with the exact version check in singularity-manifest.py.
    local number='(0|[1-9][0-9]*)'
    local version_pattern="^${number}\.${number}\.${number}(-(alpha|beta|rc)(\.${number})?)?$"
    [[ $ran_version =~ $version_pattern ]] || fail 'invalid installed RAN_VERSION'
}

case ${1:-} in
    -h|--help|help) usage; exit 0 ;;
    -V|--version|version) load_sdk_version; printf 'Singularity standalone (Ran/C11) · Ran %s\n' "$ran_version"; exit 0 ;;
    init|fetch|add) command_name=$1; shift ;;
    check|symbol|complete|emit-c|build|run) command_name=$1; shift ;;
    '') usage >&2; exit 2 ;;
    *) cli_error "unknown command '$1' (see --help)" ;;
esac

os=$(uname -s)
windows=0
suffix=
case $os in
    MSYS*|MINGW*|CYGWIN*) windows=1; suffix=.exe ;;
    Linux|Darwin) ;;
    *) cli_error "unsupported desktop host '$os'" ;;
esac

absolute_path() {
    case $1 in
        /*) printf '%s\n' "$1" ;;
        [a-zA-Z]:/*|[a-zA-Z]:\\*)
            if (( windows )); then cygpath -au "$1"; else printf '%s/%s\n' "$PWD" "$1"; fi ;;
        *) printf '%s/%s\n' "$PWD" "$1" ;;
    esac
}

host_path() {
    if (( windows )); then cygpath -am "$1"; else printf '%s\n' "$1"; fi
}

project_manifest() {
    load_sdk_version
    command -v python3 >/dev/null 2>&1 && python3 -c 'import tomllib' >/dev/null 2>&1 \
        || fail 'ran.toml requires Python 3.11 or newer (python3)'
    local action=$1 manifest=$2
    shift 2
    python3 -B "$(host_path "$sdk_share/singularity-manifest.py")" "$action" "$(host_path "$manifest")" "$ran_version" "$@"
}

if [[ $command_name == add ]]; then
    project_manifest add "$PWD/ran.toml" "$@"
    exit 0
fi

if [[ $command_name == init || $command_name == fetch ]]; then
    [[ $# -le 1 ]] || cli_error "usage: singularity $command_name [project-directory]"
    directory=$(absolute_path "${1:-.}")
    [[ -d $directory ]] || cli_error "project directory does not exist: $directory"
    directory=$(cd -- "$directory" && pwd -P)
    project_manifest "$command_name" "$directory/ran.toml"
    exit 0
fi

source_path=
output_path=
options=1
link_args=()
c_sources=()
c_includes=()
program_args=()
check_leaks=0
debug=0
symbol_file=
symbol_pos=
target=
with_python=0
with_luajit=0
with_raylib=0
android_api=23
while (( $# )); do
    if (( options )); then
        case $1 in
            --)
                shift
                if [[ $command_name == run && -n $source_path ]]; then
                    program_args=("$@")
                    break
                fi
                options=0; continue ;;
            --at)
                [[ ( $command_name == symbol || $command_name == complete ) && -z $symbol_file && $# -ge 3 && -n $2 && $3 =~ ^[0-9]{1,6}$ ]] \
                    || cli_error '--at expects a file path and zero-based byte offset for symbol or complete'
                symbol_file=$(absolute_path "$2")
                symbol_file=$(cd -- "$(dirname -- "$symbol_file")" && pwd -P)/$(basename -- "$symbol_file")
                symbol_pos=$3; shift 3; continue ;;
            --debug)
                [[ ( $command_name == build || $command_name == emit-c ) && $debug == 0 ]] \
                    || cli_error '--debug is supported once, for build or emit-c'
                debug=1; shift; continue ;;
            --check-leaks)
                [[ $command_name == run ]] || cli_error '--check-leaks is supported only for run'
                check_leaks=1; shift; continue ;;
            -o)
                [[ ( $command_name == build || $command_name == emit-c ) && -z $output_path && -n ${2:-} ]] || cli_error 'expected one valid -o for emit-c or build'
                output_path=$2; shift 2; continue ;;
            --backend)
                [[ $command_name == build && ${2:-} == c ]] || cli_error 'standalone desktop build supports only --backend c'
                shift 2; continue ;;
            --target)
                [[ $command_name == build && -z $target ]] || cli_error '--target is supported once, for build'
                case ${2:-} in
                    android-arm64) target=aarch64-linux-android ;;
                    android-x86_64) target=x86_64-linux-android ;;
                    linux-i686) target=linux-i686 ;;
                    c-os-x86_64) target=c-os-x86_64 ;;
                    *) cli_error '--target expects android-arm64, android-x86_64, linux-i686, or c-os-x86_64' ;;
                esac
                shift 2; continue ;;
            --android)
                cli_error 'use build --target android-arm64 (or android-x86_64) for a native Android executable' ;;
            --with-raylib)
                [[ ( $command_name == build || $command_name == run ) && $with_raylib == 0 ]] \
                    || cli_error '--with-raylib is supported once, for build or run'
                with_raylib=1; shift; continue ;;
            --with-python)
                [[ ( $command_name == build || $command_name == run ) && $with_python == 0 ]] \
                    || cli_error '--with-python is supported once, for build or run'
                with_python=1; shift; continue ;;
            --with-luajit)
                [[ ( $command_name == build || $command_name == run ) && $with_luajit == 0 && $# -ge 3 && -n $2 && -n $3 ]] \
                    || cli_error '--with-luajit expects one include directory and one library file, for build or run'
                lua_headers=$(absolute_path "$2")
                lua_library=$(absolute_path "$3")
                for header in lua.h lauxlib.h lualib.h luajit.h; do
                    [[ -f $lua_headers/$header ]] || cli_error "LuaJIT header not found: $lua_headers/$header"
                done
                [[ -f $lua_library ]] || cli_error "LuaJIT library file does not exist: $lua_library"
                with_luajit=1; shift 3; continue ;;
            --c-source|--c-include)
                [[ ( $command_name == build || $command_name == run ) && -n ${2:-} ]] || cli_error "$1 expects a path for build or run"
                native_path=$(absolute_path "$2")
                if [[ $1 == --c-source ]]; then
                    [[ $native_path == *.c && -f $native_path ]] || cli_error "expected a C source file: $2"
                    c_sources+=("$(host_path "$native_path")")
                else
                    [[ -d $native_path ]] || cli_error "C include directory does not exist: $2"
                    c_includes+=(-I "$(host_path "$native_path")")
                fi
                shift 2; continue ;;
            --link-arg)
                [[ ( $command_name == build || $command_name == run ) && -n ${2:-} ]] || cli_error '--link-arg expects one argument for build or run'
                link_args+=("$2"); shift 2; continue ;;
            --link-lib)
                [[ ( $command_name == build || $command_name == run ) && ${2:-} =~ ^[a-zA-Z0-9_+.-]+$ ]] || cli_error '--link-lib expects a library name for build or run'
                link_args+=("-l$2"); shift 2; continue ;;
            --link-search)
                [[ ( $command_name == build || $command_name == run ) && -n ${2:-} ]] || cli_error '--link-search expects a directory for build or run'
                library_dir=$(absolute_path "$2")
                [[ -d $library_dir ]] || cli_error "library directory does not exist: $2"
                link_args+=("-L$(host_path "$library_dir")"); shift 2; continue ;;
            -*) cli_error "unknown option '$1'" ;;
        esac
    fi
    [[ -z $source_path && -n $1 ]] || cli_error 'expected exactly one entry file or project directory'
    source_path=$1
    shift
done
[[ -n $source_path ]] || cli_error 'missing entry file or project directory'
if (( with_python || with_luajit )); then
    [[ -z $target && $windows == 0 ]] || cli_error 'Python and LuaJIT add-ons are supported only for desktop Linux/macOS builds'
fi
case $target in
    linux-i686|c-os-x86_64)
        [[ $os == Linux ]] || cli_error "--target $target requires a Linux build host" ;;
esac
if (( with_raylib )); then
    if [[ -n $target ]]; then
        [[ $target == *-android ]] || cli_error '--with-raylib supports desktop Linux/macOS/Windows and Android only'
    else
        [[ $os == Linux || $os == Darwin || $os == MINGW* || $os == MSYS* || $os == CYGWIN* ]] || cli_error '--with-raylib supports desktop Linux/macOS/Windows and Android only'
    fi
fi
source_path=$(absolute_path "$source_path")
if [[ -d $source_path ]]; then source_path=${source_path%/}/main.rn; fi
if [[ $command_name == symbol || $command_name == complete ]]; then
    [[ -n $symbol_file ]] || cli_error "$command_name requires --at <file> <byte-offset>"
    source_path=$(cd -- "$(dirname -- "$source_path")" && pwd -P)/$(basename -- "$source_path")
fi

manifest=${source_path%/*}/ran.toml
if [[ -e $manifest || -L $manifest ]]; then
    [[ -f $manifest ]] || fail "expected a regular manifest file: $manifest"
    project_manifest check "$manifest"
fi

sdk=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../lib/singularity" && pwd -P) || fail 'installation is missing lib/singularity'
compiler=$sdk/ran-bootstrap$suffix
[[ -x $compiler ]] || fail "installed Ran compiler is missing: $compiler"

work=$(mktemp -d "${TMPDIR:-/tmp}/singularity.XXXXXX")
# The compiler subprocess changes directory. Keep all scratch paths absolute.
work=$(absolute_path "$work")
output_work=
cleanup() {
    rm -rf -- "$work"
    if [[ -n $output_work && $output_work != "$work" ]]; then rm -rf -- "$output_work"; fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

compiler_source=$(host_path "$source_path")
# Metadata in the private invocation directory; the raw compiler's argv
# protocol stays unchanged and older seeds can ignore it.
sdk_share=$(cd -- "$sdk_share" && pwd -P) || fail 'installation is missing share/singularity'
if (( with_python )); then
    [[ -f $sdk_share/addons/rnython.c ]] || fail 'installation is missing the Python add-on'
    c_sources+=("$sdk_share/addons/rnython.c")
fi
if (( with_luajit )); then
    [[ -f $sdk_share/addons/rnua.c ]] || fail 'installation is missing the LuaJIT add-on'
    c_sources+=("$sdk_share/addons/rnua.c")
    c_includes+=(-I "$lua_headers")
    link_args+=("$lua_library")
fi
if (( with_raylib )); then
    [[ -f $sdk_share/addons/raylib.c ]] || fail 'installation is missing the Raylib add-on'
    command -v pkg-config >/dev/null 2>&1 || fail '--with-raylib needs pkg-config and Raylib 5.5 or newer'
    pkg-config --atleast-version=5.5 raylib || fail '--with-raylib could not find Raylib 5.5 or newer; check PKG_CONFIG_PATH'
    ray_c_flags=$(pkg-config --cflags raylib) || fail 'could not read Raylib C flags'
    ray_link_flags=$(pkg-config --libs raylib) || fail 'could not read Raylib link flags'
    # Flags are argv, never shell code. Reject quoted paths rather than
    # splitting an escaped space into two compiler arguments.
    case "$ray_c_flags$ray_link_flags" in
        *\\*|*\"*|*\'*|*$'\n'*) cli_error 'Raylib pkg-config flags must use paths without spaces or quotes' ;;
    esac
    read -r -a ray_c_args <<< "$ray_c_flags"
    read -r -a ray_link_args <<< "$ray_link_flags"
    c_sources+=("$sdk_share/addons/raylib.c")
    c_includes+=( ${ray_c_args[@]+"${ray_c_args[@]}"} )
    link_args+=( ${ray_link_args[@]+"${ray_link_args[@]}"} )
fi
printf '%s' "$(host_path "$sdk_share/bootstrap.rn")" > "$work/sdk.path"
if (( debug )); then printf 1 > "$work/debug.map"; fi
if [[ $command_name == symbol || $command_name == complete ]]; then
    if [[ $command_name == complete ]]; then printf 1 > "$work/complete.map"; fi
    printf '%s' "$(host_path "$symbol_file")" > "$work/symbol.path"
    printf '%s' "$symbol_pos" > "$work/symbol.pos"
fi
status=0
reply=$(cd -- "$work" && "$compiler" "$compiler_source" 2> compiler.err) || status=$?
if [[ -s $work/compiler.err ]]; then cat -- "$work/compiler.err" >&2; fi
(( status == 0 )) || fail "Ran compiler exited with status $status"
reply=${reply//$'\r'/}
if [[ $command_name == complete ]]; then
    if [[ -f $work/complete.items ]]; then cat -- "$work/complete.items"; exit 0; fi
    if [[ $reply == 1 ]]; then exit 0; fi
fi
if [[ $reply != 1 || ! -s $work/output.c ]]; then
    if [[ $reply =~ ^(10[1-9]|11[0-9])$'\n'([1-9][0-9]*)$'\n'([1-9][0-9]*)$ && -s $work/error.path ]]; then
        code=${BASH_REMATCH[1]} line=${BASH_REMATCH[2]} column=${BASH_REMATCH[3]}
        origin=$(<"$work/error.path")
        case $code in
            101) reason='invalid token or UTF-8' ;;
            102) reason='unexpected syntax' ;;
            103) reason='compiler limit exceeded' ;;
            104) reason='missing fn main()' ;;
            105) reason='invalid or unreadable source path' ;;
            106) reason='unresolved or duplicate name' ;;
            107) reason='incompatible type' ;;
            108) reason='invalid mutation or ownership' ;;
            109) reason='invalid control flow or argument count' ;;
            110) reason='required standard module not imported' ;;
            111) reason='import cycle' ;;
            112) reason='invalid compiler arguments' ;;
            113) reason='unsupported or unsafe C ABI call' ;;
            114) reason='unsupported spawn form' ;;
            115) reason='invalid Amber declaration or unsupported build-time operation' ;;
            116) reason='fuse requires an amber fn accepting frozen [i64] and returning bool or i64' ;;
            117) reason='invalid class extension: import .rnc files, use value fields, and declare qualified methods in .rnc' ;;
            118) reason='invalid protected call: import "std:pcall"; use pcall or try on a throws function, and raise or try only inside throws outside defer' ;;
            119) reason='this try call does not return a value; use try as a statement' ;;
        esac
        printf '%s:%s:%s: error: %s (Ran %s)\n' "$origin" "$line" "$column" "$reason" "$code" >&2
        exit 1
    fi
    fail 'Ran compiler returned an invalid result'
fi

if [[ $command_name == symbol ]]; then
    if [[ -s $work/symbol.origin && -s $work/symbol.span ]]; then
        {
            IFS= read -r start
            IFS= read -r end
            description=$(cat)
        } < "$work/symbol.span"
        printf '%s\0' "$(<"$work/symbol.origin")" "$start" "$end" "$description"
    fi
    exit 0
fi

if [[ $command_name == check ]]; then
    printf '%s: OK\n' "$source_path"
    exit 0
fi

if grep -Fxq '/* RN_AMBER_DATA */' "$work/output.c"; then
    runtime=$sdk/runtime
    host_libs=()
    if (( windows )); then host_default=gcc
    else
        host_default=cc
        host_libs=(-pthread -lm)
        if [[ $os == Linux ]]; then host_libs+=(-ldl); fi
    fi
    if [[ -n $target ]]; then host_cc=${HOST_CC:-$host_default}
    else host_cc=${HOST_CC:-${CC:-$host_default}}; fi
    stage=$work/amber-stage$suffix
    # Never link project-provided C sources, libraries or target linker flags
    # into the host executable. Only checked amber functions are compiled in.
    "$host_cc" -std=c11 -O2 -ffp-contract=off -DRN_AMBER_STAGE -I "$(host_path "$runtime")" \
        "$(host_path "$work/output.c")" "$(host_path "$runtime/ran_runtime.c")" \
        ${host_libs[@]+"${host_libs[@]}"} -o "$(host_path "$stage")" || fail 'Amber host compilation failed'
    (cd -- "$work" && RAN_CHECK_LEAKS=1 "$stage") > "$work/amber-data.c" || fail 'Amber builder failed'
    [[ -s $work/amber-data.c ]] || fail 'Amber builder returned no data'
    # Normalize native Windows text-mode stdout without changing any values.
    (cd -- "$work" && LC_ALL=C awk -v data=amber-data.c '
        $0 == "#ifdef RN_AMBER_STAGE" { if (section) exit 1; section = 1; hidden = 1; next }
        $0 == "#ifndef RN_AMBER_STAGE" { if (section) exit 1; section = 1; hidden = 0; next }
        $0 == "#else /* RN_AMBER_STAGE */" { if (!section) exit 1; hidden = !hidden; next }
        $0 == "#endif /* RN_AMBER_STAGE */" { if (!section) exit 1; section = hidden = 0; next }
        hidden { next }
        $0 == "/* RN_AMBER_DATA */" {
            while ((result = getline line < data) > 0) { sub(/\r$/, "", line); print line }
            if (result < 0) exit 1
            close(data)
            next
        }
        { print }
        END { if (section) exit 1 }
    ' output.c) > "$work/materialized.c" || fail 'could not materialize Amber data'
    mv -f -- "$work/materialized.c" "$work/output.c"
fi

if [[ -n $target ]]; then suffix=; fi
if [[ $command_name == run ]]; then
    output_work=$work
else
    if [[ -z $output_path ]]; then
        entry_name=${source_path##*/}
        stem=${entry_name%.*}
        if [[ -z $stem || $stem == "$entry_name" ]]; then stem=$entry_name-ran; fi
        output_path=${source_path%/*}/$stem
        if [[ $command_name == emit-c ]]; then
            output_path+=.c
        elif [[ -n $target ]]; then
            output_path+=-$target
        else
            output_path+=$suffix
        fi
    else
        output_path=$(absolute_path "$output_path")
    fi
    [[ ! -d $output_path ]] || cli_error "output is a directory: $output_path"
    [[ ! $output_path -ef $source_path ]] || cli_error 'output would overwrite the Ran entry file'
    output_dir=${output_path%/*}
    [[ -n $output_dir ]] || output_dir=/
    [[ -d $output_dir ]] || cli_error "output directory does not exist: $output_dir"
    output_work=$(mktemp -d "$output_dir/.singularity.XXXXXX")
fi

if [[ $command_name == emit-c ]]; then
    artifact=$output_work/program.c
    cp -- "$work/output.c" "$artifact"
else
    artifact=$output_work/program$suffix
    target_args=()
    if [[ $target == linux-i686 ]]; then
        cc=${I686_CC:-${CC:-gcc}}
        target_args=(-m32)
        system_libs=(-pthread -lm -ldl)
    elif [[ $target == c-os-x86_64 ]]; then
        if [[ -n ${C_OS_CC:-} ]]; then
            cc=$C_OS_CC
        elif [[ -f /etc/alpine-release ]]; then
            cc=${CC:-cc}
        else
            cc=musl-gcc
        fi
        command -v "$cc" >/dev/null 2>&1 || cli_error "C_OS cross compiler not found: $cc (set C_OS_CC to an x86_64 musl compiler)"
        target_args=()
        system_libs=(-pthread -lm -ldl)
    elif [[ -n $target ]]; then
        ndk=${ANDROID_NDK_HOME:-${ANDROID_NDK_ROOT:-}}
        if [[ -z $ndk ]]; then
            android_sdk=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-}}
            [[ -n $android_sdk ]] || cli_error 'set ANDROID_NDK_HOME (or ANDROID_SDK_ROOT with NDK 27.2.12479018 installed)'
            ndk=$android_sdk/ndk/27.2.12479018
        fi
        case $os in
            Linux) ndk_host=linux-x86_64; ndk_cc=clang ;;
            Darwin) ndk_host=darwin-x86_64; ndk_cc=clang ;;
            *) ndk_host=windows-x86_64; ndk_cc=clang.exe ;;
        esac
        ndk=$(absolute_path "$ndk")
        cc=$ndk/toolchains/llvm/prebuilt/$ndk_host/bin/$ndk_cc
        [[ -x $cc ]] || cli_error "Android NDK Clang not found: $cc"
        target_args=("--target=$target$android_api" -fPIE -pie -Wl,-z,max-page-size=16384)
        system_libs=(-pthread -lm -ldl)
    elif (( windows )); then
        cc=${CC:-gcc}
        system_libs=()
    else
        cc=${CC:-cc}
        system_libs=(-pthread -lm)
        if [[ $os == Linux ]]; then system_libs+=(-ldl); fi
    fi
    runtime=$sdk/runtime
    opt_flags=(-O2)
    if (( debug )); then opt_flags=(-O0 -g -fno-omit-frame-pointer); fi
    status=0
    "$cc" ${target_args[@]+"${target_args[@]}"} -std=c11 "${opt_flags[@]}" -ffp-contract=off -I "$(host_path "$runtime")" \
        ${c_includes[@]+"${c_includes[@]}"} \
        "$(host_path "$work/output.c")" "$(host_path "$runtime/ran_runtime.c")" \
        ${c_sources[@]+"${c_sources[@]}"} \
        ${link_args[@]+"${link_args[@]}"} ${system_libs[@]+"${system_libs[@]}"} \
        -o "$(host_path "$artifact")" || status=$?
    if (( status != 0 )); then
        printf 'Singularity: C compiler failed with status %s (%s)\n' "$status" "$cc" >&2
        exit "$status"
    fi
    [[ -s $artifact ]] || fail 'C compiler did not produce an executable'
fi
if [[ $command_name == run ]]; then
    if (( check_leaks )); then export RAN_CHECK_LEAKS=1; fi
    # Program arguments are data, not POSIX paths for MSYS to rewrite.
    if (( windows )); then export MSYS2_ARG_CONV_EXCL='*' MSYS_NO_PATHCONV=1; fi
    status=0
    "$artifact" ${program_args[@]+"${program_args[@]}"} || status=$?
    exit "$status"
fi
mv -f -- "$artifact" "$output_path"
printf '%s\n' "$output_path"
