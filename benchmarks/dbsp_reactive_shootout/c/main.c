/*
 * DBSP Reactive & Incremental Streaming Shootout — C11 Batch Recomputation Baseline
 *
 * Implements exact-parity batch recomputation for three DBSP circuits over a
 * standing keyed Z-set of size S (16384), T ticks (512), window W (64), and
 * per-tick delta batch D (CLI arg 1, default 16; CLI arg 2: all|w1|w2|w3):
 *   1. w1_altneu_join    : Keyed Z-set equi-join A * B recomputed over [0..S) each tick
 *   2. w2_distinct       : Non-linear distinct(I) (weight > 0) recomputed over [0..S) each tick
 *   3. w3_rolling_window : W-tick rolling window keyed sum + active distinct count
 *
 * Build: gcc -std=c11 -O3 -march=native -Wall -Wextra -Werror c/main.c -o dbsp_c
 */

#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  STATE_S = 16384,
  TICKS_T = 512,
  WIN_W = 64,
  MIN_D = 1,
  MAX_D = 64,
  DEFAULT_D = 16,
  LCG_MUL = 1103515245,
  LCG_INC = 12345,
  LCG_MASK = 0x7FFFFFFF
};

#define FNV_OFFSET 0x811C9DC5U
#define FNV_PRIME 0x01000193U
#define U32_MASK 0xFFFFFFFFU

static inline int64_t next_rng(int64_t s) {
  return (s * (int64_t)LCG_MUL + (int64_t)LCG_INC) & (int64_t)LCG_MASK;
}

static inline uint32_t fnv_step(uint32_t h, uint32_t byte_val) {
  return (uint32_t)(((h ^ (byte_val & 0xFFU)) * (uint64_t)FNV_PRIME) & U32_MASK);
}

static inline uint32_t fnv_i64(uint32_t h, int64_t v) {
  uint32_t u = (uint32_t)v;
  h = fnv_step(h, u);
  h = fnv_step(h, u >> 8);
  h = fnv_step(h, u >> 16);
  h = fnv_step(h, u >> 24);
  return h;
}

static int parse_d(const char *arg) {
  if (!arg || !*arg) {
    return DEFAULT_D;
  }
  long v = strtol(arg, NULL, 10);
  if (v < MIN_D) {
    return MIN_D;
  }
  if (v > MAX_D) {
    return MAX_D;
  }
  return (int)v;
}

static void run_w1_altneu_join(int d) {
  static int64_t a[STATE_S];
  static int64_t b[STATE_S];
  int64_t rng = 20261218;

  for (int k = 0; k < STATE_S; ++k) {
    rng = next_rng(rng);
    a[k] = (rng % 7) - 3;
    rng = next_rng(rng);
    b[k] = (rng % 7) - 3;
  }

  int64_t last_sum = 0;
  int64_t last_wsum = 0;
  uint32_t chk = FNV_OFFSET;

  for (int t = 0; t < TICKS_T; ++t) {
    for (int j = 0; j < d; ++j) {
      rng = next_rng(rng);
      int ka = (int)((rng >> 8) & (STATE_S - 1));
      int64_t da = ((rng >> 20) % 5) - 2;
      a[ka] += da;

      rng = next_rng(rng);
      int kb = (int)((rng >> 8) & (STATE_S - 1));
      int64_t db = ((rng >> 20) % 5) - 2;
      b[kb] += db;
    }

    int64_t jsum = 0;
    int64_t jwsum = 0;
    for (int k = 0; k < STATE_S; ++k) {
      int64_t prod = a[k] * b[k];
      jsum += prod;
      jwsum += prod * (int64_t)(k + 1);
    }
    last_sum = jsum;
    last_wsum = jwsum;
    chk = fnv_i64(chk, jsum);
    chk = fnv_i64(chk, jwsum);
  }

  printf("w1_altneu_join s=%d t=%d d=%d sum=%" PRId64 " wsum=%" PRId64 " chk=%08x\n",
         STATE_S, TICKS_T, d, last_sum, last_wsum, chk);
}

