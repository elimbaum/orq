/**
 * @file micro_vector_hotpath.cpp
 * @brief Local CPU microbenchmarks for two Vector/EVector layout questions:
 *
 *   1. Unmapped Vector arithmetic via operator[] vs. a contiguous span / raw
 *      pointer loop (the candidate fast path).
 *   2. EVector replica-list storage: today's std::vector<Vector> (heap) vs. a
 *      stack std::array<Vector, ReplicationNumber>.
 *
 * These are plaintext, single-threaded measurements. They do not change
 * production code. Run with the usual MPI launcher, e.g.
 *
 *   mpirun -n 4 ./micro_vector_hotpath -r 1048576
 *
 * Optional: -reps N  (overrides the per-size repetition heuristic)
 *
 * On macOS this reports wall time only. malloc-call counts and SIMD
 * confirmation (perf / compiler vectorizer remarks) are more reliable on
 * Linux; see the notes printed at startup.
 */

#include <algorithm>
#include <array>
#include <chrono>
#include <iomanip>
#include <numeric>
#include <span>
#include <vector>

#include "orq.h"
#include "profiling/stopwatch.h"

using namespace orq::debug;
using namespace orq::service;
using namespace COMPILED_MPC_PROTOCOL_NAMESPACE;
using steady = std::chrono::steady_clock;

#if DEFAULT_BITWIDTH == 64
using T = int64_t;
#else
using T = int32_t;
#endif

namespace {

volatile T g_sink;

void sink_vec(const orq::Vector<T>& v) { g_sink = v[0] + v[v.size() - 1]; }

template <typename F>
double time_seconds(int reps, F&& fn) {
    fn();  // warmup
    const auto t0 = steady::now();
    for (int i = 0; i < reps; ++i) {
        fn();
    }
    const auto t1 = steady::now();
    return std::chrono::duration<double>(t1 - t0).count();
}

int reps_for(size_t n, int override_reps, size_t elem_budget) {
    if (override_reps > 0) {
        return override_reps;
    }
    const size_t n_clamped = std::max<size_t>(n, 1);
    return static_cast<int>(std::max<size_t>(8, elem_budget / n_clamped));
}

void print_row(const std::string& label, double seconds, int reps, size_t n, int replicas = 1) {
    const double ns_op = seconds * 1e9 / reps;
    const double ns_elem = seconds * 1e9 / (static_cast<double>(reps) * n * replicas);
    single_cout("  " << std::left << std::setw(28) << label << std::right << std::setw(10)
                     << std::fixed << std::setprecision(3) << (seconds * 1e3) << " ms  " << std::setw(10)
                     << std::setprecision(2) << ns_op << " ns/op  " << std::setw(8)
                     << std::setprecision(3) << ns_elem << " ns/elem");
}

orq::Vector<T> add_via_span(const orq::Vector<T>& x, const orq::Vector<T>& y) {
    orq::Vector<T> res(x.size());
    auto xs = x.span();
    auto ys = y.span();
    auto rs = res.span();
    for (size_t i = 0; i < xs.size(); ++i) {
        rs[i] = xs[i] + ys[i];
    }
    return res;
}

orq::Vector<T> add_via_restrict(const orq::Vector<T>& x, const orq::Vector<T>& y) {
    orq::Vector<T> res(x.size());
    const size_t n = x.size();
    const T* __restrict xs = x.span().data();
    const T* __restrict ys = y.span().data();
    T* __restrict rs = res.span().data();
    for (size_t i = 0; i < n; ++i) {
        rs[i] = xs[i] + ys[i];
    }
    return res;
}

void add_assign_via_span(orq::Vector<T>& x, const orq::Vector<T>& y) {
    auto xs = x.span();
    auto ys = y.span();
    for (size_t i = 0; i < xs.size(); ++i) {
        xs[i] += ys[i];
    }
}

template <int R>
std::array<orq::Vector<T>, R> replica_array_like(size_t n, T fill = T{}) {
    static_assert(R >= 1 && R <= 3, "bench helper covers 1PC/3PC/4PC replica counts");
    if constexpr (R == 1) {
        return {orq::Vector<T>(n, fill)};
    } else if constexpr (R == 2) {
        return {orq::Vector<T>(n, fill), orq::Vector<T>(n, fill)};
    } else {
        return {orq::Vector<T>(n, fill), orq::Vector<T>(n, fill), orq::Vector<T>(n, fill)};
    }
}

template <int R>
std::array<orq::Vector<T>, R> add_replicas_array(const EVector<T>& a, const EVector<T>& b) {
    static_assert(R >= 1 && R <= 3);
    if constexpr (R == 1) {
        return {a(0) + b(0)};
    } else if constexpr (R == 2) {
        return {a(0) + b(0), a(1) + b(1)};
    } else {
        return {a(0) + b(0), a(1) + b(1), a(2) + b(2)};
    }
}

template <int R>
EVector<T> add_evector_via_array(const EVector<T>& a, const EVector<T>& b) {
    auto replicas = add_replicas_array<R>(a, b);
    // Reconstruct an EVector the way today's constructor requires: this still
    // heap-allocates the replica list for the *result*. The array only avoids
    // the temporary std::vector inside operator+.
    return EVector<T>(std::vector<orq::Vector<T>>(replicas.begin(), replicas.end()),
                      a.getPrecision());
}

}  // namespace

