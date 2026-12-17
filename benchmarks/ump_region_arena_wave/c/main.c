/*
 * ump_region_arena_wave - UMP-3B (Wave-Scoped Connected Allocations)
 * C11 baseline.
 *
 * Idiomatic modular C baseline: each wave allocates a WaveNode, WaveHeader,
 * and 8-element heap payload array in build_wave, computes wave_digest, and
 * frees the wave cluster at wave exit.
 *
 * Usage: ump_region_arena_wave [N] (default N = 16384)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 16384,
    MIN_N = 16,
    MAX_N = 1000000,
    PAYLOAD_LEN = 8,
    WEIGHT_MUL = 11,
    WEIGHT_MOD = 97,
    TAG_MUL = 7,
    TAG_MOD = 31,
    ELEM_MUL = 13,
    ELEM_MOD = 251,
    DIGEST_MASK = 0x7FFFFFFF
};

typedef struct {
    int64_t wave_id;
    int64_t weight;
    int64_t tag;
} WaveHeader;

typedef struct {
    WaveHeader *hdr;
    int64_t *payload;
    size_t payload_len;
    int64_t meta_sum;
    int64_t meta_prod;
} WaveNode;

static WaveNode *build_wave(int64_t wave_id) {
    WaveNode *node = (WaveNode *)malloc(sizeof(WaveNode));
    WaveHeader *hdr = (WaveHeader *)malloc(sizeof(WaveHeader));
    int64_t *payload = (int64_t *)malloc((size_t)PAYLOAD_LEN * sizeof(int64_t));
    if (!node || !hdr || !payload) {
        free(payload);
        free(hdr);
        free(node);
        exit(1);
    }
    hdr->wave_id = wave_id;
    hdr->weight = (wave_id * WEIGHT_MUL + 3) % WEIGHT_MOD + 1;
    hdr->tag = (wave_id * TAG_MUL + 1) % TAG_MOD + 1;
    for (int64_t j = 0; j < PAYLOAD_LEN; ++j) {
        payload[j] = (wave_id * ELEM_MUL + j * TAG_MUL + hdr->weight) % ELEM_MOD;
    }
    node->hdr = hdr;
    node->payload = payload;
    node->payload_len = (size_t)PAYLOAD_LEN;
    node->meta_sum = hdr->weight + hdr->tag;
    node->meta_prod = hdr->weight * hdr->tag;
    return node;
}

static int64_t wave_digest(const WaveNode *node) {
    int64_t body_sum = 0;
    for (size_t j = 0; j < node->payload_len; ++j) {
        body_sum += node->payload[j] * ((int64_t)j + 1);
    }
    return (body_sum + node->hdr->wave_id + node->meta_sum + node->meta_prod) &
           (int64_t)DIGEST_MASK;
}

static void free_wave(WaveNode *node) {
    if (!node) {
        return;
    }
    free(node->payload);
    free(node->hdr);
    free(node);
}

static int64_t run_pipeline(int64_t n) {
    int64_t total = 0;
    for (int64_t i = 0; i < n; ++i) {
        WaveNode *w = build_wave(i);
        total = (total + wave_digest(w)) & (int64_t)DIGEST_MASK;
        free_wave(w);
    }
    return total;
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
    const int64_t digest = run_pipeline(n);
    printf("n=%" PRId64 " waves=%" PRId64 " digest=%" PRId64 "\n", n, n, digest);
    return 0;
}
