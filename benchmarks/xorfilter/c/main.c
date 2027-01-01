/*
 * xorfilter - Faithful C11 port of github.com/FastFilter/xorfilter (Xor8 & BinaryFuse8).
 *
 * Implements Daniel Lemire & Thomas Mueller Graf's Xor8 and BinaryFuse8 static
 * membership filters with exact splitmix64/murmur64 hashing, 3-way hypergraph
 * peeling, branchless BinaryFuse8 peeling, reverse fingerprint assignment,
 * full member verification (0 false negatives), 4N non-member probe pass, and
 * 32-bit FNV-1a fingerprint table checksums.
 *
 * Usage: xorfilter [N] (default N = 500000, clamped to 1..=5000000)
 */
#include <inttypes.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_N = 500000,
    MIN_N = 1,
    MAX_N = 5000000,
    MAX_ITERATIONS = 1024,
    PROBE_MULT = 4
};

static const uint64_t KEY_GEN_SEED = UINT64_C(0x123456789ABCDEF0);
static const uint32_t FNV1A_OFFSET_32 = UINT32_C(0x811C9DC5);
static const uint32_t FNV1A_PRIME_32 = UINT32_C(0x01000193);

static inline uint64_t murmur64(uint64_t h) {
    h ^= h >> 33;
    h *= UINT64_C(0xFF51AFD7ED558CCD);
    h ^= h >> 33;
    h *= UINT64_C(0xC4CEB9FE1A85EC53);
    h ^= h >> 33;
    return h;
}

static inline uint64_t splitmix64(uint64_t *seed) {
    *seed += UINT64_C(0x9E3779B97F4A7C15);
    uint64_t z = *seed;
    z = (z ^ (z >> 30)) * UINT64_C(0xBF58476D1CE4E5B9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94D049BB133111EB);
    return z ^ (z >> 31);
}

static inline uint64_t mixsplit(uint64_t key, uint64_t seed) {
    return murmur64(key + seed);
}

static inline uint64_t rotl64(uint64_t n, unsigned int c) {
    return (n << (c & 63U)) | (n >> ((-c) & 63U));
}

static inline uint32_t reduce32(uint32_t hash, uint32_t n) {
    return (uint32_t)(((uint64_t)hash * (uint64_t)n) >> 32);
}

static inline uint64_t fingerprint64(uint64_t hash) {
    return hash ^ (hash >> 32);
}

static inline uint32_t mulhi_u64_u32(uint64_t a, uint32_t b) {
    return (uint32_t)(((__uint128_t)a * (__uint128_t)b) >> 64);
}

static uint32_t fnv1a_bytes(const uint8_t *data, size_t len) {
    uint32_t h = FNV1A_OFFSET_32;
    for (size_t i = 0; i < len; ++i) {
        h ^= (uint32_t)data[i];
        h *= FNV1A_PRIME_32;
    }
    return h;
}

