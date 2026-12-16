/*
 * Deterministic table-driven DFA log matcher (`regex_nfa_dfa`) — clean,
 * idiomatic modular C11 baseline.
 *
 * Scans `N` generated structured log lines against four DFA patterns:
 *   1. Timestamp: `\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}`
 *   2. Severity:  `\[(INFO|WARN|ERROR|FATAL)\]`
 *   3. Hex ID:    `id=0x[0-9a-f]{4,8}`
 *   4. KV pairs:  `[a-z]+=[0-9]+` (counts all non-overlapping matches)
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    DEFAULT_LINES = 65536,
    MIN_LINES = 16,
    MAX_LINES = 10000000,
    MAX_LINE_LEN = 128,
    LCG_SEED = 4096,
    LCG_MULT = 1103515245,
    LCG_INC = 12345,
    LCG_MASK = 2147483647,
    MALFORMED_MOD = 7,
    SEV_COUNT = 4,
    KEY_COUNT = 4,
    CHK_MULT = 31,
    TS_LEN = 19,
    HEX_PREFIX_LEN = 5,
    HEX_MIN_DIGITS = 4,
    HEX_MAX_DIGITS = 8,
    KV_START = 0,
    KV_KEY = 1,
    KV_EQ = 2,
    KV_VAL = 3
};

static const uint64_t MASK56 = UINT64_C(72057594037927935);

static const char *const SEVS[SEV_COUNT] = {"INFO", "WARN", "ERROR", "FATAL"};
static const char *const KEYS[KEY_COUNT] = {"lat", "code", "retry", "bytes"};

static int parse_lines(const char *arg, int fallback) {
    if (!arg || !*arg) {
        return fallback;
    }
    char *end = NULL;
    long v = strtol(arg, &end, 10);
    if (end == arg) {
        return fallback;
    }
    if (v < MIN_LINES) {
        return MIN_LINES;
    }
    if (v > MAX_LINES) {
        return MAX_LINES;
    }
    return (int)v;
}

static int is_digit(unsigned char c) { return c >= '0' && c <= '9'; }
static int is_lower(unsigned char c) { return c >= 'a' && c <= 'z'; }
static int is_hex_lower(unsigned char c) {
    return is_digit(c) || (c >= 'a' && c <= 'f');
}

/* DFA 1: `\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}` (character-class template). */
static int ts_step(int state, unsigned char c) {
    /* Class template: 0=digit, 1='-', 2='T', 3=':' */
    static const uint8_t EXPECT[TS_LEN] = {
        0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 2, 0, 0, 3, 0, 0, 3, 0, 0
    };
    uint8_t exp = EXPECT[state];
    int ok = (exp == 0 && is_digit(c)) || (exp == 1 && c == '-') ||
             (exp == 2 && c == 'T') || (exp == 3 && c == ':');
    return ok ? (state + 1) : 0;
}

static int dfa_match_timestamp(const char *s, int len) {
    for (int start = 0; start + TS_LEN <= len; start++) {
        int st = 0;
        for (int k = 0; k < TS_LEN; k++) {
            st = ts_step(st, (unsigned char)s[start + k]);
            if (st == 0) break;
        }
        if (st == TS_LEN) return 1;
    }
    return 0;
}

/* DFA 2: `\[(INFO|WARN|ERROR|FATAL)\]` */
static int dfa_match_severity(const char *s, int len) {
    for (int i = 0; i < len; i++) {
        if (s[i] != '[') continue;
        for (int k = 0; k < SEV_COUNT; k++) {
            int slen = (int)strlen(SEVS[k]);
            if (i + 1 + slen < len &&
                memcmp(s + i + 1, SEVS[k], (size_t)slen) == 0 &&
                s[i + 1 + slen] == ']') {
                return 1;
            }
        }
    }
    return 0;
}

/* DFA 3: `id=0x[0-9a-f]{4,8}` (bounded by non-hex or end of line). */
static int dfa_match_hex_id(const char *s, int len) {
    for (int i = 0; i + HEX_PREFIX_LEN + HEX_MIN_DIGITS <= len; i++) {
        if (s[i] == 'i' && s[i + 1] == 'd' && s[i + 2] == '=' &&
            s[i + 3] == '0' && s[i + 4] == 'x') {
            int p = i + HEX_PREFIX_LEN;
            int cnt = 0;
            while (p < len && is_hex_lower((unsigned char)s[p])) {
                p++;
                cnt++;
            }
            if (cnt >= HEX_MIN_DIGITS && cnt <= HEX_MAX_DIGITS) {
                return 1;
            }
        }
    }
    return 0;
}

