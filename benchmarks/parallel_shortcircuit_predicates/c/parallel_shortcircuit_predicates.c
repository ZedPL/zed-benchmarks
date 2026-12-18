/* Idiomatic naive C11 (-O3) reference for parallel_shortcircuit_predicates.
 * Sequential loops matching Zed's .any, .all, .none, .find, .where, .whereMap,
 * and &&& / ||| short-circuit predicates with bit-for-bit identical output.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_N = 65536,
    TEST_N = 256,
    MAX_N = 2000000,
    GEN_MUL = 37,
    GEN_ADD = 13,
    GEN_MOD = 1009,
    TARGET_EARLY = 199,
    TARGET_MISS = 999999,
    FIND_THRESH = 950,
    WHERE_MOD = 5,
    HASH_MOD = 1000000007,
    PREFIX_LEN = 32
};

static int64_t *make_seq(int64_t n) {
    int64_t *xs = (int64_t *)malloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    if (!xs) {
        return NULL;
    }
    for (int64_t i = 0; i < n; i++) {
        xs[i] = (i * GEN_MUL + GEN_ADD) % GEN_MOD + 1;
    }
    return xs;
}

static int heavy_scan(int64_t n) {
    int64_t acc = 0;
    for (int64_t i = 0; i < n; i++) {
        acc = (acc + (i * 17 + 3) % 97) % HASH_MOD;
    }
    return acc >= 0;
}

static int64_t sum_mod(const int64_t *xs, int64_t len) {
    int64_t acc = 0;
    for (int64_t i = 0; i < len; i++) {
        acc = (acc + xs[i]) % HASH_MOD;
    }
    return acc;
}

static int64_t scan_quantifiers(const int64_t *xs, int64_t n, int64_t *wit_o) {
    int has_early = 0;
    for (int64_t i = 0; i < n; i++) {
        if (xs[i] == TARGET_EARLY) {
            has_early = 1;
            break;
        }
    }
    int has_miss = 0;
    for (int64_t i = 0; i < n; i++) {
        if (xs[i] == TARGET_MISS) {
            has_miss = 1;
            break;
        }
    }
    int all_pos = 1;
    for (int64_t i = 0; i < n; i++) {
        if (xs[i] <= 0) {
            all_pos = 0;
            break;
        }
    }
    int none_neg = 1;
    for (int64_t i = 0; i < n; i++) {
        if (xs[i] < 0) {
            none_neg = 0;
            break;
        }
    }
    int64_t wit = 0;
    for (int64_t i = 0; i < n; i++) {
        if (xs[i] > FIND_THRESH) {
            wit = xs[i];
            break;
        }
    }
    *wit_o = wit;
    return (has_early ? 1 : 0) + (has_miss ? 2 : 0) + (all_pos ? 4 : 0) + (none_neg ? 8 : 0);
}

static void run_scan(int64_t n, int64_t *flags_o, int64_t *wit_o, int64_t *cnt_o, int64_t *hash_o) {
    int64_t *xs = make_seq(n);
    int64_t *kept = (int64_t *)malloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    int64_t *mapped = (int64_t *)malloc((size_t)(n > 0 ? n : 1) * sizeof(int64_t));
    if (!xs || !kept || !mapped) {
        free(xs);
        free(kept);
        free(mapped);
        exit(1);
    }

    int64_t wit = 0;
    int64_t flags = scan_quantifiers(xs, n, &wit);

    int64_t kept_len = 0;
    for (int64_t i = 0; i < n; i++) {
        if (xs[i] % WHERE_MOD == 0) {
            kept[kept_len++] = xs[i];
        }
    }
    int64_t mapped_len = 0;
    for (int64_t i = 0; i < n; i++) {
        if (xs[i] % 7 == 0) {
            mapped[mapped_len++] = xs[i] * 3 + 1;
        }
    }
    int64_t par_hits = 0;
    for (int64_t i = 0; i < n; i++) {
        int64_t v = xs[i];
        if ((v % 3 == 0 && v % 5 == 0) || (v % 11 == 0 && v > 400)) {
            par_hits++;
        }
    }

    int64_t hash = (sum_mod(kept, kept_len) * 31 + sum_mod(mapped, mapped_len) + wit * 17 + par_hits)
        % HASH_MOD;

    *flags_o = flags;
    *wit_o = wit;
    *cnt_o = kept_len + mapped_len;
    *hash_o = hash;

    free(mapped);
    free(kept);
    free(xs);
}

static void run_early(int64_t n, int64_t *flags_o, int64_t *wit_o, int64_t *cnt_o, int64_t *hash_o) {
    int64_t *prefix = make_seq(PREFIX_LEN);
    if (!prefix) {
        exit(1);
    }
    int c1 = (0 && heavy_scan(n));
    int c2 = (1 || heavy_scan(n));
    int has_early = 0;
    for (int64_t i = 0; i < PREFIX_LEN; i++) {
        if (prefix[i] == TARGET_EARLY) {
            has_early = 1;
            break;
        }
    }
    int64_t wit = 0;
    for (int64_t i = 0; i < PREFIX_LEN; i++) {
        if (prefix[i] > FIND_THRESH) {
            wit = prefix[i];
            break;
        }
    }
    int64_t flags = (c1 ? 1 : 0) + (c2 ? 2 : 0) + (has_early ? 4 : 0);
    *flags_o = flags;
    *wit_o = wit;
    *cnt_o = PREFIX_LEN;
    *hash_o = (flags * 1009 + wit * 31 + PREFIX_LEN) % HASH_MOD;
    free(prefix);
}

int main(int argc, char **argv) {
    int is_early = 0;
    int64_t n = DEFAULT_N;
    if (argc > 1) {
        if (strcmp(argv[1], "--test") == 0) {
            n = TEST_N;
        } else if (strcmp(argv[1], "early") == 0) {
            is_early = 1;
            if (argc > 2) {
                long p = strtol(argv[2], NULL, 10);
                n = (p < 0) ? 0 : (p > MAX_N ? MAX_N : (int64_t)p);
            }
        } else if (strcmp(argv[1], "scan") == 0) {
            if (argc > 2) {
                long p = strtol(argv[2], NULL, 10);
                n = (p < 0) ? 0 : (p > MAX_N ? MAX_N : (int64_t)p);
            }
        } else {
            long p = strtol(argv[1], NULL, 10);
            n = (p < 0) ? 0 : (p > MAX_N ? MAX_N : (int64_t)p);
        }
    }

    int64_t flags = 0, wit = 0, count = 0, hash = 0;
    if (is_early) {
        run_early(n, &flags, &wit, &count, &hash);
    } else {
        run_scan(n, &flags, &wit, &count, &hash);
    }
    printf("mode=%s n=%lld flags=%lld wit=%lld count=%lld hash=%lld\n",
           is_early ? "early" : "scan",
           (long long)n, (long long)flags, (long long)wit, (long long)count, (long long)hash);
    return 0;
}
