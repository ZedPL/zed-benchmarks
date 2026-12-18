/* Idiomatic C11 (-O3 -march=native) reference baseline for benchmarks/hurwitz_ad_shootout.
 * Implements hand-written Hurwitz Cayley-Dickson algebras (C, H, O) and exact analytic
 * derivatives (JVP, VJP, reverse-mode grad, and HVP) matching the pure-Zed implementation.
 */
#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HASH_MASK 72057594037927935ULL
#define CHK_MUL 31ULL
#define QUANT_BIAS 1000000000LL
#define MAX_N 10000000LL

typedef struct { double re, im; } Cpx;
typedef struct { Cpx lo, hi; } Quat;
typedef struct { Quat lo, hi; } Oct;

static inline Cpx c_add(Cpx a, Cpx b) { return (Cpx){a.re + b.re, a.im + b.im}; }
static inline Cpx c_sub(Cpx a, Cpx b) { return (Cpx){a.re - b.re, a.im - b.im}; }
static inline Cpx c_neg(Cpx a) { return (Cpx){-a.re, -a.im}; }
static inline Cpx c_conj(Cpx a) { return (Cpx){a.re, -a.im}; }
static inline Cpx c_mul(Cpx a, Cpx b) {
    return (Cpx){a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re};
}

static inline Quat q_add(Quat a, Quat b) { return (Quat){c_add(a.lo, b.lo), c_add(a.hi, b.hi)}; }
static inline Quat q_sub(Quat a, Quat b) { return (Quat){c_sub(a.lo, b.lo), c_sub(a.hi, b.hi)}; }
static inline Quat q_neg(Quat a) { return (Quat){c_neg(a.lo), c_neg(a.hi)}; }
static inline Quat q_conj(Quat a) { return (Quat){c_conj(a.lo), c_neg(a.hi)}; }
static inline Quat q_mul(Quat p, Quat q) {
    Cpx lo = c_sub(c_mul(p.lo, q.lo), c_mul(c_conj(q.hi), p.hi));
    Cpx hi = c_add(c_mul(q.hi, p.lo), c_mul(p.hi, c_conj(q.lo)));
    return (Quat){lo, hi};
}

static inline Oct o_sub(Oct a, Oct b) { return (Oct){q_sub(a.lo, b.lo), q_sub(a.hi, b.hi)}; }
static inline Oct o_conj(Oct a) { return (Oct){q_conj(a.lo), q_neg(a.hi)}; }
static inline Oct o_mul(Oct p, Oct q) {
    Quat lo = q_sub(q_mul(p.lo, q.lo), q_mul(q_conj(q.hi), p.hi));
    Quat hi = q_add(q_mul(q.hi, p.lo), q_mul(p.hi, q_conj(q.lo)));
    return (Oct){lo, hi};
}

/* Exact reverse-mode VJP adjoints for Cayley-Dickson multiplication. */
static inline void c_mul_vjp(Cpx a, Cpx b, Cpx dr, Cpx *da, Cpx *db) {
    da->re += dr.re * b.re + dr.im * b.im;
    da->im += -dr.re * b.im + dr.im * b.re;
    db->re += dr.re * a.re + dr.im * a.im;
    db->im += -dr.re * a.im + dr.im * a.re;
}

static inline void q_mul_vjp(Quat p, Quat q, Quat dr, Quat *dp, Quat *dq) {
    Cpx d_ac = dr.lo;
    Cpx d_db = c_neg(dr.lo);
    Cpx d_da = dr.hi;
    Cpx d_bc = dr.hi;
    Cpx d_conj_d = {0, 0}, d_conj_c = {0, 0};
    c_mul_vjp(p.lo, q.lo, d_ac, &dp->lo, &dq->lo);
    c_mul_vjp(c_conj(q.hi), p.hi, d_db, &d_conj_d, &dp->hi);
    c_mul_vjp(q.hi, p.lo, d_da, &dq->hi, &dp->lo);
    c_mul_vjp(p.hi, c_conj(q.lo), d_bc, &dp->hi, &d_conj_c);
    dq->hi = c_add(dq->hi, c_conj(d_conj_d));
    dq->lo = c_add(dq->lo, c_conj(d_conj_c));
}

