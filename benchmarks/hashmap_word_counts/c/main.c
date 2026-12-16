/*
 * hashmap_word_counts - High-churn open-addressing hash table insert, lookup,
 * update, and frequency-histogram fold (idiomatic C11 baseline).
 * Usage: hashmap_word_counts [N] (default N = 16384)
 */
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 16384,
    MAX_N = 2000000,
    KEY_SPACE_DIV = 4,
    MIN_KEY_SPACE = 16,
    HOT_SPAN_DIV = 8,
    PCT_MOD = 100,
    HOT_KEY_PCT = 35,
    DELTA_SPAN = 7,
    LCG_MUL = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 0x7FFFFFFF,
    EVENT_SEED = 314159265,
    HIST_LOW_MAX = 5,
    HIST_MID_MAX = 20,
    INIT_CAP = 64
};

static const uint32_t FNV1A_OFFSET_32 = UINT32_C(0x811C9DC5);
static const uint32_t FNV1A_PRIME_32 = UINT32_C(0x01000193);

typedef struct {
    int64_t key;
    int64_t val;
    uint8_t used;
} Entry;

typedef struct {
    Entry *slots;
    size_t cap;
    size_t len;
} HashMap;

static uint64_t hash_key(int64_t key) {
    uint64_t x = (uint64_t)key;
    x ^= x >> 33;
    x *= UINT64_C(0xFF51AFD7ED558CCD);
    x ^= x >> 33;
    return x;
}

static bool hm_init(HashMap *hm, size_t cap) {
    hm->slots = (Entry *)calloc(cap, sizeof(Entry));
    if (!hm->slots) {
        hm->cap = 0;
        hm->len = 0;
        return false;
    }
    hm->cap = cap;
    hm->len = 0;
    return true;
}

static void hm_free(HashMap *hm) {
    free(hm->slots);
    hm->slots = NULL;
    hm->cap = 0;
    hm->len = 0;
}

static bool hm_grow(HashMap *hm) {
    size_t new_cap = hm->cap * 2;
    Entry *new_slots = (Entry *)calloc(new_cap, sizeof(Entry));
    if (!new_slots) {
        return false;
    }
    size_t mask = new_cap - 1;
    for (size_t i = 0; i < hm->cap; ++i) {
        if (hm->slots[i].used) {
            size_t idx = (size_t)(hash_key(hm->slots[i].key) & mask);
            while (new_slots[idx].used) {
                idx = (idx + 1) & mask;
            }
            new_slots[idx] = hm->slots[i];
        }
    }
    free(hm->slots);
    hm->slots = new_slots;
    hm->cap = new_cap;
    return true;
}

static int64_t hm_get(const HashMap *hm, int64_t key) {
    size_t mask = hm->cap - 1;
    size_t idx = (size_t)(hash_key(key) & mask);
    while (hm->slots[idx].used) {
        if (hm->slots[idx].key == key) {
            return hm->slots[idx].val;
        }
        idx = (idx + 1) & mask;
    }
    return 0;
}

static bool hm_set(HashMap *hm, int64_t key, int64_t val) {
    if ((hm->len + 1) * 10 >= hm->cap * 7) {
        if (!hm_grow(hm)) {
            return false;
        }
    }
    size_t mask = hm->cap - 1;
    size_t idx = (size_t)(hash_key(key) & mask);
    while (hm->slots[idx].used) {
        if (hm->slots[idx].key == key) {
            hm->slots[idx].val = val;
            return true;
        }
        idx = (idx + 1) & mask;
    }
    hm->slots[idx].key = key;
    hm->slots[idx].val = val;
    hm->slots[idx].used = 1;
    hm->len += 1;
    return true;
}

static int64_t next_rng(int64_t *state) {
    *state = (*state * (int64_t)LCG_MUL + (int64_t)LCG_INC) & (int64_t)LCG_MASK;
    return *state;
}

static uint32_t fnv1a_step(uint32_t h, int64_t v) {
    return (h ^ (uint32_t)(v & 0xFF)) * FNV1A_PRIME_32;
}