/* DFA 4: counts all non-overlapping `[a-z]+=[0-9]+` matches in a log line. */
static int dfa_count_kv(const char *s, int len) {
    int st = KV_START;
    int count = 0;
    for (int i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        if (st == KV_START) {
            if (is_lower(c)) st = KV_KEY;
        } else if (st == KV_KEY) {
            if (is_lower(c)) {
                st = KV_KEY;
            } else if (c == '=') {
                st = KV_EQ;
            } else {
                st = KV_START;
            }
        } else if (st == KV_EQ) {
            if (is_digit(c)) {
                st = KV_VAL;
            } else if (is_lower(c)) {
                st = KV_KEY;
            } else {
                st = KV_START;
            }
        } else {
            if (is_digit(c)) {
                st = KV_VAL;
            } else {
                count++;
                st = is_lower(c) ? KV_KEY : KV_START;
            }
        }
    }
    if (st == KV_VAL) {
        count++;
    }
    return count;
}

static int build_log_line(int idx, uint64_t s1, uint64_t s2, char *buf) {
    int mon = (int)((s1 >> 16) % 12) + 1;
    int day = (int)((s1 >> 12) % 28) + 1;
    int hr = (int)((s1 >> 8) % 24);
    int mn = (int)((s1 >> 2) % 60);
    int sc = (int)(s2 % 60);
    int sev = (int)((s2 >> 6) % SEV_COUNT);
    unsigned int hex_id = (unsigned int)(((s2 >> 10) & 0xFFFFFU) + 0x1000U);
    int k1 = (int)((s2 >> 18) % KEY_COUNT);
    int k2 = (k1 + 1) % KEY_COUNT;
    int v1 = (int)((s1 >> 4) % 900) + 10;
    int v2 = (int)((s2 >> 2) % 500) + 100;

    int kind = idx % MALFORMED_MOD;
    if (kind == 0) {
        return snprintf(buf, MAX_LINE_LEN,
                        "2026/%02d/%02d %02d:%02d:%02d [debug] id=0xab %s=err",
                        mon, day, hr, mn, sc, KEYS[k1]);
    }
    if (kind == 3) {
        return snprintf(buf, MAX_LINE_LEN,
                        "2026-%02d-%02dT%02d:%02d:%02d [%s] id=0x%x %s=%d",
                        mon, day, hr, mn, sc, SEVS[sev], hex_id & 0xFFU, KEYS[k1], v1);
    }
    return snprintf(buf, MAX_LINE_LEN,
                    "2026-%02d-%02dT%02d:%02d:%02d [%s] id=0x%x %s=%d %s=%d",
                    mon, day, hr, mn, sc, SEVS[sev], hex_id, KEYS[k1], v1, KEYS[k2], v2);
}

int main(int argc, char **argv) {
    int total_lines = (argc >= 2) ? parse_lines(argv[1], DEFAULT_LINES) : DEFAULT_LINES;

    uint64_t rng = LCG_SEED;
    int ts_hits = 0;
    int sev_hits = 0;
    int hex_hits = 0;
    int kv_hits = 0;
    uint64_t chk = 0;
    char buf[MAX_LINE_LEN];

    for (int i = 0; i < total_lines; i++) {
        uint64_t s1 = (rng * (uint64_t)LCG_MULT + (uint64_t)LCG_INC) & (uint64_t)LCG_MASK;
        uint64_t s2 = (s1 * (uint64_t)LCG_MULT + (uint64_t)LCG_INC) & (uint64_t)LCG_MASK;
        rng = s2;

        int len = build_log_line(i, s1, s2, buf);
        int ts = dfa_match_timestamp(buf, len);
        int sev = dfa_match_severity(buf, len);
        int hx = dfa_match_hex_id(buf, len);
        int kv = dfa_count_kv(buf, len);

        ts_hits += ts;
        sev_hits += sev;
        hex_hits += hx;
        kv_hits += kv;
        chk = (chk * (uint64_t)CHK_MULT
               + (uint64_t)(ts * 8 + sev * 4 + hx * 2 + kv))
              & MASK56;
    }

    printf("lines=%d ts=%d sev=%d hex=%d kv=%d chk=%014llx\n",
           total_lines, ts_hits, sev_hits, hex_hits, kv_hits,
           (unsigned long long)chk);
    return 0;
}