static inline void o_mul_vjp(Oct p, Oct q, Oct dr, Oct *dp, Oct *dq) {
    Quat d_ac = dr.lo;
    Quat d_db = q_neg(dr.lo);
    Quat d_da = dr.hi;
    Quat d_bc = dr.hi;
    Quat d_conj_d = {{0, 0}, {0, 0}}, d_conj_c = {{0, 0}, {0, 0}};
    q_mul_vjp(p.lo, q.lo, d_ac, &dp->lo, &dq->lo);
    q_mul_vjp(q_conj(q.hi), p.hi, d_db, &d_conj_d, &dp->hi);
    q_mul_vjp(q.hi, p.lo, d_da, &dq->hi, &dp->lo);
    q_mul_vjp(p.hi, q_conj(q.lo), d_bc, &dp->hi, &d_conj_c);
    dq->hi = q_add(dq->hi, q_conj(d_conj_d));
    dq->lo = q_add(dq->lo, q_conj(d_conj_c));
}

static inline int64_t quantize_f64(double v) {
    double s = v * 1000000.0;
    return (s >= 0.0) ? (int64_t)trunc(s + 0.5) : (int64_t)trunc(s - 0.5);
}

static inline uint64_t mix_chk(uint64_t chk, int64_t v) {
    uint64_t uv = (uint64_t)(v + QUANT_BIAS) & HASH_MASK;
    return (chk * CHK_MUL + uv) & HASH_MASK;
}

static int64_t parse_uint(const char *s, int64_t fallback) {
    if (!s || !*s) return fallback;
    int64_t acc = 0;
    int saw = 0;
    for (const char *p = s; *p; ++p) {
        if (*p >= '0' && *p <= '9') {
            int64_t next = acc * 10 + (*p - '0');
            acc = (next <= MAX_N) ? next : MAX_N;
            saw = 1;
        } else if (saw) {
            break;
        }
    }
    return (!saw || acc < 1) ? fallback : acc;
}

static void run_w1(int64_t n) {
    const double WR = 0.9961946980917455;
    const double WI = 0.08715574274765817;
    const double ALPHA = -0.025, DAMP = 0.9992, CR = 0.012, CI = -0.008;
    const Cpx w0 = {WR, WI};
    double zr = 0.75, zi = -0.35;
    double tr = 0.9701425001453319, ti = 0.24253562503633297;
    double acc_e = 0.0, acc_t = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        Cpx p = c_mul((Cpx){zr, zi}, w0);
        double n2 = p.re * p.re + p.im * p.im;
        double d = n2 - 1.0;
        double primal = 0.5 * d * d + 0.125 * p.re - 0.0625 * p.im;
        double dpr = tr * WR - ti * WI;
        double dpi = tr * WI + ti * WR;
        double dn2 = 2.0 * (p.re * dpr + p.im * dpi);
        double tang = d * dn2 + 0.125 * dpr - 0.0625 * dpi;
        double sc = DAMP + ALPHA * n2;
        double nzr = p.re * sc + CR;
        double nzi = p.im * sc + CI;
        double inv_t = 1.0 / sqrt(dpr * dpr + dpi * dpi);
        zr = nzr; zi = nzi;
        tr = dpr * inv_t; ti = dpi * inv_t;
        acc_e += primal;
        acc_t += tang;
    }
    int64_t qe = quantize_f64(acc_e), qt = quantize_f64(acc_t);
    int64_t qzr = quantize_f64(zr), qzi = quantize_f64(zi);
    uint64_t chk = mix_chk(mix_chk(mix_chk(mix_chk(0, qe), qt), qzr), qzi);
    printf("w1 n=%" PRId64 " e_u6=%" PRId64 " t_u6=%" PRId64
           " zr_u6=%" PRId64 " zi_u6=%" PRId64 " chk=%014" PRIx64 "\n",
           n, qe, qt, qzr, qzi, chk);
}

