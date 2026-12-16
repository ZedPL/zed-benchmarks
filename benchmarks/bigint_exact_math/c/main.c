/*
 * bigint_exact_math — Idiomatic modular C11 baseline.
 *
 * Exact arbitrary-precision integer arithmetic over N fixed-bitwidth batches
 * (Fibonacci/Lucas fast doubling up to F(2m) ~467 bits, modular-free factorial
 * sum up to 36!, and exact binomial C(68 + (s % 9), 34)), accumulated into an
 * exact base-10^9 BigInt total and emitted in canonical decimal.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  MIN_N = 1,
  MAX_N = 100000,
  DEFAULT_N = 2000,
  LIMB_BASE = 1000000000u,
  FAC_MAX = 36,
  BINOM_K = 34
};

typedef struct {
  uint32_t *limbs;
  size_t len;
  size_t cap;
} BigInt;

static void bi_init(BigInt *x, size_t cap) {
  if (cap < 4) {
    cap = 4;
  }
  x->limbs = (uint32_t *)calloc(cap, sizeof(uint32_t));
  if (!x->limbs) {
    abort();
  }
  x->len = 0;
  x->cap = cap;
}

static void bi_free(BigInt *x) {
  free(x->limbs);
  x->limbs = NULL;
  x->len = 0;
  x->cap = 0;
}

static void bi_reserve(BigInt *x, size_t need) {
  if (need <= x->cap) {
    return;
  }
  size_t ncap = x->cap ? x->cap * 2 : 8;
  while (ncap < need) {
    ncap *= 2;
  }
  uint32_t *nl = (uint32_t *)realloc(x->limbs, ncap * sizeof(uint32_t));
  if (!nl) {
    abort();
  }
  memset(nl + x->cap, 0, (ncap - x->cap) * sizeof(uint32_t));
  x->limbs = nl;
  x->cap = ncap;
}

static void bi_trim(BigInt *x) {
  while (x->len > 0 && x->limbs[x->len - 1] == 0) {
    x->len--;
  }
}

static void bi_set_u64(BigInt *x, uint64_t v) {
  bi_reserve(x, 3);
  x->len = 0;
  while (v > 0) {
    x->limbs[x->len++] = (uint32_t)(v % LIMB_BASE);
    v /= LIMB_BASE;
  }
}

static void bi_copy(BigInt *dst, const BigInt *src) {
  bi_reserve(dst, src->len);
  if (src->len > 0) {
    memcpy(dst->limbs, src->limbs, src->len * sizeof(uint32_t));
  }
  dst->len = src->len;
}

static void bi_add(BigInt *out, const BigInt *a, const BigInt *b) {
  size_t n = a->len > b->len ? a->len : b->len;
  bi_reserve(out, n + 1);
  uint64_t carry = 0;
  for (size_t i = 0; i < n; i++) {
    uint64_t av = i < a->len ? a->limbs[i] : 0;
    uint64_t bv = i < b->len ? b->limbs[i] : 0;
    uint64_t sum = av + bv + carry;
    if (sum >= LIMB_BASE) {
      out->limbs[i] = (uint32_t)(sum - LIMB_BASE);
      carry = 1;
    } else {
      out->limbs[i] = (uint32_t)sum;
      carry = 0;
    }
  }
  if (carry) {
    out->limbs[n++] = (uint32_t)carry;
  }
  out->len = n;
  bi_trim(out);
}

/* Assumes a >= b. */
static void bi_sub(BigInt *out, const BigInt *a, const BigInt *b) {
  bi_reserve(out, a->len);
  int64_t borrow = 0;
  for (size_t i = 0; i < a->len; i++) {
    int64_t av = (int64_t)a->limbs[i];
    int64_t bv = i < b->len ? (int64_t)b->limbs[i] : 0;
    int64_t diff = av - bv - borrow;
    if (diff < 0) {
      diff += LIMB_BASE;
      borrow = 1;
    } else {
      borrow = 0;
    }
    out->limbs[i] = (uint32_t)diff;
  }
  out->len = a->len;
  bi_trim(out);
}

