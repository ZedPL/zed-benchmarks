/*
 * ump7_json_parse - UMP-7 Deterministic JSON Parser & Structural Aggregator C11 baseline.
 *
 * Idiomatic C11 baseline matching benchmarks/ump7_json_parse/zed/main.zed:
 * - Synthesizes the identical JSON array of N nested objects into a heap buffer.
 * - Parses every byte structurally and aggregates (objs, arrs, strs, nums, bools, sum).
 *
 * Usage: ump7_json_parse [N] (default N = 8192)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_N = 8192,
    MIN_N = 16,
    MAX_N = 262144,
    SCORE_MUL = 37,
    SCORE_MOD = 1000,
    SCORE_BIAS = 500,
    TAG_BUCKETS = 16,
    ARR_MUL = 13,
    ARR_MOD = 97
};

typedef struct {
    int64_t objs;
    int64_t arrs;
    int64_t strs;
    int64_t nums;
    int64_t bools;
    int64_t int_sum;
} ParseStats;

static char *build_json_corpus(int64_t n, size_t *out_len) {
    size_t cap = (size_t)n * 112 + 32;
    char *buf = (char *)malloc(cap);
    if (!buf) {
        exit(1);
    }
    size_t len = 0;
    buf[len++] = '[';
    for (int64_t i = 0; i < n; ++i) {
        if (len + 160 > cap) {
            cap *= 2;
            char *next = (char *)realloc(buf, cap);
            if (!next) {
                free(buf);
                exit(1);
            }
            buf = next;
        }
        if (i > 0) {
            buf[len++] = ',';
        }
        const int64_t score = (i * SCORE_MUL) % SCORE_MOD - SCORE_BIAS;
        const char *ok_str = ((i % 2) == 0) ? "true" : "false";
        const int64_t a0 = (i * ARR_MUL + 1) % ARR_MOD;
        const int64_t a1 = (i * ARR_MUL + 2) % ARR_MOD;
        const int64_t a2 = (i * ARR_MUL + 3) % ARR_MOD;
        int written = snprintf(
            buf + len,
            cap - len,
            "{\"id\":%" PRId64 ",\"ok\":%s,\"score\":%" PRId64
            ",\"tag\":\"item_%" PRId64 "\\\"x\",\"vals\":[%" PRId64 ",%" PRId64 ",%" PRId64 "]}",
            i + 1, ok_str, score, i % TAG_BUCKETS, a0, a1, a2);
        if (written < 0) {
            free(buf);
            exit(1);
        }
        len += (size_t)written;
    }
    buf[len++] = ']';
    buf[len] = '\0';
    *out_len = len;
    return buf;
}

static size_t scan_json_string(const uint8_t *raw, size_t start, size_t len) {
    size_t p = start + 1;
    int esc = 0;
    while (p < len) {
        const uint8_t b = raw[p++];
        if (esc) {
            esc = 0;
        } else if (b == '\\') {
            esc = 1;
        } else if (b == '"') {
            break;
        }
    }
    return p;
}

static size_t scan_json_int(const uint8_t *raw, size_t start, size_t len, int64_t *val_out) {
    size_t p = start;
    int neg = 0;
    if (p < len && raw[p] == '-') {
        neg = 1;
        p++;
    }
    int64_t acc = 0;
    while (p < len && raw[p] >= '0' && raw[p] <= '9') {
        acc = acc * 10 + (int64_t)(raw[p] - '0');
        p++;
    }
    *val_out = neg ? -acc : acc;
    return p;
}

static ParseStats parse_json_bytes(const uint8_t *raw, size_t len) {
    ParseStats st = {0, 0, 0, 0, 0, 0};
    size_t p = 0;
    while (p < len) {
        const uint8_t b = raw[p];
        if (b == ' ' || b == '\t' || b == '\n' || b == '\r') {
            p++;
        } else if (b == '{') {
            st.objs++;
            p++;
        } else if (b == '[') {
            st.arrs++;
            p++;
        } else if (b == '"') {
            st.strs++;
            p = scan_json_string(raw, p, len);
        } else if (b == '-' || (b >= '0' && b <= '9')) {
            int64_t val = 0;
            p = scan_json_int(raw, p, len, &val);
            st.nums++;
            st.int_sum += val;
        } else if (b == 't') {
            st.bools++;
            p += 4;
        } else if (b == 'f') {
            st.bools++;
            p += 5;
        } else if (b == 'n') {
            p += 4;
        } else {
            p++;
        }
    }
    return st;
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
    size_t len = 0;
    char *corpus = build_json_corpus(n, &len);
    const ParseStats st = parse_json_bytes((const uint8_t *)corpus, len);
    free(corpus);
    printf("n=%" PRId64 " objs=%" PRId64 " arrs=%" PRId64 " strs=%" PRId64
           " nums=%" PRId64 " bools=%" PRId64 " sum=%" PRId64 "\n",
           n, st.objs, st.arrs, st.strs, st.nums, st.bools, st.int_sum);
    return 0;
}
