#!/usr/bin/env bash
# Builds and runs the portable unit tests with the host C++ compiler.
#
# These tests cover the simulation, archive and kit-protocol code, which has
# no Win32/MFC dependency.  The game itself still needs MSVC; this script is
# for a quick check on any platform with a C++20 compiler (Linux CI included).
#
# Usage: scripts/run-portable-tests.sh [build-dir]
#   CXX       compiler to use (default: c++)
#   CXXFLAGS  extra flags (for example -fsanitize=address,undefined)

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="${1:-$root/build/portable-tests}"
cxx="${CXX:-c++}"
read -r -a extra <<< "${CXXFLAGS:-}"
jobs="$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)"

# Resolve the build directory before changing into the repository root, so
# a relative argument means the caller's directory.  Objects are rebuilt
# every run; clearing the script's object directory keeps a renamed or
# removed source from leaving a stale object in the archive.
mkdir -p "$build"
build="$(cd "$build" && pwd)"
rm -rf "$build/obj"
mkdir -p "$build/obj"
cd "$root"

# Tests run in the build directory; one that reads files of the repository
# finds them by this.
export C1_SOURCE_ROOT="$root"

# Engine sources: everything outside the platform layer, plus the platform
# sources that are themselves portable.  Every one of them must compile.
portable_platform_sources=(
    src/c1/platform/com.cpp
    src/c1/platform/creature_resource_hosts.cpp
    src/c1/platform/environment.cpp
    src/c1/platform/mfc_adapters.cpp
    src/c1/platform/security.cpp
    src/c1/platform/windows_app_state.cpp
)

# Kit tests are built as src/kits/README.md describes.  Most are
# header-only; a test that needs sources of its kit is listed here with
# them (paths from the repository root).  A listed test or source that does
# not exist stops the run, so a rename cannot drop a source silently.
declare -A kit_test_sources=(
    [src/kits/shell/tests/game_art_test.cpp]="src/kits/shell/src/game_art.cpp src/kits/shell/src/game_art_decoders.cpp"
)
for test in "${!kit_test_sources[@]}"; do
    read -r -a sources <<< "${kit_test_sources[$test]}"
    for path in "$test" "${sources[@]}"; do
        if [[ ! -f "$path" ]]; then
            echo "kit_test_sources: $path does not exist" >&2
            exit 1
        fi
    done
done

compile() {
    local src="$1" obj
    obj="$build/obj/$(echo "$src" | tr '/' '_').o"
    if ! "$cxx" -std=c++20 -O1 "${extra[@]}" -I src/c1 -I include \
            -c "$src" -o "$obj" 2>"$obj.log"; then
        cat "$obj.log" >&2
        return 1
    fi
    rm -f "$obj.log"
}
export -f compile
export cxx build
export CXXFLAGS="${CXXFLAGS:-}"

echo "Compiling engine sources with $cxx ($jobs jobs)"
{ find src/c1 -path src/c1/platform -prune -o -name '*.cpp' -print0
  printf '%s\0' "${portable_platform_sources[@]}"; } | sort -z |
    xargs -0 -P "$jobs" -I{} bash -c \
        'read -r -a extra <<< "$CXXFLAGS"; compile "$1"' _ {}

rm -f "$build/libc1.a"
ar rcs "$build/libc1.a" "$build"/obj/*.o

failed=()
passed=0

run() {
    local name="$1"
    shift
    printf '%-40s ' "$name"
    if ! "$@" -o "$build/$name" 2>"$build/$name.build.log"; then
        echo "BUILD FAILED"
        cat "$build/$name.build.log"
        failed+=("$name")
        return
    fi
    if (cd "$build" && "./$name" >"$name.log" 2>&1); then
        echo "ok"
        passed=$((passed + 1))
    else
        echo "FAILED"
        tail -n 20 "$build/$name.log"
        failed+=("$name")
    fi
}

# Engine tests (tests/*.cpp), linked against the engine sources.
for test in tests/*.cpp; do
    name="$(basename "$test" .cpp)"
    run "$name" "$cxx" -std=c++20 -O1 "${extra[@]}" -I src/c1 -I include \
        "$test" "$build/libc1.a"
done

# Kit tests, with the sources listed in kit_test_sources.
for test in src/kits/*/tests/*.cpp; do
    kitdir="$(dirname "$(dirname "$test")")"
    kit="$(basename "$kitdir")"
    name="kit_${kit}_$(basename "$test" .cpp)"
    read -r -a sources <<< "${kit_test_sources[$test]:-}"
    run "$name" "$cxx" -std=c++17 -O1 "${extra[@]}" "-D__declspec(x)=" \
        -I "$kitdir/src" -I "$kitdir/include" -I src/kits/c1kitlib/include \
        "$test" "${sources[@]}"
done

echo
echo "$passed passed, ${#failed[@]} failed"
if ((${#failed[@]})); then
    printf '  %s\n' "${failed[@]}"
    exit 1
fi
