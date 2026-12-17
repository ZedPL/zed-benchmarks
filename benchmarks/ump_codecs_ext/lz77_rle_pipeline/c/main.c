/*
 * lz77_rle_pipeline - 4-stage RLE + delta decoder with early-exit consumer C11 baseline.
 *
 * Idiomatic modular C11 baseline: separate stage functions allocating and
 * freeing intermediate heap buffers between stages (no manual loop fusion).
 *
 * Usage: lz77_rle_pipeline [N] (default N = 4096)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 4096,
    MIN_N = 16,
    MAX_N = 262144,
    RUN_MOD = 3,
    DELTA_MUL = 29,
    DELTA_ADD = 5,
    DELTA_MOD = 17,
    DELTA_WRAP = 4096,
    DROP_MOD = 4,
    SCALE_MUL = 3,
    SCALE_ADD = 7,
    FIND_THRESH = 9000,
    ANY_THRESH = 11000
};

typedef struct {
    uint8_t *data;
    size_t len;
} ByteBuf;

typedef struct {
    int64_t *data;
    size_t len;
} IntVec;

static ByteBuf build_rle_deltas(int64_t n) {
    const size_t total = (size_t)n * 2;
    uint8_t *buf = (uint8_t *)malloc(total > 0 ? total : 1);
    if (!buf) {
        exit(1);
    }
    for (int64_t i = 0; i < n; ++i) {
        buf[i * 2] = (uint8_t)((i % RUN_MOD) + 1);
        buf[i * 2 + 1] = (uint8_t)(((i * DELTA_MUL + DELTA_ADD) % DELTA_MOD) + 1);
    }
    ByteBuf out = {buf, total};
    return out;
}

static ByteBuf rle_expand(const ByteBuf *raw) {
    const size_t pairs = raw->len / 2;
    size_t total = 0;
    for (size_t i = 0; i < pairs; ++i) {
        const uint8_t cnt = raw->data[i * 2];
        total += (cnt <= 1) ? 1u : (cnt == 2 ? 2u : 3u);
    }
    uint8_t *buf = (uint8_t *)malloc(total > 0 ? total : 1);
    if (!buf) {
        exit(1);
    }
    size_t pos = 0;
    for (size_t i = 0; i < pairs; ++i) {
        const uint8_t cnt = raw->data[i * 2];
        const uint8_t val = raw->data[i * 2 + 1];
        const size_t rep = (cnt <= 1) ? 1u : (cnt == 2 ? 2u : 3u);
        for (size_t r = 0; r < rep; ++r) {
            buf[pos++] = val;
        }
    }
    ByteBuf out = {buf, pos};
    return out;
}

static IntVec delta_decode(const ByteBuf *expanded) {
    int64_t *arr = (int64_t *)malloc((expanded->len > 0 ? expanded->len : 1) * sizeof(int64_t));
    if (!arr) {
        exit(1);
    }
    int64_t cur = 0;
    for (size_t i = 0; i < expanded->len; ++i) {
        cur = (cur + (int64_t)expanded->data[i]) % DELTA_WRAP;
        arr[i] = cur;
    }
    IntVec out = {arr, expanded->len};
    return out;
}

static IntVec transform_deltas(const IntVec *vals) {
    int64_t *arr = (int64_t *)malloc((vals->len > 0 ? vals->len : 1) * sizeof(int64_t));
    if (!arr) {
        exit(1);
    }
    size_t count = 0;
    for (size_t i = 0; i < vals->len; ++i) {
        if (vals->data[i] % DROP_MOD != 0) {
            arr[count++] = vals->data[i] * SCALE_MUL + SCALE_ADD;
        }
    }
    IntVec out = {arr, count};
    return out;
}

static void summarize_stream(const IntVec *mapped, int64_t *out_flag,
                             int64_t *out_wit, int64_t *out_sum) {
    int64_t wit = -1;
    for (size_t i = 0; i < mapped->len; ++i) {
        if (mapped->data[i] > FIND_THRESH) {
            wit = mapped->data[i];
            break;
        }
    }
    int64_t flag = 0;
    for (size_t i = 0; i < mapped->len; ++i) {
        if (mapped->data[i] > ANY_THRESH) {
            flag = 1;
            break;
        }
    }
    int64_t sum = 0;
    for (size_t i = 0; i < mapped->len; ++i) {
        sum += mapped->data[i];
    }
    *out_flag = flag;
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
    ByteBuf raw = build_rle_deltas(n);
    ByteBuf expanded = rle_expand(&raw);
    free(raw.data);
    IntVec deltas = delta_decode(&expanded);
    free(expanded.data);
    IntVec mapped = transform_deltas(&deltas);
    free(deltas.data);
    int64_t flag = 0;
    int64_t wit = -1;
    int64_t total = 0;
    summarize_stream(&mapped, &flag, &wit, &total);
    printf("n=%" PRId64 " flag=%" PRId64 " wit=%" PRId64 " sum=%" PRId64 "\n",
           n, flag, wit, total);
    free(mapped.data);
    return 0;
}
