/*
 * linalg_dense_matmul — Idiomatic modular C11 triple-loop baseline.
 *
 * Deterministic square N x N dense f64 matrix multiplication (C = A * B)
 * with exact dyadic rational entries (multiples of 1/16) and a canonical
 * weighted checksum + diagonal trace.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
  MIN_N = 1,
  MAX_N = 1024,
  DEFAULT_N = 256,
  A_ROW_MUL = 7,
  A_COL_MUL = 13,
  A_BIAS = 3,
  A_MOD = 31,
  A_CENTER = 15,
  B_ROW_MUL = 11,
  B_COL_MUL = 5,
  B_BIAS = 7,
  B_MOD = 29,
  B_CENTER = 14,
  WEIGHT_MOD = 7
};

static const double ENTRY_SCALE = 0.0625;

static double *alloc_matrix(int rows, int cols) {
  double *m = (double *)calloc((size_t)rows * (size_t)cols, sizeof(double));
  if (!m) {
    abort();
  }
  return m;
}

static void fill_a(double *a, int rows, int inner) {
  for (int i = 0; i < rows; i++) {
    for (int k = 0; k < inner; k++) {
      int v = ((i * A_ROW_MUL + k * A_COL_MUL + A_BIAS) % A_MOD) - A_CENTER;
      a[(size_t)i * (size_t)inner + (size_t)k] = (double)v * ENTRY_SCALE;
    }
  }
}

static void fill_b(double *b, int inner, int cols) {
  for (int k = 0; k < inner; k++) {
    for (int j = 0; j < cols; j++) {
      int v = ((k * B_ROW_MUL + j * B_COL_MUL + B_BIAS) % B_MOD) - B_CENTER;
      b[(size_t)k * (size_t)cols + (size_t)j] = (double)v * ENTRY_SCALE;
    }
  }
}

static void matmul_dense(const double *a, const double *b, double *c, int rows, int inner, int cols) {
  for (int i = 0; i < rows; i++) {
    for (int j = 0; j < cols; j++) {
      double acc = 0.0;
      for (int k = 0; k < inner; k++) {
        acc += a[(size_t)i * (size_t)inner + (size_t)k] *
               b[(size_t)k * (size_t)cols + (size_t)j];
      }
      c[(size_t)i * (size_t)cols + (size_t)j] = acc;
    }
  }
}

static int parse_n(const char *s, int fallback) {
  if (!s || !s[0]) {
    return fallback;
  }
  int64_t acc = 0;
  int saw = 0;
  for (size_t i = 0; s[i] != '\0'; i++) {
    if (s[i] >= '0' && s[i] <= '9') {
      saw = 1;
      acc = acc * 10 + (s[i] - '0');
      if (acc > MAX_N) {
        acc = MAX_N;
      }
    } else {
      break;
    }
  }
  if (!saw) {
    return fallback;
  }
  if (acc < MIN_N) {
    return MIN_N;
  }
  return (int)acc;
}

int main(int argc, char **argv) {
  int n = DEFAULT_N;
  if (argc > 1) {
    n = parse_n(argv[1], DEFAULT_N);
  }

  double *a = alloc_matrix(n, n);
  double *b = alloc_matrix(n, n);
  double *c = alloc_matrix(n, n);
  fill_a(a, n, n);
  fill_b(b, n, n);
  matmul_dense(a, b, c, n, n, n);

  double trace = 0.0;
  double checksum = 0.0;
  for (int i = 0; i < n; i++) {
    trace += c[(size_t)i * (size_t)n + (size_t)i];
    for (int j = 0; j < n; j++) {
      double w = (double)(1 + ((i + j) % WEIGHT_MOD));
      checksum += c[(size_t)i * (size_t)n + (size_t)j] * w;
    }
  }

  printf("n=%d trace=%.6f checksum=%.6f\n", n, trace, checksum);

  free(a);
  free(b);
  free(c);
  return 0;
}