static int cmp_u64(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a;
    uint64_t y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static size_t prune_duplicates(uint64_t *arr, size_t n) {
    if (n <= 1) {
        return n;
    }
    qsort(arr, n, sizeof(uint64_t), cmp_u64);
    size_t pos = 0;
    for (size_t i = 1; i < n; ++i) {
        if (arr[i] != arr[pos]) {
            arr[pos + 1] = arr[i];
            pos += 1;
        }
    }
    return pos + 1;
}

/* ============================ Xor8 ============================ */

typedef struct {
    uint64_t seed;
    uint32_t block_length;
    uint32_t capacity;
    uint8_t *fingerprints;
} Xor8;

typedef struct {
    uint64_t xormask;
    uint32_t count;
} XorSet;

typedef struct {
    uint64_t hash;
    uint32_t index;
} KeyIndex;

static inline uint32_t xor8_geth0(const Xor8 *f, uint64_t hash) {
    return reduce32((uint32_t)hash, f->block_length);
}

static inline uint32_t xor8_geth1(const Xor8 *f, uint64_t hash) {
    return reduce32((uint32_t)rotl64(hash, 21U), f->block_length);
}

static inline uint32_t xor8_geth2(const Xor8 *f, uint64_t hash) {
    return reduce32((uint32_t)rotl64(hash, 42U), f->block_length);
}

static inline bool xor8_contains(const Xor8 *f, uint64_t key) {
    uint64_t hash = mixsplit(key, f->seed);
    uint8_t fp = (uint8_t)fingerprint64(hash);
    uint32_t bl = f->block_length;
    uint32_t h0 = reduce32((uint32_t)hash, bl);
    uint32_t h1 = reduce32((uint32_t)rotl64(hash, 21U), bl) + bl;
    uint32_t h2 = reduce32((uint32_t)rotl64(hash, 42U), bl) + 2U * bl;
    return fp == (uint8_t)(f->fingerprints[h0] ^ f->fingerprints[h1] ^ f->fingerprints[h2]);
}

static size_t xor8_scan_count(KeyIndex *q, const XorSet *sets, uint32_t bl) {
    size_t qsize = 0;
    for (uint32_t i = 0; i < bl; ++i) {
        if (sets[i].count == 1U) {
            q[qsize].index = i;
            q[qsize].hash = sets[i].xormask;
            qsize += 1;
        }
    }
    return qsize;
}

static bool xor8_populate(Xor8 *filter, const uint64_t *keys_in, size_t size_in) {
    if (size_in == 0) {
        return false;
    }
    size_t size = size_in;
    uint64_t *keys_copy = NULL;
    const uint64_t *keys = keys_in;

    uint32_t capacity = 32U + (uint32_t)ceil(1.23 * (double)size);
    capacity = (capacity / 3U) * 3U;
    uint32_t bl = capacity / 3U;

    uint64_t rngcounter = 1;
    filter->seed = splitmix64(&rngcounter);
    filter->block_length = bl;
    filter->capacity = capacity;
    filter->fingerprints = (uint8_t *)calloc(capacity, sizeof(uint8_t));

    KeyIndex *stack = (KeyIndex *)malloc(size * sizeof(KeyIndex));
    KeyIndex *q0 = (KeyIndex *)malloc(bl * sizeof(KeyIndex));
    KeyIndex *q1 = (KeyIndex *)malloc(bl * sizeof(KeyIndex));
    KeyIndex *q2 = (KeyIndex *)malloc(bl * sizeof(KeyIndex));
    XorSet *sets0 = (XorSet *)calloc(bl, sizeof(XorSet));
    XorSet *sets1 = (XorSet *)calloc(bl, sizeof(XorSet));
    XorSet *sets2 = (XorSet *)calloc(bl, sizeof(XorSet));
    if (!filter->fingerprints || !stack || !q0 || !q1 || !q2 || !sets0 || !sets1 || !sets2) {
        free(filter->fingerprints);
        filter->fingerprints = NULL;
        free(stack);
        free(q0);
        free(q1);
        free(q2);
        free(sets0);
        free(sets1);
        free(sets2);
        return false;
    }

    int iterations = 0;
    bool ok = false;
    for (;;) {
        iterations += 1;
        if (iterations > MAX_ITERATIONS) {
            break;
        }
        for (size_t i = 0; i < size; ++i) {
            uint64_t h = mixsplit(keys[i], filter->seed);
            uint32_t h0 = xor8_geth0(filter, h);
            uint32_t h1 = xor8_geth1(filter, h);
            uint32_t h2 = xor8_geth2(filter, h);
            sets0[h0].xormask ^= h;
            sets0[h0].count += 1U;
            sets1[h1].xormask ^= h;
            sets1[h1].count += 1U;
            sets2[h2].xormask ^= h;
            sets2[h2].count += 1U;
        }

        size_t q0_sz = xor8_scan_count(q0, sets0, bl);
        size_t q1_sz = xor8_scan_count(q1, sets1, bl);
        size_t q2_sz = xor8_scan_count(q2, sets2, bl);
        size_t stacksize = 0;

        while (q0_sz + q1_sz + q2_sz > 0) {
            while (q0_sz > 0) {
                q0_sz -= 1;
                KeyIndex ki = q0[q0_sz];
                if (sets0[ki.index].count == 0U) {
                    continue;
                }
                uint64_t h = ki.hash;
                uint32_t h1 = xor8_geth1(filter, h);
                uint32_t h2 = xor8_geth2(filter, h);
                stack[stacksize++] = ki;
                sets1[h1].xormask ^= h;
                sets1[h1].count -= 1U;
                if (sets1[h1].count == 1U) {
                    q1[q1_sz].index = h1;
                    q1[q1_sz].hash = sets1[h1].xormask;
                    q1_sz += 1;
                }
                sets2[h2].xormask ^= h;
                sets2[h2].count -= 1U;
                if (sets2[h2].count == 1U) {
                    q2[q2_sz].index = h2;
                    q2[q2_sz].hash = sets2[h2].xormask;
                    q2_sz += 1;
                }
            }
            while (q1_sz > 0) {
                q1_sz -= 1;
                KeyIndex ki = q1[q1_sz];
                if (sets1[ki.index].count == 0U) {
                    continue;
                }
                uint64_t h = ki.hash;
                uint32_t h0 = xor8_geth0(filter, h);
                uint32_t h2 = xor8_geth2(filter, h);
                ki.index += bl;
                stack[stacksize++] = ki;
                sets0[h0].xormask ^= h;
                sets0[h0].count -= 1U;
                if (sets0[h0].count == 1U) {
                    q0[q0_sz].index = h0;
                    q0[q0_sz].hash = sets0[h0].xormask;
                    q0_sz += 1;
                }
                sets2[h2].xormask ^= h;
                sets2[h2].count -= 1U;
                if (sets2[h2].count == 1U) {
                    q2[q2_sz].index = h2;
                    q2[q2_sz].hash = sets2[h2].xormask;
                    q2_sz += 1;
                }
            }
            while (q2_sz > 0) {
                q2_sz -= 1;
                KeyIndex ki = q2[q2_sz];
                if (sets2[ki.index].count == 0U) {
                    continue;
                }
                uint64_t h = ki.hash;
                uint32_t h0 = xor8_geth0(filter, h);
                uint32_t h1 = xor8_geth1(filter, h);
                ki.index += 2U * bl;
                stack[stacksize++] = ki;
                sets0[h0].xormask ^= h;
                sets0[h0].count -= 1U;
                if (sets0[h0].count == 1U) {
                    q0[q0_sz].index = h0;
                    q0[q0_sz].hash = sets0[h0].xormask;
                    q0_sz += 1;
                }
                sets1[h1].xormask ^= h;
                sets1[h1].count -= 1U;
                if (sets1[h1].count == 1U) {
                    q1[q1_sz].index = h1;
                    q1[q1_sz].hash = sets1[h1].xormask;
                    q1_sz += 1;
                }
            }
        }

        if (stacksize == size) {
            ok = true;
            break;
        }
        if (iterations == 10 && !keys_copy) {
            keys_copy = (uint64_t *)malloc(size * sizeof(uint64_t));
            if (!keys_copy) {
                break;
            }
            memcpy(keys_copy, keys, size * sizeof(uint64_t));
            size = prune_duplicates(keys_copy, size);
            keys = keys_copy;
        }
        memset(sets0, 0, bl * sizeof(XorSet));
        memset(sets1, 0, bl * sizeof(XorSet));
        memset(sets2, 0, bl * sizeof(XorSet));
        filter->seed = splitmix64(&rngcounter);
    }

    if (ok) {
        size_t s = size;
        while (s > 0) {
            s -= 1;
            KeyIndex ki = stack[s];
            uint8_t val = (uint8_t)fingerprint64(ki.hash);
            if (ki.index < bl) {
                val ^= filter->fingerprints[xor8_geth1(filter, ki.hash) + bl]
                    ^ filter->fingerprints[xor8_geth2(filter, ki.hash) + 2U * bl];
            } else if (ki.index < 2U * bl) {
                val ^= filter->fingerprints[xor8_geth0(filter, ki.hash)]
                    ^ filter->fingerprints[xor8_geth2(filter, ki.hash) + 2U * bl];
            } else {
                val ^= filter->fingerprints[xor8_geth0(filter, ki.hash)]
                    ^ filter->fingerprints[xor8_geth1(filter, ki.hash) + bl];
            }
            filter->fingerprints[ki.index] = val;
        }
    } else {
        free(filter->fingerprints);
        filter->fingerprints = NULL;
    }

    free(keys_copy);
    free(stack);
    free(q0);
    free(q1);
    free(q2);
    free(sets0);
    free(sets1);
    free(sets2);
    return ok;
}

/* ============================ BinaryFuse8 ============================ */

typedef struct {
    uint64_t seed;
    uint32_t segment_length;
    uint32_t segment_length_mask;
    uint32_t segment_count;
    uint32_t segment_count_length;
    uint32_t array_length;
    uint8_t *fingerprints;
} BinaryFuse8;

static uint32_t bf_calc_segment_length(uint32_t size) {
    if (size == 0U) {
        return 4U;
    }
    int shift = (int)floor(log((double)size) / log(3.33) + 2.25);
    return UINT32_C(1) << shift;
}

static double bf_calc_size_factor(uint32_t size) {
    double f = 0.875 + 0.25 * log(1000000.0) / log((double)size);
    return f > 1.125 ? f : 1.125;
}

static inline void bf8_hashes(
    const BinaryFuse8 *f,
    uint64_t hash,
    uint32_t *h0_out,
    uint32_t *h1_out,
    uint32_t *h2_out
) {
    uint32_t h0 = mulhi_u64_u32(hash, f->segment_count_length);
    uint32_t h1 = h0 + f->segment_length;
    uint32_t h2 = h1 + f->segment_length;
    h1 ^= (uint32_t)(hash >> 18) & f->segment_length_mask;
    h2 ^= (uint32_t)hash & f->segment_length_mask;
    *h0_out = h0;
    *h1_out = h1;
    *h2_out = h2;
}

static inline bool bf8_contains(const BinaryFuse8 *f, uint64_t key) {
    uint64_t hash = mixsplit(key, f->seed);
    uint8_t fp = (uint8_t)fingerprint64(hash);
    uint32_t h0, h1, h2;
    bf8_hashes(f, hash, &h0, &h1, &h2);
    fp ^= f->fingerprints[h0] ^ f->fingerprints[h1] ^ f->fingerprints[h2];
    return fp == 0U;
}

static bool bf8_populate(BinaryFuse8 *filter, const uint64_t *keys_in, size_t size_in) {
    uint32_t size = (uint32_t)size_in;
    uint32_t arity = 3U;
    filter->segment_length = bf_calc_segment_length(size);
    if (filter->segment_length > 262144U) {
        filter->segment_length = 262144U;
    }
    filter->segment_length_mask = filter->segment_length - 1U;

    uint32_t cap_est = 0U;
    if (size > 1U) {
        cap_est = (uint32_t)llround((double)size * bf_calc_size_factor(size));
    }
    uint32_t total_seg = (cap_est + filter->segment_length - 1U) / filter->segment_length;
    if (total_seg < arity) {
        total_seg = arity;
    }
    filter->segment_count = total_seg - (arity - 1U);
    filter->segment_count_length = filter->segment_count * filter->segment_length;
    uint32_t capacity = total_seg * filter->segment_length;
    filter->array_length = capacity;

    uint64_t rngcounter = 1;
    filter->seed = splitmix64(&rngcounter);
    filter->fingerprints = (uint8_t *)calloc(capacity, sizeof(uint8_t));

    uint32_t *alone = (uint32_t *)calloc(capacity, sizeof(uint32_t));
    uint8_t *t2count = (uint8_t *)calloc(capacity, sizeof(uint8_t));
    uint8_t *reverse_h = (uint8_t *)calloc(size > 0 ? size : 1U, sizeof(uint8_t));
    uint64_t *t2hash = (uint64_t *)calloc(capacity, sizeof(uint64_t));
    uint64_t *reverse_order = (uint64_t *)calloc((size_t)size + 1U, sizeof(uint64_t));
    uint32_t max_sp_cap = 4U;
    while (max_sp_cap < (filter->segment_count * 2U + 4U)) {
        max_sp_cap <<= 1U;
    }
    uint32_t *start_pos = (uint32_t *)calloc(max_sp_cap, sizeof(uint32_t));
    if (!filter->fingerprints || !alone || !t2count || !reverse_h || !t2hash || !reverse_order || !start_pos) {
        free(filter->fingerprints);
        filter->fingerprints = NULL;
        free(alone);
        free(t2count);
        free(reverse_h);
        free(t2hash);
        free(reverse_order);
        free(start_pos);
        return false;
    }
    reverse_order[size] = 1U;

    uint64_t *keys_copy = NULL;
    const uint64_t *keys = keys_in;
    int iterations = 0;
    bool ok = false;

    for (;;) {
        iterations += 1;
        if (iterations > MAX_ITERATIONS) {
            break;
        }
        if (size > 4U && size < 1000000U) {
            if ((iterations % 4) == 2) {
                filter->segment_length /= 2U;
                filter->segment_length_mask = filter->segment_length - 1U;
                filter->segment_count = filter->segment_count * 2U + 2U;
                filter->segment_count_length = filter->segment_count * filter->segment_length;
            } else if ((iterations % 4) == 3) {
                filter->segment_length *= 2U;
                filter->segment_length_mask = filter->segment_length - 1U;
                filter->segment_count = filter->segment_count / 2U - 1U;
                filter->segment_count_length = filter->segment_count * filter->segment_length;
            }
        }

        unsigned int block_bits = 1U;
        while ((UINT32_C(1) << block_bits) < filter->segment_count) {
            block_bits += 1U;
        }
        uint32_t block_cnt = UINT32_C(1) << block_bits;
        uint32_t block_mask = block_cnt - 1U;
        for (uint32_t i = 0; i < block_cnt; ++i) {
            start_pos[i] = (uint32_t)(((uint64_t)i * (uint64_t)size) >> block_bits);
        }
        for (uint32_t i = 0; i < size; ++i) {
            uint64_t hash = mixsplit(keys[i], filter->seed);
            uint32_t seg_idx = (uint32_t)(hash >> (64U - block_bits));
            while (reverse_order[start_pos[seg_idx]] != 0U) {
                seg_idx = (seg_idx + 1U) & block_mask;
            }
            reverse_order[start_pos[seg_idx]] = hash;
            start_pos[seg_idx] += 1U;
        }

        int err = 0;
        uint32_t duplicates = 0U;
        for (uint32_t i = 0; i < size; ++i) {
            uint64_t hash = reverse_order[i];
            uint32_t idx1, idx2, idx3;
            bf8_hashes(filter, hash, &idx1, &idx2, &idx3);
            t2count[idx1] = (uint8_t)(t2count[idx1] + 4U);
            t2hash[idx1] ^= hash;
            t2count[idx2] = (uint8_t)((t2count[idx2] + 4U) ^ 1U);
            t2hash[idx2] ^= hash;
            t2count[idx3] = (uint8_t)((t2count[idx3] + 4U) ^ 2U);
            t2hash[idx3] ^= hash;

            if ((t2hash[idx1] & t2hash[idx2] & t2hash[idx3]) == 0U) {
                if ((t2hash[idx1] == 0U && t2count[idx1] == 8U)
                    || (t2hash[idx2] == 0U && t2count[idx2] == 8U)
                    || (t2hash[idx3] == 0U && t2count[idx3] == 8U)) {
                    duplicates += 1U;
                    t2count[idx1] = (uint8_t)(t2count[idx1] - 4U);
                    t2hash[idx1] ^= hash;
                    t2count[idx2] = (uint8_t)((t2count[idx2] - 4U) ^ 1U);
                    t2hash[idx2] ^= hash;
                    t2count[idx3] = (uint8_t)((t2count[idx3] - 4U) ^ 2U);
                    t2hash[idx3] ^= hash;
                }
            }
            if (t2count[idx1] < 4U || t2count[idx2] < 4U || t2count[idx3] < 4U) {
                err = 1;
            }
        }
        if (err == 1) {
            memset(reverse_order, 0, (size_t)size * sizeof(uint64_t));
            memset(t2count, 0, (size_t)capacity * sizeof(uint8_t));
            memset(t2hash, 0, (size_t)capacity * sizeof(uint64_t));
            filter->seed = splitmix64(&rngcounter);
            continue;
        }

        size_t qsize = 0;
        for (uint32_t i = 0; i < capacity; ++i) {
            alone[qsize] = i;
            if ((t2count[i] >> 2) == 1U) {
                qsize += 1;
            }
        }

        uint32_t stacksize = 0U;
        uint32_t seg_len = filter->segment_length;
        uint32_t seg_mask = filter->segment_length_mask;
        uint32_t seg_len_to_minus_2x = seg_len ^ (uint32_t)(-(int32_t)(2U * seg_len));

        while (qsize > 0) {
            qsize -= 1;
            uint32_t idx = alone[qsize];
            if ((t2count[idx] >> 2) == 1U) {
                uint64_t hash = t2hash[idx];
                uint8_t found = t2count[idx] & 3U;
                reverse_h[stacksize] = found;
                reverse_order[stacksize] = hash;
                stacksize += 1U;

                uint32_t h01 = (uint32_t)(hash >> 18) & seg_mask;
                uint32_t h02 = (uint32_t)hash & seg_mask;

                uint32_t is0 = -(uint32_t)((uint8_t)(found - 1U) >> 7);
                uint32_t is1 = -(uint32_t)(found & 1U);
                uint32_t is2 = -(uint32_t)(found >> 1);

                uint32_t other1 = idx + (seg_len ^ (seg_len_to_minus_2x & is2));
                uint32_t other2 = idx - (seg_len ^ (seg_len_to_minus_2x & is0));

                other1 ^= (h01 & ~is2) ^ (h02 & ~is0);
                other2 ^= (h01 & ~is0) ^ (h02 & ~is1);

                uint8_t f1 = (uint8_t)((is0 & 1U) | (is1 & 2U));
                uint8_t f2 = (uint8_t)((is0 & 2U) | (is2 & 1U));

                alone[qsize] = other1;
                if ((t2count[other1] >> 2) == 2U) {
                    qsize += 1;
                }
                t2count[other1] = (uint8_t)((t2count[other1] - 4U) ^ f1);
                t2hash[other1] ^= hash;

                alone[qsize] = other2;
                if ((t2count[other2] >> 2) == 2U) {
                    qsize += 1;
                }
                t2count[other2] = (uint8_t)((t2count[other2] - 4U) ^ f2);
                t2hash[other2] ^= hash;
            }
        }

        if (stacksize + duplicates == size) {
            size = stacksize;
            ok = true;
            break;
        } else if (duplicates > 0U && !keys_copy) {
            keys_copy = (uint64_t *)malloc((size_t)size * sizeof(uint64_t));
            if (!keys_copy) {
                break;
            }
            memcpy(keys_copy, keys, (size_t)size * sizeof(uint64_t));
            size = (uint32_t)prune_duplicates(keys_copy, (size_t)size);
            keys = keys_copy;
        }
        memset(reverse_order, 0, (size_t)size * sizeof(uint64_t));
        memset(t2count, 0, (size_t)capacity * sizeof(uint8_t));
        memset(t2hash, 0, (size_t)capacity * sizeof(uint64_t));
        filter->seed = splitmix64(&rngcounter);
    }

    if (ok && size > 0U) {
        uint32_t h012[5];
        for (int64_t i = (int64_t)size - 1; i >= 0; --i) {
            uint64_t hash = reverse_order[i];
            uint8_t xor2 = (uint8_t)fingerprint64(hash);
            bf8_hashes(filter, hash, &h012[0], &h012[1], &h012[2]);
            h012[3] = h012[0];
            h012[4] = h012[1];
            uint8_t found = reverse_h[i];
            filter->fingerprints[h012[found]] = (uint8_t)(
                xor2 ^ filter->fingerprints[h012[found + 1U]] ^ filter->fingerprints[h012[found + 2U]]
            );
        }
    } else if (!ok) {
        free(filter->fingerprints);
        filter->fingerprints = NULL;
    }

    free(keys_copy);
    free(alone);
    free(t2count);
    free(reverse_h);
    free(t2hash);
    free(reverse_order);
    free(start_pos);
    return ok;
}

int main(int argc, char **argv) {
    size_t n = DEFAULT_N;
    if (argc > 1) {
        long long parsed = strtoll(argv[1], NULL, 10);
        if (parsed < MIN_N) {
            parsed = MIN_N;
        }
        if (parsed > MAX_N) {
            parsed = MAX_N;
        }
        n = (size_t)parsed;
    }

    size_t n_probes = n * PROBE_MULT;
    uint64_t *keys = (uint64_t *)malloc(n * sizeof(uint64_t));
    uint64_t *probes = (uint64_t *)malloc(n_probes * sizeof(uint64_t));
    if (!keys || !probes) {
        free(keys);
        free(probes);
        return 1;
    }

    uint64_t rng = KEY_GEN_SEED;
    for (size_t i = 0; i < n; ++i) {
        keys[i] = splitmix64(&rng);
    }
    for (size_t i = 0; i < n_probes; ++i) {
        probes[i] = splitmix64(&rng);
    }

    Xor8 x8;
    if (!xor8_populate(&x8, keys, n)) {
        free(keys);
        free(probes);
        return 2;
    }
    size_t xor8_hits = 0;
    for (size_t i = 0; i < n; ++i) {
        if (xor8_contains(&x8, keys[i])) {
            xor8_hits += 1;
        }
    }
    size_t xor8_fp = 0;
    for (size_t i = 0; i < n_probes; ++i) {
        if (xor8_contains(&x8, probes[i])) {
            xor8_fp += 1;
        }
    }
    uint32_t xor8_chk = fnv1a_bytes(x8.fingerprints, x8.capacity);

    BinaryFuse8 bf8;
    if (!bf8_populate(&bf8, keys, n)) {
        free(x8.fingerprints);
        free(keys);
        free(probes);
        return 3;
    }
    size_t bf8_hits = 0;
    for (size_t i = 0; i < n; ++i) {
        if (bf8_contains(&bf8, keys[i])) {
            bf8_hits += 1;
        }
    }
    size_t bf8_fp = 0;
    for (size_t i = 0; i < n_probes; ++i) {
        if (bf8_contains(&bf8, probes[i])) {
            bf8_fp += 1;
        }
    }
    uint32_t bf8_chk = fnv1a_bytes(bf8.fingerprints, bf8.array_length);

    printf(
        "n=%zu xor8_cap=%" PRIu32 " xor8_hits=%zu xor8_fp=%zu xor8_chk=%08" PRIx32
        " bf8_cap=%" PRIu32 " bf8_hits=%zu bf8_fp=%zu bf8_chk=%08" PRIx32 "\n",
        n, x8.capacity, xor8_hits, xor8_fp, xor8_chk,
        bf8.array_length, bf8_hits, bf8_fp, bf8_chk
    );

    free(bf8.fingerprints);
    free(x8.fingerprints);
    free(keys);
    free(probes);
    return 0;
}
