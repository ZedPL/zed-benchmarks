/*
 * base64_crc_frame - 4-stage Base64 + CRC frame decoder C11 baseline.
 *
 * Idiomatic modular C11 baseline: separate stage functions allocating and
 * freeing intermediate heap buffers between stages (no manual loop fusion).
 *
 * Usage: base64_crc_frame [N] (default N = 4096)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 4096,
    MIN_N = 16,
    MAX_N = 262144,
    SYNC_MAGIC = 0xAA,
    CHAN_COUNT = 4,
    CORRUPT_MOD = 5,
    FRAME_BYTES = 6,
    B64_IN_GROUP = 4,
    B64_OUT_GROUP = 3,
    PAY_MUL = 251,
    PAY_ADD = 19,
    AUX_MUL = 13,
    AUX_ADD = 7,
    CRC_MUL = 37
};

typedef struct {
    uint8_t *data;
    size_t len;
} ByteBuf;

typedef struct {
    int64_t channel;
    int64_t payload;
    int valid;
} Packet;

typedef struct {
    Packet *data;
    size_t len;
} PacketVec;

static uint8_t frame_crc8(uint8_t b0, uint8_t b1, uint8_t b2, uint8_t b3, uint8_t b4) {
    uint8_t h = (uint8_t)(((unsigned)b0 * CRC_MUL) ^ b1);
    h = (uint8_t)(((unsigned)h * CRC_MUL) ^ b2);
    h = (uint8_t)(((unsigned)h * CRC_MUL) ^ b3);
    h = (uint8_t)(((unsigned)h * CRC_MUL) ^ b4);
    return h;
}

static uint8_t b64_enc_byte(uint8_t v) {
    if (v < 26) {
        return (uint8_t)('A' + v);
    }
    if (v < 52) {
        return (uint8_t)('a' + (v - 26));
    }
    if (v < 62) {
        return (uint8_t)('0' + (v - 52));
    }
    return (v == 62) ? (uint8_t)'+' : (uint8_t)'/';
}

static uint8_t b64_dec_val(uint8_t b) {
    if (b >= 'A' && b <= 'Z') {
        return (uint8_t)(b - 'A');
    }
    if (b >= 'a' && b <= 'z') {
        return (uint8_t)(b - 'a' + 26);
    }
    if (b >= '0' && b <= '9') {
        return (uint8_t)(b - '0' + 52);
    }
    if (b == '+') {
        return 62;
    }
    if (b == '/') {
        return 63;
    }
    return 0;
}

static void encode_triple(uint8_t x0, uint8_t x1, uint8_t x2, uint8_t *dst) {
    const uint32_t w = ((uint32_t)x0 << 16) | ((uint32_t)x1 << 8) | (uint32_t)x2;
    dst[0] = b64_enc_byte((uint8_t)((w >> 18) & 0x3F));
    dst[1] = b64_enc_byte((uint8_t)((w >> 12) & 0x3F));
    dst[2] = b64_enc_byte((uint8_t)((w >> 6) & 0x3F));
    dst[3] = b64_enc_byte((uint8_t)(w & 0x3F));
}

static ByteBuf build_base64_frames(int64_t n) {
    const size_t total = (size_t)n * 8;
    uint8_t *buf = (uint8_t *)malloc(total > 0 ? total : 1);
    if (!buf) {
        exit(1);
    }
    size_t k = 0;
    for (int64_t i = 0; i < n; ++i) {
        const uint8_t chan = (uint8_t)((i % CHAN_COUNT) + 1);
        const uint16_t payload = (uint16_t)((i * PAY_MUL + PAY_ADD) & 0xFFFF);
        const uint8_t hi = (uint8_t)(payload >> 8);
        const uint8_t lo = (uint8_t)(payload & 0xFF);
        const uint8_t aux = (uint8_t)((i * AUX_MUL + AUX_ADD) & 0xFF);
        const uint8_t crc_ok = frame_crc8(SYNC_MAGIC, chan, hi, lo, aux);
        const uint8_t crc = (i % CORRUPT_MOD == 0) ? (uint8_t)(crc_ok ^ 0xFF) : crc_ok;
        encode_triple(SYNC_MAGIC, chan, hi, buf + k);
        k += 4;
        encode_triple(lo, aux, crc, buf + k);
        k += 4;
    }
    ByteBuf out = {buf, total};
    return out;
}

static ByteBuf decode_base64(const ByteBuf *raw) {
    const size_t groups = raw->len / (size_t)B64_IN_GROUP;
    const size_t out_len = groups * (size_t)B64_OUT_GROUP;
    uint8_t *buf = (uint8_t *)malloc(out_len > 0 ? out_len : 1);
    if (!buf) {
        exit(1);
    }
    for (size_t i = 0; i < groups; ++i) {
        const size_t base = i * (size_t)B64_IN_GROUP;
        const uint8_t v0 = b64_dec_val(raw->data[base]);
        const uint8_t v1 = b64_dec_val(raw->data[base + 1]);
        const uint8_t v2 = b64_dec_val(raw->data[base + 2]);
        const uint8_t v3 = b64_dec_val(raw->data[base + 3]);
        const size_t ob = i * (size_t)B64_OUT_GROUP;
        buf[ob] = (uint8_t)((v0 << 2) | (v1 >> 4));
        buf[ob + 1] = (uint8_t)(((v1 & 0x0F) << 4) | (v2 >> 2));
        buf[ob + 2] = (uint8_t)(((v2 & 0x03) << 6) | v3);
    }
    ByteBuf out = {buf, out_len};
    return out;
}

static PacketVec split_frames(const ByteBuf *bin) {
    const size_t count = bin->len / (size_t)FRAME_BYTES;
    Packet *arr = (Packet *)malloc((count > 0 ? count : 1) * sizeof(Packet));
    if (!arr) {
        exit(1);
    }
    for (size_t i = 0; i < count; ++i) {
        const size_t base = i * (size_t)FRAME_BYTES;
        const uint8_t b0 = bin->data[base];
        const uint8_t b1 = bin->data[base + 1];
        const uint8_t b2 = bin->data[base + 2];
        const uint8_t b3 = bin->data[base + 3];
        const uint8_t b4 = bin->data[base + 4];
        const uint8_t b5 = bin->data[base + 5];
        arr[i].channel = (int64_t)b1;
        arr[i].payload = ((int64_t)b2 << 8) | (int64_t)b3;
        arr[i].valid = (b0 == SYNC_MAGIC && b5 == frame_crc8(b0, b1, b2, b3, b4)) ? 1 : 0;
    }
    PacketVec out = {arr, count};
    return out;
}

static void sum_payloads(const PacketVec *packets, int64_t *out_valid, int64_t *out_sum) {
    Packet *good = (Packet *)malloc((packets->len > 0 ? packets->len : 1) * sizeof(Packet));
    if (!good) {
        exit(1);
    }
    size_t m = 0;
    for (size_t i = 0; i < packets->len; ++i) {
        if (packets->data[i].valid) {
            good[m++] = packets->data[i];
        }
    }
    int64_t sum = 0;
    for (size_t i = 0; i < m; ++i) {
        sum += good[i].payload;
    }
    free(good);
    *out_valid = (int64_t)m;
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
    ByteBuf raw = build_base64_frames(n);
    ByteBuf bin = decode_base64(&raw);
    free(raw.data);
    PacketVec packets = split_frames(&bin);
    free(bin.data);
    int64_t valid_cnt = 0;
    int64_t total = 0;
    sum_payloads(&packets, &valid_cnt, &total);
    printf("n=%" PRId64 " packets=%zu valid=%" PRId64 " sum=%" PRId64 "\n",
           n, packets.len, valid_cnt, total);
    free(packets.data);
    return 0;
}
