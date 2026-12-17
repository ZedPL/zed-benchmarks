/*
 * ump_sm_rle_early_exit - Law M4 (Producer-Consumer State-Machine Product
 * Co-Specialization) C11 baseline.
 *
 * Idiomatic modular C baseline: decode_rle allocates and returns the decoded
 * token buffer, and find_marker_pos scans it with a 3-state FSM and early exit.
 *
 * Usage: ump_sm_rle_early_exit [N] (default N = 16384)
 */
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    DEFAULT_N = 16384,
    MIN_N = 16,
    MAX_N = 1000000,
    MARKER_NUM = 3,
    MARKER_DEN = 5,
    MARKER_0 = 42,
    MARKER_1 = 99,
    MARKER_2 = 7,
    TOK_MUL = 19,
    TOK_ADD = 5,
    TOK_MOD = 41,
    RUN_MOD = 3,
    STATE_IDLE = 0,
    STATE_SAW_M0 = 1,
    STATE_SAW_M1 = 2,
    NOT_FOUND_POS = -1,
    INIT_CAP = 64
};

typedef struct {
    int64_t *data;
    size_t len;
    size_t cap;
} IntVec;

typedef struct {
    int64_t pos;
    int64_t scanned_sum;
} ScanResult;

static bool vec_push(IntVec *v, int64_t val) {
    if (v->len == v->cap) {
        const size_t new_cap = (v->cap == 0) ? INIT_CAP : v->cap * 2;
        int64_t *next = (int64_t *)realloc(v->data, new_cap * sizeof(int64_t));
        if (!next) {
            return false;
        }
        v->data = next;
        v->cap = new_cap;
    }
    v->data[v->len++] = val;
    return true;
}

static IntVec decode_rle(int64_t n) {
    IntVec out = {NULL, 0, 0};
    const int64_t m0 = (n * MARKER_NUM) / MARKER_DEN;
    const int64_t m1 = m0 + 1;
    const int64_t m2 = m0 + 2;
    for (int64_t i = 0; i < n; ++i) {
        int64_t run_len;
        int64_t tok;
        if (i == m0) {
            run_len = 1;
            tok = MARKER_0;
        } else if (i == m1) {
            run_len = 1;
            tok = MARKER_1;
        } else if (i == m2) {
            run_len = 1;
            tok = MARKER_2;
        } else {
            run_len = (i % RUN_MOD) + 1;
            tok = (i * TOK_MUL + TOK_ADD) % TOK_MOD;
        }
        for (int64_t r = 0; r < run_len; ++r) {
            if (!vec_push(&out, tok)) {
                free(out.data);
                exit(1);
            }
        }
    }
    return out;
}

static ScanResult find_marker_pos(const IntVec *tokens) {
    int64_t state = STATE_IDLE;
    bool found = false;
    int64_t pos = NOT_FOUND_POS;
    int64_t scanned_sum = 0;
    for (size_t i = 0; i < tokens->len && !found; ++i) {
        const int64_t tok = tokens->data[i];
        scanned_sum += tok * (state + 1);
        if (state == STATE_SAW_M1 && tok == MARKER_2) {
            found = true;
            pos = (int64_t)i;
            state = STATE_IDLE;
        } else if (state == STATE_SAW_M0 && tok == MARKER_1) {
            state = STATE_SAW_M1;
        } else if (tok == MARKER_0) {
            state = STATE_SAW_M0;
        } else {
            state = STATE_IDLE;
        }
    }
    ScanResult res = {pos, scanned_sum};
    return res;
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
    IntVec tokens = decode_rle(n);
    const ScanResult r = find_marker_pos(&tokens);
    free(tokens.data);
    printf("n=%" PRId64 " pos=%" PRId64 " sum=%" PRId64 "\n",
           n, r.pos, r.scanned_sum);
    return 0;
}
