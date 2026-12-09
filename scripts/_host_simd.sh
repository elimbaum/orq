# cryptoTools defines LIBDIVIDE_AVX2 whenever ENABLE_SSE is set. That uses
# AVX2 intrinsics. -march=native does not enable AVX2 on older CPUs such as
# Ivy Bridge (AVX, but not AVX2), and the compile then fails with
# "target specific option mismatch". GitHub runners are excluded as well:
# their CPUID bits are not reliable.
host_supports_avx2() {
    if [[ -n "${GITHUB_ACTIONS:-}" ]]; then
        return 1
    fi
    case "$(uname -m)" in
        x86_64|amd64|AMD64) ;;
        *) return 1 ;;
    esac
    case "$(uname -s)" in
        Linux)
            grep -qw avx2 /proc/cpuinfo
            ;;
        Darwin)
            sysctl -n machdep.cpu.leaf7_features 2>/dev/null | grep -qw AVX2
            ;;
        *)
            return 1
            ;;
    esac
}

SIMD_OFF_FLAGS="-DENABLE_SSE=OFF -DENABLE_AVX=OFF -DENABLE_AVX2=OFF -DENABLE_AVX512=OFF -DENABLE_BMI2=OFF"
