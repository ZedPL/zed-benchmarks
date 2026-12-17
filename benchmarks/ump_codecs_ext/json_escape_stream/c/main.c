/*
 * json_escape_stream - 4-stage NDJSON escape stream pipeline C11 baseline.
 *
 * Idiomatic modular C11 baseline: separate stage functions allocating and
 * freeing intermediate heap buffers between stages (no manual loop fusion).
 *
 * Usage: json_escape_stream [N] (default N = 4096)
 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_N = 4096,
    MIN_N = 16,
    MAX_N = 262144,
    TAG_MOD = 4,
    SCORE_MUL = 137,
    SCORE_ADD = 41,
    SCORE_MOD = 4096,
    CHK_MUL = 31,
    CHK_MOD = 1000000007
};

typedef struct {
    char *data;
    size_t len;
} StrBuf;

typedef struct {
    StrBuf *data;
    size_t len;
} StrVec;

typedef struct {
    int64_t *data;
    size_t len;
} IntVec;

static StrBuf build_escaped_ndjson(int64_t n) {
    const size_t cap = (size_t)n * 32 + 1;
    char *buf = (char *)malloc(cap);
    if (!buf) {
        exit(1);
    }
    size_t pos = 0;
    for (int64_t i = 0; i < n; ++i) {
        const int64_t tag = i % TAG_MOD;
        const int64_t score = (i * SCORE_MUL + SCORE_ADD) % SCORE_MOD;
        int written = snprintf(buf + pos, cap - pos,
                               "k%" PRId64 "\\t\\\"score:%" PRId64 "\\\"\\\\ok\\n",
                               tag, score);
        if (written < 0) {
            exit(1);
        }
        pos += (size_t)written;
    }
    buf[pos] = '\0';
    StrBuf out = {buf, pos};
    return out;
}

static StrBuf unescape_json_strings(const StrBuf *raw) {
    char *buf = (char *)malloc(raw->len + 1);
    if (!buf) {
        exit(1);
    }
    size_t out_pos = 0;
    size_t pos = 0;
    while (pos < raw->len) {
        if (raw->data[pos] == '\\' && pos + 1 < raw->len) {
            const char nxt = raw->data[pos + 1];
            if (nxt == 'n') {
                buf[out_pos++] = '\n';
            } else if (nxt == 't') {
                buf[out_pos++] = '\t';
            } else if (nxt == '"') {
                buf[out_pos++] = '"';
            } else if (nxt == '\\') {
                buf[out_pos++] = '\\';
            } else {
                buf[out_pos++] = nxt;
            }
            pos += 2;
        } else {
            buf[out_pos++] = raw->data[pos++];
        }
    }
    buf[out_pos] = '\0';
    StrBuf out = {buf, out_pos};
    return out;
}

static StrVec split_ndjson_lines(const StrBuf *s) {
    size_t cap = 64;
    StrBuf *arr = (StrBuf *)malloc(cap * sizeof(StrBuf));
    if (!arr) {
        exit(1);
    }
    size_t count = 0;
    size_t start = 0;
    for (size_t i = 0; i <= s->len; ++i) {
        if (i == s->len || s->data[i] == '\n') {
            const size_t seg_len = i - start;
            if (seg_len > 0) {
                if (count == cap) {
                    cap *= 2;
                    arr = (StrBuf *)realloc(arr, cap * sizeof(StrBuf));
                    if (!arr) {
                        exit(1);
                    }
                }
                char *copy = (char *)malloc(seg_len + 1);
                if (!copy) {
                    exit(1);
                }
                memcpy(copy, s->data + start, seg_len);
                copy[seg_len] = '\0';
                arr[count].data = copy;
                arr[count].len = seg_len;
                count++;
            }
            start = i + 1;
        }
    }
    StrVec out = {arr, count};
    return out;
}

static int64_t parse_line_score(const StrBuf *line) {
    int in_num = 0;
    int64_t acc = 0;
    for (size_t i = 0; i < line->len; ++i) {
        const char c = line->data[i];
        if (!in_num) {
            if (c == ':') {
                in_num = 1;
            }
        } else if (c >= '0' && c <= '9') {
            acc = acc * 10 + (int64_t)(c - '0');
        } else {
            break;
        }
    }
    return acc;
}

static IntVec parse_scores(const StrVec *lines) {
    int64_t *arr = (int64_t *)malloc((lines->len > 0 ? lines->len : 1) * sizeof(int64_t));
    if (!arr) {
        exit(1);
    }
    for (size_t i = 0; i < lines->len; ++i) {
        arr[i] = parse_line_score(&lines->data[i]);
    }
    IntVec out = {arr, lines->len};
    return out;
}

static int64_t fold_checksum(const IntVec *scores) {
    int64_t acc = 0;
    for (size_t i = 0; i < scores->len; ++i) {
        acc = (acc * CHK_MUL + scores->data[i]) % CHK_MOD;
    }
    return acc;
}

static void free_str_vec(StrVec *v) {
    for (size_t i = 0; i < v->len; ++i) {
        free(v->data[i].data);
    }
    free(v->data);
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
    StrBuf raw = build_escaped_ndjson(n);
    StrBuf unescaped = unescape_json_strings(&raw);
    free(raw.data);
    StrVec lines = split_ndjson_lines(&unescaped);
    free(unescaped.data);
    IntVec scores = parse_scores(&lines);
    const int64_t chk = fold_checksum(&scores);
    printf("n=%" PRId64 " lines=%zu scores=%zu chk=%" PRId64 "\n",
           n, lines.len, scores.len, chk);
    free(scores.data);
    free_str_vec(&lines);
    return 0;
}
