/*
 * utf8_rope_tokenize - Multi-stage UTF-8 string normalize/tokenize/filter/checksum C11 baseline.
 *
 * Idiomatic modular C11 baseline: separate stage functions allocating and freeing
 * intermediate string buffers and token arrays between stages.
 *
 * Usage: utf8_rope_tokenize [N] (default N = 4096)
 */
#include <ctype.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_N = 4096,
    MIN_N = 16,
    MAX_N = 262144,
    TEMPLATE_COUNT = 4,
    MIN_TOKEN_LEN = 5
};

static const uint32_t FNV1A_OFFSET_32 = UINT32_C(0x811C9DC5);
static const uint32_t FNV1A_PRIME_32 = UINT32_C(0x01000193);

typedef struct {
    char *data;
    size_t len;
} StrBuf;

typedef struct {
    StrBuf *items;
    size_t len;
} StrVec;

static void str_push(StrBuf *sb, size_t *cap, const char *s, size_t n) {
    if (sb->len + n + 1 > *cap) {
        size_t ncap = (*cap == 0) ? 64 : (*cap * 2);
        while (ncap < sb->len + n + 1) {
            ncap *= 2;
        }
        char *p = (char *)realloc(sb->data, ncap);
        if (!p) {
            exit(1);
        }
        sb->data = p;
        *cap = ncap;
    }
    memcpy(sb->data + sb->len, s, n);
    sb->len += n;
    sb->data[sb->len] = '\0';
}

static StrBuf build_raw_text(int64_t n) {
    StrBuf sb = {NULL, 0};
    size_t cap = 0;
    str_push(&sb, &cap, "  ", 2);
    char tok[32];
    for (int64_t i = 0; i < n; ++i) {
        if (i > 0) {
            str_push(&sb, &cap, ",", 1);
        }
        const int kind = (int)(i % TEMPLATE_COUNT);
        const int d = (int)(i % 10);
        int len = 0;
        if (kind == 0) {
            len = snprintf(tok, sizeof(tok), "  Tok%dA  ", d);
        } else if (kind == 1) {
            len = snprintf(tok, sizeof(tok), "  Hi%d ", d);
        } else if (kind == 2) {
            len = snprintf(tok, sizeof(tok), " Alpha%dX ", d);
        } else {
            len = snprintf(tok, sizeof(tok), " Ok%d  ", d);
        }
        str_push(&sb, &cap, tok, (size_t)len);
    }
    str_push(&sb, &cap, "  ", 2);
    return sb;
}

static StrBuf normalize_text(const StrBuf *raw) {
    size_t s = 0;
    size_t e = raw->len;
    while (s < e && isspace((unsigned char)raw->data[s])) {
        s++;
    }
    while (e > s && isspace((unsigned char)raw->data[e - 1])) {
        e--;
    }
    const size_t body_len = e - s;
    const char *suffix = ",end00";
    const size_t suf_len = 6;
    char *buf = (char *)malloc(body_len + suf_len + 1);
    if (!buf) {
        exit(1);
    }
    for (size_t i = 0; i < body_len; ++i) {
        buf[i] = (char)tolower((unsigned char)raw->data[s + i]);
    }
    memcpy(buf + body_len, suffix, suf_len);
    buf[body_len + suf_len] = '\0';
    StrBuf out = {buf, body_len + suf_len};
    return out;
}

static StrVec tokenize_csv(const StrBuf *norm) {
    size_t cap = 16;
    size_t len = 0;
    StrBuf *items = (StrBuf *)malloc(cap * sizeof(StrBuf));
    if (!items) {
        exit(1);
    }
    size_t start = 0;
    for (size_t i = 0; i <= norm->len; ++i) {
        if (i == norm->len || norm->data[i] == ',') {
            size_t s = start;
            size_t e = i;
            while (s < e && isspace((unsigned char)norm->data[s])) {
                s++;
            }
            while (e > s && isspace((unsigned char)norm->data[e - 1])) {
                e--;
            }
            const size_t tlen = e - s;
            char *copy = (char *)malloc(tlen + 1);
            if (!copy) {
                exit(1);
            }
            if (tlen > 0) {
                memcpy(copy, norm->data + s, tlen);
            }
            copy[tlen] = '\0';
            if (len == cap) {
                cap *= 2;
                StrBuf *next = (StrBuf *)realloc(items, cap * sizeof(StrBuf));
                if (!next) {
                    exit(1);
                }
                items = next;
            }
            items[len].data = copy;
            items[len].len = tlen;
            len++;
            start = i + 1;
        }
    }
    StrVec out = {items, len};
    return out;
}

static StrVec filter_tokens(const StrVec *toks) {
    StrBuf *items = (StrBuf *)malloc((toks->len > 0 ? toks->len : 1) * sizeof(StrBuf));
    if (!items) {
        exit(1);
    }
    size_t len = 0;
    for (size_t i = 0; i < toks->len; ++i) {
        if (toks->items[i].len >= (size_t)MIN_TOKEN_LEN) {
            const size_t tlen = toks->items[i].len;
            char *copy = (char *)malloc(tlen + 1);
            if (!copy) {
                exit(1);
            }
            memcpy(copy, toks->items[i].data, tlen + 1);
            items[len].data = copy;
            items[len].len = tlen;
            len++;
        }
    }
    StrVec out = {items, len};
    return out;
}

static uint32_t checksum_tokens(const StrVec *toks) {
    uint32_t h = FNV1A_OFFSET_32;
    for (size_t i = 0; i < toks->len; ++i) {
        for (size_t j = 0; j < toks->items[i].len; ++j) {
            h = (h ^ (uint8_t)toks->items[i].data[j]) * FNV1A_PRIME_32;
        }
    }
    return h;
}

static void free_strvec(StrVec *v) {
    for (size_t i = 0; i < v->len; ++i) {
        free(v->items[i].data);
    }
    free(v->items);
}

static int64_t parse_arg(const char *s) {
    if (!s || !*s) {
        return DEFAULT_N;
    }
    char *end = NULL;
    long long v = strtoll(s, &end, 10);
    if (end == s || v < 0) {
        return DEFAULT_N;
    }
    if (v > MAX_N) {
        return MAX_N;
    }
    return (int64_t)v;
}

int main(int argc, char **argv) {
    int64_t n = (argc > 1) ? parse_arg(argv[1]) : DEFAULT_N;
    if (n < MIN_N) {
        n = MIN_N;
    }
    StrBuf raw = build_raw_text(n);
    StrBuf norm = normalize_text(&raw);
    free(raw.data);
    StrVec toks = tokenize_csv(&norm);
    free(norm.data);
    StrVec kept = filter_tokens(&toks);
    free_strvec(&toks);
    const uint32_t chk = checksum_tokens(&kept);
    printf("n=%" PRId64 " kept=%zu chk=%08" PRIx32 "\n", n, kept.len, chk);
    free_strvec(&kept);
    return 0;
}
