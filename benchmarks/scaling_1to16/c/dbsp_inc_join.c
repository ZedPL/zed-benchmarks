/*
 * dbsp_inc_join (C11 OpenMP baseline) — 16-shard DBSP bilinear incremental Z-set equijoin.
 * Matches benchmarks/scaling_1to16/zed/dbsp_inc_join.zed bit-for-bit.
 */
#include <omp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_BATCHES = 8192,
    TEST_BATCHES = 64,
    MIN_BATCHES = 1,
    MAX_BATCHES = 1000000,
    NUM_SHARDS = 16,
    KEYS_PER_SHARD = 32,
    BATCH_UPDATES = 8,
    LCG_SEED_BASE = 123456789,
    SHARD_SEED_STRIDE = 104729,
    LCG_MULT = 1664525,
    LCG_INC = 1013904223,
    LCG_MOD = 1073741824,
    KEY_DIV = 65536,
    DELTA_DIV = 256,
    DELTA_SPAN = 11,
    DELTA_BIAS = 5,
    CHK_MULT = 31,
    SNAP_WEIGHT = 17
};

static const uint64_t MASK56 = 72057594037927935ULL;

typedef struct {
    int64_t join_sum;
    int64_t snap;
    uint64_t chk;
} JoinShardOut;

static int64_t parse_clamped(const char *s, int64_t fallback) {
    if (!s || !*s) return fallback;
    char *end = NULL;
    long long v = strtoll(s, &end, 10);
    if (end == s) return fallback;
    if (v < MIN_BATCHES) return MIN_BATCHES;
    if (v > MAX_BATCHES) return MAX_BATCHES;
    return (int64_t)v;
}

static JoinShardOut run_join_shard(int shard_id, int64_t batches) {
    int64_t rw[KEYS_PER_SHARD] = {0};
    int64_t sw[KEYS_PER_SHARD] = {0};
    int64_t seed = (LCG_SEED_BASE + (int64_t)shard_id * SHARD_SEED_STRIDE) % LCG_MOD;
    int64_t join_total = 0;
    uint64_t chk = 0;

    for (int64_t b = 0; b < batches; b++) {
        for (int u = 0; u < BATCH_UPDATES; u++) {
            seed = (seed * LCG_MULT + LCG_INC) % LCG_MOD;
            int k = (int)((seed / KEY_DIV) % KEYS_PER_SHARD);
            int64_t dr = ((seed / DELTA_DIV) % DELTA_SPAN) - DELTA_BIAS;
            seed = (seed * LCG_MULT + LCG_INC) % LCG_MOD;
            int64_t ds = ((seed / DELTA_DIV) % DELTA_SPAN) - DELTA_BIAS;

            int64_t old_r = rw[k];
            int64_t old_s = sw[k];
            int64_t dj = dr * old_s + old_r * ds + dr * ds;
            rw[k] = old_r + dr;
            sw[k] = old_s + ds;
            join_total += dj;
            int64_t mag = (join_total < 0) ? -join_total : join_total;
            chk = (chk * CHK_MULT + (uint64_t)mag) & MASK56;
        }
    }

    int64_t snap = 0;
    for (int k = 0; k < KEYS_PER_SHARD; k++) {
        snap += (int64_t)(k + 1) * (rw[k] * SNAP_WEIGHT + sw[k]);
    }
    JoinShardOut out = {join_total, snap, chk};
    return out;
}

int main(int argc, char **argv) {
    int64_t batches = DEFAULT_BATCHES;
    if (argc >= 2) {
        batches = (strcmp(argv[1], "--test") == 0)
                      ? TEST_BATCHES
                      : parse_clamped(argv[1], DEFAULT_BATCHES);
    }

    JoinShardOut outs[NUM_SHARDS];
    #pragma omp parallel for schedule(static)
    for (int s = 0; s < NUM_SHARDS; s++) {
        outs[s] = run_join_shard(s, batches);
    }

    int64_t join_sum = 0;
    int64_t snap = 0;
    uint64_t chk = 0;
    for (int s = 0; s < NUM_SHARDS; s++) {
        join_sum += outs[s].join_sum;
        snap += outs[s].snap;
        chk = (chk + outs[s].chk) & MASK56;
    }

    printf("shards=%d batches=%lld join_sum=%lld snap=%lld chk=%014llx\n",
           NUM_SHARDS, (long long)batches, (long long)join_sum,
           (long long)snap, (unsigned long long)chk);
    return 0;
}
