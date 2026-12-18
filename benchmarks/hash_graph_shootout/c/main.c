// hash_graph_shootout — C11 reference for Robin-Hood open-addressing hash table +
// CSR-graph BFS + fixed-point iterative PageRank power iteration.
//
// Compile: gcc -std=c11 -O3 -march=native -flto -ffp-contract=off -Wall -Wextra -Werror c/main.c -o bench_c

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 8192,
    MIN_N = 16,
    MAX_N = 262144,
    OUT_DEGREE = 4,
    PR_ITERS = 20,
    PR_SCALE = 1000000,
    PR_DAMP_NUM = 85,
    PR_DAMP_DEN = 100,
    LCG_MUL = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 2147483647,
    RH_SEED = 1337,
    GRAPH_SEED = 42,
    VAL_MASK = 1048575,
    CHK_MUL = 31,
    HASH_MUL = 2654435761LL,
    HASH_SHIFT = 16,
    DEL_STRIDE = 4
};

static const int64_t MASK56 = 72057594037927935LL;

static inline int64_t next_lcg(int64_t rng) {
    return (rng * LCG_MUL + LCG_INC) & LCG_MASK;
}

static inline int64_t hash_slot(int64_t key, int64_t mask) {
    int64_t h = (key * HASH_MUL) & LCG_MASK;
    return ((h / HASH_SHIFT) ^ h) & mask;
}

static int64_t next_pow2_cap(int64_t n) {
    int64_t cap = 16;
    while (cap < n * 2) {
        cap *= 2;
    }
    return cap;
}

typedef struct {
    int64_t inserted;
    int64_t deleted;
    int64_t hits;
    int64_t chk;
} RhResult;

static int64_t rh_insert(
    int64_t *keys, int64_t *vals, int64_t *dists, int64_t mask, int64_t key, int64_t val
) {
    int64_t idx = hash_slot(key, mask);
    int64_t k = key;
    int64_t v = val;
    int64_t d = 0;
    for (;;) {
        int64_t sd = dists[idx];
        if (sd < 0) {
            keys[idx] = k;
            vals[idx] = v;
            dists[idx] = d;
            return 1;
        }
        if (keys[idx] == k) {
            vals[idx] = v;
            return 0;
        }
        if (d > sd) {
            int64_t tk = keys[idx];
            int64_t tv = vals[idx];
            keys[idx] = k;
            vals[idx] = v;
            dists[idx] = d;
            k = tk;
            v = tv;
            d = sd;
        }
        idx = (idx + 1) & mask;
        d += 1;
    }
}

static int64_t rh_delete(int64_t *keys, int64_t *vals, int64_t *dists, int64_t mask, int64_t key) {
    int64_t idx = hash_slot(key, mask);
    int64_t d = 0;
    for (;;) {
        int64_t sd = dists[idx];
        if (sd < 0 || d > sd) {
            return 0;
        }
        if (keys[idx] == key) {
            int64_t cur = idx;
            for (;;) {
                int64_t nxt = (cur + 1) & mask;
                int64_t nd = dists[nxt];
                if (nd <= 0) {
                    dists[cur] = -1;
                    return 1;
                }
                keys[cur] = keys[nxt];
                vals[cur] = vals[nxt];
                dists[cur] = nd - 1;
                cur = nxt;
            }
        }
        idx = (idx + 1) & mask;
        d += 1;
    }
}

static int64_t rh_lookup(
    const int64_t *keys, const int64_t *vals, const int64_t *dists, int64_t mask, int64_t key
) {
    int64_t idx = hash_slot(key, mask);
    int64_t d = 0;
    for (;;) {
        int64_t sd = dists[idx];
        if (sd < 0 || d > sd) {
            return -1;
        }
        if (keys[idx] == key) {
            return vals[idx];
        }
        idx = (idx + 1) & mask;
        d += 1;
    }
}

static RhResult run_robin_hood(int64_t n) {
    int64_t cap = next_pow2_cap(n);
    int64_t mask = cap - 1;
    int64_t *keys = (int64_t *)calloc((size_t)cap, sizeof(int64_t));
    int64_t *vals = (int64_t *)calloc((size_t)cap, sizeof(int64_t));
    int64_t *dists = (int64_t *)malloc((size_t)cap * sizeof(int64_t));
    if (!keys || !vals || !dists) {
        free(keys);
        free(vals);
        free(dists);
        exit(1);
    }
    for (int64_t i = 0; i < cap; ++i) {
        dists[i] = -1;
    }

    int64_t key_span = n * 4;
    int64_t rng = RH_SEED;
    int64_t inserted = 0;
    for (int64_t i = 0; i < n; ++i) {
        rng = next_lcg(rng);
        int64_t key = ((rng / HASH_SHIFT) % key_span) + 1;
        int64_t val = (rng * CHK_MUL + i * 17) & VAL_MASK;
        inserted += rh_insert(keys, vals, dists, mask, key, val);
    }

    rng = RH_SEED;
    int64_t deleted = 0;
    for (int64_t i = 0; i < n; ++i) {
        rng = next_lcg(rng);
        int64_t key = ((rng / HASH_SHIFT) % key_span) + 1;
        if (i % DEL_STRIDE == 0) {
            deleted += rh_delete(keys, vals, dists, mask, key);
        }
    }

    rng = RH_SEED;
    int64_t hits = 0;
    int64_t chk = 0;
    for (int64_t i = 0; i < n * 2; ++i) {
        rng = next_lcg(rng);
        int64_t key = ((rng / HASH_SHIFT) % key_span) + 1;
        int64_t found = rh_lookup(keys, vals, dists, mask, key);
        if (found >= 0) {
            hits += 1;
            chk = (chk * CHK_MUL + found + 1) & MASK56;
        } else {
            chk = (chk * CHK_MUL + 7) & MASK56;
        }
    }

    free(keys);
    free(vals);
    free(dists);
    RhResult out = {inserted, deleted, hits, chk};
    return out;
}

