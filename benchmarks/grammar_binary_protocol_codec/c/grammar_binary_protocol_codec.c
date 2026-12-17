/* Idiomatic naive C11 (-O3) reference for grammar_binary_protocol_codec.
 * Fixed-width 14-byte binary header (u16 BE magic, u32 LE seq, u64 BE timestamp)
 * encoded/decoded via clean struct + explicit byte shifts without SIMD intrinsics.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    PROTO_MAGIC = 0x5A4C,
    BAD_MAGIC = 0xDEAD,
    FAULT_MOD = 31,
    FAULT_REM = 30,
    DEFAULT_N = 65536,
    TEST_N = 256,
    MAX_N = 2000000,
    WIRE_LEN = 14,
    HASH_MOD = 1000000007,
    HASH_MUL = 31,
    INIT_SEED = 123456789,
    BASE_TS = 1000000
};

typedef struct {
    uint16_t magic;
    uint32_t seq;
    uint64_t timestamp;
} TelemetryHeader;

static void serialize_header(const TelemetryHeader *hdr, uint8_t out[WIRE_LEN]) {
    out[0] = (uint8_t)((hdr->magic >> 8) & 0xFFU);
    out[1] = (uint8_t)(hdr->magic & 0xFFU);

    out[2] = (uint8_t)(hdr->seq & 0xFFU);
    out[3] = (uint8_t)((hdr->seq >> 8) & 0xFFU);
    out[4] = (uint8_t)((hdr->seq >> 16) & 0xFFU);
    out[5] = (uint8_t)((hdr->seq >> 24) & 0xFFU);

    uint64_t ts = hdr->timestamp;
    for (int b = 0; b < 8; b++) {
        out[6 + b] = (uint8_t)((ts >> (56 - b * 8)) & 0xFFULL);
    }
}

static int parse_header(const uint8_t *buf, size_t len, TelemetryHeader *out) {
    if (len < WIRE_LEN) {
        return 0;
    }
    out->magic = (uint16_t)(((uint16_t)buf[0] << 8) | (uint16_t)buf[1]);
    out->seq = (uint32_t)buf[2]
        | ((uint32_t)buf[3] << 8)
        | ((uint32_t)buf[4] << 16)
        | ((uint32_t)buf[5] << 24);
    uint64_t ts = 0;
    for (int b = 0; b < 8; b++) {
        ts = (ts << 8) | (uint64_t)buf[6 + b];
    }
    out->timestamp = ts;
    return 1;
}

static int check_truncated_reject(void) {
    uint8_t short_buf[3] = {0x5AU, 0x4CU, 0x01U};
    TelemetryHeader hdr = {0, 99, 0};
    if (!parse_header(short_buf, sizeof(short_buf), &hdr)) {
        return 1;
    }
    return 0;
}

int main(int argc, char **argv) {
    int64_t n = DEFAULT_N;
    if (argc > 1) {
        if (strcmp(argv[1], "--test") == 0) {
            n = TEST_N;
        } else {
            long parsed = strtol(argv[1], NULL, 10);
            if (parsed >= 0 && parsed <= MAX_N) {
                n = (int64_t)parsed;
            } else if (parsed > MAX_N) {
                n = MAX_N;
            }
        }
    }

    int trunc_err = check_truncated_reject();
    int64_t state = INIT_SEED;
    int64_t valid = 0;
    int64_t bad = 0;
    int64_t hash = 0;

    for (int64_t i = 0; i < n; i++) {
        state = (state * 1103515245LL + 12345LL) & 0x7FFFFFFFLL;
        TelemetryHeader in_hdr;
        in_hdr.magic = (uint16_t)((i % FAULT_MOD == FAULT_REM) ? BAD_MAGIC : PROTO_MAGIC);
        in_hdr.seq = (uint32_t)(i * 7 + 3);
        in_hdr.timestamp = (uint64_t)(BASE_TS + i * 125 + (state % 64));

        uint8_t wire[WIRE_LEN];
        serialize_header(&in_hdr, wire);

        TelemetryHeader out_hdr = {0, 0, 0};
        (void)parse_header(wire, WIRE_LEN, &out_hdr);

        int is_ok = (out_hdr.magic == PROTO_MAGIC);
        if (is_ok) {
            valid++;
        } else {
            bad++;
        }
        int64_t mix = is_ok
            ? (((int64_t)out_hdr.seq + (int64_t)(out_hdr.timestamp % 10007ULL) + 17LL) % HASH_MOD)
            : (((int64_t)out_hdr.magic + i + 1LL) % HASH_MOD);
        hash = (hash * HASH_MUL + mix) % HASH_MOD;
    }

    printf("frames=%lld valid=%lld bad=%lld trunc_err=%d hash=%lld\n",
           (long long)n, (long long)valid, (long long)bad, trunc_err, (long long)hash);
    return 0;
}
