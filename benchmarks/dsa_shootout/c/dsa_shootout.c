/*
 * dsa_shootout.c - Idiomatic C11 (-O3 -march=native) baselines for the
 * Data Structures & Graph Algorithms Shootout:
 *   1. hashmap   : open-addressing Robin-Hood hash table build + overwrite + lookup
 *   2. dynvec    : dynamic array push/pop/sum + flatMap expansion
 *   3. bimap     : static LUT + dynamic bidirectional forward/inverse map lookup
 *   4. mergesort : O(N log N) iterative bottom-up mergesort
 *   5. dijkstra  : sparse weighted directed graph shortest paths (CSR + binary min-heap)
 *
 * Usage: dsa_shootout_c [--test | <workload> [N]] [--mem]
 */
#include "dsa_common.h"
#include <string.h>

/* ==================== 1. Open-Addressing Robin-Hood HashMap ==================== */

static void run_hashmap(int64_t n) {
    int64_t key_space = n / 4;
    if (key_space < 16) {
        key_space = 16;
    }
    int64_t hot_span = key_space / 8;
    if (hot_span < 1) {
        hot_span = 1;
    }
    RhMap map;
    rh_init(&map, 16);
    int64_t rng = 314159265;
    for (int64_t i = 0; i < n; ++i) {
        int64_t s1 = next_rng(&rng);
        int64_t s2 = next_rng(&rng);
        int64_t s3 = next_rng(&rng);
        int64_t key = ((s1 % 100) < 35) ? (s2 % hot_span) : (s2 % key_space);
        int64_t delta = (s3 % 7) + 1;
        int64_t prev = 0;
        rh_get(&map, key, &prev);
        rh_set(&map, key, prev + delta);
    }
    for (int64_t k = 0; k < key_space; ++k) {
        int64_t v = 0;
        if (rh_get(&map, k, &v) && v > 0) {
            rh_set(&map, k, v * 3 + 1);
        }
    }
    int64_t present = 0;
    int64_t total = 0;
    uint32_t chk = FNV1A_OFFSET;
    for (int64_t k = 0; k < key_space; ++k) {
        int64_t v = 0;
        if (rh_get(&map, k, &v) && v > 0) {
            present += 1;
            total += v;
            chk = fnv1a_step(fnv1a_step(chk, k), v);
        }
    }
    rh_free(&map);
    printf("workload=hashmap n=%" PRId64 " present=%" PRId64 " total=%" PRId64 " chk=%08" PRIx32 "\n",
           n, present, total, chk);
}

/* ==================== 2. Dynamic Vector Push/Pop/Sum + flatMap ==================== */

typedef struct {
    int64_t *data;
    size_t len;
    size_t cap;
} I64Vec;

static inline void vec_push(I64Vec *v, int64_t x) {
    if (v->len == v->cap) {
        size_t old_cap = v->cap;
        size_t new_cap = old_cap ? (old_cap * 2) : 16;
        v->data = (int64_t *)xrealloc(v->data, old_cap * sizeof(int64_t), new_cap * sizeof(int64_t));
        v->cap = new_cap;
    }
    v->data[v->len++] = x;
}

static inline int64_t vec_pop(I64Vec *v) {
    return (v->len > 0) ? v->data[--v->len] : 0;
}

static void vec_free(I64Vec *v) {
    xfree(v->data, v->cap * sizeof(int64_t));
    v->data = NULL;
    v->len = 0;
    v->cap = 0;
}

static void run_dynvec(int64_t n) {
    I64Vec xs = {NULL, 0, 0};
    for (int64_t i = 0; i < n; ++i) {
        vec_push(&xs, ((i * 37 + 13) % 1009) + 1);
    }
    int64_t pop_cnt = n / 4;
    int64_t pop_sum = 0;
    for (int64_t i = 0; i < pop_cnt; ++i) {
        pop_sum += vec_pop(&xs);
    }
    I64Vec flat = {NULL, 0, 0};
    for (size_t i = 0; i < xs.len; ++i) {
        int64_t x = xs.data[i];
        vec_push(&flat, x);
        if ((x % 3) != 0) {
            vec_push(&flat, x * 2 + 1);
        }
    }
    int64_t flat_sum = 0;
    uint32_t chk = FNV1A_OFFSET;
    for (size_t i = 0; i < flat.len; ++i) {
        flat_sum += flat.data[i];
        chk = fnv1a_step(chk, flat.data[i]);
    }
    size_t flat_len = flat.len;
    vec_free(&flat);
    vec_free(&xs);
    printf("workload=dynvec n=%" PRId64 " pop_sum=%" PRId64 " flat_len=%zu flat_sum=%" PRId64
           " chk=%08" PRIx32 "\n",
           n, pop_sum, flat_len, flat_sum, chk);
}

/* ==================== 3. BiMap (Static + Dynamic Forward & Inverse) ==================== */

static const int64_t STATIC_FWD[16] = {
    10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25
};

static const int64_t STATIC_INV[26] = {
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
     0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15
};

static int64_t floor_pow2(int64_t x) {
    int64_t p = 16;
    while ((p << 1) <= x) {
        p <<= 1;
    }
    return p;
}