typedef struct {
    int64_t bfs_reach;
    int64_t bfs_max;
    int64_t bfs_sum;
    int64_t pr_max;
    int64_t pr_chk;
} GraphResult;

static GraphResult run_csr_bfs_pagerank(int64_t n) {
    int64_t m = n * OUT_DEGREE;
    int64_t *row_ptr = (int64_t *)malloc((size_t)(n + 1) * sizeof(int64_t));
    int64_t *col_idx = (int64_t *)malloc((size_t)m * sizeof(int64_t));
    int64_t *dist = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    int64_t *queue = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    int64_t *rank = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    int64_t *next_rank = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    if (!row_ptr || !col_idx || !dist || !queue || !rank || !next_rank) {
        exit(1);
    }

    int64_t rng = GRAPH_SEED;
    for (int64_t u = 0; u < n; ++u) {
        row_ptr[u] = u * OUT_DEGREE;
        int64_t v0 = (u + 1 >= n) ? 0 : u + 1;
        int64_t alt = (u + 2 >= n) ? (u + 2 - n) : u + 2;
        rng = next_lcg(rng);
        int64_t rv1 = (rng / HASH_SHIFT) % n;
        int64_t v1 = (rv1 == u) ? alt : rv1;
        rng = next_lcg(rng);
        int64_t rv2 = (rng / HASH_SHIFT) % n;
        int64_t v2 = (rv2 == u) ? alt : rv2;
        rng = next_lcg(rng);
        int64_t rv3 = (rng / HASH_SHIFT) % n;
        int64_t v3 = (rv3 == u) ? alt : rv3;
        int64_t base = u * OUT_DEGREE;
        col_idx[base] = v0;
        col_idx[base + 1] = v1;
        col_idx[base + 2] = v2;
        col_idx[base + 3] = v3;
        dist[u] = -1;
        rank[u] = PR_SCALE;
    }
    row_ptr[n] = m;

    dist[0] = 0;
    queue[0] = 0;
    int64_t head = 0;
    int64_t tail = 1;
    int64_t bfs_reach = 1;
    int64_t bfs_max = 0;
    int64_t bfs_sum = 0;
    while (head < tail) {
        int64_t u = queue[head++];
        int64_t du = dist[u];
        int64_t start = row_ptr[u];
        int64_t end = row_ptr[u + 1];
        for (int64_t e = start; e < end; ++e) {
            int64_t v = col_idx[e];
            if (dist[v] < 0) {
                int64_t nd = du + 1;
                dist[v] = nd;
                queue[tail++] = v;
                bfs_reach += 1;
                if (nd > bfs_max) {
                    bfs_max = nd;
                }
                bfs_sum += nd;
            }
        }
    }

    int64_t base_rank = (PR_SCALE * (PR_DAMP_DEN - PR_DAMP_NUM)) / PR_DAMP_DEN;
    for (int64_t iter = 0; iter < PR_ITERS; ++iter) {
        for (int64_t i = 0; i < n; ++i) {
            next_rank[i] = base_rank;
        }
        for (int64_t u = 0; u < n; ++u) {
            int64_t start = row_ptr[u];
            int64_t end = row_ptr[u + 1];
            int64_t deg = end - start;
            if (deg > 0) {
                int64_t share = (rank[u] * PR_DAMP_NUM) / (PR_DAMP_DEN * deg);
                for (int64_t e = start; e < end; ++e) {
                    int64_t v = col_idx[e];
                    next_rank[v] += share;
                }
            }
        }
        int64_t *tmp = rank;
        rank = next_rank;
        next_rank = tmp;
    }

    int64_t pr_max = 0;
    int64_t pr_chk = 0;
    for (int64_t u = 0; u < n; ++u) {
        int64_t r = rank[u];
        if (r > pr_max) {
            pr_max = r;
        }
        pr_chk = (pr_chk * CHK_MUL + r) & MASK56;
    }

    free(row_ptr);
    free(col_idx);
    free(dist);
    free(queue);
    free(rank);
    free(next_rank);
    GraphResult out = {bfs_reach, bfs_max, bfs_sum, pr_max, pr_chk};
    return out;
}

int main(int argc, char **argv) {
    int64_t n = DEFAULT_N;
    if (argc > 1) {
        long long parsed = strtoll(argv[1], NULL, 10);
        if (parsed > 0) {
            n = (int64_t)parsed;
        }
    }
    if (n < MIN_N) {
        n = MIN_N;
    }
    if (n > MAX_N) {
        n = MAX_N;
    }

    RhResult rh = run_robin_hood(n);
    GraphResult gr = run_csr_bfs_pagerank(n);
    printf(
        "n=%" PRId64 " rh_ins=%" PRId64 " rh_del=%" PRId64 " rh_hits=%" PRId64 " rh_chk=%014" PRIx64
        " bfs_reach=%" PRId64 " bfs_max=%" PRId64 " bfs_sum=%" PRId64 " pr_max=%" PRId64
        " pr_chk=%014" PRIx64 "\n",
        n,
        rh.inserted,
        rh.deleted,
        rh.hits,
        (uint64_t)rh.chk,
        gr.bfs_reach,
        gr.bfs_max,
        gr.bfs_sum,
        gr.pr_max,
        (uint64_t)gr.pr_chk
    );
    return 0;
}
