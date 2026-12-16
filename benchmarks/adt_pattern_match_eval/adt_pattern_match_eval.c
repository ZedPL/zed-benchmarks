/*
 * adt_pattern_match_eval - Arena-encoded tagged AST simplifier and evaluator (C baseline).
 * Usage: adt_pattern_match_eval [N] (default N = 4096)
 */
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 4096,
    MAX_N = 1000000,
    EVAL_PASSES = 4,
    SEED_LEAVES = 4,
    LCG_MUL = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 0x7FFFFFFF,
    ARENA_SEED = 135792468,
    VAL_MOD = 1000003,
    CONST_SPAN = 41,
    CONST_BIAS = 20,
    VAR_SLOT_MASK = 3,
    TAG_PCT_MOD = 100,
    TAG_CONST_LIM = 15,
    TAG_VAR_LIM = 25,
    TAG_NEG_LIM = 35,
    TAG_ADD_LIM = 50,
    TAG_SUB_LIM = 63,
    TAG_MUL_LIM = 75,
    TAG_DIV_LIM = 85,
    TAG_IFGT_LIM = 93,
    DIV_ZERO_FALLBACK = 7,
    ENV1_BIAS = 2,
    ENV2_MUL = 3,
    ENV2_BIAS = 5,
    ENV3_MUL = 7,
    ENV3_BIAS = 11
};

static const uint32_t FNV1A_OFFSET_32 = UINT32_C(0x811C9DC5);
static const uint32_t FNV1A_PRIME_32 = UINT32_C(0x01000193);

typedef enum {
    EXPR_CONST = 0,
    EXPR_VAR = 1,
    EXPR_NEG = 2,
    EXPR_ADD = 3,
    EXPR_SUB = 4,
    EXPR_MUL = 5,
    EXPR_DIV = 6,
    EXPR_IFGT = 7,
    EXPR_LET = 8
} ExprTag;

typedef struct {
    ExprTag tag;
    int64_t a;
    int64_t b;
    int64_t c;
} ExprNode;

static int64_t next_rng(int64_t *state) {
    *state = (*state * (int64_t)LCG_MUL + (int64_t)LCG_INC) & (int64_t)LCG_MASK;
    return *state;
}

static int64_t euclid_div(int64_t lhs, int64_t rhs) {
    int64_t q = lhs / rhs;
    int64_t r = lhs % rhs;
    if (r < 0) {
        q += (rhs > 0) ? -1 : 1;
    }
    return q;
}

static int64_t wrap_val(int64_t v) {
    int64_t r = v % (int64_t)VAL_MOD;
    if (r < 0) {
        r += (int64_t)VAL_MOD;
    }
    return r;
}

static int64_t safe_div(int64_t lhs, int64_t rhs) {
    if (rhs == 0) {
        return (int64_t)DIV_ZERO_FALLBACK;
    }
    return euclid_div(lhs, rhs);
}

static uint32_t fnv1a_step(uint32_t h, int64_t v) {
    return (h ^ (uint32_t)(v & 0xFF)) * FNV1A_PRIME_32;
}

static ExprNode make_node(ExprTag tag, int64_t a, int64_t b, int64_t c) {
    ExprNode node;
    node.tag = tag;
    node.a = a;
    node.b = b;
    node.c = c;
    return node;
}

