/*
 * hurwitz_quat_rotate - Batch 3D vector rotation via unit-quaternion Hamilton
 * products (`q * v * conj(q)`) and NLERP/normalization pose stepping.
 *
 * Idiomatic modular C baseline (`gcc -O3 -march=native -flto -ffp-contract=off -std=c11 -lm`):
 * clean `struct Quat` / `struct Vec3` functions without hand-written SIMD intrinsics.
 *
 * Workload (parameter N, default 200000, clamped to 1..=5000000):
 *   Steps a unit quaternion pose `q` by rotor `dq`, re-normalizes, rotates `v` via
 *   `q * v * conj(q)`, blends toward an alternating target quaternion `qt` (t = 0.125)
 *   with re-normalization, rotates again, and accumulates `(sx, sy, sz)`.
 *
 * Output:
 *   poses=<N> sx=<%.6f> sy=<%.6f> sz=<%.6f>\n
 */
#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define MIN_N INT64_C(1)
#define MAX_N INT64_C(5000000)
#define DEFAULT_N INT64_C(200000)

typedef struct {
    double w;
    double x;
    double y;
    double z;
} Quat;

typedef struct {
    double x;
    double y;
    double z;
} Vec3;

static Quat quat_mul(Quat a, Quat b) {
    Quat out;
    out.w = a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z;
    out.x = a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y;
    out.y = a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x;
    out.z = a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w;
    return out;
}

static Quat quat_conj(Quat q) {
    Quat out = {q.w, -q.x, -q.y, -q.z};
    return out;
}

static Quat quat_norm(Quat q) {
    double n2 = q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z;
    double inv = 1.0 / sqrt(n2);
    Quat out = {q.w * inv, q.x * inv, q.y * inv, q.z * inv};
    return out;
}

static Quat quat_nlerp(Quat a, Quat b, double t) {
    double dot = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
    double s = (dot < 0.0) ? -1.0 : 1.0;
    double om = 1.0 - t;
    Quat blended = {
        a.w * om + b.w * (s * t),
        a.x * om + b.x * (s * t),
        a.y * om + b.y * (s * t),
        a.z * om + b.z * (s * t),
    };
    return quat_norm(blended);
}

static Vec3 quat_rotate(Quat q, Vec3 v) {
    Quat pv = {0.0, v.x, v.y, v.z};
    Quat rot = quat_mul(quat_mul(q, pv), quat_conj(q));
    Vec3 out = {rot.x, rot.y, rot.z};
    return out;
}

int main(int argc, char **argv) {
    long raw = (argc > 1) ? atol(argv[1]) : (long)DEFAULT_N;
    if (raw < (long)MIN_N) {
        raw = (long)MIN_N;
    }
    if (raw > (long)MAX_N) {
        raw = (long)MAX_N;
    }
    const int64_t n = (int64_t)raw;

    Quat q = {1.0, 0.0, 0.0, 0.0};
    Quat dq = quat_norm((Quat){0.9998, 0.011, -0.013, 0.010});
    Quat qt0 = quat_norm((Quat){0.70710678, 0.40824829, 0.40824829, 0.40824829});
    Quat qt1 = quat_norm((Quat){0.86602540, -0.28867513, 0.28867513, -0.28867513});
    Vec3 v = {1.0, 0.5, -0.25};

    double sx = 0.0;
    double sy = 0.0;
    double sz = 0.0;

    for (int64_t i = 0; i < n; ++i) {
        q = quat_norm(quat_mul(q, dq));
        Vec3 v1 = quat_rotate(q, v);
        Quat target = ((i & 1) == 0) ? qt0 : qt1;
        Quat qb = quat_nlerp(q, target, 0.125);
        Vec3 v2 = quat_rotate(qb, v1);
        sx += v2.x;
        sy += v2.y;
        sz += v2.z;
        v = v2;
    }

    printf("poses=%" PRId64 " sx=%.6f sy=%.6f sz=%.6f\n", n, sx, sy, sz);
    return 0;
}
