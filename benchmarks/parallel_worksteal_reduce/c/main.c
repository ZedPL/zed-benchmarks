/*
 * parallel_worksteal_reduce — Idiomatic single-threaded modular C11 baseline.
 *
 * Deterministic compute-heavy map-reduce over N independent items (Collatz
 * stopping-time trajectory + Horner modular polynomial mixing), folded with
 * associative integer addition.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
  MIN_N = 1,
  MAX_N = 5000000,
  DEFAULT_N = 200000,
  COLLATZ_OFFSET = 100000,
  COLLATZ_SPAN = 65536,
  COLLATZ_MAX_STEPS = 512,
  HORNER_A = 131,
  HORNER_B = 17,
  HORNER_C = 31,
  PEAK_MOD = 65521,
  IDX_MOD = 1021,
  POLY_MOD = 1000003
};

static int64_t collatz_item_work(int64_t idx) {
  int64_t v = COLLATZ_OFFSET + (idx % COLLATZ_SPAN);
  int64_t peak = v;
  int64_t steps = 0;

  while (v > 1 && steps < COLLATZ_MAX_STEPS) {
    if ((v & 1LL) == 0) {
      v /= 2;
    } else {
      v = 3 * v + 1;
    }
    if (v > peak) {
      peak = v;
    }
    steps++;
  }

  int64_t h1 = (steps * HORNER_A + (peak % PEAK_MOD)) % POLY_MOD;
  int64_t h2 = (h1 * HORNER_B + (idx % IDX_MOD) * HORNER_C) % POLY_MOD;
  return h2;
}

static int64_t reduce_items(int64_t n) {
  int64_t total = 0;
  for (int64_t i = 0; i < n; i++) {
    total += collatz_item_work(i);
  }
  return total;
}

static int64_t parse_n(const char *s, int64_t fallback) {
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
  return acc;
}

int main(int argc, char **argv) {
  int64_t n = DEFAULT_N;
  if (argc > 1) {
    n = parse_n(argv[1], DEFAULT_N);
  }

  int64_t total = reduce_items(n);
  printf("items=%lld total=%lld\n", (long long)n, (long long)total);
  return 0;
}
