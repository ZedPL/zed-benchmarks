/* Idiomatic C11 -O3 -march=native baseline for benchmarks/levenshtein_wavefront. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LCG_MULT 1103515245ULL
#define LCG_INC  12345ULL
#define LCG_MASK 2147483647ULL

static void synth_pair(int m, int n, uint64_t seed, int *a, int *b) {
    uint64_t st = seed;
    for (int i = 0; i < m; i++) {
        st = (st * LCG_MULT + LCG_INC) & LCG_MASK;
        a[i] = (int)((st >> 16) & 3ULL);
    }
    for (int j = 0; j < n; j++) {
        st = (st * LCG_MULT + LCG_INC) & LCG_MASK;
        b[j] = (int)((st >> 16) & 3ULL);
    }
}

static int lev_ring2(const int *a_in, int m_in, const int *b_in, int n_in) {
    const int *a = (m_in < n_in) ? b_in : a_in;
    const int *b = (m_in < n_in) ? a_in : b_in;
    int m = (m_in < n_in) ? n_in : m_in;
    int n = (m_in < n_in) ? m_in : n_in;
    if (n == 0) return m;
    int *prev = (int *)malloc((size_t)(n + 1) * sizeof(int));
    int *curr = (int *)malloc((size_t)(n + 1) * sizeof(int));
    if (!prev || !curr) {
        fprintf(stderr, "oom\n");
        exit(1);
    }
    for (int j = 0; j <= n; j++) prev[j] = j;
    for (int i = 0; i < m; i++) {
        int ai = a[i];
        int left = i + 1;
        int diag = prev[0];
        curr[0] = left;
        for (int j = 0; j < n; j++) {
            int up = prev[j + 1];
            int sub = diag + (ai != b[j]);
            int ins_del = ((up < left) ? up : left) + 1;
            int best = (sub < ins_del) ? sub : ins_del;
            curr[j + 1] = best;
            left = best;
            diag = up;
        }
        int *tmp = prev;
        prev = curr;
        curr = tmp;
    }
    int ans = prev[n];
    free(prev);
    free(curr);
    return ans;
}

static int lev_antidiag(const int *a_in, int m_in, const int *b_in, int n_in) {
    const int *a = (m_in < n_in) ? b_in : a_in;
    const int *b = (m_in < n_in) ? a_in : b_in;
    int m = (m_in < n_in) ? n_in : m_in;
    int n = (m_in < n_in) ? m_in : n_in;
    if (n == 0) return m;
    int *d2 = (int *)calloc((size_t)(n + 1), sizeof(int));
    int *d1 = (int *)calloc((size_t)(n + 1), sizeof(int));
    int *d0 = (int *)calloc((size_t)(n + 1), sizeof(int));
    if (!d2 || !d1 || !d0) {
        fprintf(stderr, "oom\n");
        exit(1);
    }
    int tot_d = m + n;
    for (int d = 0; d <= tot_d; d++) {
        int j_lo = (d > m) ? (d - m) : 0;
        int j_hi = (d < n) ? d : n;
        for (int j = j_lo; j <= j_hi; j++) {
            int i = d - j;
            if (i == 0) {
                d0[j] = j;
            } else if (j == 0) {
                d0[j] = i;
            } else {
                int up = d1[j];
                int left = d1[j - 1];
                int sub = d2[j - 1] + (a[i - 1] != b[j - 1]);
                int ins_del = ((up < left) ? up : left) + 1;
                d0[j] = (sub < ins_del) ? sub : ins_del;
            }
        }
        int *tmp = d2;
        d2 = d1;
        d1 = d0;
        d0 = tmp;
    }
    int ans = d1[n];
    free(d2);
    free(d1);
    free(d0);
    return ans;
}

static void check_str_case(const char *label, const char *sa, const char *sb) {
    int m = (int)strlen(sa);
    int n = (int)strlen(sb);
    int a[64], b[64];
    for (int i = 0; i < m; i++) a[i] = (unsigned char)sa[i];
    for (int j = 0; j < n; j++) b[j] = (unsigned char)sb[j];
    printf("%s r2=%d ad=%d\n", label, lev_ring2(a, m, b, n), lev_antidiag(a, m, b, n));
}

static void check_synth_case(const char *label, int m, int n, uint64_t seed) {
    int *a = (int *)malloc((size_t)m * sizeof(int));
    int *b = (int *)malloc((size_t)n * sizeof(int));
    synth_pair(m, n, seed, a, b);
    printf("%s r2=%d ad=%d\n", label, lev_ring2(a, m, b, n), lev_antidiag(a, m, b, n));
    free(a);
    free(b);
}

static void run_tests(void) {
    check_str_case("empty_empty", "", "");
    check_str_case("empty_nonempty", "", "abcdef");
    check_str_case("nonempty_empty", "abcdef", "");
    check_str_case("identical", "kitten", "kitten");
    check_str_case("classic", "kitten", "sitting");
    check_str_case("single_diff", "a", "b");
    check_str_case("single_same", "a", "a");
    check_str_case("transpose", "ab", "ba");
    check_str_case("prefix_suffix", "algorithm", "altruistic");
    check_str_case("reversed", "abcdefghij", "jihgfedcba");
    check_synth_case("asym_lt", 17, 63, 42);
    check_synth_case("asym_gt", 63, 17, 42);
}

static void run_mode(const char *mode, int m, int n) {
    int *a = (int *)malloc((size_t)m * sizeof(int));
    int *b = (int *)malloc((size_t)n * sizeof(int));
    if (strcmp(mode, "ring2") == 0) {
        synth_pair(m, n, 42, a, b);
        printf("ring2 m=%d n=%d dist=%d\n", m, n, lev_ring2(a, m, b, n));
    } else if (strcmp(mode, "antidiag") == 0) {
        synth_pair(m, n, 42, a, b);
        printf("antidiag m=%d n=%d dist=%d\n", m, n, lev_antidiag(a, m, b, n));
    } else {
        synth_pair(m, m, 99, a, b);
        printf("square n=%d r2=%d ad=%d\n", m, lev_ring2(a, m, b, m), lev_antidiag(a, m, b, m));
    }
    free(a);
    free(b);
}

static int parse_pos_int(const char *s, int fallback) {
    if (!s || !s[0]) return fallback;
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (!end || *end != '\0' || v <= 0) return fallback;
    return (int)v;
}

int main(int argc, char **argv) {
    const char *mode = (argc > 1) ? argv[1] : "all";
    const char *arg2 = (argc > 2) ? argv[2] : "";
    const char *arg3 = (argc > 3) ? argv[3] : "";
    if (strcmp(mode, "--test") == 0) {
        run_tests();
    } else if (strcmp(mode, "ring2") == 0) {
        run_mode("ring2", parse_pos_int(arg2, 4096), parse_pos_int(arg3, 256));
    } else if (strcmp(mode, "antidiag") == 0) {
        run_mode("antidiag", parse_pos_int(arg2, 4096), parse_pos_int(arg3, 256));
    } else if (strcmp(mode, "square") == 0) {
        int s = parse_pos_int(arg2, 1024);
        run_mode("square", s, s);
    } else {
        run_mode("ring2", 4096, 256);
        run_mode("antidiag", 4096, 256);
        run_mode("square", 1024, 1024);
    }
    return 0;
}
