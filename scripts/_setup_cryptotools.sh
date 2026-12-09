# We don't need to _install_ libOTe, but we do need cryptotools. Get it from libOTe so we don't
# have multiple separate installs.
# Resolve before _clone_libote.sh, which cds into libOTe. A relative
# dirname "$0" would then point at libOTe/../scripts.
script_dir=$(cd "$(dirname "$0")" && pwd)

source "$script_dir/_clone_libote.sh"
source "$script_dir/_host_simd.sh"

cd cryptoTools

# -mavx2 and -maes are PUBLIC options, so they are applied to every ORQ
# target that links this install. Leave them off unless this host has AVX2.
# CI also pins the architecture; that install is cached across machines.
SIMD_OPTS=
if ! host_supports_avx2; then
    SIMD_OPTS="$SIMD_OFF_FLAGS"
    if [[ -n "${GITHUB_ACTIONS:-}" && "$(uname -m)" == "x86_64" ]]; then
        SIMD_OPTS="$SIMD_OPTS -DCMAKE_CXX_FLAGS=-march=x86-64"
    fi
fi

python3 build.py --par=4 --install=../../libOTe-install $SIMD_OPTS
