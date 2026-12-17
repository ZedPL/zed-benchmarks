/*
 * ump_utf8_bytes_pipeline - Bytes/ASCII Slice, Filter, Transform & FNV-1a
 * Checksum C11 baseline.
 *
 * Idiomatic modular C baseline: allocates raw buffer, slices interior window,
 * allocates filtered buffer, allocates uppercased buffer, folds FNV-1a, and
 * frees all intermediate heap buffers.
 *
 * Usage: ump_utf8_bytes_pipeline [N] (default N = 16384)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 16384,
    MIN_N = 16,
    MAX_N = 1000000,
    ASCII_SPACE = 32,
    PRINTABLE_SPAN = 95,
    GEN_MUL = 29,
    GEN_ADD = 11,
    TRIM_DIV = 16,
    KEEP_MIN = 48,
    KEEP_MAX = 122,
    ASCII_LOWER_A = 97,
    ASCII_LOWER_Z = 122,
    ASCII_CASE_DELTA = 32
};

static const uint32_t FNV1A_OFFSET_32 = UINT32_C(0x811C9DC5);
static const uint32_t FNV1A_PRIME_32 = UINT32_C(0x01000193);

typedef struct {
    uint8_t *data;
    size_t len;
} ByteBuf;

static ByteBuf build_ascii_bytes(int64_t n) {
    uint8_t *buf = (uint8_t *)malloc((size_t)n);
    if (!buf) {
        exit(1);
    }
    for (int64_t i = 0; i < n; ++i) {
        buf[i] = (uint8_t)(ASCII_SPACE + (i * GEN_MUL + GEN_ADD) % PRINTABLE_SPAN);
    }
    ByteBuf out = {buf, (size_t)n};
    return out;
}

static ByteBuf filter_window(const ByteBuf *raw) {
    const size_t trim = raw->len / (size_t)TRIM_DIV;
    const size_t end = raw->len - trim;
    const size_t win_len = (end > trim) ? (end - trim) : 0;
    uint8_t *out = (uint8_t *)malloc(win_len > 0 ? win_len : 1);
    if (!out) {
        exit(1);
    }
    size_t k = 0;
    for (size_t i = trim; i < end; ++i) {
        const uint8_t b = raw->data[i];
        if (b >= KEEP_MIN && b <= KEEP_MAX) {
            out[k++] = b;
        }
    }
    ByteBuf res = {out, k};
    return res;
}

static ByteBuf uppercase_bytes(const ByteBuf *src) {
    uint8_t *out = (uint8_t *)malloc(src->len > 0 ? src->len : 1);
    if (!out) {
        exit(1);
    }
    for (size_t i = 0; i < src->len; ++i) {
        uint8_t b = src->data[i];
        if (b >= ASCII_LOWER_A && b <= ASCII_LOWER_Z) {
            b = (uint8_t)(b - ASCII_CASE_DELTA);
        }
        out[i] = b;
    }
    ByteBuf res = {out, src->len};
    return res;
}

static uint32_t fnv1a_bytes(const ByteBuf *bs) {
    uint32_t h = FNV1A_OFFSET_32;
    for (size_t i = 0; i < bs->len; ++i) {
        h ^= (uint32_t)bs->data[i];
        h *= FNV1A_PRIME_32;
    }
    return h;
}

int main(int argc, char **argv) {
    long raw_n = (argc > 1) ? atol(argv[1]) : (long)DEFAULT_N;
    if (raw_n < (long)MIN_N) {
        raw_n = (long)MIN_N;
    }
    if (raw_n > (long)MAX_N) {
        raw_n = (long)MAX_N;
    }
    const int64_t n = (int64_t)raw_n;
    ByteBuf raw = build_ascii_bytes(n);
    ByteBuf kept = filter_window(&raw);
    ByteBuf upper = uppercase_bytes(&kept);
    const uint32_t chk = fnv1a_bytes(&upper);
    printf("n=%" PRId64 " kept=%zu chk=%08" PRIx32 "\n", n, upper.len, chk);
    free(upper.data);
    free(kept.data);
    free(raw.data);
    return 0;
}
