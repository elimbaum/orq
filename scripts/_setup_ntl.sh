echo "==== Building NTL..."

wget https://libntl.org/ntl-11.6.0.tar.gz
tar -xvzf ntl-11.6.0.tar.gz
rm *.tar.gz
mv ntl-11.6.0 ntl
cd ntl/src

# Azure runners SIGILL on AVX even when CPUID lists it. This library is
# cached across machines, so the CI build stays on baseline x86-64.
case "$(uname -m)" in
    x86_64|amd64|AMD64)
        if [[ -n "${GITHUB_ACTIONS:-}" ]]; then
            ./configure PREFIX=../../ntl-install NTL_GMP_LIP=off NATIVE=off \
                CXXFLAGS="-O2 -march=x86-64"
        else
            ./configure PREFIX=../../ntl-install NTL_GMP_LIP=off
        fi
        ;;
    *)
        ./configure PREFIX=../../ntl-install NTL_GMP_LIP=off
        ;;
esac
make
make install
