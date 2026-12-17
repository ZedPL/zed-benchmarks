/*
 * ump_record_sroa_pipeline - Multi-Stage RecordMake -> RecordWith -> Projection
 * Pipeline C11 baseline.
 *
 * Idiomatic modular C baseline: heap-allocated ScoreRec structs created in
 * make_rec, cloned/updated in apply_bonus and apply_penalty, projected to a
 * scalar, and freed at each stage.
 *
 * Usage: ump_record_sroa_pipeline [N] (default N = 100000)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 100000,
    MIN_N = 16,
    MAX_N = 10000000,
    SCORE_MUL = 19,
    SCORE_MOD = 509,
    PENALTY_MUL = 7,
    PENALTY_MOD = 97,
    BONUS_MUL = 11,
    BONUS_MOD = 131,
    TAG_MOD = 16,
    BOOST_MUL = 3,
    PROJ_TAG_WEIGHT = 5,
    DIGEST_MASK = 0x7FFFFFFF
};

typedef struct {
    int64_t id;
    int64_t score;
    int64_t penalty;
    int64_t bonus;
    int64_t tag;
} ScoreRec;

static ScoreRec *make_rec(int64_t step) {
    ScoreRec *r = (ScoreRec *)malloc(sizeof(ScoreRec));
    if (!r) {
        exit(1);
    }
    r->id = step;
    r->score = (step * SCORE_MUL + 3) % SCORE_MOD + 1;
    r->penalty = (step * PENALTY_MUL + 1) % PENALTY_MOD;
    r->bonus = (step * BONUS_MUL + 5) % BONUS_MOD;
    r->tag = step % TAG_MOD + 1;
    return r;
}

static ScoreRec *apply_bonus(const ScoreRec *r) {
    ScoreRec *out = (ScoreRec *)malloc(sizeof(ScoreRec));
    if (!out) {
        exit(1);
    }
    *out = *r;
    out->score = r->score * BOOST_MUL + r->bonus;
    out->bonus = r->bonus + r->tag;
    return out;
}

static ScoreRec *apply_penalty(const ScoreRec *r) {
    ScoreRec *out = (ScoreRec *)malloc(sizeof(ScoreRec));
    if (!out) {
        exit(1);
    }
    *out = *r;
    out->score = (r->score > r->penalty) ? (r->score - r->penalty) : r->score;
    out->tag = r->tag + 1;
    return out;
}

static int64_t project_rec(const ScoreRec *r) {
    return r->score + r->bonus + r->tag * PROJ_TAG_WEIGHT + (r->id % TAG_MOD);
}

static int64_t run_pipeline(int64_t n) {
    int64_t total = 0;
    for (int64_t i = 0; i < n; ++i) {
        ScoreRec *r0 = make_rec(i);
        ScoreRec *r1 = apply_bonus(r0);
        ScoreRec *r2 = apply_penalty(r1);
        total = (total + project_rec(r2)) & (int64_t)DIGEST_MASK;
        free(r2);
        free(r1);
        free(r0);
    }
    return total;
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
    const int64_t digest = run_pipeline(n);
    printf("n=%" PRId64 " digest=%" PRId64 "\n", n, digest);
    return 0;
}
