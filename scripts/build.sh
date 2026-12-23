#!/usr/bin/env bash
# Configures, builds and tests the project with a CMake preset. No game files are needed.
#
# Usage: scripts/build.sh [options] [-- extra CMake configure arguments]
#   --preset NAME   linux-release (default), linux-debug, linux-relwithdebinfo, linux-asan, linux-ubsan, linux-tsan,
#                   linux-profile
#   --clang         build with Clang, in build/<preset>-clang
#   --no-test       do not run the tests
#   --jobs N        parallel jobs
#
# Uses SDL3, CMake and headers from build/deps when scripts/install-deps.sh put them there.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
preset=linux-release clang=0 tests=1 jobs=$(nproc) extra=()
while (($#)); do
    case $1 in
        --preset) preset=${2:?}; shift 2 ;;
        --clang) clang=1; shift ;;
        --no-test) tests=0; shift ;;
        --jobs) jobs=${2:?}; shift 2 ;;
        --) shift; extra=("$@"); break ;;
        -h | --help) sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0"; exit 0 ;;
        *) echo "unknown option: $1 (see --help)" >&2; exit 2 ;;
    esac
done
deps=$PWD/build/deps
[[ ! -x $deps/cmake/bin/cmake ]] || PATH=$deps/cmake/bin:$PATH
[[ ! -d $deps/lib && ! -d $deps/include ]] || export CMAKE_PREFIX_PATH=$deps${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}
build=build/$preset
if ((clang)); then
    build+=-clang
    export CC=${CC:-clang} CXX=${CXX:-clang++}
elif [[ -z ${CXX-} ]] && (($(g++ -dumpversion 2>/dev/null | cut -d. -f1 || echo 0) < 14)); then
    for version in 16 15 14; do # Ubuntu 24.04: the default g++ is older than the g++-14 package
        command -v "g++-$version" >/dev/null && { export CC=gcc-$version CXX=g++-$version; break; }
    done
fi
cmake --preset "$preset" -B "$build" "${extra[@]}"
cmake --build "$build" --parallel "$jobs"
((!tests)) || ctest --test-dir "$build" --output-on-failure --parallel "$jobs"
