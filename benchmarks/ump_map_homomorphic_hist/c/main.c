/*
 * ump_map_homomorphic_hist - Law M2b (Homomorphic Aggregation Deforestation)
 * C11 baseline.
 *
 * Idiomatic modular C baseline: build_histogram accumulates n weighted events
 * into an open-addressing hash table across 256 buckets, and total_weight sums
 * all bucket values.
 *
 * Usage: ump_map_homomorphic_hist [N] (default N = 16384)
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
    BUCKET_COUNT = 256,
    KEY_MUL = 37,
    KEY_ADD = 11,
    WEIGHT_MUL = 13,
    WEIGHT_ADD = 5,
    WEIGHT_MOD = 97,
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
} HistMap;

typedef struct {
    int64_t buckets;
    int64_t total;
} HistResult;

static uint64_t hash_key(int64_t key) {
    uint64_t x = (uint64_t)key;
    x ^= x >> 33;
    x *= UINT64_C(0xFF51AFD7ED558CCD);
    x ^= x >> 33;
    return x;
}

static bool map_init(HistMap *m, size_t cap) {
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

static bool map_grow(HistMap *m) {
    HistMap next;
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

static bool map_add(HistMap *m, int64_t key, int64_t delta) {
    if ((m->len + 1) * 10 >= m->cap * 7) {
        if (!map_grow(m)) {
            return false;
        }
    }
    const size_t mask = m->cap - 1;
    size_t idx = (size_t)hash_key(key) & mask;
    while (m->slots[idx].used) {
        if (m->slots[idx].key == key) {
            m->slots[idx].val += delta;
            return true;
        }
        idx = (idx + 1) & mask;
    }
    m->slots[idx].key = key;
    m->slots[idx].val = delta;
    m->slots[idx].used = 1;
    m->len++;
    return true;
}

static int64_t weight_of(int64_t i) {
    return (i * WEIGHT_MUL + WEIGHT_ADD) % WEIGHT_MOD + 1;
}

static HistMap build_histogram(int64_t n) {
    HistMap m;
    if (!map_init(&m, INIT_CAP)) {
        exit(1);
    }
    for (int64_t i = 0; i < n; ++i) {
        const int64_t k = (i * KEY_MUL + KEY_ADD) % BUCKET_COUNT;
        if (!map_add(&m, k, weight_of(i))) {
            free(m.slots);
            exit(1);
        }
    }
    return m;
}

static HistResult total_weight(const HistMap *m) {
    HistResult out = {0, 0};
    for (size_t i = 0; i < m->cap; ++i) {
        if (!m->slots[i].used) {
            continue;
        }
        out.buckets++;
        out.total += m->slots[i].val;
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
    HistMap m = build_histogram(n);
    const HistResult r = total_weight(&m);
    free(m.slots);
    printf("n=%" PRId64 " buckets=%" PRId64 " total=%" PRId64 "\n",
           n, r.buckets, r.total);
    return 0;
}
