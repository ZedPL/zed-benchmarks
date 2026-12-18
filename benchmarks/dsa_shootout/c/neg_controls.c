/*
 * neg_controls.c - Fail-closed negative controls for benchmarks/dsa_shootout.
 *   1. quad  : deliberate O(N^2) nested loop (~64x on 1x -> 8x; rejected > 10.5x)
 *   2. alloc : deliberate O(N) heap allocation inside O(N) loop (~64x work & heap; rejected)
 *   3. sub   : deliberate O(1) LCG constant-work control (s = s * 6364136223846793005 + (i | 1)
 *              so GCC/LLVM cannot fold it to a compile-time constant; ~1.0x on 1x -> 8x; rejected)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint64_t run_quad(int64_t n) {
    uint64_t acc = 0;
    for (int64_t i = 0; i < n; ++i) {
        uint64_t s = 0;
        for (int64_t j = 0; j < n; ++j) {
            s += (uint64_t)((i * 31 + j) ^ 17);
        }
        acc += s;
    }
    return acc;
}

static uint64_t run_alloc(int64_t n, uint64_t *heap_bytes_out) {
    uint64_t acc = 0;
    uint64_t total_bytes = 0;
    for (int64_t step = 0; step < n; ++step) {
        size_t bytes = (size_t)n * sizeof(int64_t);
        int64_t *buf = (int64_t *)malloc(bytes ? bytes : 8);
        if (!buf) {
            exit(1);
        }
        total_bytes += (uint64_t)bytes;
        for (int64_t k = 0; k < n; ++k) {
            buf[k] = (step + k) % 251;
        }
        for (int64_t k = 0; k < n; ++k) {
            acc += (uint64_t)buf[k];
        }
        free(buf);
    }
    *heap_bytes_out = total_bytes;
    return acc;
}

static uint64_t run_sub(int64_t n) {
    /* Fixed 4096-step LCG regardless of N (only seeds with N) so compiler cannot fold to O(1) const. */
    uint64_t s = (uint64_t)n ^ UINT64_C(0x9E3779B97F4A7C15);
    for (int64_t i = 0; i < 4096; ++i) {
        s = s * UINT64_C(6364136223846793005) + ((uint64_t)i | UINT64_C(1));
    }
    return s;
}

int main(int argc, char **argv) {
    const char *mode = (argc > 1) ? argv[1] : "quad";
    int64_t n = (argc > 2) ? strtoll(argv[2], NULL, 10) : 128;
    if (n < 1) {
        n = 1;
    }
    uint64_t heap_bytes = 0;
    uint64_t val = 0;
    if (strcmp(mode, "alloc") == 0) {
        val = run_alloc(n, &heap_bytes);
    } else if (strcmp(mode, "sub") == 0) {
        val = run_sub(n);
    } else {
        mode = "quad";
        val = run_quad(n);
    }
    printf("mode=%s n=%" PRId64 " heap_bytes=%" PRIu64 " val=%" PRIu64 "\n",
           mode, n, heap_bytes, val);
    return 0;
}
