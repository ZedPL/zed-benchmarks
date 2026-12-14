/*
 * loops_u - Ben Dicken's classic 10k x 10k nested-loops benchmark plus a
 * non-hoistable dependent sibling (C `-O3 -march=native` reference).
 *
 * Workload (parameter N, default 10000, clamped to 8..=20000; u = 40):
 *   r = ((42 * 1103515245 + 12345) & 0x7FFFFFFF) % N
 *   Part A (classic hoistable):
 *     for i in 0..N:
 *       for j in 0..N:
 *         a[i] = a[i] + j % u
 *       a[i] += r
 *   Part B (non-hoistable dependent sibling, exercises iv_mod_sr / SIMD / multicore):
 *     for i in 0..N:
 *       for j in 0..N:
 *         b[i] = b[i] + (i + j) % u
 *       b[i] += r
 *
 * Output:
 *   n=<N> u=40 r=<r> classic=<a[r]> dep=<b[r]> chk=<14-hex>\n
 *
 * Usage: loops_u [N] (default N = 10000)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define MASK56 UINT64_C(0x00FFFFFFFFFFFFFF)
#define MAX_N 20000

int main(int argc, char **argv) {
    long raw = (argc > 1) ? atol(argv[1]) : 10000;
    if (raw < 8) {
        raw = 8;
    }
    if (raw > MAX_N) {
        raw = MAX_N;
    }
    const int64_t n = (int64_t)raw;
    const int64_t u = 40;
    const int64_t r = ((INT64_C(42) * INT64_C(1103515245) + INT64_C(12345)) & INT64_C(0x7FFFFFFF)) % n;

    int64_t *a = (int64_t *)calloc((size_t)n, sizeof(int64_t));
    int64_t *b = (int64_t *)calloc((size_t)n, sizeof(int64_t));
    if (!a || !b) {
        return 1;
    }

    /* Part A: classic Ben Dicken nested loop (`a[i] = a[i] + j % u; a[i] += r`). */
    for (int64_t i = 0; i < n; ++i) {
        int64_t acc = 0;
        for (int64_t j = 0; j < n; ++j) {
            acc += j % u;
        }
        a[i] = acc + r;
    }

    /* Part B: non-hoistable dependent sibling (`b[i] = b[i] + (i + j) % u; b[i] += r`). */
    for (int64_t i = 0; i < n; ++i) {
        int64_t acc = 0;
        for (int64_t j = 0; j < n; ++j) {
            acc += (i + j) % u;
        }
        b[i] = acc + r;
    }

    uint64_t sum_a = 0;
    uint64_t sum_b = 0;
    for (int64_t i = 0; i < n; ++i) {
        sum_a = (sum_a + (uint64_t)a[i]) & MASK56;
        sum_b = (sum_b + (uint64_t)b[i]) & MASK56;
    }
    const uint64_t chk = (sum_a * 31 + sum_b) & MASK56;

    printf(
        "n=%" PRId64 " u=%" PRId64 " r=%" PRId64 " classic=%" PRId64 " dep=%" PRId64 " chk=%014" PRIx64 "\n",
        n, u, r, a[r], b[r], chk
    );

    free(b);
    free(a);
    return 0;
}
