#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEFAULT_RECORDS 65536
#define MIN_RECORDS 16
#define MAX_RECORDS 10000000
#define LCG_SEED 1337U
#define LCG_MUL 1103515245U
#define LCG_INC 12345U
#define LCG_MASK 0x7FFFFFFFU
#define CHK_MASK UINT64_C(0x00FFFFFFFFFFFFFF)

enum {
  MODE_WS = 0,
  MODE_STR = 1,
  MODE_ESC = 2,
  MODE_NUM = 3,
  MODE_LIT = 4,
  MODE_ERR = 5
};

enum {
  EXP_VAL = 0,
  EXP_KEY_OR_END = 1,
  EXP_KEY = 2,
  EXP_COLON = 3,
  EXP_COMMA_OR_END = 4,
  EXP_VAL_OR_END = 5,
  EXP_DONE = 6
};

enum {
  LIT_T1 = 1, LIT_T2 = 2, LIT_T3 = 3,
  LIT_F1 = 4, LIT_F2 = 5, LIT_F3 = 6, LIT_F4 = 7,
  LIT_N1 = 8, LIT_N2 = 9, LIT_N3 = 10
};

typedef struct {
  int mode;
  int exp;
  int depth;
  uint32_t stack_mask;
  int lit_st;
  bool str_is_key;
  bool num_neg;
  bool num_has_dig;
  int64_t num_val;
  int64_t num_sum;
  int64_t str_hash;
  int nums;
  int strs;
} JsonState;

static inline uint32_t lcg_next(uint32_t s) {
  return (uint32_t)(((uint64_t)s * LCG_MUL + LCG_INC) & LCG_MASK);
}

static inline size_t put_lit(char *buf, size_t pos, const char *s, size_t n) {
  memcpy(buf + pos, s, n);
  return pos + n;
}

static inline size_t put_u32(char *buf, size_t pos, uint32_t v) {
  char tmp[12];
  size_t n = 0;
  if (v == 0) {
    buf[pos++] = '0';
    return pos;
  }
  while (v > 0) {
    tmp[n++] = (char)('0' + (v % 10U));
    v /= 10U;
  }
  while (n > 0) {
    buf[pos++] = tmp[--n];
  }
  return pos;
}

static size_t synth_json_record(char *buf, int idx, uint32_t s1, uint32_t s2) {
  uint32_t u20 = (s1 >> 8) & 0xFFFFFU;
  uint32_t ok_b = s1 & 1U;
  uint32_t svc = (s1 >> 1) & 3U;
  uint32_t v1 = (s1 >> 16) % 1000U;
  uint32_t v2 = (s2 >> 8) % 500U;
  uint32_t v3 = (s2 >> 17) % 2000U;
  uint32_t v4 = (s2 >> 3) % 250U;
  uint32_t err_f = (s2 >> 2) & 1U;
  int kind = idx & 7;
  size_t p = 0;

  if (kind == 0) {
    int err_kind = (idx >> 3) & 3;
    p = put_lit(buf, p, "{\"id\":", 6);
    p = put_u32(buf, p, u20);
    if (err_kind == 0) {
      p = put_lit(buf, p, ",\"vals\":[", 9);
      p = put_u32(buf, p, v1);
      p = put_lit(buf, p, ",]}", 3);
    } else if (err_kind == 1) {
      p = put_lit(buf, p, ",\"vals\":[", 9);
      p = put_u32(buf, p, v1);
      p = put_lit(buf, p, "}}", 2);
    } else if (err_kind == 2) {
      p = put_lit(buf, p, ",\"tag\":\"bad\\q\"}", 15);
    } else {
      p = put_lit(buf, p, ",\"ok\":tru}", 10);
    }
    return p;
  }

  p = put_lit(buf, p, "{\"id\":", 6);
  p = put_u32(buf, p, u20);
  if (ok_b != 0) {
    p = put_lit(buf, p, ",\"ok\":true,\"tag\":\"", 18);
  } else {
    p = put_lit(buf, p, ",\"ok\":false,\"tag\":\"", 19);
  }
  if (svc == 0) {
    p = put_lit(buf, p, "auth", 4);
  } else if (svc == 1) {
    p = put_lit(buf, p, "edge", 4);
  } else if (svc == 2) {
    p = put_lit(buf, p, "db\\\\0", 5);
  } else {
    p = put_lit(buf, p, "pay\\\"x", 6);
  }
  p = put_lit(buf, p, "\",\"vals\":[", 10);
  p = put_u32(buf, p, v1);
  p = put_lit(buf, p, ",-", 2);
  p = put_u32(buf, p, v2);
  buf[p++] = ',';
  p = put_u32(buf, p, v3);
  p = put_lit(buf, p, "],\"meta\":{\"n\":", 14);
  p = put_u32(buf, p, v4);
  if (err_f == 0) {
    p = put_lit(buf, p, ",\"err\":null}}", 13);
  } else {
    p = put_lit(buf, p, ",\"err\":\"e\\\"x\"}}", 15);
  }
  return p;
}

