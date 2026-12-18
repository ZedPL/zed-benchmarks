/*
 * ump7_perceus_unique - UMP-7 Static Perceus Unique Mutation Loops C11 baseline.
 *
 * Idiomatic C11 baseline matching benchmarks/ump7_perceus_unique/zed/main.zed:
 * - Ref-counted CoW buffer mutated via set/push/pop in a hot unique loop.
 * - Open-addressed hash map updated in place across 64 keys.
 * - Separate shared-alias caller verifying CoW immutability.
 *
 * Usage: ump7_perceus_unique [N] (default N = 32768)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_N = 32768,
    MIN_N = 16,
    MAX_N = 1000000,
    SEED_LEN = 16,
    MUT_MUL = 7,
    MUT_MOD = 997,
    PUSH_MOD = 251,
    MAP_BUCKETS = 64,
    MAP_CAP = 128,
    MAP_KEY_STRIDE = 5,
    MAP_VAL_MUL = 13,
    MAP_VAL_MOD = 1009,
    INIT_CAP = 32
};

typedef struct {
    int64_t rc;
    size_t len;
    size_t cap;
    int64_t *data;
} RcBuf;

static RcBuf *buf_new(size_t cap) {
    RcBuf *b = (RcBuf *)malloc(sizeof(RcBuf));
    if (!b) {
        exit(1);
    }
    b->rc = 1;
    b->len = 0;
    b->cap = cap;
    b->data = (int64_t *)malloc(cap * sizeof(int64_t));
    if (!b->data) {
        free(b);
        exit(1);
    }
    return b;
}

static RcBuf *buf_retain(RcBuf *b) {
    b->rc++;
    return b;
}

static void buf_release(RcBuf *b) {
    if (!b) {
        return;
    }
    b->rc--;
    if (b->rc == 0) {
        free(b->data);
        free(b);
    }
}

static RcBuf *make_seed_buf(void) {
    RcBuf *b = buf_new(INIT_CAP);
    for (int64_t i = 0; i < SEED_LEN; ++i) {
        b->data[b->len++] = i + 1;
    }
    return b;
}

static RcBuf *buf_ensure_unique(RcBuf *b, size_t need_cap) {
    if (b->rc == 1) {
        if (need_cap > b->cap) {
            size_t new_cap = b->cap * 2;
            while (new_cap < need_cap) {
                new_cap *= 2;
            }
            int64_t *next = (int64_t *)realloc(b->data, new_cap * sizeof(int64_t));
            if (!next) {
                exit(1);
            }
            b->data = next;
            b->cap = new_cap;
        }
        return b;
    }
    size_t new_cap = (need_cap > b->cap) ? need_cap : b->cap;
    RcBuf *copy = buf_new(new_cap);
    copy->len = b->len;
    memcpy(copy->data, b->data, b->len * sizeof(int64_t));
    buf_release(b);
    return copy;
}

static RcBuf *mutate_unique_step(RcBuf *xs, int64_t step) {
    xs = buf_ensure_unique(xs, xs->len + 1);
    if (xs->len == 0) {
        xs->data[xs->len++] = step % PUSH_MOD;
        return xs;
    }
    const size_t idx = (size_t)(step % (int64_t)xs->len);
    const int64_t prev = xs->data[idx];
    const int64_t next_val = (prev * MUT_MUL + step + 1) % MUT_MOD;
    xs->data[idx] = next_val;
    xs->data[xs->len++] = (next_val + step) % PUSH_MOD;
    if ((step % 2) == 1) {
        xs->len--;
    }
    return xs;
}

static int64_t sum_buf(const RcBuf *xs) {
    int64_t acc = 0;
    for (size_t i = 0; i < xs->len; ++i) {
        acc += xs->data[i];
    }
    return acc;
}

static int64_t run_unique_array(int64_t n) {
    RcBuf *buf = make_seed_buf();
    for (int64_t i = 0; i < n; ++i) {
        buf = mutate_unique_step(buf, i);
    }
    const int64_t total = sum_buf(buf);
    buf_release(buf);
    return total;
}

typedef struct {
    int64_t key;
    int64_t val;
    uint8_t used;
} MapSlot;

static uint64_t hash_i64(int64_t k) {
    uint64_t x = (uint64_t)k;
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    return x;
}

static int64_t map_get(const MapSlot *slots, int64_t key) {
    size_t idx = (size_t)(hash_i64(key) & (MAP_CAP - 1));
    while (slots[idx].used) {
        if (slots[idx].key == key) {
            return slots[idx].val;
        }
        idx = (idx + 1) & (MAP_CAP - 1);
    }
    return 0;
}

static void map_set(MapSlot *slots, int64_t key, int64_t val) {
    size_t idx = (size_t)(hash_i64(key) & (MAP_CAP - 1));
    while (slots[idx].used && slots[idx].key != key) {
        idx = (idx + 1) & (MAP_CAP - 1);
    }
    slots[idx].used = 1;
    slots[idx].key = key;
    slots[idx].val = val;
}

static int64_t run_unique_map(int64_t n) {
    MapSlot *slots = (MapSlot *)calloc(MAP_CAP, sizeof(MapSlot));
    if (!slots) {
        exit(1);
    }
    for (int64_t i = 0; i < n; ++i) {
        const int64_t k = (i % MAP_BUCKETS) * MAP_KEY_STRIDE + 1;
        const int64_t prev = map_get(slots, k);
        const int64_t next_v = (prev + i * MAP_VAL_MUL + 1) % MAP_VAL_MOD;
        map_set(slots, k, next_v);
    }
    int64_t acc = 0;
    for (int64_t b = 0; b < MAP_BUCKETS; ++b) {
        const int64_t k = b * MAP_KEY_STRIDE + 1;
        acc += map_get(slots, k) * (b + 1);
    }
    free(slots);
    return acc;
}

static void run_shared_cow(int64_t n, int64_t *orig_out, int64_t *mut_out) {
    RcBuf *base = make_seed_buf();
    RcBuf *alias = buf_retain(base);
    RcBuf *mutated = mutate_unique_step(base, n);
    *orig_out = sum_buf(alias);
    *mut_out = sum_buf(mutated);
    buf_release(alias);
    buf_release(mutated);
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
    const int64_t arr_sum = run_unique_array(n);
    const int64_t map_sum = run_unique_map(n);
    int64_t shared_orig = 0;
    int64_t shared_mut = 0;
    run_shared_cow(n, &shared_orig, &shared_mut);
    printf("n=%" PRId64 " arr_sum=%" PRId64 " map_sum=%" PRId64
           " shared_orig=%" PRId64 " shared_mut=%" PRId64 "\n",
           n, arr_sum, map_sum, shared_orig, shared_mut);
    return 0;
}
