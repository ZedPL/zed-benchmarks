/*
 * ump_unique_cow_poly - UMP-1B + UMP-2 (Static Perceus rc==1 Elision &
 * Polyvariant Ownership Specialization) C11 baseline.
 *
 * Idiomatic modular C baseline: a ref-counted CoW buffer struct (RcBuf) with
 * runtime rc > 1 check in mutate_buf, called both from a hot unique loop and
 * from a shared-alias caller.
 *
 * Usage: ump_unique_cow_poly [N] (default N = 16384)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_N = 16384,
    MIN_N = 16,
    MAX_N = 1000000,
    SEED_LEN = 8,
    MUT_MUL = 5,
    MUT_MOD = 997,
    PUSH_MOD = 251,
    INIT_CAP = 16
};

typedef struct {
    int64_t rc;
    size_t len;
    size_t cap;
    int64_t *data;
} RcBuf;

static RcBuf *buf_new(size_t cap) {
    RcBuf *b = (RcBuf *)malloc(sizeof(RcBuf));
    if (!b) {
        exit(1);
    }
    b->rc = 1;
    b->len = 0;
    b->cap = cap;
    b->data = (int64_t *)malloc(cap * sizeof(int64_t));
    if (!b->data) {
        free(b);
        exit(1);
    }
    return b;
}

static RcBuf *buf_retain(RcBuf *b) {
    b->rc++;
    return b;
}

static void buf_release(RcBuf *b) {
    if (!b) {
        return;
    }
    b->rc--;
    if (b->rc == 0) {
        free(b->data);
        free(b);
    }
}

static RcBuf *make_seed_buf(void) {
    RcBuf *b = buf_new(INIT_CAP);
    for (int64_t i = 0; i < SEED_LEN; ++i) {
        b->data[b->len++] = i + 1;
    }
    return b;
}

static RcBuf *buf_ensure_unique(RcBuf *b, size_t need_cap) {
    if (b->rc == 1) {
        if (need_cap > b->cap) {
            size_t new_cap = b->cap * 2;
            while (new_cap < need_cap) {
                new_cap *= 2;
            }
            int64_t *next = (int64_t *)realloc(b->data, new_cap * sizeof(int64_t));
            if (!next) {
                exit(1);
            }
            b->data = next;
            b->cap = new_cap;
        }
        return b;
    }
    size_t new_cap = (need_cap > b->cap) ? need_cap : b->cap;
    RcBuf *copy = buf_new(new_cap);
    copy->len = b->len;
    memcpy(copy->data, b->data, b->len * sizeof(int64_t));
    buf_release(b);
    return copy;
}

static RcBuf *mutate_buf(RcBuf *xs, int64_t step) {
    xs = buf_ensure_unique(xs, xs->len + 1);
    if (xs->len == 0) {
        xs->data[xs->len++] = step % PUSH_MOD;
        return xs;
    }
    const size_t idx = (size_t)(step % (int64_t)xs->len);
    const int64_t prev = xs->data[idx];
    const int64_t next_val = (prev * MUT_MUL + step + 1) % MUT_MOD;
    xs->data[idx] = next_val;
    xs->data[xs->len++] = (next_val + step) % PUSH_MOD;
    return xs;
}

static int64_t sum_buf(const RcBuf *xs) {
    int64_t acc = 0;
    for (size_t i = 0; i < xs->len; ++i) {
        acc += xs->data[i];
    }
    return acc;
}

static int64_t run_unique_path(int64_t n) {
    RcBuf *buf = make_seed_buf();
    for (int64_t i = 0; i < n; ++i) {
        buf = mutate_buf(buf, i);
    }
    const int64_t total = sum_buf(buf);
    buf_release(buf);
    return total;
}

static void run_shared_path(int64_t n, int64_t *orig_out, int64_t *mut_out) {
    RcBuf *base = make_seed_buf();
    RcBuf *alias = buf_retain(base);
    RcBuf *mutated = mutate_buf(base, n);
    *orig_out = sum_buf(alias);
    *mut_out = sum_buf(mutated);
    buf_release(alias);
    buf_release(mutated);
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
    const int64_t uniq_sum = run_unique_path(n);
    int64_t shared_orig = 0;
    int64_t shared_mut = 0;
    run_shared_path(n, &shared_orig, &shared_mut);
    printf("n=%" PRId64 " uniq_sum=%" PRId64 " shared_orig=%" PRId64
           " shared_mut=%" PRId64 "\n",
           n, uniq_sum, shared_orig, shared_mut);
    return 0;
}
