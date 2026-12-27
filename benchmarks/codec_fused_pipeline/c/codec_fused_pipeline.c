/*
 * codec_fused_pipeline — Idiomatic naive C11 (-O3 -march=native) reference.
 *
 * Modular 4-stage framed telemetry pipeline:
 *   Stage 1 (decode_packets): LEB128 varint + header/checksum decode -> Packet[]
 *   Stage 2 (validate_packets): tag + checksum verification -> valid Packet[]
 *   Stage 3 (filter_and_normalize): priority/threshold filter -> int64_t[]
 *   Stage 4 (aggregate_stats): count, sum, min, max, rolling hash
 *
 * Idiomatic C11 allocates intermediate arrays between pipeline stages.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_N = 65536,
    MIN_N = 8,
    MAX_N = 1000000,
    VAL_MOD = 1000000,
    KEEP_THRESH = 100000,
    HASH_MOD = 1000000007
};

typedef struct {
    int64_t tag;
    int64_t val;
    int64_t flags;
    int64_t checksum;
} Packet;

typedef struct {
    int64_t valid_count;
    int64_t kept_count;
    int64_t sum_norm;
    int64_t min_norm;
    int64_t max_norm;
    int64_t rolling_hash;
    size_t inter_heap_bytes;
} Stats;

static uint8_t *build_framed_stream(int64_t n, size_t *out_len) {
    uint8_t *buf = (uint8_t *)malloc((size_t)n * 6U);
    size_t pos = 0;
    for (int64_t p = 0; p < n; p++) {
        int64_t tag = (p * 13 + 7) % 4;
        int64_t val = (p * 3719 + 911) % VAL_MOD;
        int64_t flags = (p * 5 + 3) % 16;
        int64_t chk = (tag * 31 + (val % 251) + flags * 7) % 256;
        if (tag == 3) {
            chk = (chk + 1) % 256;
        }
        buf[pos++] = (uint8_t)tag;
        int64_t v = val;
        for (;;) {
            uint8_t byte = (uint8_t)(v & 0x7F);
            v >>= 7;
            if (v > 0) {
                buf[pos++] = (uint8_t)(byte | 0x80);
            } else {
                buf[pos++] = byte;
                break;
            }
        }
        buf[pos++] = (uint8_t)flags;
        buf[pos++] = (uint8_t)chk;
    }
    *out_len = pos;
    return buf;
}

static Packet *stage1_decode(const uint8_t *raw, size_t raw_len, int64_t max_n, int64_t *out_n) {
    Packet *pkts = (Packet *)malloc((size_t)max_n * sizeof(Packet));
    size_t pos = 0;
    int64_t count = 0;
    while (pos < raw_len && count < max_n) {
        int64_t tag = raw[pos++];
        int64_t val = 0;
        int64_t shift = 0;
        while (pos < raw_len) {
            uint8_t b = raw[pos++];
            val += ((int64_t)(b & 0x7F)) << shift;
            if ((b & 0x80) == 0) {
                break;
            }
            shift += 7;
        }
        int64_t flags = (pos < raw_len) ? raw[pos++] : 0;
        int64_t chk = (pos < raw_len) ? raw[pos++] : 0;
        pkts[count].tag = tag;
        pkts[count].val = val;
        pkts[count].flags = flags;
        pkts[count].checksum = chk;
        count++;
    }
    *out_n = count;
    return pkts;
}

static Packet *stage2_validate(const Packet *decoded, int64_t n, int64_t *out_valid) {
    Packet *valid = (Packet *)malloc((size_t)(n > 0 ? n : 1) * sizeof(Packet));
    int64_t vcount = 0;
    for (int64_t i = 0; i < n; i++) {
        int64_t exp_chk = (decoded[i].tag * 31 + (decoded[i].val % 251) + decoded[i].flags * 7) % 256;
        if (decoded[i].tag < 3 && decoded[i].checksum == exp_chk) {
            valid[vcount++] = decoded[i];
        }
    }
    *out_valid = vcount;
    return valid;
}

static int64_t *stage3_filter_normalize(const Packet *valid, int64_t valid_n, int64_t *out_kept) {
    int64_t *norms = (int64_t *)malloc((size_t)(valid_n > 0 ? valid_n : 1) * sizeof(int64_t));
    int64_t kept = 0;
    for (int64_t i = 0; i < valid_n; i++) {
        if ((valid[i].flags & 1) == 1 && valid[i].val >= KEEP_THRESH) {
            norms[kept++] = (valid[i].val * (valid[i].tag + 2)) / 3 + valid[i].flags;
        }
    }
    *out_kept = kept;
    return norms;
}

static Stats run_bench(int64_t n) {
    size_t raw_len = 0;
    uint8_t *raw = build_framed_stream(n, &raw_len);

    int64_t dec_n = 0;
    Packet *decoded = stage1_decode(raw, raw_len, n, &dec_n);
    int64_t valid_n = 0;
    Packet *valid = stage2_validate(decoded, dec_n, &valid_n);
    int64_t kept_n = 0;
    int64_t *norms = stage3_filter_normalize(valid, valid_n, &kept_n);

    Stats s;
    s.valid_count = valid_n;
    s.kept_count = kept_n;
    s.sum_norm = 0;
    s.min_norm = (kept_n > 0) ? norms[0] : 0;
    s.max_norm = (kept_n > 0) ? norms[0] : 0;
    s.rolling_hash = 17;
    for (int64_t i = 0; i < kept_n; i++) {
        int64_t v = norms[i];
        s.sum_norm += v;
        if (v < s.min_norm) s.min_norm = v;
        if (v > s.max_norm) s.max_norm = v;
        s.rolling_hash = (s.rolling_hash * 31 + (v % 100003)) % HASH_MOD;
    }
    s.inter_heap_bytes = (size_t)n * sizeof(Packet)
        + (size_t)(dec_n > 0 ? dec_n : 1) * sizeof(Packet)
        + (size_t)(valid_n > 0 ? valid_n : 1) * sizeof(int64_t);

    free(norms);
    free(valid);
    free(decoded);
    free(raw);
    return s;
}

static int run_tests(void) {
    Stats s8 = run_bench(8);
    Stats s64 = run_bench(64);
    Stats s512 = run_bench(512);
    if (s8.valid_count != 6 || s64.valid_count != 48 || s512.valid_count != 384) {
        fprintf(stderr, "TEST_FAIL valid counts\n");
        return 1;
    }
    printf("TEST_PASS h8=%lld h64=%lld h512=%lld\n",
           (long long)s8.rolling_hash, (long long)s64.rolling_hash, (long long)s512.rolling_hash);
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--test") == 0) {
        return run_tests();
    }
    int64_t n = DEFAULT_N;
    int show_mem = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--mem") == 0) {
            show_mem = 1;
        } else {
            long long parsed = atoll(argv[i]);
            if (parsed >= MIN_N && parsed <= MAX_N) {
                n = (int64_t)parsed;
            }
        }
    }
    Stats s = run_bench(n);
    if (show_mem) {
        printf("n=%lld valid=%lld kept=%lld sum=%lld min=%lld max=%lld hash=%lld inter_heap_bytes=%zu\n",
               (long long)n, (long long)s.valid_count, (long long)s.kept_count,
               (long long)s.sum_norm, (long long)s.min_norm, (long long)s.max_norm,
               (long long)s.rolling_hash, s.inter_heap_bytes);
    } else {
        printf("n=%lld valid=%lld kept=%lld sum=%lld min=%lld max=%lld hash=%lld\n",
               (long long)n, (long long)s.valid_count, (long long)s.kept_count,
               (long long)s.sum_norm, (long long)s.min_norm, (long long)s.max_norm,
               (long long)s.rolling_hash);
    }
    return 0;
}
