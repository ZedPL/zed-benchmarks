#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static const int64_t DEFAULT_N = 16384;
static const int64_t VAL_MOD = 1000003LL;

struct AffineEnv {
    int64_t a;
    int64_t b;
};

static int64_t floor_mod(int64_t a, int64_t m) {
    int64_t r = a % m;
    return r < 0 ? r + m : r;
}

static int64_t apply_affine(int64_t x, const struct AffineEnv *env) {
    return floor_mod(env->a * x + env->b, VAL_MOD);
}

static int64_t run_round(
    int64_t n,
    int64_t a1,
    int64_t b1,
    int64_t a2,
    int64_t b2,
    int64_t thresh
) {
    struct AffineEnv e1 = { a1, b1 };
    struct AffineEnv e2 = { a2, b2 };

    int64_t *stage1 = (int64_t *)malloc((size_t)n * sizeof(*stage1));
    int64_t *stage2 = (int64_t *)malloc((size_t)n * sizeof(*stage2));
    if (!stage1 || !stage2) {
        free(stage1);
        free(stage2);
        return 0;
    }

    int64_t len1 = 0;
    for (int64_t x = 0; x < n; x++) {
        if (floor_mod(x * 7 + 3, 5) != 0) {
            stage1[len1++] = x;
        }
    }

    int64_t len2 = 0;
    for (int64_t i = 0; i < len1; i++) {
        int64_t y = apply_affine(apply_affine(stage1[i], &e1), &e2);
        if ((y % 10) >= thresh) {
            stage2[len2++] = y;
        }
    }

    int64_t acc = 0;
    for (int64_t i = 0; i < len2; i++) {
        acc = floor_mod(acc * 31 + stage2[i], VAL_MOD);
    }

    free(stage1);
    free(stage2);
    return acc;
}

static int64_t bench_closure_pipeline(int64_t n) {
    int64_t r0 = run_round(n, 3, 17, 5, 29, 3);
    int64_t r1 = run_round(n, 5, 28, 9, 36, 4);
    int64_t r2 = run_round(n, 7, 39, 13, 43, 5);
    return floor_mod(r0 + r1 * 3 + r2 * 7, VAL_MOD);
}

int main(int argc, char **argv) {
    int64_t n = (argc > 1) ? strtoll(argv[1], NULL, 10) : DEFAULT_N;
    if (n < 1) {
        n = 1;
    }
    printf("%lld\n", (long long)bench_closure_pipeline(n));
    return 0;
}
