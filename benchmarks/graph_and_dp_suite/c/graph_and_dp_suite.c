// Graph & Dynamic Programming Suite — Idiomatic C11 (-O3 -march=native) baseline.
// Four O(N) kernels: DAG longest-path/count DP, K=4 Bellman-Ford relaxation,
// weighted interval scheduling DP, and W=8 banded edit-distance DP.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
  MOD_P = 1000000007LL,
  BF_ROUNDS = 4,
  BAND_W = 8,
  BAND_LEN = 2 * BAND_W + 1,
  INF_DIST = 1000000000LL
};

static int64_t min2(int64_t a, int64_t b) { return a < b ? a : b; }
static int64_t max2(int64_t a, int64_t b) { return a > b ? a : b; }
static int64_t min3(int64_t a, int64_t b, int64_t c) { return min2(min2(a, b), c); }

typedef struct {
  int64_t dag_best;
  int64_t dag_ways;
  int64_t bf_sum;
  int64_t iv_best;
  int64_t edit_dist;
  int64_t checksum;
  size_t heap_bytes;
} SuiteResult;

static int64_t edge_weight(int64_t u, int64_t kind) {
  return 1 + (((u * 31 + kind * 17 + 7) % 19 + 19) % 19);
}

static void run_dag_dp(int64_t n, int64_t *out_best, int64_t *out_ways, size_t *heap_bytes) {
  int64_t *best = (int64_t *)calloc((size_t)n, sizeof(int64_t));
  int64_t *ways = (int64_t *)calloc((size_t)n, sizeof(int64_t));
  if (!best || !ways) {
    fprintf(stderr, "oom in run_dag_dp\n");
    exit(2);
  }
  *heap_bytes += (size_t)n * 2 * sizeof(int64_t);
  ways[0] = 1;

  for (int64_t u = 0; u < n; ++u) {
    int64_t bu = best[u];
    int64_t wu = ways[u];
    int64_t targets[3] = {u + 1, u + 2, u + 5};
    for (int64_t k = 0; k < 3; ++k) {
      int64_t v = targets[k];
      if (v < n) {
        int64_t cand = bu + edge_weight(u, k);
        if (cand > best[v]) {
          best[v] = cand;
          ways[v] = wu;
        } else if (cand == best[v]) {
          ways[v] = (ways[v] + wu) % MOD_P;
        }
      }
    }
  }

  *out_best = best[n - 1];
  *out_ways = ways[n - 1];
  free(best);
  free(ways);
}

static int64_t run_bellman_ford(int64_t n, size_t *heap_bytes) {
  int64_t *dist = (int64_t *)malloc((size_t)n * sizeof(int64_t));
  if (!dist) {
    fprintf(stderr, "oom in run_bellman_ford\n");
    exit(2);
  }
  *heap_bytes += (size_t)n * sizeof(int64_t);
  for (int64_t i = 0; i < n; ++i) {
    dist[i] = INF_DIST;
  }
  dist[0] = 0;

  for (int64_t r = 0; r < BF_ROUNDS; ++r) {
    for (int64_t u = 0; u < n; ++u) {
      int64_t du = dist[u];
      if (du >= INF_DIST) continue;
      if (u + 1 < n) {
        int64_t c1 = du + edge_weight(u, 0);
        if (c1 < dist[u + 1]) dist[u + 1] = c1;
      }
      if (u + 3 < n) {
        int64_t c2 = du + edge_weight(u, 1) + 2;
        if (c2 < dist[u + 3]) dist[u + 3] = c2;
      }
      if (u >= 2) {
        int64_t c3 = du + edge_weight(u, 2) + 4;
        if (c3 < dist[u - 2]) dist[u - 2] = c3;
      }
    }
  }

  int64_t sum = 0;
  for (int64_t i = 0; i < n; ++i) {
    sum = (sum + dist[i]) % MOD_P;
  }
  free(dist);
  return sum;
}

static int64_t run_weighted_intervals(int64_t n, size_t *heap_bytes) {
  int64_t *dp = (int64_t *)calloc((size_t)(n + 1), sizeof(int64_t));
  if (!dp) {
    fprintf(stderr, "oom in run_weighted_intervals\n");
    exit(2);
  }
  *heap_bytes += (size_t)(n + 1) * sizeof(int64_t);

  for (int64_t i = 0; i < n; ++i) {
    int64_t end_i = (i + 1) * 3;
    int64_t dur_i = 3 + ((i * 11 + 5) % 15);
    int64_t start_i = end_i > dur_i ? (end_i - dur_i) : 0;
    int64_t w_i = 10 + ((i * 37 + 13) % 97);

    int64_t pred = -1;
    for (int64_t j = i - 1; j >= 0 && j >= i - 8; --j) {
      if ((j + 1) * 3 <= start_i) {
        pred = j;
        break;
      }
    }
    int64_t take = w_i + dp[pred + 1];
    int64_t skip = dp[i];
    dp[i + 1] = max2(skip, take);
  }

  int64_t ans = dp[n];
  free(dp);
  return ans;
}

