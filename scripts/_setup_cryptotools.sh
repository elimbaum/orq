# We don't need to _install_ libOTe, but we do need cryptotools. Get it from libOTe so we don't
# have multiple separate installs.
source $(dirname $0)/_clone_libote.sh

cd cryptoTools

# -mavx2 and -maes are PUBLIC options, so they are applied to every ORQ
# target that links this install. The install is cached. Keep CI on
# baseline x86-64; Azure hosts fault on the AVX those flags turn on.
SIMD_OPTS=
if [[ -n "${GITHUB_ACTIONS:-}" && "$(uname -m)" == "x86_64" ]]; then
    SIMD_OPTS="-DENABLE_SSE=OFF -DENABLE_AVX=OFF -DCMAKE_CXX_FLAGS=-march=x86-64"
fi

python3 build.py --par=4 --install=../../libOTe-install $SIMD_OPTS