static void build_arena(ExprNode *nodes, int64_t n) {
    int64_t rng = ARENA_SEED;
    for (int64_t i = 0; i < n; ++i) {
        if (i < SEED_LEAVES) {
            int64_t s1 = next_rng(&rng);
            nodes[i] = make_node(EXPR_CONST, (s1 % CONST_SPAN) - CONST_BIAS, 0, 0);
            continue;
        }
        int64_t tag_r = next_rng(&rng) % TAG_PCT_MOD;
        int64_t s2 = next_rng(&rng);
        if (tag_r < TAG_CONST_LIM) {
            nodes[i] = make_node(EXPR_CONST, (s2 % CONST_SPAN) - CONST_BIAS, 0, 0);
        } else if (tag_r < TAG_VAR_LIM) {
            nodes[i] = make_node(EXPR_VAR, s2 & VAR_SLOT_MASK, 0, 0);
        } else if (tag_r < TAG_NEG_LIM) {
            nodes[i] = make_node(EXPR_NEG, s2 % i, 0, 0);
        } else if (tag_r < TAG_ADD_LIM) {
            int64_t s3 = next_rng(&rng);
            nodes[i] = make_node(EXPR_ADD, s2 % i, s3 % i, 0);
        } else if (tag_r < TAG_SUB_LIM) {
            int64_t s3 = next_rng(&rng);
            nodes[i] = make_node(EXPR_SUB, s2 % i, s3 % i, 0);
        } else if (tag_r < TAG_MUL_LIM) {
            int64_t s3 = next_rng(&rng);
            nodes[i] = make_node(EXPR_MUL, s2 % i, s3 % i, 0);
        } else if (tag_r < TAG_DIV_LIM) {
            int64_t s3 = next_rng(&rng);
            nodes[i] = make_node(EXPR_DIV, s2 % i, s3 % i, 0);
        } else if (tag_r < TAG_IFGT_LIM) {
            int64_t s3 = next_rng(&rng);
            int64_t s4 = next_rng(&rng);
            nodes[i] = make_node(EXPR_IFGT, s2 % i, s3 % i, s4 % i);
        } else {
            int64_t s3 = next_rng(&rng);
            int64_t s4 = next_rng(&rng);
            nodes[i] = make_node(EXPR_LET, s2 & VAR_SLOT_MASK, s3 % i, s4 % i);
        }
    }
}

static int64_t simplify_arena(const ExprNode *src, ExprNode *dst, int64_t n) {
    int64_t simplified = 0;
    for (int64_t i = 0; i < n; ++i) {
        ExprNode node = src[i];
        switch (node.tag) {
            case EXPR_CONST:
            case EXPR_VAR:
            case EXPR_LET:
                dst[i] = node;
                break;
            case EXPR_NEG: {
                ExprNode na = dst[node.a];
                if (na.tag == EXPR_CONST) {
                    dst[i] = make_node(EXPR_CONST, wrap_val(-na.a), 0, 0);
                    simplified += 1;
                } else {
                    dst[i] = node;
                }
                break;
            }
            case EXPR_ADD: {
                ExprNode na = dst[node.a];
                ExprNode nb = dst[node.b];
                if (na.tag == EXPR_CONST && nb.tag == EXPR_CONST) {
                    dst[i] = make_node(EXPR_CONST, wrap_val(na.a + nb.a), 0, 0);
                    simplified += 1;
                } else if (nb.tag == EXPR_CONST && nb.a == 0) {
                    dst[i] = na;
                    simplified += 1;
                } else if (na.tag == EXPR_CONST && na.a == 0) {
                    dst[i] = nb;
                    simplified += 1;
                } else {
                    dst[i] = node;
                }
                break;
            }
            case EXPR_SUB: {
                ExprNode na = dst[node.a];
                ExprNode nb = dst[node.b];
                if (na.tag == EXPR_CONST && nb.tag == EXPR_CONST) {
                    dst[i] = make_node(EXPR_CONST, wrap_val(na.a - nb.a), 0, 0);
                    simplified += 1;
                } else if (nb.tag == EXPR_CONST && nb.a == 0) {
                    dst[i] = na;
                    simplified += 1;
                } else {
                    dst[i] = node;
                }
                break;
            }
            case EXPR_MUL: {
                ExprNode na = dst[node.a];
                ExprNode nb = dst[node.b];
                if (na.tag == EXPR_CONST && nb.tag == EXPR_CONST) {
                    dst[i] = make_node(EXPR_CONST, wrap_val(na.a * nb.a), 0, 0);
                    simplified += 1;
                } else if ((na.tag == EXPR_CONST && na.a == 0) ||
                           (nb.tag == EXPR_CONST && nb.a == 0)) {
                    dst[i] = make_node(EXPR_CONST, 0, 0, 0);
                    simplified += 1;
                } else if (nb.tag == EXPR_CONST && nb.a == 1) {
                    dst[i] = na;
                    simplified += 1;
                } else if (na.tag == EXPR_CONST && na.a == 1) {
                    dst[i] = nb;
                    simplified += 1;
                } else {
                    dst[i] = node;
                }
                break;
            }
            case EXPR_DIV: {
                ExprNode na = dst[node.a];
                ExprNode nb = dst[node.b];
                if (na.tag == EXPR_CONST && nb.tag == EXPR_CONST) {
                    dst[i] = make_node(EXPR_CONST, wrap_val(safe_div(na.a, nb.a)), 0, 0);
                    simplified += 1;
                } else if (nb.tag == EXPR_CONST && nb.a == 1) {
                    dst[i] = na;
                    simplified += 1;
                } else {
                    dst[i] = node;
                }
                break;
            }
            case EXPR_IFGT: {
                ExprNode nc = dst[node.a];
                if (nc.tag == EXPR_CONST) {
                    dst[i] = (nc.a > 0) ? dst[node.b] : dst[node.c];
                    simplified += 1;
                } else {
                    dst[i] = node;
                }
                break;
            }
        }
    }
    return simplified;
}

