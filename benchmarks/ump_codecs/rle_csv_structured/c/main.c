/*
 * rle_csv_structured - 4-stage RLE CSV record codec C11 baseline.
 *
 * Idiomatic modular C11 baseline: separate stage functions allocating and
 * freeing intermediate heap buffers/arrays between stages.
 *
 * Usage: rle_csv_structured [N] (default N = 4096)
 */
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 4096,
    MIN_N = 16,
    MAX_N = 262144,
    ACTIVE_MOD = 3,
    DIGIT_MOD = 9,
    RUN_MOD = 3,
    RUN_BASE = 2
};

typedef struct {
    uint8_t *data;
    size_t len;
} ByteBuf;

typedef struct {
    bool active;
    int64_t revenue;
} Row;

typedef struct {
    Row *data;
    size_t len;
} RowVec;

static ByteBuf build_rle_csv(int64_t n) {
    const size_t total = (size_t)n * 10;
    uint8_t *buf = (uint8_t *)malloc(total > 0 ? total : 1);
    if (!buf) {
        exit(1);
    }
    size_t k = 0;
    for (int64_t i = 0; i < n; ++i) {
        const uint8_t flag = (i % ACTIVE_MOD != 0) ? (uint8_t)'1' : (uint8_t)'0';
        const uint8_t d_hi = (uint8_t)('1' + (i * 7 + 3) % DIGIT_MOD);
        const uint8_t run_len = (uint8_t)(RUN_BASE + (i % RUN_MOD));
        const uint8_t d_lo = (uint8_t)('0' + (i * 11 + 5) % 10);
        buf[k++] = 1; buf[k++] = flag;
        buf[k++] = 1; buf[k++] = (uint8_t)',';
        buf[k++] = run_len; buf[k++] = d_hi;
        buf[k++] = 1; buf[k++] = d_lo;
        buf[k++] = 1; buf[k++] = (uint8_t)'\n';
    }
    ByteBuf out = {buf, total};
    return out;
}

static ByteBuf rle_expand(const ByteBuf *compressed) {
    const size_t pairs = compressed->len / 2;
    size_t out_len = 0;
    for (size_t i = 0; i < pairs; ++i) {
        out_len += compressed->data[i * 2];
    }
    uint8_t *buf = (uint8_t *)malloc(out_len > 0 ? out_len : 1);
    if (!buf) {
        exit(1);
    }
    size_t k = 0;
    for (size_t i = 0; i < pairs; ++i) {
        const uint8_t cnt = compressed->data[i * 2];
        const uint8_t b = compressed->data[i * 2 + 1];
        for (uint8_t r = 0; r < cnt; ++r) {
            buf[k++] = b;
        }
    }
    ByteBuf out = {buf, out_len};
    return out;
}

static RowVec bytes_to_records(const ByteBuf *csv) {
    size_t cap = 16;
    size_t len = 0;
    Row *arr = (Row *)malloc(cap * sizeof(Row));
    if (!arr) {
        exit(1);
    }
    bool in_rev = false;
    bool active = false;
    int64_t rev = 0;
    for (size_t i = 0; i < csv->len; ++i) {
        const uint8_t b = csv->data[i];
        if (b == (uint8_t)',') {
            in_rev = true;
        } else if (b == (uint8_t)'\n') {
            if (len == cap) {
                cap *= 2;
                Row *next = (Row *)realloc(arr, cap * sizeof(Row));
                if (!next) {
                    free(arr);
                    exit(1);
                }
                arr = next;
            }
            arr[len].active = active;
            arr[len].revenue = rev;
            len++;
            in_rev = false;
            active = false;
            rev = 0;
        } else if (!in_rev) {
            active = (b == (uint8_t)'1');
        } else if (b >= (uint8_t)'0' && b <= (uint8_t)'9') {
            rev = rev * 10 + (int64_t)(b - (uint8_t)'0');
        }
    }
    RowVec out = {arr, len};
    return out;
}

static RowVec filter_active_rows(const RowVec *rows) {
    Row *arr = (Row *)malloc((rows->len > 0 ? rows->len : 1) * sizeof(Row));
    if (!arr) {
        exit(1);
    }
    size_t len = 0;
    for (size_t i = 0; i < rows->len; ++i) {
        if (rows->data[i].active) {
            arr[len++] = rows->data[i];
        }
    }
    RowVec out = {arr, len};
    return out;
}

static int64_t fold_revenue(const RowVec *rows) {
    int64_t sum = 0;
    for (size_t i = 0; i < rows->len; ++i) {
        sum += rows->data[i].revenue;
    }
    return sum;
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
    ByteBuf compressed = build_rle_csv(n);
    ByteBuf csv = rle_expand(&compressed);
    free(compressed.data);
    RowVec rows = bytes_to_records(&csv);
    free(csv.data);
    RowVec active = filter_active_rows(&rows);
    const size_t total_rows = rows.len;
    free(rows.data);
    const int64_t rev = fold_revenue(&active);
    printf("n=%" PRId64 " rows=%zu active=%zu rev=%" PRId64 "\n",
           n, total_rows, active.len, rev);
    free(active.data);
    return 0;
}
