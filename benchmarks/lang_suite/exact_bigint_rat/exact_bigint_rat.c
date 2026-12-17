#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BIG_BASE 1000000000ULL
#define MAX_LIMBS 16

static const int64_t DEFAULT_N = 1024;
static const int64_t CF_STEPS = 40;
static const uint64_t DIGEST_MOD = 1000000007ULL;

struct BigUint {
    uint32_t limbs[MAX_LIMBS];
    int len;
};

struct Mat2 {
    struct BigUint a, b, c, d;
};

static struct BigUint big_from_u64(uint64_t v) {
    struct BigUint r;
    memset(&r, 0, sizeof(r));
    if (v == 0) {
        r.len = 1;
        return r;
    }
    while (v > 0 && r.len < MAX_LIMBS) {
        r.limbs[r.len++] = (uint32_t)(v % BIG_BASE);
        v /= BIG_BASE;
    }
    return r;
}

static struct BigUint big_add(const struct BigUint *x, const struct BigUint *y) {
    struct BigUint r;
    memset(&r, 0, sizeof(r));
    int n = x->len > y->len ? x->len : y->len;
    uint64_t carry = 0;
    for (int i = 0; i < n || carry; i++) {
        uint64_t s = carry;
        if (i < x->len) s += x->limbs[i];
        if (i < y->len) s += y->limbs[i];
        r.limbs[i] = (uint32_t)(s % BIG_BASE);
        carry = s / BIG_BASE;
        r.len = i + 1;
    }
    if (r.len == 0) r.len = 1;
    return r;
}

static struct BigUint big_mul(const struct BigUint *x, const struct BigUint *y) {
    struct BigUint r;
    memset(&r, 0, sizeof(r));
    for (int i = 0; i < x->len; i++) {
        uint64_t carry = 0;
        for (int j = 0; j < y->len || carry; j++) {
            int k = i + j;
            uint64_t cur = (uint64_t)r.limbs[k] + carry;
            if (j < y->len) {
                cur += (uint64_t)x->limbs[i] * (uint64_t)y->limbs[j];
            }
            r.limbs[k] = (uint32_t)(cur % BIG_BASE);
            carry = cur / BIG_BASE;
            if (k + 1 > r.len) r.len = k + 1;
        }
    }
    while (r.len > 1 && r.limbs[r.len - 1] == 0) {
        r.len--;
    }
    return r;
}

static uint64_t big_mod(const struct BigUint *x, uint64_t m) {
    uint64_t rem = 0;
    for (int i = x->len - 1; i >= 0; i--) {
        rem = (rem * BIG_BASE + x->limbs[i]) % m;
    }
    return rem;
}

static struct Mat2 mat2_mul(const struct Mat2 *x, const struct Mat2 *y) {
    struct Mat2 r;
    struct BigUint t1 = big_mul(&x->a, &y->a);
    struct BigUint t2 = big_mul(&x->b, &y->c);
    r.a = big_add(&t1, &t2);
    t1 = big_mul(&x->a, &y->b);
    t2 = big_mul(&x->b, &y->d);
    r.b = big_add(&t1, &t2);
    t1 = big_mul(&x->c, &y->a);
    t2 = big_mul(&x->d, &y->c);
    r.c = big_add(&t1, &t2);
    t1 = big_mul(&x->c, &y->b);
    t2 = big_mul(&x->d, &y->d);
    r.d = big_add(&t1, &t2);
    return r;
}

static uint64_t gcd_u64(uint64_t a, uint64_t b) {
    while (b != 0) {
        uint64_t t = a % b;
        a = b;
        b = t;
    }
    return a == 0 ? 1 : a;
}

struct Rat {
    uint64_t num;
    uint64_t den;
};

static struct Rat rat_norm(uint64_t n, uint64_t d) {
    uint64_t g = gcd_u64(n, d);
    struct Rat r = { n / g, d / g };
    return r;
}

static struct Rat rat_add(struct Rat a, struct Rat b) {
    return rat_norm(a.num * b.den + b.num * a.den, a.den * b.den);
}

static struct Rat rat_mul(struct Rat a, struct Rat b) {
    return rat_norm(a.num * b.num, a.den * b.den);
}

static uint64_t cf_convergent_digest(int64_t seed) {
    struct Mat2 m;
    m.a = big_from_u64(1);
    m.b = big_from_u64(0);
    m.c = big_from_u64(0);
    m.d = big_from_u64(1);
    for (int64_t k = 0; k < CF_STEPS; k++) {
        uint64_t ak = (uint64_t)(1 + ((k + seed) % 7));
        struct Mat2 step;
        step.a = big_from_u64(ak);
        step.b = big_from_u64(1);
        step.c = big_from_u64(1);
        step.d = big_from_u64(0);
        m = mat2_mul(&m, &step);
    }
    struct BigUint p2 = big_mul(&m.a, &m.a);
    struct BigUint q2 = big_mul(&m.c, &m.c);
    struct BigUint prod = big_add(&p2, &q2);
    uint64_t pm = big_mod(&m.a, DIGEST_MOD);
    uint64_t qm = big_mod(&m.c, DIGEST_MOD);
    uint64_t prm = big_mod(&prod, DIGEST_MOD);
    return (pm + qm * 3 + prm * 7) % DIGEST_MOD;
}

static uint64_t rat_step_bonus(int64_t seed) {
    struct Rat r0 = rat_add(rat_norm(1, 1), rat_norm(1, 2));
    struct Rat r1 = rat_add(r0, rat_norm(1, 3));
    struct Rat r2 = rat_add(rat_mul(r1, rat_norm(3, 4)), rat_norm(1, 5));
    return (r2.num > r2.den && (seed % 2 == 0)) ? 19ULL : 11ULL;
}

static uint64_t bench_exact_bigint_rat(int64_t n) {
    uint64_t acc = 0;
    for (int64_t i = 0; i < n; i++) {
        uint64_t d = cf_convergent_digest(i);
        uint64_t b = rat_step_bonus(i);
        acc = (acc * 31ULL + d + b) % DIGEST_MOD;
    }
    return acc;
}

int main(int argc, char **argv) {
    int64_t n = (argc > 1) ? strtoll(argv[1], NULL, 10) : DEFAULT_N;
    if (n < 1) {
        n = 1;
    }
    printf("%llu\n", (unsigned long long)bench_exact_bigint_rat(n));
    return 0;
}