static void run_bimap(int64_t n) {
    int64_t static_acc = 0;
    for (int64_t i = 0; i < n; ++i) {
        int64_t op = i & 15;
        int64_t code = STATIC_FWD[op];
        int64_t back = STATIC_INV[code];
        int64_t code2 = STATIC_FWD[back];
        static_acc += (code2 - 9) * (op + 1);
    }
    int64_t raw_m = n / 4;
    if (raw_m < 16) {
        raw_m = 16;
    }
    int64_t m = floor_pow2(raw_m);
    int64_t mask = m - 1;
    RhMap fwd;
    RhMap inv;
    rh_init(&fwd, 16);
    rh_init(&inv, 16);
    for (int64_t k = 0; k < m; ++k) {
        int64_t v = ((k * INT64_C(2654435761) + 17) & mask);
        rh_set(&fwd, k, v);
        rh_set(&inv, v, k);
    }
    int64_t dyn_acc = 0;
    int64_t ok = 0;
    for (int64_t i = 0; i < n; ++i) {
        int64_t k = (i * 131 + 7) & mask;
        int64_t v = 0;
        int64_t k2 = -1;
        if (rh_get(&fwd, k, &v) && rh_get(&inv, v, &k2)) {
            dyn_acc += k2 + v;
            if (k2 == k) {
                ok += 1;
            }
        }
    }
    rh_free(&inv);
    rh_free(&fwd);
    printf("workload=bimap n=%" PRId64 " m=%" PRId64 " static_acc=%" PRId64 " dyn_acc=%" PRId64
           " ok=%" PRId64 "\n",
           n, m, static_acc, dyn_acc, ok);
}

/* ==================== 4a. O(N log N) Bottom-Up Mergesort ==================== */

static void run_mergesort(int64_t n) {
    int64_t *a = (int64_t *)xmalloc((size_t)n * sizeof(int64_t));
    int64_t *b = (int64_t *)xmalloc((size_t)n * sizeof(int64_t));
    int64_t rng = 42;
    for (int64_t i = 0; i < n; ++i) {
        a[i] = next_rng(&rng) % 1000003;
    }
    int64_t *src = a;
    int64_t *dst = b;
    for (int64_t width = 1; width < n; width <<= 1) {
        for (int64_t lo = 0; lo < n; lo += (width << 1)) {
            int64_t mid = lo + width;
            if (mid > n) {
                mid = n;
            }
            int64_t hi = lo + (width << 1);
            if (hi > n) {
                hi = n;
            }
            int64_t i = lo;
            int64_t j = mid;
            int64_t k = lo;
            while (i < mid && j < hi) {
                if (src[i] <= src[j]) {
                    dst[k++] = src[i++];
                } else {
                    dst[k++] = src[j++];
                }
            }
            while (i < mid) {
                dst[k++] = src[i++];
            }
            while (j < hi) {
                dst[k++] = src[j++];
            }
        }
        int64_t *tmp = src;
        src = dst;
        dst = tmp;
    }
    int sorted = 1;
    uint32_t chk = FNV1A_OFFSET;
    for (int64_t i = 0; i < n; ++i) {
        if (i > 0 && src[i - 1] > src[i]) {
            sorted = 0;
        }
        chk = fnv1a_step(chk, src[i]);
    }
    int64_t first = n > 0 ? src[0] : 0;
    int64_t mid_v = n > 0 ? src[n / 2] : 0;
    int64_t last = n > 0 ? src[n - 1] : 0;
    xfree(b, (size_t)n * sizeof(int64_t));
    xfree(a, (size_t)n * sizeof(int64_t));
    printf("workload=mergesort n=%" PRId64 " sorted=%d first=%" PRId64 " mid=%" PRId64
           " last=%" PRId64 " chk=%08" PRIx32 "\n",
           n, sorted, first, mid_v, last, chk);
}

/* ==================== 4b. Sparse-Graph Dijkstra (Binary Min-Heap) ==================== */

typedef struct {
    int64_t dist;
    int32_t node;
} HeapItem;

typedef struct {
    HeapItem *data;
    size_t len;
    size_t cap;
} MinHeap;

static void heap_push(MinHeap *h, int64_t dist, int32_t node) {
    if (h->len == h->cap) {
        size_t old_cap = h->cap;
        size_t new_cap = old_cap ? (old_cap * 2) : 256;
        h->data = (HeapItem *)xrealloc(h->data, old_cap * sizeof(HeapItem), new_cap * sizeof(HeapItem));
        h->cap = new_cap;
    }
    size_t i = h->len++;
    while (i > 0) {
        size_t p = (i - 1) >> 1;
        if (h->data[p].dist <= dist) {
            break;
        }
        h->data[i] = h->data[p];
        i = p;
    }
    h->data[i].dist = dist;
    h->data[i].node = node;
}

