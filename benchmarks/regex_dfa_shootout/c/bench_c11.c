#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MASK48 281474976710655ULL
#define HASH_SEED 2166136261ULL

typedef struct {
    int64_t matches;
    uint64_t hash;
} ScanRes;

static inline uint64_t mix_span(uint64_t h, int64_t start, int64_t end, int64_t kind) {
    uint64_t h1 = (h * 131ULL + (uint64_t)(start + 1)) & MASK48;
    uint64_t h2 = (h1 * 131ULL + (uint64_t)(end + 1)) & MASK48;
    return (h2 * 131ULL + (uint64_t)(kind + 1)) & MASK48;
}

static inline int is_upper(uint8_t b) { return b >= 'A' && b <= 'Z'; }
static inline int is_digit(uint8_t b) { return b >= '0' && b <= '9'; }
static inline int is_lower(uint8_t b) { return b >= 'a' && b <= 'z'; }

static inline int is_path(uint8_t b) {
    return is_lower(b) || is_digit(b) || b == '/' || b == '_' || b == '-';
}

static inline int is_local(uint8_t b) {
    return is_lower(b) || is_digit(b) || b == '.' || b == '_' || b == '+' || b == '-';
}

static inline int is_dom(uint8_t b) {
    return is_lower(b) || is_digit(b) || b == '-';
}

static inline int is_host(uint8_t b) {
    return is_lower(b) || is_digit(b) || b == '.' || b == '-';
}

static inline int is_url_body(uint8_t b) {
    return is_lower(b) || is_digit(b) || b == '.' || b == '_' || b == '~' || b == '/' || b == '-';
}

static uint8_t *build_log_corpus(int64_t n_lines, int64_t *out_len) {
    static const char *T[4] = {
        "GET /api/v1/users/42 200 18ms\n",
        "POST /auth/token/refresh 201 45ms\n",
        "WARN malformed-line-no-http-status\n",
        "DELETE /cache/items/99 404 120ms\n",
    };
    int64_t lens[4] = {30, 34, 35, 33};
    int64_t total = 0;
    for (int64_t i = 0; i < n_lines; i++) {
        total += lens[i & 3];
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)total);
    if (!buf) {
        return NULL;
    }
    int64_t pos = 0;
    for (int64_t i = 0; i < n_lines; i++) {
        int64_t k = i & 3;
        memcpy(buf + pos, T[k], (size_t)lens[k]);
        pos += lens[k];
    }
    *out_len = total;
    return buf;
}

static uint8_t *build_email_url_corpus(int64_t n_blocks, int64_t *out_len) {
    static const char *T[4] = {
        "contact alice.smith+ops@zedpl.dev or visit https://zedpl.dev/docs ",
        "mirror http://cdn-01.example.org/pkg/v2.tar and bob_9@mail.io ",
        "plain text without @valid or http:// broken: tokens 12345 foo.bar ",
        "alert ops-team@sub.domain.net see https://status.zedpl.dev/ok ",
    };
    int64_t lens[4] = {66, 62, 66, 62};
    int64_t total = 0;
    for (int64_t i = 0; i < n_blocks; i++) {
        total += lens[i & 3];
    }
    uint8_t *buf = (uint8_t *)malloc((size_t)total);
    if (!buf) {
        return NULL;
    }
    int64_t pos = 0;
    for (int64_t i = 0; i < n_blocks; i++) {
        int64_t k = i & 3;
        memcpy(buf + pos, T[k], (size_t)lens[k]);
        pos += lens[k];
    }
    *out_len = total;
    return buf;
}

static uint8_t *build_redos_corpus(int64_t n_bytes, int64_t *out_len) {
    uint8_t *buf = (uint8_t *)malloc((size_t)n_bytes);
    if (!buf) {
        return NULL;
    }
    for (int64_t i = 0; i < n_bytes; i++) {
        if ((i & 63) == 63) {
            buf[i] = (((i >> 6) & 1) == 0) ? (uint8_t)'!' : (uint8_t)'b';
        } else {
            buf[i] = (uint8_t)'a';
        }
    }
    *out_len = n_bytes;
    return buf;
}

static ScanRes dfa_log_parse(const uint8_t *buf, int64_t n) {
    int64_t st = 0;
    int64_t mstart = 0;
    int64_t matches = 0;
    uint64_t h = HASH_SEED;
    for (int64_t i = 0; i < n; i++) {
        uint8_t b = buf[i];
        if (st == 0) {
            if (is_upper(b)) {
                st = 1;
                mstart = i;
            }
        } else if (st <= 5) {
            if (is_upper(b)) {
                st++;
            } else if (b == ' ' && st >= 3) {
                st = 7;
            } else {
                st = 0;
            }
        } else if (st == 6) {
            st = (b == ' ') ? 7 : 0;
        } else if (st == 7) {
            st = (b == '/') ? 8 : 0;
        } else if (st == 8) {
            if (is_path(b)) {
                st = 8;
            } else if (b == ' ') {
                st = 9;
            } else {
                st = 0;
            }
        } else if (st == 9) {
            st = (b >= '1' && b <= '5') ? 10 : 0;
        } else if (st == 10 || st == 11) {
            st = is_digit(b) ? (st + 1) : 0;
        } else if (st == 12) {
            st = (b == ' ') ? 13 : 0;
        } else if (st == 13) {
            st = is_digit(b) ? 14 : 0;
        } else if (st == 14) {
            if (is_digit(b)) {
                st = 14;
            } else if (b == 'm') {
                st = 15;
            } else {
                st = 0;
            }
        } else {
            if (b == 's') {
                matches++;
                h = mix_span(h, mstart, i + 1, 1);
            }
            st = 0;
        }
    }
    ScanRes r = {matches, h};
    return r;
}

