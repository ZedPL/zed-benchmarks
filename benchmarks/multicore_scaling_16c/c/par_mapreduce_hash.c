/*
 * par_mapreduce_hash (C11 OpenMP baseline) — 16-shard keyed hash aggregation.
 * Matches benchmarks/multicore_scaling_16c/zed/par_mapreduce_hash.zed bit-for-bit.
 */
#include <omp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_ITEMS = 32768,
    TEST_ITEMS = 512,
    MIN_ITEMS = 16,
    MAX_ITEMS = 2000000,
    NUM_SHARDS = 16,
    NUM_BUCKETS = 64,
    LCG_SEED_BASE = 987654321,
    SHARD_SEED_STRIDE = 65521,
    LCG_MULT = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 2147483647,
    KEY_SHIFT = 14,
    VAL_SHIFT = 6,
    VAL_MOD = 251,
    CHK_MULT = 31
};

static const uint64_t MASK56 = 72057594037927935ULL;

typedef struct {
    int64_t total_cnt;
    int64_t total_sum;
    int64_t max_bucket;
    uint64_t chk;
} HashShardOut;

static int parse_items(const char *s, int fallback) {
    if (!s || !*s) return fallback;
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (end == s) return fallback;
    if (v < MIN_ITEMS) return MIN_ITEMS;
    if (v > MAX_ITEMS) return MAX_ITEMS;
    return (int)v;
}

static HashShardOut run_shard(int sid, int items) {
    int64_t bsum[NUM_BUCKETS] = {0};
    int64_t bcnt[NUM_BUCKETS] = {0};
    int64_t rng = (LCG_SEED_BASE + (int64_t)sid * SHARD_SEED_STRIDE) & LCG_MASK;

    for (int i = 0; i < items; i++) {
        rng = (rng * LCG_MULT + LCG_INC) & LCG_MASK;
        int b = (int)((rng >> KEY_SHIFT) & (NUM_BUCKETS - 1));
        int64_t val = ((rng >> VAL_SHIFT) % VAL_MOD) + 1;
        bsum[b] += val;
        bcnt[b] += 1;
    }

    int64_t tcnt = 0, tsum = 0, mb = 0;
    uint64_t chk = 0;
    for (int b = 0; b < NUM_BUCKETS; b++) {
        tcnt += bcnt[b];
        tsum += bsum[b];
        if (bsum[b] > mb) mb = bsum[b];
        chk = (chk * CHK_MULT + (uint64_t)(bsum[b] + bcnt[b] * 7)) & MASK56;
    }
    HashShardOut out = {tcnt, tsum, mb, chk};
    return out;
}

int main(int argc, char **argv) {
    int items = DEFAULT_ITEMS;
    if (argc >= 2) {
        items = (strcmp(argv[1], "--test") == 0) ? TEST_ITEMS : parse_items(argv[1], DEFAULT_ITEMS);
    }

    HashShardOut outs[NUM_SHARDS];
    #pragma omp parallel for schedule(static)
    for (int s = 0; s < NUM_SHARDS; s++) {
        outs[s] = run_shard(s, items);
    }

    int64_t tcnt = 0, tsum = 0, mb = 0;
    uint64_t chk = 0;
    for (int s = 0; s < NUM_SHARDS; s++) {
        tcnt += outs[s].total_cnt;
        tsum += outs[s].total_sum;
        if (outs[s].max_bucket > mb) mb = outs[s].max_bucket;
        chk = (chk + outs[s].chk) & MASK56;
    }
    printf("shards=%d items_per_shard=%d total_cnt=%lld total_sum=%lld max_bucket=%lld chk=%014llx\n",
           NUM_SHARDS, items, (long long)tcnt, (long long)tsum, (long long)mb,
           (unsigned long long)chk);
    return 0;
}