static bool run_events(
    HashMap *hm,
    int64_t n,
    int64_t key_space,
    int64_t hot_span,
    int64_t *unique_out,
    int64_t *hits_out
) {
    int64_t rng = EVENT_SEED;
    int64_t unique = 0;
    int64_t hits = 0;
    for (int64_t i = 0; i < n; ++i) {
        int64_t s1 = next_rng(&rng);
        int64_t s2 = next_rng(&rng);
        int64_t s3 = next_rng(&rng);
        int64_t key = ((s1 % PCT_MOD) < HOT_KEY_PCT) ? (s2 % hot_span) : (s2 % key_space);
        int64_t delta = (s3 % DELTA_SPAN) + 1;
        int64_t prev = hm_get(hm, key);
        if (!hm_set(hm, key, prev + delta)) {
            return false;
        }
        if (prev == 0) {
            unique += 1;
        } else {
            hits += 1;
        }
    }
    *unique_out = unique;
    *hits_out = hits;
    return true;
}

static void fold_histogram(
    const HashMap *hm,
    int64_t key_space,
    int64_t *total_out,
    int64_t *max_out,
    int64_t *b_low_out,
    int64_t *b_mid_out,
    int64_t *b_high_out,
    uint32_t *chk_out
) {
    int64_t total = 0;
    int64_t max_cnt = 0;
    int64_t b_low = 0;
    int64_t b_mid = 0;
    int64_t b_high = 0;
    uint32_t chk = FNV1A_OFFSET_32;

    for (int64_t k = 0; k < key_space; ++k) {
        int64_t cnt = hm_get(hm, k);
        if (cnt > 0) {
            total += cnt;
            if (cnt > max_cnt) {
                max_cnt = cnt;
            }
            if (cnt <= HIST_LOW_MAX) {
                b_low += 1;
            } else if (cnt <= HIST_MID_MAX) {
                b_mid += 1;
            } else {
                b_high += 1;
            }
            chk = fnv1a_step(fnv1a_step(chk, k), cnt);
        }
    }

    *total_out = total;
    *max_out = max_cnt;
    *b_low_out = b_low;
    *b_mid_out = b_mid;
    *b_high_out = b_high;
    *chk_out = chk;
}

int main(int argc, char **argv) {
    int64_t n = DEFAULT_N;
    if (argc > 1) {
        long long parsed = strtoll(argv[1], NULL, 10);
        if (parsed < 0) {
            parsed = 0;
        }
        if (parsed > MAX_N) {
            parsed = MAX_N;
        }
        n = (int64_t)parsed;
    }

    int64_t key_space = n / KEY_SPACE_DIV;
    if (key_space < MIN_KEY_SPACE) {
        key_space = MIN_KEY_SPACE;
    }
    int64_t hot_span = key_space / HOT_SPAN_DIV;
    if (hot_span < 1) {
        hot_span = 1;
    }

    HashMap hm;
    if (!hm_init(&hm, INIT_CAP)) {
        return 1;
    }

    int64_t unique = 0;
    int64_t hits = 0;
    if (!run_events(&hm, n, key_space, hot_span, &unique, &hits)) {
        hm_free(&hm);
        return 1;
    }

    int64_t total = 0;
    int64_t max_cnt = 0;
    int64_t b_low = 0;
    int64_t b_mid = 0;
    int64_t b_high = 0;
    uint32_t chk = 0;
    fold_histogram(&hm, key_space, &total, &max_cnt, &b_low, &b_mid, &b_high, &chk);

    printf(
        "events=%" PRId64 " unique=%" PRId64 " hits=%" PRId64 " total=%" PRId64
        " max=%" PRId64 " hist=%" PRId64 "/%" PRId64 "/%" PRId64 " chk=%08" PRIx32 "\n",
        n, unique, hits, total, max_cnt, b_low, b_mid, b_high, chk
    );

    hm_free(&hm);
    return 0;
}
