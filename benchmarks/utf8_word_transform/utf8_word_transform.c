/*
 * utf8_word_transform - Multi-stage UTF-8 scanning, word tokenization, case-folding,
 * and canonical 32-bit FNV-1a digest (C baseline).
 * Usage: utf8_word_transform [N] (default N = 4096)
 */
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 4096,
    MAX_N = 10000000,
    LCG_MUL = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 0x7FFFFFFF,
    CORPUS_SEED = 246813579,
    PCT_MOD = 100,
    PCT_UTF8_3B = 8,
    PCT_UTF8_2B = 24,
    PCT_DELIM = 42,
    PCT_DIGIT = 54,
    PCT_UPPER = 77,
    DELIM_MASK = 7,
    ALPHA_COUNT = 26,
    DEC_RADIX = 10,
    CASE_FOLD_DELTA = 32,
    UTF8_CONT_BASE = 0x80,
    UTF8_CONT_MASK = 0x3F,
    UTF8_2B_MIN = 0xC2,
    UTF8_2B_MAX = 0xDF,
    UTF8_3B_MIN = 0xE0,
    UTF8_3B_MAX = 0xEF,
    UTF8_LATIN1_LEAD = 0xC3,
    LATIN1_UPPER_MIN = 0x80,
    LATIN1_UPPER_MAX = 0x9E,
    LATIN1_MULT_SIGN = 0x97,
    LATIN1_DIV_SIGN = 0xB7,
    UTF8_EMDASH_B0 = 0xE2,
    UTF8_EMDASH_B1 = 0x80,
    UTF8_EMDASH_B2 = 0x94
};

static const uint32_t FNV1A_OFFSET_32 = UINT32_C(0x811C9DC5);
static const uint32_t FNV1A_PRIME_32 = UINT32_C(0x01000193);

static int64_t next_rng(int64_t *state) {
    *state = (*state * (int64_t)LCG_MUL + (int64_t)LCG_INC) & (int64_t)LCG_MASK;
    return *state;
}

static uint8_t delim_byte(int64_t slot) {
    switch (slot) {
        case 0: return ' ';
        case 1: return ',';
        case 2: return '.';
        case 3: return '\n';
        case 4: return '-';
        case 5: return ':';
        case 6: return ';';
        default: return '!';
    }
}

static void build_corpus(uint8_t *buf, int64_t n) {
    int64_t pos = 0;
    int64_t rng = CORPUS_SEED;
    while (pos < n) {
        int64_t rem = n - pos;
        int64_t s1 = next_rng(&rng);
        int64_t kind = s1 % PCT_MOD;
        int64_t s2 = next_rng(&rng);
        if (rem >= 3 && kind < PCT_UTF8_3B) {
            buf[pos++] = (uint8_t)UTF8_EMDASH_B0;
            buf[pos++] = (uint8_t)UTF8_EMDASH_B1;
            buf[pos++] = (uint8_t)UTF8_EMDASH_B2;
        } else if (rem >= 2 && kind < PCT_UTF8_2B) {
            buf[pos++] = (uint8_t)UTF8_LATIN1_LEAD;
            buf[pos++] = (uint8_t)(UTF8_CONT_BASE + (s2 & UTF8_CONT_MASK));
        } else if (kind < PCT_DELIM) {
            buf[pos++] = delim_byte(s2 & DELIM_MASK);
        } else if (kind < PCT_DIGIT) {
            buf[pos++] = (uint8_t)('0' + (s2 % DEC_RADIX));
        } else if (kind < PCT_UPPER) {
            buf[pos++] = (uint8_t)('A' + (s2 % ALPHA_COUNT));
        } else {
            buf[pos++] = (uint8_t)('a' + (s2 % ALPHA_COUNT));
        }
    }
}

