/*
 * fusion_range_squares - Cross-function source-free range generator -> consumer
 * (`sum_all(gen_squares(n))`).
 *
 * Idiomatic modular C baseline (`gcc -O3 -march=native -flto`): `gen_squares`
 * allocates and fills a modular output array, `sum_all` consumes it, and the
 * caller frees the buffer cleanly.
 *
 * Workload (parameter N, default 2000000, clamped to 8..=20000000):
 *   gen_squares(n)[i] = (i % 1021) * (i % 1021)  for i in 0..N
 *   sum = sum_all(gen_squares(n))
 *
 * Output:
 *   n=<N> sum=<sum>\n
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define MIN_N INT64_C(8)
#define MAX_N INT64_C(20000000)
#define DEFAULT_N INT64_C(2000000)
#define SQ_MOD INT64_C(1021)

static int64_t *gen_squares(int64_t n) {
    int64_t *out = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    if (!out) {
        return NULL;
    }
    for (int64_t i = 0; i < n; ++i) {
        int64_t r = i % SQ_MOD;
        out[i] = r * r;
    }
    return out;
}

static int64_t sum_all(const int64_t *zs, int64_t n) {
    int64_t acc = 0;
    for (int64_t i = 0; i < n; ++i) {
        acc += zs[i];
    }
    return acc;
}

static int64_t pipeline_range(int64_t n) {
    int64_t *sq = gen_squares(n);
    if (!sq) {
        exit(1);
    }
    int64_t total = sum_all(sq, n);
    free(sq);
    return total;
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
    const int64_t total = pipeline_range(n);
    printf("n=%" PRId64 " sum=%" PRId64 "\n", n, total);
    return 0;
}