static void run_w2(int64_t n) {
    const double TX = 0.5773502691896257, TY = 0.5773502691896257, TZ = 0.5773502691896257;
    const double ETA = 0.002;
    const Quat vb = {{0.0, 1.0}, {0.5, -0.25}};
    double dqi = 1.0 / sqrt(0.9998 * 0.9998 + 0.011 * 0.011 + 0.013 * 0.013 + 0.010 * 0.010);
    Quat dq = {{0.9998 * dqi, 0.011 * dqi}, {-0.013 * dqi, 0.010 * dqi}};
    double qw = 1.0, qx = 0.0, qy = 0.0, qz = 0.0;
    double loss_sum = 0.0, gnorm_sum = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        Quat q1 = q_mul((Quat){{qw, qx}, {qy, qz}}, dq);
        double q1n = q1.lo.re * q1.lo.re + q1.lo.im * q1.lo.im +
                     q1.hi.re * q1.hi.re + q1.hi.im * q1.hi.im;
        double inv1 = 1.0 / sqrt(q1n);
        Quat q = {{q1.lo.re * inv1, q1.lo.im * inv1}, {q1.hi.re * inv1, q1.hi.im * inv1}};
        Quat a = q_mul(q, vb);
        Quat qc = q_conj(q);
        Quat rot = q_mul(a, qc);
        double dx = rot.lo.im - TX, dy = rot.hi.re - TY, dz = rot.hi.im - TZ;
        double nerr = (q.lo.re * q.lo.re + q.lo.im * q.lo.im +
                       q.hi.re * q.hi.re + q.hi.im * q.hi.im) - 1.0;
        double loss = 0.5 * (dx * dx + dy * dy + dz * dz) + 0.5 * nerr * nerr;
        Quat drot = {{0.0, dx}, {dy, dz}};
        Quat da = {{0, 0}, {0, 0}}, dqc = {{0, 0}, {0, 0}}, dg = {{0, 0}, {0, 0}}, dvb = {{0, 0}, {0, 0}};
        q_mul_vjp(a, qc, drot, &da, &dqc);
        q_mul_vjp(q, vb, da, &dg, &dvb);
        dg = q_add(dg, q_conj(dqc));
        double gw = dg.lo.re + 2.0 * nerr * q.lo.re;
        double gx = dg.lo.im + 2.0 * nerr * q.lo.im;
        double gy = dg.hi.re + 2.0 * nerr * q.hi.re;
        double gz = dg.hi.im + 2.0 * nerr * q.hi.im;
        double w2 = q.lo.re - ETA * gw, x2 = q.lo.im - ETA * gx;
        double y2 = q.hi.re - ETA * gy, z2 = q.hi.im - ETA * gz;
        double inv2 = 1.0 / sqrt(w2 * w2 + x2 * x2 + y2 * y2 + z2 * z2);
        qw = w2 * inv2; qx = x2 * inv2; qy = y2 * inv2; qz = z2 * inv2;
        loss_sum += loss;
        gnorm_sum += sqrt(gw * gw + gx * gx + gy * gy + gz * gz);
    }
    int64_t ql = quantize_f64(loss_sum), qg = quantize_f64(gnorm_sum);
    int64_t qqw = quantize_f64(qw), qqx = quantize_f64(qx);
    uint64_t chk = mix_chk(mix_chk(mix_chk(mix_chk(0, ql), qg), qqw), qqx);
    printf("w2 n=%" PRId64 " loss_u6=%" PRId64 " gnorm_u6=%" PRId64
           " qw_u6=%" PRId64 " qx_u6=%" PRId64 " chk=%014" PRIx64 "\n",
           n, ql, qg, qqw, qqx, chk);
}