static inline int64_t step_email_url_pfx(int64_t st, uint8_t b) {
    if (st == 10) {
        if (b == 't') return 11;
        if (b == '@') return 2;
        return is_local(b) ? 1 : 0;
    }
    if (st == 11) {
        if (b == 't') return 12;
        if (b == '@') return 2;
        return is_local(b) ? 1 : 0;
    }
    if (st == 12) {
        if (b == 'p') return 13;
        if (b == '@') return 2;
        return is_local(b) ? 1 : 0;
    }
    if (st == 13) {
        if (b == 's') return 14;
        if (b == ':') return 15;
        if (b == '@') return 2;
        return is_local(b) ? 1 : 0;
    }
    if (st == 14) {
        if (b == ':') return 15;
        if (b == '@') return 2;
        return is_local(b) ? 1 : 0;
    }
    if (st == 15) return (b == '/') ? 16 : 0;
    if (st == 16) return (b == '/') ? 17 : 0;
    return is_host(b) ? 18 : 0;
}

static ScanRes dfa_email_url(const uint8_t *buf, int64_t n) {
    int64_t st = 0;
    int64_t mstart = 0;
    int64_t matches = 0;
    uint64_t h = HASH_SEED;
    for (int64_t i = 0; i < n; i++) {
        uint8_t b = buf[i];
        if (st == 0) {
            if (b == 'h') {
                st = 10;
                mstart = i;
            } else if (is_local(b)) {
                st = 1;
                mstart = i;
            }
        } else if (st == 1) {
            if (b == '@') st = 2;
            else if (is_local(b)) st = 1;
            else st = 0;
        } else if (st == 2) {
            st = is_dom(b) ? 3 : 0;
        } else if (st == 3) {
            if (b == '.') st = 4;
            else if (is_dom(b)) st = 3;
            else st = 0;
        } else if (st == 4) {
            st = is_dom(b) ? 5 : 0;
        } else if (st == 5) {
            if (is_dom(b)) st = 5;
            else if (b == '.') st = 4;
            else {
                matches++;
                h = mix_span(h, mstart, i, 1);
                st = 0;
            }
        } else if (st <= 17) {
            st = step_email_url_pfx(st, b);
        } else {
            if (is_url_body(b)) {
                st = 18;
            } else {
                matches++;
                h = mix_span(h, mstart, i, 2);
                st = 0;
            }
        }
    }
    if (st == 5) {
        matches++;
        h = mix_span(h, mstart, n, 1);
    } else if (st == 18) {
        matches++;
        h = mix_span(h, mstart, n, 2);
    }
    ScanRes r = {matches, h};
    return r;
}

static ScanRes dfa_redos_ab(const uint8_t *buf, int64_t n) {
    int64_t st = 0;
    int64_t mstart = 0;
    int64_t matches = 0;
    uint64_t h = HASH_SEED;
    for (int64_t i = 0; i < n; i++) {
        uint8_t b = buf[i];
        if (st == 0) {
            if (b == 'a') {
                st = 1;
                mstart = i;
            }
        } else {
            if (b == 'a') {
                st = 1;
            } else if (b == 'b') {
                matches++;
                h = mix_span(h, mstart, i + 1, 3);
                st = 0;
            } else {
                st = 0;
            }
        }
    }
    ScanRes r = {matches, h};
    return r;
}

static int run_one(const char *name, const uint8_t *buf, int64_t len, int64_t iters) {
    ScanRes res = {0, 0};
    for (int64_t it = 0; it < iters; it++) {
        if (strcmp(name, "log_parse") == 0) {
            res = dfa_log_parse(buf, len);
        } else if (strcmp(name, "email_url") == 0) {
            res = dfa_email_url(buf, len);
        } else {
            res = dfa_redos_ab(buf, len);
        }
    }
    printf("CHECK\t%s\tbytes=%lld\tmatches=%lld\tspan_hash=%llu\n",
           name,
           (long long)len,
           (long long)res.matches,
           (unsigned long long)res.hash);
    return 0;
}

int main(int argc, char **argv) {
    const char *mode = (argc > 1) ? argv[1] : "all";
    int64_t scale = (argc > 2) ? atoll(argv[2]) : 1;
    int64_t iters = (argc > 3) ? atoll(argv[3]) : 1;
    if (scale < 1) scale = 1;
    if (iters < 1) iters = 1;

    if (strcmp(mode, "log_parse") == 0 || strcmp(mode, "all") == 0) {
        int64_t len = 0;
        uint8_t *buf = build_log_corpus(1024 * scale, &len);
        run_one("log_parse", buf, len, iters);
        free(buf);
    }
    if (strcmp(mode, "email_url") == 0 || strcmp(mode, "all") == 0) {
        int64_t len = 0;
        uint8_t *buf = build_email_url_corpus(512 * scale, &len);
        run_one("email_url", buf, len, iters);
        free(buf);
    }
    if (strcmp(mode, "redos_ab") == 0 || strcmp(mode, "all") == 0) {
        int64_t len = 0;
        uint8_t *buf = build_redos_corpus(8192 * scale, &len);
        run_one("redos_ab", buf, len, iters);
        free(buf);
    }
    return 0;
}