static int64_t run_banded_edit(int64_t n, size_t *heap_bytes) {
  int64_t *prev = (int64_t *)malloc(BAND_LEN * sizeof(int64_t));
  int64_t *curr = (int64_t *)malloc(BAND_LEN * sizeof(int64_t));
  if (!prev || !curr) {
    fprintf(stderr, "oom in run_banded_edit\n");
    exit(2);
  }
  *heap_bytes += BAND_LEN * 2 * sizeof(int64_t);

  for (int64_t k = 0; k < BAND_LEN; ++k) {
    int64_t j = k - BAND_W;
    prev[k] = (j >= 0 && j <= n) ? j : INF_DIST;
  }

  for (int64_t i = 1; i <= n; ++i) {
    int64_t a = (i * 13 + 7) % 8;
    for (int64_t k = 0; k < BAND_LEN; ++k) {
      int64_t j = i + k - BAND_W;
      if (j < 0 || j > n) {
        curr[k] = INF_DIST;
      } else if (j == 0) {
        curr[k] = i;
      } else {
        int64_t b = (j * 17 + 3) % 8;
        int64_t cost = (a == b) ? 0 : 1;
        int64_t sub = prev[k] + cost;
        int64_t del = (k + 1 < BAND_LEN) ? (prev[k + 1] + 1) : INF_DIST;
        int64_t ins = (k > 0) ? (curr[k - 1] + 1) : INF_DIST;
        curr[k] = min3(sub, del, ins);
      }
    }
    int64_t *tmp = prev;
    prev = curr;
    curr = tmp;
  }

  int64_t ans = prev[BAND_W];
  free(prev);
  free(curr);
  return ans;
}

static SuiteResult run_suite(int64_t n) {
  SuiteResult r = {0, 0, 0, 0, 0, 0, 0};
  run_dag_dp(n, &r.dag_best, &r.dag_ways, &r.heap_bytes);
  r.bf_sum = run_bellman_ford(n, &r.heap_bytes);
  r.iv_best = run_weighted_intervals(n, &r.heap_bytes);
  r.edit_dist = run_banded_edit(n, &r.heap_bytes);
  r.checksum =
      (r.dag_best * 3 + r.dag_ways * 5 + r.bf_sum * 7 + r.iv_best * 11 + r.edit_dist * 13) % MOD_P;
  return r;
}

static int run_tests(void) {
  SuiteResult r16 = run_suite(16);
  SuiteResult r64 = run_suite(64);
  SuiteResult r256 = run_suite(256);
  if (r16.dag_best <= 0 || r64.iv_best <= 0 || r256.edit_dist < 0) {
    fprintf(stderr, "TEST_FAIL invariant violated\n");
    return 1;
  }
  printf("TEST_PASS c16=%lld c64=%lld c256=%lld\n",
         (long long)r16.checksum, (long long)r64.checksum, (long long)r256.checksum);
  return 0;
}

int main(int argc, char **argv) {
  if (argc >= 2 && strcmp(argv[1], "--test") == 0) {
    return run_tests();
  }
  int64_t n = 8192;
  int show_mem = 0;
  for (int i = 1; i < argc; ++i) {
    if (strcmp(argv[i], "--mem") == 0) {
      show_mem = 1;
    } else {
      long long parsed = strtoll(argv[i], NULL, 10);
      n = (parsed < 8) ? 8 : (int64_t)parsed;
    }
  }
  SuiteResult r = run_suite(n);
  if (show_mem) {
    printf("n=%lld dag=%lld:%lld bf=%lld iv=%lld edit=%lld checksum=%lld heap_bytes=%zu\n",
           (long long)n, (long long)r.dag_best, (long long)r.dag_ways, (long long)r.bf_sum,
           (long long)r.iv_best, (long long)r.edit_dist, (long long)r.checksum, r.heap_bytes);
  } else {
    printf("n=%lld dag=%lld:%lld bf=%lld iv=%lld edit=%lld checksum=%lld\n",
           (long long)n, (long long)r.dag_best, (long long)r.dag_ways, (long long)r.bf_sum,
           (long long)r.iv_best, (long long)r.edit_dist, (long long)r.checksum);
  }
  return 0;
}
