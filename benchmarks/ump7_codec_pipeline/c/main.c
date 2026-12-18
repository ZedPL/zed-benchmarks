/*
 * ump7_codec_pipeline - UMP-7 Multi-Stage Codec Pipeline Fusion C11 baseline.
 *
 * Idiomatic modular C11 baseline with separate stage functions and intermediate
 * heap buffers matching benchmarks/ump7_codec_pipeline/zed/main.zed.
 *
 * Usage: ump7_codec_pipeline [N] (default N = 8192)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 8192,
    MIN_N = 16,
    MAX_N = 262144,
    TAG_COUNT = 4,
    TARGET_TAG = 2,
    TLV_PAYLOAD_LEN = 2,
    TLV_FRAME_BYTES = 4,
    VAL_MUL = 131,
    VAL_ADD = 17,
    U16_MASK = 0xFFFF
};

typedef struct {
    int64_t tag;
    int64_t payload_len;
    int64_t value;
} Frame;

static int64_t *stage_pack_packets(int64_t n) {
    int64_t *buf = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    if (!buf) {
        exit(1);
    }
    for (int64_t i = 0; i < n; ++i) {
        const int64_t tag = (i % TAG_COUNT) + 1;
        const int64_t val = (i * VAL_MUL + VAL_ADD) & U16_MASK;
        buf[i] = tag * 65536 + val;
    }
    return buf;
}

static int64_t *stage_filter_packets(const int64_t *in, int64_t n, int64_t *out_len) {
    int64_t *buf = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    if (!buf) {
        exit(1);
    }
    int64_t k = 0;
    for (int64_t i = 0; i < n; ++i) {
        if ((in[i] / 65536) == TARGET_TAG) {
            buf[k++] = (in[i] & U16_MASK) * 3 + 1;
        }
    }
    *out_len = k;
    return buf;
}

static int64_t fused_packet_pipeline(int64_t n) {
    int64_t *packed = stage_pack_packets(n);
    int64_t kept = 0;
    int64_t *filtered = stage_filter_packets(packed, n, &kept);
    free(packed);
    int64_t acc = 0;
    for (int64_t i = 0; i < kept; ++i) {
        acc += filtered[i];
    }
    free(filtered);
    return acc;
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

static uint8_t *build_raw_hex(int64_t n, size_t *out_len) {
    static const char HEX[16] = "0123456789abcdef";
    const size_t total = (size_t)n * (size_t)TLV_FRAME_BYTES * 2;
    uint8_t *buf = (uint8_t *)malloc(total);
    if (!buf) {
        exit(1);
    }
    size_t pos = 0;
    for (int64_t i = 0; i < n; ++i) {
        const uint8_t tag = (uint8_t)((i % TAG_COUNT) + 1);
        const uint16_t val = (uint16_t)((i * VAL_MUL + VAL_ADD) & U16_MASK);
        const uint8_t bytes[4] = {
            tag,
            (uint8_t)TLV_PAYLOAD_LEN,
            (uint8_t)(val >> 8),
            (uint8_t)(val & 0xFF)
        };
        for (int j = 0; j < 4; ++j) {
            buf[pos++] = (uint8_t)HEX[bytes[j] >> 4];
            buf[pos++] = (uint8_t)HEX[bytes[j] & 0xF];
        }
    }
    *out_len = total;
    return buf;
}

static uint8_t *decode_hex(const uint8_t *raw, size_t raw_len, size_t *out_len) {
    const size_t bin_len = raw_len / 2;
    uint8_t *bin = (uint8_t *)malloc(bin_len);
    if (!bin) {
        exit(1);
    }
    for (size_t i = 0; i < bin_len; ++i) {
        bin[i] = (uint8_t)((hex_nibble_val(raw[i * 2]) << 4) |
                           hex_nibble_val(raw[i * 2 + 1]));
    }
    *out_len = bin_len;
    return bin;
}

static Frame *parse_tlv_frames(const uint8_t *bin, size_t bin_len, size_t *out_len) {
    const size_t max_frames = bin_len / TLV_FRAME_BYTES;
    Frame *frames = (Frame *)malloc(max_frames * sizeof(Frame));
    if (!frames) {
        exit(1);
    }
    size_t pos = 0;
    size_t count = 0;
    while (pos + TLV_FRAME_BYTES <= bin_len) {
        const int64_t tag = bin[pos];
        const int64_t plen = bin[pos + 1];
        const int64_t val = ((int64_t)bin[pos + 2] << 8) | (int64_t)bin[pos + 3];
        frames[count].tag = tag;
        frames[count].payload_len = plen;
        frames[count].value = val;
        count++;
        pos += (size_t)(TLV_PAYLOAD_LEN + plen);
    }
    *out_len = count;
    return frames;
}

static void wire_hex_tlv_pipeline(int64_t n, int64_t *matched_out, int64_t *sum_out) {
    size_t raw_len = 0;
    uint8_t *raw = build_raw_hex(n, &raw_len);
    size_t bin_len = 0;
    uint8_t *bin = decode_hex(raw, raw_len, &bin_len);
    free(raw);
    size_t n_frames = 0;
    Frame *frames = parse_tlv_frames(bin, bin_len, &n_frames);
    free(bin);
    int64_t matched = 0;
    int64_t total = 0;
    for (size_t i = 0; i < n_frames; ++i) {
        if (frames[i].tag == TARGET_TAG) {
            matched++;
            total += frames[i].value;
        }
    }
    free(frames);
    *matched_out = matched;
    *sum_out = total;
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
    const int64_t fused_sum = fused_packet_pipeline(n);
    int64_t matched = 0;
    int64_t wire_sum = 0;
    wire_hex_tlv_pipeline(n, &matched, &wire_sum);
    printf("n=%" PRId64 " fused_sum=%" PRId64 " matched=%" PRId64
           " wire_sum=%" PRId64 "\n",
           n, fused_sum, matched, wire_sum);
    return 0;
}
