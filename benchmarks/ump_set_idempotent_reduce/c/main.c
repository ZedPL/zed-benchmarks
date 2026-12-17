/*
 * ump_set_idempotent_reduce - Law M3 (Idempotent Set Elision) C11 baseline.
 *
 * Idiomatic modular C baseline: build_tag_set inserts n tags (with duplicates)
 * into an open-addressing hash set, and max_and_has_target reduces with max
 * and probes target membership.
 *
 * Usage: ump_set_idempotent_reduce [N] (default N = 16384)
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
    TAG_MUL = 73,
    TAG_ADD = 19,
    TAG_MOD = 4096,
    TARGET_HIT = 20,
    TARGET_MISS = 9999,
    INIT_CAP = 64
};

typedef struct {
    int64_t key;
    uint8_t used;
} Slot;

typedef struct {
    Slot *slots;
    size_t cap;
    size_t len;
} TagSet;

typedef struct {
    int64_t max_val;
    int64_t has_target;
} ReduceResult;

static uint64_t hash_key(int64_t key) {
    uint64_t x = (uint64_t)key;
    x ^= x >> 33;
    x *= UINT64_C(0xFF51AFD7ED558CCD);
    x ^= x >> 33;
    return x;
}

static bool set_init(TagSet *s, size_t cap) {
    s->slots = (Slot *)calloc(cap, sizeof(Slot));
    if (!s->slots) {
        s->cap = 0;
        s->len = 0;
        return false;
    }
    s->cap = cap;
    s->len = 0;
    return true;
}

static bool set_grow(TagSet *s) {
    TagSet next;
    if (!set_init(&next, s->cap * 2)) {
        return false;
    }
    const size_t mask = next.cap - 1;
    for (size_t i = 0; i < s->cap; ++i) {
        if (!s->slots[i].used) {
            continue;
        }
        size_t idx = (size_t)hash_key(s->slots[i].key) & mask;
        while (next.slots[idx].used) {
            idx = (idx + 1) & mask;
        }
        next.slots[idx] = s->slots[i];
        next.len++;
    }
    free(s->slots);
    *s = next;
    return true;
}

static bool set_insert(TagSet *s, int64_t key) {
    if ((s->len + 1) * 10 >= s->cap * 7) {
        if (!set_grow(s)) {
            return false;
        }
    }
    const size_t mask = s->cap - 1;
    size_t idx = (size_t)hash_key(key) & mask;
    while (s->slots[idx].used) {
        if (s->slots[idx].key == key) {
            return true;
        }
        idx = (idx + 1) & mask;
    }
    s->slots[idx].key = key;
    s->slots[idx].used = 1;
    s->len++;
    return true;
}

static bool set_contains(const TagSet *s, int64_t key) {
    const size_t mask = s->cap - 1;
    size_t idx = (size_t)hash_key(key) & mask;
    while (s->slots[idx].used) {
        if (s->slots[idx].key == key) {
            return true;
        }
        idx = (idx + 1) & mask;
    }
    return false;
}

static TagSet build_tag_set(int64_t n) {
    TagSet s;
    if (!set_init(&s, INIT_CAP)) {
        exit(1);
    }
    for (int64_t i = 0; i < n; ++i) {
        const int64_t tag = (i * TAG_MUL + TAG_ADD) % TAG_MOD + 1;
        if (!set_insert(&s, tag)) {
            free(s.slots);
            exit(1);
        }
    }
    return s;
}

static ReduceResult max_and_has_target(const TagSet *s, int64_t q) {
    int64_t mx = 0;
    for (size_t i = 0; i < s->cap; ++i) {
        if (s->slots[i].used && s->slots[i].key > mx) {
            mx = s->slots[i].key;
        }
    }
    ReduceResult out;
    out.max_val = mx;
    out.has_target = set_contains(s, q) ? 1 : 0;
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
    TagSet s = build_tag_set(n);
    const ReduceResult r_hit = max_and_has_target(&s, TARGET_HIT);
    const ReduceResult r_miss = max_and_has_target(&s, TARGET_MISS);
    free(s.slots);
    printf("n=%" PRId64 " max=%" PRId64 " hit=%" PRId64 " miss=%" PRId64 "\n",
           n, r_hit.max_val, r_hit.has_target, r_miss.has_target);
    return 0;
}
