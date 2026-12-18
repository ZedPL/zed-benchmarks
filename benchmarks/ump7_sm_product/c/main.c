/*
 * ump7_sm_product - UMP-7 State-Machine Product Fusion (Law M4) C11 baseline.
 *
 * Idiomatic C11 baseline matching benchmarks/ump7_sm_product/zed/main.zed:
 * - Modular RLE producer -> buffered token array -> early-exit FSM consumer.
 * - Direct lockstep fused product FSM.
 *
 * Usage: ump7_sm_product [N] (default N = 16384)
 */
#include <inttypes.h>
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
    NOT_FOUND_POS = -1
};

static int64_t *decode_rle_stream(int64_t n, size_t *out_len) {
    const int64_t m0 = (n * MARKER_NUM) / MARKER_DEN;
    const int64_t m1 = m0 + 1;
    const int64_t m2 = m0 + 2;
    size_t cap = (size_t)n * 3 + 16;
    int64_t *out = (int64_t *)malloc(cap * sizeof(int64_t));
    if (!out) {
        exit(1);
    }
    size_t len = 0;
    for (int64_t i = 0; i < n; ++i) {
        const int64_t run_len = (i == m0 || i == m1 || i == m2) ? 1 : ((i % RUN_MOD) + 1);
        int64_t tok;
        if (i == m0) {
            tok = MARKER_0;
        } else if (i == m1) {
            tok = MARKER_1;
        } else if (i == m2) {
            tok = MARKER_2;
        } else {
            tok = (i * TOK_MUL + TOK_ADD) % TOK_MOD;
        }
        for (int64_t r = 0; r < run_len; ++r) {
            out[len++] = tok;
        }
    }
    *out_len = len;
    return out;
}

static void scan_marker_fsm(const int64_t *tokens, size_t len, int64_t *pos_out, int64_t *sum_out) {
    int64_t state = STATE_IDLE;
    int64_t pos = NOT_FOUND_POS;
    int64_t scanned_sum = 0;
    for (size_t i = 0; i < len; ++i) {
        const int64_t tok = tokens[i];
        scanned_sum += tok * (state + 1);
        if (state == STATE_SAW_M1 && tok == MARKER_2) {
            pos = (int64_t)i;
            break;
        } else if (state == STATE_SAW_M0 && tok == MARKER_1) {
            state = STATE_SAW_M1;
        } else if (tok == MARKER_0) {
            state = STATE_SAW_M0;
        } else {
            state = STATE_IDLE;
        }
    }
    *pos_out = pos;
    *sum_out = scanned_sum;
}

static void fused_fsm_stream(int64_t n, int64_t *pos_out, int64_t *sum_out) {
    const int64_t m0 = (n * MARKER_NUM) / MARKER_DEN;
    const int64_t m1 = m0 + 1;
    const int64_t m2 = m0 + 2;
    int64_t state = STATE_IDLE;
    int64_t pos = NOT_FOUND_POS;
    int64_t tidx = 0;
    int64_t scanned_sum = 0;
    int found = 0;
    for (int64_t i = 0; i < n && !found; ++i) {
        const int64_t run_len = (i == m0 || i == m1 || i == m2) ? 1 : ((i % RUN_MOD) + 1);
        int64_t tok;
        if (i == m0) {
            tok = MARKER_0;
        } else if (i == m1) {
            tok = MARKER_1;
        } else if (i == m2) {
            tok = MARKER_2;
        } else {
            tok = (i * TOK_MUL + TOK_ADD) % TOK_MOD;
        }
        for (int64_t r = 0; r < run_len && !found; ++r) {
            scanned_sum += tok * (state + 1);
            if (state == STATE_SAW_M1 && tok == MARKER_2) {
                found = 1;
                pos = tidx;
                state = STATE_IDLE;
            } else if (state == STATE_SAW_M0 && tok == MARKER_1) {
                state = STATE_SAW_M1;
            } else if (tok == MARKER_0) {
                state = STATE_SAW_M0;
            } else {
                state = STATE_IDLE;
            }
            tidx++;
        }
    }
    *pos_out = pos;
    *sum_out = scanned_sum;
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
    size_t tok_len = 0;
    int64_t *tokens = decode_rle_stream(n, &tok_len);
    int64_t pos = 0;
    int64_t scanned_sum = 0;
    scan_marker_fsm(tokens, tok_len, &pos, &scanned_sum);
    free(tokens);
    int64_t fpos = 0;
    int64_t fsum = 0;
    fused_fsm_stream(n, &fpos, &fsum);
    printf("n=%" PRId64 " pos=%" PRId64 " sum=%" PRId64
           " fpos=%" PRId64 " fsum=%" PRId64 "\n",
           n, pos, scanned_sum, fpos, fsum);
    return 0;
}
