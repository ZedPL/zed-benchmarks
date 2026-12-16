/*
 * tiny_cli_wordcount - Deterministic N-byte CLI byte/line/word/checksum counter (C11 baseline).
 * Usage: tiny_cli_wordcount [N] (default N = 65536)
 */
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 65536,
    MAX_N = 4000000,
    LINE_WIDTH = 64,
    LINE_BREAK_MOD = 63,
    SPACE_THRESH = 44,
    TAB_THRESH = 52,
    ALPHA_COUNT = 26,
    ASCII_TAB = 9,
    ASCII_LF = 10,
    ASCII_SPACE = 32,
    ASCII_LOWER_A = 97,
    LCG_MUL = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 0x7FFFFFFF,
    SEED_INIT = 20260417
};

static const uint32_t FNV1A_OFFSET_32 = UINT32_C(0x811C9DC5);
static const uint32_t FNV1A_PRIME_32 = UINT32_C(0x01000193);

static int64_t next_rng(int64_t s) {
    return (s * (int64_t)LCG_MUL + (int64_t)LCG_INC) & (int64_t)LCG_MASK;
}

static uint32_t fnv1a_byte(uint32_t h, int b) {
    return (h ^ (uint32_t)(b & 0xFF)) * FNV1A_PRIME_32;
}

static int gen_byte(int64_t idx, int64_t rng) {
    if ((idx % LINE_WIDTH) == LINE_BREAK_MOD) {
        return ASCII_LF;
    }
    int r = (int)(rng & 0xFF);
    if (r < SPACE_THRESH) {
        return ASCII_SPACE;
    }
    if (r < TAB_THRESH) {
        return ASCII_TAB;
    }
    return ASCII_LOWER_A + (r % ALPHA_COUNT);
}

static bool is_ws(int b) {
    return b == ASCII_SPACE || b == ASCII_LF || b == ASCII_TAB;
}

int main(int argc, char **argv) {
    int64_t n = DEFAULT_N;
    if (argc > 1) {
        long long parsed = strtoll(argv[1], NULL, 10);
        if (parsed < 0) {
            parsed = 0;
        }
        if (parsed > MAX_N) {
            parsed = MAX_N;
        }
        n = (int64_t)parsed;
    }

    int64_t rng = SEED_INIT;
    int64_t lines = 0;
    int64_t words = 0;
    bool in_word = false;
    uint32_t chk = FNV1A_OFFSET_32;

    for (int64_t i = 0; i < n; ++i) {
        rng = next_rng(rng);
        int b = gen_byte(i, rng);
        if (b == ASCII_LF) {
            lines += 1;
        }
        if (is_ws(b)) {
            in_word = false;
        } else if (!in_word) {
            words += 1;
            in_word = true;
        }
        chk = fnv1a_byte(chk, b);
    }

    printf(
        "bytes=%" PRId64 " lines=%" PRId64 " words=%" PRId64 " chk=%08" PRIx32 "\n",
        n, lines, words, chk
    );
    return 0;
}
