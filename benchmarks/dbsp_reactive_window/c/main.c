/*
 * dbsp_reactive_window — Idiomatic modular C11 baseline.
 *
 * Reactive sliding-window aggregation over N deterministic (key, delta) stream
 * updates with fixed window W = 64 and K = 16 keyed buckets, maintaining
 * incremental grouped sums, grouped counts, and windowed sums.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum {
  MIN_N = 1,
  MAX_N = 10000000,
  DEFAULT_N = 1000000,
  WINDOW_W = 64,
  NUM_KEYS = 16
};

typedef struct {
  int64_t ring_key[WINDOW_W];
  int64_t ring_delta[WINDOW_W];
  int64_t grp_sum[NUM_KEYS];
  int64_t grp_cnt[NUM_KEYS];
  int64_t win_sum;
  int64_t win_cnt;
  int64_t acc_win;
  int64_t acc_grp;
} WindowState;

static void window_init(WindowState *st) {
  for (int i = 0; i < WINDOW_W; i++) {
    st->ring_key[i] = 0;
    st->ring_delta[i] = 0;
  }
  for (int k = 0; k < NUM_KEYS; k++) {
    st->grp_sum[k] = 0;
    st->grp_cnt[k] = 0;
  }
  st->win_sum = 0;
  st->win_cnt = 0;
  st->acc_win = 0;
  st->acc_grp = 0;
}

static void window_step(WindowState *st, int64_t idx, int64_t key_in, int64_t delta_in) {
  int64_t slot = idx % WINDOW_W;
  if (idx >= WINDOW_W) {
    int64_t old_k = st->ring_key[slot];
    int64_t old_d = st->ring_delta[slot];
    st->grp_sum[old_k] -= old_d;
    st->grp_cnt[old_k] -= 1;
    st->win_sum -= old_d;
  } else {
    st->win_cnt = idx + 1;
  }

  st->ring_key[slot] = key_in;
  st->ring_delta[slot] = delta_in;
  st->grp_sum[key_in] += delta_in;
  st->grp_cnt[key_in] += 1;
  st->win_sum += delta_in;

  st->acc_win += st->win_sum;
  st->acc_grp += st->grp_sum[key_in] * st->grp_cnt[key_in];
}

static int64_t window_snapshot(const WindowState *st) {
  int64_t snap = 0;
  for (int k = 0; k < NUM_KEYS; k++) {
    snap += (int64_t)(k + 1) * (st->grp_sum[k] * 17 + st->grp_cnt[k]);
  }
  return snap;
}

static int64_t parse_n(const char *s, int64_t fallback) {
  if (!s || !s[0]) {
    return fallback;
  }
  int64_t acc = 0;
  int saw = 0;
  for (size_t i = 0; s[i] != '\0'; i++) {
    if (s[i] >= '0' && s[i] <= '9') {
      saw = 1;
      acc = acc * 10 + (s[i] - '0');
      if (acc > MAX_N) {
        acc = MAX_N;
      }
    } else {
      break;
    }
  }
  if (!saw) {
    return fallback;
  }
  if (acc < MIN_N) {
    return MIN_N;
  }
  return acc;
}

int main(int argc, char **argv) {
  int64_t n = DEFAULT_N;
  if (argc > 1) {
    n = parse_n(argv[1], DEFAULT_N);
  }

  WindowState st;
  window_init(&st);

  int64_t seed = 123456789;
  for (int64_t i = 0; i < n; i++) {
    seed = (seed * 1664525 + 1013904223) % 1073741824LL;
    int64_t key_in = (seed / 65536) % NUM_KEYS;
    int64_t delta_in = ((seed / 256) % 201) - 100;
    window_step(&st, i, key_in, delta_in);
  }

  int64_t snap = window_snapshot(&st);
  printf(
      "events=%lld win_cnt=%lld win_sum=%lld acc_win=%lld acc_grp=%lld snap=%lld\n",
      (long long)n,
      (long long)st.win_cnt,
      (long long)st.win_sum,
      (long long)st.acc_win,
      (long long)st.acc_grp,
      (long long)snap);
  return 0;
}