static void scan_utf8(const uint8_t *buf, int64_t n, int64_t *codepoints_out, int64_t *multi_out) {
    int64_t pos = 0;
    int64_t codepoints = 0;
    int64_t utf8_multi = 0;
    while (pos < n) {
        uint8_t b = buf[pos];
        if (b < UTF8_CONT_BASE) {
            pos += 1;
            codepoints += 1;
        } else if (b >= UTF8_2B_MIN && b <= UTF8_2B_MAX && pos + 1 < n) {
            pos += 2;
            codepoints += 1;
            utf8_multi += 1;
        } else if (b >= UTF8_3B_MIN && b <= UTF8_3B_MAX && pos + 2 < n) {
            pos += 3;
            codepoints += 1;
            utf8_multi += 1;
        } else {
            pos += 1;
            codepoints += 1;
        }
    }
    *codepoints_out = codepoints;
    *multi_out = utf8_multi;
}

static void transform_words(
    const uint8_t *buf,
    uint8_t *out,
    int64_t n,
    int64_t *words_out,
    int64_t *folded_out
) {
    int64_t pos = 0;
    bool in_word = false;
    int64_t words = 0;
    int64_t folded = 0;
    while (pos < n) {
        uint8_t b = buf[pos];
        if (b == UTF8_LATIN1_LEAD && pos + 1 < n) {
            uint8_t b2 = buf[pos + 1];
            bool is_upper = (b2 >= LATIN1_UPPER_MIN && b2 <= LATIN1_UPPER_MAX &&
                             b2 != LATIN1_MULT_SIGN);
            uint8_t nb2 = is_upper ? (uint8_t)(b2 + CASE_FOLD_DELTA) : b2;
            bool is_letter = (b2 != LATIN1_MULT_SIGN && b2 != LATIN1_DIV_SIGN);
            if (is_letter && !in_word) {
                words += 1;
            }
            in_word = is_letter;
            if (is_upper) {
                folded += 1;
            }
            out[pos] = (uint8_t)UTF8_LATIN1_LEAD;
            out[pos + 1] = nb2;
            pos += 2;
        } else if (b >= UTF8_3B_MIN && b <= UTF8_3B_MAX && pos + 2 < n) {
            out[pos] = b;
            out[pos + 1] = buf[pos + 1];
            out[pos + 2] = buf[pos + 2];
            in_word = false;
            pos += 3;
        } else {
            bool is_upper = (b >= 'A' && b <= 'Z');
            uint8_t nb = is_upper ? (uint8_t)(b + CASE_FOLD_DELTA) : b;
            bool is_word = is_upper || (b >= 'a' && b <= 'z') || (b >= '0' && b <= '9');
            if (is_word && !in_word) {
                words += 1;
            }
            in_word = is_word;
            if (is_upper) {
                folded += 1;
            }
            out[pos] = nb;
            pos += 1;
        }
    }
    *words_out = words;
    *folded_out = folded;
}

static uint32_t digest_fnv1a32(const uint8_t *buf, int64_t n) {
    uint32_t h = FNV1A_OFFSET_32;
    for (int64_t i = 0; i < n; ++i) {
        h = (h ^ (uint32_t)buf[i]) * FNV1A_PRIME_32;
    }
    return h;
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

    size_t alloc_n = (n > 0) ? (size_t)n : 1;
    uint8_t *corpus = (uint8_t *)malloc(alloc_n);
    uint8_t *folded_buf = (uint8_t *)malloc(alloc_n);
    if (!corpus || !folded_buf) {
        free(corpus);
        free(folded_buf);
        return 1;
    }

    build_corpus(corpus, n);

    int64_t codepoints = 0;
    int64_t utf8_multi = 0;
    scan_utf8(corpus, n, &codepoints, &utf8_multi);

    int64_t words = 0;
    int64_t folded = 0;
    transform_words(corpus, folded_buf, n, &words, &folded);

    uint32_t fnv = digest_fnv1a32(folded_buf, n);

    printf(
        "bytes=%" PRId64 " codepoints=%" PRId64 " words=%" PRId64
        " folded=%" PRId64 " utf8_multi=%" PRId64 " fnv32=%08" PRIx32 "\n",
        n, codepoints, words, folded, utf8_multi, fnv
    );

    free(corpus);
    free(folded_buf);
    return 0;
}
