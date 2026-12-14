/*
 * levenshtein_rec - Reference C two-row baseline for the naive recursive 2D
 * Levenshtein edit-distance benchmark (`benchmarks/levenshtein_rec`).
 *
 * Uses the exact same deterministic 4-letter (ACGT-like) LCG sequences and
 * checksum contract as `levenshtein_dp`, paired against the idiomatic naive
 * recursive 2D Zed implementation (`zed/main.zed`) targeting Wave O22A+O22B
 * recursive-to-wavefront DP compilation.
 *
 * Usage: levenshtein_rec [N] (default N = 10)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define MASK56 UINT64_C(0x00FFFFFFFFFFFFFF)
#define MAX_N 100000

static int64_t next_rng(int64_t *state) {
    *state = (*state * INT64_C(1103515245) + INT64_C(12345)) & INT64_C(0x7FFFFFFF);
    return *state;
}

int main(int argc, char **argv) {
    long raw = (argc > 1) ? atol(argv[1]) : 10;
    if (raw < 4) {
        raw = 4;
    }
    if (raw > MAX_N) {
        raw = MAX_N;
    }
    const int32_t m = (int32_t)raw;
    const int32_t n = m - m / 4;

    uint8_t *a = (uint8_t *)malloc((size_t)m);
    uint8_t *b = (uint8_t *)malloc((size_t)n);
    int32_t *prev = (int32_t *)malloc((size_t)(n + 1) * sizeof(int32_t));
    int32_t *curr = (int32_t *)malloc((size_t)(n + 1) * sizeof(int32_t));
    if (!a || !b || !prev || !curr) {
        return 1;
    }

    int64_t rng = 42;
    for (int32_t i = 0; i < m; ++i) {
        a[i] = (uint8_t)((next_rng(&rng) >> 16) & 3);
    }
    for (int32_t j = 0; j < n; ++j) {
        b[j] = (uint8_t)((next_rng(&rng) >> 16) & 3);
    }

    for (int32_t j = 0; j <= n; ++j) {
        prev[j] = j;
    }
    uint64_t col_chk = (uint64_t)n & MASK56;

    for (int32_t i = 1; i <= m; ++i) {
        const uint8_t ai = a[i - 1];
        curr[0] = i;
        for (int32_t j = 1; j <= n; ++j) {
            const int32_t sub = prev[j - 1] + (ai != b[j - 1]);
            const int32_t up = prev[j] + 1;
            const int32_t left = curr[j - 1] + 1;
            int32_t v = up < left ? up : left;
            if (sub < v) {
                v = sub;
            }
            curr[j] = v;
        }
        col_chk = (col_chk * 31 + (uint64_t)curr[n]) & MASK56;
        int32_t *tmp = prev;
        prev = curr;
        curr = tmp;
    }

    uint64_t row_chk = 0;
    for (int32_t j = 0; j <= n; ++j) {
        row_chk = (row_chk * 31 + (uint64_t)prev[j]) & MASK56;
    }

    printf(
        "m=%" PRId32 " n=%" PRId32 " dist=%" PRId32 " row_chk=%014" PRIx64 " col_chk=%014" PRIx64 "\n",
        m, n, prev[n], row_chk, col_chk
    );

    free(curr);
    free(prev);
    free(b);
    free(a);
    return 0;
}
