/*
 * Structured binary packet parse, validate, transform, and re-encode benchmark
 * (`codec_packet_roundtrip`).
 *
 * Wire format (14..=49 bytes per frame):
 *   [0..=1]  magic        u16_be  (0x5A, 0x50)
 *   [2]      version      u8      (1 = valid)
 *   [3]      msg_type     u8      (0..=3)
 *   [4..=5]  payload_len  u16_le  (4..=35)
 *   [6..=7]  seq_id       u16_le
 *   [8..=11] timestamp_ms u32_le
 *   [12..12+payload_len)  payload bytes
 *   [12+payload_len]      xor_check  u8 (XOR over header + payload)
 *   [12+payload_len+1]    crc8_check u8 (CRC-8/SMBUS poly 0x07 over header + payload)
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    MAGIC_HI = 0x5A,
    MAGIC_LO = 0x50,
    PROTO_VERSION = 1,
    BAD_VERSION = 2,
    MAX_MSG_TYPE = 3,
    HEADER_LEN = 12,
    TRAILER_LEN = 2,
    MIN_FRAME_LEN = 14,
    MIN_PAYLOAD_LEN = 4,
    PAYLOAD_LEN_MASK = 31,
    MAX_PAYLOAD_LEN = 35,
    MAX_FRAME_LEN = 49,
    CRC8_POLY = 0x07,
    CRC_FAULT_MOD = 17,
    CRC_FAULT_REM = 16,
    VER_FAULT_MOD = 31,
    VER_FAULT_REM = 30,
    SEQ_STEP = 13,
    TS_STEP = 1000,
    TS_TRANSFORM_DELTA = 25,
    DEFAULT_FRAMES = 10000,
    LCG_SEED = 123456789,
    LCG_MUL = 1103515245,
    LCG_INC = 12345,
    U31_MASK = 0x7FFFFFFF,
    CHECKSUM_MUL = 31
};

typedef struct {
    uint8_t version;
    uint8_t msg_type;
    uint16_t payload_len;
    uint16_t seq_id;
    uint32_t timestamp_ms;
    uint8_t payload[MAX_PAYLOAD_LEN];
    uint8_t xor_check;
    uint8_t crc8_check;
} Packet;

typedef struct {
    int64_t valid;
    int64_t invalid;
    int64_t bytes_reencoded;
    uint32_t checksum;
} BenchSummary;

static uint32_t next_lcg(uint32_t state) {
    return (uint32_t)(((uint64_t)state * LCG_MUL + LCG_INC) & U31_MASK);
}

static uint8_t crc8_update(uint8_t crc, uint8_t byte) {
    uint8_t c = (uint8_t)(crc ^ byte);
    for (int bit = 0; bit < 8; bit++) {
        if ((c & 0x80u) != 0) {
            c = (uint8_t)(((c << 1) ^ CRC8_POLY) & 0xFFu);
        } else {
            c = (uint8_t)((c << 1) & 0xFFu);
        }
    }
    return c;
}

static uint16_t read_u16_le(const uint8_t *buf) {
    return (uint16_t)buf[0] | (uint16_t)((uint16_t)buf[1] << 8);
}

static uint32_t read_u32_le(const uint8_t *buf) {
    return (uint32_t)buf[0] | ((uint32_t)buf[1] << 8) |
           ((uint32_t)buf[2] << 16) | ((uint32_t)buf[3] << 24);
}

static void write_u16_le(uint8_t *buf, uint16_t v) {
    buf[0] = (uint8_t)(v & 0xFFu);
    buf[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void write_u32_le(uint8_t *buf, uint32_t v) {
    buf[0] = (uint8_t)(v & 0xFFu);
    buf[1] = (uint8_t)((v >> 8) & 0xFFu);
    buf[2] = (uint8_t)((v >> 16) & 0xFFu);
    buf[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static size_t generate_raw_frame(int64_t idx, uint32_t *lcg_state, uint8_t *buf) {
    uint32_t s = next_lcg(*lcg_state);
    uint8_t msg_type = (uint8_t)((s >> 16) & 3u);
    uint16_t payload_len = (uint16_t)(MIN_PAYLOAD_LEN + (s & PAYLOAD_LEN_MASK));
    uint16_t seq_id = (uint16_t)((idx * SEQ_STEP + ((s >> 8) & 0xFFu)) & 0xFFFFu);
    uint32_t ts_ms = (uint32_t)((idx * TS_STEP + (s & 0x3FFu)) & U31_MASK);
    uint8_t version = (idx % VER_FAULT_MOD == VER_FAULT_REM) ? BAD_VERSION : PROTO_VERSION;
    bool corrupt_crc = (idx % CRC_FAULT_MOD == CRC_FAULT_REM);

    buf[0] = MAGIC_HI;
    buf[1] = MAGIC_LO;
    buf[2] = version;
    buf[3] = msg_type;
    write_u16_le(buf + 4, payload_len);
    write_u16_le(buf + 6, seq_id);
    write_u32_le(buf + 8, ts_ms);

    for (uint16_t j = 0; j < payload_len; j++) {
        s = next_lcg(s);
        buf[HEADER_LEN + j] = (uint8_t)((s >> 16) & 0xFFu);
    }
    *lcg_state = s;

    size_t body_len = (size_t)HEADER_LEN + payload_len;
    uint8_t xor_sum = 0;
    uint8_t crc = 0;
    for (size_t k = 0; k < body_len; k++) {
        xor_sum ^= buf[k];
        crc = crc8_update(crc, buf[k]);
    }
    buf[body_len] = xor_sum;
    buf[body_len + 1] = corrupt_crc ? (uint8_t)(crc ^ 1u) : crc;
    return body_len + TRAILER_LEN;
}

static bool parse_and_validate(const uint8_t *buf, size_t len, Packet *out) {
    if (len < MIN_FRAME_LEN || buf[0] != MAGIC_HI || buf[1] != MAGIC_LO) {
        return false;
    }
    uint8_t version = buf[2];
    uint8_t msg_type = buf[3];
    if (version != PROTO_VERSION || msg_type > MAX_MSG_TYPE) {
        return false;
    }
    uint16_t payload_len = read_u16_le(buf + 4);
    if (payload_len < MIN_PAYLOAD_LEN || payload_len > MAX_PAYLOAD_LEN) {
        return false;
    }
    size_t body_len = (size_t)HEADER_LEN + payload_len;
    if (body_len + TRAILER_LEN != len) {
        return false;
    }
    uint8_t xor_sum = 0;
    uint8_t crc = 0;
    for (size_t k = 0; k < body_len; k++) {
        xor_sum ^= buf[k];
        crc = crc8_update(crc, buf[k]);
    }
    if (xor_sum != buf[body_len] || crc != buf[body_len + 1]) {
        return false;
    }

    out->version = version;
    out->msg_type = msg_type;
    out->payload_len = payload_len;
    out->seq_id = read_u16_le(buf + 6);
    out->timestamp_ms = read_u32_le(buf + 8);
    for (uint16_t j = 0; j < payload_len; j++) {
        out->payload[j] = buf[HEADER_LEN + j];
    }
    out->xor_check = xor_sum;
    out->crc8_check = crc;
    return true;
}

static size_t transform_and_encode(const Packet *pkt, uint8_t *out) {
    uint16_t next_seq = (uint16_t)((pkt->seq_id + 1u) & 0xFFFFu);
    uint32_t next_ts = (uint32_t)((pkt->timestamp_ms + TS_TRANSFORM_DELTA) & U31_MASK);

    out[0] = MAGIC_HI;
    out[1] = MAGIC_LO;
    out[2] = pkt->version;
    out[3] = pkt->msg_type;
    write_u16_le(out + 4, pkt->payload_len);
    write_u16_le(out + 6, next_seq);
    write_u32_le(out + 8, next_ts);

    uint8_t mask = (uint8_t)(pkt->msg_type ^ MAGIC_HI);
    for (uint16_t j = 0; j < pkt->payload_len; j++) {
        out[HEADER_LEN + j] = (uint8_t)(pkt->payload[j] ^ mask);
    }

    size_t body_len = (size_t)HEADER_LEN + pkt->payload_len;
    uint8_t xor_sum = 0;
    uint8_t crc = 0;
    for (size_t k = 0; k < body_len; k++) {
        xor_sum ^= out[k];
        crc = crc8_update(crc, out[k]);
    }
    out[body_len] = xor_sum;
    out[body_len + 1] = crc;
    return body_len + TRAILER_LEN;
}

static BenchSummary run_bench(int64_t n_frames) {
    BenchSummary summary = {0, 0, 0, 0};
    uint32_t lcg_state = LCG_SEED;
    uint8_t raw[MAX_FRAME_LEN];
    uint8_t encoded[MAX_FRAME_LEN];
    Packet pkt;

    for (int64_t i = 0; i < n_frames; i++) {
        size_t raw_len = generate_raw_frame(i, &lcg_state, raw);
        if (parse_and_validate(raw, raw_len, &pkt)) {
            size_t out_len = transform_and_encode(&pkt, encoded);
            summary.valid++;
            summary.bytes_reencoded += (int64_t)out_len;
            for (size_t k = 0; k < out_len; k++) {
                summary.checksum =
                    (uint32_t)(((uint64_t)summary.checksum * CHECKSUM_MUL + encoded[k]) & U31_MASK);
            }
        } else {
            summary.invalid++;
            summary.checksum =
                (uint32_t)(((uint64_t)summary.checksum * CHECKSUM_MUL + 1u) & U31_MASK);
        }
    }
    return summary;
}

int main(int argc, char **argv) {
    int64_t n_frames = DEFAULT_FRAMES;
    if (argc > 1) {
        char *end = NULL;
        long long parsed = strtoll(argv[1], &end, 10);
        if (end != argv[1] && *end == '\0' && parsed >= 0) {
            n_frames = (int64_t)parsed;
        }
    }

    BenchSummary s = run_bench(n_frames);
    printf("frames=%lld valid=%lld invalid=%lld bytes=%lld checksum=%u\n",
           (long long)n_frames,
           (long long)s.valid,
           (long long)s.invalid,
           (long long)s.bytes_reencoded,
           s.checksum);
    return 0;
}
