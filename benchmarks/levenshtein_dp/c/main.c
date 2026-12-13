/*
 * levenshtein_dp - Deterministic large-scale Levenshtein edit-distance wavefront
 * dynamic programming over two pseudo-random 4-letter (ACGT-like) sequences (C).
 *
 * Recurrence (unit costs, 1-based prefix lengths):
 *   D[i][0] = i, D[0][j] = j
 *   D[i][j] = min(D[i-1][j] + 1, D[i][j-1] + 1, D[i-1][j-1] + (a[i-1] != b[j-1]))
 *
 * Classic O(min(m, n)) single-row cache-optimal scalar formulation: the row runs
 * over the shorter sequence b (n = N - N/4 <= m = N) and is updated in place with
 * one carried diagonal register, so the working set is 4 * (n + 1) bytes.
 *
 * Usage: levenshtein_dp [N] (default N = 1000)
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
    long raw = (argc > 1) ? atol(argv[1]) : 1000;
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
    int32_t *row = (int32_t *)malloc((size_t)(n + 1) * sizeof(int32_t));
    if (!a || !b || !row) {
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
        row[j] = j;
    }
    /* col_chk folds the last column D[0..=m][n]; D[0][n] = n. */
    uint64_t col_chk = (uint64_t)n & MASK56;

    for (int32_t i = 1; i <= m; ++i) {
        const uint8_t ai = a[i - 1];
        int32_t diag = row[0];
        int32_t left = i;
        row[0] = i;
        for (int32_t j = 1; j <= n; ++j) {
            const int32_t up = row[j];
            const int32_t sub = diag + (ai != b[j - 1]);
            const int32_t ins_del = (up < left ? up : left) + 1;
            const int32_t v = sub < ins_del ? sub : ins_del;
            row[j] = v;
            diag = up;
            left = v;
        }
        col_chk = (col_chk * 31 + (uint64_t)row[n]) & MASK56;
    }

    uint64_t row_chk = 0;
    for (int32_t j = 0; j <= n; ++j) {
        row_chk = (row_chk * 31 + (uint64_t)row[j]) & MASK56;
    }

    printf(
        "m=%" PRId32 " n=%" PRId32 " dist=%" PRId32 " row_chk=%014" PRIx64 " col_chk=%014" PRIx64 "\n",
        m, n, row[n], row_chk, col_chk
    );

    free(row);
    free(b);
    free(a);
    return 0;
}
