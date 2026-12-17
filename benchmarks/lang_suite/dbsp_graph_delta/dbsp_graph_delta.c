#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define NUM_VERTS 64

static const int64_t DEFAULT_N = 16384;
static const int64_t DIGEST_MOD = 1000000007LL;

static int64_t wrap_mod(int64_t v) {
    int64_t r = v % DIGEST_MOD;
    return r < 0 ? r + DIGEST_MOD : r;
}

static int64_t bench_dbsp_graph_delta(int64_t n) {
    int64_t out_deg[NUM_VERTS] = { 0 };
    int64_t in_deg[NUM_VERTS] = { 0 };
    int64_t join_sum = 0;
    int64_t acc = 0;

    for (int64_t i = 0; i < n; i++) {
        int64_t u = (i * 13 + 7) % NUM_VERTS;
        int64_t v = (i * 29 + 11) % NUM_VERTS;
        int64_t d = (i % 5 == 4) ? -1 : 1;
        int64_t old_out_u = out_deg[u];
        int64_t old_in_u = in_deg[u];
        int64_t old_out_v = out_deg[v];
        int64_t old_in_v = in_deg[v];
        int64_t delta_join = (u == v)
            ? (d * old_in_u + old_out_u * d + d * d)
            : (d * old_in_u + old_out_v * d);
        out_deg[u] = old_out_u + d;
        in_deg[v] = old_in_v + d;
        join_sum += delta_join;
        acc = wrap_mod(acc * 31LL + join_sum);
    }
    return acc;
}

int main(int argc, char **argv) {
    int64_t n = (argc > 1) ? strtoll(argv[1], NULL, 10) : DEFAULT_N;
    if (n < 1) {
        n = 1;
    }
    printf("%lld\n", (long long)bench_dbsp_graph_delta(n));
    return 0;
}
