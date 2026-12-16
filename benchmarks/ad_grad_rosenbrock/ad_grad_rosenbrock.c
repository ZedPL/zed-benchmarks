#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 4096,
    MIN_N = 2,
    MAX_N = 1000000,
    STEPS = 100,
    INIT_MASK = 15,
};

static const double INIT_BASE = -1.25;
static const double INIT_STEP = 0.125;
static const double ROSEN_SCALE = 100.0;
static const double STEP_SIZE = 0.0005;
static const double QUANT_SCALE = 1000000.0;
static const uint64_t MASK56 = 0x00FFFFFFFFFFFFFFULL;
static const uint64_t CHK_MUL = 31ULL;

typedef struct {
    double val;
    double da;
    double db;
} TermVjp;

static TermVjp rosen_term_vjp(double a, double b) {
    double diff_sq = b - a * a;
    double one_minus_a = 1.0 - a;
    double val = ROSEN_SCALE * diff_sq * diff_sq + one_minus_a * one_minus_a;
    double d_diff_sq = 2.0 * ROSEN_SCALE * diff_sq;
    double da = -2.0 * a * d_diff_sq - 2.0 * one_minus_a;
    double db = d_diff_sq;
    TermVjp out = {val, da, db};
    return out;
}

static double rosen_eval_and_grad(const double *x, double *g, int n) {
    for (int i = 0; i < n; i++) {
        g[i] = 0.0;
    }
    double loss = 0.0;
    for (int i = 0; i + 1 < n; i++) {
        TermVjp t = rosen_term_vjp(x[i], x[i + 1]);
        loss += t.val;
        g[i] += t.da;
        g[i + 1] += t.db;
    }
    return loss;
}

static int64_t quantize_f64(double v) {
    double scaled = v * QUANT_SCALE;
    return (scaled >= 0.0) ? (int64_t)(scaled + 0.5) : (int64_t)(scaled - 0.5);
}

static int parse_n(int argc, char **argv) {
    if (argc < 2) {
        return DEFAULT_N;
    }
    long raw = strtol(argv[1], NULL, 10);
    if (raw < MIN_N) {
        return MIN_N;
    }
    if (raw > MAX_N) {
        return MAX_N;
    }
    return (int)raw;
}

int main(int argc, char **argv) {
    int n = parse_n(argc, argv);
    double *x = (double *)malloc((size_t)n * sizeof(double));
    double *g = (double *)malloc((size_t)n * sizeof(double));
    if (!x || !g) {
        free(x);
        free(g);
        return 1;
    }

    for (int i = 0; i < n; i++) {
        x[i] = INIT_BASE + INIT_STEP * (double)(i & INIT_MASK);
    }

    double loss = 0.0;
    for (int step = 0; step < STEPS; step++) {
        loss = rosen_eval_and_grad(x, g, n);
        for (int i = 0; i < n; i++) {
            x[i] -= STEP_SIZE * g[i];
        }
    }
    loss = rosen_eval_and_grad(x, g, n);

    double grad_sq = 0.0;
    uint64_t chk = 0;
    for (int i = 0; i < n; i++) {
        grad_sq += g[i] * g[i];
        int64_t qx = quantize_f64(x[i]);
        chk = (chk * CHK_MUL + (uint64_t)(qx + 1000000000LL)) & MASK56;
    }
    int64_t q_loss = quantize_f64(loss);
    int64_t q_gnorm = quantize_f64(sqrt(grad_sq));
    chk = (chk * CHK_MUL + (uint64_t)(q_loss & (int64_t)MASK56)) & MASK56;
    chk = (chk * CHK_MUL + (uint64_t)(q_gnorm & (int64_t)MASK56)) & MASK56;

    printf("n=%d steps=%d loss_u6=%lld gnorm_u6=%lld chk=%014llx\n",
           n,
           STEPS,
           (long long)q_loss,
           (long long)q_gnorm,
           (unsigned long long)chk);

    free(x);
    free(g);
    return 0;
}
