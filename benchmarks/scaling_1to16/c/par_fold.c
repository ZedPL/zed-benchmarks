/*
 * par_fold (C11 OpenMP baseline) — associative Collatz + Horner map-reduce.
 * Matches benchmarks/scaling_1to16/zed/par_fold.zed bit-for-bit.
 */
#include <omp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_N = 250000,
    TEST_N = 1024,
    MAX_N = 5000000,
    COLLATZ_OFFSET = 100000,
    COLLATZ_SPAN = 65536,
    COLLATZ_MAX_STEPS = 256,
    HORNER_A = 131,
    HORNER_B = 17,
    HORNER_C = 31,
    PEAK_MOD = 65521,
    IDX_MOD = 1021,
    POLY_MOD = 1000003
};

static int64_t parse_clamped(const char *s, int64_t fallback) {
    if (!s || !*s) return fallback;
    char *end = NULL;
    long long v = strtoll(s, &end, 10);
    if (end == s) return fallback;
    if (v < 1) return 1;
    if (v > MAX_N) return MAX_N;
    return (int64_t)v;
}

static int64_t item_work(int64_t idx) {
    int64_t start = COLLATZ_OFFSET + (idx % COLLATZ_SPAN);
    int64_t v = start;
    int64_t peak = start;
    int64_t steps = 0;
    for (int64_t step = 0; step < COLLATZ_MAX_STEPS && v > 1; step++) {
        v = (v % 2 == 0) ? (v / 2) : (3 * v + 1);
        if (v > peak) peak = v;
        steps++;
    }
    int64_t h1 = (steps * HORNER_A + (peak % PEAK_MOD)) % POLY_MOD;
    return (h1 * HORNER_B + (idx % IDX_MOD) * HORNER_C) % POLY_MOD;
}

int main(int argc, char **argv) {
    int64_t n = DEFAULT_N;
    if (argc >= 2) {
        n = (strcmp(argv[1], "--test") == 0) ? TEST_N : parse_clamped(argv[1], DEFAULT_N);
    }

    int64_t total = 0;
    int64_t max_item = 0;
    #pragma omp parallel for reduction(+:total) reduction(max:max_item) schedule(static)
    for (int64_t i = 0; i < n; i++) {
        int64_t w = item_work(i);
        total += w;
        if (w > max_item) max_item = w;
    }

    printf("items=%lld total=%lld max_item=%lld\n",
           (long long)n, (long long)total, (long long)max_item);
    return 0;
}
