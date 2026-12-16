/*
 * smt_cdcl_sat - Deterministic 3-SAT unit-propagation and backtracking solver batch (C11 baseline).
 * Usage: smt_cdcl_sat [N] (default N = 4096)
 */
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 4096,
    MAX_N = 200000,
    NVARS = 8,
    NCLAUSES = 18,
    CLAUSE_ARITY = 3,
    FAMILY_MOD = 3,
    FAMILY_PLANTED_SAT = 0,
    FAMILY_CHAIN_UNSAT = 1,
    CHAIN_LEN = 4,
    VAL_UNASSIGNED = 0,
    VAL_TRUE = 1,
    VAL_FALSE = -1,
    LCG_MUL = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 0x7FFFFFFF,
    INSTANCE_SEED_BASE = 42424242,
    INSTANCE_SEED_STRIDE = 1000003
};

static const uint32_t FNV1A_OFFSET_32 = UINT32_C(0x811C9DC5);
static const uint32_t FNV1A_PRIME_32 = UINT32_C(0x01000193);

static int64_t next_rng(int64_t *state) {
    *state = (*state * (int64_t)LCG_MUL + (int64_t)LCG_INC) & (int64_t)LCG_MASK;
    return *state;
}

static uint32_t fnv1a_step(uint32_t h, int64_t v) {
    return (h ^ (uint32_t)(v & 0xFF)) * FNV1A_PRIME_32;
}

static int eval_lit(const int *assign, int lit) {
    int v = (lit > 0) ? (lit - 1) : (-lit - 1);
    int a = assign[v];
    return (lit > 0) ? a : -a;
}

static int rand_lit(int64_t *rng) {
    int v = (int)(next_rng(rng) % NVARS) + 1;
    int64_t s2 = next_rng(rng);
    return ((s2 & 1) == 0) ? v : -v;
}

static void build_clauses(int64_t idx, int clauses[NCLAUSES * CLAUSE_ARITY]) {
    int fam = (int)(idx % FAMILY_MOD);
    int64_t rng = (INSTANCE_SEED_BASE + idx * (int64_t)INSTANCE_SEED_STRIDE) & LCG_MASK;
    int plant[NVARS];
    for (int k = 0; k < NVARS; ++k) {
        int64_t r1 = next_rng(&rng);
        plant[k] = ((r1 & 1) == 0) ? VAL_TRUE : VAL_FALSE;
    }

    for (int c = 0; c < NCLAUSES; ++c) {
        int base = c * CLAUSE_ARITY;
        if (fam == FAMILY_CHAIN_UNSAT && c == 0) {
            clauses[base] = 1;
            clauses[base + 1] = 1;
            clauses[base + 2] = 1;
        } else if (fam == FAMILY_CHAIN_UNSAT && c < CHAIN_LEN) {
            clauses[base] = -c;
            clauses[base + 1] = c + 1;
            clauses[base + 2] = c + 1;
        } else if (fam == FAMILY_CHAIN_UNSAT && c == CHAIN_LEN) {
            clauses[base] = -CHAIN_LEN;
            clauses[base + 1] = -CHAIN_LEN;
            clauses[base + 2] = -CHAIN_LEN;
        } else {
            int l0 = rand_lit(&rng);
            int l1 = rand_lit(&rng);
            int l2 = rand_lit(&rng);
            if (fam == FAMILY_PLANTED_SAT &&
                eval_lit(plant, l0) != VAL_TRUE &&
                eval_lit(plant, l1) != VAL_TRUE &&
                eval_lit(plant, l2) != VAL_TRUE) {
                l0 = -l0;
            }
            clauses[base] = l0;
            clauses[base + 1] = l1;
            clauses[base + 2] = l2;
        }
    }
}