static HeapItem heap_pop(MinHeap *h) {
    HeapItem top = h->data[0];
    HeapItem last = h->data[--h->len];
    size_t i = 0;
    for (;;) {
        size_t l = (i << 1) + 1;
        if (l >= h->len) {
            break;
        }
        size_t r = l + 1;
        size_t best = (r < h->len && h->data[r].dist < h->data[l].dist) ? r : l;
        if (last.dist <= h->data[best].dist) {
            break;
        }
        h->data[i] = h->data[best];
        i = best;
    }
    if (h->len > 0) {
        h->data[i] = last;
    }
    return top;
}

static void run_dijkstra(int64_t n) {
    if (n < 3) {
        n = 3;
    }
    size_t edges = (size_t)n * 4;
    int32_t *to = (int32_t *)xmalloc(edges * sizeof(int32_t));
    int32_t *wt = (int32_t *)xmalloc(edges * sizeof(int32_t));
    int64_t *dist = (int64_t *)xmalloc((size_t)n * sizeof(int64_t));
    int64_t rng = 42;
    for (int64_t u = 0; u < n; ++u) {
        size_t base = (size_t)u * 4;
        to[base] = (int32_t)((u + 1) % n);
        wt[base] = (int32_t)(1 + (next_rng(&rng) % 1000));
        for (size_t e = 1; e < 4; ++e) {
            int64_t v = next_rng(&rng) % n;
            if (v == u) {
                v = (u + 2) % n;
            }
            to[base + e] = (int32_t)v;
            wt[base + e] = (int32_t)(1 + (next_rng(&rng) % 1000));
        }
        dist[u] = INF_DIST;
    }
    MinHeap heap = {NULL, 0, 0};
    dist[0] = 0;
    heap_push(&heap, 0, 0);
    while (heap.len > 0) {
        HeapItem cur = heap_pop(&heap);
        int32_t u = cur.node;
        if (cur.dist > dist[u]) {
            continue;
        }
        size_t base = (size_t)u * 4;
        for (size_t e = 0; e < 4; ++e) {
            int32_t v = to[base + e];
            int64_t nd = cur.dist + (int64_t)wt[base + e];
            if (nd < dist[v]) {
                dist[v] = nd;
                heap_push(&heap, nd, v);
            }
        }
    }
    int64_t reachable = 0;
    int64_t max_dist = 0;
    int64_t sum_dist = 0;
    uint64_t chk = 0;
    for (int64_t v = 0; v < n; ++v) {
        if (dist[v] < INF_DIST) {
            reachable += 1;
            if (dist[v] > max_dist) {
                max_dist = dist[v];
            }
            sum_dist += dist[v];
        }
        chk = (chk * 31 + (uint64_t)dist[v]) & MASK56;
    }
    xfree(heap.data, heap.cap * sizeof(HeapItem));
    xfree(dist, (size_t)n * sizeof(int64_t));
    xfree(wt, edges * sizeof(int32_t));
    xfree(to, edges * sizeof(int32_t));
    printf("workload=dijkstra n=%" PRId64 " edges=%zu reachable=%" PRId64 " max_dist=%" PRId64
           " sum_dist=%" PRId64 " chk=%014" PRIx64 "\n",
           n, edges, reachable, max_dist, sum_dist, chk);
}

int main(int argc, char **argv) {
    int show_mem = 0;
    const char *mode = "all";
    int64_t n = -1;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--mem") == 0) {
            show_mem = 1;
        } else if (strcmp(argv[i], "--test") == 0) {
            mode = "--test";
        } else if (i == 1) {
            mode = argv[i];
        } else if (n < 0) {
            n = strtoll(argv[i], NULL, 10);
        }
    }
    if (strcmp(mode, "--test") == 0) {
        run_hashmap(256);
        run_dynvec(256);
        run_bimap(256);
        run_mergesort(256);
        run_dijkstra(256);
    } else if (strcmp(mode, "hashmap") == 0) {
        run_hashmap(n > 0 ? n : 16384);
    } else if (strcmp(mode, "dynvec") == 0) {
        run_dynvec(n > 0 ? n : 16384);
    } else if (strcmp(mode, "bimap") == 0) {
        run_bimap(n > 0 ? n : 16384);
    } else if (strcmp(mode, "mergesort") == 0) {
        run_mergesort(n > 0 ? n : 8192);
    } else if (strcmp(mode, "dijkstra") == 0) {
        run_dijkstra(n > 0 ? n : 4096);
    } else if (strcmp(mode, "all") == 0) {
        run_hashmap(16384);
        run_dynvec(16384);
        run_bimap(16384);
        run_mergesort(8192);
        run_dijkstra(4096);
    } else {
        fprintf(stderr, "unknown workload: %s\n", mode);
        return 2;
    }
    if (show_mem) {
        fprintf(stderr,
                "MEM_JSON {\"total_alloc_bytes\":%" PRIu64 ",\"peak_bytes\":%" PRIu64
                ",\"live_bytes\":%" PRIu64 ",\"live_blocks\":%" PRIu64 "}\n",
                g_mem.total_alloc_bytes, g_mem.peak_bytes, g_mem.live_bytes, g_mem.live_blocks);
    }
    return (g_mem.live_blocks == 0 && g_mem.live_bytes == 0) ? 0 : 4;
}
