/*
 * Deterministic 2D weighted Longest Common Subsequence (LCS) wavefront DP
 * benchmark (`wavefront_dp_lcs`) — clean, idiomatic C11 baseline.
 *
 * Synthesizes two 16-symbol integer sequences `a[0..rows]` and `b[0..cols]`
 * from a single 31-bit LCG stream (`seed = 42`, symbol `(s >> 16) & 15`),
 * evaluates the 2D weighted LCS recurrence using two rolling rows of size
 * `cols + 1`, and prints the final weighted LCS score plus 56-bit rolling
 * checksums of the final row and final column.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 1000,
    MIN_N = 4,
    MAX_N = 100000,
    SYM_MASK = 15,
    SYM_SHIFT = 16,
    MATCH_BASE = 2,
    WEIGHT_MASK = 3,
    LCG_SEED = 42,
    LCG_MULT = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 2147483647,
    CHK_MULT = 31
};

static const uint64_t MASK56 = UINT64_C(72057594037927935);

typedef struct {
    int64_t score;
    uint64_t row_chk;
    uint64_t col_chk;
} DpResult;

static int parse_dim(const char *arg, int fallback) {
    if (!arg || !*arg) {
        return fallback;
    }
    char *end = NULL;
    long v = strtol(arg, &end, 10);
    if (end == arg) {
        return fallback;
    }
    if (v < MIN_N) {
        return MIN_N;
    }
    if (v > MAX_N) {
        return MAX_N;
    }
    return (int)v;
}

static uint32_t gen_seq(int len, uint32_t state, uint8_t *out) {
    uint64_t s = state;
    for (int i = 0; i < len; i++) {
        s = (s * (uint64_t)LCG_MULT + (uint64_t)LCG_INC) & (uint64_t)LCG_MASK;
        out[i] = (uint8_t)((s >> SYM_SHIFT) & SYM_MASK);
    }
    return (uint32_t)s;
}

static int64_t max_i64(int64_t a, int64_t b) {
    return a >= b ? a : b;
}

static DpResult run_wavefront_lcs(const uint8_t *a, int rows,
                                  const uint8_t *b, int cols) {
    int64_t *prev = (int64_t *)calloc((size_t)(cols + 1), sizeof(int64_t));
    int64_t *curr = (int64_t *)calloc((size_t)(cols + 1), sizeof(int64_t));
    if (!prev || !curr) {
        free(prev);
        free(curr);
        fprintf(stderr, "out of memory\n");
        exit(1);
    }

    uint64_t col_chk = 0;
    for (int i = 0; i < rows; i++) {
        uint8_t ai = a[i];
        int64_t match_gain = (int64_t)(MATCH_BASE + (ai & WEIGHT_MASK));
        curr[0] = 0;
        int64_t left = 0;
        for (int j = 0; j < cols; j++) {
            int64_t up = prev[j + 1];
            int64_t diag = prev[j];
            int64_t best = max_i64(up, left);
            if (ai == b[j]) {
                best = max_i64(best, diag + match_gain);
            }
            curr[j + 1] = best;
            left = best;
        }
        col_chk = (col_chk * (uint64_t)CHK_MULT + (uint64_t)left) & MASK56;
        int64_t *tmp = prev;
        prev = curr;
        curr = tmp;
    }

    uint64_t row_chk = 0;
    for (int j = 0; j <= cols; j++) {
        row_chk = (row_chk * (uint64_t)CHK_MULT + (uint64_t)prev[j]) & MASK56;
    }

    DpResult res;
    res.score = prev[cols];
    res.row_chk = row_chk;
    res.col_chk = col_chk;

    free(prev);
    free(curr);
    return res;
}

int main(int argc, char **argv) {
    int rows = (argc >= 2) ? parse_dim(argv[1], DEFAULT_N) : DEFAULT_N;
    int cols = (argc >= 3) ? parse_dim(argv[2], rows) : rows;

    uint8_t *a = (uint8_t *)malloc((size_t)rows * sizeof(uint8_t));
    uint8_t *b = (uint8_t *)malloc((size_t)cols * sizeof(uint8_t));
    if (!a || !b) {
        free(a);
        free(b);
        fprintf(stderr, "out of memory\n");
        return 1;
    }

    uint32_t state = gen_seq(rows, LCG_SEED, a);
    (void)gen_seq(cols, state, b);

    DpResult res = run_wavefront_lcs(a, rows, b, cols);
    printf("rows=%d cols=%d score=%lld row_chk=%014llx col_chk=%014llx\n",
           rows, cols,
           (long long)res.score,
           (unsigned long long)res.row_chk,
           (unsigned long long)res.col_chk);

    free(a);
    free(b);
    return 0;
}
