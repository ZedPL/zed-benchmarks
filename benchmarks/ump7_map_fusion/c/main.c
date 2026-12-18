/*
 * ump7_map_fusion - UMP-7 Map Producer->Consumer Fusion (Law M1/M2a/M2b) C11 baseline.
 *
 * Idiomatic modular C11 baseline materializing open-addressed hash maps between
 * producer and consumer functions, matching benchmarks/ump7_map_fusion/zed/main.zed.
 *
 * Usage: ump7_map_fusion [N] (default N = 16384)
 */
#include <inttypes.h>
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
    HIST_BUCKETS = 64,
    HIST_MUL = 11,
    QUERY_NUM = 3,
    QUERY_DEN = 4
};

typedef struct {
    int64_t key;
    int64_t val;
    uint8_t used;
} Slot;

typedef struct {
    Slot *slots;
    size_t cap;
    size_t len;
} IntMap;

static uint64_t hash_i64(int64_t k) {
    uint64_t x = (uint64_t)k;
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    return x;
}

static IntMap map_new(size_t initial_cap) {
    size_t cap = 16;
    while (cap < initial_cap) {
        cap <<= 1;
    }
    IntMap m;
    m.slots = (Slot *)calloc(cap, sizeof(Slot));
    if (!m.slots) {
        exit(1);
    }
    m.cap = cap;
    m.len = 0;
    return m;
}

static void map_free(IntMap *m) {
    free(m->slots);
    m->slots = NULL;
    m->cap = 0;
    m->len = 0;
}

static void map_grow(IntMap *m) {
    const size_t new_cap = m->cap * 2;
    Slot *next = (Slot *)calloc(new_cap, sizeof(Slot));
    if (!next) {
        exit(1);
    }
    const size_t mask = new_cap - 1;
    for (size_t i = 0; i < m->cap; ++i) {
        if (!m->slots[i].used) {
            continue;
        }
        size_t idx = (size_t)(hash_i64(m->slots[i].key) & mask);
        while (next[idx].used) {
            idx = (idx + 1) & mask;
        }
        next[idx] = m->slots[i];
    }
    free(m->slots);
    m->slots = next;
    m->cap = new_cap;
}

static void map_set(IntMap *m, int64_t key, int64_t val) {
    if ((m->len + 1) * 10 >= m->cap * 7) {
        map_grow(m);
    }
    const size_t mask = m->cap - 1;
    size_t idx = (size_t)(hash_i64(key) & mask);
    while (m->slots[idx].used) {
        if (m->slots[idx].key == key) {
            m->slots[idx].val = val;
            return;
        }
        idx = (idx + 1) & mask;
    }
    m->slots[idx].used = 1;
    m->slots[idx].key = key;
    m->slots[idx].val = val;
    m->len++;
}

static int64_t map_get(const IntMap *m, int64_t key) {
    const size_t mask = m->cap - 1;
    size_t idx = (size_t)(hash_i64(key) & mask);
    while (m->slots[idx].used) {
        if (m->slots[idx].key == key) {
            return m->slots[idx].val;
        }
        idx = (idx + 1) & mask;
    }
    return 0;
}

static IntMap build_injective_map(int64_t n) {
    IntMap m = map_new((size_t)n * 2);
    for (int64_t i = 0; i < n; ++i) {
        const int64_t k = KEY_STRIDE * i + KEY_OFFSET;
        const int64_t v = (i * VAL_MUL + VAL_ADD) % VAL_MOD + 1;
        map_set(&m, k, v);
    }
    return m;
}

static void fold_injective_map(const IntMap *m, int64_t *sum_out, int64_t *xor_out) {
    int64_t s = 0;
    int64_t x = 0;
    for (size_t i = 0; i < m->cap; ++i) {
        if (!m->slots[i].used) {
            continue;
        }
        const int64_t k = m->slots[i].key;
        const int64_t v = m->slots[i].val;
        s += k * CHK_KEY_MUL + v * CHK_VAL_MUL;
        x ^= (k * XOR_KEY_MUL + v);
    }
    *sum_out = s;
    *xor_out = x;
}

static IntMap build_hist_map(int64_t n) {
    IntMap h = map_new(HIST_BUCKETS * 2);
    for (int64_t i = 0; i < n; ++i) {
        const int64_t bucket = (i * HIST_MUL + KEY_OFFSET) % HIST_BUCKETS;
        const int64_t prev = map_get(&h, bucket);
        map_set(&h, bucket, prev + 1);
    }
    return h;
}

static void fold_hist_map(const IntMap *h, int64_t *tot_out, int64_t *wsum_out) {
    int64_t tot = 0;
    int64_t wsum = 0;
    for (size_t i = 0; i < h->cap; ++i) {
        if (!h->slots[i].used) {
            continue;
        }
        const int64_t k = h->slots[i].key;
        const int64_t c = h->slots[i].val;
        tot += c;
        wsum += c * (k + 1);
    }
    *tot_out = tot;
    *wsum_out = wsum;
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

    IntMap m1 = build_injective_map(n);
    int64_t m1_sum = 0;
    int64_t m1_xor = 0;
    fold_injective_map(&m1, &m1_sum, &m1_xor);
    map_free(&m1);

    IntMap h = build_hist_map(n);
    int64_t m2a_tot = 0;
    int64_t m2a_wsum = 0;
    fold_hist_map(&h, &m2a_tot, &m2a_wsum);
    map_free(&h);

    IntMap m2b = build_injective_map(n);
    const int64_t target_k = KEY_STRIDE * (n * QUERY_NUM / QUERY_DEN) + KEY_OFFSET;
    const int64_t m2b_val = map_get(&m2b, target_k);
    map_free(&m2b);

    printf("n=%" PRId64 " m1_sum=%" PRId64 " m1_xor=%" PRId64
           " m2a_tot=%" PRId64 " m2a_wsum=%" PRId64 " m2b_val=%" PRId64 "\n",
           n, m1_sum, m1_xor, m2a_tot, m2a_wsum, m2b_val);
    return 0;
}
