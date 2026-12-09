#!/bin/bash

# abort if any command fails
set -e

## Set up SecureJoin
echo "==== Building SecureJoin..."

# Resolve before the clone step, which cds into secure-join.
script_dir=$(cd "$(dirname "$0")" && pwd)

SECUREJOIN_REPO="https://github.com/ladnir/secure-join.git"
# change this hash to rebuild the GitHub Actions cache.
SECUREJOIN_COMMIT="06b60f80aebfde98124fd45ff65ece54b5c1afe4"

mkdir -p secure-join-install

if [ ! -d secure-join ]; then
    git clone "$SECUREJOIN_REPO" secure-join
fi
cd secure-join

if ! git remote get-url origin | grep -q 'ladnir/secure-join'; then
    git remote set-url origin "$SECUREJOIN_REPO"
fi
git fetch origin
git checkout "$SECUREJOIN_COMMIT"

source "$script_dir/_host_simd.sh"

if host_supports_avx2; then
    SSE_OPTION="-DENABLE_SSE=ON"
else
    SSE_OPTION="$SIMD_OFF_FLAGS -DSECUREJOIN_ENABLE_SSE=OFF"
fi

# Secure-join builds the pinned libOTe in-tree, so it needs the same compiler and flags.
if ! echo '#include <format>' | ${CXX:-g++} -std=c++20 -x c++ -E - >/dev/null 2>&1; then
    if command -v g++-13 >/dev/null 2>&1; then
        export CXX=g++-13
        export CC=gcc-13
    else
        echo "libOTe requires GCC 13 or newer (missing <format>). Install g++-13 and rerun." >&2
        exit 1
    fi
fi

# build.py forwards this through os.system, so a value with spaces must
# already contain shell quotes.
CMAKE_CXX_FLAGS_ARG="-DCMAKE_CXX_FLAGS=-DBOOST_ASIO_DISABLE_SERIAL_PORT"
if [[ -n "${GITHUB_ACTIONS:-}" && "$(uname -m)" == "x86_64" ]]; then
    CMAKE_CXX_FLAGS_ARG='-DCMAKE_CXX_FLAGS="-march=x86-64 -DBOOST_ASIO_DISABLE_SERIAL_PORT"'
fi
python3 build.py -DSODIUM_MONTGOMERY=false -DENABLE_LOGVOLE=OFF -DENABLE_ALL_OT=ON --install=../secure-join-install \
    "$CMAKE_CXX_FLAGS_ARG" \
    $SSE_OPTION

echo "==== SecureJoin installed"
