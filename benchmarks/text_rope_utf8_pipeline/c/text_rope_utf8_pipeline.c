/* Idiomatic naive C11 (-O3) reference for text_rope_utf8_pipeline.
 * Multi-stage malloc/buffer UTF-8 trim -> split -> filter -> codepoint-slice -> join -> hash
 * matching Zed's Utf8String pipeline bit-for-bit.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_N = 8192,
    TEST_N = 64,
    MAX_N = 500000,
    MIN_WORD_CP = 3,
    SLICE_CP = 4,
    HASH_MOD = 1000000007,
    HASH_MUL = 31
};

static const char *pick_token(int64_t k) {
    static const char *const TOKS[8] = {
        "caf\xC3\xA9",
        "na\xC3\xAFve",
        "\xCE\xB1\xCE\xB2\xCE\xB3\xCE\xB4",
        "ok",
        "stream",
        "\xE2\x80\x94",
        "delta42",
        "zedpl"
    };
    return TOKS[k % 8];
}

static size_t utf8_cp_len(const char *s, size_t blen) {
    size_t cp = 0;
    for (size_t i = 0; i < blen; i++) {
        if (((unsigned char)s[i] & 0xC0U) != 0x80U) {
            cp++;
        }
    }
    return cp;
}

static size_t utf8_cp_prefix_bytes(const char *s, size_t blen, size_t max_cp) {
    size_t cp = 0;
    size_t i = 0;
    while (i < blen && cp < max_cp) {
        unsigned char c = (unsigned char)s[i];
        size_t step = (c < 0x80U) ? 1 : ((c & 0xE0U) == 0xC0U ? 2 : ((c & 0xF0U) == 0xE0U ? 3 : 4));
        if (i + step > blen) {
            break;
        }
        i += step;
        cp++;
    }
    return i;
}

static char *make_record(int64_t i) {
    const char *t0 = pick_token(i);
    const char *t1 = pick_token(i * 3 + 1);
    const char *t2 = pick_token(i * 5 + 2);
    const char *t3 = pick_token(i * 7 + 3);
    size_t need = 2 + strlen(t0) + 1 + strlen(t1) + 1 + strlen(t2) + 1 + strlen(t3) + 2 + 1;
    char *buf = (char *)malloc(need);
    if (!buf) {
        exit(1);
    }
    snprintf(buf, need, "  %s %s %s %s  ", t0, t1, t2, t3);
    return buf;
}

static char *str_trim_alloc(const char *s) {
    size_t len = strlen(s);
    size_t start = 0;
    while (start < len && (s[start] == ' ' || s[start] == '\t' || s[start] == '\n' || s[start] == '\r')) {
        start++;
    }
    size_t end = len;
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t'
        || s[end - 1] == '\n' || s[end - 1] == '\r')) {
        end--;
    }
    size_t out_len = end - start;
    char *out = (char *)malloc(out_len + 1);
    if (!out) {
        exit(1);
    }
    memcpy(out, s + start, out_len);
    out[out_len] = '\0';
    return out;
}

static int64_t hash_bytes(int64_t seed, const char *s, size_t blen) {
    int64_t h = seed;
    for (size_t i = 0; i < blen; i++) {
        h = (h * HASH_MUL + (int64_t)(unsigned char)s[i] + 1) % HASH_MOD;
    }
    return h;
}

int main(int argc, char **argv) {
    int64_t n = DEFAULT_N;
    if (argc > 1) {
        if (strcmp(argv[1], "--test") == 0) {
            n = TEST_N;
        } else {
            long p = strtol(argv[1], NULL, 10);
            n = (p < 0) ? 0 : (p > MAX_N ? MAX_N : (int64_t)p);
        }
    }

    int64_t total_words = 0;
    int64_t total_bytes = 0;
    int64_t hash = 0;

    for (int64_t i = 0; i < n; i++) {
        char *raw = make_record(i);
        char *trimmed = str_trim_alloc(raw);
        free(raw);

        /* Stage 2-4: split on ' ', filter cp_len >= 3, slice to 4 codepoints */
        char *slices[16];
        size_t slice_lens[16];
        size_t kept_cnt = 0;
        size_t joined_len = 0;

        const char *p = trimmed;
        while (*p != '\0') {
            const char *sep = strchr(p, ' ');
            size_t tok_len = sep ? (size_t)(sep - p) : strlen(p);
            if (utf8_cp_len(p, tok_len) >= MIN_WORD_CP && kept_cnt < 16) {
                size_t pref = utf8_cp_prefix_bytes(p, tok_len, SLICE_CP);
                char *sl = (char *)malloc(pref + 1);
                if (!sl) {
                    exit(1);
                }
                memcpy(sl, p, pref);
                sl[pref] = '\0';
                slices[kept_cnt] = sl;
                slice_lens[kept_cnt] = pref;
                if (kept_cnt > 0) {
                    joined_len += 1;
                }
                joined_len += pref;
                kept_cnt++;
            }
            if (!sep) {
                break;
            }
            p = sep + 1;
        }
        free(trimmed);

        /* Stage 5: join with '-' and hash */
        char *joined = (char *)malloc(joined_len + 1);
        if (!joined) {
            exit(1);
        }
        size_t pos = 0;
        for (size_t k = 0; k < kept_cnt; k++) {
            if (k > 0) {
                joined[pos++] = '-';
            }
            memcpy(joined + pos, slices[k], slice_lens[k]);
            pos += slice_lens[k];
            free(slices[k]);
        }
        joined[pos] = '\0';

        total_words += (int64_t)kept_cnt;
        total_bytes += (int64_t)pos;
        hash = hash_bytes(hash, joined, pos);
        free(joined);
    }

    printf("records=%lld words=%lld bytes=%lld hash=%lld\n",
           (long long)n, (long long)total_words, (long long)total_bytes, (long long)hash);
    return 0;
}
