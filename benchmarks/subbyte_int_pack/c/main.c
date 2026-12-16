/*
 * Sub-byte / exact-range telemetry frame bitfield packing, unpacking, CRC-6
 * validation, and signed delta aggregation (`subbyte_int_pack`) — clean,
 * idiomatic modular C11 baseline.
 *
 * Frame layout (32 bits):
 *   [31..28] 4-bit opcode (0..=15)
 *   [27..16] 12-bit device ID (0..=4095)
 *   [15..6]  signed 10-bit two's-complement delta (-512..=511)
 *   [5..0]   6-bit CRC-6/ITU (poly 0x03) over the 26-bit payload
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_FRAMES = 65536,
    MIN_FRAMES = 16,
    MAX_FRAMES = 10000000,
    OPCODE_COUNT = 16,
    OPCODE_MASK = 15,
    OPCODE_SHIFT = 28,
    DEV_MASK = 4095,
    DEV_SHIFT = 16,
    DELTA_MASK = 1023,
    DELTA_SHIFT = 6,
    DELTA_SIGN_BIT = 512,
    DELTA_RANGE = 1024,
    CRC6_MASK = 63,
    CRC6_POLY = 3,
    CRC6_TOP_BIT = 32,
    NIBBLE_MASK = 15,
    NIBBLE_BITS = 4,
    PAYLOAD_NIBBLES = 7,
    CORRUPT_MOD = 17,
    LCG_SEED = 5150,
    LCG_MULT = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 2147483647,
    GEN_OP_SHIFT = 16,
    GEN_DEV_SHIFT = 4,
    GEN_DELTA_SHIFT = 10,
    CHK_MULT = 31
};

static const uint64_t MASK56 = UINT64_C(72057594037927935);

static const int OPCODE_SCALE[OPCODE_COUNT] = {
    1, 2, 3, 4, 5, 6, 7, 8, 2, 3, 5, 7, 1, 4, 6, 8
};

static const int OPCODE_BIAS[OPCODE_COUNT] = {
    -8, -7, -6, -5, -4, -3, -2, -1, 0, 1, 2, 3, 4, 5, 6, 7
};

typedef struct {
    int opcode;
    int dev_id;
    int delta;
    int crc6;
} TelemetryFrame;

static int parse_frames(const char *arg, int fallback) {
    if (!arg || !*arg) {
        return fallback;
    }
    char *end = NULL;
    long v = strtol(arg, &end, 10);
    if (end == arg) {
        return fallback;
    }
    if (v < MIN_FRAMES) {
        return MIN_FRAMES;
    }
    if (v > MAX_FRAMES) {
        return MAX_FRAMES;
    }
    return (int)v;
}

static void init_crc6_lut(uint8_t lut[OPCODE_COUNT]) {
    for (int i = 0; i < OPCODE_COUNT; i++) {
        uint32_t c = (uint32_t)i << 2;
        for (int b = 0; b < NIBBLE_BITS; b++) {
            if (c & CRC6_TOP_BIT) {
                c = ((c << 1) ^ CRC6_POLY) & CRC6_MASK;
            } else {
                c = (c << 1) & CRC6_MASK;
            }
        }
        lut[i] = (uint8_t)c;
    }
}

static int compute_crc6(const uint8_t lut[OPCODE_COUNT], uint32_t payload26) {
    uint32_t crc = 0;
    for (int step = 0; step < PAYLOAD_NIBBLES; step++) {
        int shift = (PAYLOAD_NIBBLES - 1 - step) * NIBBLE_BITS;
        uint32_t nib = (payload26 >> shift) & NIBBLE_MASK;
        uint32_t idx = ((crc >> 2) ^ nib) & NIBBLE_MASK;
        crc = (((crc << NIBBLE_BITS) & CRC6_MASK) ^ (uint32_t)lut[idx]) & CRC6_MASK;
    }
    return (int)crc;
}

static uint32_t pack_frame(const uint8_t lut[OPCODE_COUNT], int opcode, int dev_id, int delta) {
    uint32_t u10 = (uint32_t)(delta & DELTA_MASK);
    uint32_t payload26 = ((uint32_t)opcode << 22) | ((uint32_t)dev_id << 10) | u10;
    uint32_t crc = (uint32_t)compute_crc6(lut, payload26);
    return (payload26 << DELTA_SHIFT) | crc;
}

static TelemetryFrame unpack_frame(uint32_t word) {
    TelemetryFrame f;
    f.opcode = (int)((word >> OPCODE_SHIFT) & OPCODE_MASK);
    f.dev_id = (int)((word >> DEV_SHIFT) & DEV_MASK);
    int raw10 = (int)((word >> DELTA_SHIFT) & DELTA_MASK);
    f.delta = (raw10 >= DELTA_SIGN_BIT) ? (raw10 - DELTA_RANGE) : raw10;
    f.crc6 = (int)(word & CRC6_MASK);
    return f;
}

static int word_parity(uint32_t word) {
    uint32_t x = word;
    x ^= x >> 16;
    x ^= x >> 8;
    x ^= x >> 4;
    x ^= x >> 2;
    x ^= x >> 1;
    return (int)(x & 1U);
}

int main(int argc, char **argv) {
    int total_frames = (argc >= 2) ? parse_frames(argv[1], DEFAULT_FRAMES) : DEFAULT_FRAMES;

    uint8_t crc_lut[OPCODE_COUNT];
    init_crc6_lut(crc_lut);

    uint64_t rng = LCG_SEED;
    int valid = 0;
    int corrupt = 0;
    int parity_ones = 0;
    int64_t net_delta = 0;
    uint64_t chk = 0;

    for (int i = 0; i < total_frames; i++) {
        uint64_t s1 = (rng * (uint64_t)LCG_MULT + (uint64_t)LCG_INC) & (uint64_t)LCG_MASK;
        uint64_t s2 = (s1 * (uint64_t)LCG_MULT + (uint64_t)LCG_INC) & (uint64_t)LCG_MASK;
        rng = s2;

        int opcode = (int)((s1 >> GEN_OP_SHIFT) & OPCODE_MASK);
        int dev_id = (int)((s1 >> GEN_DEV_SHIFT) & DEV_MASK);
        int delta = (int)((s2 >> GEN_DELTA_SHIFT) & DELTA_MASK) - DELTA_SIGN_BIT;

        uint32_t word = pack_frame(crc_lut, opcode, dev_id, delta);
        if ((i % CORRUPT_MOD) == 0) {
            word ^= 1U;
        }

        TelemetryFrame f = unpack_frame(word);
        uint32_t payload26 = word >> DELTA_SHIFT;
        int calc_crc = compute_crc6(crc_lut, payload26);

        if (f.crc6 == calc_crc) {
            valid++;
            int adj = f.delta * OPCODE_SCALE[f.opcode] + OPCODE_BIAS[f.opcode];
            net_delta += (int64_t)adj;
            parity_ones += word_parity(word);
            chk = (chk * (uint64_t)CHK_MULT
                   + (uint64_t)f.opcode
                   + (uint64_t)f.dev_id
                   + (uint64_t)(f.delta + DELTA_SIGN_BIT)
                   + (uint64_t)f.crc6)
                  & MASK56;
        } else {
            corrupt++;
            chk = (chk * (uint64_t)CHK_MULT + (uint64_t)f.crc6 + (uint64_t)calc_crc) & MASK56;
        }
    }

    printf("frames=%d valid=%d corrupt=%d parity=%d net=%lld chk=%014llx\n",
           total_frames, valid, corrupt, parity_ones,
           (long long)net_delta,
           (unsigned long long)chk);
    return 0;
}
