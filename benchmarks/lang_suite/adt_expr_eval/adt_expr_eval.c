#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum ExprTag {
    TAG_CONST = 0,
    TAG_VAR   = 1,
    TAG_NEG   = 2,
    TAG_ADD   = 3,
    TAG_SUB   = 4,
    TAG_MUL   = 5,
    TAG_DIV   = 6,
    TAG_IFGT  = 7,
};

struct ExprNode {
    enum ExprTag tag;
    int64_t a;
    int64_t b;
    int64_t c;
};

static const int64_t OP_WEIGHT[8] = { 1, 2, 3, 5, 7, 11, 13, 17 };
static const int64_t DEFAULT_N = 4096;
static const int64_t SEED_LEAVES = 4;
static const int64_t LCG_MUL = 1103515245LL;
static const int64_t LCG_INC = 12345LL;
static const int64_t LCG_MOD = 2147483648LL;
static const int64_t ARENA_SEED = 135792468LL;
static const int64_t VAL_MOD = 1000003LL;
static const int64_t FNV_OFFSET = 2166136261LL;
static const int64_t U32_MOD = 4294967296LL;

static int64_t floor_mod(int64_t a, int64_t m) {
    int64_t r = a % m;
    return r < 0 ? r + m : r;
}

static int64_t floor_div(int64_t a, int64_t b) {
    int64_t q = a / b;
    int64_t r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) {
        q -= 1;
    }
    return q;
}

static int64_t lcg_next(int64_t s) {
    return floor_mod(s * LCG_MUL + LCG_INC, LCG_MOD);
}

static struct ExprNode *build_arena(int64_t n) {
    struct ExprNode *nodes = (struct ExprNode *)malloc((size_t)n * sizeof(*nodes));
    if (!nodes) {
        return NULL;
    }
    int64_t s = ARENA_SEED;
    for (int64_t i = 0; i < n; i++) {
        int64_t s1 = lcg_next(s);
        int64_t s2 = lcg_next(s1);
        int64_t s3 = lcg_next(s2);
        int64_t s4 = lcg_next(s3);
        if (i < SEED_LEAVES) {
            nodes[i].tag = TAG_CONST;
            nodes[i].a = floor_mod(s1, 41) - 20;
            nodes[i].b = 0;
            nodes[i].c = 0;
        } else {
            enum ExprTag t = (enum ExprTag)floor_mod(s1, 8);
            int64_t a = 0;
            if (t == TAG_CONST) {
                a = floor_mod(s2, 41) - 20;
            } else if (t == TAG_VAR) {
                a = floor_mod(s2, 4);
            } else {
                a = floor_mod(s2, i);
            }
            nodes[i].tag = t;
            nodes[i].a = a;
            nodes[i].b = floor_mod(s3, i);
            nodes[i].c = floor_mod(s4, i);
        }
        s = s4;
    }
    return nodes;
}

static int64_t simplify_node(
    struct ExprNode nd,
    const int64_t *vals,
    int64_t vals_len,
    const int64_t env[4]
) {
    int64_t va = (nd.a >= 0 && nd.a < vals_len) ? vals[nd.a] : 0;
    int64_t vb = (nd.b >= 0 && nd.b < vals_len) ? vals[nd.b] : 0;
    int64_t vc = (nd.c >= 0 && nd.c < vals_len) ? vals[nd.c] : 0;
    int64_t raw = 0;
    switch (nd.tag) {
    case TAG_CONST:
        raw = nd.a;
        break;
    case TAG_VAR:
        raw = (nd.a >= 0 && nd.a < 4) ? env[nd.a] : 0;
        break;
    case TAG_NEG:
        raw = (va == 0) ? 0 : -va;
        break;
    case TAG_ADD:
        raw = (vb == 0) ? va : ((va == 0) ? vb : va + vb);
        break;
    case TAG_SUB:
        raw = (nd.a == nd.b) ? 0 : ((vb == 0) ? va : va - vb);
        break;
    case TAG_MUL:
        if (va == 0 || vb == 0) {
            raw = 0;
        } else if (vb == 1) {
            raw = va;
        } else if (va == 1) {
            raw = vb;
        } else {
            raw = va * vb;
        }
        break;
    case TAG_DIV:
        if (va == 0) {
            raw = 0;
        } else if (vb == 1) {
            raw = va;
        } else if (vb == 0) {
            raw = va;
        } else {
            raw = floor_div(va, vb);
        }
        break;
    case TAG_IFGT:
        raw = (va > vb) ? vc : vb;
        break;
    }
    return floor_mod(raw + OP_WEIGHT[nd.tag], VAL_MOD);
}

static int64_t eval_arena(const struct ExprNode *nodes, int64_t n, int64_t pass) {
    int64_t env[4] = { pass + 3, pass * 2 - 5, pass + 11, 7 - pass };
    int64_t *vals = (int64_t *)malloc((size_t)n * sizeof(*vals));
    if (!vals) {
        return 0;
    }
    int64_t h = FNV_OFFSET;
    for (int64_t i = 0; i < n; i++) {
        int64_t v = simplify_node(nodes[i], vals, i, env);
        vals[i] = v;
        h = floor_mod(h * 31 + floor_mod(v, 256), U32_MOD);
    }
    free(vals);
    return h;
}

static int64_t bench_adt_expr_eval(int64_t n) {
    struct ExprNode *nodes = build_arena(n);
    if (!nodes) {
        return 0;
    }
    int64_t h0 = eval_arena(nodes, n, 0);
    int64_t h1 = eval_arena(nodes, n, 1);
    free(nodes);
    return floor_mod(h0 * 131 + h1, U32_MOD);
}

int main(int argc, char **argv) {
    int64_t n = (argc > 1) ? strtoll(argv[1], NULL, 10) : DEFAULT_N;
    if (n < 1) {
        n = 1;
    }
    printf("%lld\n", (long long)bench_adt_expr_eval(n));
    return 0;
}
