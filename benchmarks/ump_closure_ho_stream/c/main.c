/*
 * ump_closure_ho_stream - Higher-Order Non-Escaping Closures C11 baseline.
 *
 * Idiomatic modular C baseline: explicit ClosureEnv structs paired with
 * function pointers passed to apply_stream over a heap-allocated stream array.
 *
 * Usage: ump_closure_ho_stream [N] (default N = 16384)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 16384,
    MIN_N = 16,
    MAX_N = 1000000,
    GEN_MUL = 19,
    GEN_ADD = 7,
    GEN_MOD = 997,
    PASS1_SCALE = 3,
    PASS1_BIAS = 17,
    PASS1_MOD = 509,
    PASS2_SCALE = 5,
    PASS2_BIAS = 29,
    PASS2_MOD = 701,
    G_MUL = 2,
    G_ADD = 13
};

typedef struct {
    int64_t scale;
    int64_t bias;
    int64_t mod_v;
} ClosureEnv;

typedef int64_t (*TransformFn)(const ClosureEnv *, int64_t);

typedef struct {
    int64_t sum_v;
    int64_t xor_v;
} StreamResult;

static int64_t *make_stream(int64_t n) {
    int64_t *xs = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    if (!xs) {
        exit(1);
    }
    for (int64_t i = 0; i < n; ++i) {
        xs[i] = (i * GEN_MUL + GEN_ADD) % GEN_MOD + 1;
    }
    return xs;
}

static int64_t fn_scale_bias(const ClosureEnv *env, int64_t x) {
    return (x * env->scale + env->bias) % env->mod_v;
}

static int64_t fn_affine_mix(const ClosureEnv *env, int64_t y) {
    return y * G_MUL + G_ADD + (env->bias % env->mod_v);
}

static StreamResult apply_stream(const int64_t *xs, int64_t n,
                                 TransformFn f, const ClosureEnv *f_env,
                                 TransformFn g, const ClosureEnv *g_env) {
    StreamResult out = {0, 0};
    for (int64_t i = 0; i < n; ++i) {
        const int64_t y = g(g_env, f(f_env, xs[i]));
        out.sum_v += y;
        out.xor_v ^= (y + i);
    }
    return out;
}

static StreamResult run_ho_stage(const int64_t *xs, int64_t n,
                                 int64_t scale, int64_t bias, int64_t mod_v) {
    const ClosureEnv env = {scale, bias, mod_v};
    return apply_stream(xs, n, fn_scale_bias, &env, fn_affine_mix, &env);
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
    int64_t *xs = make_stream(n);
    const StreamResult r1 = run_ho_stage(xs, n, PASS1_SCALE, PASS1_BIAS, PASS1_MOD);
    const StreamResult r2 = run_ho_stage(xs, n, PASS2_SCALE, PASS2_BIAS, PASS2_MOD);
    free(xs);
    printf("n=%" PRId64 " sum=%" PRId64 " xor=%" PRId64 "\n",
           n, r1.sum_v + r2.sum_v, r1.xor_v ^ r2.xor_v);
    return 0;
}
