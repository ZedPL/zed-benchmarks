/*
 * Apples-to-apples C11 (-O3 -march=native -ffp-contract=off) reference for
 * Iterative Split-Radix Complex FFT (N = 4096 -> 32768) + 2D 5-Point Jacobi
 * Heat Stencil (double-buffered grids).
 *
 * Uses the exact same degree-11/12 Taylor sincos polynomial, butterfly order,
 * LCG input, and FNV-1a checksum as zed/main.zed for bit-identical IEEE-754 parity.
 */

#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int DEFAULT_N = 4096;
static const int MIN_N = 16;
static const int MAX_N = 65536;
static const int STENCIL_STEPS = 40;

static const int64_t LCG_SEED = 20261218;
static const int64_t LCG_MUL = 1103515245;
static const int64_t LCG_INC = 12345;
static const int64_t LCG_MASK = 0x7FFFFFFF;

static const double TWO_PI = 6.283185307179586476925286766559;
static const double HALF_PI = 1.5707963267948966192313216916398;
static const double QUARTER_PI = 0.7853981633974483096156608458199;

static const uint32_t FNV_OFFSET = 0x811C9DC5u;
static const uint32_t FNV_PRIME = 0x01000193u;

static inline int64_t next_rng(int64_t s) {
  return (s * LCG_MUL + LCG_INC) & LCG_MASK;
}

static inline uint32_t fnv_step(uint32_t h, int64_t v) {
  return (h ^ (uint32_t)(v & 0xFF)) * FNV_PRIME;
}

static inline uint32_t fnv_fold_i64(uint32_t h0, int64_t v) {
  int64_t d1 = (v >= 0) ? (v / 256) : ((v - 255) / 256);
  int64_t d2 = (v >= 0) ? (v / 65536) : ((v - 65535) / 65536);
  int64_t d3 = (v >= 0) ? (v / 16777216) : ((v - 16777215) / 16777216);
  uint32_t h1 = fnv_step(h0, v);
  uint32_t h2 = fnv_step(h1, d1);
  uint32_t h3 = fnv_step(h2, d2);
  return fnv_step(h3, d3);
}

static inline double poly_sin(double x) {
  double x2 = x * x;
  double t5 = -1.0 / 39916800.0;
  double t4 = 1.0 / 362880.0 + x2 * t5;
  double t3 = -1.0 / 5040.0 + x2 * t4;
  double t2 = 1.0 / 120.0 + x2 * t3;
  double t1 = -1.0 / 6.0 + x2 * t2;
  return x * (1.0 + x2 * t1);
}

static inline double poly_cos(double x) {
  double x2 = x * x;
  double t6 = 1.0 / 479001600.0;
  double t5 = -1.0 / 3628800.0 + x2 * t6;
  double t4 = 1.0 / 40320.0 + x2 * t5;
  double t3 = -1.0 / 720.0 + x2 * t4;
  double t2 = 1.0 / 24.0 + x2 * t3;
  return 1.0 - 0.5 * x2 + x2 * x2 * t2;
}

static inline void sincos_pair(double theta, double *oc, double *os) {
  int64_t k = (int64_t)theta / 1;
  k = (int64_t)(theta / HALF_PI);
  double r = theta - (double)k * HALF_PI;
  double r2 = r;
  int64_t q0 = k;
  if (r > QUARTER_PI) {
    r2 = r - HALF_PI;
    q0 = k + 1;
  } else if (r < -QUARTER_PI) {
    r2 = r + HALF_PI;
    q0 = k - 1;
  }
  double c = poly_cos(r2);
  double s = poly_sin(r2);
  int64_t q = ((q0 % 4) + 4) % 4;
  if (q == 0) {
    *oc = c;
    *os = s;
  } else if (q == 1) {
    *oc = -s;
    *os = c;
  } else if (q == 2) {
    *oc = -c;
    *os = -s;
  } else {
    *oc = s;
    *os = -c;
  }
}

static int clamp_pow2(int raw) {
  int c = (raw < MIN_N) ? MIN_N : ((raw > MAX_N) ? MAX_N : raw);
  int p = MIN_N;
  while (p * 2 <= c) {
    p *= 2;
  }
  return p;
}

static int ilog2_int(int n) {
  int k = 0;
  while (n > 1) {
    n /= 2;
    k++;
  }
  return k;
}