static inline void finish_val(JsonState *st) {
  st->exp = (st->depth == 0) ? EXP_DONE : EXP_COMMA_OR_END;
}

static inline void step_ws_byte(JsonState *st, uint8_t b) {
  if (b == ' ' || b == '\t' || b == '\n' || b == '\r') {
    return;
  }
  if (st->exp == EXP_COLON) {
    if (b == ':') {
      st->exp = EXP_VAL;
    } else {
      st->mode = MODE_ERR;
    }
    return;
  }
  if (st->exp == EXP_COMMA_OR_END) {
    bool is_obj = ((st->stack_mask >> (st->depth - 1)) & 1U) != 0;
    if (b == ',') {
      st->exp = is_obj ? EXP_KEY : EXP_VAL;
    } else if ((is_obj && b == '}') || (!is_obj && b == ']')) {
      st->depth--;
      finish_val(st);
    } else {
      st->mode = MODE_ERR;
    }
    return;
  }
  if (st->exp == EXP_KEY_OR_END) {
    if (b == '}') {
      st->depth--;
      finish_val(st);
    } else if (b == '"') {
      st->mode = MODE_STR;
      st->str_is_key = true;
    } else {
      st->mode = MODE_ERR;
    }
    return;
  }
  if (st->exp == EXP_KEY) {
    if (b == '"') {
      st->mode = MODE_STR;
      st->str_is_key = true;
    } else {
      st->mode = MODE_ERR;
    }
    return;
  }
  if (st->exp == EXP_VAL_OR_END && b == ']') {
    st->depth--;
    finish_val(st);
    return;
  }
  if (st->exp != EXP_VAL && st->exp != EXP_VAL_OR_END) {
    st->mode = MODE_ERR;
    return;
  }
  if (b == '{') {
    if (st->depth >= 16) {
      st->mode = MODE_ERR;
      return;
    }
    st->stack_mask |= (1U << st->depth);
    st->depth++;
    st->exp = EXP_KEY_OR_END;
  } else if (b == '[') {
    if (st->depth >= 16) {
      st->mode = MODE_ERR;
      return;
    }
    st->stack_mask &= ~(1U << st->depth);
    st->depth++;
    st->exp = EXP_VAL_OR_END;
  } else if (b == '"') {
    st->mode = MODE_STR;
    st->str_is_key = false;
  } else if (b == '-') {
    st->mode = MODE_NUM;
    st->num_neg = true;
    st->num_has_dig = false;
    st->num_val = 0;
  } else if (b >= '0' && b <= '9') {
    st->mode = MODE_NUM;
    st->num_neg = false;
    st->num_has_dig = true;
    st->num_val = (int64_t)(b - '0');
  } else if (b == 't') {
    st->mode = MODE_LIT;
    st->lit_st = LIT_T1;
  } else if (b == 'f') {
    st->mode = MODE_LIT;
    st->lit_st = LIT_F1;
  } else if (b == 'n') {
    st->mode = MODE_LIT;
    st->lit_st = LIT_N1;
  } else {
    st->mode = MODE_ERR;
  }
}