static void bi_mul_u64(BigInt *out, const BigInt *a, uint64_t m) {
  if (a->len == 0 || m == 0) {
    out->len = 0;
    return;
  }
  bi_reserve(out, a->len + 2);
  uint64_t carry = 0;
  for (size_t i = 0; i < a->len; i++) {
    uint64_t prod = (uint64_t)a->limbs[i] * m + carry;
    out->limbs[i] = (uint32_t)(prod % LIMB_BASE);
    carry = prod / LIMB_BASE;
  }
  size_t n = a->len;
  while (carry > 0) {
    out->limbs[n++] = (uint32_t)(carry % LIMB_BASE);
    carry /= LIMB_BASE;
  }
  out->len = n;
  bi_trim(out);
}

static void bi_div_u64(BigInt *out, const BigInt *a, uint64_t d) {
  bi_reserve(out, a->len);
  uint64_t rem = 0;
  for (size_t idx = a->len; idx > 0; idx--) {
    size_t i = idx - 1;
    uint64_t cur = rem * LIMB_BASE + a->limbs[i];
    out->limbs[i] = (uint32_t)(cur / d);
    rem = cur % d;
  }
  out->len = a->len;
  bi_trim(out);
}

static void bi_mul(BigInt *out, const BigInt *a, const BigInt *b) {
  if (a->len == 0 || b->len == 0) {
    out->len = 0;
    return;
  }
  size_t n = a->len + b->len;
  uint64_t *acc = (uint64_t *)calloc(n, sizeof(uint64_t));
  if (!acc) {
    abort();
  }
  for (size_t i = 0; i < a->len; i++) {
    uint64_t av = a->limbs[i];
    uint64_t carry = 0;
    for (size_t j = 0; j < b->len; j++) {
      uint64_t cur = acc[i + j] + av * (uint64_t)b->limbs[j] + carry;
      acc[i + j] = cur % LIMB_BASE;
      carry = cur / LIMB_BASE;
    }
    size_t k = i + b->len;
    while (carry > 0) {
      uint64_t cur = acc[k] + carry;
      acc[k] = cur % LIMB_BASE;
      carry = cur / LIMB_BASE;
      k++;
    }
  }
  bi_reserve(out, n);
  for (size_t i = 0; i < n; i++) {
    out->limbs[i] = (uint32_t)acc[i];
  }
  out->len = n;
  bi_trim(out);
  free(acc);
}

/* Exact fast doubling returning (F(k), F(k + 1)). */
static void fib_pair(uint32_t k, BigInt *f0, BigInt *f1) {
  if (k == 0) {
    bi_set_u64(f0, 0);
    bi_set_u64(f1, 1);
    return;
  }
  BigInt a, b, two_b, diff, c, a2, b2, d, cd;
  bi_init(&a, 8);
  bi_init(&b, 8);
  bi_init(&two_b, 8);
  bi_init(&diff, 8);
  bi_init(&c, 16);
  bi_init(&a2, 16);
  bi_init(&b2, 16);
  bi_init(&d, 16);
  bi_init(&cd, 16);

  fib_pair(k / 2, &a, &b);
  bi_mul_u64(&two_b, &b, 2);
  bi_sub(&diff, &two_b, &a);
  bi_mul(&c, &a, &diff);
  bi_mul(&a2, &a, &a);
  bi_mul(&b2, &b, &b);
  bi_add(&d, &a2, &b2);

  if ((k & 1u) == 0) {
    bi_copy(f0, &c);
    bi_copy(f1, &d);
  } else {
    bi_add(&cd, &c, &d);
    bi_copy(f0, &d);
    bi_copy(f1, &cd);
  }

  bi_free(&a);
  bi_free(&b);
  bi_free(&two_b);
  bi_free(&diff);
  bi_free(&c);
  bi_free(&a2);
  bi_free(&b2);
  bi_free(&d);
  bi_free(&cd);
}

