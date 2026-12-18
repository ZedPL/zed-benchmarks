/*
 * Apples-to-apples C11 (-O3 -march=native) Staged 64-bit SWAR JSON Structural-Index
 * Parser, RFC 8259 Validator, Field-Sum Query & Fail-Closed Negative Controls.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  ERR_OK = 0,
  ERR_UNCLOSED_STR = 1,
  ERR_BAD_ESCAPE = 2,
  ERR_CTRL_IN_STR = 3,
  ERR_TRAILING_COMMA = 4,
  ERR_MISMATCH_BRACKET = 5,
  ERR_UNQUOTED_KEY = 6,
  ERR_MISSING_COLON = 7,
  ERR_BAD_LITERAL = 8,
  ERR_BAD_NUMBER = 9,
  ERR_TRAILING_GARBAGE = 10,
  ERR_DEPTH_OVERFLOW = 11,
};

enum {
  TOK_LBRACE = 1,
  TOK_RBRACE = 2,
  TOK_LBRACK = 3,
  TOK_RBRACK = 4,
  TOK_COLON = 5,
  TOK_COMMA = 6,
  TOK_STR_START = 7,
  TOK_STR_END = 8,
};

enum { CTX_OBJ = 1, CTX_ARR = 2, MAX_DEPTH = 64 };

static const uint64_t SWAR_LO = 0x0101010101010101ULL;
static const uint64_t SWAR_HI = 0x8080808080808080ULL;
static const uint64_t SWAR_QUOTE = 0x2222222222222222ULL;
static const uint64_t SWAR_BSLASH = 0x5C5C5C5C5C5C5C5CULL;
static const uint64_t SWAR_LBRACE = 0x7B7B7B7B7B7B7B7BULL;
static const uint64_t SWAR_RBRACE = 0x7D7D7D7D7D7D7D7DULL;
static const uint64_t SWAR_LBRACK = 0x5B5B5B5B5B5B5B5BULL;
static const uint64_t SWAR_RBRACK = 0x5D5D5D5D5D5D5D5DULL;
static const uint64_t SWAR_COLON = 0x3A3A3A3A3A3A3A3AULL;
static const uint64_t SWAR_COMMA = 0x2C2C2C2C2C2C2C2CULL;
static const uint64_t SWAR_CTRL = 0x2020202020202020ULL;

static inline uint32_t next_rng(uint32_t s) {
  return (uint32_t)((s * 1103515245ULL + 12345ULL) & 0x7FFFFFFFULL);
}

static inline uint32_t fnv_step(uint32_t h, uint8_t b) { return (h ^ b) * 0x01000193U; }

static inline uint32_t fnv_i64(uint32_t h, int64_t v) {
  uint32_t u = (uint32_t)v;
  h = fnv_step(h, (uint8_t)(u & 0xFFU));
  h = fnv_step(h, (uint8_t)((u >> 8) & 0xFFU));
  h = fnv_step(h, (uint8_t)((u >> 16) & 0xFFU));
  return fnv_step(h, (uint8_t)((u >> 24) & 0xFFU));
}

static inline uint64_t swar_eq64(uint64_t w, uint64_t pat) {
  uint64_t x = w ^ pat;
  return (x - SWAR_LO) & ~x & SWAR_HI;
}

static inline uint64_t swar_ctrl64(uint64_t w) { return (w - SWAR_CTRL) & ~w & SWAR_HI; }

static inline uint64_t load_u64(const uint8_t *p) {
  uint64_t w;
  memcpy(&w, p, sizeof(w));
  return w;
}

static inline int is_ws(uint8_t b) { return b == ' ' || b == '\t' || b == '\n' || b == '\r'; }

static inline int is_hex(uint8_t b) {
  return (b >= '0' && b <= '9') || (b >= 'A' && b <= 'F') || (b >= 'a' && b <= 'f');
}

static inline uint8_t struct_kind(uint8_t b) {
  switch (b) {
    case '{': return TOK_LBRACE;
    case '}': return TOK_RBRACE;
    case '[': return TOK_LBRACK;
    case ']': return TOK_RBRACK;
    case ':': return TOK_COLON;
    case ',': return TOK_COMMA;
    default: return 0;
  }
}

static int64_t check_escape(const uint8_t *bs, size_t i, size_t n) {
  if (i + 1 >= n) return -1;
  uint8_t c = bs[i + 1];
  if (c == '"' || c == '\\' || c == '/' || c == 'b' || c == 'f' || c == 'n' || c == 'r' || c == 't') {
    return (int64_t)(i + 2);
  }
  if (c == 'u' && i + 5 < n && is_hex(bs[i + 2]) && is_hex(bs[i + 3]) && is_hex(bs[i + 4]) &&
      is_hex(bs[i + 5])) {
    return (int64_t)(i + 6);
  }
  return -1;
}

static int scan_string_swar(const uint8_t *bs, size_t start, size_t n, size_t *out_end) {
  size_t i = start;
  while (i < n) {
    if (i + 8 <= n) {
      uint64_t w = load_u64(bs + i);
      if ((swar_eq64(w, SWAR_QUOTE) | swar_eq64(w, SWAR_BSLASH) | swar_ctrl64(w)) == 0) {
        i += 8;
        continue;
      }
    }
    uint8_t b = bs[i];
    if (b == '"') {
      *out_end = i;
      return ERR_OK;
    }
    if (b == '\\') {
      int64_t nxt = check_escape(bs, i, n);
      if (nxt < 0) return ERR_BAD_ESCAPE;
      i = (size_t)nxt;
      continue;
    }
    if (b < 32) return ERR_CTRL_IN_STR;
    i++;
  }
  return ERR_UNCLOSED_STR;
}

static inline uint64_t swar_any_struct64(uint64_t w) {
  return swar_eq64(w, SWAR_LBRACE) | swar_eq64(w, SWAR_RBRACE) | swar_eq64(w, SWAR_LBRACK) |
         swar_eq64(w, SWAR_RBRACK) | swar_eq64(w, SWAR_COLON) | swar_eq64(w, SWAR_COMMA) |
         swar_eq64(w, SWAR_QUOTE);
}

static int scan_stage1_swar(const uint8_t *bs, size_t n, int64_t *tape, size_t *out_tlen) {
  size_t i = 0, tlen = 0;
  while (i < n) {
    if (i + 8 <= n && swar_any_struct64(load_u64(bs + i)) == 0) {
      i += 8;
      continue;
    }
    uint8_t b = bs[i];
    if (b == '"') {
      size_t end_pos = 0;
      int serr = scan_string_swar(bs, i + 1, n, &end_pos);
      if (serr != ERR_OK) return serr;
      tape[tlen++] = ((int64_t)i << 8) | TOK_STR_START;
      tape[tlen++] = ((int64_t)end_pos << 8) | TOK_STR_END;
      i = end_pos + 1;
      continue;
    }
    uint8_t k = struct_kind(b);
    if (k != 0) tape[tlen++] = ((int64_t)i << 8) | k;
    i++;
  }
  *out_tlen = tlen;
  return ERR_OK;
}

static size_t skip_ws(const uint8_t *bs, size_t lo, size_t hi) {
  while (lo < hi && is_ws(bs[lo])) lo++;
  return lo;
}

static size_t trim_ws_end(const uint8_t *bs, size_t lo, size_t hi) {
  while (hi > lo && is_ws(bs[hi - 1])) hi--;
  return hi;
}

static int all_ws(const uint8_t *bs, size_t lo, size_t hi) { return skip_ws(bs, lo, hi) >= hi; }

static int parse_json_number(const uint8_t *bs, size_t lo, size_t hi, int64_t *out_val) {
  if (lo >= hi) return ERR_BAD_NUMBER;
  int neg = (bs[lo] == '-');
  size_t p = neg ? lo + 1 : lo;
  if (p >= hi) return ERR_BAD_NUMBER;
  uint8_t d0 = bs[p];
  if (d0 < '0' || d0 > '9') return ERR_BAD_NUMBER;
  if (d0 == '0' && p + 1 < hi && bs[p + 1] >= '0' && bs[p + 1] <= '9') return ERR_BAD_NUMBER;
  int64_t acc = 0;
  for (size_t i = p; i < hi; i++) {
    uint8_t c = bs[i];
    if (c < '0' || c > '9') return ERR_BAD_NUMBER;
    acc = acc * 10 + (c - '0');
  }
  *out_val = neg ? -acc : acc;
  return ERR_OK;
}

static int validate_prim(const uint8_t *bs, size_t lo, size_t hi, int64_t *out_val) {
  size_t s = skip_ws(bs, lo, hi);
  size_t e = trim_ws_end(bs, s, hi);
  size_t len = e - s;
  *out_val = 0;
  if (len == 0) return ERR_BAD_LITERAL;
  uint8_t b0 = bs[s];
  if (b0 == 't') return (len == 4 && memcmp(bs + s, "true", 4) == 0) ? ERR_OK : ERR_BAD_LITERAL;
  if (b0 == 'f') return (len == 5 && memcmp(bs + s, "false", 5) == 0) ? ERR_OK : ERR_BAD_LITERAL;
  if (b0 == 'n') return (len == 4 && memcmp(bs + s, "null", 4) == 0) ? ERR_OK : ERR_BAD_LITERAL;
  if (b0 == '-' || (b0 >= '0' && b0 <= '9')) return parse_json_number(bs, s, e, out_val);
  return ERR_BAD_LITERAL;
}

static inline int match_query_key(const uint8_t *bs, size_t lo, size_t hi) {
  size_t len = hi - lo;
  if (len == 6 && memcmp(bs + lo, "amount", 6) == 0) return 1;
  if (len == 3 && memcmp(bs + lo, "qty", 3) == 0) return 2;
  return 0;
}

typedef struct {
  uint8_t stack[MAX_DEPTH];
  size_t ti, sp, last_pos;
  int st, key_tag, done;
  int64_t sum_amt, sum_qty;
} Stage2State;

static inline int step_key_c(const uint8_t *bs, const int64_t *tape, Stage2State *s, size_t pos,
                             uint8_t kind) {
  if (kind == TOK_RBRACE && s->st == 1 && all_ws(bs, s->last_pos, pos)) {
    if (s->sp == 0 || s->stack[s->sp - 1] != CTX_OBJ) return ERR_MISMATCH_BRACKET;
    s->sp--;
    s->last_pos = pos + 1;
    s->ti++;
    s->st = 3;
    if (s->sp == 0) s->done = 1;
    return ERR_OK;
  }
  if (kind == TOK_RBRACE && s->st == 4) return ERR_TRAILING_COMMA;
  if (kind == TOK_STR_START && all_ws(bs, s->last_pos, pos)) {
    size_t end_pos = (size_t)(tape[s->ti + 1] >> 8);
    s->key_tag = match_query_key(bs, pos + 1, end_pos);
    s->last_pos = end_pos + 1;
    s->ti += 2;
    s->st = 2;
    return ERR_OK;
  }
  return ERR_UNQUOTED_KEY;
}

static inline int step_val_c(const uint8_t *bs, const int64_t *tape, Stage2State *s, size_t pos,
                             uint8_t kind) {
  if (kind == TOK_RBRACK && s->st == 5 && all_ws(bs, s->last_pos, pos)) {
    if (s->sp == 0 || s->stack[s->sp - 1] != CTX_ARR) return ERR_MISMATCH_BRACKET;
    s->sp--;
    s->last_pos = pos + 1;
    s->ti++;
    s->st = 3;
    if (s->sp == 0) s->done = 1;
    return ERR_OK;
  }
  if ((kind == TOK_LBRACE || kind == TOK_LBRACK) && all_ws(bs, s->last_pos, pos)) {
    if (s->sp >= MAX_DEPTH) return ERR_DEPTH_OVERFLOW;
    s->stack[s->sp++] = (kind == TOK_LBRACE) ? CTX_OBJ : CTX_ARR;
    s->last_pos = pos + 1;
    s->ti++;
    s->st = (kind == TOK_LBRACE) ? 1 : 5;
    s->key_tag = 0;
    return ERR_OK;
  }
  if (kind == TOK_STR_START && all_ws(bs, s->last_pos, pos)) {
    size_t end_pos = (size_t)(tape[s->ti + 1] >> 8);
    s->last_pos = end_pos + 1;
    s->ti += 2;
    s->st = 3;
    s->key_tag = 0;
    if (s->sp == 0) s->done = 1;
    return ERR_OK;
  }
  if (kind == TOK_COMMA || kind == TOK_RBRACE || kind == TOK_RBRACK) {
    if (all_ws(bs, s->last_pos, pos)) return ERR_TRAILING_COMMA;
    int64_t pval = 0;
    int perr = validate_prim(bs, s->last_pos, pos, &pval);
    if (perr != ERR_OK) return perr;
    if (s->key_tag == 1) s->sum_amt += pval;
    else if (s->key_tag == 2) s->sum_qty += pval;
    s->key_tag = 0;
    s->last_pos = pos;
    s->st = 3;
    return ERR_OK;
  }
  return ERR_BAD_LITERAL;
}

static inline int step_after_c(const uint8_t *bs, Stage2State *s, size_t pos, uint8_t kind) {
  if (!all_ws(bs, s->last_pos, pos)) return ERR_TRAILING_GARBAGE;
  if (kind == TOK_COMMA) {
    if (s->sp == 0) return ERR_TRAILING_GARBAGE;
    s->last_pos = pos + 1;
    s->ti++;
    s->st = (s->stack[s->sp - 1] == CTX_OBJ) ? 4 : 0;
    return ERR_OK;
  }
  if (kind == TOK_RBRACE || kind == TOK_RBRACK) {
    uint8_t want = (kind == TOK_RBRACE) ? CTX_OBJ : CTX_ARR;
    if (s->sp == 0 || s->stack[s->sp - 1] != want) return ERR_MISMATCH_BRACKET;
    s->sp--;
    s->last_pos = pos + 1;
    s->ti++;
    if (s->sp == 0) s->done = 1;
    return ERR_OK;
  }
  return ERR_TRAILING_GARBAGE;
}

static int validate_stage2(const uint8_t *bs, size_t n, const int64_t *tape, size_t tlen,
                           int64_t *out_amt, int64_t *out_qty) {
  if (tlen == 0) return ERR_BAD_LITERAL;
  size_t first_pos = (size_t)(tape[0] >> 8);
  if (!all_ws(bs, 0, first_pos)) return ERR_TRAILING_GARBAGE;
  Stage2State s;
  memset(&s, 0, sizeof(s));
  s.last_pos = first_pos;
  while (s.ti < tlen && !s.done) {
    size_t pos = (size_t)(tape[s.ti] >> 8);
    uint8_t kind = (uint8_t)(tape[s.ti] & 0xFF);
    int err = ERR_OK;
    if (s.st == 1 || s.st == 4) err = step_key_c(bs, tape, &s, pos, kind);
    else if (s.st == 2) {
      if (kind == TOK_COLON && all_ws(bs, s.last_pos, pos)) {
        s.last_pos = pos + 1;
        s.ti++;
        s.st = 0;
      } else err = ERR_MISSING_COLON;
    } else if (s.st == 0 || s.st == 5) err = step_val_c(bs, tape, &s, pos, kind);
    else err = step_after_c(bs, &s, pos, kind);
    if (err != ERR_OK) return err;
  }
  if (s.sp != 0) return ERR_MISMATCH_BRACKET;
  if (s.ti < tlen || !all_ws(bs, s.last_pos, n)) return ERR_TRAILING_GARBAGE;
  *out_amt = s.sum_amt;
  *out_qty = s.sum_qty;
  return ERR_OK;
}

static int parse_doc(const uint8_t *bs, size_t n, int64_t *tape, size_t *out_tlen,
                     int64_t *out_amt, int64_t *out_qty) {
  int e1 = scan_stage1_swar(bs, n, tape, out_tlen);
  if (e1 != ERR_OK) return e1;
  return validate_stage2(bs, n, tape, *out_tlen, out_amt, out_qty);
}

static uint8_t *build_payload(int n_recs, size_t *out_len) {
  size_t cap = (size_t)n_recs * 160 + 64;
  uint8_t *buf = (uint8_t *)malloc(cap);
  if (!buf) abort();
  size_t pos = 0;
  buf[pos++] = '[';
  uint32_t rng = 42;
  for (int i = 0; i < n_recs; i++) {
    if (i > 0) buf[pos++] = ',';
    uint32_t r1 = next_rng(rng);
    uint32_t r2 = next_rng(r1);
    rng = r2;
    int amt = (int)(r1 % 9000U) + 100;
    int qty = (int)(r2 % 19U) + 1;
    char c1 = (char)('A' + (r1 % 26U));
    char c2 = (char)('A' + (r2 % 26U));
    const char *ok_s = (r1 % 2U == 0U) ? "true" : "false";
    int t0 = (int)(r1 % 97U), t1 = (int)(r2 % 97U), t2 = (int)((r1 + r2) % 97U);
    int w = snprintf((char *)buf + pos, cap - pos,
                     "{\"id\":%d,\"sku\":\"item-\\\"%c\\\\%c\\\"-val\",\"ok\":%s,"
                     "\"note\":null,\"amount\":%d,\"qty\":%d,\"tags\":[%d,%d,%d]}",
                     1000 + i, c1, c2, ok_s, amt, qty, t0, t1, t2);
    if (w < 0) abort();
    pos += (size_t)w;
  }
  buf[pos++] = ']';
  *out_len = pos;
  return buf;
}

static int run_neg_controls(void) {
  static const char *cases[10] = {
    "{\"a\":\"unterminated}", "{\"a\":\"bad\\xescape\"}", "{\"a\":\"line1\nline2\"}",
    "{\"a\":1,}",             "{\"a\":[1,2}}",           "{a:1}",
    "{\"a\" 1}",              "{\"a\":tru}",             "{\"a\":012}",
    "{\"a\":1} extra",
  };
  static const int expect[10] = {
    ERR_UNCLOSED_STR,   ERR_BAD_ESCAPE,  ERR_CTRL_IN_STR, ERR_TRAILING_COMMA, ERR_MISMATCH_BRACKET,
    ERR_UNQUOTED_KEY, ERR_MISSING_COLON, ERR_BAD_LITERAL, ERR_BAD_NUMBER,   ERR_TRAILING_GARBAGE,
  };
  int64_t tape[64];
  int passed = 0;
  for (int i = 0; i < 10; i++) {
    size_t tlen = 0;
    int64_t sa = 0, sq = 0;
    int err = parse_doc((const uint8_t *)cases[i], strlen(cases[i]), tape, &tlen, &sa, &sq);
    if (err == expect[i]) passed++;
  }
  return passed;
}

int main(int argc, char **argv) {
  int n_recs = (argc > 1) ? atoi(argv[1]) : 1024;
  int reps = (argc > 2) ? atoi(argv[2]) : 25;
  if (n_recs < 1) n_recs = 1024;
  if (reps < 1) reps = 25;
  int neg_ok = run_neg_controls();
  size_t blen = 0;
  uint8_t *bs = build_payload(n_recs, &blen);
  int64_t *tape = (int64_t *)calloc((size_t)n_recs * 36 + 16, sizeof(int64_t));
  if (!tape) abort();
  int64_t tot_tok = 0, tot_amt = 0, tot_qty = 0;
  int last_err = ERR_OK;
  for (int r = 0; r < reps; r++) {
    size_t tlen = 0;
    int64_t sa = 0, sq = 0;
    int err = parse_doc(bs, blen, tape, &tlen, &sa, &sq);
    tot_tok += (int64_t)tlen;
    tot_amt += sa;
    tot_qty += sq;
    if (err != ERR_OK) last_err = err;
  }
  uint32_t h = 0x811C9DC5U;
  h = fnv_i64(h, n_recs);
  h = fnv_i64(h, tot_tok);
  h = fnv_i64(h, tot_amt);
  h = fnv_i64(h, tot_qty);
  h = fnv_i64(h, neg_ok);
  printf("json_simd n=%d r=%d bytes=%zu tokens=%lld amount=%lld qty=%lld err=%d neg=%d/10 chk=%08x\n",
         n_recs, reps, blen, (long long)tot_tok, (long long)tot_amt, (long long)tot_qty, last_err,
         neg_ok, h);
  free(tape);
  free(bs);
  return 0;
}
