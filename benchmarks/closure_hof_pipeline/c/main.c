/*
 * closure_hof_pipeline - Higher-order function & closure-capturing transform,
 * filter, and fold pipeline using function pointers + explicit void* env structs (C11 baseline).
 * Usage: closure_hof_pipeline [N] (default N = 16384)
 */
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 16384,
    MAX_N = 2000000,
    PIPELINE_ROUNDS = 3,
    LCG_MUL = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 0x7FFFFFFF,
    INPUT_SEED = 271828182,
    INPUT_SPAN = 1001,
    INPUT_BIAS = 500,
    VAL_MOD = 1000003,
    AFFINE1_MUL_BASE = 3,
    AFFINE1_MUL_STEP = 2,
    AFFINE1_ADD_BASE = 17,
    AFFINE1_ADD_STEP = 11,
    AFFINE2_MUL_BASE = 5,
    AFFINE2_MUL_STEP = 4,
    AFFINE2_ADD_BASE = 29,
    AFFINE2_ADD_STEP = 7,
    FILTER_MOD = 17,
    FILTER_THRESH_BASE = 6,
    FOLD_SALT_BASE = 13,
    FOLD_SALT_STEP = 5
};

static const uint32_t FNV1A_OFFSET_32 = UINT32_C(0x811C9DC5);
static const uint32_t FNV1A_PRIME_32 = UINT32_C(0x01000193);

typedef struct {
    int64_t (*call)(const void *env, int64_t x);
    const void *env;
} UnaryClosure;

typedef struct {
    bool (*call)(const void *env, int64_t x);
    const void *env;
} PredClosure;

typedef struct {
    int64_t (*call)(const void *env, int64_t acc, int64_t x);
    const void *env;
} FoldClosure;

typedef struct {
    int64_t a;
    int64_t b;
} AffineEnv;

typedef struct {
    UnaryClosure f;
    UnaryClosure g;
} ComposeEnv;

typedef struct {
    int64_t thresh;
} ThreshEnv;

typedef struct {
    int64_t salt;
} SaltEnv;

static int64_t next_rng(int64_t *state) {
    *state = (*state * (int64_t)LCG_MUL + (int64_t)LCG_INC) & (int64_t)LCG_MASK;
    return *state;
}

static int64_t wrap_val(int64_t v) {
    int64_t r = v % (int64_t)VAL_MOD;
    if (r < 0) {
        r += (int64_t)VAL_MOD;
    }
    return r;
}

static int64_t euclid_mod(int64_t v, int64_t m) {
    int64_t r = v % m;
    if (r < 0) {
        r += m;
    }
    return r;
}

static uint32_t fnv1a_step(uint32_t h, int64_t v) {
    return (h ^ (uint32_t)(v & 0xFF)) * FNV1A_PRIME_32;
}

static int64_t affine_call(const void *env, int64_t x) {
    const AffineEnv *e = (const AffineEnv *)env;
    return wrap_val(e->a * x + e->b);
}

static int64_t compose_call(const void *env, int64_t x) {
    const ComposeEnv *e = (const ComposeEnv *)env;
    return e->f.call(e->f.env, e->g.call(e->g.env, x));
}

static bool thresh_call(const void *env, int64_t x) {
    const ThreshEnv *e = (const ThreshEnv *)env;
    return euclid_mod(x, FILTER_MOD) >= e->thresh;
}

static int64_t sum_fold_call(const void *env, int64_t acc, int64_t x) {
    (void)env;
    return wrap_val(acc + x);
}

static int64_t fnv_fold_call(const void *env, int64_t acc, int64_t x) {
    const SaltEnv *e = (const SaltEnv *)env;
    return (int64_t)fnv1a_step((uint32_t)acc, x + e->salt);
}

static void build_inputs(int64_t *xs, int64_t n) {
    int64_t rng = INPUT_SEED;
    for (int64_t i = 0; i < n; ++i) {
        int64_t s1 = next_rng(&rng);
        xs[i] = (s1 % INPUT_SPAN) - INPUT_BIAS;
    }
}

static void map_vec(const int64_t *src, int64_t *dst, int64_t n, UnaryClosure f) {
    for (int64_t i = 0; i < n; ++i) {
        dst[i] = f.call(f.env, src[i]);
    }
}

static int64_t filter_vec(const int64_t *src, int64_t *dst, int64_t n, PredClosure pred) {
    int64_t k = 0;
    for (int64_t i = 0; i < n; ++i) {
        if (pred.call(pred.env, src[i])) {
            dst[k++] = src[i];
        }
    }
    return k;
}

static int64_t fold_vec(const int64_t *src, int64_t n, int64_t init, FoldClosure step) {
    int64_t acc = init;
    for (int64_t i = 0; i < n; ++i) {
        acc = step.call(step.env, acc, src[i]);
    }
    return acc;
}

int main(int argc, char **argv) {
    int64_t n = DEFAULT_N;
    if (argc > 1) {
        long long parsed = strtoll(argv[1], NULL, 10);
        if (parsed < 0) {
            parsed = 0;
        }
        if (parsed > MAX_N) {
            parsed = MAX_N;
        }
        n = (int64_t)parsed;
    }

    size_t alloc_n = (n > 0) ? (size_t)n : 1;
    int64_t *inputs = (int64_t *)malloc(alloc_n * sizeof(int64_t));
    int64_t *mapped = (int64_t *)malloc(alloc_n * sizeof(int64_t));
    int64_t *kept = (int64_t *)malloc(alloc_n * sizeof(int64_t));
    if (!inputs || !mapped || !kept) {
        free(inputs);
        free(mapped);
        free(kept);
        return 1;
    }

    build_inputs(inputs, n);

    int64_t kept_tot = 0;
    int64_t sum_tot = 0;
    uint32_t chk = FNV1A_OFFSET_32;

    for (int64_t r = 0; r < PIPELINE_ROUNDS; ++r) {
        AffineEnv env1 = {
            AFFINE1_MUL_BASE + r * AFFINE1_MUL_STEP,
            AFFINE1_ADD_BASE + r * AFFINE1_ADD_STEP
        };
        AffineEnv env2 = {
            AFFINE2_MUL_BASE + r * AFFINE2_MUL_STEP,
            AFFINE2_ADD_BASE + r * AFFINE2_ADD_STEP
        };
        ComposeEnv comp_env = {
            { affine_call, &env2 },
            { affine_call, &env1 }
        };
        UnaryClosure xf = { compose_call, &comp_env };
        map_vec(inputs, mapped, n, xf);

        ThreshEnv t_env = { FILTER_THRESH_BASE + r };
        PredClosure pred = { thresh_call, &t_env };
        int64_t klen = filter_vec(mapped, kept, n, pred);

        FoldClosure sum_step = { sum_fold_call, NULL };
        int64_t r_sum = fold_vec(kept, klen, 0, sum_step);

        SaltEnv s_env = { FOLD_SALT_BASE + r * FOLD_SALT_STEP };
        FoldClosure fnv_step = { fnv_fold_call, &s_env };
        chk = (uint32_t)fold_vec(kept, klen, (int64_t)chk, fnv_step);

        kept_tot += klen;
        sum_tot = wrap_val(sum_tot + r_sum);
    }

    printf(
        "elems=%" PRId64 " rounds=%d kept=%" PRId64 " sum=%" PRId64 " chk=%08" PRIx32 "\n",
        n, PIPELINE_ROUNDS, kept_tot, sum_tot, chk
    );

    free(inputs);
    free(mapped);
    free(kept);
    return 0;
}
