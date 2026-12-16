/*
 * Protocol opcode & CRC-16 nibble transition table interpreter
 * (`s0_pe_lut_dispatch`) — clean, idiomatic modular C11 baseline.
 *
 * Initializes a 16-opcode protocol rule table and a 16-entry CRC-16/CCITT
 * nibble lookup table at runtime, then executes `N` deterministic protocol
 * frames updating `(mode, crc, acc, chk)`.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_STEPS = 2000000,
    MIN_STEPS = 16,
    MAX_STEPS = 100000000,
    TABLE_LEN = 16,
    OPCODE_MASK = 15,
    OPCODE_SHIFT = 16,
    PAYLOAD_MASK = 255,
    PAYLOAD_SHIFT = 8,
    NIBBLE_MASK = 15,
    NIBBLE_SHIFT = 4,
    CRC_TOP_SHIFT = 12,
    CRC_MASK = 65535,
    CRC_POLY = 0x1021,
    MODE_MASK = 3,
    LCG_SEED = 1337,
    LCG_MULT = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 2147483647,
    CHK_MULT = 31,
    CRC_CHK_WEIGHT = 7
};

static const uint64_t MASK56 = UINT64_C(72057594037927935);

typedef struct {
    uint32_t mult;
    uint32_t bias;
    uint32_t shift;
    uint32_t next_mode;
} OpcodeRule;

typedef struct {
    OpcodeRule rules[TABLE_LEN];
    uint16_t crc_lut[TABLE_LEN];
} ProtoTables;

typedef struct {
    uint32_t mode;
    uint32_t crc;
    uint32_t acc;
    uint64_t chk;
} ProtoVm;

static int parse_steps(const char *arg, int fallback) {
    if (!arg || !*arg) {
        return fallback;
    }
    char *end = NULL;
    long v = strtol(arg, &end, 10);
    if (end == arg) {
        return fallback;
    }
    if (v < MIN_STEPS) {
        return MIN_STEPS;
    }
    if (v > MAX_STEPS) {
        return MAX_STEPS;
    }
    return (int)v;
}

static void init_proto_tables(ProtoTables *tbl) {
    static const uint32_t MULTS[TABLE_LEN] = {
        3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59
    };
    static const uint32_t BIASES[TABLE_LEN] = {
        11, 19, 29, 37, 47, 59, 71, 83, 97, 109, 127, 139, 151, 167, 181, 193
    };
    static const uint32_t SHIFTS[TABLE_LEN] = {
        1, 2, 3, 4, 5, 6, 7, 1, 2, 3, 4, 5, 6, 7, 2, 5
    };
    static const uint32_t NEXT_MODES[TABLE_LEN] = {
        1, 2, 3, 0, 2, 3, 0, 1, 3, 0, 1, 2, 1, 3, 2, 0
    };

    for (int i = 0; i < TABLE_LEN; i++) {
        tbl->rules[i].mult = MULTS[i];
        tbl->rules[i].bias = BIASES[i];
        tbl->rules[i].shift = SHIFTS[i];
        tbl->rules[i].next_mode = NEXT_MODES[i];

        uint32_t c = (uint32_t)i << CRC_TOP_SHIFT;
        for (int bit = 0; bit < NIBBLE_SHIFT; bit++) {
            if (c & 0x8000U) {
                c = ((c << 1) ^ CRC_POLY) & CRC_MASK;
            } else {
                c = (c << 1) & CRC_MASK;
            }
        }
        tbl->crc_lut[i] = (uint16_t)c;
    }
}

static uint32_t crc_nibble_step(const ProtoTables *tbl, uint32_t crc, uint32_t nib) {
    uint32_t idx = ((crc >> CRC_TOP_SHIFT) ^ nib) & NIBBLE_MASK;
    return (((crc << NIBBLE_SHIFT) & CRC_MASK) ^ (uint32_t)tbl->crc_lut[idx]);
}

static void dispatch_frame(const ProtoTables *tbl, ProtoVm *vm,
                           uint32_t opcode, uint32_t payload) {
    const OpcodeRule *rule = &tbl->rules[opcode];
    uint32_t mode = (vm->mode ^ rule->next_mode) & MODE_MASK;

    uint32_t hi = (payload >> NIBBLE_SHIFT) & NIBBLE_MASK;
    uint32_t lo = payload & NIBBLE_MASK;
    uint32_t crc1 = crc_nibble_step(tbl, vm->crc, hi);
    uint32_t crc2 = crc_nibble_step(tbl, crc1, lo);

    uint64_t next_acc =
        ((uint64_t)vm->acc * (uint64_t)rule->mult
         + ((uint64_t)payload << rule->shift)
         + (uint64_t)rule->bias
         + (uint64_t)mode
         + (uint64_t)crc2)
        & (uint64_t)LCG_MASK;

    vm->mode = mode;
    vm->crc = crc2;
    vm->acc = (uint32_t)next_acc;
    vm->chk = (vm->chk * (uint64_t)CHK_MULT
               + next_acc
               + (uint64_t)crc2 * (uint64_t)CRC_CHK_WEIGHT
               + (uint64_t)mode)
              & MASK56;
}

int main(int argc, char **argv) {
    int steps = (argc >= 2) ? parse_steps(argv[1], DEFAULT_STEPS) : DEFAULT_STEPS;

    ProtoTables tbl;
    init_proto_tables(&tbl);

    ProtoVm vm = {0, 0xFFFFU, 1, 0};
    uint64_t state = LCG_SEED;
    for (int i = 0; i < steps; i++) {
        state = (state * (uint64_t)LCG_MULT + (uint64_t)LCG_INC) & (uint64_t)LCG_MASK;
        uint32_t opcode = (uint32_t)((state >> OPCODE_SHIFT) & OPCODE_MASK);
        uint32_t payload = (uint32_t)((state >> PAYLOAD_SHIFT) & PAYLOAD_MASK);
        dispatch_frame(&tbl, &vm, opcode, payload);
    }

    printf("steps=%d mode=%u crc=%u acc=%u chk=%014llx\n",
           steps,
           vm.mode,
           vm.crc,
           vm.acc,
           (unsigned long long)vm.chk);
    return 0;
}
