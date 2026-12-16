/*
 * fusion_pipeline_3stage - 3-stage cross-function producer-consumer pipeline
 * (`sum_all(keep_even(scale_up(xs)))`).
 *
 * Idiomatic modular C baseline (`gcc -O3 -march=native -flto`): each stage is
 * implemented as a clean, reusable function that allocates and returns its
 * output buffer, and the caller frees each intermediate buffer cleanly.
 *
 * Workload (parameter N, default 2000000, clamped to 8..=20000000):
 *   xs[i] = (i % 97) + 1  for i in 0..N
 *   ys    = scale_up(xs):   y = x * 3 + 1
 *   zs    = keep_even(ys):  keep y where y % 2 == 0
 *   sum   = sum_all(zs)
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
#define INPUT_MOD INT64_C(97)
#define SCALE_MUL INT64_C(3)
#define SCALE_ADD INT64_C(1)
#define EVEN_MOD INT64_C(2)

static int64_t *make_xs(int64_t n) {
    int64_t *xs = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    if (!xs) {
        return NULL;
    }
    for (int64_t i = 0; i < n; ++i) {
        xs[i] = (i % INPUT_MOD) + 1;
    }
    return xs;
}

static int64_t *scale_up(const int64_t *xs, int64_t n) {
    int64_t *out = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    if (!out) {
        return NULL;
    }
    for (int64_t i = 0; i < n; ++i) {
        out[i] = xs[i] * SCALE_MUL + SCALE_ADD;
    }
    return out;
}

static int64_t *keep_even(const int64_t *ys, int64_t n, int64_t *out_len) {
    int64_t *out = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    if (!out) {
        *out_len = 0;
        return NULL;
    }
    int64_t k = 0;
    for (int64_t i = 0; i < n; ++i) {
        int64_t y = ys[i];
        if ((y % EVEN_MOD) == 0) {
            out[k++] = y;
        }
    }
    *out_len = k;
    return out;
}

static int64_t sum_all(const int64_t *zs, int64_t n) {
    int64_t acc = 0;
    for (int64_t i = 0; i < n; ++i) {
        acc += zs[i];
    }
    return acc;
}

static int64_t pipeline_3stage(const int64_t *xs, int64_t n) {
    int64_t *ys = scale_up(xs, n);
    if (!ys) {
        exit(1);
    }
    int64_t zs_len = 0;
    int64_t *zs = keep_even(ys, n, &zs_len);
    free(ys);
    if (!zs) {
        exit(1);
    }
    int64_t total = sum_all(zs, zs_len);
    free(zs);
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
    int64_t *xs = make_xs(n);
    if (!xs) {
        return 1;
    }
    const int64_t total = pipeline_3stage(xs, n);
    free(xs);
    printf("n=%" PRId64 " sum=%" PRId64 "\n", n, total);
    return 0;
}