static void run_w2_distinct(int d) {
  static int64_t wt[STATE_S];
  int64_t rng = 31415926;

  for (int k = 0; k < STATE_S; ++k) {
    rng = next_rng(rng);
    wt[k] = (rng % 5) - 2;
  }

  int64_t last_cnt = 0;
  int64_t last_ksum = 0;
  uint32_t chk = FNV_OFFSET;

  for (int t = 0; t < TICKS_T; ++t) {
    for (int j = 0; j < d; ++j) {
      rng = next_rng(rng);
      int k = (int)((rng >> 8) & (STATE_S - 1));
      int64_t dw = ((rng >> 20) % 5) - 2;
      wt[k] += dw;
    }

    int64_t cnt = 0;
    int64_t ksum = 0;
    for (int k = 0; k < STATE_S; ++k) {
      if (wt[k] > 0) {
        cnt += 1;
        ksum += (int64_t)(k + 1);
      }
    }
    last_cnt = cnt;
    last_ksum = ksum;
    chk = fnv_i64(chk, cnt);
    chk = fnv_i64(chk, ksum);
  }

  printf("w2_distinct s=%d t=%d d=%d cnt=%" PRId64 " ksum=%" PRId64 " chk=%08x\n",
         STATE_S, TICKS_T, d, last_cnt, last_ksum, chk);
}

static void run_w3_rolling_window(int d) {
  static int ring_k[WIN_W * MAX_D];
  static int64_t ring_v[WIN_W * MAX_D];
  static int64_t ring_w[WIN_W * MAX_D];
  static int64_t acc_v[STATE_S];
  static int64_t acc_w[STATE_S];
  int64_t rng = 27182818;
  int cap = WIN_W * d;

  for (int i = 0; i < cap; ++i) {
    ring_k[i] = 0;
    ring_v[i] = 0;
    ring_w[i] = 0;
  }

  int64_t last_vsum = 0;
  int64_t last_act = 0;
  uint32_t chk = FNV_OFFSET;

  for (int t = 0; t < TICKS_T; ++t) {
    int base = (t % WIN_W) * d;
    for (int j = 0; j < d; ++j) {
      rng = next_rng(rng);
      int k = (int)((rng >> 8) & (STATE_S - 1));
      int64_t v = ((rng >> 16) % 21) - 10;
      int64_t w = ((rng >> 24) & 1) ? 1 : -1;
      ring_k[base + j] = k;
      ring_v[base + j] = v;
      ring_w[base + j] = w;
    }

    memset(acc_v, 0, sizeof(acc_v));
    memset(acc_w, 0, sizeof(acc_w));
    int active_ticks = (t + 1 < WIN_W) ? (t + 1) : WIN_W;
    int active_elems = active_ticks * d;
    for (int i = 0; i < active_elems; ++i) {
      int k = ring_k[i];
      acc_v[k] += ring_v[i];
      acc_w[k] += ring_w[i];
    }

    int64_t vsum = 0;
    int64_t act = 0;
    for (int k = 0; k < STATE_S; ++k) {
      vsum += acc_v[k];
      if (acc_w[k] > 0) {
        act += 1;
      }
    }
    last_vsum = vsum;
    last_act = act;
    chk = fnv_i64(chk, vsum);
    chk = fnv_i64(chk, act);
  }

  printf("w3_rolling_window s=%d t=%d w=%d d=%d vsum=%" PRId64 " act=%" PRId64 " chk=%08x\n",
         STATE_S, TICKS_T, WIN_W, d, last_vsum, last_act, chk);
}

int main(int argc, char **argv) {
  int d = (argc > 1) ? parse_d(argv[1]) : DEFAULT_D;
  const char *mode = (argc > 2) ? argv[2] : "all";
  if (strcmp(mode, "all") == 0 || strcmp(mode, "w1") == 0) {
    run_w1_altneu_join(d);
  }
  if (strcmp(mode, "all") == 0 || strcmp(mode, "w2") == 0) {
    run_w2_distinct(d);
  }
  if (strcmp(mode, "all") == 0 || strcmp(mode, "w3") == 0) {
    run_w3_rolling_window(d);
  }
  return 0;
}
