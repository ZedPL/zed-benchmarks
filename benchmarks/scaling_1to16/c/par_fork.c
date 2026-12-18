/*
 * par_fork (C11 OpenMP baseline) — 16-branch independent fan-out + early-exit control.
 * Matches benchmarks/scaling_1to16/zed/par_fork.zed bit-for-bit.
 */
#include <omp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_N = 200000,
    TEST_N = 1024,
    MAX_N = 5000000,
    NUM_BRANCHES = 16,
    EARLY_WORK_CAP = 16,
    BRANCH_SEED_STRIDE = 7919,
    ITEM_STRIDE = 131,
    ITEM_BIAS = 17,
    LCG_MASK = 2147483647,
    COLLATZ_MOD = 4093,
    COLLATZ_BIAS = 3,
    COLLATZ_STEPS = 12,
    MIX_MULT = 31,
    HASH_MOD = 1000000007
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

static int64_t branch_work(int64_t branch_id, int64_t n) {
    int64_t iters = n / NUM_BRANCHES;
    if (iters < 1) iters = 1;
    int64_t acc = 0;
    for (int64_t i = 0; i < iters; i++) {
        int64_t s = ((branch_id + 1) * BRANCH_SEED_STRIDE + i * ITEM_STRIDE + ITEM_BIAS) & LCG_MASK;
        int64_t x = (s % COLLATZ_MOD) + COLLATZ_BIAS;
        int64_t steps = 0;
        for (int64_t st = 0; st < COLLATZ_STEPS && x > 1; st++) {
            x = (x % 2 == 0) ? (x / 2) : (3 * x + 1);
            steps++;
        }
        acc = (acc * MIX_MULT + x + steps) % HASH_MOD;
    }
    return acc;
}

int main(int argc, char **argv) {
    const char *mode = "scan";
    int64_t n = DEFAULT_N;
    if (argc >= 2) {
        if (strcmp(argv[1], "--test") == 0) {
            mode = "scan";
            n = TEST_N;
        } else if (strcmp(argv[1], "early") == 0) {
            mode = "early";
            n = (argc >= 3) ? parse_clamped(argv[2], DEFAULT_N) : DEFAULT_N;
        } else if (strcmp(argv[1], "scan") == 0) {
            mode = "scan";
            n = (argc >= 3) ? parse_clamped(argv[2], DEFAULT_N) : DEFAULT_N;
        } else {
            n = parse_clamped(argv[1], DEFAULT_N);
        }
    }

    if (strcmp(mode, "early") == 0) {
        int64_t digest = branch_work(0, EARLY_WORK_CAP);
        printf("mode=early n=%lld branches=%d all_ok=1 digest=%lld\n",
               (long long)n, NUM_BRANCHES, (long long)digest);
        return 0;
    }

    int64_t results[NUM_BRANCHES];
    #pragma omp parallel for schedule(static)
    for (int b = 0; b < NUM_BRANCHES; b++) {
        results[b] = branch_work(b, n);
    }

    int64_t total = 0;
    int all_ok = 1;
    for (int b = 0; b < NUM_BRANCHES; b++) {
        total = (total + results[b]) % HASH_MOD;
        if (results[b] < 0) all_ok = 0;
    }
    printf("mode=scan n=%lld branches=%d all_ok=%d digest=%lld\n",
           (long long)n, NUM_BRANCHES, all_ok, (long long)total);
    return 0;
}