static void run_w3(int64_t n) {
    const double ETA = 0.001;
    const Oct b = {{{0.5, 0.25}, {-0.25, 0.5}}, {{0.125, -0.125}, {0.25, 0.5}}};
    const Oct c = {{{0.25, -0.5}, {0.25, -0.25}}, {{0.5, 0.25}, {-0.125, 0.25}}};
    const Oct bc = o_mul(b, c);
    double s0 = 1.0 / sqrt(0.64 + 0.04 + 0.0225 + 0.0625 + 0.01 + 0.09 + 0.04 + 0.0225);
    double ri = 1.0 / sqrt(0.9996 * 0.9996 + 7.0 * 0.01 * 0.01);
    const Oct rotor = {{{0.9996 * ri, 0.01 * ri}, {-0.01 * ri, 0.01 * ri}},
                       {{-0.01 * ri, 0.01 * ri}, {-0.01 * ri, 0.01 * ri}}};
    double e0 = 0.8 * s0, e1 = 0.2 * s0, e2 = -0.15 * s0, e3 = 0.25 * s0;
    double e4 = -0.1 * s0, e5 = 0.3 * s0, e6 = -0.2 * s0, e7 = 0.15 * s0;
    double e_sum = 0.0, g_sum = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        Oct cur = {{{e0, e1}, {e2, e3}}, {{e4, e5}, {e6, e7}}};
        Oct o1 = o_mul(cur, rotor);
        double o1n = o1.lo.lo.re * o1.lo.lo.re + o1.lo.lo.im * o1.lo.lo.im +
                     o1.lo.hi.re * o1.lo.hi.re + o1.lo.hi.im * o1.lo.hi.im +
                     o1.hi.lo.re * o1.hi.lo.re + o1.hi.lo.im * o1.hi.lo.im +
                     o1.hi.hi.re * o1.hi.hi.re + o1.hi.hi.im * o1.hi.hi.im;
        double inv1 = 1.0 / sqrt(o1n);
        Oct o = {{{o1.lo.lo.re * inv1, o1.lo.lo.im * inv1},
                  {o1.lo.hi.re * inv1, o1.lo.hi.im * inv1}},
                 {{o1.hi.lo.re * inv1, o1.hi.lo.im * inv1},
                  {o1.hi.hi.re * inv1, o1.hi.hi.im * inv1}}};
        Oct ob = o_mul(o, b);
        Oct ab_c = o_mul(ob, c);
        Oct a_bc = o_mul(o, bc);
        Oct diff = o_sub(ab_c, a_bc);
        double ae = diff.lo.lo.re * diff.lo.lo.re + diff.lo.lo.im * diff.lo.lo.im +
                    diff.lo.hi.re * diff.lo.hi.re + diff.lo.hi.im * diff.lo.hi.im +
                    diff.hi.lo.re * diff.hi.lo.re + diff.hi.lo.im * diff.hi.lo.im +
                    diff.hi.hi.re * diff.hi.hi.re + diff.hi.hi.im * diff.hi.hi.im;
        double on2 = o.lo.lo.re * o.lo.lo.re + o.lo.lo.im * o.lo.lo.im +
                     o.lo.hi.re * o.lo.hi.re + o.lo.hi.im * o.lo.hi.im +
                     o.hi.lo.re * o.hi.lo.re + o.hi.lo.im * o.hi.lo.im +
                     o.hi.hi.re * o.hi.hi.re + o.hi.hi.im * o.hi.hi.im;
        double nerr = on2 - 1.0;
        double ev = ae + 0.25 * nerr * nerr;
        Oct ddiff = {{{2.0 * diff.lo.lo.re, 2.0 * diff.lo.lo.im},
                      {2.0 * diff.lo.hi.re, 2.0 * diff.lo.hi.im}},
                     {{2.0 * diff.hi.lo.re, 2.0 * diff.hi.lo.im},
                      {2.0 * diff.hi.hi.re, 2.0 * diff.hi.hi.im}}};
        Oct nddiff = {{{-ddiff.lo.lo.re, -ddiff.lo.lo.im},
                       {-ddiff.lo.hi.re, -ddiff.lo.hi.im}},
                      {{-ddiff.hi.lo.re, -ddiff.hi.lo.im},
                       {-ddiff.hi.hi.re, -ddiff.hi.hi.im}}};
        Oct dob = {{{0, 0}, {0, 0}}, {{0, 0}, {0, 0}}};
        Oct dc = {{{0, 0}, {0, 0}}, {{0, 0}, {0, 0}}};
        Oct dg = {{{0, 0}, {0, 0}}, {{0, 0}, {0, 0}}};
        Oct db = {{{0, 0}, {0, 0}}, {{0, 0}, {0, 0}}};
        Oct dbc = {{{0, 0}, {0, 0}}, {{0, 0}, {0, 0}}};
        o_mul_vjp(ob, c, ddiff, &dob, &dc);
        o_mul_vjp(o, b, dob, &dg, &db);
        o_mul_vjp(o, bc, nddiff, &dg, &dbc);
        double g0 = dg.lo.lo.re + nerr * o.lo.lo.re;
        double g1 = dg.lo.lo.im + nerr * o.lo.lo.im;
        double g2 = dg.lo.hi.re + nerr * o.lo.hi.re;
        double g3 = dg.lo.hi.im + nerr * o.lo.hi.im;
        double g4 = dg.hi.lo.re + nerr * o.hi.lo.re;
        double g5 = dg.hi.lo.im + nerr * o.hi.lo.im;
        double g6 = dg.hi.hi.re + nerr * o.hi.hi.re;
        double g7 = dg.hi.hi.im + nerr * o.hi.hi.im;
        double u0 = o.lo.lo.re - ETA * g0, u1 = o.lo.lo.im - ETA * g1;
        double u2 = o.lo.hi.re - ETA * g2, u3 = o.lo.hi.im - ETA * g3;
        double u4 = o.hi.lo.re - ETA * g4, u5 = o.hi.lo.im - ETA * g5;
        double u6 = o.hi.hi.re - ETA * g6, u7 = o.hi.hi.im - ETA * g7;
        double inv2 = 1.0 / sqrt(u0 * u0 + u1 * u1 + u2 * u2 + u3 * u3 +
                                 u4 * u4 + u5 * u5 + u6 * u6 + u7 * u7);
        e0 = u0 * inv2; e1 = u1 * inv2; e2 = u2 * inv2; e3 = u3 * inv2;
        e4 = u4 * inv2; e5 = u5 * inv2; e6 = u6 * inv2; e7 = u7 * inv2;
        e_sum += ev;
        g_sum += sqrt(g0 * g0 + g1 * g1 + g2 * g2 + g3 * g3 +
                      g4 * g4 + g5 * g5 + g6 * g6 + g7 * g7);
    }
    int64_t qe = quantize_f64(e_sum), qg = quantize_f64(g_sum);
    int64_t qe0 = quantize_f64(e0), qe7 = quantize_f64(e7);
    uint64_t chk = mix_chk(mix_chk(mix_chk(mix_chk(0, qe), qg), qe0), qe7);
    printf("w3 n=%" PRId64 " e_u6=%" PRId64 " gnorm_u6=%" PRId64
           " e0_u6=%" PRId64 " e7_u6=%" PRId64 " chk=%014" PRIx64 "\n",
           n, qe, qg, qe0, qe7, chk);
}

