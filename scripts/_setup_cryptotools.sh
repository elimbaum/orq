# We don't need to _install_ libOTe, but we do need cryptotools. Get it from libOTe so we don't
# have multiple separate installs.
source $(dirname $0)/_clone_libote.sh
source $(dirname $0)/_host_simd.sh

cd cryptoTools

# -mavx2 and -maes are PUBLIC options, so they are applied to every ORQ
# target that links this install. Leave them off unless this host has AVX2.
# CI also pins the architecture; that install is cached across machines.
SIMD_OPTS=
if ! host_supports_avx2; then
    SIMD_OPTS="-DENABLE_SSE=OFF -DENABLE_AVX=OFF"
    if [[ -n "${GITHUB_ACTIONS:-}" && "$(uname -m)" == "x86_64" ]]; then
        SIMD_OPTS="$SIMD_OPTS -DCMAKE_CXX_FLAGS=-march=x86-64"
    fi
fi

python3 build.py --par=4 --install=../../libOTe-install $SIMD_OPTS
