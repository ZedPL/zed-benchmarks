/*
 * stream_multi_stage_decoder - Multi-stage stream decoder with early-exit quantifiers C11 baseline.
 *
 * Idiomatic modular C11 baseline: separate stage functions allocating and freeing
 * intermediate arrays between filter, decode, and consumer stages.
 *
 * Usage: stream_multi_stage_decoder [N] (default N = 16384)
 */
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 16384,
    MIN_N = 16,
    MAX_N = 1000000,
    GEN_MUL = 37,
    GEN_ADD = 13,
    GEN_MOD = 1009,
    VALID_MOD = 3,
    DROP_MOD = 5,
    DECODE_MUL = 7,
    DECODE_ADD = 11,
    FIND_THRESH = 6000,
    ANY_THRESH = 6500,
    FLAG_ANY = 1,
    FLAG_ALL = 2,
    NOT_FOUND = -1
};

typedef struct {
    int64_t *data;
    size_t len;
} IntVec;

static IntVec generate_packets(int64_t n) {
    int64_t *arr = (int64_t *)malloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    if (!arr) {
        exit(1);
    }
    for (int64_t i = 0; i < n; ++i) {
        arr[i] = (i * GEN_MUL + GEN_ADD) % GEN_MOD + 1;
    }
    IntVec out = {arr, (size_t)n};
    return out;
}

static IntVec filter_valid(const IntVec *raw) {
    int64_t *arr = (int64_t *)malloc((raw->len > 0 ? raw->len : 1) * sizeof(int64_t));
    if (!arr) {
        exit(1);
    }
    size_t k = 0;
    for (size_t i = 0; i < raw->len; ++i) {
        if (raw->data[i] % VALID_MOD != 0) {
            arr[k++] = raw->data[i];
        }
    }
    IntVec out = {arr, k};
    return out;
}

static IntVec decode_payloads(const IntVec *valid) {
    int64_t *arr = (int64_t *)malloc((valid->len > 0 ? valid->len : 1) * sizeof(int64_t));
    if (!arr) {
        exit(1);
    }
    size_t k = 0;
    for (size_t i = 0; i < valid->len; ++i) {
        if (valid->data[i] % DROP_MOD != 0) {
            arr[k++] = valid->data[i] * DECODE_MUL + DECODE_ADD;
        }
    }
    IntVec out = {arr, k};
    return out;
}

static void consume_stream(const IntVec *decoded, int64_t *out_flags,
                           int64_t *out_wit, int64_t *out_sum) {
    int64_t wit = NOT_FOUND;
    for (size_t i = 0; i < decoded->len; ++i) {
        if (decoded->data[i] > FIND_THRESH) {
            wit = decoded->data[i];
            break;
        }
    }
    bool has_hi = false;
    for (size_t i = 0; i < decoded->len; ++i) {
        if (decoded->data[i] > ANY_THRESH) {
            has_hi = true;
            break;
        }
    }
    bool all_pos = true;
    for (size_t i = 0; i < decoded->len; ++i) {
        if (decoded->data[i] <= 0) {
            all_pos = false;
            break;
        }
    }
    int64_t sum = 0;
    for (size_t i = 0; i < decoded->len; ++i) {
        sum += decoded->data[i];
    }
    *out_flags = (has_hi ? FLAG_ANY : 0) + (all_pos ? FLAG_ALL : 0);
    *out_wit = wit;
    *out_sum = sum;
}

static int64_t parse_arg(const char *s) {
    if (!s || !*s) {
        return DEFAULT_N;
    }
    char *end = NULL;
    long long v = strtoll(s, &end, 10);
    if (end == s || v < 0) {
        return DEFAULT_N;
    }
    if (v > MAX_N) {
        return MAX_N;
    }
    return (int64_t)v;
}

int main(int argc, char **argv) {
    int64_t n = (argc > 1) ? parse_arg(argv[1]) : DEFAULT_N;
    if (n < MIN_N) {
        n = MIN_N;
    }
    IntVec raw = generate_packets(n);
    IntVec valid = filter_valid(&raw);
    free(raw.data);
    IntVec decoded = decode_payloads(&valid);
    free(valid.data);
    int64_t flags = 0;
    int64_t wit = 0;
    int64_t total = 0;
    consume_stream(&decoded, &flags, &wit, &total);
    printf("n=%" PRId64 " flags=%" PRId64 " wit=%" PRId64 " sum=%" PRId64 "\n",
           n, flags, wit, total);
    free(decoded.data);
    return 0;
}
