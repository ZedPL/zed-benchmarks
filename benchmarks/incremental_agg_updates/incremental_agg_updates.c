/*
 * High-frequency streaming delta updates to grouped keyed aggregates benchmark
 * (`incremental_agg_updates`).
 *
 * Maintains an 8,192-slot open-addressed linear-probing hash table of up to
 * 4,096 active group keys, processing `N` skewed streaming ADD and ADJUST
 * events with incremental count, signed sum, min, max, and Q8 fixed-point EWMA
 * updates, plus periodic snapshot queries every 64 events.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    TABLE_SIZE = 8192,
    TABLE_MASK = 8191,
    HOT_KEY_MASK = 255,
    FULL_KEY_MASK = 4095,
    HOT_SELECT_MASK = 3,
    VAL_MASK = 4095,
    VAL_OFFSET = 2048,
    OP_MASK = 15,
    ADJUST_THRESH = 14,
    ADJ_DIV = 4,
    ADJ_OFFSET = 512,
    EWMA_SCALE = 256,
    EWMA_ADD_KEEP = 7,
    EWMA_ADD_DIV = 8,
    EWMA_ADJ_KEEP = 15,
    EWMA_ADJ_DIV = 16,
    SNAP_MASK = 63,
    DEFAULT_EVENTS = 100000,
    LCG_SEED = 987654321,
    LCG_MUL = 1103515245,
    LCG_INC = 12345,
    U31_MASK = 0x7FFFFFFF,
    CHECKSUM_MUL = 31
};

static const uint64_t HASH_MUL = 2654435761ULL;

typedef struct {
    int32_t keys[TABLE_SIZE];
    int64_t counts[TABLE_SIZE];
    int64_t sums[TABLE_SIZE];
    int32_t mins[TABLE_SIZE];
    int32_t maxs[TABLE_SIZE];
    int64_t ewmas[TABLE_SIZE];
} AggTable;

typedef struct {
    int64_t groups;
    int64_t total_count;
    int64_t total_sum;
    uint32_t checksum;
} BenchSummary;

static uint32_t next_lcg(uint32_t state) {
    return (uint32_t)(((uint64_t)state * LCG_MUL + LCG_INC) & U31_MASK);
}

static uint32_t fold_u31(uint32_t acc, int64_t v) {
    uint64_t uv = (uint64_t)(v & U31_MASK);
    return (uint32_t)(((uint64_t)acc * CHECKSUM_MUL + uv) & U31_MASK);
}

static uint32_t fold_group(
    uint32_t acc,
    int32_t key,
    int64_t count,
    int64_t sum,
    int32_t min_v,
    int32_t max_v,
    int64_t ewma
) {
    int64_t abs_sum = sum < 0 ? -sum : sum;
    int64_t sign_bit = sum < 0 ? 1 : 0;
    acc = fold_u31(acc, key);
    acc = fold_u31(acc, count);
    acc = fold_u31(acc, abs_sum);
    acc = fold_u31(acc, sign_bit);
    acc = fold_u31(acc, min_v);
    acc = fold_u31(acc, max_v);
    acc = fold_u31(acc, ewma);
    return acc;
}

static size_t find_slot(const AggTable *tbl, int32_t key) {
    size_t slot = (size_t)(((uint64_t)key * HASH_MUL) & TABLE_MASK);
    while (tbl->keys[slot] != 0 && tbl->keys[slot] != key) {
        slot = (slot + 1u) & TABLE_MASK;
    }
    return slot;
}

static size_t apply_event(AggTable *tbl, int32_t key, int32_t val, bool is_adjust) {
    size_t slot = find_slot(tbl, key);
    int64_t delta = (int64_t)val - VAL_OFFSET;
    if (tbl->keys[slot] == 0) {
        tbl->keys[slot] = key;
        tbl->counts[slot] = 1;
        tbl->sums[slot] = delta;
        tbl->mins[slot] = val;
        tbl->maxs[slot] = val;
        tbl->ewmas[slot] = (int64_t)val * EWMA_SCALE;
    } else if (is_adjust) {
        int64_t adj = (int64_t)(val / ADJ_DIV) - ADJ_OFFSET;
        tbl->sums[slot] += adj;
        tbl->ewmas[slot] =
            (tbl->ewmas[slot] * EWMA_ADJ_KEEP + (int64_t)val * EWMA_SCALE) / EWMA_ADJ_DIV;
    } else {
        tbl->counts[slot] += 1;
        tbl->sums[slot] += delta;
        if (val < tbl->mins[slot]) {
            tbl->mins[slot] = val;
        }
        if (val > tbl->maxs[slot]) {
            tbl->maxs[slot] = val;
        }
        tbl->ewmas[slot] =
            (tbl->ewmas[slot] * EWMA_ADD_KEEP + (int64_t)val * EWMA_SCALE) / EWMA_ADD_DIV;
    }
    return slot;
}

static BenchSummary run_bench(int64_t n_events) {
    AggTable *tbl = (AggTable *)calloc(1, sizeof(AggTable));
    if (tbl == NULL) {
        fprintf(stderr, "allocation failed\n");
        exit(1);
    }

    uint32_t lcg = LCG_SEED;
    uint32_t checksum = 0;

    for (int64_t i = 0; i < n_events; i++) {
        uint32_t s1 = next_lcg(lcg);
        uint32_t s2 = next_lcg(s1);
        lcg = s2;

        bool is_hot = (s1 & HOT_SELECT_MASK) != 0;
        int32_t key = is_hot ? (int32_t)(1u + ((s1 >> 2) & HOT_KEY_MASK))
                             : (int32_t)(1u + ((s1 >> 2) & FULL_KEY_MASK));
        int32_t val = (int32_t)((s2 >> 4) & VAL_MASK);
        bool is_adjust = (s2 & OP_MASK) >= ADJUST_THRESH;

        size_t slot = apply_event(tbl, key, val, is_adjust);
        if ((i & SNAP_MASK) == SNAP_MASK) {
            checksum = fold_group(
                checksum,
                tbl->keys[slot],
                tbl->counts[slot],
                tbl->sums[slot],
                tbl->mins[slot],
                tbl->maxs[slot],
                tbl->ewmas[slot]
            );
        }
    }

    BenchSummary summary = {0, 0, 0, checksum};
    for (size_t slot = 0; slot < TABLE_SIZE; slot++) {
        if (tbl->keys[slot] != 0) {
            summary.groups += 1;
            summary.total_count += tbl->counts[slot];
            summary.total_sum += tbl->sums[slot];
            summary.checksum = fold_group(
                summary.checksum,
                tbl->keys[slot],
                tbl->counts[slot],
                tbl->sums[slot],
                tbl->mins[slot],
                tbl->maxs[slot],
                tbl->ewmas[slot]
            );
        }
    }

    free(tbl);
    return summary;
}

int main(int argc, char **argv) {
    int64_t n_events = DEFAULT_EVENTS;
    if (argc > 1) {
        char *end = NULL;
        long long parsed = strtoll(argv[1], &end, 10);
        if (end != argv[1] && *end == '\0' && parsed >= 0) {
            n_events = (int64_t)parsed;
        }
    }

    BenchSummary s = run_bench(n_events);
    printf("events=%lld groups=%lld count=%lld sum=%lld checksum=%u\n",
           (long long)n_events,
           (long long)s.groups,
           (long long)s.total_count,
           (long long)s.total_sum,
           s.checksum);
    return 0;
}