static int64_t eval_arena(
    const ExprNode *nodes,
    int64_t *vals,
    int64_t n,
    int64_t pass_idx,
    int64_t *guards_out,
    uint32_t *chk_io
) {
    int64_t env[4] = {
        pass_idx + 1,
        -(pass_idx + ENV1_BIAS),
        pass_idx * ENV2_MUL + ENV2_BIAS,
        pass_idx * ENV3_MUL - ENV3_BIAS
    };
    int64_t guards = 0;
    uint32_t chk = *chk_io;

    for (int64_t i = 0; i < n; ++i) {
        ExprNode node = nodes[i];
        int64_t v = 0;
        switch (node.tag) {
            case EXPR_CONST:
                v = wrap_val(node.a);
                break;
            case EXPR_VAR:
                v = wrap_val(env[node.a & VAR_SLOT_MASK]);
                break;
            case EXPR_NEG:
                v = wrap_val(-vals[node.a]);
                break;
            case EXPR_ADD:
                v = wrap_val(vals[node.a] + vals[node.b]);
                break;
            case EXPR_SUB:
                v = wrap_val(vals[node.a] - vals[node.b]);
                break;
            case EXPR_MUL:
                v = wrap_val(vals[node.a] * vals[node.b]);
                break;
            case EXPR_DIV: {
                int64_t lv = vals[node.a];
                int64_t rv = vals[node.b];
                if (rv == 0) {
                    guards += 1;
                }
                v = wrap_val(safe_div(lv, rv));
                break;
            }
            case EXPR_IFGT:
                v = (vals[node.a] > 0) ? vals[node.b] : vals[node.c];
                break;
            case EXPR_LET: {
                int64_t nv = vals[node.b];
                int64_t bv = vals[node.c];
                env[node.a & VAR_SLOT_MASK] = nv;
                v = wrap_val(bv + nv);
                break;
            }
        }
        vals[i] = v;
        chk = fnv1a_step(chk, v);
    }

    *guards_out = guards;
    *chk_io = chk;
    return (n > 0) ? vals[n - 1] : 0;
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
    ExprNode *buf_a = (ExprNode *)malloc(alloc_n * sizeof(ExprNode));
    ExprNode *buf_b = (ExprNode *)malloc(alloc_n * sizeof(ExprNode));
    int64_t *vals = (int64_t *)malloc(alloc_n * sizeof(int64_t));
    if (!buf_a || !buf_b || !vals) {
        free(buf_a);
        free(buf_b);
        free(vals);
        return 1;
    }

    build_arena(buf_a, n);

    ExprNode *cur = buf_a;
    ExprNode *nxt = buf_b;
    int64_t tot_simp = 0;
    int64_t tot_guards = 0;
    int64_t root_sum = 0;
    uint32_t chk = FNV1A_OFFSET_32;

    for (int64_t p = 0; p < EVAL_PASSES; ++p) {
        tot_simp += simplify_arena(cur, nxt, n);
        int64_t guards = 0;
        int64_t root_v = eval_arena(nxt, vals, n, p, &guards, &chk);
        tot_guards += guards;
        root_sum = wrap_val(root_sum + root_v);
        ExprNode *tmp = cur;
        cur = nxt;
        nxt = tmp;
    }

    printf(
        "nodes=%" PRId64 " passes=%d simplified=%" PRId64
        " div_guards=%" PRId64 " root_sum=%" PRId64 " chk=%08" PRIx32 "\n",
        n, EVAL_PASSES, tot_simp, tot_guards, root_sum, chk
    );

    free(buf_a);
    free(buf_b);
    free(vals);
    return 0;
}
