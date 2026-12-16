/*
 * fusion_horizontal_fanout - Cross-function horizontal multi-consumer fan-out
 * (`p = produce(xs); sum_all(p) + max_all(p)`).
 *
 * Idiomatic modular C baseline (`gcc -O3 -march=native -flto`): `produce`
 * allocates and returns its transformed array, two independent consumer
 * functions (`sum_all`, `max_all`) read `p`, and the caller frees `p`.
 *
 * Workload (parameter N, default 2000000, clamped to 8..=20000000):
 *   xs[i] = (i % 251) + 1  for i in 0..N
 *   p     = produce(xs):  p[i] = xs[i] * 2 + 3
 *   total = sum_all(p) + max_all(p)
 *
 * Output:
 *   n=<N> total=<total>\n
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define MIN_N INT64_C(8)
#define MAX_N INT64_C(20000000)
#define DEFAULT_N INT64_C(2000000)
#define INPUT_MOD INT64_C(251)
#define PROD_MUL INT64_C(2)
#define PROD_ADD INT64_C(3)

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

static int64_t *produce(const int64_t *xs, int64_t n) {
    int64_t *out = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    if (!out) {
        return NULL;
    }
    for (int64_t i = 0; i < n; ++i) {
        out[i] = xs[i] * PROD_MUL + PROD_ADD;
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

static int64_t max_all(const int64_t *zs, int64_t n) {
    int64_t best = 0;
    for (int64_t i = 0; i < n; ++i) {
        if (zs[i] > best) {
            best = zs[i];
        }
    }
    return best;
}

static int64_t pipeline_horiz(const int64_t *xs, int64_t n) {
    int64_t *p = produce(xs, n);
    if (!p) {
        exit(1);
    }
    int64_t total = sum_all(p, n) + max_all(p, n);
    free(p);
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
    const int64_t total = pipeline_horiz(xs, n);
    free(xs);
    printf("n=%" PRId64 " total=%" PRId64 "\n", n, total);
    return 0;
}
