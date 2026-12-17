/*
 * ump_quant_shortcircuit - Collection Quantifiers, Witness Search, Partition &
 * Sliding Windows C11 baseline.
 *
 * Idiomatic modular C baseline: linear loops for any/all/none/find/count,
 * two heap-allocated partition buffers, and a 3-element sliding window scan.
 *
 * Usage: ump_quant_shortcircuit [N] (default N = 16384)
 */
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 16384,
    MIN_N = 16,
    MAX_N = 1000000,
    GEN_MUL = 37,
    GEN_ADD = 13,
    GEN_MOD = 1009,
    TARGET_ANY = 199,
    FIND_THRESH = 900,
    PART_THRESH = 500,
    FLAG_ANY = 1,
    FLAG_ALL = 2,
    FLAG_NONE = 4,
    NOT_FOUND = -1
};

static int64_t *make_seq(int64_t n) {
    int64_t *xs = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    if (!xs) {
        exit(1);
    }
    for (int64_t i = 0; i < n; ++i) {
        xs[i] = (i * GEN_MUL + GEN_ADD) % GEN_MOD + 1;
    }
    return xs;
}

static bool has_any_eq(const int64_t *xs, int64_t n, int64_t target) {
    for (int64_t i = 0; i < n; ++i) {
        if (xs[i] == target) {
            return true;
        }
    }
    return false;
}

static bool all_positive(const int64_t *xs, int64_t n) {
    for (int64_t i = 0; i < n; ++i) {
        if (xs[i] <= 0) {
            return false;
        }
    }
    return true;
}

static bool none_negative(const int64_t *xs, int64_t n) {
    for (int64_t i = 0; i < n; ++i) {
        if (xs[i] < 0) {
            return false;
        }
    }
    return true;
}

static int64_t find_gt(const int64_t *xs, int64_t n, int64_t thresh) {
    for (int64_t i = 0; i < n; ++i) {
        if (xs[i] > thresh) {
            return xs[i];
        }
    }
    return NOT_FOUND;
}

static int64_t count_evens(const int64_t *xs, int64_t n) {
    int64_t acc = 0;
    for (int64_t i = 0; i < n; ++i) {
        if ((xs[i] % 2) == 0) {
            acc++;
        }
    }
    return acc;
}

static void partition_thresh(const int64_t *xs, int64_t n, int64_t thresh,
                             int64_t *hi_len_out, int64_t *lo_len_out) {
    int64_t *hi = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    int64_t *lo = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    if (!hi || !lo) {
        free(hi);
        free(lo);
        exit(1);
    }
    int64_t hi_len = 0;
    int64_t lo_len = 0;
    for (int64_t i = 0; i < n; ++i) {
        if (xs[i] >= thresh) {
            hi[hi_len++] = xs[i];
        } else {
            lo[lo_len++] = xs[i];
        }
    }
    *hi_len_out = hi_len;
    *lo_len_out = lo_len;
    free(hi);
    free(lo);
}

static int64_t count_mono_windows(const int64_t *xs, int64_t n) {
    int64_t acc = 0;
    for (int64_t i = 0; i + 2 < n; ++i) {
        if (xs[i] < xs[i + 1] && xs[i + 1] < xs[i + 2]) {
            acc++;
        }
    }
    return acc;
}

int main(int argc, char **argv) {
    long raw = (argc > 1) ? atol(argv[1]) : (long)DEFAULT_N;
    if (raw < (long)MIN_N) {
        raw = (long)MIN_N;
    }
    if (raw > (long)MAX_N) {
        raw = (long)MAX_N;
    }
    const int64_t n = (int64_t)raw;
    int64_t *xs = make_seq(n);
    const int64_t flags = (has_any_eq(xs, n, TARGET_ANY) ? FLAG_ANY : 0) +
                          (all_positive(xs, n) ? FLAG_ALL : 0) +
                          (none_negative(xs, n) ? FLAG_NONE : 0);
    const int64_t wit = find_gt(xs, n, FIND_THRESH);
    const int64_t evens = count_evens(xs, n);
    int64_t hi_len = 0;
    int64_t lo_len = 0;
    partition_thresh(xs, n, PART_THRESH, &hi_len, &lo_len);
    const int64_t mono = count_mono_windows(xs, n);
    free(xs);
    printf("n=%" PRId64 " flags=%" PRId64 " wit=%" PRId64 " evens=%" PRId64
           " hi=%" PRId64 " lo=%" PRId64 " mono=%" PRId64 "\n",
           n, flags, wit, evens, hi_len, lo_len, mono);
    return 0;
}