static void factorial_sum_scaled(uint64_t scale, BigInt *out) {
  BigInt fac, fsum, tmp;
  bi_init(&fac, 8);
  bi_init(&fsum, 8);
  bi_init(&tmp, 8);
  bi_set_u64(&fac, 1);
  bi_set_u64(&fsum, 0);

  for (uint64_t k = 1; k <= FAC_MAX; k++) {
    bi_mul_u64(&tmp, &fac, k);
    bi_copy(&fac, &tmp);
    bi_add(&tmp, &fsum, &fac);
    bi_copy(&fsum, &tmp);
  }
  bi_mul_u64(out, &fsum, scale);

  bi_free(&fac);
  bi_free(&fsum);
  bi_free(&tmp);
}

static void exact_binom(uint64_t n, uint64_t k, BigInt *out) {
  BigInt cur, tmp;
  bi_init(&cur, 8);
  bi_init(&tmp, 8);
  bi_set_u64(&cur, 1);

  for (uint64_t i = 0; i < k; i++) {
    bi_mul_u64(&tmp, &cur, n - i);
    bi_div_u64(&cur, &tmp, i + 1);
  }
  bi_copy(out, &cur);

  bi_free(&cur);
  bi_free(&tmp);
}

static char *bi_to_dec(const BigInt *x, size_t *out_len) {
  if (x->len == 0) {
    char *s = (char *)malloc(2);
    if (!s) {
      abort();
    }
    s[0] = '0';
    s[1] = '\0';
    *out_len = 1;
    return s;
  }
  size_t cap = x->len * 9 + 2;
  char *buf = (char *)malloc(cap);
  if (!buf) {
    abort();
  }
  size_t pos = (size_t)snprintf(buf, cap, "%u", x->limbs[x->len - 1]);
  for (size_t idx = x->len - 1; idx > 0; idx--) {
    pos += (size_t)snprintf(buf + pos, cap - pos, "%09u", x->limbs[idx - 1]);
  }
  *out_len = pos;
  return buf;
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

  BigInt total, f0, f1, two_f1, lucas, prod, fsum, binom, fb_prod, term, next;
  bi_init(&total, 24);
  bi_init(&f0, 12);
  bi_init(&f1, 12);
  bi_init(&two_f1, 12);
  bi_init(&lucas, 12);
  bi_init(&prod, 24);
  bi_init(&fsum, 12);
  bi_init(&binom, 8);
  bi_init(&fb_prod, 16);
  bi_init(&term, 24);
  bi_init(&next, 24);
  bi_set_u64(&total, 0);

  for (int s = 0; s < n; s++) {
    uint32_t m = 320u + (uint32_t)(s % 16);
    fib_pair(m, &f0, &f1);
    bi_mul_u64(&two_f1, &f1, 2);
    bi_sub(&lucas, &two_f1, &f0);
    bi_mul(&prod, &f0, &lucas);

    factorial_sum_scaled(1u + (uint64_t)(s % 7), &fsum);
    exact_binom(68u + (uint64_t)(s % 9), BINOM_K, &binom);
    bi_mul(&fb_prod, &fsum, &binom);
    bi_add(&term, &prod, &fb_prod);
    bi_add(&next, &total, &term);
    bi_copy(&total, &next);
  }

  size_t digits = 0;
  char *dec = bi_to_dec(&total, &digits);
  printf("steps=%d digits=%zu total=%s\n", n, digits, dec);

  free(dec);
  bi_free(&total);
  bi_free(&f0);
  bi_free(&f1);
  bi_free(&two_f1);
  bi_free(&lucas);
  bi_free(&prod);
  bi_free(&fsum);
  bi_free(&binom);
  bi_free(&fb_prod);
  bi_free(&term);
  bi_free(&next);
  return 0;
}
