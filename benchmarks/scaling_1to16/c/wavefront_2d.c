/*
 * wavefront_2d (C11 OpenMP anti-diagonal tiled 2D wavefront baseline).
 * Matches benchmarks/scaling_1to16/zed/wavefront_2d.zed bit-for-bit.
 */
#include <omp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_ROWS = 1024,
    DEFAULT_COLS = 1024,
    TEST_ROWS = 64,
    TEST_COLS = 64,
    MIN_DIM = 4,
    MAX_DIM = 16384,
    TILE = 64,
    LCG_SEED = 42,
    LCG_MULT = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 2147483647,
    SYM_MASK = 3,
    SYM_SHIFT = 16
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

static uint32_t gen_seq(uint8_t *out, int len, uint32_t seed) {
    uint64_t st = seed;
    for (int i = 0; i < len; i++) {
        st = (st * LCG_MULT + LCG_INC) & LCG_MASK;
        out[i] = (uint8_t)((st >> SYM_SHIFT) & SYM_MASK);
    }
    return (uint32_t)st;
}

static inline int min3(int a, int b, int c) {
    int m = (a < b) ? a : b;
    return (m < c) ? m : c;
}

static int32_t run_tiled_wavefront(
    const uint8_t *a,
    const uint8_t *b,
    int rows,
    int cols,
    int32_t *h_edge,
    int32_t *v_edge
) {
    int rtiles = (rows + TILE - 1) / TILE;
    int ctiles = (cols + TILE - 1) / TILE;

    for (int j = 0; j <= cols; j++) h_edge[j] = j;
    for (int i = 0; i <= rows; i++) v_edge[i] = i;

    int total_waves = rtiles + ctiles - 1;
    for (int wave = 0; wave < total_waves; wave++) {
        int tr_lo = (wave - ctiles + 1 > 0) ? (wave - ctiles + 1) : 0;
        int tr_hi = (wave < rtiles - 1) ? wave : (rtiles - 1);
        #pragma omp parallel for schedule(static)
        for (int tr = tr_lo; tr <= tr_hi; tr++) {
            int tc = wave - tr;
            int r0 = tr * TILE;
            int r1 = (r0 + TILE < rows) ? (r0 + TILE) : rows;
            int c0 = tc * TILE;
            int c1 = (c0 + TILE < cols) ? (c0 + TILE) : cols;
            int tw = c1 - c0;

            int32_t prev[TILE + 1] = {0};
            int32_t curr[TILE + 1] = {0};
            const int32_t *top = &h_edge[(size_t)tr * (size_t)(cols + 1) + (size_t)c0];
            for (int k = 0; k <= tw; k++) prev[k] = top[k];

            int32_t *v_in = &v_edge[(size_t)tc * (size_t)(rows + 1)];
            int32_t *v_out = &v_edge[(size_t)(tc + 1) * (size_t)(rows + 1)];
            v_out[r0] = prev[tw];

            for (int i = r0; i < r1; i++) {
                uint8_t ai = a[i];
                curr[0] = v_in[i + 1];
                for (int k = 0; k < tw; k++) {
                    int sub = (ai == b[c0 + k]) ? 0 : 1;
                    curr[k + 1] = min3(prev[k + 1] + 1, curr[k] + 1, prev[k] + sub);
                }
                v_out[i + 1] = curr[tw];
                memcpy(prev, curr, (size_t)(tw + 1) * sizeof(int32_t));
            }
            int32_t *bot = &h_edge[(size_t)(tr + 1) * (size_t)(cols + 1) + (size_t)c0];
            for (int k = 0; k <= tw; k++) bot[k] = prev[k];
        }
    }
    return h_edge[(size_t)rtiles * (size_t)(cols + 1) + (size_t)cols];
}

int main(int argc, char **argv) {
    int rows = DEFAULT_ROWS;
    int cols = DEFAULT_COLS;
    if (argc >= 2) {
        if (strcmp(argv[1], "--test") == 0) {
            rows = TEST_ROWS;
            cols = TEST_COLS;
        } else {
            rows = parse_dim(argv[1], DEFAULT_ROWS);
            cols = (argc >= 3) ? parse_dim(argv[2], rows) : rows;
        }
    }

    uint8_t *a1 = (uint8_t *)malloc((size_t)rows);
    uint8_t *b1 = (uint8_t *)malloc((size_t)cols);
    uint8_t *a2 = (uint8_t *)malloc((size_t)rows);
    uint8_t *b2 = (uint8_t *)malloc((size_t)cols);
    int rtiles = (rows + TILE - 1) / TILE;
    int ctiles = (cols + TILE - 1) / TILE;
    int32_t *h_edge = (int32_t *)malloc((size_t)(rtiles + 1) * (size_t)(cols + 1) * sizeof(int32_t));
    int32_t *v_edge = (int32_t *)malloc((size_t)(ctiles + 1) * (size_t)(rows + 1) * sizeof(int32_t));
    if (!a1 || !b1 || !a2 || !b2 || !h_edge || !v_edge) {
        fprintf(stderr, "wavefront_2d: OOM\n");
        return 1;
    }

    uint32_t st = gen_seq(a1, rows, LCG_SEED);
    st = gen_seq(b1, cols, st);
    st = gen_seq(a2, rows, st);
    (void)gen_seq(b2, cols, st);

    int32_t d1 = run_tiled_wavefront(a1, b1, rows, cols, h_edge, v_edge);
    int32_t d2 = run_tiled_wavefront(a2, b2, rows, cols, h_edge, v_edge);
    printf("m=%d n=%d dist1=%d dist2=%d sum=%d\n", rows, cols, d1, d2, d1 + d2);

    free(a1);
    free(b1);
    free(a2);
    free(b2);
    free(h_edge);
    free(v_edge);
    return 0;
}