static void run_w4(int64_t n) {
    const double EPS = 1e-12, STEP_SCALE = 0.001, H_BLEND = 0.05;
    const double ROT_C = 0.9995, ROT_S = 0.0316;
    double w = 0.85, x = 0.45, y = -0.35, z = 0.25;
    double vw = 0.5, vx = -0.5, vy = 0.5, vz = -0.5;
    double ray_sum = 0.0, hnorm_sum = 0.0;
    for (int64_t i = 0; i < n; ++i) {
        double w0 = ROT_C * w - ROT_S * x, x0 = ROT_S * w + ROT_C * x;
        double y0 = ROT_C * y + ROT_S * z, z0 = -ROT_S * y + ROT_C * z;
        double d = w0 * w0 + x0 * x0 + y0 * y0 + z0 * z0 - 1.0;
        double r1 = x0 - w0 * w0, r2 = z0 - y0 * y0, cr = w0 * z0 - x0 * y0;
        double gw = 2.0 * d * w0 - 40.0 * r1 * w0 + 0.5 * cr * z0;
        double gx = 2.0 * d * x0 + 20.0 * r1 - 0.5 * cr * y0;
        double gy = 2.0 * d * y0 - 40.0 * r2 * y0 - 0.5 * cr * x0;
        double gz = 2.0 * d * z0 + 20.0 * r2 + 0.5 * cr * w0;
        double dd = 2.0 * (w0 * vw + x0 * vx + y0 * vy + z0 * vz);
        double dr1 = vx - 2.0 * w0 * vw, dr2 = vz - 2.0 * y0 * vy;
        double dcr = vw * z0 + w0 * vz - vx * y0 - x0 * vy;
        double hw = 2.0 * (dd * w0 + d * vw) - 40.0 * (dr1 * w0 + r1 * vw) + 0.5 * (dcr * z0 + cr * vz);
        double hx = 2.0 * (dd * x0 + d * vx) + 20.0 * dr1 - 0.5 * (dcr * y0 + cr * vy);
        double hy = 2.0 * (dd * y0 + d * vy) - 40.0 * (dr2 * y0 + r2 * vy) - 0.5 * (dcr * x0 + cr * vx);
        double hz = 2.0 * (dd * z0 + d * vz) + 20.0 * dr2 + 0.5 * (dcr * w0 + cr * vw);
        double v_dot_h = vw * hw + vx * hx + vy * hy + vz * hz;
        double v_n2 = vw * vw + vx * vx + vy * vy + vz * vz + EPS;
        double ray = v_dot_h / v_n2;
        double alpha = STEP_SCALE / (1.0 + fabs(ray));
        double w1 = w0 - alpha * gw, x1 = x0 - alpha * gx;
        double y1 = y0 - alpha * gy, z1 = z0 - alpha * gz;
        double inv_q = 1.0 / sqrt(w1 * w1 + x1 * x1 + y1 * y1 + z1 * z1);
        w = w1 * inv_q; x = x1 * inv_q; y = y1 * inv_q; z = z1 * inv_q;
        double nw = -gw - H_BLEND * hw, nx = -gx - H_BLEND * hx;
        double ny = -gy - H_BLEND * hy, nz = -gz - H_BLEND * hz;
        double inv_v = 1.0 / sqrt(nw * nw + nx * nx + ny * ny + nz * nz + EPS);
        vw = nw * inv_v; vx = nx * inv_v; vy = ny * inv_v; vz = nz * inv_v;
        ray_sum += ray;
        hnorm_sum += sqrt(hw * hw + hx * hx + hy * hy + hz * hz);
    }
    int64_t qr = quantize_f64(ray_sum), qh = quantize_f64(hnorm_sum);
    int64_t qw = quantize_f64(w), qz = quantize_f64(z);
    uint64_t chk = mix_chk(mix_chk(mix_chk(mix_chk(0, qr), qh), qw), qz);
    printf("w4 n=%" PRId64 " ray_u6=%" PRId64 " hnorm_u6=%" PRId64
           " w_u6=%" PRId64 " z_u6=%" PRId64 " chk=%014" PRIx64 "\n",
           n, qr, qh, qw, qz, chk);
}

int main(int argc, char **argv) {
    const char *mode = (argc > 1) ? argv[1] : "all";
    const char *arg2 = (argc > 2) ? argv[2] : "";
    if (strcmp(mode, "--test") == 0) {
        run_w1(512); run_w2(256); run_w3(128); run_w4(256);
    } else if (strcmp(mode, "w1") == 0) {
        run_w1(parse_uint(arg2, 200000));
    } else if (strcmp(mode, "w2") == 0) {
        run_w2(parse_uint(arg2, 20000));
    } else if (strcmp(mode, "w3") == 0) {
        run_w3(parse_uint(arg2, 8000));
    } else if (strcmp(mode, "w4") == 0) {
        run_w4(parse_uint(arg2, 100000));
    } else {
        run_w1(200000); run_w2(20000); run_w3(8000); run_w4(100000);
    }
    return 0;
}
