/*
 * sparse_cg_solver — 2D 5-point Poisson Laplacian CSR SpMV + Conjugate Gradient
 * linear solver over split double arrays with zero per-iteration allocations (C11).
 *
 * Solves A * x = b for M x M interior grid (N = M * M unknowns, up to M = 128,
 * N = 16384) to relative residual <= 1e-12 and verifies true ||b - A*x||_2 / ||b||_2.
 *
 * Usage: sparse_cg_solver [M] (grid side in 4..=128, default M = 128 -> N = 16384)
 */
#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_M = 128,
    MIN_M = 4,
    MAX_M = 128,
    MAX_ITERS = 2000,
    LCG_SEED = 20261218,
    LCG_MUL = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 0x7FFFFFFF,
    RHS_SPAN = 2001,
    RHS_BIAS = 1000
};

static const double RHS_SCALE = 0.001;
static const double REL_TOL = 1.0e-12;
static const uint32_t FNV1A_OFFSET_32 = UINT32_C(0x811C9DC5);
static const uint32_t FNV1A_PRIME_32 = UINT32_C(0x01000193);

static int64_t next_rng(int64_t *state) {
    *state = (*state * (int64_t)LCG_MUL + (int64_t)LCG_INC) & (int64_t)LCG_MASK;
    return *state;
}

static uint32_t fnv1a_step(uint32_t h, int64_t v) {
    return (h ^ (uint32_t)(v & 0xFF)) * FNV1A_PRIME_32;
}

static int64_t round_half_away(double x) {
    return (x >= 0.0) ? (int64_t)(x + 0.5) : -(int64_t)(-x + 0.5);
}

static int build_poisson_csr(int m, int *row_ptr, int *col_idx, double *values) {
    int pos = 0;
    row_ptr[0] = 0;
    for (int r = 0; r < m; ++r) {
        for (int c = 0; c < m; ++c) {
            int idx = r * m + c;
            if (r > 0) {
                col_idx[pos] = idx - m;
                values[pos++] = -1.0;
            }
            if (c > 0) {
                col_idx[pos] = idx - 1;
                values[pos++] = -1.0;
            }
            col_idx[pos] = idx;
            values[pos++] = 4.0;
            if (c + 1 < m) {
                col_idx[pos] = idx + 1;
                values[pos++] = -1.0;
            }
            if (r + 1 < m) {
                col_idx[pos] = idx + m;
                values[pos++] = -1.0;
            }
            row_ptr[idx + 1] = pos;
        }
    }
    return pos;
}

static void csr_spmv(
    int n,
    const int *row_ptr,
    const int *col_idx,
    const double *values,
    const double *x,
    double *y
) {
    for (int i = 0; i < n; ++i) {
        int start = row_ptr[i];
        int end = row_ptr[i + 1];
        double acc = 0.0;
        for (int k = start; k < end; ++k) {
            acc += values[k] * x[col_idx[k]];
        }
        y[i] = acc;
    }
}

static double dot_f64(int n, const double *a, const double *b) {
    double s = 0.0;
    for (int i = 0; i < n; ++i) {
        s += a[i] * b[i];
    }
    return s;
}

int main(int argc, char **argv) {
    int m = DEFAULT_M;
    if (argc > 1) {
        int parsed = (int)strtol(argv[1], NULL, 10);
        if (parsed < MIN_M) {
            parsed = MIN_M;
        }
        if (parsed > MAX_M) {
            parsed = MAX_M;
        }
        m = parsed;
    }
    int n = m * m;
    int max_nnz = 5 * n - 4 * m;

    int *row_ptr = (int *)malloc((size_t)(n + 1) * sizeof(int));
    int *col_idx = (int *)malloc((size_t)max_nnz * sizeof(int));
    double *values = (double *)malloc((size_t)max_nnz * sizeof(double));
    double *b = (double *)malloc((size_t)n * sizeof(double));
    double *x = (double *)malloc((size_t)n * sizeof(double));
    double *r = (double *)malloc((size_t)n * sizeof(double));
    double *p = (double *)malloc((size_t)n * sizeof(double));
    double *ap = (double *)malloc((size_t)n * sizeof(double));
    if (!row_ptr || !col_idx || !values || !b || !x || !r || !p || !ap) {
        free(row_ptr);
        free(col_idx);
        free(values);
        free(b);
        free(x);
        free(r);
        free(p);
        free(ap);
        return 1;
    }

    int nnz = build_poisson_csr(m, row_ptr, col_idx, values);

    int64_t rng = LCG_SEED;
    double b_norm_sq = 0.0;
    for (int i = 0; i < n; ++i) {
        int64_t s1 = next_rng(&rng);
        double bi = (double)((s1 % RHS_SPAN) - RHS_BIAS) * RHS_SCALE;
        b[i] = bi;
        x[i] = 0.0;
        r[i] = bi;
        p[i] = bi;
        ap[i] = 0.0;
        b_norm_sq += bi * bi;
    }

    double tol_sq = REL_TOL * REL_TOL * b_norm_sq;
    double rs_old = b_norm_sq;
    int iters = 0;

    while (iters < MAX_ITERS && rs_old > tol_sq) {
        csr_spmv(n, row_ptr, col_idx, values, p, ap);
        double p_ap = dot_f64(n, p, ap);
        double alpha = rs_old / p_ap;
        double rs_new = 0.0;
        for (int i = 0; i < n; ++i) {
            x[i] += alpha * p[i];
            double ri = r[i] - alpha * ap[i];
            r[i] = ri;
            rs_new += ri * ri;
        }
        iters++;
        if (rs_new <= tol_sq) {
            rs_old = rs_new;
            break;
        }
        double beta = rs_new / rs_old;
        for (int i = 0; i < n; ++i) {
            p[i] = r[i] + beta * p[i];
        }
        rs_old = rs_new;
    }

    /* Verify true residual ||b - A*x||_2 / ||b||_2 */
    csr_spmv(n, row_ptr, col_idx, values, x, ap);
    double true_res_sq = 0.0;
    double x_norm_sq = 0.0;
    for (int i = 0; i < n; ++i) {
        double d = b[i] - ap[i];
        true_res_sq += d * d;
        x_norm_sq += x[i] * x[i];
    }
    double true_rel_res = sqrt(true_res_sq / b_norm_sq);
    double x_norm = sqrt(x_norm_sq);

    uint32_t chk = FNV1A_OFFSET_32;
    int step = n / 16;
    for (int s = 0; s < 16; ++s) {
        int idx = s * step;
        chk = fnv1a_step(chk, round_half_away(x[idx] * 1000.0));
    }

    int res_ok = (true_rel_res <= REL_TOL * 10.0) ? 1 : 0;
    int64_t res_e12 = (int64_t)(true_rel_res * 1.0e12);

    printf(
        "m=%d n=%d nnz=%d iters=%d res_ok=%d res_e12=%" PRId64 " x_norm=%.6f chk=%08" PRIx32 "\n",
        m, n, nnz, iters, res_ok, res_e12, x_norm, chk
    );

    free(row_ptr);
    free(col_idx);
    free(values);
    free(b);
    free(x);
    free(r);
    free(p);
    free(ap);
    return 0;
}
