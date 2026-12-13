// levenshtein_dp - Deterministic large-scale Levenshtein edit-distance wavefront
// dynamic programming over two pseudo-random 4-letter (ACGT-like) sequences (C++).
//
// Classic O(min(m, n)) single-row in-place recurrence with a carried diagonal.
// Usage: levenshtein_dp [N] (default N = 1000)
#include <cinttypes>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

constexpr std::uint64_t kMask56 = 0x00FFFFFFFFFFFFFFULL;
constexpr long kMaxN = 100000;

inline std::int64_t next_rng(std::int64_t &state) {
    state = (state * INT64_C(1103515245) + INT64_C(12345)) & INT64_C(0x7FFFFFFF);
    return state;
}

}  // namespace

int main(int argc, char **argv) {
    long raw = (argc > 1) ? std::atol(argv[1]) : 1000;
    if (raw < 4) {
        raw = 4;
    }
    if (raw > kMaxN) {
        raw = kMaxN;
    }
    const std::int32_t m = static_cast<std::int32_t>(raw);
    const std::int32_t n = m - m / 4;

    std::vector<std::uint8_t> a(static_cast<std::size_t>(m));
    std::vector<std::uint8_t> b(static_cast<std::size_t>(n));
    std::int64_t rng = 42;
    for (auto &s : a) {
        s = static_cast<std::uint8_t>((next_rng(rng) >> 16) & 3);
    }
    for (auto &s : b) {
        s = static_cast<std::uint8_t>((next_rng(rng) >> 16) & 3);
    }

    std::vector<std::int32_t> row(static_cast<std::size_t>(n) + 1);
    for (std::int32_t j = 0; j <= n; ++j) {
        row[j] = j;
    }
    std::uint64_t col_chk = static_cast<std::uint64_t>(n) & kMask56;

    std::int32_t *const r = row.data();
    const std::uint8_t *const bp = b.data();
    for (std::int32_t i = 1; i <= m; ++i) {
        const std::uint8_t ai = a[i - 1];
        std::int32_t diag = r[0];
        std::int32_t left = i;
        r[0] = i;
        for (std::int32_t j = 1; j <= n; ++j) {
            const std::int32_t up = r[j];
            const std::int32_t sub = diag + (ai != bp[j - 1]);
            const std::int32_t ins_del = (up < left ? up : left) + 1;
            const std::int32_t v = sub < ins_del ? sub : ins_del;
            r[j] = v;
            diag = up;
            left = v;
        }
        col_chk = (col_chk * 31 + static_cast<std::uint64_t>(r[n])) & kMask56;
    }

    std::uint64_t row_chk = 0;
    for (const std::int32_t v : row) {
        row_chk = (row_chk * 31 + static_cast<std::uint64_t>(v)) & kMask56;
    }

    std::printf(
        "m=%" PRId32 " n=%" PRId32 " dist=%" PRId32 " row_chk=%014" PRIx64 " col_chk=%014" PRIx64 "\n",
        m, n, row[n], row_chk, col_chk
    );
    return 0;
}