static void run_split_radix_fft(int n, double *out_e, uint32_t *out_chk) {
  double *re = (double *)malloc((size_t)n * sizeof(double));
  double *im = (double *)malloc((size_t)n * sizeof(double));
  double *tw_c = (double *)malloc((size_t)n * sizeof(double));
  double *tw_s = (double *)malloc((size_t)n * sizeof(double));
  if (!re || !im || !tw_c || !tw_s) {
    exit(2);
  }

  int64_t s = LCG_SEED;
  for (int i = 0; i < n; ++i) {
    int64_t s1 = next_rng(s);
    int64_t s2 = next_rng(s1);
    re[i] = (double)((s1 % 2001) - 1000) * 0.001;
    im[i] = (double)((s2 % 2001) - 1000) * 0.001;
    s = s2;
  }

  double step = -TWO_PI / (double)n;
  for (int k = 0; k < n; ++k) {
    sincos_pair(step * (double)k, &tw_c[k], &tw_s[k]);
  }

  for (int n2 = n; n2 >= 4; n2 /= 2) {
    int n4 = n2 / 4;
    int stride = n / n2;
    for (int j = 0; j < n4; ++j) {
      int a1 = j * stride;
      int a3 = (3 * a1) % n;
      double cc1 = tw_c[a1];
      double ss1 = tw_s[a1];
      double cc3 = tw_c[a3];
      double ss3 = tw_s[a3];
      int is_idx = j;
      int id = 2 * n2;
      while (is_idx < n) {
        for (int i0 = is_idx; i0 < n; i0 += id) {
          int i1 = i0 + n4;
          int i2 = i1 + n4;
          int i3 = i2 + n4;
          double x0r = re[i0], x0i = im[i0];
          double x1r = re[i1], x1i = im[i1];
          double x2r = re[i2], x2i = im[i2];
          double x3r = re[i3], x3i = im[i3];
          double r1 = x0r - x2r, t1 = x0i - x2i;
          double r2 = x1r - x3r, t2 = x1i - x3i;
          re[i0] = x0r + x2r;
          im[i0] = x0i + x2i;
          re[i1] = x1r + x3r;
          im[i1] = x1i + x3i;
          double u2r = r1 + t2, u2i = t1 - r2;
          double u3r = r1 - t2, u3i = t1 + r2;
          re[i2] = u2r * cc1 - u2i * ss1;
          im[i2] = u2r * ss1 + u2i * cc1;
          re[i3] = u3r * cc3 - u3i * ss3;
          im[i3] = u3r * ss3 + u3i * cc3;
        }
        is_idx = 2 * id - n2 + j;
        id = 4 * id;
      }
    }
  }

  int is_idx = 0;
  int id = 4;
  while (is_idx < n) {
    for (int i0 = is_idx; i0 < n; i0 += id) {
      int i1 = i0 + 1;
      double x0r = re[i0], x0i = im[i0];
      double x1r = re[i1], x1i = im[i1];
      re[i0] = x0r + x1r;
      im[i0] = x0i + x1i;
      re[i1] = x0r - x1r;
      im[i1] = x0i - x1i;
    }
    is_idx = 2 * id - 2;
    id = 4 * id;
  }

  int bits = ilog2_int(n);
  for (int i = 0; i < n; ++i) {
    int x = i, rev = 0;
    for (int b = 0; b < bits; ++b) {
      rev = rev * 2 + (x % 2);
      x /= 2;
    }
    if (i < rev) {
      double ar = re[i], ai = im[i];
      re[i] = re[rev];
      im[i] = im[rev];
      re[rev] = ar;
      im[rev] = ai;
    }
  }

  double e = 0.0;
  uint32_t h = FNV_OFFSET;
  for (int i = 0; i < n; ++i) {
    e += re[i] * re[i] + im[i] * im[i];
    int64_t qr = (int64_t)(re[i] * 1000000.0);
    int64_t qi = (int64_t)(im[i] * 1000000.0);
    h = fnv_fold_i64(fnv_fold_i64(h, qr), qi);
  }
  *out_e = e / (double)n;
  *out_chk = h;

  free(tw_s);
  free(tw_c);
  free(im);
  free(re);
}

static void run_heat_stencil(int n, double *out_sum, uint32_t *out_chk) {
  int w = (n <= 4096) ? 64 : 128;
  int h = (n <= 4096) ? 64 : ((n <= 16384) ? 128 : 256);
  size_t cells = (size_t)w * (size_t)h;
  double *cur = (double *)malloc(cells * sizeof(double));
  double *nxt = (double *)malloc(cells * sizeof(double));
  if (!cur || !nxt) {
    exit(2);
  }

  for (size_t i = 0; i < cells; ++i) {
    double v = (i < (size_t)w) ? 100.0 : 0.0;
    cur[i] = v;
    nxt[i] = v;
  }

  for (int step = 0; step < STENCIL_STEPS; ++step) {
    for (int r = 1; r < h - 1; ++r) {
      int row = r * w;
      int row_u = (r - 1) * w;
      int row_d = (r + 1) * w;
      for (int c = 1; c < w - 1; ++c) {
        nxt[row + c] =
            0.25 * (cur[row_u + c] + cur[row_d + c] + cur[row + c - 1] + cur[row + c + 1]);
      }
    }
    double *tmp = cur;
    cur = nxt;
    nxt = tmp;
  }

  double sum = 0.0;
  uint32_t chk = FNV_OFFSET;
  for (size_t i = 0; i < cells; ++i) {
    sum += cur[i];
    chk = fnv_fold_i64(chk, (int64_t)(cur[i] * 1000000.0));
  }
  *out_sum = sum;
  *out_chk = chk;

  free(nxt);
  free(cur);
}

int main(int argc, char **argv) {
  const char *mode = (argc >= 2) ? argv[1] : "both";
  int raw_n = (argc >= 3) ? atoi(argv[2]) : DEFAULT_N;
  int n = clamp_pow2(raw_n);
  if (mode[0] == 'f') {
    double fe = 0.0;
    uint32_t fh = 0;
    run_split_radix_fft(n, &fe, &fh);
    printf("mode=fft n=%d fft_e=%.6f fft_chk=%08x\n", n, fe, fh);
  } else if (mode[0] == 's') {
    double ss = 0.0;
    uint32_t sh = 0;
    run_heat_stencil(n, &ss, &sh);
    printf("mode=stencil n=%d st_sum=%.6f st_chk=%08x\n", n, ss, sh);
  } else {
    double fe = 0.0, ss = 0.0;
    uint32_t fh = 0, sh = 0;
    run_split_radix_fft(n, &fe, &fh);
    run_heat_stencil(n, &ss, &sh);
    printf("mode=both n=%d fft_e=%.6f fft_chk=%08x st_sum=%.6f st_chk=%08x\n",
           n, fe, fh, ss, sh);
  }
  return 0;
}