static inline void feed_byte(JsonState *st, uint8_t b) {
  if (st->mode == MODE_ERR) {
    return;
  }
  if (st->mode == MODE_STR) {
    if (b == '"') {
      st->mode = MODE_WS;
      st->strs++;
      if (st->str_is_key) {
        st->exp = EXP_COLON;
      } else {
        finish_val(st);
      }
    } else if (b == '\\') {
      st->mode = MODE_ESC;
    } else if (b < 32) {
      st->mode = MODE_ERR;
    } else {
      st->str_hash = (st->str_hash * 31 + (int64_t)b) & 0xFFFFFF;
    }
    return;
  }
  if (st->mode == MODE_ESC) {
    if (b == '"' || b == '\\' || b == '/' || b == 'b' || b == 'f' || b == 'n' || b == 'r' ||
        b == 't' || b == 'u') {
      st->mode = MODE_STR;
      st->str_hash = (st->str_hash * 31 + (int64_t)b) & 0xFFFFFF;
    } else {
      st->mode = MODE_ERR;
    }
    return;
  }
  if (st->mode == MODE_NUM) {
    if (b >= '0' && b <= '9') {
      st->num_has_dig = true;
      st->num_val = st->num_val * 10 + (int64_t)(b - '0');
      return;
    }
    if (!st->num_has_dig) {
      st->mode = MODE_ERR;
      return;
    }
    st->nums++;
    st->num_sum += st->num_neg ? -st->num_val : st->num_val;
    st->mode = MODE_WS;
    finish_val(st);
    step_ws_byte(st, b);
    return;
  }
  if (st->mode == MODE_LIT) {
    int ls = st->lit_st;
    if ((ls == LIT_T1 && b == 'r') || (ls == LIT_T2 && b == 'u') ||
        (ls == LIT_F1 && b == 'a') || (ls == LIT_F2 && b == 'l') || (ls == LIT_F3 && b == 's') ||
        (ls == LIT_N1 && b == 'u') || (ls == LIT_N2 && b == 'l')) {
      st->lit_st = ls + 1;
    } else if ((ls == LIT_T3 && b == 'e') || (ls == LIT_F4 && b == 'e') ||
               (ls == LIT_N3 && b == 'l')) {
      st->mode = MODE_WS;
      finish_val(st);
    } else {
      st->mode = MODE_ERR;
    }
    return;
  }
  step_ws_byte(st, b);
}

static bool parse_record(const char *buf, size_t len, JsonState *st) {
  memset(st, 0, sizeof(*st));
  for (size_t i = 0; i < len; i++) {
    feed_byte(st, (uint8_t)buf[i]);
  }
  if (st->mode == MODE_NUM && st->num_has_dig) {
    st->nums++;
    st->num_sum += st->num_neg ? -st->num_val : st->num_val;
    st->mode = MODE_WS;
    finish_val(st);
  }
  return st->mode == MODE_WS && st->depth == 0 && st->exp == EXP_DONE;
}

int main(int argc, char **argv) {
  int total = DEFAULT_RECORDS;
  if (argc > 1) {
    long v = strtol(argv[1], NULL, 10);
    if (v >= MIN_RECORDS && v <= MAX_RECORDS) {
      total = (int)v;
    }
  }
  uint32_t seed = LCG_SEED;
  uint64_t total_bytes = 0;
  int valid_cnt = 0;
  int invalid_cnt = 0;
  int64_t total_nums = 0;
  int64_t total_strs = 0;
  int64_t total_sum = 0;
  uint64_t chk = 0;
  char buf[256];
  JsonState st;

  for (int i = 0; i < total; i++) {
    uint32_t s1 = lcg_next(seed);
    uint32_t s2 = lcg_next(s1);
    seed = s2;
    size_t len = synth_json_record(buf, i, s1, s2);
    total_bytes += (uint64_t)len;
    bool ok = parse_record(buf, len, &st);
    if (ok) {
      valid_cnt++;
      total_nums += st.nums;
      total_strs += st.strs;
      total_sum += st.num_sum;
      uint64_t mix = (uint64_t)(st.nums * 17 + st.strs * 31) +
                     (uint64_t)(st.num_sum & 0xFFFFFF) + (uint64_t)st.str_hash;
      chk = (chk * 131 + mix + (uint64_t)(i + 1)) & CHK_MASK;
    } else {
      invalid_cnt++;
      chk = (chk * 131 + (uint64_t)(i + 7)) & CHK_MASK;
    }
  }

  printf("records=%d bytes=%llu valid=%d invalid=%d nums=%lld strs=%lld sum=%lld chk=%014llx\n",
         total, (unsigned long long)total_bytes, valid_cnt, invalid_cnt,
         (long long)total_nums, (long long)total_strs, (long long)total_sum,
         (unsigned long long)chk);
  return 0;
}
