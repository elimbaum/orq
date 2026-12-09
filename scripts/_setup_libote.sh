#!/bin/bash

# abort if any command fails
set -e

## Set up libOTe
echo "==== Building libOTe..."

# Resolve before _clone_libote.sh, which cds into libOTe. A relative
# dirname "$0" would then point at libOTe/../scripts.
script_dir=$(cd "$(dirname "$0")" && pwd)

source "$script_dir/_clone_libote.sh"
source "$script_dir/_host_simd.sh"

if host_supports_avx2; then
    SSE_OPTION="-DENABLE_SSE=ON"
else
    SSE_OPTION="$SIMD_OFF_FLAGS"
fi

# <format> is in libstdc++ from GCC 13. Use g++-13 when the default compiler is older.
if ! echo '#include <format>' | ${CXX:-g++} -std=c++20 -x c++ -E - >/dev/null 2>&1; then
    if command -v g++-13 >/dev/null 2>&1; then
        export CXX=g++-13
        export CC=gcc-13
    else
        echo "libOTe requires GCC 13 or newer (missing <format>). Install g++-13 and rerun." >&2
        exit 1
    fi
fi

# Boost.Asio includes <termios.h>, and that header's B0 macro breaks the libOTe tests.
# build.py forwards this through os.system, so a value with spaces must
# already contain shell quotes.
CMAKE_CXX_FLAGS_ARG="-DCMAKE_CXX_FLAGS=-DBOOST_ASIO_DISABLE_SERIAL_PORT"
if [[ -n "${GITHUB_ACTIONS:-}" && "$(uname -m)" == "x86_64" ]]; then
    CMAKE_CXX_FLAGS_ARG='-DCMAKE_CXX_FLAGS="-march=x86-64 -DBOOST_ASIO_DISABLE_SERIAL_PORT"'
fi
python3 build.py --par=4 --boost --sodium --relic -DSODIUM_MONTGOMERY=false -DENABLE_LOGVOLE=OFF --all --install=../libOTe-install \
    "$CMAKE_CXX_FLAGS_ARG" \
    $SSE_OPTION

echo "==== libOTe installed"
