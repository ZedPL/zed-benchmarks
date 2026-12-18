/*
 * fft_radix2 — Iterative in-place Radix-2 Cooley-Tukey Complex FFT & IFFT
 * over split real/imag double arrays with precomputed twiddle tables (C11).
 *
 * Verifies Parseval energy conservation and FFT->IFFT round-trip accuracy
 * (<= 1e-12) up to N = 65536 and emits a deterministic spectral FNV-1a digest.
 *
 * Usage: fft_radix2 [N] (power of 2 in 16..=65536, default N = 65536)
 */
#include <inttypes.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 65536,
    MIN_N = 16,
    MAX_N = 65536,
    LCG_SEED = 20261218,
    LCG_MUL = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 0x7FFFFFFF,
    SIG_SPAN = 2001,
    SIG_BIAS = 1000
};

static const double TWO_PI = 6.283185307179586476925286766559;
static const double SIG_SCALE = 0.001;
static const double ERR_TOL = 1.0e-12;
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

static int clamp_pow2(int raw) {
    if (raw < MIN_N) {
        return MIN_N;
    }
    if (raw > MAX_N) {
        return MAX_N;
    }
    int p = MIN_N;
    while ((p << 1) <= raw && (p << 1) <= MAX_N) {
        p <<= 1;
    }
    return p;
}

static void build_twiddles(int n, double *tw_re, double *tw_im) {
    int half = n >> 1;
    double step = -TWO_PI / (double)n;
    for (int k = 0; k < half; ++k) {
        double ang = step * (double)k;
        tw_re[k] = cos(ang);
        tw_im[k] = sin(ang);
    }
}

static void bit_reverse_permute(int n, double *re, double *im) {
    int j = 0;
    for (int i = 1; i < n; ++i) {
        int bit = n >> 1;
        while (j >= bit) {
            j -= bit;
            bit >>= 1;
        }
        j += bit;
        if (i < j) {
            double tr = re[i];
            re[i] = re[j];
            re[j] = tr;
            double ti = im[i];
            im[i] = im[j];
            im[j] = ti;
        }
    }
}

static void fft_radix2_inplace(
    int n,
    double *re,
    double *im,
    const double *tw_re,
    const double *tw_im,
    bool inverse
) {
    bit_reverse_permute(n, re, im);
    for (int half = 1; half < n; half <<= 1) {
        int len = half << 1;
        int stride = n / len;
        for (int base = 0; base < n; base += len) {
            for (int j = 0; j < half; ++j) {
                int u = base + j;
                int v = u + half;
                int idx = j * stride;
                double wr = tw_re[idx];
                double wi = inverse ? -tw_im[idx] : tw_im[idx];
                double vr = re[v];
                double vi = im[v];
                double tr = wr * vr - wi * vi;
                double ti = wr * vi + wi * vr;
                double ur = re[u];
                double ui = im[u];
                re[u] = ur + tr;
                im[u] = ui + ti;
                re[v] = ur - tr;
                im[v] = ui - ti;
            }
        }
    }
    if (inverse) {
        double inv_n = 1.0 / (double)n;
        for (int i = 0; i < n; ++i) {
            re[i] *= inv_n;
            im[i] *= inv_n;
        }
    }
}

int main(int argc, char **argv) {
    int raw_n = DEFAULT_N;
    if (argc > 1) {
        raw_n = (int)strtol(argv[1], NULL, 10);
    }
    int n = clamp_pow2(raw_n);
    int half = n >> 1;

    double *re0 = (double *)malloc((size_t)n * sizeof(double));
    double *im0 = (double *)malloc((size_t)n * sizeof(double));
    double *re = (double *)malloc((size_t)n * sizeof(double));
    double *im = (double *)malloc((size_t)n * sizeof(double));
    double *tw_re = (double *)malloc((size_t)half * sizeof(double));
    double *tw_im = (double *)malloc((size_t)half * sizeof(double));
    if (!re0 || !im0 || !re || !im || !tw_re || !tw_im) {
        free(re0);
        free(im0);
        free(re);
        free(im);
        free(tw_re);
        free(tw_im);
        return 1;
    }

    int64_t rng = LCG_SEED;
    double time_energy = 0.0;
    for (int i = 0; i < n; ++i) {
        int64_t s1 = next_rng(&rng);
        int64_t s2 = next_rng(&rng);
        double xr = (double)((s1 % SIG_SPAN) - SIG_BIAS) * SIG_SCALE;
        double xi = (double)((s2 % SIG_SPAN) - SIG_BIAS) * SIG_SCALE;
        re0[i] = xr;
        im0[i] = xi;
        re[i] = xr;
        im[i] = xi;
        time_energy += xr * xr + xi * xi;
    }

    build_twiddles(n, tw_re, tw_im);
    fft_radix2_inplace(n, re, im, tw_re, tw_im, false);

    double freq_energy = 0.0;
    for (int i = 0; i < n; ++i) {
        freq_energy += re[i] * re[i] + im[i] * im[i];
    }
    freq_energy /= (double)n;
    double parseval_err = fabs(time_energy - freq_energy) / time_energy;

    uint32_t chk = FNV1A_OFFSET_32;
    int sample_step = n / 16;
    for (int s = 0; s < 16; ++s) {
        int idx = s * sample_step;
        double mag = sqrt(re[idx] * re[idx] + im[idx] * im[idx]);
        chk = fnv1a_step(chk, round_half_away(mag * 1000.0));
    }

    fft_radix2_inplace(n, re, im, tw_re, tw_im, true);

    double max_err = 0.0;
    for (int i = 0; i < n; ++i) {
        double dr = re[i] - re0[i];
        double di = im[i] - im0[i];
        double err = sqrt(dr * dr + di * di);
        if (err > max_err) {
            max_err = err;
        }
    }

    int parseval_ok = (parseval_err <= ERR_TOL) ? 1 : 0;
    int roundtrip_ok = (max_err <= ERR_TOL) ? 1 : 0;
    int64_t max_err_e12 = (int64_t)(max_err * 1.0e12);

    printf(
        "n=%d energy=%.6f parseval_ok=%d roundtrip_ok=%d max_err_e12=%" PRId64 " chk=%08" PRIx32 "\n",
        n, time_energy, parseval_ok, roundtrip_ok, max_err_e12, chk
    );

    free(re0);
    free(im0);
    free(re);
    free(im);
    free(tw_re);
    free(tw_im);
    return 0;
}
