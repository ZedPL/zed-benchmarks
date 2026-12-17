/*
 * varint_protobuf_pipeline - 4-stage LEB128 varint protobuf decoder C11 baseline.
 *
 * Idiomatic modular C11 baseline: separate stage functions allocating and
 * freeing intermediate heap buffers between stages (no manual loop fusion).
 *
 * Usage: varint_protobuf_pipeline [N] (default N = 4096)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 4096,
    MIN_N = 16,
    MAX_N = 262144,
    KIND_COUNT = 4,
    TARGET_KIND = 2,
    TAG_SHIFT = 8,
    VAL_MUL = 197,
    VAL_ADD = 29,
    VAL_MOD = 16384,
    VARINT_BASE = 128,
    VARINT_MASK = 127,
    VARINT_CONT = 128,
    VARINT_MAX_BYTES = 8
};

typedef struct {
    uint8_t *data;
    size_t len;
} ByteBuf;

typedef struct {
    int64_t *data;
    size_t len;
} IntVec;

typedef struct {
    int64_t kind;
    int64_t wire_type;
    int64_t value;
} Metric;

typedef struct {
    Metric *data;
    size_t len;
} MetricVec;

static ByteBuf build_raw_protobuf(int64_t n) {
    const size_t cap = (size_t)n * 3 + 1;
    uint8_t *buf = (uint8_t *)malloc(cap);
    if (!buf) {
        exit(1);
    }
    size_t k = 0;
    for (int64_t i = 0; i < n; ++i) {
        const uint8_t kind = (uint8_t)((i % KIND_COUNT) + 1);
        const uint8_t tag = (uint8_t)(kind * TAG_SHIFT);
        const int64_t val = (i * VAL_MUL + VAL_ADD) % VAL_MOD;
        buf[k++] = tag;
        if (val < VARINT_BASE) {
            buf[k++] = (uint8_t)val;
        } else {
            buf[k++] = (uint8_t)((val & VARINT_MASK) | VARINT_CONT);
            buf[k++] = (uint8_t)(val / VARINT_BASE);
        }
    }
    ByteBuf out = {buf, k};
    return out;
}

static IntVec decode_varints(const ByteBuf *raw) {
    int64_t *arr = (int64_t *)malloc((raw->len > 0 ? raw->len : 1) * sizeof(int64_t));
    if (!arr) {
        exit(1);
    }
    size_t count = 0;
    size_t pos = 0;
    while (pos < raw->len) {
        int64_t acc = 0;
        int64_t mult = 1;
        for (int step = 0; step < VARINT_MAX_BYTES && pos < raw->len; ++step) {
            const uint8_t b = raw->data[pos++];
            acc += (int64_t)(b & VARINT_MASK) * mult;
            mult *= VARINT_BASE;
            if (b < VARINT_CONT) {
                break;
            }
        }
        arr[count++] = acc;
    }
    IntVec out = {arr, count};
    return out;
}

static MetricVec parse_pb_records(const IntVec *vals) {
    const size_t pairs = vals->len / 2;
    Metric *arr = (Metric *)malloc((pairs > 0 ? pairs : 1) * sizeof(Metric));
    if (!arr) {
        exit(1);
    }
    for (size_t i = 0; i < pairs; ++i) {
        const int64_t tag = vals->data[i * 2];
        const int64_t value = vals->data[i * 2 + 1];
        arr[i].kind = tag / TAG_SHIFT;
        arr[i].wire_type = tag % TAG_SHIFT;
        arr[i].value = value;
    }
    MetricVec out = {arr, pairs};
    return out;
}

static void fold_sum(const MetricVec *records, int64_t target_kind,
                     int64_t *out_matched, int64_t *out_sum) {
    Metric *kept = (Metric *)malloc((records->len > 0 ? records->len : 1) * sizeof(Metric));
    if (!kept) {
        exit(1);
    }
    size_t m = 0;
    for (size_t i = 0; i < records->len; ++i) {
        if (records->data[i].kind == target_kind) {
            kept[m++] = records->data[i];
        }
    }
    int64_t sum = 0;
    for (size_t i = 0; i < m; ++i) {
        sum += kept[i].value;
    }
    free(kept);
    *out_matched = (int64_t)m;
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
    ByteBuf raw = build_raw_protobuf(n);
    IntVec vals = decode_varints(&raw);
    free(raw.data);
    MetricVec records = parse_pb_records(&vals);
    free(vals.data);
    int64_t matched = 0;
    int64_t total = 0;
    fold_sum(&records, TARGET_KIND, &matched, &total);
    printf("n=%" PRId64 " records=%zu matched=%" PRId64 " sum=%" PRId64 "\n",
           n, records.len, matched, total);
    free(records.data);
    return 0;
}