static bool unit_propagate(
    const int clauses[NCLAUSES * CLAUSE_ARITY],
    int assign[NVARS],
    int trail[NVARS],
    int *tlen,
    int64_t *props_out
) {
    bool changed = true;
    int64_t props = 0;
    while (changed) {
        changed = false;
        for (int c = 0; c < NCLAUSES; ++c) {
            int base = c * CLAUSE_ARITY;
            int l0 = clauses[base];
            int l1 = clauses[base + 1];
            int l2 = clauses[base + 2];
            int e0 = eval_lit(assign, l0);
            int e1 = eval_lit(assign, l1);
            int e2 = eval_lit(assign, l2);
            if (e0 == VAL_TRUE || e1 == VAL_TRUE || e2 == VAL_TRUE) {
                continue;
            }
            int un0 = (e0 == VAL_UNASSIGNED) ? 1 : 0;
            int un1 = (e1 == VAL_UNASSIGNED) ? 1 : 0;
            int un2 = (e2 == VAL_UNASSIGNED) ? 1 : 0;
            int un_cnt = un0 + un1 + un2;
            if (un_cnt == 0) {
                *props_out += props;
                return false;
            }
            if (un_cnt == 1) {
                int ulit = (un0 == 1) ? l0 : ((un1 == 1) ? l1 : l2);
                int uvar = (ulit > 0) ? (ulit - 1) : (-ulit - 1);
                int uval = (ulit > 0) ? VAL_TRUE : VAL_FALSE;
                assign[uvar] = uval;
                trail[(*tlen)++] = uvar;
                props += 1;
                changed = true;
            }
        }
    }
    *props_out += props;
    return true;
}

static int pick_unassigned(const int assign[NVARS]) {
    for (int v = 0; v < NVARS; ++v) {
        if (assign[v] == VAL_UNASSIGNED) {
            return v;
        }
    }
    return -1;
}

static int pack_model(const int assign[NVARS]) {
    int mask = 0;
    for (int v = 0; v < NVARS; ++v) {
        if (assign[v] == VAL_TRUE) {
            mask |= (1 << v);
        }
    }
    return mask;
}

static int solve_instance(
    const int clauses[NCLAUSES * CLAUSE_ARITY],
    int64_t *props_out,
    int64_t *conflicts_out,
    int *model_out
) {
    int assign[NVARS] = {0};
    int trail[NVARS] = {0};
    int dec_var[NVARS] = {0};
    int dec_pos[NVARS] = {0};
    int dec_flipped[NVARS] = {0};
    int tlen = 0;
    int level = 0;
    int64_t props = 0;
    int64_t conflicts = 0;

    for (;;) {
        if (!unit_propagate(clauses, assign, trail, &tlen, &props)) {
            conflicts += 1;
            bool found_flip = false;
            int flip_var = 0;
            while (level > 0 && !found_flip) {
                int top = level - 1;
                int target = dec_pos[top];
                while (tlen > target) {
                    assign[trail[--tlen]] = VAL_UNASSIGNED;
                }
                if (dec_flipped[top] == 0) {
                    found_flip = true;
                    flip_var = dec_var[top];
                } else {
                    level = top;
                }
            }
            if (!found_flip) {
                *props_out = props;
                *conflicts_out = conflicts;
                *model_out = 0;
                return 0;
            }
            dec_flipped[level - 1] = 1;
            assign[flip_var] = VAL_FALSE;
            trail[tlen++] = flip_var;
        } else {
            int pick = pick_unassigned(assign);
            if (pick < 0) {
                *props_out = props;
                *conflicts_out = conflicts;
                *model_out = pack_model(assign);
                return 1;
            }
            dec_var[level] = pick;
            dec_pos[level] = tlen;
            dec_flipped[level] = 0;
            assign[pick] = VAL_TRUE;
            trail[tlen++] = pick;
            level += 1;
        }
    }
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

    int64_t sat_cnt = 0;
    int64_t unsat_cnt = 0;
    int64_t tot_props = 0;
    int64_t tot_conf = 0;
    uint32_t chk = FNV1A_OFFSET_32;

    int clauses[NCLAUSES * CLAUSE_ARITY];
    for (int64_t idx = 0; idx < n; ++idx) {
        build_clauses(idx, clauses);
        int64_t pr = 0;
        int64_t cf = 0;
        int model = 0;
        int is_sat = solve_instance(clauses, &pr, &cf, &model);
        sat_cnt += is_sat;
        unsat_cnt += (1 - is_sat);
        tot_props += pr;
        tot_conf += cf;
        chk = fnv1a_step(fnv1a_step(chk, is_sat), model);
    }

    printf(
        "instances=%" PRId64 " sat=%" PRId64 " unsat=%" PRId64
        " props=%" PRId64 " conflicts=%" PRId64 " chk=%08" PRIx32 "\n",
        n, sat_cnt, unsat_cnt, tot_props, tot_conf, chk
    );
    return 0;
}
