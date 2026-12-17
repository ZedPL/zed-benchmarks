/*
 * ump_map_injective_fold - Law M1 (Injective Map Deforestation) C11 baseline.
 *
 * Idiomatic modular C baseline: build_score_map allocates and populates an
 * open-addressing hash table with n pairwise-distinct keys (3 * i + 7), and
 * fold_score_map computes an order-independent commutative/associative checksum.
 *
 * Usage: ump_map_injective_fold [N] (default N = 16384)
 */
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 16384,
    MIN_N = 16,
    MAX_N = 1000000,
    KEY_STRIDE = 3,
    KEY_OFFSET = 7,
    VAL_MUL = 17,
    VAL_ADD = 13,
    VAL_MOD = 1009,
    CHK_KEY_MUL = 7,
    CHK_VAL_MUL = 13,
    XOR_KEY_MUL = 31,
    INIT_CAP = 64
};

typedef struct {
    int64_t key;
    int64_t val;
    uint8_t used;
} Entry;

typedef struct {
    Entry *slots;
    size_t cap;
    size_t len;
} ScoreMap;

typedef struct {
    int64_t count;
    int64_t sum_kv;
    int64_t xor_kv;
} FoldResult;

static uint64_t hash_key(int64_t key) {
    uint64_t x = (uint64_t)key;
    x ^= x >> 33;
    x *= UINT64_C(0xFF51AFD7ED558CCD);
    x ^= x >> 33;
    return x;
}

static bool map_init(ScoreMap *m, size_t cap) {
    m->slots = (Entry *)calloc(cap, sizeof(Entry));
    if (!m->slots) {
        m->cap = 0;
        m->len = 0;
        return false;
    }
    m->cap = cap;
    m->len = 0;
    return true;
}

static bool map_grow(ScoreMap *m) {
    ScoreMap next;
    if (!map_init(&next, m->cap * 2)) {
        return false;
    }
    const size_t mask = next.cap - 1;
    for (size_t i = 0; i < m->cap; ++i) {
        if (!m->slots[i].used) {
            continue;
        }
        size_t idx = (size_t)hash_key(m->slots[i].key) & mask;
        while (next.slots[idx].used) {
            idx = (idx + 1) & mask;
        }
        next.slots[idx] = m->slots[i];
        next.len++;
    }
    free(m->slots);
    *m = next;
    return true;
}

static bool map_set(ScoreMap *m, int64_t key, int64_t val) {
    if ((m->len + 1) * 10 >= m->cap * 7) {
        if (!map_grow(m)) {
            return false;
        }
    }
    const size_t mask = m->cap - 1;
    size_t idx = (size_t)hash_key(key) & mask;
    while (m->slots[idx].used) {
        if (m->slots[idx].key == key) {
            m->slots[idx].val = val;
            return true;
        }
        idx = (idx + 1) & mask;
    }
    m->slots[idx].key = key;
    m->slots[idx].val = val;
    m->slots[idx].used = 1;
    m->len++;
    return true;
}

static ScoreMap build_score_map(int64_t n) {
    ScoreMap m;
    if (!map_init(&m, INIT_CAP)) {
        exit(1);
    }
    for (int64_t i = 0; i < n; ++i) {
        const int64_t k = KEY_STRIDE * i + KEY_OFFSET;
        const int64_t v = (i * VAL_MUL + VAL_ADD) % VAL_MOD + 1;
        if (!map_set(&m, k, v)) {
            free(m.slots);
            exit(1);
        }
    }
    return m;
}

static FoldResult fold_score_map(const ScoreMap *m) {
    FoldResult out = {0, 0, 0};
    for (size_t i = 0; i < m->cap; ++i) {
        if (!m->slots[i].used) {
            continue;
        }
        const int64_t k = m->slots[i].key;
        const int64_t v = m->slots[i].val;
        out.count++;
        out.sum_kv += k * CHK_KEY_MUL + v * CHK_VAL_MUL;
        out.xor_kv ^= (k * XOR_KEY_MUL + v);
    }
    return out;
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
    ScoreMap m = build_score_map(n);
    const FoldResult r = fold_score_map(&m);
    free(m.slots);
    printf("n=%" PRId64 " count=%" PRId64 " sum=%" PRId64 " xor=%" PRId64 "\n",
           n, r.count, r.sum_kv, r.xor_kv);
    return 0;
}