int main(int argc, char** argv) {
    orq_init(argc, argv);
    auto pID = runTime->getPartyID();

    if (pID != 0) {
        return 0;
    }

    const auto test_size = runTime->getArg<size_t>("test-size", "r", 1 << 20);
    const auto override_reps = runTime->getArg<int>("reps", "R", 0);

    constexpr int R = EVector<T>::replicationNumber;

    single_cout("micro_vector_hotpath  n_max=" << test_size << "  bitwidth="
                                               << std::numeric_limits<std::make_unsigned_t<T>>::digits
                                               << "  replicas=" << R);
    single_cout(
        "macOS: wall time only. Linux: `perf stat -e cycles,instructions,cache-misses` "
        "and `-Rpass=loop-vectorize` show whether the span loop vectorizes.");
    single_cout("");

    std::vector<size_t> sizes = {8, 64, 256, 4096, 65536};
    if (test_size > sizes.back()) {
        sizes.push_back(test_size);
    } else if (std::find(sizes.begin(), sizes.end(), test_size) == sizes.end()) {
        sizes.push_back(test_size);
        std::sort(sizes.begin(), sizes.end());
    }

    stopwatch::timepoint("Start");

    // ------------------------------------------------------------------
    // 1. Unmapped Vector + vs span / restrict, plus mapped contrast
    // ------------------------------------------------------------------
    single_cout("=== 1. Vector add: operator[] vs span vs mapping ===");
    for (size_t n : sizes) {
        if (n == 0) {
            continue;
        }
        const int reps = reps_for(n, override_reps, /*elem_budget=*/40'000'000);
        single_cout("n=" << n << "  reps=" << reps);

        orq::Vector<T> a(n), b(n);
        runTime->populateLocalRandom(a);
        runTime->populateLocalRandom(b);

        std::vector<orq::VectorSizeType> identity(n), reversed(n);
        std::iota(identity.begin(), identity.end(), 0);
        for (size_t i = 0; i < n; ++i) {
            reversed[i] = n - 1 - i;
        }
        auto a_id = a.mapping_reference(identity);
        auto b_id = b.mapping_reference(identity);
        auto a_rev = a.mapping_reference(reversed);
        auto b_rev = b.mapping_reference(reversed);

        {
            auto s = time_seconds(reps, [&] {
                auto c = a + b;
                sink_vec(c);
            });
            print_row("unmapped operator+", s, reps, n);
        }
        {
            orq::Vector<T> acc = a;
            auto s = time_seconds(reps, [&] {
                acc += b;
                sink_vec(acc);
            });
            print_row("unmapped operator+=", s, reps, n);
        }
        {
            auto s = time_seconds(reps, [&] {
                auto c = add_via_span(a, b);
                sink_vec(c);
            });
            print_row("unmapped span+", s, reps, n);
        }
        {
            auto s = time_seconds(reps, [&] {
                auto c = add_via_restrict(a, b);
                sink_vec(c);
            });
            print_row("unmapped restrict+", s, reps, n);
        }
        {
            orq::Vector<T> acc = a;
            auto s = time_seconds(reps, [&] {
                add_assign_via_span(acc, b);
                sink_vec(acc);
            });
            print_row("unmapped span+=", s, reps, n);
        }
        {
            auto s = time_seconds(reps, [&] {
                auto c = a_id + b_id;
                sink_vec(c);
            });
            print_row("identity-mapped +", s, reps, n);
        }
        {
            auto s = time_seconds(reps, [&] {
                auto c = a_rev + b_rev;
                sink_vec(c);
            });
            print_row("reversed-mapped +", s, reps, n);
        }
    }

    stopwatch::timepoint("Vector add sweep");

    // ------------------------------------------------------------------
    // 2. EVector replica-list: std::vector vs std::array
    // ------------------------------------------------------------------
    single_cout("");
    single_cout("=== 2. EVector replica list: vector vs array ===");
    single_cout(
        "operator+ builds a temporary std::vector<Vector> then moves it into the result. "
        "array (no wrap) keeps replicas on the stack and never builds EVector. "
        "array (wrap) rebuilds EVector, so it still pays one heap allocation for contents.");

    for (size_t n : sizes) {
        const int reps = reps_for(n, override_reps, /*elem_budget=*/15'000'000);
        single_cout("n=" << n << "  reps=" << reps << "  R=" << R);

        EVector<T> ea(n), eb(n);
        for (int i = 0; i < R; ++i) {
            runTime->populateLocalRandom(ea(i));
            runTime->populateLocalRandom(eb(i));
        }

        {
            auto s = time_seconds(reps, [&] {
                auto c = ea + eb;
                sink_vec(c(0));
            });
            print_row("EVector operator+", s, reps, n, R);
        }
        {
            EVector<T> acc = ea;
            auto s = time_seconds(reps, [&] {
                acc += eb;
                sink_vec(acc(0));
            });
            print_row("EVector operator+=", s, reps, n, R);
        }
        {
            auto s = time_seconds(reps, [&] {
                auto c = add_evector_via_array<R>(ea, eb);
                sink_vec(c(0));
            });
            print_row("array then wrap EVector", s, reps, n, R);
        }
        {
            auto s = time_seconds(reps, [&] {
                auto out = add_replicas_array<R>(ea, eb);
                sink_vec(out[0]);
            });
            print_row("array, no EVector wrap", s, reps, n, R);
        }
    }

    stopwatch::timepoint("EVector add sweep");

    // ------------------------------------------------------------------
    // 2b. Isolate the replica-container allocation (almost no arithmetic)
    // ------------------------------------------------------------------
    single_cout("");
    single_cout("=== 2b. Replica container only (shallow Vector copies, n=1) ===");
    {
        const int reps = override_reps > 0 ? override_reps : 2'000'000;
        auto src = replica_array_like<R>(1, T{1});
        for (int i = 0; i < R; ++i) {
            src[i][0] = static_cast<T>(i + 1);
        }

        {
            auto s = time_seconds(reps, [&] {
                std::vector<orq::Vector<T>> res;
                res.reserve(R);
                for (int i = 0; i < R; ++i) {
                    res.push_back(src[i]);
                }
                g_sink = res[0][0];
            });
            print_row("std::vector + push_back", s, reps, 1, R);
        }
        {
            auto dest = replica_array_like<R>(1);
            auto s = time_seconds(reps, [&] {
                for (int i = 0; i < R; ++i) {
                    dest[i] = src[i];
                }
                g_sink = dest[0][0];
            });
            print_row("std::array assign", s, reps, 1, R);
        }
        {
            auto s = time_seconds(reps, [&] {
                std::vector<orq::Vector<T>> res;
                res.reserve(R);
                for (int i = 0; i < R; ++i) {
                    res.push_back(src[i % 3]);
                }
                EVector<T> ev(std::move(res), 0);
                g_sink = ev(0)[0];
            });
            print_row("vector + EVector ctor", s, reps, 1, R);
        }
        single_cout("  (ns/elem here is not meaningful; compare ns/op)");
    }

    stopwatch::timepoint("Container only");
    stopwatch::done();
    return 0;
}
