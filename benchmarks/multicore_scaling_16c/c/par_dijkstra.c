/*
 * par_dijkstra (C11 pthreads baseline) — 16-shard binary-heap Dijkstra shortest paths.
 * Matches benchmarks/multicore_scaling_16c/zed/par_dijkstra.zed bit-for-bit.
 */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_NODES = 2048,
    TEST_NODES = 128,
    MIN_NODES = 16,
    MAX_NODES = 65536,
    NUM_SHARDS = 16,
    INF_DIST = 1000000000,
    W_MOD = 64,
    CHK_MULT = 31
};

static const uint64_t MASK56 = 72057594037927935ULL;

typedef struct {
    int64_t reachable;
    int64_t dist_sum;
    int64_t max_dist;
    uint64_t chk;
} ShardOut;

typedef struct {
    int lo;
    int hi;
    int nodes;
    ShardOut *outs;
} WorkerArg;

static int parse_nodes(const char *s, int fallback) {
    if (!s || !*s) return fallback;
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (end == s) return fallback;
    if (v < MIN_NODES) return MIN_NODES;
    if (v > MAX_NODES) return MAX_NODES;
    return (int)v;
}

static void heap_push(int *hnode, int64_t *hdist, int *hlen, int u, int64_t d) {
    int i = (*hlen)++;
    hnode[i] = u;
    hdist[i] = d;
    while (i > 0) {
        int p = (i - 1) >> 1;
        if (hdist[p] <= hdist[i]) break;
        int tn = hnode[p]; hnode[p] = hnode[i]; hnode[i] = tn;
        int64_t td = hdist[p]; hdist[p] = hdist[i]; hdist[i] = td;
        i = p;
    }
}

static void heap_pop(int *hnode, int64_t *hdist, int *hlen, int *out_u, int64_t *out_d) {
    *out_u = hnode[0];
    *out_d = hdist[0];
    int n = --(*hlen);
    if (n == 0) return;
    hnode[0] = hnode[n];
    hdist[0] = hdist[n];
    int i = 0;
    while (1) {
        int l = (i << 1) + 1;
        int r = l + 1;
        int sm = i;
        if (l < n && hdist[l] < hdist[sm]) sm = l;
        if (r < n && hdist[r] < hdist[sm]) sm = r;
        if (sm == i) break;
        int tn = hnode[i]; hnode[i] = hnode[sm]; hnode[sm] = tn;
        int64_t td = hdist[i]; hdist[i] = hdist[sm]; hdist[sm] = td;
        i = sm;
    }
}

static ShardOut run_shard(int sid, int n) {
    int64_t *dist = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    int cap = n * 6 + 16;
    int *hnode = (int *)malloc((size_t)cap * sizeof(int));
    int64_t *hdist = (int64_t *)malloc((size_t)cap * sizeof(int64_t));
    for (int i = 0; i < n; i++) dist[i] = INF_DIST;
    dist[0] = 0;
    int hlen = 0;
    heap_push(hnode, hdist, &hlen, 0, 0);

    while (hlen > 0) {
        int u = 0;
        int64_t du = 0;
        heap_pop(hnode, hdist, &hlen, &u, &du);
        if (du > dist[u]) continue;

        int nbrs[4] = {
            (u + 1) % n,
            (u + 7) % n,
            (u + 29) % n,
            (u * 3 + 11 + sid) % n
        };
        int64_t wgts[4] = {
            ((u * 13 + sid * 7 + 1) % W_MOD) + 1,
            ((u * 17 + sid * 11 + 5) % W_MOD) + 1,
            ((u * 23 + sid * 19 + 9) % W_MOD) + 1,
            ((u * 31 + sid * 29 + 13) % W_MOD) + 1
        };
        for (int e = 0; e < 4; e++) {
            int v = nbrs[e];
            int64_t nd = du + wgts[e];
            if (nd < dist[v]) {
                dist[v] = nd;
                heap_push(hnode, hdist, &hlen, v, nd);
            }
        }
    }

    int64_t reach = 0, dsum = 0, mdist = 0;
    uint64_t chk = 0;
    for (int i = 0; i < n; i++) {
        if (dist[i] < INF_DIST) {
            reach++;
            dsum += dist[i];
            if (dist[i] > mdist) mdist = dist[i];
            chk = (chk * CHK_MULT + (uint64_t)dist[i]) & MASK56;
        }
    }
    free(dist);
    free(hnode);
    free(hdist);
    ShardOut out = {reach, dsum, mdist, chk};
    return out;
}

static void *worker_fn(void *arg) {
    WorkerArg *wa = (WorkerArg *)arg;
    for (int s = wa->lo; s < wa->hi; s++) wa->outs[s] = run_shard(s, wa->nodes);
    return NULL;
}

static int resolve_threads(void) {
    const char *env = getenv("C_THREADS");
    if (!env || !*env) env = getenv("OMP_NUM_THREADS");
    if (!env || !*env) env = getenv("ZED_THREADS");
    int t = (env && *env) ? atoi(env) : 1;
    if (t < 1) t = 1;
    if (t > NUM_SHARDS) t = NUM_SHARDS;
    return t;
}

int main(int argc, char **argv) {
    int nodes = DEFAULT_NODES;
    if (argc >= 2) {
        nodes = (strcmp(argv[1], "--test") == 0) ? TEST_NODES : parse_nodes(argv[1], DEFAULT_NODES);
    }

    int nthreads = resolve_threads();
    ShardOut outs[NUM_SHARDS];
    pthread_t tids[NUM_SHARDS];
    WorkerArg args[NUM_SHARDS];
    int base = NUM_SHARDS / nthreads;
    int rem = NUM_SHARDS % nthreads;
    int cur = 0;
    for (int t = 0; t < nthreads; t++) {
        int cnt = base + (t < rem ? 1 : 0);
        args[t].lo = cur;
        args[t].hi = cur + cnt;
        args[t].nodes = nodes;
        args[t].outs = outs;
        cur += cnt;
    }
    if (nthreads == 1) {
        worker_fn(&args[0]);
    } else {
        for (int t = 0; t < nthreads; t++) pthread_create(&tids[t], NULL, worker_fn, &args[t]);
        for (int t = 0; t < nthreads; t++) pthread_join(tids[t], NULL);
    }

    int64_t reach = 0, dsum = 0, mdist = 0;
    uint64_t chk = 0;
    for (int s = 0; s < NUM_SHARDS; s++) {
        reach += outs[s].reachable;
        dsum += outs[s].dist_sum;
        if (outs[s].max_dist > mdist) mdist = outs[s].max_dist;
        chk = (chk + outs[s].chk) & MASK56;
    }
    printf("shards=%d nodes_per_shard=%d reachable=%lld dist_sum=%lld max_dist=%lld chk=%014llx\n",
           NUM_SHARDS, nodes, (long long)reach, (long long)dsum, (long long)mdist,
           (unsigned long long)chk);
    return 0;
}
