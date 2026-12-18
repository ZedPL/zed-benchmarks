/* Idiomatic C11 -O3 -march=native baseline for benchmarks/ml_pushdown_shootout. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FNV_OFFSET 1469598103934665603ULL
#define FNV_PRIME  1099511628211ULL
#define HASH_MASK  72057594037927935ULL
#define FMT_SCALE  1000000LL
#define FMT_SCALE_F 1000000.0

#define QK_K       256
#define SUB_BLOCKS 8
#define SUB_W      32
#define SB_BYTES   128

#define MLP_D      32
#define LN_EPS     1.0e-5

#define GD_STEPS   8
#define GD_LR      0.04
#define ODE_DT     0.005
#define OMEGA2     4.0
#define GAMMA      0.15
#define BETA       0.5

static inline int64_t round_i(double x) {
    return (x >= 0.0) ? (int64_t)(x + 0.5) : (int64_t)(x - 0.5);
}

static inline int64_t quant_f6(double x) {
    return round_i(x * FMT_SCALE_F);
}

static inline uint64_t mix_hash(uint64_t h, int64_t v) {
    uint64_t uv = (uint64_t)v & HASH_MASK;
    return ((h ^ uv) * FNV_PRIME) & HASH_MASK;
}

static void fmt_f6(char *buf, size_t n, double x) {
    int neg = x < 0.0;
    int64_t q = round_i((neg ? -x : x) * FMT_SCALE_F);
    int64_t ip = q / FMT_SCALE;
    int64_t fp = q % FMT_SCALE;
    snprintf(buf, n, "%s%lld.%06lld", (neg && q > 0) ? "-" : "", (long long)ip, (long long)fp);
}

static inline double q4k_row_dot(double dr, double dmr, const uint8_t *sc_r, const uint8_t *mn_r,
                                 const uint8_t *q_r, const double *x, const double *x_sums) {
    double y = 0.0;
    for (int sb = 0; sb < SUB_BLOCKS; sb++) {
        const uint8_t *qb = q_r + sb * 16;
        const double *xb = x + sb * SUB_W;
        double dot = 0.0;
        for (int j = 0; j < 16; j++) {
            uint8_t byte = qb[j];
            dot += (double)(byte & 15) * xb[2 * j] + (double)(byte >> 4) * xb[2 * j + 1];
        }
        y += dr * (double)sc_r[sb] * dot - dmr * (double)mn_r[sb] * x_sums[sb];
    }
    return y;
}

static void run_w1_q4k_gemv(int n_rows) {
    double *d = (double *)malloc((size_t)n_rows * sizeof(double));
    double *dmin = (double *)malloc((size_t)n_rows * sizeof(double));
    uint8_t *sc = (uint8_t *)malloc((size_t)n_rows * SUB_BLOCKS);
    uint8_t *mn = (uint8_t *)malloc((size_t)n_rows * SUB_BLOCKS);
    uint8_t *qs = (uint8_t *)malloc((size_t)n_rows * SB_BYTES);
    if (!d || !dmin || !sc || !mn || !qs) {
        fprintf(stderr, "oom\n");
        exit(1);
    }
    for (int r = 0; r < n_rows; r++) {
        uint64_t h1 = ((uint64_t)r * 2654435761ULL + 101ULL) & 255ULL;
        uint64_t h2 = ((uint64_t)r * 2246822519ULL + 202ULL) & 255ULL;
        d[r] = 0.002 + (double)h1 * 0.000015;
        dmin[r] = 0.001 + (double)h2 * 0.00001;
    }
    for (int i = 0; i < n_rows * SUB_BLOCKS; i++) {
        sc[i] = (uint8_t)(1 + ((i * 37 + 11) & 62));
        mn[i] = (uint8_t)((i * 53 + 7) & 63);
    }
    for (int i = 0; i < n_rows * SB_BYTES; i++) {
        uint64_t lo = ((uint64_t)i * 1103515245ULL + 12345ULL) & 15ULL;
        uint64_t hi = ((uint64_t)i * 1664525ULL + 1013904223ULL) & 15ULL;
        qs[i] = (uint8_t)(lo | (hi << 4));
    }
    double x[QK_K], x_sums[SUB_BLOCKS];
    for (int i = 0; i < QK_K; i++) {
        x[i] = (double)(((i * 19 + 7) % 31) - 15) * 0.04;
    }
    for (int sb = 0; sb < SUB_BLOCKS; sb++) {
        double s = 0.0;
        for (int k = 0; k < SUB_W; k++) s += x[sb * SUB_W + k];
        x_sums[sb] = s;
    }
    double m = -1.0e30, l = 0.0, v_acc = 0.0;
    uint64_t chk = FNV_OFFSET;
    for (int r = 0; r < n_rows; r++) {
        double y = q4k_row_dot(d[r], dmin[r], sc + r * SUB_BLOCKS, mn + r * SUB_BLOCKS,
                               qs + r * SB_BYTES, x, x_sums);
        double val = (double)(((r * 13 + 5) % 29) - 14) * 0.1;
        chk = mix_hash(chk, quant_f6(y));
        if (y > m) {
            double sc_e = (r == 0) ? 0.0 : exp(m - y);
            l = l * sc_e + 1.0;
            v_acc = v_acc * sc_e + val;
            m = y;
        } else {
            double wt = exp(y - m);
            l += wt;
            v_acc += wt * val;
        }
    }
    char bm[32], bo[32];
    fmt_f6(bm, sizeof(bm), m);
    fmt_f6(bo, sizeof(bo), v_acc / l);
    printf("w1_q4k_gemv n=%d max=%s out=%s chk=%014llx\n", n_rows, bm, bo, (unsigned long long)chk);
    free(d);
    free(dmin);
    free(sc);
    free(mn);
    free(qs);
}

static inline double gelu_bias_fwd(double z, double b) {
    double u = z + b;
    return 0.5 * u * (1.0 + u / sqrt(1.0 + u * u));
}

static inline double gelu_bias_grad(double z, double b, double dy) {
    double u = z + b;
    double inv = 1.0 / sqrt(1.0 + u * u);
    double du = 0.5 * (1.0 + u * inv + u * inv * inv * inv);
    return dy * du;
}

static void run_w2_fused_mlp_vjp(int n_tokens) {
    double w[MLP_D * MLP_D];
    double bias[MLP_D], gamma[MLP_D], beta[MLP_D];
    double db[MLP_D], dw_diag[MLP_D];

    for (int idx = 0; idx < MLP_D * MLP_D; idx++) {
        w[idx] = (double)(((idx * 23 + 7) % 31) - 15) * 0.015;
    }
    for (int i = 0; i < MLP_D; i++) {
        bias[i] = (double)(((i * 17 + 5) % 23) - 11) * 0.02;
        gamma[i] = 1.0 + (double)(((i * 17 + 11) % 23) - 11) * 0.01;
        beta[i] = (double)(((i * 17 + 17) % 23) - 11) * 0.01;
        db[i] = 0.0;
        dw_diag[i] = 0.0;
    }

    double loss = 0.0;
    const double inv_d = 1.0 / (double)MLP_D;

    for (int t = 0; t < n_tokens; t++) {
        double z[MLP_D], h[MLP_D], dy_g[MLP_D], xh[MLP_D];
        double s1 = 0.0, s2 = 0.0;
        for (int j = 0; j < MLP_D; j++) {
            const double *wr = w + j * MLP_D;
            double acc = 0.0;
            for (int i = 0; i < MLP_D; i++) {
                double xi = (double)(((t * 13 + i * 7 + 3) % 29) - 14) * 0.05;
                acc += xi * wr[i];
            }
            double hj = gelu_bias_fwd(acc, bias[j]);
            z[j] = acc;
            h[j] = hj;
            s1 += hj;
            s2 += hj * hj;
        }
        double mean = s1 * inv_d;
        double var = s2 * inv_d - mean * mean;
        double inv_std = 1.0 / sqrt((var > 0.0 ? var : 0.0) + LN_EPS);

        double s_dy = 0.0, s_dy_xh = 0.0;
        for (int j = 0; j < MLP_D; j++) {
            double xhj = (h[j] - mean) * inv_std;
            double yj = gamma[j] * xhj + beta[j];
            double tgt = (double)(((t + j * 5) % 19) - 9) * 0.05;
            double diff = yj - tgt;
            double dg = diff * gamma[j];
            dy_g[j] = dg;
            xh[j] = xhj;
            s_dy += dg;
            s_dy_xh += dg * xhj;
            loss += 0.5 * diff * diff;
        }
        for (int j = 0; j < MLP_D; j++) {
            double dhj = inv_std * (dy_g[j] - s_dy * inv_d - xh[j] * s_dy_xh * inv_d);
            double dzj = gelu_bias_grad(z[j], bias[j], dhj);
            double xj = (double)(((t * 13 + j * 7 + 3) % 29) - 14) * 0.05;
            db[j] += dzj;
            dw_diag[j] += dzj * xj;
        }
    }

    double gsum = 0.0;
    uint64_t chk = FNV_OFFSET;
    for (int j = 0; j < MLP_D; j++) {
        double v = db[j] + dw_diag[j];
        gsum += v;
        chk = mix_hash(chk, quant_f6(v));
    }

    char bl[32], bg[32];
    fmt_f6(bl, sizeof(bl), loss / (double)n_tokens);
    fmt_f6(bg, sizeof(bg), gsum / (double)n_tokens);
    printf("w2_fused_mlp_vjp n=%d loss=%s gsum=%s chk=%014llx\n",
           n_tokens, bl, bg, (unsigned long long)chk);
}

static inline double anharmonic_2d(double x, double y, double p) {
    return 0.5 * (x * x + y * y) + 0.1 * (x * x * x * x + y * y * y * y)
           + p * x * y - 0.25 * x + 0.15 * y;
}

static inline double duffing_acc(double x, double v) {
    return -OMEGA2 * x - GAMMA * v - BETA * x * x * x;
}

static void run_w3_vmap_grad_scan(int n) {
    double tot = 0.0;
    uint64_t chk = FNV_OFFSET;
    for (int i = 0; i < n; i++) {
        double x = (double)(((i * 17 + 3) % 37) - 18) * 0.06;
        double y = (double)(((i * 29 + 11) % 41) - 20) * 0.05;
        double p = (double)(((i * 13 + 5) % 19) - 9) * 0.02;
        for (int s = 0; s < GD_STEPS; s++) {
            double gx = x + 0.4 * x * x * x + p * y - 0.25;
            double gy = y + 0.4 * y * y * y + p * x + 0.15;
            x -= GD_LR * gx;
            y -= GD_LR * gy;
        }
        double e = anharmonic_2d(x, y, p);
        tot += e;
        chk = mix_hash(chk, quant_f6(e));
    }

    double x = 1.25, v = 0.0, energy_sum = 0.0;
    double hdt = 0.5 * ODE_DT;
    for (int i = 0; i < n; i++) {
        double a0 = duffing_acc(x, v);
        double vm = v + a0 * hdt;
        double xm = x + v * hdt + 0.5 * a0 * hdt * hdt;
        double am = duffing_acc(xm, vm);
        x += vm * ODE_DT;
        v += am * ODE_DT;
        double en = 0.5 * v * v + 0.5 * OMEGA2 * x * x + 0.25 * BETA * x * x * x * x;
        energy_sum += en;
        if ((i & 63) == 0) {
            chk = mix_hash(chk, quant_f6(en));
        }
    }

    char bv[32], bo[32];
    fmt_f6(bv, sizeof(bv), tot / (double)n);
    fmt_f6(bo, sizeof(bo), energy_sum / (double)n);
    printf("w3_vmap_grad_scan n=%d vg=%s ode=%s chk=%014llx\n",
           n, bv, bo, (unsigned long long)chk);
}

static int parse_pos_int(const char *s, int fallback) {
    if (!s || !s[0]) return fallback;
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (!end || *end != '\0' || v <= 0) return fallback;
    return (int)v;
}

int main(int argc, char **argv) {
    const char *mode = (argc > 1) ? argv[1] : "all";
    const char *arg2 = (argc > 2) ? argv[2] : "";
    if (strcmp(mode, "--test") == 0) {
        run_w1_q4k_gemv(128);
        run_w2_fused_mlp_vjp(64);
        run_w3_vmap_grad_scan(256);
    } else if (strcmp(mode, "w1") == 0) {
        run_w1_q4k_gemv(parse_pos_int(arg2, 8192));
    } else if (strcmp(mode, "w2") == 0) {
        run_w2_fused_mlp_vjp(parse_pos_int(arg2, 4096));
    } else if (strcmp(mode, "w3") == 0) {
        run_w3_vmap_grad_scan(parse_pos_int(arg2, 32768));
    } else {
        run_w1_q4k_gemv(8192);
        run_w2_fused_mlp_vjp(4096);
        run_w3_vmap_grad_scan(32768);
    }
    return 0;
}
