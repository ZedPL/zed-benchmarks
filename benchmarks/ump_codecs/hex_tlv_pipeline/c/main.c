/*
 * hex_tlv_pipeline - 3-stage binary wire decoder C11 baseline.
 *
 * Idiomatic modular C11 baseline: separate stage functions allocating and
 * freeing intermediate heap buffers between stages (no manual loop fusion).
 *
 * Usage: hex_tlv_pipeline [N] (default N = 4096)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 4096,
    MIN_N = 16,
    MAX_N = 262144,
    TAG_COUNT = 4,
    TARGET_TAG = 2,
    TLV_PAYLOAD_LEN = 2,
    TLV_FRAME_BYTES = 4,
    VAL_MUL = 131,
    VAL_ADD = 17
};

typedef struct {
    uint8_t *data;
    size_t len;
} ByteBuf;

typedef struct {
    int64_t tag;
    int64_t payload_len;
    int64_t value;
} Frame;

typedef struct {
    Frame *data;
    size_t len;
} FrameVec;

static uint8_t hex_digit(uint8_t nib) {
    return (nib < 10) ? (uint8_t)('0' + nib) : (uint8_t)('a' + (nib - 10));
}

static uint8_t hex_nibble_val(uint8_t b) {
    if (b >= '0' && b <= '9') {
        return (uint8_t)(b - '0');
    }
    if (b >= 'a' && b <= 'f') {
        return (uint8_t)(b - 'a' + 10);
    }
    return 0;
}

static ByteBuf build_raw_hex(int64_t n) {
    const size_t total = (size_t)n * (size_t)(TLV_FRAME_BYTES * 2);
    uint8_t *buf = (uint8_t *)malloc(total > 0 ? total : 1);
    if (!buf) {
        exit(1);
    }
    size_t k = 0;
    for (int64_t i = 0; i < n; ++i) {
        const uint8_t tag = (uint8_t)((i % TAG_COUNT) + 1);
        const uint16_t val = (uint16_t)((i * VAL_MUL + VAL_ADD) & 0xFFFF);
        const uint8_t bytes[4] = {
            tag,
            (uint8_t)TLV_PAYLOAD_LEN,
            (uint8_t)(val >> 8),
            (uint8_t)(val & 0xFF)
        };
        for (int j = 0; j < 4; ++j) {
            buf[k++] = hex_digit((uint8_t)(bytes[j] >> 4));
            buf[k++] = hex_digit((uint8_t)(bytes[j] & 0x0F));
        }
    }
    ByteBuf out = {buf, total};
    return out;
}

static ByteBuf decode_hex(const ByteBuf *raw) {
    const size_t out_len = raw->len / 2;
    uint8_t *buf = (uint8_t *)malloc(out_len > 0 ? out_len : 1);
    if (!buf) {
        exit(1);
    }
    for (size_t i = 0; i < out_len; ++i) {
        const uint8_t hi = hex_nibble_val(raw->data[i * 2]);
        const uint8_t lo = hex_nibble_val(raw->data[i * 2 + 1]);
        buf[i] = (uint8_t)((hi << 4) | lo);
    }
    ByteBuf out = {buf, out_len};
    return out;
}

static FrameVec parse_tlv_frames(const ByteBuf *bin) {
    const size_t cap = bin->len / (size_t)TLV_FRAME_BYTES;
    Frame *arr = (Frame *)malloc((cap > 0 ? cap : 1) * sizeof(Frame));
    if (!arr) {
        exit(1);
    }
    size_t count = 0;
    size_t pos = 0;
    while (pos + (size_t)TLV_FRAME_BYTES <= bin->len) {
        const int64_t tag = (int64_t)bin->data[pos];
        const int64_t plen = (int64_t)bin->data[pos + 1];
        const int64_t hi = (int64_t)bin->data[pos + 2];
        const int64_t lo = (int64_t)bin->data[pos + 3];
        arr[count].tag = tag;
        arr[count].payload_len = plen;
        arr[count].value = (hi << 8) | lo;
        count++;
        pos += (size_t)(TLV_PAYLOAD_LEN + plen);
    }
    FrameVec out = {arr, count};
    return out;
}

static void sum_matching_frames(const FrameVec *frames, int64_t target_tag,
                                int64_t *out_matched, int64_t *out_sum) {
    Frame *kept = (Frame *)malloc((frames->len > 0 ? frames->len : 1) * sizeof(Frame));
    if (!kept) {
        exit(1);
    }
    size_t m = 0;
    for (size_t i = 0; i < frames->len; ++i) {
        if (frames->data[i].tag == target_tag) {
            kept[m++] = frames->data[i];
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
    ByteBuf raw_hex = build_raw_hex(n);
    ByteBuf bin = decode_hex(&raw_hex);
    free(raw_hex.data);
    FrameVec frames = parse_tlv_frames(&bin);
    free(bin.data);
    int64_t matched = 0;
    int64_t total = 0;
    sum_matching_frames(&frames, TARGET_TAG, &matched, &total);
    printf("n=%" PRId64 " frames=%zu matched=%" PRId64 " sum=%" PRId64 "\n",
           n, frames.len, matched, total);
    free(frames.data);
    return 0;
}
