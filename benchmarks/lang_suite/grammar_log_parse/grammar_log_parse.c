#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

struct LogFrame {
    uint16_t magic;
    uint8_t level;
    uint8_t flags;
    uint32_t ts;
    uint16_t code;
    uint32_t val;
};

static const int64_t LEVEL_WEIGHT[4] = { 1, 2, 5, 13 };
static const int64_t DEFAULT_N = 4096;
static const uint16_t MAGIC_OK = 0x5A4CU;
static const uint16_t MAGIC_BAD = 0xDEADU;
static const int64_t VAL_MOD = 1000003LL;

static void serialize_frame(struct LogFrame f, uint8_t out[14]) {
    out[0] = (uint8_t)((f.magic >> 8) & 0xFFU);
    out[1] = (uint8_t)(f.magic & 0xFFU);
    out[2] = f.level;
    out[3] = f.flags;
    out[4] = (uint8_t)(f.ts & 0xFFU);
    out[5] = (uint8_t)((f.ts >> 8) & 0xFFU);
    out[6] = (uint8_t)((f.ts >> 16) & 0xFFU);
    out[7] = (uint8_t)((f.ts >> 24) & 0xFFU);
    out[8] = (uint8_t)((f.code >> 8) & 0xFFU);
    out[9] = (uint8_t)(f.code & 0xFFU);
    out[10] = (uint8_t)(f.val & 0xFFU);
    out[11] = (uint8_t)((f.val >> 8) & 0xFFU);
    out[12] = (uint8_t)((f.val >> 16) & 0xFFU);
    out[13] = (uint8_t)((f.val >> 24) & 0xFFU);
}

static int parse_frame(const uint8_t *buf, size_t len, struct LogFrame *out) {
    if (len != 14) {
        return 0;
    }
    out->magic = (uint16_t)(((uint16_t)buf[0] << 8) | (uint16_t)buf[1]);
    out->level = buf[2];
    out->flags = buf[3];
    out->ts = (uint32_t)buf[4]
        | ((uint32_t)buf[5] << 8)
        | ((uint32_t)buf[6] << 16)
        | ((uint32_t)buf[7] << 24);
    out->code = (uint16_t)(((uint16_t)buf[8] << 8) | (uint16_t)buf[9]);
    out->val = (uint32_t)buf[10]
        | ((uint32_t)buf[11] << 8)
        | ((uint32_t)buf[12] << 16)
        | ((uint32_t)buf[13] << 24);
    return 1;
}

static int64_t parse_and_score(const uint8_t *wire, size_t len) {
    struct LogFrame f;
    if (!parse_frame(wire, len, &f) || f.magic != MAGIC_OK) {
        return 7;
    }
    int64_t w = LEVEL_WEIGHT[f.level % 4];
    int64_t sum = (int64_t)f.ts + (int64_t)f.val + (int64_t)f.code * 3 + (int64_t)f.flags;
    return (sum * w) % VAL_MOD;
}

static int64_t bench_grammar_log_parse(int64_t n) {
    int64_t acc = 0;
    uint8_t wire[14];
    for (int64_t i = 0; i < n; i++) {
        struct LogFrame f;
        f.magic = (i % 16 == 15) ? MAGIC_BAD : MAGIC_OK;
        f.level = (uint8_t)(i % 4);
        f.flags = (uint8_t)((i * 5 + 1) % 256);
        f.ts = (uint32_t)(1000 + i * 17);
        f.code = (uint16_t)((i * 13 + 7) % 65536);
        f.val = (uint32_t)((i * 97 + 31) % 100000);
        serialize_frame(f, wire);
        int64_t score = parse_and_score(wire, sizeof(wire));
        acc = (acc * 31 + score) % VAL_MOD;
    }
    return acc;
}

int main(int argc, char **argv) {
    int64_t n = (argc > 1) ? strtoll(argv[1], NULL, 10) : DEFAULT_N;
    if (n < 1) {
        n = 1;
    }
    printf("%lld\n", (long long)bench_grammar_log_parse(n));
    return 0;
}
