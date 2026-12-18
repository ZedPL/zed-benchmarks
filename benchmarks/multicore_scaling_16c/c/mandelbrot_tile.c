/*
 * mandelbrot_tile (C11 OpenMP baseline) — Q16.16 deterministic tiled Mandelbrot reduction.
 * Matches benchmarks/multicore_scaling_16c/zed/mandelbrot_tile.zed bit-for-bit.
 */
#include <omp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_ROWS = 512,
    DEFAULT_COLS = 512,
    TEST_DIM = 64,
    MIN_DIM = 16,
    MAX_DIM = 8192,
    NUM_TILES = 16,
    MAX_ITER = 50,
    SCALE = 65536,
    ESCAPE_SQ = 262144,
    CR_MIN = -131072,
    CR_SPAN = 196608,
    CI_MIN = -81920,
    CI_SPAN = 163840
};

static int parse_dim(const char *s, int fallback) {
    if (!s || !*s) return fallback;
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (end == s) return fallback;
    if (v < MIN_DIM) return MIN_DIM;
    if (v > MAX_DIM) return MAX_DIM;
    return (int)v;
}

static inline int64_t fdiv_trunc(int64_t a, int64_t b) {
    return a / b;
}

int main(int argc, char **argv) {
    int rows = DEFAULT_ROWS;
    int cols = DEFAULT_COLS;
    if (argc >= 2) {
        if (strcmp(argv[1], "--test") == 0) {
            rows = TEST_DIM;
            cols = TEST_DIM;
        } else {
            rows = parse_dim(argv[1], DEFAULT_ROWS);
            cols = (argc >= 3) ? parse_dim(argv[2], rows) : rows;
        }
    }

    int64_t total_inside = 0;
    int64_t total_iters = 0;

    #pragma omp parallel for reduction(+:total_inside,total_iters) schedule(static)
    for (int t = 0; t < NUM_TILES; t++) {
        int r0 = (t * rows) / NUM_TILES;
        int r1 = ((t + 1) * rows) / NUM_TILES;
        int64_t loc_in = 0;
        int64_t loc_it = 0;
        for (int r = r0; r < r1; r++) {
            int64_t ci = CI_MIN + fdiv_trunc((int64_t)r * CI_SPAN, rows);
            for (int c = 0; c < cols; c++) {
                int64_t cr = CR_MIN + fdiv_trunc((int64_t)c * CR_SPAN, cols);
                int64_t zr = 0;
                int64_t zi = 0;
                int it = 0;
                while (it < MAX_ITER) {
                    int64_t zr2 = fdiv_trunc(zr * zr, SCALE);
                    int64_t zi2 = fdiv_trunc(zi * zi, SCALE);
                    if (zr2 + zi2 > ESCAPE_SQ) break;
                    int64_t nzi = fdiv_trunc(2 * zr * zi, SCALE) + ci;
                    zr = zr2 - zi2 + cr;
                    zi = nzi;
                    it++;
                }
                loc_it += it;
                if (it == MAX_ITER) loc_in++;
            }
        }
        total_inside += loc_in;
        total_iters += loc_it;
    }

    printf("rows=%d cols=%d tiles=%d inside=%lld iter_sum=%lld\n",
           rows, cols, NUM_TILES, (long long)total_inside, (long long)total_iters);
    return 0;
}
