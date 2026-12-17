#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static const int64_t DEFAULT_N = 8192;
static const double LR = 0.01;
static const double QUANT_SCALE = 1000000.0;
static const int64_t DIGEST_MOD = 1000000007LL;

struct Quat {
    double w, x, y, z;
};

static struct Quat quat_mul(struct Quat a, struct Quat b) {
    struct Quat r;
    r.w = a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z;
    r.x = a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y;
    r.y = a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x;
    r.z = a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w;
    return r;
}

static struct Quat quat_conj(struct Quat a) {
    struct Quat r = { a.w, -a.x, -a.y, -a.z };
    return r;
}

static double quat_norm_sq(struct Quat a) {
    return a.w * a.w + a.x * a.x + a.y * a.y + a.z * a.z;
}

static void energy_grad(double x, double y, double *gx, double *gy) {
    double dx = x * x - 1.0;
    double dy = y - 0.5 * x * x;
    *gx = x * dx - x * dy + 0.1 * y;
    *gy = dy + 0.1 * x;
}

static int64_t quantize(double v) {
    double scaled = v * QUANT_SCALE;
    int64_t q = (scaled >= 0.0) ? (int64_t)(scaled + 0.5) : (int64_t)(scaled - 0.5);
    int64_t r = q % DIGEST_MOD;
    return r < 0 ? r + DIGEST_MOD : r;
}

static int64_t bench_hurwitz_ad_grad(int64_t n) {
    struct Quat dq = { 0.9998, 0.011, -0.013, 0.010 };
    struct Quat q = { 1.0, 0.0, 0.0, 0.0 };
    double px = 0.8;
    double py = -0.4;
    double sx = 0.0;
    double sy = 0.0;

    for (int64_t i = 0; i < n; i++) {
        double gx = 0.0;
        double gy = 0.0;
        energy_grad(px, py, &gx, &gy);
        double npx = px - LR * gx;
        double npy = py - LR * gy;
        struct Quat q_next = quat_mul(q, dq);
        double inv_n = 1.0 / sqrt(quat_norm_sq(q_next));
        struct Quat q_unit = {
            q_next.w * inv_n,
            q_next.x * inv_n,
            q_next.y * inv_n,
            q_next.z * inv_n,
        };
        struct Quat pv = { 0.0, npx, npy, 0.25 };
        struct Quat rot = quat_mul(quat_mul(q_unit, pv), quat_conj(q_unit));
        px = npx;
        py = npy;
        q = q_unit;
        sx += rot.x;
        sy += rot.y;
    }
    return quantize(sx + sy + px + py);
}

int main(int argc, char **argv) {
    int64_t n = (argc > 1) ? strtoll(argv[1], NULL, 10) : DEFAULT_N;
    if (n < 1) {
        n = 1;
    }
    printf("%lld\n", (long long)bench_hurwitz_ad_grad(n));
    return 0;
}
