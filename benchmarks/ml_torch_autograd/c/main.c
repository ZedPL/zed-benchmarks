/* Reference GCC -O3 C11 implementation for ml_torch_autograd. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum { BATCH = 16, D_IN = 32, D_H = 64, D_OUT = 8 };
static const double LR = 0.01, BETA1 = 0.9, BETA2 = 0.999, EPS = 1.0e-8, WD = 0.01;

static int64_t round_half_away(double x) {
    return (x >= 0.0) ? (int64_t)(x + 0.5) : -(int64_t)(-x + 0.5);
}

static double pow_i(double base, int exp) {
    double acc = 1.0, b = base;
    for (int e = exp; e > 0; e >>= 1) {
        if (e & 1) acc *= b;
        b *= b;
    }
    return acc;
}

static void mk_param(double *w, double *m, double *v, int n, uint64_t seed, double scale) {
    for (int i = 0; i < n; i++) {
        int h = (int)((seed + (uint64_t)i * 1103515245ULL + 12345ULL) & 1023ULL) - 512;
        w[i] = (double)h * scale / 512.0;
        m[i] = 0.0;
        v[i] = 0.0;
    }
}

static void linear_fwd(const double *x, const double *w, const double *bias,
                       int rows, int in_d, int out_d, double *out) {
    for (int b = 0; b < rows; b++) {
        for (int o = 0; o < out_d; o++) {
            double s = bias[o];
            const double *xb = x + b * in_d;
            const double *wo = w + o * in_d;
            for (int k = 0; k < in_d; k++) s += xb[k] * wo[k];
            out[b * out_d + o] = s;
        }
    }
}

static void linear_dw(const double *x, const double *dy, int rows, int in_d, int out_d, double *dw) {
    for (int o = 0; o < out_d; o++) {
        for (int k = 0; k < in_d; k++) {
            double s = 0.0;
            for (int b = 0; b < rows; b++) s += dy[b * out_d + o] * x[b * in_d + k];
            dw[o * in_d + k] = s;
        }
    }
}

static void linear_db(const double *dy, int rows, int out_d, double *db) {
    for (int o = 0; o < out_d; o++) {
        double s = 0.0;
        for (int b = 0; b < rows; b++) s += dy[b * out_d + o];
        db[o] = s;
    }
}

static void linear_dx(const double *dy, const double *w, int rows, int in_d, int out_d, double *dx) {
    for (int b = 0; b < rows; b++) {
        for (int k = 0; k < in_d; k++) {
            double s = 0.0;
            for (int o = 0; o < out_d; o++) s += dy[b * out_d + o] * w[o * in_d + k];
            dx[b * in_d + k] = s;
        }
    }
}

static void adamw_update(double *w, double *m, double *v, const double *g, int n, int step) {
    double bc1 = 1.0 - pow_i(BETA1, step);
    double bc2 = 1.0 - pow_i(BETA2, step);
    double decay = 1.0 - LR * WD;
    for (int i = 0; i < n; i++) {
        double gi = g[i];
        double m1 = BETA1 * m[i] + (1.0 - BETA1) * gi;
        double v1 = BETA2 * v[i] + (1.0 - BETA2) * gi * gi;
        m[i] = m1;
        v[i] = v1;
        w[i] = w[i] * decay - LR * (m1 / bc1) / (sqrt(v1 / bc2) + EPS);
    }
}

int main(int argc, char **argv) {
    int n_steps = (argc > 1 && atoi(argv[1]) > 0) ? atoi(argv[1]) : 20;
    double x_in[BATCH * D_IN], target[BATCH * D_OUT];
    for (int i = 0; i < BATCH * D_IN; i++) x_in[i] = (double)(((i * 31 + 7) % 41) - 20) * 0.05;
    for (int i = 0; i < BATCH * D_OUT; i++) target[i] = (double)(((i * 19 + 3) % 23) - 11) * 0.08;

    double w1[D_H * D_IN], m1[D_H * D_IN], v1[D_H * D_IN], dw1[D_H * D_IN];
    double b1[D_H], mb1[D_H], vb1[D_H], db1[D_H];
    double w2[D_OUT * D_H], m2[D_OUT * D_H], v2[D_OUT * D_H], dw2[D_OUT * D_H];
    double b2[D_OUT], mb2[D_OUT], vb2[D_OUT], db2[D_OUT];
    mk_param(w1, m1, v1, D_H * D_IN, 17, 0.25);
    mk_param(b1, mb1, vb1, D_H, 29, 0.05);
    mk_param(w2, m2, v2, D_OUT * D_H, 43, 0.20);
    mk_param(b2, mb2, vb2, D_OUT, 61, 0.05);

    double h1[BATCH * D_H], a1[BATCH * D_H], logits[BATCH * D_OUT], dl[BATCH * D_OUT];
    double da1[BATCH * D_H], dh1[BATCH * D_H];
    double inv_n = 1.0 / (double)(BATCH * D_OUT);
    double loss0 = 0.0, loss_n = 0.0;

    for (int step = 0; step < n_steps; step++) {
        linear_fwd(x_in, w1, b1, BATCH, D_IN, D_H, h1);
        for (int i = 0; i < BATCH * D_H; i++) a1[i] = h1[i] / (1.0 + exp(-h1[i]));
        linear_fwd(a1, w2, b2, BATCH, D_H, D_OUT, logits);
        double l = 0.0;
        for (int i = 0; i < BATCH * D_OUT; i++) {
            double diff = logits[i] - target[i];
            l += diff * diff;
            dl[i] = 2.0 * diff * inv_n;
        }
        double cur_loss = l * inv_n;
        linear_dw(a1, dl, BATCH, D_H, D_OUT, dw2);
        linear_db(dl, BATCH, D_OUT, db2);
        linear_dx(dl, w2, BATCH, D_H, D_OUT, da1);
        for (int i = 0; i < BATCH * D_H; i++) {
            double sg = 1.0 / (1.0 + exp(-h1[i]));
            dh1[i] = da1[i] * (sg * (1.0 + h1[i] * (1.0 - sg)));
        }
        linear_dw(x_in, dh1, BATCH, D_IN, D_H, dw1);
        linear_db(dh1, BATCH, D_H, db1);
        int t = step + 1;
        adamw_update(w1, m1, v1, dw1, D_H * D_IN, t);
        adamw_update(b1, mb1, vb1, db1, D_H, t);
        adamw_update(w2, m2, v2, dw2, D_OUT * D_H, t);
        adamw_update(b2, mb2, vb2, db2, D_OUT, t);
        if (step == 0) loss0 = cur_loss;
        loss_n = cur_loss;
    }

    uint64_t chk = 1469598103934665603ULL;
    for (int i = 0; i < D_OUT * D_H; i++) {
        int64_t qv = round_half_away(w2[i] * 1000000.0);
        chk = (chk ^ ((uint64_t)qv & 2147483647ULL)) * 1099511628211ULL;
    }
    printf("steps=%d batch=16 loss0=%.6f lossN=%.6f chk=%016llx\n",
           n_steps, loss0, loss_n, (unsigned long long)chk);
    return 0;
}
