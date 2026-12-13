/* Reference GCC -O3 C11 implementation for ml_llama_q4_gemv. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum { D = 128, H = 256, N_HEADS = 4, HEAD_DIM = 32, QK32 = 32, KV_WIN = 32 };
static const double EPS = 1.0e-6;

typedef struct {
    int rows, cols;
    double *scales;
    uint8_t *qs;
} Q4Matrix;

static Q4Matrix mk_q4_matrix(int rows, int cols, uint64_t seed) {
    Q4Matrix m;
    m.rows = rows;
    m.cols = cols;
    int tot_b = rows * (cols / QK32);
    int tot_bytes = rows * (cols / 2);
    m.scales = (double *)malloc((size_t)tot_b * sizeof(double));
    m.qs = (uint8_t *)malloc((size_t)tot_bytes);
    double inv_sq = 1.0 / sqrt((double)cols);
    for (int b = 0; b < tot_b; b++) {
        uint64_t h = ((seed + (uint64_t)b * 2654435761ULL) * 2246822519ULL) & 1023ULL;
        m.scales[b] = (0.02 + (double)h * 0.00004) * inv_sq;
    }
    for (int idx = 0; idx < tot_bytes; idx++) {
        uint8_t h0 = (uint8_t)((seed + (uint64_t)idx * 1103515245ULL + 12345ULL) & 15ULL);
        uint8_t h1 = (uint8_t)((seed + (uint64_t)idx * 1664525ULL + 1013904223ULL) & 15ULL);
        m.qs[idx] = (uint8_t)(h0 | (h1 << 4));
    }
    return m;
}

static int64_t round_half_away(double x) {
    return (x >= 0.0) ? (int64_t)(x + 0.5) : -(int64_t)(-x + 0.5);
}

static void quantize_q8(const double *x, int n, double *scales, int8_t *qs) {
    int nb = n / QK32;
    for (int b = 0; b < nb; b++) {
        int base = b * QK32;
        double amax = 0.0;
        for (int j = 0; j < QK32; j++) {
            double a = fabs(x[base + j]);
            if (a > amax) amax = a;
        }
        double d = amax / 127.0;
        double inv_d = (d > 0.0) ? (1.0 / d) : 0.0;
        scales[b] = d;
        for (int j = 0; j < QK32; j++) {
            int64_t r = round_half_away(x[base + j] * inv_d);
            if (r < -127) r = -127;
            else if (r > 127) r = 127;
            qs[base + j] = (int8_t)r;
        }
    }
}

static void gemv_q4_q8(const Q4Matrix *w, const double *xs, const int8_t *xq, double *out) {
    int nb = w->cols / QK32;
    for (int r = 0; r < w->rows; r++) {
        int s_base = r * nb;
        int q_base = r * (w->cols / 2);
        double sum = 0.0;
        for (int b = 0; b < nb; b++) {
            double dw = w->scales[s_base + b];
            double dx = xs[b];
            const uint8_t *qb = w->qs + q_base + b * 16;
            const int8_t *xb = xq + b * QK32;
            int idot = 0;
            for (int j = 0; j < 16; j++) {
                uint8_t byte = qb[j];
                int lo = (int)(byte & 15u) - 8;
                int hi = (int)((byte >> 4) & 15u) - 8;
                idot += lo * (int)xb[2 * j] + hi * (int)xb[2 * j + 1];
            }
            sum += dw * dx * (double)idot;
        }
        out[r] = sum;
    }
}

static void rms_norm(const double *x, const double *w, int n, double *out) {
    double ss = 0.0;
    for (int i = 0; i < n; i++) ss += x[i] * x[i];
    double inv = 1.0 / sqrt(ss / (double)n + EPS);
    for (int i = 0; i < n; i++) out[i] = x[i] * inv * w[i];
}

static void rope_apply(double *vec, int pos) {
    int half = HEAD_DIM / 2;
    for (int h = 0; h < N_HEADS; h++) {
        int base = h * HEAD_DIM;
        for (int i = 0; i < half; i++) {
            double ang = (double)pos * exp(-9.210340371976184 * (double)(2 * i) / (double)HEAD_DIM);
            double s = sin(ang), c = cos(ang);
            int i0 = base + 2 * i, i1 = i0 + 1;
            double x0 = vec[i0], x1 = vec[i1];
            vec[i0] = x0 * c - x1 * s;
            vec[i1] = x0 * s + x1 * c;
        }
    }
}

static void attn_step(const double *q, const double *kv_k, const double *kv_v, int win_len, double *out) {
    double scale = 1.0 / sqrt((double)HEAD_DIM);
    double sc[KV_WIN], ex[KV_WIN];
    for (int h = 0; h < N_HEADS; h++) {
        int ho = h * HEAD_DIM;
        double mx = -1.0e30;
        for (int t = 0; t < win_len; t++) {
            int ko = t * D + ho;
            double dot = 0.0;
            for (int d = 0; d < HEAD_DIM; d++) dot += q[ho + d] * kv_k[ko + d];
            dot *= scale;
            sc[t] = dot;
            if (dot > mx) mx = dot;
        }
        double esum = 0.0;
        for (int t = 0; t < win_len; t++) {
            ex[t] = exp(sc[t] - mx);
            esum += ex[t];
        }
        double inv_es = 1.0 / esum;
        for (int d = 0; d < HEAD_DIM; d++) {
            double s = 0.0;
            for (int t = 0; t < win_len; t++) s += (ex[t] * inv_es) * kv_v[t * D + ho + d];
            out[ho + d] = s;
        }
    }
}

int main(int argc, char **argv) {
    int n_steps = (argc > 1 && atoi(argv[1]) > 0) ? atoi(argv[1]) : 20;
    Q4Matrix wq = mk_q4_matrix(D, D, 101);
    Q4Matrix wk = mk_q4_matrix(D, D, 202);
    Q4Matrix wv = mk_q4_matrix(D, D, 303);
    Q4Matrix wo = mk_q4_matrix(D, D, 404);
    Q4Matrix wgate = mk_q4_matrix(H, D, 505);
    Q4Matrix wup = mk_q4_matrix(H, D, 606);
    Q4Matrix wdown = mk_q4_matrix(D, H, 707);

    double rms_w1[D], rms_w2[D], x[D], xn[D], q[D], k[D], v[D], aout[D], ao[D], x1[D];
    double gt[H], up[H], act[H], mo[D];
    double x_sc[H / QK32];
    int8_t x_q[H];
    double kv_k[KV_WIN * D] = {0}, kv_v[KV_WIN * D] = {0};

    for (int i = 0; i < D; i++) {
        rms_w1[i] = 0.9 + 0.002 * (double)(i % 32);
        rms_w2[i] = 1.05 - 0.002 * (double)(i % 32);
        x[i] = (double)((i * 17 + 5) % 29 - 14) * 0.05;
    }

    for (int pos = 0; pos < n_steps; pos++) {
        rms_norm(x, rms_w1, D, xn);
        quantize_q8(xn, D, x_sc, x_q);
        gemv_q4_q8(&wq, x_sc, x_q, q);
        gemv_q4_q8(&wk, x_sc, x_q, k);
        gemv_q4_q8(&wv, x_sc, x_q, v);
        rope_apply(q, pos);
        rope_apply(k, pos);
        int slot = pos % KV_WIN;
        for (int i = 0; i < D; i++) {
            kv_k[slot * D + i] = k[i];
            kv_v[slot * D + i] = v[i];
        }
        int win_len = (pos + 1 < KV_WIN) ? (pos + 1) : KV_WIN;
        attn_step(q, kv_k, kv_v, win_len, aout);
        quantize_q8(aout, D, x_sc, x_q);
        gemv_q4_q8(&wo, x_sc, x_q, ao);
        for (int i = 0; i < D; i++) x1[i] = x[i] + ao[i];
        rms_norm(x1, rms_w2, D, xn);
        quantize_q8(xn, D, x_sc, x_q);
        gemv_q4_q8(&wgate, x_sc, x_q, gt);
        gemv_q4_q8(&wup, x_sc, x_q, up);
        for (int i = 0; i < H; i++) act[i] = (gt[i] / (1.0 + exp(-gt[i]))) * up[i];
        quantize_q8(act, H, x_sc, x_q);
        gemv_q4_q8(&wdown, x_sc, x_q, mo);
        for (int i = 0; i < D; i++) x[i] = x1[i] + mo[i];
    }

    double l2 = 0.0, sm = 0.0;
    uint64_t chk = 1469598103934665603ULL;
    for (int i = 0; i < D; i++) {
        l2 += x[i] * x[i];
        sm += x[i];
        int64_t qv = round_half_away(x[i] * 1000000.0);
        chk = (chk ^ ((uint64_t)qv & 2147483647ULL)) * 1099511628211ULL;
    }
    printf("steps=%d dim=128 hidden=256 l2=%.6f sum=%.6f chk=%016llx\n",
           n_steps, sqrt(l2), sm, (unsigned long long)chk);

    free(wq.scales); free(wq.qs); free(wk.scales); free(wk.qs);
    free(wv.scales); free(wv.qs); free(wo.scales); free(wo.qs);
    free(wgate.scales); free(wgate.qs); free(wup.scales); free(wup.qs);
    free(wdown.scales); free(wdown.qs);
    return 0;
}
