/*
 * levenshtein_dp variant - OpenMP anti-diagonal tiled wavefront reference (C).
 *
 * Same workload, recurrence, and bit-identical stdout as c/main.c, but the (m x n)
 * table is cut into R x C tiles that are scheduled along tile anti-diagonals
 * (hyperplane w(I, J) = I + J): every tile on diagonal w depends only on tiles of
 * diagonals < w, so all tiles of one diagonal run in parallel with one barrier per
 * diagonal. Inside a tile the classic single-row scalar recurrence runs on a
 * cache-resident (C + 1)-entry buffer.
 *
 * Storage is O((m / R) * n + (n / C) * m) boundary cells instead of O(m * n):
 *   hb[I][j] = D[min(I * R, m)][j]   (horizontal tile-row boundaries)
 *   vb[J][i] = D[i][min(J * C, n)]   (vertical tile-column boundaries)
 * Every boundary cell has exactly one writer tile, so there are no races.
 *
 * This is the shape Zed's wavefront planner should emit for the 2D indexed family
 * `d[i in 1..=m][j in 1..=n]` (see WAVEFRONT_ANALYSIS.md). It is NOT part of the
 * single-threaded 9x8 suite in manifest.json.
 *
 * Build: gcc -O3 -march=native -flto -fopenmp -std=c11 c_wavefront_omp.c -o lev_omp
 * Run:   OMP_NUM_THREADS=k taskset -c 0-(k-1) ./lev_omp [N] [TILE]  (default N = 1000, TILE = 256)
 */
#include <inttypes.h>
#include <omp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define MASK56 UINT64_C(0x00FFFFFFFFFFFFFF)
#define MAX_N 100000

static int64_t next_rng(int64_t *state) {
    *state = (*state * INT64_C(1103515245) + INT64_C(12345)) & INT64_C(0x7FFFFFFF);
    return *state;
}

static inline int32_t min_i32(int32_t x, int32_t y) { return x < y ? x : y; }

/* Computes tile (ti, tj): rows (r0, r1], columns (c0, c1]. */
static void run_tile(
    const uint8_t *restrict a, const uint8_t *restrict b, int32_t *restrict hb_in, int32_t *restrict hb_out,
    int32_t *restrict vb_in, int32_t *restrict vb_out, int32_t r0, int32_t r1, int32_t c0, int32_t c1,
    int32_t *restrict buf
) {
    const int32_t w = c1 - c0;
    /* buf[x] = D[r][c0 + x]; seeded with the tile's top boundary D[r0][c0..=c1]. */
    for (int32_t x = 0; x <= w; ++x) {
        buf[x] = hb_in[c0 + x];
    }
    const uint8_t *restrict bt = b + c0;
    for (int32_t i = r0 + 1; i <= r1; ++i) {
        const uint8_t ai = a[i - 1];
        int32_t diag = buf[0];
        int32_t left = vb_in[i];
        buf[0] = left;
        for (int32_t x = 1; x <= w; ++x) {
            const int32_t up = buf[x];
            const int32_t sub = diag + (ai != bt[x - 1]);
            const int32_t v = min_i32(sub, min_i32(up, left) + 1);
            buf[x] = v;
            diag = up;
            left = v;
        }
        vb_out[i] = buf[w];
    }
    for (int32_t x = 1; x <= w; ++x) {
        hb_out[c0 + x] = buf[x];
    }
}

