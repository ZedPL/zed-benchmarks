/*
 * bimap_and_queries — Idiomatic naive C11 (-O3 -march=native) reference.
 *
 * Exercises bijective forward/inverse opcode tables + collection quantifiers
 * (any/all/none), filter+map, tagged match-filter, partition, chunks(4), and
 * windows(3) with modular stage allocations matching idiomatic C11 style.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_N = 16384,
    MIN_N = 16,
    MAX_N = 1000000,
    GEN_MUL = 37,
    GEN_ADD = 13,
    GEN_MOD = 1009,
    TARGET_ANY = 199,
    PART_THRESH = 500,
    CHUNK_SIZE = 4,
    WIN_SIZE = 3
};

typedef enum {
    OP_ADD = 0,
    OP_SUB = 1,
    OP_MUL = 2,
    OP_DIV = 3,
    OP_AND = 4,
    OP_OR  = 5,
    OP_XOR = 6,
    OP_SHL = 7
} OpKind;

typedef struct {
    OpKind op;
    int64_t code;
    int64_t weight;
} OpRow;

static const OpRow OP_TABLE[8] = {
    {OP_ADD, 0, 10},  {OP_SUB, 1, 25},  {OP_MUL, 2, 40},  {OP_DIV, 3, 60},
    {OP_AND, 4, 85},  {OP_OR, 5, 110},  {OP_XOR, 6, 150}, {OP_SHL, 7, 200}
};

static int64_t op_to_code(OpKind op) {
    for (int i = 0; i < 8; i++) {
        if (OP_TABLE[i].op == op) {
            return OP_TABLE[i].code;
        }
    }
    return 0;
}

static OpKind code_to_op(int64_t code) {
    for (int i = 0; i < 8; i++) {
        if (OP_TABLE[i].code == code) {
            return OP_TABLE[i].op;
        }
    }
    return OP_ADD;
}

static int64_t code_to_weight(int64_t code) {
    for (int i = 0; i < 8; i++) {
        if (OP_TABLE[i].code == code) {
            return OP_TABLE[i].weight;
        }
    }
    return 0;
}

static OpKind pick_op(int64_t i) {
    return (OpKind)(i % 8);
}

typedef enum {
    TAG_OK = 0,
    TAG_ERR = 1,
    TAG_SKIP = 2
} EventTag;

typedef struct {
    EventTag tag;
    int64_t val;
} TaggedEvent;

typedef struct {
    int64_t bimap_sum;
    int64_t quant_mask;
    int64_t query_sum;
    int64_t match_sum;
    int64_t part_hi;
    int64_t part_lo;
    int64_t even_chunks;
    int64_t mono_wins;
    int64_t checksum;
    size_t heap_bytes;
} Summary;

static Summary run_bench(int64_t n) {
    Summary s;
    memset(&s, 0, sizeof(s));

    int64_t bimap_acc = 0;
    for (int64_t i = 0; i < n; i++) {
        OpKind op = pick_op(i);
        int64_t code = op_to_code(op);
        OpKind back = code_to_op(code);
        int64_t code2 = op_to_code(back);
        int64_t w = code_to_weight(code2);
        bimap_acc += (code2 + 1) * w;
    }
    s.bimap_sum = bimap_acc;

    int64_t *xs = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    s.heap_bytes += (size_t)n * sizeof(int64_t);
    for (int64_t i = 0; i < n; i++) {
        xs[i] = (i * GEN_MUL + GEN_ADD) % GEN_MOD + 1;
    }

    int has_any = 0;
    for (int64_t i = 0; i < n; i++) {
        if (xs[i] == TARGET_ANY) {
            has_any = 1;
            break;
        }
    }
    int all_pos = 1;
    for (int64_t i = 0; i < n; i++) {
        if (!(xs[i] > 0)) {
            all_pos = 0;
            break;
        }
    }
    int no_neg = 1;
    for (int64_t i = 0; i < n; i++) {
        if (xs[i] < 0) {
            no_neg = 0;
            break;
        }
    }
    s.quant_mask = (has_any ? 1 : 0) | (all_pos ? 2 : 0) | (no_neg ? 4 : 0);

    int64_t *filtered = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    s.heap_bytes += (size_t)n * sizeof(int64_t);
    int64_t flen = 0;
    for (int64_t i = 0; i < n; i++) {
        if (xs[i] % 3 != 0) {
            filtered[flen++] = xs[i];
        }
    }

    int64_t *mapped = (int64_t *)malloc((size_t)(flen > 0 ? flen : 1) * sizeof(int64_t));
    s.heap_bytes += (size_t)(flen > 0 ? flen : 1) * sizeof(int64_t);
    int64_t mlen = 0;
    for (int64_t i = 0; i < flen; i++) {
        if (filtered[i] % 5 != 0) {
            mapped[mlen++] = filtered[i] * 3 + 7;
        }
    }
    int64_t qsum = 0;
    for (int64_t i = 0; i < mlen; i++) {
        qsum += mapped[i];
    }
    s.query_sum = qsum;

    TaggedEvent *events = (TaggedEvent *)malloc((size_t)n * sizeof(TaggedEvent));
    s.heap_bytes += (size_t)n * sizeof(TaggedEvent);
    for (int64_t i = 0; i < n; i++) {
        int64_t v = xs[i];
        int64_t r = v % 3;
        if (r == 0) {
            events[i].tag = TAG_OK;
            events[i].val = v;
        } else if (r == 1) {
            events[i].tag = TAG_ERR;
            events[i].val = v % 200;
        } else {
            events[i].tag = TAG_SKIP;
            events[i].val = 0;
        }
    }

    int64_t *matched = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    s.heap_bytes += (size_t)n * sizeof(int64_t);
    int64_t match_len = 0;
    for (int64_t i = 0; i < n; i++) {
        if (events[i].tag == TAG_OK && events[i].val > 200) {
            matched[match_len++] = events[i].val * 2 + 1;
        } else if (events[i].tag == TAG_ERR && events[i].val < 100) {
            matched[match_len++] = events[i].val + 5;
        }
    }
    int64_t msum = 0;
    for (int64_t i = 0; i < match_len; i++) {
        msum += matched[i];
    }
    s.match_sum = msum;

    int64_t *hi = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    int64_t *lo = (int64_t *)malloc((size_t)n * sizeof(int64_t));
    s.heap_bytes += 2 * (size_t)n * sizeof(int64_t);
    int64_t hi_n = 0;
    int64_t lo_n = 0;
    for (int64_t i = 0; i < n; i++) {
        if (xs[i] >= PART_THRESH) {
            hi[hi_n++] = xs[i];
        } else {
            lo[lo_n++] = xs[i];
        }
    }
    s.part_hi = hi_n;
    s.part_lo = lo_n;

    int64_t even_ch = 0;
    for (int64_t i = 0; i < n; i += CHUNK_SIZE) {
        int64_t end = (i + CHUNK_SIZE < n) ? (i + CHUNK_SIZE) : n;
        int64_t csum = 0;
        for (int64_t j = i; j < end; j++) {
            csum += xs[j];
        }
        if (csum % 2 == 0) {
            even_ch++;
        }
    }
    s.even_chunks = even_ch;

    int64_t mono = 0;
    for (int64_t i = 0; i + WIN_SIZE <= n; i++) {
        if (xs[i] < xs[i + 1] && xs[i + 1] < xs[i + 2]) {
            mono++;
        }
    }
    s.mono_wins = mono;

    s.checksum = s.bimap_sum + s.quant_mask * 1000003 + s.query_sum + s.match_sum
        + s.part_hi * 31 + s.part_lo * 17 + s.even_chunks * 13 + s.mono_wins * 7;

    free(lo);
    free(hi);
    free(matched);
    free(events);
    free(mapped);
    free(filtered);
    free(xs);
    return s;
}

static int run_tests(void) {
    Summary s16 = run_bench(16);
    Summary s64 = run_bench(64);
    Summary s1k = run_bench(1000);
    if (s16.quant_mask != 7 || s16.part_hi + s16.part_lo != 16) {
        fprintf(stderr, "TEST_FAIL s16\n");
        return 1;
    }
    if (s64.quant_mask != 7 || s64.part_hi + s64.part_lo != 64) {
        fprintf(stderr, "TEST_FAIL s64\n");
        return 1;
    }
    if (s1k.quant_mask != 7 || s1k.part_hi + s1k.part_lo != 1000) {
        fprintf(stderr, "TEST_FAIL s1k\n");
        return 1;
    }
    printf("TEST_PASS n16=%lld n64=%lld n1000=%lld\n",
           (long long)s16.checksum, (long long)s64.checksum, (long long)s1k.checksum);
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--test") == 0) {
        return run_tests();
    }
    int64_t n = DEFAULT_N;
    int show_mem = 0;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--mem") == 0) {
            show_mem = 1;
        } else {
            long long parsed = atoll(argv[i]);
            if (parsed >= MIN_N && parsed <= MAX_N) {
                n = (int64_t)parsed;
            }
        }
    }
    Summary s = run_bench(n);
    if (show_mem) {
        printf("n=%lld bimap=%lld quant=%lld query=%lld match=%lld part=%lld:%lld chunks=%lld wins=%lld checksum=%lld heap_bytes=%zu\n",
               (long long)n, (long long)s.bimap_sum, (long long)s.quant_mask,
               (long long)s.query_sum, (long long)s.match_sum, (long long)s.part_hi,
               (long long)s.part_lo, (long long)s.even_chunks, (long long)s.mono_wins,
               (long long)s.checksum, s.heap_bytes);
    } else {
        printf("n=%lld bimap=%lld quant=%lld query=%lld match=%lld part=%lld:%lld chunks=%lld wins=%lld checksum=%lld\n",
               (long long)n, (long long)s.bimap_sum, (long long)s.quant_mask,
               (long long)s.query_sum, (long long)s.match_sum, (long long)s.part_hi,
               (long long)s.part_lo, (long long)s.even_chunks, (long long)s.mono_wins,
               (long long)s.checksum);
    }
    return 0;
}
