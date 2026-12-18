/*
 * dsa_common.h - Shared tracked heap allocator, deterministic LCG, FNV-1a,
 * and open-addressing Robin-Hood hash table for benchmarks/dsa_shootout.
 */
#ifndef DSA_COMMON_H
#define DSA_COMMON_H

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define LCG_MUL INT64_C(1103515245)
#define LCG_INC INT64_C(12345)
#define LCG_MASK INT64_C(0x7FFFFFFF)
#define FNV1A_OFFSET UINT32_C(0x811C9DC5)
#define FNV1A_PRIME UINT32_C(0x01000193)
#define INF_DIST INT64_C(100000000000)
#define MASK56 UINT64_C(0x00FFFFFFFFFFFFFF)

typedef struct {
    uint64_t total_alloc_bytes;
    uint64_t live_bytes;
    uint64_t peak_bytes;
    uint64_t live_blocks;
} MemStats;

static MemStats g_mem = {0, 0, 0, 0};

static void *xmalloc(size_t bytes) {
    void *p = malloc(bytes ? bytes : 1);
    if (!p) {
        fprintf(stderr, "oom\n");
        exit(1);
    }
    g_mem.total_alloc_bytes += (uint64_t)bytes;
    g_mem.live_bytes += (uint64_t)bytes;
    if (g_mem.live_bytes > g_mem.peak_bytes) {
        g_mem.peak_bytes = g_mem.live_bytes;
    }
    g_mem.live_blocks += 1;
    return p;
}

static void *xcalloc(size_t n, size_t sz) {
    size_t bytes = n * sz;
    void *p = calloc(n ? n : 1, sz ? sz : 1);
    if (!p) {
        fprintf(stderr, "oom\n");
        exit(1);
    }
    g_mem.total_alloc_bytes += (uint64_t)bytes;
    g_mem.live_bytes += (uint64_t)bytes;
    if (g_mem.live_bytes > g_mem.peak_bytes) {
        g_mem.peak_bytes = g_mem.live_bytes;
    }
    g_mem.live_blocks += 1;
    return p;
}

static void *xrealloc(void *ptr, size_t old_bytes, size_t new_bytes) {
    void *p = realloc(ptr, new_bytes ? new_bytes : 1);
    if (!p) {
        fprintf(stderr, "oom\n");
        exit(1);
    }
    if (!ptr) {
        g_mem.live_blocks += 1;
    }
    g_mem.total_alloc_bytes += (uint64_t)new_bytes;
    g_mem.live_bytes = g_mem.live_bytes - (uint64_t)old_bytes + (uint64_t)new_bytes;
    if (g_mem.live_bytes > g_mem.peak_bytes) {
        g_mem.peak_bytes = g_mem.live_bytes;
    }
    return p;
}

static void xfree(void *ptr, size_t bytes) {
    if (!ptr) {
        return;
    }
    free(ptr);
    g_mem.live_bytes -= (uint64_t)bytes;
    g_mem.live_blocks -= 1;
}

static inline int64_t next_rng(int64_t *s) {
    *s = (*s * LCG_MUL + LCG_INC) & LCG_MASK;
    return *s;
}

static inline uint32_t fnv1a_step(uint32_t h, int64_t v) {
    return (h ^ (uint32_t)(v & 0xFF)) * FNV1A_PRIME;
}

typedef struct {
    int64_t key;
    int64_t val;
    uint32_t dist;
    uint8_t used;
} RhSlot;

typedef struct {
    RhSlot *slots;
    size_t cap;
    size_t len;
} RhMap;

static inline uint64_t mix_u64(int64_t k) {
    uint64_t x = (uint64_t)k;
    x ^= x >> 30;
    x *= UINT64_C(0xBF58476D1CE4E5B9);
    x ^= x >> 27;
    x *= UINT64_C(0x94D049BB133111EB);
    x ^= x >> 31;
    return x;
}

static void rh_init(RhMap *m, size_t init_cap) {
    size_t cap = 16;
    while (cap < init_cap) {
        cap <<= 1;
    }
    m->slots = (RhSlot *)xcalloc(cap, sizeof(RhSlot));
    m->cap = cap;
    m->len = 0;
}

static void rh_free(RhMap *m) {
    xfree(m->slots, m->cap * sizeof(RhSlot));
    m->slots = NULL;
    m->cap = 0;
    m->len = 0;
}

static void rh_set_no_grow(RhMap *m, int64_t key, int64_t val) {
    size_t mask = m->cap - 1;
    size_t idx = (size_t)mix_u64(key) & mask;
    RhSlot cur = {key, val, 0, 1};
    for (;;) {
        RhSlot *slot = &m->slots[idx];
        if (!slot->used) {
            *slot = cur;
            m->len += 1;
            return;
        }
        if (slot->key == cur.key) {
            slot->val = cur.val;
            return;
        }
        if (slot->dist < cur.dist) {
            RhSlot tmp = *slot;
            *slot = cur;
            cur = tmp;
        }
        cur.dist += 1;
        idx = (idx + 1) & mask;
    }
}

static void rh_grow(RhMap *m) {
    size_t old_cap = m->cap;
    RhSlot *old_slots = m->slots;
    size_t new_cap = old_cap << 1;
    m->slots = (RhSlot *)xcalloc(new_cap, sizeof(RhSlot));
    m->cap = new_cap;
    m->len = 0;
    for (size_t i = 0; i < old_cap; ++i) {
        if (old_slots[i].used) {
            rh_set_no_grow(m, old_slots[i].key, old_slots[i].val);
        }
    }
    xfree(old_slots, old_cap * sizeof(RhSlot));
}

static void rh_set(RhMap *m, int64_t key, int64_t val) {
    if ((m->len + 1) * 10 > m->cap * 7) {
        rh_grow(m);
    }
    rh_set_no_grow(m, key, val);
}

static int rh_get(const RhMap *m, int64_t key, int64_t *out) {
    size_t mask = m->cap - 1;
    size_t idx = (size_t)mix_u64(key) & mask;
    uint32_t dist = 0;
    for (;;) {
        const RhSlot *slot = &m->slots[idx];
        if (!slot->used || dist > slot->dist) {
            return 0;
        }
        if (slot->key == key) {
            *out = slot->val;
            return 1;
        }
        dist += 1;
        idx = (idx + 1) & mask;
    }
}

#endif /* DSA_COMMON_H */