int main(int argc, char **argv) {
    long raw = (argc > 1) ? atol(argv[1]) : 1000;
    long tile = (argc > 2) ? atol(argv[2]) : 256;
    if (raw < 4) {
        raw = 4;
    }
    if (raw > MAX_N) {
        raw = MAX_N;
    }
    if (tile < 16) {
        tile = 16;
    }
    const int32_t m = (int32_t)raw;
    const int32_t n = m - m / 4;
    const int32_t rt = (int32_t)tile; /* tile rows */
    const int32_t ct = (int32_t)tile; /* tile cols */
    const int32_t ti_count = (m + rt - 1) / rt;
    const int32_t tj_count = (n + ct - 1) / ct;

    uint8_t *a = (uint8_t *)malloc((size_t)m);
    uint8_t *b = (uint8_t *)malloc((size_t)n);
    int32_t *hb = (int32_t *)malloc((size_t)(ti_count + 1) * (size_t)(n + 1) * sizeof(int32_t));
    int32_t *vb = (int32_t *)malloc((size_t)(tj_count + 1) * (size_t)(m + 1) * sizeof(int32_t));
    if (!a || !b || !hb || !vb) {
        return 1;
    }
    int64_t rng = 42;
    for (int32_t i = 0; i < m; ++i) {
        a[i] = (uint8_t)((next_rng(&rng) >> 16) & 3);
    }
    for (int32_t j = 0; j < n; ++j) {
        b[j] = (uint8_t)((next_rng(&rng) >> 16) & 3);
    }

    /* Boundaries: D[0][j] = j, D[i][0] = i, plus the D[r][0] / D[0][c] corners of every boundary line. */
    for (int32_t j = 0; j <= n; ++j) {
        hb[j] = j;
    }
    for (int32_t ti = 1; ti <= ti_count; ++ti) {
        hb[(size_t)ti * (size_t)(n + 1)] = min_i32(ti * rt, m);
    }
    for (int32_t i = 0; i <= m; ++i) {
        vb[i] = i;
    }
    for (int32_t tj = 1; tj <= tj_count; ++tj) {
        vb[(size_t)tj * (size_t)(m + 1)] = min_i32(tj * ct, n);
    }

    const int32_t diagonals = ti_count + tj_count - 1;
#pragma omp parallel
    {
        int32_t *buf = (int32_t *)malloc((size_t)(ct + 1) * sizeof(int32_t));
        for (int32_t d = 0; d < diagonals; ++d) {
            const int32_t ti_lo = d - (tj_count - 1) > 0 ? d - (tj_count - 1) : 0;
            const int32_t ti_hi = d < ti_count - 1 ? d : ti_count - 1;
#pragma omp for schedule(dynamic, 1)
            for (int32_t ti = ti_lo; ti <= ti_hi; ++ti) {
                const int32_t tj = d - ti;
                const int32_t r0 = ti * rt;
                const int32_t r1 = min_i32(r0 + rt, m);
                const int32_t c0 = tj * ct;
                const int32_t c1 = min_i32(c0 + ct, n);
                run_tile(
                    a, b, hb + (size_t)ti * (size_t)(n + 1), hb + (size_t)(ti + 1) * (size_t)(n + 1),
                    vb + (size_t)tj * (size_t)(m + 1), vb + (size_t)(tj + 1) * (size_t)(m + 1), r0, r1, c0, c1,
                    buf
                );
            }
            /* Implicit barrier at the end of `omp for` separates hyperplanes. */
        }
        free(buf);
    }

    const int32_t *last_row = hb + (size_t)ti_count * (size_t)(n + 1);
    const int32_t *last_col = vb + (size_t)tj_count * (size_t)(m + 1);
    uint64_t row_chk = 0;
    for (int32_t j = 0; j <= n; ++j) {
        row_chk = (row_chk * 31 + (uint64_t)last_row[j]) & MASK56;
    }
    uint64_t col_chk = 0;
    for (int32_t i = 0; i <= m; ++i) {
        col_chk = (col_chk * 31 + (uint64_t)last_col[i]) & MASK56;
    }
    printf(
        "m=%" PRId32 " n=%" PRId32 " dist=%" PRId32 " row_chk=%014" PRIx64 " col_chk=%014" PRIx64 "\n",
        m, n, last_row[n], row_chk, col_chk
    );
    fprintf(stderr, "threads=%d tile=%d tiles=%dx%d diagonals=%d\n", omp_get_max_threads(), rt, ti_count,
            tj_count, diagonals);

    free(vb);
    free(hb);
    free(b);
    free(a);
    return 0;
}
