/*
 * ump_map_point_query - Law M2a (Overwrite-Exact Duplicate-Key Point-Query
 * Inversion) C11 baseline.
 *
 * Idiomatic modular C baseline: build_config_updates populates a hash map with
 * n updates (k = i % 1024, deterministic LCG values), and query_hot_keys probes
 * 4 fixed keys (3 overwritten hits + 1 guaranteed miss).
 *
 * Usage: ump_map_point_query [N] (default N = 16384)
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
    KEY_MOD = 1024,
    LCG_MUL = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 0x7FFFFFFF,
    INITIAL_SEED = 135792468,
    QUERY_K0 = 17,
    QUERY_K1 = 511,
    QUERY_K2 = 1023,
    QUERY_K3 = 2047,
    MISS_SENTINEL = -1,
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
} ConfigMap;

typedef struct {
    int64_t v0;
    int64_t v1;
    int64_t v2;
    int64_t v3;
    int64_t sum;
} QueryResult;

static uint64_t hash_key(int64_t key) {
    uint64_t x = (uint64_t)key;
    x ^= x >> 33;
    x *= UINT64_C(0xFF51AFD7ED558CCD);
    x ^= x >> 33;
    return x;
}

static bool map_init(ConfigMap *m, size_t cap) {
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

static bool map_grow(ConfigMap *m) {
    ConfigMap next;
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

static bool map_set(ConfigMap *m, int64_t key, int64_t val) {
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

static int64_t map_get_or(const ConfigMap *m, int64_t key, int64_t fallback) {
    const size_t mask = m->cap - 1;
    size_t idx = (size_t)hash_key(key) & mask;
    while (m->slots[idx].used) {
        if (m->slots[idx].key == key) {
            return m->slots[idx].val;
        }
        idx = (idx + 1) & mask;
    }
    return fallback;
}

static int64_t next_rng(int64_t s) {
    return (s * (int64_t)LCG_MUL + (int64_t)LCG_INC) & (int64_t)LCG_MASK;
}

static ConfigMap build_config_updates(int64_t n) {
    ConfigMap m;
    if (!map_init(&m, INIT_CAP)) {
        exit(1);
    }
    int64_t rng = INITIAL_SEED;
    for (int64_t i = 0; i < n; ++i) {
        rng = next_rng(rng);
        const int64_t k = i % KEY_MOD;
        if (!map_set(&m, k, rng)) {
            free(m.slots);
            exit(1);
        }
    }
    return m;
}

static QueryResult query_hot_keys(const ConfigMap *m) {
    QueryResult out;
    out.v0 = map_get_or(m, QUERY_K0, MISS_SENTINEL);
    out.v1 = map_get_or(m, QUERY_K1, MISS_SENTINEL);
    out.v2 = map_get_or(m, QUERY_K2, MISS_SENTINEL);
    out.v3 = map_get_or(m, QUERY_K3, MISS_SENTINEL);
    out.sum = out.v0 + out.v1 + out.v2 + out.v3;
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
    ConfigMap m = build_config_updates(n);
    const QueryResult r = query_hot_keys(&m);
    free(m.slots);
    printf("n=%" PRId64 " q0=%" PRId64 " q1=%" PRId64 " q2=%" PRId64
           " q3=%" PRId64 " sum=%" PRId64 "\n",
           n, r.v0, r.v1, r.v2, r.v3, r.sum);
    return 0;
}
