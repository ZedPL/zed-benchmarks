/*
 * par_mergesort (C11 OpenMP baseline) — 16-chunk iterative bottom-up merge sort.
 * Matches benchmarks/multicore_scaling_16c/zed/par_mergesort.zed bit-for-bit.
 */
#include <omp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_N = 131072,
    TEST_N = 1024,
    MIN_N = 16,
    MAX_N = 4000000,
    NUM_CHUNKS = 16,
    LCG_SEED_BASE = 1337,
    CHUNK_SEED_STRIDE = 7919,
    LCG_MULT = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 2147483647,
    KEY_MOD = 999983,
    HASH_MOD = 1000000007
};

typedef struct {
    int64_t min_v;
    int64_t max_v;
    int64_t digest;
    int sorted_ok;
} ChunkOut;

static int parse_n(const char *s, int fallback) {
    if (!s || !*s) return fallback;
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (end == s) return fallback;
    if (v < MIN_N) return MIN_N;
    if (v > MAX_N) return MAX_N;
    return (int)v;
}

static ChunkOut sort_chunk(int cid, int len) {
    int64_t *src = (int64_t *)malloc((size_t)len * sizeof(int64_t));
    int64_t *dst = (int64_t *)malloc((size_t)len * sizeof(int64_t));
    int64_t st = (LCG_SEED_BASE + (int64_t)cid * CHUNK_SEED_STRIDE) & LCG_MASK;
    for (int i = 0; i < len; i++) {
        st = (st * LCG_MULT + LCG_INC) & LCG_MASK;
        src[i] = st % KEY_MOD;
    }

    for (int width = 1; width < len; width <<= 1) {
        for (int lo = 0; lo < len; lo += (width << 1)) {
            int mid = (lo + width < len) ? (lo + width) : len;
            int hi = (lo + (width << 1) < len) ? (lo + (width << 1)) : len;
            int i = lo, j = mid, k = lo;
            while (i < mid && j < hi) {
                if (src[i] <= src[j]) dst[k++] = src[i++];
                else dst[k++] = src[j++];
            }
            while (i < mid) dst[k++] = src[i++];
            while (j < hi) dst[k++] = src[j++];
        }
        int64_t *tmp = src;
        src = dst;
        dst = tmp;
    }

    int sorted_ok = 1;
    int64_t digest = 0;
    for (int i = 0; i < len; i++) {
        if (i > 0 && src[i - 1] > src[i]) sorted_ok = 0;
        digest = (digest + (int64_t)(i + 1) * src[i]) % HASH_MOD;
    }
    ChunkOut out = {src[0], src[len - 1], digest, sorted_ok};
    free(src);
    free(dst);
    return out;
}

int main(int argc, char **argv) {
    int n = DEFAULT_N;
    if (argc >= 2) {
        n = (strcmp(argv[1], "--test") == 0) ? TEST_N : parse_n(argv[1], DEFAULT_N);
    }
    int clen = n / NUM_CHUNKS;
    if (clen < 1) clen = 1;
    int eff_n = clen * NUM_CHUNKS;

    ChunkOut outs[NUM_CHUNKS];
    #pragma omp parallel for schedule(static)
    for (int c = 0; c < NUM_CHUNKS; c++) {
        outs[c] = sort_chunk(c, clen);
    }

    int all_ok = 1;
    int64_t gmin = outs[0].min_v;
    int64_t gmax = outs[0].max_v;
    int64_t gdig = 0;
    for (int c = 0; c < NUM_CHUNKS; c++) {
        if (!outs[c].sorted_ok) all_ok = 0;
        if (outs[c].min_v < gmin) gmin = outs[c].min_v;
        if (outs[c].max_v > gmax) gmax = outs[c].max_v;
        gdig = (gdig + outs[c].digest) % HASH_MOD;
    }
    printf("n=%d chunks=%d sorted_ok=%d min=%lld max=%lld digest=%lld\n",
           eff_n, NUM_CHUNKS, all_ok, (long long)gmin, (long long)gmax, (long long)gdig);
    return 0;
}
